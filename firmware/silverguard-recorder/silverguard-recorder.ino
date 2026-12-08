// SilverGuard RECORDER: test firmware for collecting our own recordings (Obj 4). Not the product watch.
//
// Same sensor, calibration and fall / activity models as firmware/esp32W-models-upgraded (1.2): QMI8658 at 50 Hz with
// the same register settings, the same 6-position calibration (+ gyro sign), today's accel-only pipeline and the V2
// pipeline (shadow), the 30 s activity model. The shared .h files are COPIES of that sketch's and must stay identical
// (tests/test_recorder.py checks it). What is different:
//   - always raw: every sample goes out as "sample_index,micros,ax,ay,az,gx,gy,gz" (as RAW_STREAM 1 does), plus the
//     models' "# result", "# EVENT ..." and "# V2 EVENT ..." lines. A detected fall never stops sampling, plays no
//     alarm and calls nobody: no voice check-in, no cloud stream, no Telegram.
//   - Wi-Fi out through a buffer: the 50 Hz loop writes into a RAM ring and a network task (core 0) sends it to the
//     laptop recorder (TCP 3333, silverguard.local). A slow or dropped link never stops sampling, and up to ~40 s
//     of data is kept and sent after a short dropout.
//   - a test UI on the screen: participant, wrist, pre-flight checks, sessions A-D (evaluation/recorder/protocol.json,
//     built into protocol.h), guided trials with spoken cues, KEEP / REDO, daily-wear activity tags and a "did you
//     fall?" question when a pipeline fires during daily wear.
//   - markers in the stream ("# TRIAL START ...", "# TRIAL GO ...", "# TAG ...", ...) so the laptop can cut the
//     session into trials with exact sample indices (evaluation/recorder).
//   - sound cues play from their own task (core 0), so the "GO" beep never delays a sample.
//
// Laptop:  .venv/Scripts/python.exe -m evaluation.recorder          (README.md in this folder)
// Wi-Fi:   copy wifi_config.example.h to wifi_config.h (git-ignored). Use a phone hotspot, not school Wi-Fi.
// Build:   ESP32S3 Dev Module, USB CDC On Boot: Enabled, Partition Scheme: Huge APP. Libraries: GFX Library for Arduino.

#include <Wire.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ESP_I2S.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include <esp_sntp.h>

#include "fall_features.h"
#include "fall_model.h"     // fall forest + FALL_TRIGGER_G, FALL_PROBA_THRESHOLD, FALL_WIN
#include "har_model.h"      // still / moving forest
#include "watch_setup.h"    // calibration + the activity model's axes
#include "sg_xgb.h"         // activity model: features + XGBoost + live HMM
#include "voice_prompts.h"  // spoken calibration instructions
#include "protocol.h"       // sessions and trials (generated from evaluation/recorder/protocol.json)
#include "trial_prompts.h"  // spoken trial cues (generated)

// a touch button (defined before any function: the Arduino tools put function declarations above the first one)
struct Btn { int16_t x, y, w, h; };

#if __has_include("wifi_config.h")
  #include "wifi_config.h"
#else
  #error "Copy wifi_config.example.h to wifi_config.h and put in your hotspot name and password."
#endif

// ---------------- switches (as in esp32W-models-upgraded; recording needs these values) ----------------
#define SELF_TEST     1
#define ENABLE_TOUCH  1
#define ENABLE_SCREEN 1
#define FALL_STAGE4   0
#define ACTIVITY_MODEL 1
#define LOCKOUT_CONFIRMED_ONLY 0
#define TIME_ZONE     "SGT-8"
#define CAL_VOICE     1
#define FALL_V2_SHADOW 1
#define TOUCH_FLIP_X  0     // 1 if taps land on the mirror-image button (tap LEFT wrist and RIGHT lights up)

#if SELF_TEST
  #include "test_vectors.h"
  #include "sg_xgb_test_vectors.h"
#endif
#if FALL_V2_SHADOW
  #include "fall_v2_test_vectors.h"
#endif

#if ENABLE_SCREEN
  #include <Arduino_GFX_Library.h>
  #define HAS_ARDUINO_GFX 1
#else
  #define HAS_ARDUINO_GFX 0
#endif

const char* FW_VERSION = "silverguard-recorder 1.0 (sensor + models = esp32W-models-upgraded 1.2)";

// ---------------- Wi-Fi link to the laptop recorder: buffered ----------------
const uint16_t TCP_PORT = 3333;
WiFiServer server(TCP_PORT);
WiFiClient client;                       // used by netTask only

uint8_t*          tx_buf  = nullptr;     // ring of text waiting to go to the laptop (loop writes, netTask sends)
uint32_t          tx_size = 0;
volatile uint32_t tx_head = 0, tx_tail = 0;
volatile uint32_t tx_lost_lines = 0;     // lines dropped because the ring was full
volatile bool     tx_overflowed = false; // something was dropped since the last connection
bool              tx_mid_line = false;   // the last byte written was not '\n'
bool              tx_dropping = false;   // dropping the rest of a line that didn't fit
const uint32_t    TX_RESERVE = 512;      // a new line needs this much room, so a started line can always finish

volatile uint8_t  rx_buf[512];           // bytes from the laptop (netTask writes, loop reads)
volatile uint16_t rx_head = 0, rx_tail = 0;

volatile bool     link_up = false;       // a laptop is connected (netTask)
volatile bool     link_new = false;      // a new connection: the loop prints the header
volatile bool     link_discarded = false;// the ring was thrown away at the new connection (it had overflowed)
volatile uint32_t link_count = 0;        // connections so far
bool              rec_hello = false;     // the laptop said "!hello" (it is the recorder, not something else)

static inline uint32_t txUsed() { return (tx_head + tx_size - tx_tail) % tx_size; }

void txWrite(const uint8_t* b, size_t n) {
  if (!tx_buf || n == 0) return;
  if (tx_dropping) {                                  // finish dropping the line that didn't fit
    if (b[n - 1] == '\n') tx_dropping = false;
    return;
  }
  uint32_t free_ = tx_size - 1 - txUsed();
  uint32_t need  = n + (tx_mid_line ? 0 : TX_RESERVE);
  if (free_ < need) {
    tx_lost_lines = tx_lost_lines + 1;
    tx_overflowed = true;
    if (tx_mid_line && free_ >= 1) {                  // close the broken line so the laptop can skip it
      tx_buf[tx_head] = '\n';
      __sync_synchronize();
      tx_head = (tx_head + 1) % tx_size;
    }
    tx_mid_line = false;
    tx_dropping = b[n - 1] != '\n';
    return;
  }
  uint32_t h = tx_head;
  for (size_t i = 0; i < n; i++) { tx_buf[h] = b[i]; h = (h + 1) % tx_size; }
  __sync_synchronize();
  tx_head = h;
  tx_mid_line = b[n - 1] != '\n';
}

class TeeOut : public Print {
 public:
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* b, size_t n) override {
    Serial.write(b, n);
    txWrite(b, n);
    return n;
  }
};
TeeOut Out;

int rxRead() {
  if (rx_tail == rx_head) return -1;
  uint8_t c = rx_buf[rx_tail];
  rx_tail = (rx_tail + 1) % sizeof(rx_buf);
  return c;
}

// core 0: accept the laptop, pass its bytes to the loop, send the ring. All socket work happens here.
void netTask(void*) {
  for (;;) {
    if (server.hasClient()) {
      WiFiClient c = server.accept();
      if (client) client.stop();
      client = c;
      client.setNoDelay(true);
      if (tx_overflowed) {                            // data was lost anyway: start clean with what comes next
        tx_tail = tx_head;
        tx_overflowed = false;
        link_discarded = true;
      }
      link_count = link_count + 1;
      link_new = true;
    }
    bool up = client && client.connected();
    link_up = up;
    if (!up) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
    while (client.available()) {
      int c = client.read();
      if (c < 0) break;
      uint16_t next = (rx_head + 1) % sizeof(rx_buf);
      if (next == rx_tail) break;                     // loop is behind: leave the rest in the socket
      rx_buf[rx_head] = (uint8_t)c;
      rx_head = next;
    }
    uint32_t head = tx_head, tail = tx_tail;
    if (head == tail) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    uint32_t n = head > tail ? head - tail : tx_size - tail;     // contiguous part
    if (n > 1436) n = 1436;
    size_t w = client.write(tx_buf + tail, n);
    if (w > 0) tx_tail = (tail + w) % tx_size;
    else vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// ---------------- audio: ES8311 speaker (no mic needed here) ----------------
const int      I2S_BCLK_PIN = 41;
const int      I2S_WS_PIN   = 45;
const int      I2S_DOUT_PIN = 40;
const int      I2S_DIN_PIN  = 42;
const int      I2S_MCLK_PIN = 16;
const int      PA_EN_PIN    = 46;
const uint8_t  ES8311_ADDR  = 0x18;
const uint32_t AUDIO_RATE   = 16000;
const int      SPEAKER_VOLUME_DEFAULT = 70;
int            speaker_volume = SPEAKER_VOLUME_DEFAULT;
const uint8_t  MIC_GAIN     = 3;
const int16_t  TONE_AMP     = 8000;

I2SClass i2s;
bool     audio_ok = false;

// ---------------- smartwatch hardware pinout ----------------
const int      SDA_PIN       = 15;
const int      SCL_PIN       = 14;
const int      IMU_INT_PIN   = 21;
const int      BTN_BOOT_PIN  = 0;
const int      LCD_CS_PIN    = 12;
const int      LCD_SCK_PIN   = 11;
const int      LCD_D0_PIN    = 4;
const int      LCD_D1_PIN    = 5;
const int      LCD_D2_PIN    = 6;
const int      LCD_D3_PIN    = 7;
const int      LCD_RST_PIN   = 8;
const int      TOUCH_RST_PIN = 9;
const int      TOUCH_INT_PIN = 38;
const int      LCD_WIDTH     = 410;
const int      LCD_HEIGHT    = 502;

const uint32_t I2C_HZ        = 400000;
uint8_t        IMU_ADDR      = 0x6B;
const uint8_t  TOUCH_ADDR    = 0x38;
const uint8_t  PMIC_ADDR     = 0x34;
const uint32_t PERIOD_US     = 20000;     // 50 Hz
const uint32_t STATUS_US     = 10000000;  // status line every 10 s
const uint32_t RATE_HZ       = 1000000UL / PERIOD_US;

const float    ACC_LSB_PER_G    = 2048.0f;
const float    GYRO_LSB_PER_DPS = 16.0f;
const int      HAR_WIN          = 128;
const int      RESULT_EVERY     = 25;
const uint32_t LOCKOUT_SAMPLES  = 5 * 50;

const float    CONFIRM_MIN_TURN_DEG = 20.0f;
const int      PRE_FROM  = -75, PRE_TO  = -25;
const int      POST_FROM =  50, POST_TO = 125;
const int      VEC_RING  = 256;
const float    NO_DIP_ABOVE_G      = 0.85f;
const int      MOTION_FROM = -50;

// QMI8658: identical to esp32W-models-upgraded (the data must come from the same sensor setup)
const uint8_t REG_WHO_AM_I = 0x00;
const uint8_t REG_CTRL1    = 0x02;
const uint8_t REG_CTRL2    = 0x03;
const uint8_t REG_CTRL3    = 0x04;
const uint8_t REG_CTRL5    = 0x06;
const uint8_t REG_CTRL7    = 0x08;
const uint8_t REG_AX_L     = 0x35;
const uint8_t VAL_WHO_AM_I = 0x05;
const uint8_t VAL_CTRL1    = 0x40;
const uint8_t VAL_CTRL2    = 0x36;  // +-16 g, ~125 Hz
const uint8_t VAL_CTRL3    = 0x76;  // +-2048 dps, ~125 Hz
const uint8_t VAL_CTRL5    = 0x77;  // LPF widest mode (~16 Hz)
const uint8_t VAL_CTRL7    = 0x03;

// ---------------- counters ----------------
uint32_t next_time    = 0;
uint32_t sample_index = 0;
uint32_t sent         = 0;
uint32_t dropped      = 0;
uint32_t read_errors  = 0;
uint32_t last_status  = 0;
uint32_t falls        = 0;   // today's pipeline: confirmed falls
uint32_t rejected     = 0;
uint32_t max_model_us = 0;

// ---------------- model state (as esp32W-models-upgraded) ----------------
float    gyro_bias[3] = {0, 0, 0};
float    am_ring[HAR_WIN];
int      ring_pos     = 0;
int      ring_filled  = 0;
int      since_result = 0;
uint32_t lockout_until = 0;
float    vx[VEC_RING], vy[VEC_RING], vz[VEC_RING];
float    amh[VEC_RING];
uint32_t seq = 0;

bool     pending       = false;
uint32_t pend_impact   = 0;
uint32_t pend_index    = 0;
float    pend_pre[3]   = {0, 0, 0};
bool     pend_has_pre  = false;
float    pend_score    = 0, pend_peak = 0;
float    pend_min_g    = 0;

#if FALL_V2_SHADOW
float    gxh[VEC_RING], gyh[VEC_RING], gzh[VEC_RING];
bool     v2_pending    = false;
uint32_t v2_impact     = 0;
uint32_t v2_index      = 0;
float    v2_score      = 0;
uint32_t v2_lockout    = 0;
uint32_t n_v2_cand     = 0, n_v2_fall = 0, n_v2_no = 0;
bool     v1_alarm_waiting = false;
float    v1_wait_turn  = -1.0f;
int8_t   gyro_sign     = 0;
fv2_gs_track gs_tr = {{{0, 0, 0}, {0, 0, 0}}, 0};
uint32_t gs_last_us = 0;
int      gs_votes_pos = 0, gs_votes_neg = 0;
void gsPoll();
#endif
void raiseFallAlarm(float turn);
void onPipelineFall(uint32_t impact_index, const char* which);

float      cal_off[3]  = {ACC_OFFSET_G[0], ACC_OFFSET_G[1], ACC_OFFSET_G[2]};
float      cal_gain[3] = {ACC_GAIN[0], ACC_GAIN[1], ACC_GAIN[2]};
bool       cal_done    = false;
float      cal_worst   = 0;
const uint32_t CAL_HOLD_MS = 3000;
Preferences prefs;
bool       selftest_ok = false;

bool activityTrusted() { return cal_done && AXES_DONE; }

// activity model (30 s windows, core 0), as esp32W-models-upgraded
float    act_x[SG_WIN], act_y[SG_WIN], act_z[SG_WIN];
int      act_n = 0;
float    job_x[SG_WIN], job_y[SG_WIN], job_z[SG_WIN];
uint32_t job_index = 0;
volatile bool     job_busy = false;
TaskHandle_t      act_task = nullptr;
sg_hmm_state      hmm_state;
volatile bool     act_new = false;
volatile int      act_label = -1;
float             act_proba[SG_N_CLASSES] = {0, 0, 0, 0};
volatile uint32_t act_us = 0, act_max_us = 0, act_windows = 0, act_skipped = 0, act_index = 0;

#if HAS_ARDUINO_GFX
Arduino_DataBus *gfx_bus = new Arduino_ESP32QSPI(
    LCD_CS_PIN, LCD_SCK_PIN, LCD_D0_PIN, LCD_D1_PIN, LCD_D2_PIN, LCD_D3_PIN);
Arduino_GFX *gfx = new Arduino_CO5300(
    gfx_bus, LCD_RST_PIN, 0 /* rotation */, LCD_WIDTH, LCD_HEIGHT, 22 /* col offset */, 0, 0, 0);
#endif

// ---------------- I2C helpers ----------------
void writeRegAddr(uint8_t devAddr, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(devAddr);
  Wire.write(reg);
  Wire.write(value);
  Wire.endTransmission();
}

uint8_t readRegAddr(uint8_t devAddr, uint8_t reg) {
  Wire.beginTransmission(devAddr);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(devAddr, (uint8_t)1);
  return Wire.available() ? Wire.read() : 0xFF;
}

void writeReg(uint8_t reg, uint8_t value) { writeRegAddr(IMU_ADDR, reg, value); }
uint8_t readReg(uint8_t reg)              { return readRegAddr(IMU_ADDR, reg); }

void checkReg(const char* name, uint8_t reg, uint8_t expected) {
  uint8_t got = readReg(reg);
  Out.printf("# reg %s (0x%02X) = 0x%02X, expected 0x%02X %s\n",
                name, reg, got, expected, got == expected ? "OK" : "MISMATCH");
}

// ---------------- AXP2101 PMIC ----------------
void initPMIC() {
  uint8_t ldo_en = readRegAddr(PMIC_ADDR, 0x90);
  if (ldo_en != 0xFF) {
    writeRegAddr(PMIC_ADDR, 0x90, ldo_en | 0x3F);
    delay(20);
  }
}

int readBatteryPercent() {
  uint8_t pct = readRegAddr(PMIC_ADDR, 0xA4);
  return (pct <= 100) ? (int)pct : -1;
}

bool batteryCharging() {
  uint8_t st = readRegAddr(PMIC_ADDR, 0x01);
  return st != 0xFF && ((st >> 5) & 0x03) == 0x01;
}

// ---------------- FT3168 touch ----------------
void initTouch() {
#if ENABLE_TOUCH
  pinMode(TOUCH_RST_PIN, OUTPUT);
  pinMode(TOUCH_INT_PIN, INPUT_PULLUP);
  digitalWrite(TOUCH_RST_PIN, LOW);
  delay(10);
  digitalWrite(TOUCH_RST_PIN, HIGH);
  delay(50);
#endif
}

bool readTouch(uint16_t &x, uint16_t &y) {
#if ENABLE_TOUCH
  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(TOUCH_ADDR, (uint8_t)5) != 5) return false;
  uint8_t touches = Wire.read() & 0x0F;
  uint8_t xh = Wire.read(), xl = Wire.read();
  uint8_t yh = Wire.read(), yl = Wire.read();
  if (touches == 0) return false;
  x = ((xh & 0x0F) << 8) | xl;
  y = ((yh & 0x0F) << 8) | yl;
  return true;
#else
  return false;
#endif
}

// a new press (not a held finger), polled at most every 30 ms
bool touchTap(int &x, int &y) {
  static bool was = false;
  static uint32_t last_poll = 0;
  if (millis() - last_poll < 30) return false;
  last_poll = millis();
  uint16_t tx = 0, ty = 0;
  bool now = readTouch(tx, ty);
  bool tap = now && !was;
  was = now;
  if (tap) { x = TOUCH_FLIP_X ? LCD_WIDTH - 1 - tx : tx; y = ty; }
  return tap;
}

// ---------------- ES8311 speaker ----------------
bool es8311Write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}
uint8_t es8311Read(uint8_t reg) { return readRegAddr(ES8311_ADDR, reg); }
uint8_t volumeReg(int vol) { return vol <= 0 ? 0 : (uint8_t)(vol * 256 / 100 - 1); }

void changeVolume(int delta) {
  speaker_volume = constrain(speaker_volume + delta, 0, 100);
  es8311Write(0x32, volumeReg(speaker_volume));
  Preferences p;
  p.begin("sgaudio", false); p.putInt("vol", speaker_volume); p.end();
  Out.printf("# speaker volume %d/100, saved\n", speaker_volume);
}

void loadVolume() {
  Preferences p;
  p.begin("sgaudio", true);
  speaker_volume = p.getInt("vol", SPEAKER_VOLUME_DEFAULT);
  p.end();
}

bool initES8311() {
  bool ok = true;
  ok &= es8311Write(0x00, 0x1F);
  ok &= es8311Write(0x00, 0x00);
  ok &= es8311Write(0x00, 0x80);
  ok &= es8311Write(0x01, 0x3F);
  ok &= es8311Write(0x06, es8311Read(0x06) & ~0x20);
  ok &= es8311Write(0x02, es8311Read(0x02) & 0x07);
  ok &= es8311Write(0x03, 0x10);
  ok &= es8311Write(0x04, 0x10);
  ok &= es8311Write(0x05, 0x00);
  ok &= es8311Write(0x06, (es8311Read(0x06) & 0xE0) | 0x03);
  ok &= es8311Write(0x07, es8311Read(0x07) & 0xC0);
  ok &= es8311Write(0x08, 0xFF);
  ok &= es8311Write(0x00, es8311Read(0x00) & 0xBF);
  ok &= es8311Write(0x09, 0x0C);
  ok &= es8311Write(0x0A, 0x0C);
  ok &= es8311Write(0x0D, 0x01);
  ok &= es8311Write(0x0E, 0x02);
  ok &= es8311Write(0x12, 0x00);
  ok &= es8311Write(0x13, 0x10);
  ok &= es8311Write(0x1C, 0x6A);
  ok &= es8311Write(0x37, 0x08);
  ok &= es8311Write(0x17, 0xC8);
  ok &= es8311Write(0x14, 0x1A);
  ok &= es8311Write(0x32, volumeReg(speaker_volume));
  ok &= es8311Write(0x16, MIC_GAIN);
  return ok;
}

void initAudio() {
  i2s.setPins(I2S_BCLK_PIN, I2S_WS_PIN, I2S_DOUT_PIN, I2S_DIN_PIN, I2S_MCLK_PIN);
  bool i2s_ok = i2s.begin(I2S_MODE_STD, AUDIO_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH);
  pinMode(PA_EN_PIN, OUTPUT);
  digitalWrite(PA_EN_PIN, HIGH);
  bool codec_ok = i2s_ok && initES8311();
  audio_ok = i2s_ok && codec_ok;
  Out.printf("# audio: I2S %s, ES8311 speaker %s\n", i2s_ok ? "OK" : "FAILED", codec_ok ? "OK" : "FAILED");
}

void writeSilenceI2S() {
  if (!audio_ok) return;
  int16_t zeros[256] = {0};
  i2s.write((uint8_t*)zeros, sizeof(zeros));
}

// Used by the LOOP only (boot chime, calibration): keeps following the gyro during calibration.
void playToneI2S(float freqHz, uint32_t durationMs, int16_t amp = TONE_AMP) {
  if (!audio_ok) return;
  const size_t CHUNK = 128;
  int16_t stereo[CHUNK * 2];
  uint32_t total = (AUDIO_RATE * durationMs) / 1000, done = 0;
  float phase = 0.0f, inc = 2.0f * (float)M_PI * freqHz / (float)AUDIO_RATE;
  while (done < total) {
    size_t n = (total - done < CHUNK) ? (total - done) : CHUNK;
    for (size_t i = 0; i < n; i++) {
      int16_t v = (freqHz > 0.0f) ? (int16_t)(sinf(phase) * amp) : 0;
      phase += inc;
      if (phase >= 2.0f * (float)M_PI) phase -= 2.0f * (float)M_PI;
      stereo[2 * i] = stereo[2 * i + 1] = v;
    }
    i2s.write((uint8_t*)stereo, n * 2 * sizeof(int16_t));
    done += n;
#if FALL_V2_SHADOW
    gsPoll();
#endif
  }
  writeSilenceI2S();
}

bool playPrompt(const int16_t* pcm, size_t n) {          // LOOP only (calibration); BOOT cancels
  if (!audio_ok || !CAL_VOICE) return true;
  const size_t CHUNK = 128;
  int16_t stereo[CHUNK * 2 * 2];
  for (size_t i = 0; i < n; i += CHUNK) {
    if (digitalRead(BTN_BOOT_PIN) == LOW) { writeSilenceI2S(); return false; }
    size_t m = n - i < CHUNK ? n - i : CHUNK, k = 0;
    for (size_t j = 0; j < m; j++) {
      int16_t a = pcm[i + j], b = (i + j + 1 < n) ? pcm[i + j + 1] : 0;
      int16_t mid = (int16_t)(((int32_t)a + b) / 2);
      stereo[k++] = a;   stereo[k++] = a;
      stereo[k++] = mid; stereo[k++] = mid;
    }
    i2s.write((uint8_t*)stereo, k * sizeof(int16_t));
#if FALL_V2_SHADOW
    gsPoll();
#endif
  }
  writeSilenceI2S();
  return true;
}
#define PLAY_PROMPT(arr) playPrompt(arr, sizeof(arr) / sizeof(arr[0]))

// ---------------- trial cues: played by audioTask on core 0, never by the loop ----------------
// No I2C and no sensor reads in here (the loop owns the I2C bus). i2s.write blocks this task, not the sampling.
enum { CUE_HOLD = 1, CUE_TICK, CUE_GO, CUE_GETUP, CUE_DONE, CUE_STOPPED, CUE_FALLQ, CUE_CLICK, CUE_KEEP, CUE_REDO, CUE_ERROR };
QueueHandle_t cue_q = nullptr;
volatile bool audio_busy = false;

void cueTone(float freqHz, uint32_t durationMs, int16_t amp = TONE_AMP) {
  const size_t CHUNK = 128;
  int16_t stereo[CHUNK * 2];
  uint32_t total = (AUDIO_RATE * durationMs) / 1000, done = 0;
  float phase = 0.0f, inc = 2.0f * (float)M_PI * freqHz / (float)AUDIO_RATE;
  while (done < total) {
    size_t n = (total - done < CHUNK) ? (total - done) : CHUNK;
    for (size_t i = 0; i < n; i++) {
      int16_t v = (freqHz > 0.0f) ? (int16_t)(sinf(phase) * amp) : 0;
      phase += inc;
      if (phase >= 2.0f * (float)M_PI) phase -= 2.0f * (float)M_PI;
      stereo[2 * i] = stereo[2 * i + 1] = v;
    }
    i2s.write((uint8_t*)stereo, n * 2 * sizeof(int16_t));
    done += n;
  }
}

void cuePrompt(const int16_t* pcm, size_t n) {
  const size_t CHUNK = 128;
  int16_t stereo[CHUNK * 2 * 2];
  for (size_t i = 0; i < n; i += CHUNK) {
    size_t m = n - i < CHUNK ? n - i : CHUNK, k = 0;
    for (size_t j = 0; j < m; j++) {
      int16_t a = pcm[i + j], b = (i + j + 1 < n) ? pcm[i + j + 1] : 0;
      int16_t mid = (int16_t)(((int32_t)a + b) / 2);
      stereo[k++] = a;   stereo[k++] = a;
      stereo[k++] = mid; stereo[k++] = mid;
    }
    i2s.write((uint8_t*)stereo, k * sizeof(int16_t));
  }
}
#define CUE_PROMPT(arr) cuePrompt(arr, sizeof(arr) / sizeof(arr[0]))

void audioTask(void*) {
  uint8_t c;
  for (;;) {
    if (xQueueReceive(cue_q, &c, portMAX_DELAY) != pdTRUE) continue;
    audio_busy = true;
    switch (c) {
      case CUE_HOLD:    CUE_PROMPT(TP_HOLD); break;
      case CUE_TICK:    cueTone(880.0f, 70); break;
      case CUE_GO:      cueTone(1320.0f, 350); break;                         // the sync mark for videos
      case CUE_GETUP:   cueTone(784.0f, 120); cueTone(1047.0f, 160); CUE_PROMPT(TP_GETUP); break;
      case CUE_DONE:    cueTone(784.0f, 120); cueTone(1047.0f, 160); CUE_PROMPT(TP_DONE); break;
      case CUE_STOPPED: cueTone(330.0f, 250); CUE_PROMPT(TP_STOPPED); break;
      case CUE_FALLQ:   cueTone(988.0f, 100); cueTone(0, 60); cueTone(988.0f, 100); CUE_PROMPT(TP_FALLQ); break;
      case CUE_CLICK:   cueTone(1500.0f, 15, 3000); break;
      case CUE_KEEP:    cueTone(660.0f, 90); cueTone(880.0f, 130); break;
      case CUE_REDO:    cueTone(440.0f, 120); cueTone(330.0f, 160); break;
      case CUE_ERROR:   cueTone(220.0f, 300); break;
    }
    int16_t zeros[256] = {0};
    i2s.write((uint8_t*)zeros, sizeof(zeros));
    audio_busy = uxQueueMessagesWaiting(cue_q) > 0;
  }
}

void cue(uint8_t c) {
  if (audio_ok && cue_q) xQueueSend(cue_q, &c, 0);       // never waits: a full queue just drops the cue
}

void waitAudioIdle(uint32_t max_ms) {                    // before the loop plays sound itself (calibration)
  uint32_t t0 = millis();
  while ((audio_busy || (cue_q && uxQueueMessagesWaiting(cue_q))) && millis() - t0 < max_ms) delay(10);
}

// ---------------- clock: Wi-Fi time (NTP), kept in the PCF85063 ----------------
const uint8_t  RTC_ADDR   = 0x51;
volatile bool  ntp_synced = false;

uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }
bool    clockValid()       { return time(nullptr) > 1735689600; }

bool rtcToSystem() {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(0x04);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(RTC_ADDR, (uint8_t)7) != 7) return false;
  uint8_t r[7];
  for (int i = 0; i < 7; i++) r[i] = Wire.read();
  if (r[0] & 0x80) return false;
  struct tm t = {};
  t.tm_sec  = bcd2dec(r[0] & 0x7F); t.tm_min = bcd2dec(r[1] & 0x7F); t.tm_hour = bcd2dec(r[2] & 0x3F);
  t.tm_mday = bcd2dec(r[3] & 0x3F); t.tm_mon = bcd2dec(r[5] & 0x1F) - 1; t.tm_year = bcd2dec(r[6]) + 100;
  t.tm_isdst = -1;
  if (t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1) return false;
  struct timeval tv = {mktime(&t), 0};
  settimeofday(&tv, nullptr);
  return clockValid();
}

void systemToRtc() {
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(0x04);
  Wire.write(dec2bcd(t.tm_sec));
  Wire.write(dec2bcd(t.tm_min));
  Wire.write(dec2bcd(t.tm_hour));
  Wire.write(dec2bcd(t.tm_mday));
  Wire.write((uint8_t)t.tm_wday);
  Wire.write(dec2bcd(t.tm_mon + 1));
  Wire.write(dec2bcd(t.tm_year % 100));
  Wire.endTransmission();
}

void onTimeSync(struct timeval*) { ntp_synced = true; }

void initClock() {
  setenv("TZ", TIME_ZONE, 1);
  tzset();
  rtcToSystem();
  sntp_set_time_sync_notification_cb(onTimeSync);
  configTzTime(TIME_ZONE, "pool.ntp.org", "time.google.com");
}

// "2026-12-09T14:03:22" (local time) or "unset"
const char* isoNow() {
  static char buf[24];
  if (!clockValid()) return "unset";
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &t);
  return buf;
}

// ---------------- QMI8658 ----------------
bool readSample(int16_t v[7]) {
  Wire.beginTransmission(IMU_ADDR);
  Wire.write(REG_AX_L);
  Wire.endTransmission(false);
  if (Wire.requestFrom(IMU_ADDR, (uint8_t)12) != 12) return false;
  const int idx[6] = {0, 1, 2, 4, 5, 6};
  for (int i = 0; i < 6; i++) {
    uint8_t lo = Wire.read();
    uint8_t hi = Wire.read();
    v[idx[i]] = (int16_t)((hi << 8) | lo);
  }
  v[3] = 0;
  return true;
}

// ---------------- recorder state ----------------
enum { SCR_SETUP = 0, SCR_TRIALS, SCR_RUN, SCR_REVIEW, SCR_DAILY, SCR_FALLQ };
const char* SCR_NAME[] = {"setup", "trials", "run", "review", "daily", "fall_question"};
int      scr = SCR_SETUP;
int      participant = 1;                 // 1..99
int      wrist = 0;                       // 0 left, 1 right
int      cur_session = -1;                // index into SG_SESSIONS
int      cur_trial = 0;                   // index into SG_TRIALS
uint8_t  kept[SG_N_TRIALS > 0 ? SG_N_TRIALS : 1];   // KEEPs per trial, this participant (flash)
uint8_t  redos[SG_N_TRIALS > 0 ? SG_N_TRIALS : 1];  // REDOs (RAM only)
uint32_t trial_counter = 0;               // unique trial id, kept in flash

struct {
  uint32_t tid;
  int      trial, rep;
  uint32_t start_idx, go_idx, end_idx;
  int      phase;                         // 0 hold still, 1 after GO
  bool     link_lost;
  uint32_t lost_lines0, link_count0;
  uint32_t ticks_done;
} run;

int      qc_state = 0;                    // review: 0 waiting, 1 ok, 2 warn, 3 bad
char     qc_text[48] = "";
uint32_t review_since_ms = 0;

int      daily_tag = -1;                  // -1 none yet, 0..SG_N_TAGS-1, SG_N_TAGS = watch off
uint32_t daily_start_ms = 0;
uint32_t daily_stop_armed_ms = 0;
uint32_t fallq_event_idx = 0;
uint32_t fallq_since_ms = 0;
uint32_t last_touch_ms = 0;
bool     screen_on = true;
const uint32_t DAILY_SCREEN_OFF_MS = 20000;
const uint32_t FALLQ_TIMEOUT_MS = 120000;

// pre-flight checks
enum { CHK_SELFTEST = 0, CHK_CAL, CHK_GSIGN, CHK_BATT, CHK_REC, CHK_RATE, N_CHK };
bool     chk[N_CHK];
int      batt_pct = -1;
bool     batt_chg = false;
uint32_t rate_bad_until = 0;              // millis(): sampling had a gap recently

bool allReady() { for (int i = 0; i < N_CHK; i++) if (!chk[i]) return false; return true; }
bool recorderReady() { return link_up && rec_hello; }

void loadRecorderPrefs() {
  Preferences p;
  p.begin("sgrec", true);
  participant = p.getInt("part", 1);
  wrist = p.getInt("wrist", 0);
  trial_counter = p.getUInt("tid", 0);
  p.end();
}

void saveRecorderPrefs() {
  Preferences p;
  p.begin("sgrec", false);
  p.putInt("part", participant);
  p.putInt("wrist", wrist);
  p.putUInt("tid", trial_counter);
  p.end();
}

void loadProgress() {
  memset(kept, 0, sizeof(kept));
  memset(redos, 0, sizeof(redos));
  char key[8];
  snprintf(key, sizeof(key), "k%02d", participant);
  Preferences p;
  p.begin("sgprog", true);
  if (p.getBytesLength(key) == sizeof(kept)) p.getBytes(key, kept, sizeof(kept));   // a changed protocol starts at 0
  p.end();
}

void saveProgress() {
  char key[8];
  snprintf(key, sizeof(key), "k%02d", participant);
  Preferences p;
  p.begin("sgprog", false);
  p.putBytes(key, kept, sizeof(kept));
  p.end();
}

const char* sessionTrialName() { return SG_N_TRIALS ? SG_TRIALS[cur_trial].id : "none"; }

// One line the laptop reads to follow the watch (screen, participant, session, trial).
void emitState() {
  Out.printf("# STATE screen=%s p=%02d wrist=%c session=%c trial=%s kept=%d redo=%d time=%s at=%lu\n",
             SCR_NAME[scr], participant, wrist ? 'R' : 'L',
             cur_session >= 0 ? SG_SESSIONS[cur_session].id : '-', cur_session >= 0 && !SG_SESSIONS[cur_session].daily
             ? sessionTrialName() : "-", SG_N_TRIALS ? kept[cur_trial] : 0, SG_N_TRIALS ? redos[cur_trial] : 0,
             isoNow(), (unsigned long)sample_index);
}

// Header: '#' lines at the start of a connection (the laptop saves them)
void printHeader() {
  Out.printf("# firmware: %s\n", FW_VERSION);
  Out.printf("# protocol: %s\n", PROTOCOL_HASH);
  Out.printf("# sensor: QMI8658 (I2C 0x%02X on SDA=%d, SCL=%d), raw int16 counts\n", IMU_ADDR, SDA_PIN, SCL_PIN);
  Out.println("# accel_range: +-16 g");
  Out.println("# accel_lsb_per_g: 2048");
  Out.println("# gyro_range: +-2048 dps");
  Out.println("# gyro_lsb_per_dps: 16.0");
  Out.println("# dlpf: CTRL5=0x77 (accel + gyro LPF, widest mode ~16 Hz), ODR ~125 Hz, read at 50 Hz");
  Out.printf("# sample_rate_hz: %lu\n", RATE_HZ);
  Out.printf("# gyro_bias_dps: %.3f,%.3f,%.3f\n", gyro_bias[0], gyro_bias[1], gyro_bias[2]);
  Out.printf("# calibration: %s, offset_g=%.4f,%.4f,%.4f gain=%.4f,%.4f,%.4f\n",
             cal_done ? "measured on this watch (button), saved in flash" : "NOT DONE (hold BOOT 3 s on the setup screen)",
             cal_off[0], cal_off[1], cal_off[2], cal_gain[0], cal_gain[1], cal_gain[2]);
  Out.printf("# activity axes: %s\n", AXES_DONE ? "measured" : "PLACEHOLDER");
  Out.printf("# models: fall = peak > %.1f g then accel-only forest score >= %.3f, wrist turn > %.0f deg; FALL_STAGE4=%d\n",
             FALL_TRIGGER_G, FALL_PROBA_THRESHOLD, CONFIRM_MIN_TURN_DEG, FALL_STAGE4);
  Out.printf("# self-test: %s\n", selftest_ok ? "all PASS" : "FAILED");
#if FALL_V2_SHADOW
  Out.printf("# V2 shadow pipeline: ON, stage 2 score >= %.4f, confirmation >= %.4f\n", FV2_S2_THRESHOLD, FV2_CF_THRESHOLD);
  Out.printf("# V2 gyro sign: %s\n", gyro_sign > 0 ? "+1 (measured at calibration)" : gyro_sign < 0
             ? "-1 (measured at calibration)" : "NOT MEASURED");
#endif
  Out.println("# result columns: # result,sample_index,har,peak_g,fall_score,fall");
  Out.println("# event lines: # EVENT FALL / # EVENT REJECTED,impact_sample_index,score,peak_g=..,turn_deg=..,min_g_before=..");
  Out.println("# V2 lines: # V2 EVENT FALL|NOT,impact_sample_index,stage2_score,confirm_score,still_std_g=..,moving_frac=..,"
              "impact_dv=..,v_down_gyro=..,drop_gyro_m=..,gyro_after_dps=..,turn_deg=..,gyro_sign=..,today=..");
  Out.println("# activity lines: # EVENT ACTIVITY,last_sample_index,label,p_sleep,p_sedentary,p_light,p_mvpa,compute_us");
  Out.println("# markers: # TRIAL START|GO|STOP|ABORT|KEEP|REDO tid=.., # DAILY START|STOP, # TAG activity=.., "
              "# LABEL fall_question answer=.., # STATE ..., at= is the sample_index of the next sample");
  Out.println("# columns: sample_index,micros,ax,ay,az,gx,gy,gz");
  emitState();
}

// Keep still ~2 s at boot: whatever a still gyro reads is bias.
void calibrateGyro() {
  const int N = 100;
  float sg[3] = {0, 0, 0}, sa = 0, saa = 0;
  int got = 0;
  for (int k = 0; k < N; k++) {
    int16_t v[7];
    if (readSample(v)) {
      for (int a = 0; a < 3; a++) sg[a] += v[4 + a] / GYRO_LSB_PER_DPS;
      float m = sqrtf((float)v[0] * v[0] + (float)v[1] * v[1] + (float)v[2] * v[2]) / ACC_LSB_PER_G;
      sa += m; saa += m * m; got++;
    }
    delay(20);
  }
  if (got < N / 2) { Out.println("# WARNING: gyro calibration failed (read errors), bias = 0"); return; }
  float spread = sqrtf(fmaxf(saa / got - (sa / got) * (sa / got), 0));
  if (spread > 0.02f) { Out.println("# WARNING: moved during gyro calibration, bias = 0 (reset to retry, keep still)"); return; }
  for (int a = 0; a < 3; a++) gyro_bias[a] = sg[a] / got;
}

#if SELF_TEST
void selfTest() {
  float am[TV_WIN], f[FALL_N_FEATURES], proba[2], hf[5];
  int failed = 0;
  for (int w = 0; w < TV_N; w++) {
    for (int i = 0; i < TV_WIN; i++) {
      const float* a = &TV_ACC[(w * TV_WIN + i) * 3];
      am[i] = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    }
    fall_features(am, TV_WIN, f);
    float worst = 0;
    for (int k = 0; k < FALL_N_FEATURES; k++) {
      float ref = TV_FEAT[w * FALL_N_FEATURES + k];
      float err = fabsf(f[k] - ref) / fmaxf(1.0f, fabsf(ref));
      if (err > worst) worst = err;
    }
    fall_model_predict_proba(f, FALL_N_FEATURES, proba, 2);
    bool ok = worst < 1e-3f && fabsf(proba[1] - TV_SCORE[w]) < 1e-4f;
    if (!ok) failed++;
    Out.printf("# self-test fall %-15s features err %.1e, score %.3f (python %.3f)  %s\n",
                  TV_NAME[w], worst, proba[1], TV_SCORE[w], ok ? "PASS" : "FAIL");
  }
  for (int w = 0; w < TV_HAR_N; w++) {
    har_features(&TV_HAR_MAG[w * TV_HAR_WIN], TV_HAR_WIN, hf);
    float hworst = 0;
    for (int k = 0; k < 5; k++) {
      float ref = TV_HAR_FEAT[w * 5 + k];
      float err = fabsf(hf[k] - ref) / fmaxf(1.0f, fabsf(ref));
      if (err > hworst) hworst = err;
    }
    int har = har_model_predict(hf, 5);
    bool ok = hworst < 1e-3f && har == TV_HAR_CLASS[w];
    if (!ok) failed++;
    Out.printf("# self-test still/moving window %d: features err %.1e, class %d (python %d)  %s\n",
                  w, hworst, har, TV_HAR_CLASS[w], ok ? "PASS" : "FAIL");
  }
  float aerr = sg_self_test();
  bool aok = aerr < 1e-3f;
  if (!aok) failed++;
  Out.printf("# self-test activity model: worst probability error %.1e  %s\n", aerr, aok ? "PASS" : "FAIL");
#if FALL_V2_SHADOW
  float v2f, v2p;
  fv2_self_test(&v2f, &v2p);
  bool v2ok = v2f < 5e-3f && v2p < 1e-2f;
  if (!v2ok) failed++;
  Out.printf("# self-test V2 fall pipeline: worst feature error %.1e, worst probability error %.1e  %s\n",
                v2f, v2p, v2ok ? "PASS" : "FAIL");
#endif
  selftest_ok = failed == 0;
  Out.printf("# self-test: %s\n", failed ? "FAILED - device maths does not match Python, do not trust the models" : "all PASS");
}
#endif

// ---------------- activity model task (core 0), as esp32W-models-upgraded ----------------
void activityTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    uint32_t t0 = micros();
    float f[SG_N_FEATURES], p[SG_N_CLASSES];
    sg_features(job_x, job_y, job_z, f);
    sg_predict_proba(f, p);
    int label = sg_hmm_step(&hmm_state, p);
    uint32_t dt = micros() - t0;
    for (int c = 0; c < SG_N_CLASSES; c++) act_proba[c] = p[c];
    act_label = label;
    act_us = dt;
    if (dt > act_max_us) act_max_us = dt;
    act_index = job_index;
    act_windows = act_windows + 1;
    act_new = true;
    job_busy = false;
  }
}

void addActivitySample(const float acc[3]) {
#if ACTIVITY_MODEL
  act_x[act_n] = acc[0]; act_y[act_n] = acc[1]; act_z[act_n] = acc[2];
  if (++act_n < SG_WIN) return;
  act_n = 0;
  if (job_busy || act_task == nullptr) { act_skipped = act_skipped + 1; return; }
  memcpy(job_x, act_x, sizeof(act_x)); memcpy(job_y, act_y, sizeof(act_y)); memcpy(job_z, act_z, sizeof(act_z));
  job_index = sample_index - 1;
  job_busy = true;
  xTaskNotifyGive(act_task);
#endif
}

void reportActivity() {
  if (!act_new) return;
  act_new = false;
  Out.printf("# EVENT ACTIVITY,%lu,%d,%.4f,%.4f,%.4f,%.4f,%lu\n", act_index, act_label,
             act_proba[0], act_proba[1], act_proba[2], act_proba[3], act_us);
}

// ---------------- fall pipelines (identical logic to esp32W-models-upgraded, RAW_STREAM output) ----------------
void runModels() {
  uint32_t t0 = micros();
  float am[HAR_WIN];
  for (int i = 0; i < HAR_WIN; i++) am[i] = am_ring[(ring_pos + i) % HAR_WIN];
  float hf[5];
  har_features(am, HAR_WIN, hf);
  int har = har_model_predict(hf, 5);

  const float* fam = am + (HAR_WIN - FALL_WIN);
  float peak = 0;
  for (int i = 0; i < FALL_WIN; i++) if (fam[i] > peak) peak = fam[i];
  float score = -1.0f;
  bool fall = false;
  if (peak > FALL_TRIGGER_G) {
    float f[FALL_N_FEATURES], proba[2];
    fall_features(fam, FALL_WIN, f);
    fall_model_predict_proba(f, FALL_N_FEATURES, proba, 2);
    score = proba[1];
    fall = score >= FALL_PROBA_THRESHOLD;
  }
  uint32_t dt = micros() - t0;
  if (dt > max_model_us) max_model_us = dt;

  uint32_t newest = sample_index - 1;
  bool new_candidate = fall && !pending && newest >= lockout_until;
  Out.printf("# result,%lu,%d,%.2f,%.3f,%d\n", newest, har, peak, score, fall ? 1 : 0);

  if (new_candidate) {
    int ip = 0;
    for (int i = 1; i < FALL_WIN; i++) if (fam[i] > fam[ip]) ip = i;
    pend_impact = (seq - FALL_WIN) + ip;
    pend_index  = newest - (FALL_WIN - 1) + ip;
    pend_score  = score; pend_peak = peak;
    pending     = true;
    lockout_until = newest + LOCKOUT_SAMPLES;
    int32_t from = (int32_t)pend_impact + PRE_FROM, to = (int32_t)pend_impact + PRE_TO;
    if (from < 0) from = 0;
    pend_has_pre = (to - from) >= 10;
    pend_pre[0] = pend_pre[1] = pend_pre[2] = 0;
    for (int32_t k = from; k < to; k++) {
      pend_pre[0] += vx[k % VEC_RING]; pend_pre[1] += vy[k % VEC_RING]; pend_pre[2] += vz[k % VEC_RING];
    }
    int32_t m0 = (int32_t)pend_impact + MOTION_FROM;
    if (m0 < 0) m0 = 0;
    pend_min_g = 99.0f;
    for (int32_t k = m0; k < (int32_t)pend_impact; k++) {
      if (amh[k % VEC_RING] < pend_min_g) pend_min_g = amh[k % VEC_RING];
    }
  }
#if FALL_V2_SHADOW
  void fv2Step(uint32_t newest);
  fv2Step(newest);
#endif
}

#if FALL_V2_SHADOW
uint32_t v1_last_index = 0xFFFFFFFF;
bool     v1_last_alarm = false;

void fv2Step(uint32_t newest) {
  if (seq < (uint32_t)FALL_WIN) return;
  float cam[FALL_WIN];
  int ip = 0;
  for (int i = 0; i < FALL_WIN; i++) {
    uint32_t k = (seq - FALL_WIN + i) % VEC_RING;
    float x = fv2_clip(vx[k]), y = fv2_clip(vy[k]), z = fv2_clip(vz[k]);
    cam[i] = sqrtf(x * x + y * y + z * z);
    if (cam[i] > cam[ip]) ip = i;
  }
  if (cam[ip] <= FALL_TRIGGER_G) return;
  float f[FALL_N_FEATURES];
  fall_features(cam, FALL_WIN, f);
  float p = fv2_stage2_proba(f);
  if (p < FV2_S2_THRESHOLD || newest < v2_lockout || v2_pending) return;
  v2_pending = true;
  v2_impact  = seq - FALL_WIN + ip;
  v2_index   = newest - (FALL_WIN - 1) + ip;
  v2_score   = p;
  v2_lockout = newest + LOCKOUT_SAMPLES;
  n_v2_cand++;
}

void fv2Confirm(bool data_ok) {
  if (!v2_pending) return;
  if (data_ok && seq < v2_impact + FV2_POST) return;
  v2_pending = false;
  if (!data_ok) {
    Out.printf("# V2 UNDECIDED,%lu,%.3f (data gap)\n", v2_index, v2_score);
  } else {
    static float A[FV2_LEN][3], Gy[FV2_LEN][3];
    int first = v2_impact >= FV2_PRE ? 0 : FV2_PRE - (int)v2_impact;
    for (int i = 0; i < FV2_LEN; i++) {
      if (i < first) { A[i][0] = A[i][1] = A[i][2] = Gy[i][0] = Gy[i][1] = Gy[i][2] = 0; continue; }
      uint32_t k = (v2_impact - FV2_PRE + i) % VEC_RING;
      A[i][0] = fv2_clip(vx[k]); A[i][1] = fv2_clip(vy[k]); A[i][2] = fv2_clip(vz[k]);
      Gy[i][0] = gxh[k]; Gy[i][1] = gyh[k]; Gy[i][2] = gzh[k];
    }
    float phys[FV2_N_PHYS], x[8];
    fv2_physics(A, Gy, first, gyro_sign, phys);
    for (int i = 0; i < FV2_N_PHYS; i++) x[i] = phys[i];
    x[7] = v2_score;
    float p = fv2_confirm_proba(x);
    bool fall = p >= FV2_CF_THRESHOLD;
    if (fall) n_v2_fall++; else n_v2_no++;
    bool same_spike = v1_last_index != 0xFFFFFFFF && (int32_t)(v2_index - v1_last_index) <= 100 &&
                      (int32_t)(v1_last_index - v2_index) <= 100;
    const char* today = !same_spike ? "no candidate" : (v1_last_alarm ? "FALL" : "not a fall");
    Out.printf("# V2 EVENT %s,%lu,%.3f,%.4f,still_std_g=%.4f,moving_frac=%.3f,impact_dv=%.3f,v_down_gyro=%.3f,"
               "drop_gyro_m=%.3f,gyro_after_dps=%.1f,turn_deg=%.1f,gyro_sign=%d,today=%s\n",
               fall ? "FALL" : "NOT", v2_index, v2_score, p, phys[0], phys[1], phys[2], phys[3], phys[4], phys[5],
               phys[6], gyro_sign, today);
    if (fall) onPipelineFall(v2_index, "v2");
  }
  if (v1_alarm_waiting) {
    v1_alarm_waiting = false;
    raiseFallAlarm(v1_wait_turn);
  }
}
#endif

float angleDeg(const float* u, const float* w) {
  float d = u[0] * w[0] + u[1] * w[1] + u[2] * w[2];
  float nu = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]), nw = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
  if (nu < 1e-6f || nw < 1e-6f) return 180.0f;
  float c = d / (nu * nw);
  if (c > 1) c = 1;
  if (c < -1) c = -1;
  return acosf(c) * 57.29578f;
}

void confirmPending(bool data_ok) {
  if (!pending) return;
  if (data_ok && seq < pend_impact + POST_TO) return;
  float turn = -1.0f;
  if (data_ok && pend_has_pre) {
    float post[3] = {0, 0, 0};
    for (uint32_t k = pend_impact + POST_FROM; k < pend_impact + POST_TO; k++) {
      post[0] += vx[k % VEC_RING]; post[1] += vy[k % VEC_RING]; post[2] += vz[k % VEC_RING];
    }
    turn = angleDeg(pend_pre, post);
  }
  pending = false;
  bool no_turn   = turn >= 0 && turn <= CONFIRM_MIN_TURN_DEG;
  bool no_motion = FALL_STAGE4 && data_ok && pend_min_g > NO_DIP_ABOVE_G;
  bool confirmed = !no_turn && !no_motion;
#if FALL_V2_SHADOW
  v1_last_index = pend_index;
  v1_last_alarm = confirmed;
#endif
  if (!confirmed) {
    rejected++;
#if LOCKOUT_CONFIRMED_ONLY
    lockout_until = pend_index + FALL_WIN;
#endif
    Out.printf("# EVENT REJECTED,%lu,%.3f,peak_g=%.2f,turn_deg=%.1f,min_g_before=%.2f\n",
                  pend_index, pend_score, pend_peak, turn, pend_min_g);
    return;
  }
#if FALL_V2_SHADOW
  if (data_ok && v2_pending && (int32_t)(v2_index - pend_index) <= 100 && (int32_t)(pend_index - v2_index) <= 100) {
    v1_alarm_waiting = true;
    v1_wait_turn = turn;
    return;
  }
#endif
  raiseFallAlarm(turn);
}

// Today's pipeline confirmed a fall. The recorder only logs it (no alarm, sampling goes on).
void raiseFallAlarm(float turn) {
  falls++;
  Out.printf("# EVENT FALL,%lu,%.3f,peak_g=%.2f,turn_deg=%.1f,min_g_before=%.2f\n",
                pend_index, pend_score, pend_peak, turn, pend_min_g);
  onPipelineFall(pend_index, "today");
}

// ---------------- screen ----------------
// 410 x 502. Screens are drawn in pieces, ONE piece per sample (each well under 10 ms), so drawing never costs a
// sample (a full-screen fill takes ~40 ms = 2 missed samples). First 8 bands clear the screen, then the pieces.
const uint16_t C_BLACK = 0x0000, C_WHITE = 0xFFFF, C_GREY = 0x8410, C_LIGHT = 0xC618, C_DIM = 0x4208,
               C_GREEN = 0x07E0, C_YELLOW = 0xFFE0, C_RED = 0xF800, C_CYAN = 0x07FF, C_BLUE = 0x0010,
               C_CARD = 0x2104, C_OKGREEN = 0x05E0, C_DKRED = 0xA000, C_ORANGE = 0xFD20, C_SEL = 0x03EF;
const int  N_BANDS = 8;

bool hit(const Btn& b, int x, int y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

// setup
const Btn B_MINUS = {20, 88, 90, 62}, B_PLUS = {300, 88, 90, 62};
const Btn B_LEFT = {20, 158, 180, 46}, B_RIGHT = {210, 158, 180, 46};
const Btn B_SESS[4] = {{10, 360, 192, 62}, {208, 360, 192, 62}, {10, 430, 192, 62}, {208, 430, 192, 62}};
// trials
const Btn B_PREV = {15, 330, 95, 100}, B_START = {120, 330, 170, 100}, B_NEXT = {300, 330, 95, 100};
const Btn B_BACK = {15, 445, 150, 50};
// daily: 2 columns x 4 rows; cells 0..SG_N_TAGS-1 tags, SG_N_TAGS "watch off", the last cell STOP
Btn dailyCell(int i) { return {(int16_t)(10 + (i % 2) * 198), (int16_t)(92 + (i / 2) * 102), 192, 94}; }

int  draw_step = 0;
bool draw_full = true;

int textW(const char* s, int size) { return (int)strlen(s) * 6 * size; }

void printCentered(const char* s, int y, int size, uint16_t fg) {
#if HAS_ARDUINO_GFX
  gfx->setTextSize(size);
  gfx->setTextColor(fg);
  gfx->setCursor((LCD_WIDTH - textW(s, size)) / 2, y);
  gfx->print(s);
#endif
}

void printAt(const char* s, int x, int y, int size, uint16_t fg) {
#if HAS_ARDUINO_GFX
  gfx->setTextSize(size);
  gfx->setTextColor(fg);
  gfx->setCursor(x, y);
  gfx->print(s);
#endif
}

// word-wrap s into lines of at most `cols` characters, starting at y, `lh` pixels apart, max `max_lines`
void printWrapped(const char* s, int y, int size, uint16_t fg, int max_lines) {
  int cols = (LCD_WIDTH - 20) / (6 * size), lh = 8 * size + 6;
  char line[48];
  const char* p = s;
  for (int ln = 0; ln < max_lines && *p; ln++) {
    int len = strlen(p);
    int take = len <= cols ? len : cols;
    if (len > cols) {                                  // break at the last space that fits
      int sp = take;
      while (sp > 0 && p[sp] != ' ') sp--;
      if (sp > 0) take = sp;
    }
    if (take > (int)sizeof(line) - 1) take = sizeof(line) - 1;
    memcpy(line, p, take); line[take] = 0;
    printCentered(line, y + ln * lh, size, fg);
    p += take;
    while (*p == ' ') p++;
  }
}

void drawButton(const Btn& b, const char* l1, const char* l2, uint16_t bg, uint16_t fg, int size1) {
#if HAS_ARDUINO_GFX
  gfx->fillRoundRect(b.x, b.y, b.w, b.h, 14, bg);
  int h1 = 8 * size1, total = l2 ? h1 + 6 + 16 : h1;
  int y = b.y + (b.h - total) / 2;
  gfx->setTextSize(size1);
  gfx->setTextColor(fg);
  gfx->setCursor(b.x + (b.w - textW(l1, size1)) / 2, y);
  gfx->print(l1);
  if (l2) {
    gfx->setTextSize(2);
    gfx->setCursor(b.x + (b.w - textW(l2, 2)) / 2, y + h1 + 6);
    gfx->print(l2);
  }
#endif
}

int  drawn_link = -1, drawn_batt = -2;
bool drawn_chg = false;

int linkState() { return recorderReady() ? 3 : link_up ? 2 : WiFi.status() == WL_CONNECTED ? 1 : 0; }

void drawLink() {
#if HAS_ARDUINO_GFX
  int link = linkState();
  gfx->fillRect(0, 10, 230, 40, C_BLACK);
  uint16_t c = link == 3 ? C_GREEN : link >= 1 ? C_YELLOW : C_GREY;
  gfx->fillCircle(30, 30, 8, c);
  printAt(link == 3 ? "Recorder" : link == 2 ? "Connected?" : link == 1 ? "Wi-Fi only" : "Offline", 46, 23, 2, c);
  drawn_link = link;
#endif
}

void drawBattery() {
#if HAS_ARDUINO_GFX
  const int bx = 330, by = 17, bw = 54, bh = 26;
  gfx->fillRect(230, 10, LCD_WIDTH - 230, 40, C_BLACK);
  uint16_t c = batt_pct < 0 ? C_GREY : batt_chg ? C_CYAN : batt_pct <= 15 ? C_RED : batt_pct < 30 ? C_YELLOW : C_GREEN;
  gfx->drawRoundRect(bx, by, bw, bh, 5, C_WHITE);
  gfx->fillRect(bx + bw, by + 8, 4, bh - 16, C_WHITE);
  if (batt_pct > 0) gfx->fillRect(bx + 3, by + 3, (bw - 6) * batt_pct / 100, bh - 6, c);
  char t[8];
  if (batt_pct < 0) strcpy(t, "--%"); else snprintf(t, sizeof(t), "%s%d%%", batt_chg ? "+" : "", batt_pct);
  printAt(t, bx - 10 - textW(t, 2), by + 5, 2, c);
  drawn_batt = batt_pct; drawn_chg = batt_chg;
#endif
}

// ---- setup screen ----
int  drawn_part = -1, drawn_wrist = -1, drawn_ready = -1, drawn_batt_row = -2;
int8_t drawn_chk[N_CHK];

const char* CHK_OK[N_CHK]  = {"Self-test passed", "Calibrated", "Gyro sign measured", "Battery ok", "Recorder connected", "50 Hz, no gaps"};
const char* CHK_BAD[N_CHK] = {"Self-test FAILED", "Not calibrated (BOOT 3s)", "Gyro sign: calibrate", "Battery low: charge",
                              "Recorder not connected", "Sampling gaps"};

void drawSetupPart() {
#if HAS_ARDUINO_GFX
  gfx->fillRect(115, 88, 180, 62, C_BLACK);
  char t[8];
  snprintf(t, sizeof(t), "P%02d", participant);
  printCentered(t, 96, 6, C_WHITE);
  drawn_part = participant;
#endif
}

char drawn_ip[16] = "?";

const char* ipText() {
  static char ip[16];
  if (WiFi.status() != WL_CONNECTED) return "no Wi-Fi";
  snprintf(ip, sizeof(ip), "%s", WiFi.localIP().toString().c_str());
  return ip;
}

void drawSetupTitle() {                                  // the IP, in case silverguard.local doesn't resolve
#if HAS_ARDUINO_GFX
  gfx->fillRect(0, 56, LCD_WIDTH, 26, C_BLACK);
  char buf[40];
  snprintf(buf, sizeof(buf), "%s  BOOT 3s=calibrate", ipText());
  printCentered(buf, 62, 2, C_GREY);
  snprintf(drawn_ip, sizeof(drawn_ip), "%s", ipText());
#endif
}

void drawSetupWrist() {
  drawButton(B_LEFT, "LEFT wrist", nullptr, wrist == 0 ? C_SEL : C_CARD, C_WHITE, 2);
  drawButton(B_RIGHT, "RIGHT wrist", nullptr, wrist == 1 ? C_SEL : C_CARD, C_WHITE, 2);
  drawn_wrist = wrist;
}

void drawCheckRow(int i) {
#if HAS_ARDUINO_GFX
  int y = 214 + i * 23;
  gfx->fillRect(0, y, LCD_WIDTH, 22, C_BLACK);
  printAt(chk[i] ? "OK" : "--", 30, y + 3, 2, chk[i] ? C_GREEN : C_RED);
  char t[40];
  if (i == CHK_BATT && batt_pct >= 0) snprintf(t, sizeof(t), "%s (%d%%%s)", chk[i] ? "Battery" : "Battery low", batt_pct,
                                               batt_chg ? ", charging" : "");
  else snprintf(t, sizeof(t), "%s", chk[i] ? CHK_OK[i] : CHK_BAD[i]);
  printAt(t, 70, y + 3, 2, chk[i] ? C_LIGHT : C_ORANGE);
  drawn_chk[i] = chk[i];
  if (i == CHK_BATT) drawn_batt_row = batt_pct;
#endif
}

void drawSessionButton(int i) {
  if (i >= SG_N_SESSIONS) return;
  char l1[16];
  snprintf(l1, sizeof(l1), "Session %c", SG_SESSIONS[i].id);
  bool ready = allReady();
  drawButton(B_SESS[i], l1, SG_SESSIONS[i].name, ready ? C_BLUE : C_DIM, ready ? C_WHITE : C_GREY, 2);
}

bool drawSetupPiece(int k) {
  switch (k) {
    case 0: drawLink(); return true;
    case 1: drawBattery(); return true;
    case 2: drawSetupTitle(); return true;
    case 3: drawButton(B_MINUS, "-", nullptr, C_CARD, C_WHITE, 5); return true;
    case 4: drawSetupPart(); return true;
    case 5: drawButton(B_PLUS, "+", nullptr, C_CARD, C_WHITE, 5); return true;
    case 6: drawSetupWrist(); return true;
  }
  if (k >= 7 && k < 7 + N_CHK) { drawCheckRow(k - 7); return true; }
  if (k >= 7 + N_CHK && k < 7 + N_CHK + 4) {
    drawSessionButton(k - 7 - N_CHK);
    if (k == 7 + N_CHK + 3) drawn_ready = allReady();
    return true;
  }
  return false;
}

bool updateSetup() {                                     // one changed element per call
  if (strcmp(drawn_ip, ipText()) != 0) { drawSetupTitle(); return true; }
  if (drawn_part != participant) { drawSetupPart(); return true; }
  if (drawn_wrist != wrist) { drawSetupWrist(); return true; }
  for (int i = 0; i < N_CHK; i++) if (drawn_chk[i] != (int8_t)chk[i] || (i == CHK_BATT && drawn_batt_row != batt_pct)) {
    drawCheckRow(i);
    return true;
  }
  int r = allReady();
  if (drawn_ready != r) { for (int i = 0; i < 4; i++) drawSessionButton(i); drawn_ready = r; return true; }
  return false;
}

// ---- trials screen ----
void drawTrialsStart() {
  bool ready = allReady();
  drawButton(B_START, "START", nullptr, ready ? C_OKGREEN : C_DIM, ready ? C_WHITE : C_GREY, 4);
#if HAS_ARDUINO_GFX
  gfx->fillRect(170, 445, 240, 50, C_BLACK);
  if (!ready) {                                          // the first failing check, beside BACK (19 characters a line)
    for (int i = 0; i < N_CHK; i++) if (!chk[i]) {
      char a[20], b[20];
      const char* s = CHK_BAD[i];
      int n = strlen(s), cut = n <= 19 ? n : 19;
      if (n > 19) { while (cut > 0 && s[cut] != ' ') cut--; if (cut == 0) cut = 19; }
      snprintf(a, sizeof(a), "%.*s", cut, s);
      snprintf(b, sizeof(b), "%s", s[cut] == ' ' ? s + cut + 1 : s + cut);
      printAt(a, 175, 450, 2, C_ORANGE);
      printAt(b, 175, 472, 2, C_ORANGE);
      break;
    }
  }
#endif
  drawn_ready = ready;
}

bool drawTrialsPiece(int k) {
  const SgSession& s = SG_SESSIONS[cur_session];
  const SgTrial& t = SG_TRIALS[cur_trial];
  char buf[48];
  switch (k) {
    case 0: drawLink(); return true;
    case 1: drawBattery(); return true;
    case 2:
      snprintf(buf, sizeof(buf), "P%02d %s  %c %s", participant, wrist ? "RIGHT" : "LEFT", s.id, s.name);
      printCentered(buf, 60, 2, C_LIGHT);
      return true;
    case 3:
      snprintf(buf, sizeof(buf), "Trial %d of %d", cur_trial - s.first + 1, s.n);
      printCentered(buf, 84, 2, C_GREY);
      return true;
    case 4: {
      int size = 4;
      while (size > 2 && textW(t.label, size) > LCD_WIDTH - 20) size--;
      printCentered(t.label, 112, size, C_WHITE);
      return true;
    }
    case 5: printWrapped(t.hint, 162, 2, C_LIGHT, 3); return true;
    case 6:
      if (kept[cur_trial] >= t.repeats) snprintf(buf, sizeof(buf), "Done %d of %d", kept[cur_trial], t.repeats);
      else snprintf(buf, sizeof(buf), "Repeat %d of %d", kept[cur_trial] + 1, t.repeats);
      printCentered(buf, 254, 3, kept[cur_trial] >= t.repeats ? C_GREEN : C_YELLOW);
      return true;
    case 7:
      snprintf(buf, sizeof(buf), "kept %d   redo %d", kept[cur_trial], redos[cur_trial]);
      printCentered(buf, 292, 2, C_GREY);
      return true;
    case 8: drawButton(B_PREV, "<", nullptr, C_CARD, C_WHITE, 5); return true;
    case 9: drawTrialsStart(); return true;
    case 10: drawButton(B_NEXT, ">", nullptr, C_CARD, C_WHITE, 5); return true;
    case 11: drawButton(B_BACK, "BACK", nullptr, C_CARD, C_WHITE, 3); return true;
  }
  return false;
}

bool updateTrials() {
  if (drawn_ready != (int)allReady()) { drawTrialsStart(); return true; }
  return false;
}

// ---- run screen ----
int drawn_phase = -1, drawn_count = -1;

int runCountdown() {
  uint32_t target = run.phase == 0 ? run.go_idx : run.end_idx;
  return sample_index >= target ? 0 : (int)((target - sample_index + RATE_HZ - 1) / RATE_HZ);
}

void drawRunPhase() {
#if HAS_ARDUINO_GFX
  gfx->fillRect(0, 140, LCD_WIDTH, 50, C_BLACK);
  if (run.phase == 0) printCentered("HOLD STILL", 146, 5, C_YELLOW);
  else printCentered("GO!", 146, 5, C_GREEN);
  drawn_phase = run.phase;
#endif
}

void drawRunCount() {
#if HAS_ARDUINO_GFX
  int c = runCountdown();
  char t[8];
  snprintf(t, sizeof(t), "%d", c);
  gfx->fillRect(0, 205, LCD_WIDTH, 100, C_BLACK);
  printCentered(t, 210, 12, run.phase == 0 ? C_WHITE : C_LIGHT);
  drawn_count = c;
#endif
}

bool drawRunPiece(int k) {
  const SgTrial& t = SG_TRIALS[run.trial];
  char buf[40];
  switch (k) {
    case 0: drawLink(); return true;
    case 1: drawBattery(); return true;
    case 2: {
      snprintf(buf, sizeof(buf), "%s  (%d)", t.label, run.rep);
      int size = 3;
      while (size > 2 && textW(buf, size) > LCD_WIDTH - 20) size--;
      printCentered(buf, 80, size, C_LIGHT);
      return true;
    }
    case 3: drawRunPhase(); return true;
    case 4: drawRunCount(); return true;
    case 5: printWrapped(t.hint, 330, 2, C_GREY, 3); return true;
    case 6: printCentered("hold BOOT 1 s to stop", 470, 2, C_DIM); return true;
  }
  return false;
}

bool updateRun() {
  if (drawn_phase != run.phase) { drawRunPhase(); return true; }
  if (drawn_count != runCountdown()) { drawRunCount(); return true; }
  return false;
}

// ---- review screen ----
int drawn_qc = -1;

void drawReviewQc() {
#if HAS_ARDUINO_GFX
  gfx->fillRect(0, 236, LCD_WIDTH, 60, C_BLACK);
  if (run.link_lost) {
    printCentered("LINK LOST: REDO", 242, 3, C_RED);
    printCentered("the laptop missed some data", 274, 2, C_ORANGE);
  } else if (qc_state == 0) {
    printCentered("Laptop checking...", 252, 2, C_GREY);
  } else {
    printCentered(qc_state == 1 ? "CHECK OK" : qc_state == 2 ? "CHECK: WARNING" : "CHECK: REDO", 242, 3,
                  qc_state == 1 ? C_GREEN : qc_state == 2 ? C_YELLOW : C_RED);
    printWrapped(qc_text, 274, 2, C_LIGHT, 1);
  }
  drawn_qc = qc_state;
#endif
}

bool drawReviewPiece(int k) {
#if HAS_ARDUINO_GFX
  char buf[40];
  switch (k) {
    case 0: drawLink(); return true;
    case 1: drawBattery(); return true;
    case 2:
      gfx->fillRect(0, 56, LCD_WIDTH, 176, C_OKGREEN);
      printCentered("KEEP", 100, 7, C_WHITE);
      snprintf(buf, sizeof(buf), "%s  (%d)", SG_TRIALS[run.trial].label, run.rep);
      printCentered(buf, 180, 2, C_WHITE);
      return true;
    case 3: drawReviewQc(); return true;
    case 4:
      gfx->fillRect(0, 300, LCD_WIDTH, LCD_HEIGHT - 300, C_DKRED);
      printCentered("REDO", 360, 7, C_WHITE);
      printCentered("the data is kept, marked bad", 440, 2, C_WHITE);
      return true;
  }
#endif
  return false;
}

bool updateReview() {
  if (drawn_qc != qc_state) { drawReviewQc(); return true; }
  return false;
}

// ---- daily screen ----
int drawn_tag = -2, drawn_min = -1, drawn_stop = -1;

void drawDailyCell(int i) {
  if (i < SG_N_TAGS) {
    char l[16];
    snprintf(l, sizeof(l), "%s", SG_TAGS[i]);
    for (char* p = l; *p; p++) *p = toupper(*p);
    drawButton(dailyCell(i), l, nullptr, daily_tag == i ? C_SEL : C_CARD, C_WHITE, 3);
  } else if (i == SG_N_TAGS) {
    drawButton(dailyCell(i), "WATCH OFF", nullptr, daily_tag == SG_N_TAGS ? C_ORANGE : C_CARD, C_WHITE, 3);
  } else {
    bool armed = daily_stop_armed_ms && millis() - daily_stop_armed_ms < 3000;
    drawButton(dailyCell(i), armed ? "TAP AGAIN" : "STOP", armed ? "to stop" : nullptr, C_DKRED, C_WHITE, 3);
  }
}

void drawDailyHeader() {
#if HAS_ARDUINO_GFX
  gfx->fillRect(0, 56, LCD_WIDTH, 30, C_BLACK);
  int m = (millis() - daily_start_ms) / 60000;
  char buf[48];
  snprintf(buf, sizeof(buf), "DAILY  P%02d %s  %d:%02d", participant, wrist ? "RIGHT" : "LEFT", m / 60, m % 60);
  printCentered(buf, 60, 2, C_LIGHT);
  drawn_min = m;
#endif
}

bool drawDailyPiece(int k) {
  switch (k) {
    case 0: drawLink(); return true;
    case 1: drawBattery(); return true;
    case 2: drawDailyHeader(); return true;
  }
  int cells = SG_N_TAGS + 2;
  if (k >= 3 && k < 3 + cells) { drawDailyCell(k - 3); if (k == 2 + cells) drawn_tag = daily_tag; return true; }
  return false;
}

bool updateDaily() {
  if (drawn_tag != daily_tag) {                          // redraw every cell (one at a time over the next passes)
    draw_full = true; draw_step = N_BANDS + 3;
    drawn_tag = daily_tag;
    return false;
  }
  bool armed = daily_stop_armed_ms && millis() - daily_stop_armed_ms < 3000;
  if (drawn_stop != (int)armed) { drawDailyCell(SG_N_TAGS + 1); drawn_stop = armed; return true; }
  if (drawn_min != (int)((millis() - daily_start_ms) / 60000)) { drawDailyHeader(); return true; }
  return false;
}

// ---- fall question ----
bool drawFallqPiece(int k) {
#if HAS_ARDUINO_GFX
  switch (k) {
    case 0: drawLink(); return true;
    case 1: drawBattery(); return true;
    case 2:
      gfx->fillRect(0, 56, LCD_WIDTH, 196, C_OKGREEN);
      printCentered("NO", 96, 7, C_WHITE);
      printCentered("I didn't fall", 170, 3, C_WHITE);
      return true;
    case 3:
      gfx->fillRect(0, 252, LCD_WIDTH, LCD_HEIGHT - 252, C_DKRED);
      printCentered("YES", 300, 7, C_WHITE);
      printCentered("I fell", 372, 3, C_WHITE);
      printCentered("Did you fall just now?", 440, 2, C_WHITE);
      return true;
  }
#endif
  return false;
}

void showScreen(int s) {
  scr = s;
  draw_step = 0;
  draw_full = true;
  drawn_phase = drawn_count = drawn_qc = drawn_min = drawn_stop = -1;
  drawn_tag = -2;
#if HAS_ARDUINO_GFX
  if (!screen_on) { gfx->displayOn(); screen_on = true; }
#endif
  last_touch_ms = millis();
  emitState();
}

// One piece per call, called right after a sample.
void uiTick() {
#if HAS_ARDUINO_GFX
  if (!screen_on) return;
  if (draw_full) {
    if (draw_step < N_BANDS) {
      int h = (LCD_HEIGHT + N_BANDS - 1) / N_BANDS;
      gfx->fillRect(0, draw_step * h, LCD_WIDTH, h, C_BLACK);
      draw_step++;
      return;
    }
    int k = draw_step - N_BANDS;
    bool more = false;
    switch (scr) {
      case SCR_SETUP:  more = drawSetupPiece(k); break;
      case SCR_TRIALS: more = drawTrialsPiece(k); break;
      case SCR_RUN:    more = drawRunPiece(k); break;
      case SCR_REVIEW: more = drawReviewPiece(k); break;
      case SCR_DAILY:  more = drawDailyPiece(k); break;
      case SCR_FALLQ:  more = drawFallqPiece(k); break;
    }
    draw_step++;
    if (!more) { draw_full = false; if (scr == SCR_SETUP) drawn_ready = allReady(); }
    return;
  }
  if (drawn_link != linkState()) { drawLink(); return; }
  if (drawn_batt != batt_pct || drawn_chg != batt_chg) { drawBattery(); return; }
  switch (scr) {
    case SCR_SETUP:  updateSetup(); break;
    case SCR_TRIALS: updateTrials(); break;
    case SCR_RUN:    updateRun(); break;
    case SCR_REVIEW: updateReview(); break;
    case SCR_DAILY:  updateDaily(); break;
  }
#endif
}

// ---------------- recorder actions ----------------
void selectSession(int i) {
  if (i < 0 || i >= SG_N_SESSIONS) return;
  if (!allReady()) { cue(CUE_ERROR); return; }
  cur_session = i;
  const SgSession& s = SG_SESSIONS[i];
  if (s.daily) {
    daily_tag = -1;
    daily_start_ms = millis();
    daily_stop_armed_ms = 0;
    Out.printf("# DAILY START p=%02d wrist=%c time=%s at=%lu\n", participant, wrist ? 'R' : 'L', isoNow(),
               (unsigned long)sample_index);
    showScreen(SCR_DAILY);
    return;
  }
  if (s.n == 0) return;
  cur_trial = s.first;                                   // the first trial not finished yet
  for (int t = s.first; t < s.first + s.n; t++) if (kept[t] < SG_TRIALS[t].repeats) { cur_trial = t; break; }
  showScreen(SCR_TRIALS);
}

void moveTrial(int d) {
  const SgSession& s = SG_SESSIONS[cur_session];
  cur_trial = s.first + ((cur_trial - s.first + d + s.n) % s.n);
  showScreen(SCR_TRIALS);
}

void startTrial() {
  if (scr != SCR_TRIALS) return;
  if (!allReady()) { cue(CUE_ERROR); return; }
  const SgTrial& t = SG_TRIALS[cur_trial];
  trial_counter++;
  saveRecorderPrefs();
  run.tid = trial_counter;
  run.trial = cur_trial;
  run.rep = kept[cur_trial] + 1;
  run.start_idx = sample_index;
  run.go_idx = run.start_idx + t.pre_s * RATE_HZ;
  run.end_idx = run.go_idx + t.main_s * RATE_HZ;
  run.phase = 0;
  run.link_lost = false;
  run.lost_lines0 = tx_lost_lines;
  run.link_count0 = link_count;
  run.ticks_done = 0;
  qc_state = 0;
  qc_text[0] = 0;
  Out.printf("# TRIAL START tid=%lu p=%02d wrist=%c session=%c trial=%s rep=%d kind=%s pre_s=%u main_s=%u "
             "go_at=%lu stop_at=%lu time=%s at=%lu\n",
             (unsigned long)run.tid, participant, wrist ? 'R' : 'L', SG_SESSIONS[cur_session].id, t.id, run.rep,
             t.kind == TK_FALL ? "fall" : t.kind == TK_NONFALL ? "nonfall" : "check", t.pre_s, t.main_s,
             (unsigned long)run.go_idx, (unsigned long)run.end_idx, isoNow(), (unsigned long)run.start_idx);
  cue(CUE_HOLD);
  showScreen(SCR_RUN);
}

void abortTrial(const char* why) {
  if (scr != SCR_RUN) return;
  Out.printf("# TRIAL ABORT tid=%lu reason=%s at=%lu\n", (unsigned long)run.tid, why, (unsigned long)sample_index);
  cue(CUE_STOPPED);
  showScreen(SCR_TRIALS);
}

// called after every sample while a trial runs
void runTick() {
  if (scr != SCR_RUN) return;
  if (!link_up || tx_lost_lines != run.lost_lines0 || link_count != run.link_count0) run.link_lost = true;
  if (run.phase == 0) {
    for (uint32_t k = 3; k >= 1; k--) {                // ticks 3, 2, 1 s before GO
      uint32_t at = run.go_idx - k * RATE_HZ;
      if (run.ticks_done < 4 - k && sample_index >= at && at > run.start_idx) { run.ticks_done = 4 - k; cue(CUE_TICK); }
    }
    if (sample_index >= run.go_idx) {
      run.phase = 1;
      Out.printf("# TRIAL GO tid=%lu at=%lu\n", (unsigned long)run.tid, (unsigned long)sample_index);
      cue(CUE_GO);
    }
    return;
  }
  if (sample_index >= run.end_idx) {
    Out.printf("# TRIAL STOP tid=%lu link_ok=%d at=%lu\n", (unsigned long)run.tid, run.link_lost ? 0 : 1,
               (unsigned long)sample_index);
    cue(SG_TRIALS[run.trial].end == TE_GETUP ? CUE_GETUP : CUE_DONE);
    review_since_ms = millis();
    showScreen(SCR_REVIEW);
  }
}

void reviewAnswer(bool keep) {
  if (scr != SCR_REVIEW) return;
  const SgTrial& t = SG_TRIALS[run.trial];
  if (keep) {
    Out.printf("# TRIAL KEEP tid=%lu at=%lu\n", (unsigned long)run.tid, (unsigned long)sample_index);
    if (kept[run.trial] < 255) kept[run.trial]++;
    saveProgress();
    cue(CUE_KEEP);
    if (kept[run.trial] >= t.repeats) {                  // done: go to the next unfinished trial of the session
      const SgSession& s = SG_SESSIONS[cur_session];
      for (int d = 1; d <= s.n; d++) {
        int c = s.first + ((run.trial - s.first + d) % s.n);
        if (kept[c] < SG_TRIALS[c].repeats) { cur_trial = c; break; }
      }
    }
  } else {
    Out.printf("# TRIAL REDO tid=%lu reason=%s at=%lu\n", (unsigned long)run.tid,
               run.link_lost ? "link_lost" : qc_state == 3 ? "check_failed" : "user", (unsigned long)sample_index);
    if (redos[run.trial] < 255) redos[run.trial]++;
    cue(CUE_REDO);
  }
  showScreen(SCR_TRIALS);
}

void setTag(int tag) {
  daily_tag = tag;
  Out.printf("# TAG activity=%s time=%s at=%lu\n", tag < SG_N_TAGS ? SG_TAGS[tag] : "watch_off", isoNow(),
             (unsigned long)sample_index);
  cue(CUE_CLICK);
}

void stopDaily() {
  Out.printf("# DAILY STOP time=%s at=%lu\n", isoNow(), (unsigned long)sample_index);
  cue(CUE_DONE);
  cur_session = -1;
  showScreen(SCR_SETUP);
}

// A pipeline confirmed a fall. During daily wear, ask the wearer (labels real-life false alarms).
void onPipelineFall(uint32_t impact_index, const char* which) {
  if (scr == SCR_FALLQ) return;                          // already asking about this one
  if (scr != SCR_DAILY) return;
  fallq_event_idx = impact_index;
  fallq_since_ms = millis();
  Out.printf("# LABEL fall_question asked by=%s event_at=%lu time=%s at=%lu\n", which, (unsigned long)impact_index,
             isoNow(), (unsigned long)sample_index);
  cue(CUE_FALLQ);
  showScreen(SCR_FALLQ);
}

void fallAnswer(const char* answer) {
  Out.printf("# LABEL fall_question answer=%s event_at=%lu time=%s at=%lu\n", answer, (unsigned long)fallq_event_idx,
             isoNow(), (unsigned long)sample_index);
  cue(CUE_CLICK);
  showScreen(SCR_DAILY);
}

void handleTap(int x, int y) {
  last_touch_ms = millis();
  Out.printf("# tap x=%d y=%d screen=%s at=%lu\n", x, y, SCR_NAME[scr], (unsigned long)sample_index);
#if HAS_ARDUINO_GFX
  if (!screen_on) { gfx->displayOn(); screen_on = true; showScreen(scr); return; }   // the waking tap does nothing else
#endif
  switch (scr) {
    case SCR_SETUP:
      if (hit(B_MINUS, x, y)) { participant = participant > 1 ? participant - 1 : 99; }
      else if (hit(B_PLUS, x, y)) { participant = participant < 99 ? participant + 1 : 1; }
      else if (hit(B_LEFT, x, y)) wrist = 0;
      else if (hit(B_RIGHT, x, y)) wrist = 1;
      else {
        for (int i = 0; i < 4 && i < SG_N_SESSIONS; i++) if (hit(B_SESS[i], x, y)) { selectSession(i); return; }
        return;
      }
      cue(CUE_CLICK);
      saveRecorderPrefs();
      loadProgress();
      emitState();
      break;
    case SCR_TRIALS:
      if (hit(B_START, x, y)) startTrial();
      else if (hit(B_PREV, x, y)) { cue(CUE_CLICK); moveTrial(-1); }
      else if (hit(B_NEXT, x, y)) { cue(CUE_CLICK); moveTrial(+1); }
      else if (hit(B_BACK, x, y)) { cue(CUE_CLICK); cur_session = -1; showScreen(SCR_SETUP); }
      break;
    case SCR_RUN:
      break;                                             // touches ignored while recording (the mat presses it)
    case SCR_REVIEW:
      if (millis() - review_since_ms < 1000) break;      // no accidental answer right after the trial
      if (y < 232) reviewAnswer(true);
      else if (y >= 300) reviewAnswer(false);
      break;
    case SCR_DAILY:
      for (int i = 0; i < SG_N_TAGS + 2; i++) {
        if (!hit(dailyCell(i), x, y)) continue;
        if (i <= SG_N_TAGS) { setTag(i); break; }
        if (daily_stop_armed_ms && millis() - daily_stop_armed_ms < 3000) stopDaily();
        else { daily_stop_armed_ms = millis(); cue(CUE_CLICK); }
        break;
      }
      break;
    case SCR_FALLQ:
      if (y < 252) fallAnswer("no_fall"); else fallAnswer("fell");
      break;
  }
}

// laptop commands: "!hello", "!qc <tid> ok|warn|bad <text>", "!start", "!abort", "!keep", "!redo", "!next", "!prev"
void handleLine(char* line) {
  if (strcmp(line, "!hello") == 0) {
    rec_hello = true;
    Out.println("# rec: hello from the laptop recorder");
    printHeader();
  } else if (strncmp(line, "!qc ", 4) == 0) {
    unsigned long tid = 0;
    char verdict[8] = "";
    int used = 0;
    if (sscanf(line + 4, "%lu %7s %n", &tid, verdict, &used) >= 2 && tid == run.tid) {
      qc_state = strcmp(verdict, "ok") == 0 ? 1 : strcmp(verdict, "warn") == 0 ? 2 : 3;
      strncpy(qc_text, used ? line + 4 + used : "", sizeof(qc_text) - 1);
      qc_text[sizeof(qc_text) - 1] = 0;
    }
  } else if (strcmp(line, "!start") == 0) startTrial();
  else if (strcmp(line, "!abort") == 0) abortTrial("laptop");
  else if (strcmp(line, "!keep") == 0) reviewAnswer(true);
  else if (strcmp(line, "!redo") == 0) reviewAnswer(false);
  else if (strcmp(line, "!next") == 0 && scr == SCR_TRIALS) moveTrial(+1);
  else if (strcmp(line, "!prev") == 0 && scr == SCR_TRIALS) moveTrial(-1);
  else Out.printf("# rec: unknown command '%s'\n", line);
}

void updateChecks() {
  static uint32_t last = 0, last_batt = 0, last_bad = 0;
  if (millis() - last < 500) return;
  last = millis();
  if (last_batt == 0 || millis() - last_batt >= 10000) {
    last_batt = millis() | 1;
    batt_pct = readBatteryPercent();
    batt_chg = batteryCharging();
  }
  if (dropped + read_errors != last_bad) { last_bad = dropped + read_errors; rate_bad_until = millis() + 10000; }
  chk[CHK_SELFTEST] = selftest_ok;
  chk[CHK_CAL]      = cal_done;
#if FALL_V2_SHADOW
  chk[CHK_GSIGN]    = gyro_sign != 0;
#else
  chk[CHK_GSIGN]    = true;
#endif
  chk[CHK_BATT]     = batt_chg || batt_pct >= 30;
  chk[CHK_REC]      = recorderReady();
  chk[CHK_RATE]     = sent > 2 * RATE_HZ && millis() > rate_bad_until;
}

// ---------------- calibration (identical to esp32W-models-upgraded) ----------------
const char* CAL_POS[6] = {"FACE UP", "FACE DOWN", "LEFT EDGE DOWN", "RIGHT EDGE DOWN", "TOP EDGE DOWN", "BOTTOM EDGE DOWN"};
const float CAL_STILL_G = 0.015f;

void loadCalibration() {
  prefs.begin("sgcal", true);
  if (prefs.getBool("done", false)) {
    const char* ko[3] = {"ox", "oy", "oz"};
    const char* kg[3] = {"gx", "gy", "gz"};
    for (int i = 0; i < 3; i++) { cal_off[i] = prefs.getFloat(ko[i], 0.0f); cal_gain[i] = prefs.getFloat(kg[i], 1.0f); }
    cal_worst = prefs.getFloat("worst", 0.0f);
    cal_done = true;
  }
#if FALL_V2_SHADOW
  gyro_sign = prefs.getChar("gsign", 0);
#endif
  prefs.end();
}

void saveCalibration() {
  prefs.begin("sgcal", false);
  const char* ko[3] = {"ox", "oy", "oz"};
  const char* kg[3] = {"gx", "gy", "gz"};
  for (int i = 0; i < 3; i++) { prefs.putFloat(ko[i], cal_off[i]); prefs.putFloat(kg[i], cal_gain[i]); }
  prefs.putFloat("worst", cal_worst);
#if FALL_V2_SHADOW
  prefs.putChar("gsign", gyro_sign);
#endif
  prefs.putBool("done", true);
  prefs.end();
}

void drawCalScreen(const char* l1, const char* l2, const char* l3, uint16_t bg) {
#if HAS_ARDUINO_GFX
  gfx->fillScreen(bg);
  gfx->setTextColor(0xFFFF);
  gfx->setTextSize(3);
  gfx->setCursor(40, 90);  gfx->print(l1);
  gfx->setCursor(40, 200); gfx->print(l2);
  gfx->setTextSize(2);
  gfx->setCursor(40, 320); gfx->print(l3);
  gfx->setCursor(40, 420); gfx->print("Press BOOT to cancel");
#endif
}

#if FALL_V2_SHADOW
static const float GS_ZERO[3] = {0, 0, 0}, GS_ONE[3] = {1, 1, 1};

void gsFeed(const int16_t v[7]) {
  if (!gs_tr.active) return;
  uint32_t now = micros();
  float dt = (now - gs_last_us) / 1e6f;
  gs_last_us = now;
  if (dt > 0.1f) dt = 0.1f;
  float raw_g[3]   = {v[0] / ACC_LSB_PER_G, v[1] / ACC_LSB_PER_G, v[2] / ACC_LSB_PER_G};
  float raw_dps[3] = {v[4] / GYRO_LSB_PER_DPS - gyro_bias[0], v[5] / GYRO_LSB_PER_DPS - gyro_bias[1],
                      v[6] / GYRO_LSB_PER_DPS - gyro_bias[2]};
  float acc[3], gyro[3];
  to_model_frame(raw_g, raw_dps, GS_ZERO, GS_ONE, acc, gyro);
  fv2_gs_step(&gs_tr, gyro, dt);
}

void gsPoll() {
  if (!gs_tr.active || micros() - gs_last_us < 15000) return;
  int16_t v[7];
  if (readSample(v)) gsFeed(v);
}

void gsAtPosition(const float raw_mean[3], const float* prev_raw, int p) {
  float up[3], gdummy[3];
  to_model_frame(raw_mean, GS_ZERO, GS_ZERO, GS_ONE, up, gdummy);
  if (prev_raw && gs_tr.active) {
    float err[2];
    int vote = fv2_gs_vote(&gs_tr, up, err);
    if (vote > 0) gs_votes_pos++;
    if (vote < 0) gs_votes_neg++;
    Out.printf("# gyro sign, turn into position %d (%.0f deg): error %.0f deg with +1, %.0f deg with -1 -> %s\n",
               p + 1, angleDeg(prev_raw, raw_mean), err[0], err[1],
               vote > 0 ? "+1" : vote < 0 ? "-1" : "no vote (a 180-degree flip, or not clear)");
  }
  fv2_gs_start(&gs_tr, up);
  gs_last_us = micros();
}
#endif

bool captureStill(float mean[3], uint32_t timeout_ms) {
  const int N = 150;
  static float buf[N][3];
  int n = 0, pos = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < timeout_ms) {
    if (digitalRead(BTN_BOOT_PIN) == LOW) return false;
    delay(PERIOD_US / 1000);
    int16_t v[7];
    if (!readSample(v)) { n = 0; continue; }
#if FALL_V2_SHADOW
    gsFeed(v);
#endif
    for (int k = 0; k < 3; k++) buf[pos][k] = v[k] / ACC_LSB_PER_G;
    pos = (pos + 1) % N;
    if (n < N) n++;
    if (n < N) continue;
    bool still = true;
    for (int k = 0; k < 3 && still; k++) {
      float s = 0, ss = 0;
      for (int i = 0; i < N; i++) { s += buf[i][k]; ss += buf[i][k] * buf[i][k]; }
      float m = s / N;
      if (sqrtf(fmaxf(ss / N - m * m, 0.0f)) > CAL_STILL_G) still = false;
      mean[k] = m;
    }
    if (still) return true;
  }
  return false;
}

void restartWindows() {                                // after any pause in sampling
#if FALL_V2_SHADOW
  v2_pending = false;
  if (v1_alarm_waiting) { v1_alarm_waiting = false; raiseFallAlarm(v1_wait_turn); }
#endif
  ring_filled = 0; seq = 0; since_result = 0; act_n = 0; pending = false;
  rate_bad_until = millis() + 10000;                   // the pause is a gap
  showScreen(SCR_SETUP);
  next_time = micros() + PERIOD_US;
}

void calibrationFailed(const char* why) {
#if FALL_V2_SHADOW
  gs_tr.active = 0;
#endif
  Out.printf("# CALIBRATION FAILED: %s. Nothing changed (still using the %s calibration).\n", why, cal_done ? "saved" : "default");
  drawCalScreen("CALIBRATION", "FAILED", why, 0xF800);
  playToneI2S(330.0f, 300);
  while (digitalRead(BTN_BOOT_PIN) == LOW) delay(10);
  if (CAL_VOICE) PLAY_PROMPT(VP_FAILED); else delay(2500);
  restartWindows();
}

void runCalibration() {
  waitAudioIdle(5000);                                 // the loop plays the sound from here on
  Out.printf("# CALIBRATION START time=%s at=%lu (sampling pauses)\n", isoNow(), (unsigned long)sample_index);
  while (digitalRead(BTN_BOOT_PIN) == LOW) delay(10);
  delay(300);
  drawCalScreen("CALIBRATION", "6 positions", "Listen to the watch", 0x0010);
  if (!PLAY_PROMPT(VP_START)) { calibrationFailed("cancelled"); return; }
#if FALL_V2_SHADOW
  gs_tr.active = 0; gs_votes_pos = gs_votes_neg = 0;
#endif
  float m[6][3];
  for (int p = 0; p < 6; p++) {
    char l1[24];
    snprintf(l1, sizeof(l1), "CALIBRATE %d/6", p + 1);
    bool got = false;
    for (int attempt = 0; attempt < 3 && !got; attempt++) {
      drawCalScreen(l1, CAL_POS[p], "Hold still...", 0x0010);
      Out.printf("# calibration %d/6: %s, hold still\n", p + 1, CAL_POS[p]);
      if (CAL_VOICE) { if (!playPrompt(VP_POS[p], VP_POS_LEN[p])) { calibrationFailed("cancelled"); return; } }
      else playToneI2S(660.0f, 80);
      if (!captureStill(m[p], 30000)) { calibrationFailed("cancelled or never still"); return; }
      bool same = false;
      for (int q = 0; q < p; q++) if (angleDeg(m[p], m[q]) < 45.0f) same = true;
      if (same) {
        Out.println("# same position as an earlier one: turn the watch to the position shown");
        drawCalScreen(l1, CAL_POS[p], "Same as before: turn it", 0xC300);
        playToneI2S(330.0f, 200);
        if (CAL_VOICE) { if (!PLAY_PROMPT(VP_SAME)) { calibrationFailed("cancelled"); return; } }
        else delay(2000);
        continue;
      }
      got = true;
    }
    if (!got) { calibrationFailed("positions not different enough"); return; }
    Out.printf("# got %s: %.3f, %.3f, %.3f g (|a| %.3f g before calibration)\n", CAL_POS[p], m[p][0], m[p][1], m[p][2],
               sqrtf(m[p][0] * m[p][0] + m[p][1] * m[p][1] + m[p][2] * m[p][2]));
#if FALL_V2_SHADOW
    gsAtPosition(m[p], p > 0 ? m[p - 1] : nullptr, p);
#endif
    playToneI2S(988.0f, 120);
  }
#if FALL_V2_SHADOW
  {
    float m7[3];
    drawCalScreen("CALIBRATE 7/7", CAL_POS[0], "Hold still...", 0x0010);
    Out.printf("# calibration 7/7: %s again, for the gyro sign\n", CAL_POS[0]);
    if (CAL_VOICE) { if (!playPrompt(VP_POS[0], VP_POS_LEN[0])) { gs_tr.active = 0; calibrationFailed("cancelled"); return; } }
    else playToneI2S(660.0f, 80);
    if (captureStill(m7, 30000)) gsAtPosition(m7, m[5], 6);
    else Out.println("# step 7 not still in time: the gyro sign uses the first 6 positions only");
    playToneI2S(988.0f, 120);
  }
  gs_tr.active = 0;
  int8_t new_sign = (gs_votes_pos >= 2 && gs_votes_neg == 0) ? 1 : (gs_votes_neg >= 2 && gs_votes_pos == 0) ? -1 : 0;
  Out.printf("# gyro sign: %d turns say +1, %d say -1 -> %s\n", gs_votes_pos, gs_votes_neg,
             new_sign > 0 ? "+1" : new_sign < 0 ? "-1"
             : gyro_sign ? "not clear, keeping the one measured before" : "not clear (needs 2 agreeing turns); V2 descent features stay off");
  if (new_sign) gyro_sign = new_sign;
#endif
  float off[3], gain[3];
  for (int k = 0; k < 3; k++) {
    float hi = -9, lo = 9;
    for (int p = 0; p < 6; p++) { hi = fmaxf(hi, m[p][k]); lo = fminf(lo, m[p][k]); }
    if (hi < 0.6f || lo > -0.6f) { calibrationFailed("an axis never pointed up and down"); return; }
    off[k] = (hi + lo) / 2;
    gain[k] = 2.0f / (hi - lo);
    if (fabsf(off[k]) > 0.3f || gain[k] < 0.8f || gain[k] > 1.25f) { calibrationFailed("result out of range"); return; }
  }
  float worst = 0;
  for (int p = 0; p < 6; p++) {
    float s = 0;
    for (int k = 0; k < 3; k++) { float c = (m[p][k] - off[k]) * gain[k]; s += c * c; }
    worst = fmaxf(worst, fabsf(sqrtf(s) - 1.0f));
  }
  for (int k = 0; k < 3; k++) { cal_off[k] = off[k]; cal_gain[k] = gain[k]; }
  cal_worst = worst;
  cal_done = true;
  saveCalibration();
  Out.printf("# CALIBRATION SAVED: offset_g=%.4f,%.4f,%.4f gain=%.4f,%.4f,%.4f, worst |a| error now %.3f g\n",
             off[0], off[1], off[2], gain[0], gain[1], gain[2], worst);
  char l3[40];
  snprintf(l3, sizeof(l3), "Error now %.3f g", worst);
  drawCalScreen("CALIBRATION", "SAVED", l3, 0x0400);
  playToneI2S(784.0f, 120); playToneI2S(1047.0f, 160);
  if (CAL_VOICE) PLAY_PROMPT(VP_SAVED); else delay(2000);
  printHeader();
  restartWindows();
}

// ---------------- setup ----------------
void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);             // on battery (no USB host) never wait for USB
#endif
  delay(1500);

  pinMode(BTN_BOOT_PIN, INPUT_PULLUP);
  pinMode(IMU_INT_PIN, INPUT);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(I2C_HZ);
  initPMIC();
  initTouch();
#if HAS_ARDUINO_GFX
  if (gfx->begin()) { gfx->fillScreen(C_BLACK); printCentered("SilverGuard recorder", 220, 3, C_WHITE); }
#endif

  loadVolume();
  initAudio();
  playToneI2S(523.25f, 100);
  playToneI2S(659.25f, 140);

  Out.printf("# connecting to Wi-Fi '%s'", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) { delay(250); Out.print("."); }
  if (WiFi.status() == WL_CONNECTED) Out.printf(" connected, IP %s\n", WiFi.localIP().toString().c_str());
  else Out.println(" not yet (keeps retrying)");
  if (MDNS.begin("silverguard")) MDNS.addService("silverguard", "tcp", TCP_PORT);
  server.begin();
  server.setNoDelay(true);
  Out.printf("# recorder link: TCP port %u (silverguard.local)\n", TCP_PORT);
  initClock();

  uint8_t who = readReg(REG_WHO_AM_I);
  if (who != VAL_WHO_AM_I) {
    IMU_ADDR = 0x6A;
    if (readReg(REG_WHO_AM_I) == VAL_WHO_AM_I) who = VAL_WHO_AM_I;
    else IMU_ADDR = 0x6B;
  }
  Out.printf("# QMI8658 I2C addr: 0x%02X, WHO_AM_I: 0x%02X, Battery: %d%%\n", IMU_ADDR, who, readBatteryPercent());
  writeReg(REG_CTRL1, VAL_CTRL1);
  writeReg(REG_CTRL2, VAL_CTRL2);
  writeReg(REG_CTRL3, VAL_CTRL3);
  writeReg(REG_CTRL5, VAL_CTRL5);
  writeReg(REG_CTRL7, VAL_CTRL7);
  delay(100);
  checkReg("CTRL1", REG_CTRL1, VAL_CTRL1);
  checkReg("CTRL2", REG_CTRL2, VAL_CTRL2);
  checkReg("CTRL3", REG_CTRL3, VAL_CTRL3);
  checkReg("CTRL5", REG_CTRL5, VAL_CTRL5);
  checkReg("CTRL7", REG_CTRL7, VAL_CTRL7);

  Out.println("# calibrating gyro: keep the watch STILL for 2 s...");
  calibrateGyro();
#if SELF_TEST
  selfTest();
#else
  selftest_ok = true;
#endif
  sg_hmm_reset(&hmm_state);
#if ACTIVITY_MODEL
  if (xTaskCreatePinnedToCore(activityTask, "activity", 8192, nullptr, 1, &act_task, 0) != pdPASS) act_task = nullptr;
#endif
  cue_q = xQueueCreate(8, sizeof(uint8_t));
  xTaskCreatePinnedToCore(audioTask, "cues", 6144, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(netTask, "net", 6144, nullptr, 1, nullptr, 0);

  // The Wi-Fi ring, allocated last so Wi-Fi, mDNS and the tasks have their memory first: up to 96 KB (~40 s of
  // data), leaving at least 48 KB of heap free. Lines printed before this went to USB only (the header is resent).
  for (uint32_t want = 96 * 1024; want >= 16 * 1024 && !tx_buf; want -= 16 * 1024) {
    if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < want + 4096 || ESP.getFreeHeap() < want + 48 * 1024) continue;
    tx_buf = (uint8_t*)malloc(want);
    if (tx_buf) tx_size = want;
  }
  Out.printf("# link buffer: %lu KB (free heap now %lu KB)\n", (unsigned long)(tx_size / 1024),
             (unsigned long)(ESP.getFreeHeap() / 1024));
  if (!tx_buf) Out.println("# WARNING: no memory for the link buffer: nothing will reach the laptop");
  loadCalibration();
  loadRecorderPrefs();
  loadProgress();
  updateChecks();
  printHeader();
  showScreen(SCR_SETUP);
  next_time   = micros() + PERIOD_US;
  last_status = micros();
}

// ---------------- loop ----------------
void loop() {
  if (link_new) {
    link_new = false;
    rec_hello = false;                                    // the new connection must say hello itself
    Out.printf("# rec: laptop connected (connection %lu)%s\n", (unsigned long)link_count,
               link_discarded ? ", old buffered data was thrown away (it had overflowed)" : "");
    link_discarded = false;
    printHeader();
  }
  static uint32_t lost_reported = 0;
  if (tx_lost_lines != lost_reported && txUsed() < tx_size / 2) {
    Out.printf("# rec: %lu line(s) lost so far (link too slow or down)\n", (unsigned long)tx_lost_lines);
    lost_reported = tx_lost_lines;
  }

  // commands: '!' lines (laptop) and single characters (USB or laptop), as the main sketch
  static char lb[96];
  static int lbn = -1;                                    // -1: not inside a '!' line
  for (int src = 0; src < 2; src++) {
    for (;;) {
      int c = src == 0 ? (Serial.available() ? Serial.read() : -1) : rxRead();
      if (c < 0) break;
      if (lbn >= 0) {
        if (c == '\n' || c == '\r') { lb[lbn] = 0; lbn = -1; handleLine(lb); }
        else if (lbn < (int)sizeof(lb) - 1) lb[lbn++] = (char)c;
        continue;
      }
      if (c == '!') { lb[0] = '!'; lbn = 1; }
      else if (c == 'h') printHeader();
      else if (c == '+' || c == '=') changeVolume(+5);
      else if (c == '-' || c == '_') changeVolume(-5);
      else if (c == 'b') cue(CUE_GO);
      else if (c == 'c' && scr == SCR_SETUP) { runCalibration(); return; }
    }
  }

  if (ntp_synced) { ntp_synced = false; systemToRtc(); }
  reportActivity();
  updateChecks();

  // BOOT: hold 3 s on the setup screen = calibrate; hold 1 s while recording = stop the trial
  {
    static uint32_t boot_down_ms = 0;
    if (digitalRead(BTN_BOOT_PIN) == LOW) {
      if (boot_down_ms == 0) boot_down_ms = millis() | 1;
      else if (scr == SCR_RUN && millis() - boot_down_ms >= 1000) { boot_down_ms = 0; abortTrial("boot_button"); }
      else if (scr == SCR_SETUP && millis() - boot_down_ms >= CAL_HOLD_MS) { boot_down_ms = 0; runCalibration(); return; }
    } else {
      boot_down_ms = 0;
    }
  }

  int tx = 0, ty = 0;
  if (touchTap(tx, ty)) handleTap(tx, ty);
  if (scr == SCR_FALLQ && millis() - fallq_since_ms > FALLQ_TIMEOUT_MS) fallAnswer("no_answer");
#if HAS_ARDUINO_GFX
  if (scr == SCR_DAILY && screen_on && millis() - last_touch_ms > DAILY_SCREEN_OFF_MS) {
    gfx->displayOff();                                    // saves battery; a tap wakes it
    screen_on = false;
  }
#endif

  uint32_t now = micros();
  if ((int32_t)(now - next_time) < 0) return;

  uint32_t late = now - next_time;
  if (late >= PERIOD_US) {
    uint32_t missed = late / PERIOD_US;
    dropped      += missed;
    sample_index += missed;
    next_time    += missed * PERIOD_US;
    ring_filled   = 0;
    act_n         = 0;
    confirmPending(false);
#if FALL_V2_SHADOW
    fv2Confirm(false);
#endif
    seq           = 0;
  }
  next_time += PERIOD_US;

  int16_t v[7];
  if (!readSample(v)) {
    read_errors++; sample_index++;
    ring_filled = 0;
    act_n = 0;
    confirmPending(false);
#if FALL_V2_SHADOW
    fv2Confirm(false);
#endif
    seq = 0;
    return;
  }

  Out.printf("%lu,%lu,%d,%d,%d,%d,%d,%d\n", sample_index, now, v[0], v[1], v[2], v[4], v[5], v[6]);
  sample_index++;
  sent++;

  float raw_g[3]   = {v[0] / ACC_LSB_PER_G, v[1] / ACC_LSB_PER_G, v[2] / ACC_LSB_PER_G};
  float raw_dps[3] = {v[4] / GYRO_LSB_PER_DPS - gyro_bias[0], v[5] / GYRO_LSB_PER_DPS - gyro_bias[1],
                      v[6] / GYRO_LSB_PER_DPS - gyro_bias[2]};
  float acc[3], gyro[3];
  to_model_frame(raw_g, raw_dps, cal_off, cal_gain, acc, gyro);
  float ax = acc[0], ay = acc[1], az = acc[2];
  am_ring[ring_pos] = sqrtf(ax * ax + ay * ay + az * az);
  ring_pos = (ring_pos + 1) % HAR_WIN;
  if (ring_filled < HAR_WIN) ring_filled++;
  vx[seq % VEC_RING] = ax; vy[seq % VEC_RING] = ay; vz[seq % VEC_RING] = az;
  amh[seq % VEC_RING] = am_ring[(ring_pos + HAR_WIN - 1) % HAR_WIN];
#if FALL_V2_SHADOW
  gxh[seq % VEC_RING] = gyro[0]; gyh[seq % VEC_RING] = gyro[1]; gzh[seq % VEC_RING] = gyro[2];
#endif
  seq++;
  since_result++;
  addActivitySample(acc);

  if (ring_filled == HAR_WIN && since_result >= RESULT_EVERY) {
    since_result = 0;
    runModels();
  }
  confirmPending(true);
#if FALL_V2_SHADOW
  fv2Confirm(true);
#endif
  runTick();

  if (now - last_status >= STATUS_US) {
    last_status = now;
    Out.printf("# status: sent=%lu dropped=%lu read_errors=%lu falls=%lu max_model_us=%lu activity_windows=%lu "
               "activity_skipped=%lu batt=%d%% charging=%d link=%d buffered=%lu lost_lines=%lu screen=%s\n",
               sent, dropped, read_errors, falls, max_model_us, (unsigned long)act_windows, (unsigned long)act_skipped,
               batt_pct, batt_chg ? 1 : 0, linkState(), (unsigned long)txUsed(), (unsigned long)tx_lost_lines,
               SCR_NAME[scr]);
#if FALL_V2_SHADOW
    Out.printf("# status_v2: candidates=%lu falls=%lu not_falls=%lu gyro_sign=%d (today's pipeline: falls=%lu)\n",
               (unsigned long)n_v2_cand, (unsigned long)n_v2_fall, (unsigned long)n_v2_no, gyro_sign, (unsigned long)falls);
#endif
  }
  uiTick();                                              // right after a sample: the most time before the next one
}
