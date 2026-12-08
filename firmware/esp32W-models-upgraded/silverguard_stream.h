// silverguard_stream.h: the watch's streaming code (Wi-Fi → Cloud Run → Firestore).
//
// WHAT THIS FILE DOES
//   Sends the watch's 30 s ACTIVITY LEVEL changes (sleep / sedentary / light / mvpa, from the
//   XGBoost + HMM model), confirmed falls and a once-a-minute heartbeat to the SilverGuard ingest
//   service (streaming/server/main.py) over HTTPS. Call 3 functions:
//
//     setup():          sgstream::begin();
//     reportActivity(): sgstream::onLevel(label, trusted);              // every 30 s result
//     confirmPending(): sgstream::sendFall(pend_score, pend_peak, turn); // only when a fall is confirmed
//
//   THIS COPY DIFFERS from the ones in streaming/firmware/stream_demo/, streaming/firmware/watch_streaming/
//   and firmware/Esp32Watch_NewModel/: those still send still/moving (onHar). Since 2026-12-07 this
//   sketch sends the 30 s levels instead; the ingest server accepts both.
//
//   Two optional switches, #define'd in the sketch BEFORE including this file:
//     STREAM_SKETCH_WIFI   the sketch starts Wi-Fi itself (e.g. for its own laptop link): begin()
//                          then shares that connection and does not call WiFi.begin().
//                          STREAM_WIFI_SSID / STREAM_WIFI_PASSWORD are not needed.
//     STREAM_TASK_CORE n   run the network task on core n (ESP32-S3: 0, away from the 50 Hz loop
//                          on core 1). Left out: no core preference, as on the one-core ESP32-C3.
//
// HOW IT WORKS (see streaming/README.md)
//   - onLevel() queues a message only when the level (or its "trusted" flag) changes. No extra
//     debounce: each result already covers 30 s and the HMM smooths it.
//   - All networking runs in its own FreeRTOS task. loop() only drops messages into a queue and
//     never waits on Wi-Fi or TLS, so the 50 Hz sampling and fall detection are not stalled.
//   - Messages wait in the queue while Wi-Fi is down and go out in order once it is back.
//   - Every message carries boot_id + seq. The server uses them as the document id, so a retry
//     after a lost reply never creates a duplicate.
//   - Log lines start with "# stream:" and never contain the fall markers watch_bridge.py looks for.

#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "stream_config.h"

#ifndef STREAM_HEARTBEAT_MS
#define STREAM_HEARTBEAT_MS    60000      // 1 heartbeat a minute
#endif
#ifndef STREAM_QUEUE_LEN
#define STREAM_QUEUE_LEN       32
#endif
#ifndef STREAM_DETECTOR
#define STREAM_DETECTOR        "sg_xgb_hmm_30s"
#endif
#ifndef STREAM_FALL_DETECTOR
#define STREAM_FALL_DETECTOR   "fall_rf30_v0.5"
#endif
#ifndef STREAM_WIFI_TX_POWER
#define STREAM_WIFI_TX_POWER   WIFI_POWER_8_5dBm   // SuperMini fix; WIFI_POWER_19_5dBm = full power
#endif
#ifndef STREAM_LOG
#define STREAM_LOG             1          // 0 = silent
#endif

namespace sgstream {

enum MsgType : uint8_t { MSG_ACTIVITY, MSG_FALL, MSG_HEARTBEAT };

struct Msg {
  MsgType  type;
  int8_t   state;          // activity level 0-3 (STATE_NAME), -1 unknown
  int8_t   trusted;        // 1 = watch calibrated + axes set, 0 = not yet, -1 = no level yet
  float    confidence, peak_g, turn_deg;
  uint32_t seq, uptime_ms;
};

// The activity model's classes (SG_CLASS_NAMES order), short names the server and dashboard know.
static const int         N_LEVELS = 4;
static const char* const STATE_NAME[N_LEVELS] = {"sleep", "sedentary", "light", "mvpa"};

static QueueHandle_t   q            = nullptr;
static char            boot_id[9]   = "00000000";
static uint32_t        next_seq     = 0;
static portMUX_TYPE    seq_mux      = portMUX_INITIALIZER_UNLOCKED;
static volatile int8_t sent_state   = -1;   // last level queued (shared with the network task)
static volatile int8_t sent_trusted = -1;   // its trusted flag
static volatile uint32_t sent_ok    = 0, send_fail = 0, dropped = 0;
static volatile bool   held         = false;  // hold(true): queue but don't send (frees the TLS for another connection)
static volatile bool   parked       = false;  // the network task has seen "held" and closed its TLS connection

#if STREAM_LOG
#define SG_LOG(...) Serial.printf(__VA_ARGS__)
#else
#define SG_LOG(...) do {} while (0)
#endif

static uint32_t takeSeq() {
  portENTER_CRITICAL(&seq_mux);
  uint32_t s = next_seq++;
  portEXIT_CRITICAL(&seq_mux);
  return s;
}

// Queue a message. If the queue is full (long Wi-Fi outage) the OLDEST message is dropped:
// heartbeats are never queued while anything is waiting, so the queue only fills with changes.
static uint32_t enqueue(Msg m) {
  if (!q) return 0;
  m.seq = takeSeq();
  m.uptime_ms = millis();
  if (xQueueSend(q, &m, 0) != pdTRUE) {
    Msg old;
    xQueueReceive(q, &old, 0);
    dropped++;
    xQueueSend(q, &m, 0);
  }
  return m.seq;
}

static int buildJson(const Msg& m, char* out, size_t n) {
  const char* type = m.type == MSG_ACTIVITY ? "activity" : m.type == MSG_FALL ? "fall" : "heartbeat";
  int len = snprintf(out, n,
      "{\"device_id\":\"%s\",\"type\":\"%s\",\"boot_id\":\"%s\",\"seq\":%lu,\"uptime_ms\":%lu",
      STREAM_DEVICE_ID, type, boot_id, (unsigned long)m.seq, (unsigned long)m.uptime_ms);
  if (m.state >= 0 && m.state < N_LEVELS)
    len += snprintf(out + len, n - len, ",\"state\":\"%s\"", STATE_NAME[m.state]);
  if (m.trusted >= 0 && m.type != MSG_FALL)
    len += snprintf(out + len, n - len, ",\"trusted\":%s", m.trusted ? "true" : "false");
  if (m.type == MSG_ACTIVITY)
    len += snprintf(out + len, n - len, ",\"detector\":\"%s\"", STREAM_DETECTOR);
  if (m.type == MSG_FALL)
    len += snprintf(out + len, n - len,
        ",\"confidence\":%.3f,\"peak_g\":%.2f,\"turn_deg\":%.1f,\"detector\":\"%s\"",
        m.confidence, m.peak_g, m.turn_deg, STREAM_FALL_DETECTOR);
  len += snprintf(out + len, n - len, "}");
  return len;
}

// Returns true if the message is finished with (sent, or refused for good), false to retry.
static bool post(WiFiClientSecure& tls, const Msg& m) {
  char body[320];
  buildJson(m, body, sizeof(body));
  HTTPClient http;
  http.setReuse(true);                       // keep the TLS connection: no new handshake per message
  http.setConnectTimeout(5000);
  http.setTimeout(5000);
  if (!http.begin(tls, STREAM_URL)) return false;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Key", STREAM_DEVICE_KEY);
  int code = http.POST((uint8_t*)body, strlen(body));
  http.end();
  if (code >= 200 && code < 300) { sent_ok++; return true; }
  if (code == 401 || code == 422) {          // wrong key or bad data: retrying will not help
    SG_LOG("# stream: server refused seq %lu (HTTP %d), dropped. Check STREAM_DEVICE_KEY / STREAM_DEVICE_ID\n",
           (unsigned long)m.seq, code);
    send_fail++;
    return true;
  }
  SG_LOG("# stream: send failed seq %lu (%d), will retry\n", (unsigned long)m.seq, code);
  send_fail++;
  return false;
}

static const char* wifiWhy() {
  switch (WiFi.status()) {
    case WL_NO_SSID_AVAIL:   return "network name not found (wrong STREAM_WIFI_SSID, out of range, or 5 GHz only)";
    case WL_CONNECT_FAILED:  return "connection refused (wrong STREAM_WIFI_PASSWORD?)";
    case WL_CONNECTION_LOST: return "connection lost";
    case WL_DISCONNECTED:    return "still trying (if this lasts: wrong password or weak signal)";
    case WL_IDLE_STATUS:     return "starting";
    default:                 return "unknown";
  }
}

static void netTask(void*) {
  WiFiClientSecure tls;
#ifdef STREAM_ROOT_CA
  tls.setCACert(STREAM_ROOT_CA);
#else
  tls.setInsecure();                         // prototype only: encrypted but the server is not verified
#endif
  uint32_t last_hb = millis(), backoff = 1000, last_why = 0;
  bool was_up = false;

  for (;;) {
    bool up = WiFi.status() == WL_CONNECTED;
    if (up != was_up) {
      if (up) SG_LOG("# stream: Wi-Fi up, IP %s, signal %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
      else    SG_LOG("# stream: Wi-Fi down, messages are queued\n");
      was_up = up;
    }
    if (!up && millis() - last_why >= 10000) {   // every 10 s while down: say why
      last_why = millis();
      SG_LOG("# stream: Wi-Fi not connected: %s (%u waiting)\n", wifiWhy(),
             (unsigned)uxQueueMessagesWaiting(q));
    }

    if (millis() - last_hb >= STREAM_HEARTBEAT_MS) {
      last_hb = millis();
      if (uxQueueMessagesWaiting(q) == 0) {
        Msg hb = {MSG_HEARTBEAT, sent_state, sent_trusted, 0, 0, 0, 0, 0};
        enqueue(hb);
      }
    }

    if (held) {                                // the sketch needs the memory for its own HTTPS (voice check-in)
      if (!parked) { tls.stop(); parked = true; }   // free this connection's TLS buffers until released
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    parked = false;

    Msg m;
    if (!up || xQueuePeek(q, &m, pdMS_TO_TICKS(500)) != pdTRUE) {
      vTaskDelay(pdMS_TO_TICKS(up ? 10 : 500));
      continue;
    }
    if (post(tls, m)) {
      xQueueReceive(q, &m, 0);               // done: remove it (FIFO, so it is the one we peeked)
      backoff = 1000;
    } else {
      tls.stop();                            // fresh connection next time
      vTaskDelay(pdMS_TO_TICKS(backoff));
      backoff = min<uint32_t>(backoff * 2, 30000);
    }
  }
}

// ---------------------------------------------------------------- public API

inline void begin() {
  snprintf(boot_id, sizeof(boot_id), "%08lx", (unsigned long)esp_random());
  q = xQueueCreate(STREAM_QUEUE_LEN, sizeof(Msg));
#ifndef STREAM_SKETCH_WIFI
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(STREAM_WIFI_SSID, STREAM_WIFI_PASSWORD);   // non-blocking: the task waits for it
  // ESP32-C3 SuperMini boards have a poorly matched antenna: at full power many fail to join
  // Wi-Fi at all. 8.5 dBm is the usual fix and still reaches across a room or two.
  WiFi.setTxPower(STREAM_WIFI_TX_POWER);
#endif
  // Priority 1, the same as loop(): on the one-core ESP32-C3 the two share the CPU by time
  // slices (a lower priority would starve if loop() never blocks).
#ifdef STREAM_TASK_CORE
  xTaskCreatePinnedToCore(netTask, "sgstream", 8192, nullptr, 1, nullptr, STREAM_TASK_CORE);
#else
  xTaskCreate(netTask, "sgstream", 8192, nullptr, 1, nullptr);
#endif
  SG_LOG("# stream: device %s, boot %s, posting to %s\n", STREAM_DEVICE_ID, boot_id, STREAM_URL);
}

// Call with every 30 s activity result: the level as the watch SHOWS it (0 sleep, 1 sedentary,
// 2 light, 3 mvpa; sleep is already folded into sedentary while SHOW_SLEEP is 0) and whether the
// watch is set up (activityTrusted()). Queues a message only when either one changes.
inline void onLevel(int level, bool trusted) {
  if (level < 0 || level >= N_LEVELS) return;
  int8_t t = trusted ? 1 : 0;
  if (level == sent_state && t == sent_trusted) return;
  sent_state = (int8_t)level;
  sent_trusted = t;
  Msg m = {MSG_ACTIVITY, (int8_t)level, t, 0, 0, 0, 0, 0};
  enqueue(m);
  SG_LOG("# stream: activity level -> %s%s\n", STATE_NAME[level], trusted ? "" : " (not trusted yet)");
}

// Call once per CONFIRMED fall. Sent straight away (no debounce).
// Writes the fall's Firestore id (events/{boot_id}-{seq}, as the ingest service names it) into
// event_id (at least 32 bytes), so the voice check-in can add its result to the same document.
inline void sendFall(float score, float peak_g, float turn_deg, char* event_id = nullptr) {
  Msg m = {MSG_FALL, sent_state, -1, score, peak_g, turn_deg, 0, 0};
  uint32_t seq = enqueue(m);
  if (event_id) snprintf(event_id, 32, "%s-%lu", boot_id, (unsigned long)seq);
  SG_LOG("# stream: fall queued (score %.2f, events/%s-%lu)\n", score, boot_id, (unsigned long)seq);
}

// Nothing waiting to be sent (a message stays in the queue until its POST has finished).
inline bool idle() { return !q || uxQueueMessagesWaiting(q) == 0; }

// hold(true): stop sending and close the TLS connection, so the sketch has the memory for its own HTTPS
// (the watch has room for one TLS handshake at a time). Messages keep queueing; hold(false) sends them.
// Returns once the network task has closed its connection (true), or after timeoutMs (false).
inline bool hold(bool h, uint32_t timeoutMs = 8000) {
  held = h;
  if (!h) return true;
  uint32_t t0 = millis();
  while (!parked && millis() - t0 < timeoutMs) delay(20);
  return parked;
}

inline void printStats() {
  SG_LOG("# stream: sent %lu, failed %lu, dropped %lu, waiting %u\n",
         (unsigned long)sent_ok, (unsigned long)send_fail, (unsigned long)dropped,
         q ? (unsigned)uxQueueMessagesWaiting(q) : 0u);
}

}  // namespace sgstream
