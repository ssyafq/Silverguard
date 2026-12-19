// SilverGuard "latest-ui" 2.0: esp32W-models-upgraded 1.2 with the screens of the Figma storyboard
// ("Fall detection watch", UI storyboard Concept V2).
//
//   - 2026-12-19: SENSOR WATCHDOG. The motion sensor was only set up at boot: when its settings got corrupted while
//          running, the watch read ~24 g lying on a table and raised false falls. Now its settings are read back every
//          1 s and rewritten if wrong, impossible readings are rejected, and a failed read is retried at once.
//          Serial: "# imu: ..." on a repair, "# status_imu" every 10 s.
//   - 2026-12-17: FALL ALARMS NOW COME FROM C3 (FALL_ALARM_C3 1, fall_c3.h), Neon Swarm's two-tier pipeline: C3's own
//          XGBoost stage 2, then 5 s after the spike model A alarms if it is sure and the wrist is dead still, otherwise
//          8 s after it models B + C (accel + gyro) alarm if the wrist stayed still (no walking rhythm, no turn).
//          A hard fall-like impact followed by movement is logged as "recovered_fall" (no alarm). V2 and the forest
//          pipeline keep running in shadow and print their verdicts. Settings frozen from neon swarm/03 notebook;
//          models from "neon swarm/export_c3.py". The history ring grew from 256 to 768 samples for the 13 s slice.
//          FALL_ALARM_C3 0 = back to V2 raising the alarms.
//   - 2026-12-11: FALL ALARMS FROM V2 (FALL_ALARM_V2 1): XGBoost stage 2 + XGBoost confirmation 3.0 s
//          after the spike (fall_v2.h). The forest + 20-degree pipeline still runs in shadow and prints its verdict
//          ("[forest shadow]"; "# EVENT FALL/REJECTED" in RAW_STREAM). Switched before the planned check on our
//          own recordings (see the 1.0 note below), so compare the two in the recordings. FALL_ALARM_V2 0 = back to the forest raising alarms.
//   - 2.1 (this sketch): black background with mint (#D4F4DC) buttons, Roboto text, page dots instead of the
//          Quick Help / Settings box on the home screen, Call caregiver removed (Quick Help = Send help alert).
//   - 2.0: new UI, everything else as in esp32W-models-upgraded 1.2 (both fall pipelines, the
//          activity model, the cloud stream and the cloud voice check-in are unchanged):
//          Home: Wi-Fi + battery, clock, date, "Fall detection active", page dots.
//          Swipe right (or tap the left dot): Quick Help = Send help alert. Swipe left (or tap the right dot):
//          Settings = Wi-Fi, Display (brightness), Sound (volume), Language (screens and the voice check-in follow it),
//          Emergency contacts, About device.
//          A fall, from any screen: "Fall detected / Are you okay?" with I'm OK and Call for help, then
//          Listening (timer, Stop & submit) -> Processing -> You're OK, or Help requested (delivery status).
//          Text: anti-aliased Roboto fonts (ui_fonts.h, made by make_fonts.py; drawn by ui_text.h).
//
// Before that, "esp32W-models-upgraded": Esp32Watch_NewModel 0.9 + the upgraded fall pipeline in SHADOW MODE.
//
//   - 1.0 (this sketch): the upgraded fall pipeline "P4 + score" (fall_v2.h, notebooks/fall/fall physics features):
//          stage 1   |a| (axes clipped to +-4 g) > 2.5 g
//          stage 2   XGBoost on the 8 accel features (replaces the 30-tree forest)
//          confirm   3.0 s after the spike, a second XGBoost decides from the stage 2 score, the wrist turn and
//                    physics: stillness afterwards, impact momentum, and downward speed / drop height with "up"
//                    tracked by the gyro. It replaces the fixed 20-degree rule.
//          Cross-validated on 31 people: 646/690 falls vs 620 for today's pipeline, at about the same false alarms
//          (41.8 vs 43.5 /h). NOT confirmed on new people yet, so it runs in SHADOW MODE (FALL_V2_SHADOW): today's
//          tested pipeline still raises every alarm; the new one prints its own verdict ("V2 ...") for every
//          candidate, so our own recordings can compare the two with no risk of missing a fall.
//          When both look at the same spike, today's alarm waits up to 0.5 s for the V2 verdict (sampling stops
//          during the check-in). Today's decision itself never changes.
//        - Gyro sign: the descent features need the gyro's rotation sign on THIS watch. It is measured during the
//          6-position calibration (hold BOOT 3 s) from the turns between positions and saved with it. Until then
//          V2 runs without the two descent features (the trees' "missing" branch).
//        - Models: fall_v2_model.h + fall_v2_test_vectors.h, written by
//          notebooks/fall/fall physics features/export_upgraded_models.py (trained on all 38 people, checked in C on the
//          laptop against Python). Boot self-test checks them again on the watch.
//
// Based on "Esp32Watch NewModel": espwatch_prototype with the new models, on the Waveshare
// ESP32-S3-Touch-AMOLED-2.06 watch, over Wi-Fi.
//
// Everything else is as in firmware/espwatch_prototype (QMI8658 at 50 Hz, ES8311 speaker + mic, AMOLED screen,
// touch "I'M OK" / "NEED HELP", BOOT button, 30 s countdown, TCP port 3333 to the laptop bridge). What changed:
//   - fall model:  ACCELEROMETER ONLY. 2.5 g trigger -> 30-tree forest on 8 accel features -> wrist turned
//                  > 20 deg. The "falling motion before the knock" stage is off by default (FALL_STAGE4).
//                  Tested in notebooks/fall/falling-DL (Stages 2-3): as many falls as the old gyro model, same or
//                  fewer false alarms. Exported by notebooks/fall/falling-DL/export_accel_fall_model.py.
//   - activity model (new): XGBoost + live HMM on 30 s windows -> sleep / sedentary / light / moderate-vigorous
//                  (notebooks/adl/still-moving-DL, Stage 8). Runs on the other CPU core so the 50 Hz sampling never
//                  waits for it. Needs watch_setup.h (calibration + axes) from this watch's recordings.
//   - still / moving every 0.5 s: the old HAR forest, unchanged (the team hasn't decided yet which still/moving
//                  answer the inactivity alert uses; Whats-Next.md section 2).
//   - calibration: every sample goes through to_model_frame() (watch_setup.h) before any model.
//   - 0.8: home screen with the time (Wi-Fi time, kept in the PCF85063 clock chip), date, battery and link.
//          I'M OK (screen or BOOT) during the laptop's voice check-in now STOPS it: the watch answers the
//          laptop's next play / record request with 0x18 instead of playing or recording, and 'Q' asks
//          "did they tap I'M OK?" (basestation/voice/esp32_audio.py: CANCELLED, user_said_ok_on_watch).
//   - 0.9: cloud streaming (silverguard_stream.h, from streaming/): whenever Wi-Fi is up the watch POSTs
//          still/moving CHANGES, confirmed falls and a heartbeat every minute to the Cloud Run ingest service,
//          which writes them to Firestore for the caregiver dashboard. Runs in its own task on core 0, queues
//          while offline, and works with or without the laptop bridge. Lines marked "CLOUD:".
//   - 1.1: the stream sends the 30 s ACTIVITY LEVEL (sleep / sedentary / light / mvpa, as shown on the screen,
//          so sleep counts as sedentary while SHOW_SLEEP is 0) instead of still/moving, plus "trusted" (watch
//          calibrated and axes set). Sent when the level changes and in every heartbeat. Still/moving stays on
//          the watch screen only. Needs the ingest server from 2026-12-07 (older ones refuse the new levels).
//   - 1.2: CLOUD VOICE. After a fall the watch runs the voice check-in itself with the Cloud Run voice server
//          (VOICE_HOST in stream_config.h): GET /prompt/question -> play, POST /checkin streaming 7 s of mic ->
//          play the reply, retry once if the server asks. ok -> resume; help / no reply -> the server has sent the
//          Telegram alert. I'M OK / NEED HELP work throughout. NEED HELP, the 30 s countdown and a failed check-in
//          now alert through POST /alert (before, without the laptop, they alerted nobody). The laptop bridge
//          only watches ("# voice: cloud" lines). Lines marked "CLOUD VOICE:".
//
// Wi-Fi: set up on the watch (Settings > Wi-Fi), saved in flash. No wifi_config.h.
// Cloud: copy stream_config.example.h to stream_config.h and put in the ingest URL + device key. git-ignored.
//        Without it the sketch still builds; it just doesn't stream (the boot log says so).

#include <Wire.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ESP_I2S.h>
#include <Preferences.h>    // the calibration is kept in flash (NVS) across reboots
#include <WebServer.h>      // latest-ui: Wi-Fi setup sign-in page (captive portal)
#include <DNSServer.h>
#include <qrcode.h>         // latest-ui: QR code for the setup hotspot (ESP-IDF component in the ESP32 core)
#include <time.h>
#include <sys/time.h>
#include <esp_sntp.h>       // Wi-Fi time (NTP)

#include "fall_features.h"
#include "fall_model.h"     // fall forest + FALL_TRIGGER_G, FALL_PROBA_THRESHOLD, FALL_WIN
#include "har_model.h"      // still / moving forest
#include "watch_setup.h"    // calibration + the activity model's axes (placeholders until measured)
#include "sg_xgb.h"         // activity model: features + XGBoost + live HMM (includes sg_xgb_model.h)
#include "voice_prompts.h"  // spoken calibration instructions (generated by make_voice_prompts.py), in flash


// CLOUD: Wi-Fi -> Cloud Run ingest -> Firestore. 1 = on when stream_config.h exists, 0 = off.
#define CLOUD_STREAM  1
#if CLOUD_STREAM && __has_include("stream_config.h")
  #define HAS_CLOUD 1
  #define STREAM_SKETCH_WIFI                                     // share this sketch's Wi-Fi (saved networks)
  #define STREAM_TASK_CORE      0                                // TLS on core 0, away from the 50 Hz loop (core 1)
  #define STREAM_DETECTOR       "sg_xgb_hmm_30s_esp32watch_v1.1" // 30 s activity levels (sg_xgb.h)
  #define STREAM_FALL_DETECTOR  "fall_rf30_accel_esp32watch_v1.0" // today's accel-only pipeline (still raises alarms)
  #include "silverguard_stream.h"                                // includes stream_config.h
#else
  #define HAS_CLOUD 0
#endif

// ---------------- switches ----------------
#define RAW_STREAM    0     // 0 = readable "Activity:" lines (live demo), 1 = raw CSV + '# result' lines (for record.py)
#define HALT_ON_FALL  1     // 1 = on a fall, pause sampling and show check-in screen until "I'M OK" / 'r' / BOOT button

// CLOUD VOICE (1.2): after a fall the watch runs the voice check-in itself with the Cloud Run voice server
// (Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py), on when stream_config.h defines VOICE_HOST.
// The laptop bridge then only watches; the watch refuses its play / record requests during a fall alert.
#if HAS_CLOUD && defined(VOICE_HOST) && HALT_ON_FALL
  #define HAS_CLOUD_VOICE 1
#else
  #define HAS_CLOUD_VOICE 0
#endif
#define SELF_TEST     1     // 1 = check features + models against Python at boot
#define ENABLE_TOUCH  1     // 1 = enable FT3168 capacitive touch screen ("I'M OK" / "NEED HELP" buttons)
#define ENABLE_SCREEN 1     // 1 = enable CO5300 AMOLED screen UI (requires "GFX Library for Arduino" installed)
#define FALL_STAGE4   0     // 0 = off (best on the datasets, Stage 3). 1 = accel-only "fell before the knock":
                            //     reject a candidate if |a| never dipped below 0.85 g in the 1 s before it.
                            //     Costs real falls on the datasets; try it only if putting the watch down alarms.
#define ACTIVITY_MODEL 1    // 1 = run the 30 s activity model (sleep / sedentary / light / moderate-vigorous)
#define DASHBOARD_PRINT 1   // 1 = after every 30 s activity result, print a summary laid out like the caregiver
                            //     dashboard (basestation/dashboard). Readable mode only (RAW_STREAM 0).
#define HALF_SECOND_LINES 0 // 0 = print the 0.5 s "Activity: Still/Moving" line only when it changes or the
                            //     2.5 g trigger fires. 1 = every 0.5 s, as in espwatch_prototype.
#define LOCKOUT_CONFIRMED_ONLY 0  // 1 = a REJECTED candidate releases the 5 s lockout once its spike has left the
                                  //     window, so a fall right after a rejected bump can still alarm. Proposed in
                                  //     falling-DL Stage 3 (1-3 FallAllD falls lost to it); not yet tested, so off.
#define SHOW_SLEEP    0     // 0 = never show "Sleeping": the activity model's sleep answer is shown as Resting
                            //     (its probability added to resting), on the screen, the 30 s summary and the
                            //     bridge dashboard. Sleep isn't reliable until the axes are set (a watch lying
                            //     still on a table looks asleep). RAW_STREAM recordings keep the model's real
                            //     4-class answer. 1 = show Sleeping again.
#define TIME_ZONE     "SGT-8"  // POSIX time zone for the clock: Singapore / Malaysia, UTC+8, no daylight saving
#define CAL_VOICE     1    // 1 = the speaker tells the user each calibration step ("Stand the watch on its left
                            //     edge" ...). 0 = beeps only. Phrases: make_voice_prompts.py -> voice_prompts.h
#define FALL_V2_SHADOW 1    // 1 = build the upgraded fall pipeline (fall_v2.h, XGBoost + XGBoost) and print its verdict
                            //     ("V2 ..."). 0 = the forest pipeline only.
#define FALL_ALARM_V2  1    // 1 = V2 (XGBoost stage 2 + XGBoost confirmation) RAISES THE ALARMS; the forest + 20-degree
                            //     pipeline keeps running in shadow and prints its verdict ("[forest shadow]", and
                            //     "# EVENT FALL/REJECTED" in RAW_STREAM, so the recorder still compares the two).
                            //     0 = the forest pipeline raises the alarms (V2 in shadow, as before 2026-12-11).
#define FALL_ALARM_C3  1    // 1 = C3 (Neon Swarm: XGBoost stage 2, then model A 5 s after the spike and models B + C 8 s after it,
                            //     each with a stillness check) RAISES THE ALARMS (fall_c3.h). V2 and the forest pipeline
                            //     then both run in shadow and print their verdicts. 0 = FALL_ALARM_V2 decides as before.
#if FALL_ALARM_V2 && !FALL_V2_SHADOW
  #error "FALL_ALARM_V2 needs FALL_V2_SHADOW 1 (the V2 pipeline must be built to raise alarms)"
#endif
#if FALL_ALARM_C3 && !FALL_V2_SHADOW
  #error "FALL_ALARM_C3 needs FALL_V2_SHADOW 1 (C3 uses V2's gyro history and gyro sign)"
#endif
#define V2_RAISES_ALARMS     (FALL_ALARM_V2 && !FALL_ALARM_C3)
#define FOREST_RAISES_ALARMS (!FALL_ALARM_V2 && !FALL_ALARM_C3)

#if SELF_TEST
  #include "test_vectors.h"
  #include "sg_xgb_test_vectors.h"
#endif
#if FALL_V2_SHADOW
  #include "fall_v2_test_vectors.h"   // includes fall_v2.h and fall_v2_model.h (the vectors also serve the self-test)
#endif
#if FALL_ALARM_C3
  #include "fall_c3_test_vectors.h"   // includes fall_c3.h and fall_c3_model.h (the vectors also serve the self-test)
#endif

// A plain #include, not behind __has_include: the Arduino tools only add a library to the build when they see its
// #include, and __has_include is false until it's added, so the old guard compiled the screen out every time.
// If this line fails, install "GFX Library for Arduino" (by moononournation), or set ENABLE_SCREEN 0.
#if ENABLE_SCREEN
  #include <Arduino_GFX_Library.h>
  #include "ui_fonts.h"     // latest-ui: anti-aliased fonts (make_fonts.py) + their renderer (ui_text.h)
  #include "ui_lang.h"      // the words in English, Chinese, Malay and Tamil (ui_strings.py -> make_fonts.py)
  #include <esp_wifi.h>      // radio settings (bandwidth, transmit power) for wifiRadioTune
  #define HAS_ARDUINO_GFX 1
#else
  #error "latest-ui is the screen UI: it needs ENABLE_SCREEN 1 and GFX Library for Arduino"
#endif

const uint32_t CHECKIN_MS    = 30000;     // 30 s countdown on the watch before auto-escalating "NEED HELP"

// ---------------- Wi-Fi link to the laptop ----------------
// Every text line goes to USB and to the laptop's TCP connection ("Out" below), so the laptop sees
// exactly what the USB version printed. A command's binary reply ('K', 'M' + PCM) goes only to
// whichever side sent the command.
const uint16_t TCP_PORT = 3333;
WiFiServer server(TCP_PORT);
WiFiClient client;

class TeeOut : public Print {
 public:
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* b, size_t n) override {
    Serial.write(b, n);
    if (client && client.connected()) client.write(b, n);
    return n;
  }
};
TeeOut Out;

// ---------------- audio: ES8311 codec (speaker + mic) ----------------
// Pins and settings from Waveshare's 08_ES8311 example for this board.
const int      I2S_BCLK_PIN = 41;
const int      I2S_WS_PIN   = 45;
const int      I2S_DOUT_PIN = 40;         // ESP32 -> ES8311 (speaker)
const int      I2S_DIN_PIN  = 42;         // ES8311 -> ESP32 (mic)
const int      I2S_MCLK_PIN = 16;
const int      PA_EN_PIN    = 46;         // speaker amplifier enable (HIGH = on)
const uint8_t  ES8311_ADDR  = 0x18;
const uint32_t AUDIO_RATE   = 16000;      // 16 kHz mono PCM (matches Whisper STT on laptop), MCLK = 256 x 16 kHz
// Speaker volume 0..100 -> ES8311 DAC volume register 0x32 = volume * 256 / 100 - 1 (Espressif's mapping), 0.5 dB a step:
// 191 is 0 dB. espwatch_prototype's 85 gave 216 = +12.5 dB of digital boost (loud, can clip). 70 -> 178 = -6.5 dB.
// Change it live with '+' / '-' (5 a step); the value is saved in flash.
const int      SPEAKER_VOLUME_DEFAULT = 70;
int            speaker_volume = SPEAKER_VOLUME_DEFAULT;
const uint8_t  MIC_GAIN     = 3;          // ES8311 ADC gain step 0..7 (3 = 18 dB). Not the mic on this board: see ES7210
const uint8_t  ES7210_MIC_GAIN = 11;      // the real mic gain (ES7210 PGA): 0..14 = 0..37.5 dB, 10 = 30 dB, 11 = 33 dB
                                          // (2026-12-11: was 10; speech reached the server at rms ~0.005, too quiet.
                                          //  Not higher: shouting close already hit full scale at 30 dB)
                                          // (Espressif's default). Raise to 11-14 if recordings are too quiet.
const int16_t  TONE_AMP     = 8000;       // alert / test tone amplitude (0..32767); was 10000

I2SClass i2s;

// The two mics (MIC1 = left slot, MIC2 = right slot). Both working: average them (the voice adds up, their
// noise partly cancels, ~3 dB cleaner). One silent (dead, or the slot carries nothing): use the other one.
// micPick() decides from ~0.1 s of the mic at the start of each recording.
uint8_t mic_mode = 2;                               // 0 = left only, 1 = right only, 2 = both averaged
uint64_t mic_e[2] = {0, 0};                         // energy per channel while picking
uint32_t mic_e_n = 0;
void micPickReset() { mic_e[0] = mic_e[1] = 0; mic_e_n = 0; }
void micPickAdd(const int16_t* st, size_t frames) {
  mic_e_n += frames;
  for (size_t i = 0; i < frames; i++) {
    mic_e[0] += (int32_t)st[2 * i] * st[2 * i];
    mic_e[1] += (int32_t)st[2 * i + 1] * st[2 * i + 1];
  }
}
void micPick() {                                    // a channel with < 1/100 of the other's energy counts as silent
  mic_mode = mic_e[0] * 100 < mic_e[1] ? 1 : mic_e[1] * 100 < mic_e[0] ? 0 : 2;
}
inline int16_t micSample(const int16_t* st, size_t i) {
  return mic_mode == 2 ? (int16_t)(((int32_t)st[2 * i] + st[2 * i + 1]) / 2) : st[2 * i + mic_mode];
}
// Loudness of what was recorded, printed after each check-in so the gain can be tuned with real numbers
uint64_t mic_sq = 0; uint32_t mic_n = 0; int32_t mic_peak = 0;
void micLevelReset() { mic_sq = 0; mic_n = 0; mic_peak = 0; }
inline void micLevelAdd(int16_t v) { int32_t a = abs((int32_t)v); mic_sq += (uint64_t)(a * a); mic_n++; if (a > mic_peak) mic_peak = a; }
void micLevelPrint() {
  const char* m = mic_mode == 2 ? "both mics averaged" : mic_mode ? "right mic only (left silent)" : "left mic only (right silent)";
  Out.printf("# voice: mic level rms %.4f, peak %.3f (full scale 1.0; the server wants speech peaks ~0.1-0.7), %s; background L/R rms %.4f/%.4f\n",
             mic_n ? sqrtf((float)mic_sq / mic_n) / 32768.0f : 0.0f, mic_peak / 32768.0f, m,
             mic_e_n ? sqrtf((float)mic_e[0] / mic_e_n) / 32768.0f : 0.0f, mic_e_n ? sqrtf((float)mic_e[1] / mic_e_n) / 32768.0f : 0.0f);
}
bool     audio_ok = false;

// ---------------- smartwatch hardware pinout ----------------
// From Waveshare ESP32-S3-Touch-AMOLED-2.06 Pin Definition diagram:
//   Shared I2C (QMI8658, FT3168, AXP2101, PCF85063, ES8311): SDA = GPIO 15, SCL = GPIO 14
//   CO5300 Display QSPI: CS = 12, SCK = 11, SIO0 = 4, SIO1 = 5, SIO2 = 6, SIO3 = 7, RST = 8, TE = 13
//   FT3168 Touch: RST = 9, INT = 38, I2C addr = 0x38
//   AXP2101 PMIC: I2C addr = 0x34 (controls DSI_PWR_EN & battery fuel gauge)
//   QMI8658 IMU: INT = 21, I2C addr = 0x6B
//   Buttons: BOOT = GPIO 0 (active LOW), PWR = GPIO 10
const char*    FW_VERSION    = "latest-ui 2.1 (esp32W-models-upgraded 1.2 + the Figma storyboard screens, black + mint theme, Roboto, page dots, no Call caregiver)";
const int      SDA_PIN       = 15;
const int      SCL_PIN       = 14;
const int      IMU_INT_PIN   = 21;
const int      BTN_BOOT_PIN  = 0;

// Display & Touch pins (from Pin Definition diagram)
const int      LCD_CS_PIN    = 12;
const int      LCD_SCK_PIN   = 11;
const int      LCD_D0_PIN    = 4;
const int      LCD_D1_PIN    = 5;
const int      LCD_D2_PIN    = 6;
const int      LCD_D3_PIN    = 7;
const int      LCD_RST_PIN   = 8;
const int      LCD_TE_PIN    = 13;
const int      TOUCH_RST_PIN = 9;
const int      TOUCH_INT_PIN = 38;
const int      LCD_WIDTH     = 410;
const int      LCD_HEIGHT    = 502;

const uint32_t I2C_HZ        = 400000;    // 400 kHz "fast mode"
uint8_t        IMU_ADDR      = 0x6B;      // QMI8658 address (0x6A fallback checked in setup)
const uint8_t  TOUCH_ADDR    = 0x38;      // FT3168 capacitive touch controller
const uint8_t  PMIC_ADDR     = 0x34;      // AXP2101 power management IC
const uint32_t PERIOD_US     = 20000;     // 20 ms between samples = 50 Hz
const uint32_t STATUS_US     = 10000000;  // status line every 10 s

const float    ACC_LSB_PER_G    = 2048.0f;   // QMI8658 at +-16 g: 32768 / 16 = 2048 LSB/g
const float    GYRO_LSB_PER_DPS = 16.0f;     // QMI8658 at +-2048 dps: 32768 / 2048 = 16.0 LSB/dps
const int      HAR_WIN          = 128;       // 2.56 s, like the UCI training windows
const int      RESULT_EVERY     = 25;        // run the models every 25 samples = 0.5 s
const uint32_t LOCKOUT_SAMPLES  = 5 * 50;    // after a fall candidate, ignore new ones for 5 s (one fall = one event)

// Stage 3 (confirmation): a real fall leaves the wrist in a different position; a table hit or a clap does not.
const float    CONFIRM_MIN_TURN_DEG = 20.0f;
const int      PRE_FROM  = -75, PRE_TO  = -25;   // samples relative to the impact (-1.5 s .. -0.5 s)
const int      POST_FROM =  50, POST_TO = 125;   // samples relative to the impact (+1.0 s .. +2.5 s)
const int      VEC_RING  = 768;                  // 15.4 s of accel x/y/z (and gyro) history: C3 needs 5 s before the
                                                 // spike to 8 s after it (650 samples); 256 was enough for V2

// Stage 4 (only if FALL_STAGE4 = 1): in the 1 s before a real fall's impact |a| usually dips (the arm drops).
// Without the gyro there is no "AND rotation" part, so it's stricter than the old check.
const float    NO_DIP_ABOVE_G      = 0.85f;     // min |a| before the spike stayed above this -> no drop
const int      MOTION_FROM = -50;               // look at the 1 s before the impact

// QMI8658 register addresses
const uint8_t REG_WHO_AM_I = 0x00;  // device ID register (expected 0x05)
const uint8_t REG_CTRL1    = 0x02;  // serial interface settings (auto-increment + endianness)
const uint8_t REG_CTRL2    = 0x03;  // accelerometer full-scale range + ODR
const uint8_t REG_CTRL3    = 0x04;  // gyroscope full-scale range + ODR
const uint8_t REG_CTRL5    = 0x06;  // low-pass filter configuration
const uint8_t REG_CTRL7    = 0x08;  // sensor enable (aEN, gEN)
const uint8_t REG_AX_L     = 0x35;  // first of 12 contiguous data bytes (AX_L..AZ_H, GX_L..GZ_H)

// Values we write (and later read back to check)
const uint8_t VAL_WHO_AM_I = 0x05;  // QMI8658 WHO_AM_I value
const uint8_t VAL_CTRL1    = 0x40;  // ADDR_AI=1 (auto-increment register address on burst read), little-endian
// WHY these changed from espwatch_prototype (0x37, 0x77, 0x11): CTRL5 = 0x11 turns the low-pass filter on in its
// NARROWEST mode (aLPF_MODE = 00: 2.66% of the output rate, about 1.7 Hz at 62.5 Hz). That smooths a fall's
// impact spike away, so falls rarely reached the 2.5 g trigger ("too stringent"). The fall model was trained on
// data low-passed at about 25 Hz (FallAllD resampled to 50 Hz); the MPU-6050 prototype used ~21 Hz.
// Now: output rate ~125 Hz (read every 20 ms) with the WIDEST filter mode (13.37% of the rate, about 16 Hz).
// (Bit meanings from the QMI8658 datasheet's CTRL2/CTRL3/CTRL5 tables; the boot read-back checks they stuck.)
const uint8_t VAL_CTRL2    = 0x36;  // aFS=011 (+-16 g), aODR=0110 (~125 Hz)
const uint8_t VAL_CTRL3    = 0x76;  // gFS=0111 (+-2048 dps), gODR=0110 (~125 Hz)
const uint8_t VAL_CTRL5    = 0x77;  // gLPF on, mode 11 (13.37% of ODR) | aLPF on, mode 11 (13.37% of ODR, ~16 Hz)
const uint8_t VAL_CTRL7    = 0x03;  // aEN=1 (bit 0), gEN=1 (bit 1): enable both accel and gyro

// ---------------- counters ----------------
uint32_t next_time    = 0;   // micros() when the next sample is due
uint32_t sample_index = 0;   // counts sample slots; skipped slots leave a gap
uint32_t sent         = 0;   // samples read OK
uint32_t dropped      = 0;   // slots missed because we were late
uint32_t read_errors  = 0;   // I2C reads that did not return 12 bytes
uint32_t last_status  = 0;
uint32_t imu_repairs  = 0;   // times the motion sensor's settings were found wrong and rewritten
uint32_t imu_retries  = 0;   // failed sensor reads that a retry (or a repair) rescued
uint32_t imu_bad_data = 0;   // reads rejected because all 12 bytes were the same (impossible for a working sensor)
uint32_t imu_ok_seq   = 0;   // seq at the last check that found the settings right: later samples aren't proven yet
uint32_t imu_check_ms = 0;
const uint32_t IMU_CHECK_MS = 1000;
uint32_t falls        = 0;   // fall events raised
uint32_t max_model_us = 0;   // slowest model run so far (must stay well below 20000)

// ---------------- model & watch UI state ----------------
float    gyro_bias[3] = {0, 0, 0};   // deg/s, measured at boot while still (gyro is recorded, not used by the models)
float    am_ring[HAR_WIN];           // last 128 accel magnitudes (g, calibrated)
int      ring_pos     = 0;           // where the next sample goes
int      ring_filled  = 0;           // how many valid samples (restart after a gap)
int      since_result = 0;
uint32_t lockout_until = 0;          // sample_index before which no new fall alarm is raised
bool     alarm_active  = false;      // true = a fall was detected and watch is asking "ARE YOU OK?"
bool     help_sent     = false;      // true = "NEED HELP" was tapped or 30 s countdown expired
uint32_t alarm_start_ms = 0;         // millis() when the fall alarm started
uint32_t last_alert_ms  = 0;
int      last_har       = -1;        // 0 = Still, 1 = Moving

// I'M OK during the laptop's voice check-in (see the 0.8 note at the top). Control bytes, never in printed text.
const uint8_t REPLY_CANCELLED = 0x18;  // instead of 'K' / 'M', or answer to 'Q': the user tapped I'M OK
const uint8_t REPLY_STILL_ON  = 0x06;  // answer to 'Q': no tap
bool     user_ok_cancel  = false;    // tapped I'M OK during this alarm: refuse the laptop's audio until it sends 'r'
bool     ok_tap_in_audio = false;    // the tap was seen inside a play / record request: resume once it's answered
float    last_peak_g    = 1.0f;

float    vx[VEC_RING], vy[VEC_RING], vz[VEC_RING];   // accel x/y/z history (g) for the confirmation stage
float    amh[VEC_RING];                              // |accel| (g) history
uint32_t seq = 0;                    // samples stored since the last gap (sample k lives at vx[k % VEC_RING])

// a "possible fall" waiting for the after-spike data
bool     pending       = false;
uint32_t pend_impact   = 0;          // seq of the impact sample
uint32_t pend_index    = 0;          // sample_index of the impact (for the event line)
float    pend_pre[3]   = {0, 0, 0};  // mean gravity direction before the spike
bool     pend_has_pre  = false;
float    pend_score    = 0, pend_peak = 0;
float    pend_min_g    = 0;          // lowest |a| in the 1 s before the spike (stage 4)

#if FALL_V2_SHADOW
// ---- upgraded pipeline (fall_v2.h): raises the alarms if V2_RAISES_ALARMS, else shadow mode ----
float*   gxh = nullptr;              // gyro history (deg/s, model axes, bias removed), VEC_RING each: in PSRAM
float*   gyh = nullptr;              // (allocBuffers), which keeps the internal RAM free for the TLS connections
float*   gzh = nullptr;
bool     v2_pending    = false;      // a V2 candidate waiting for 3.0 s of after-spike data
uint32_t v2_impact     = 0;          // seq of its spike
uint32_t v2_index      = 0;          // sample_index of its spike
float    v2_score      = 0;          // its stage 2 score
float    v2_peak       = 0;          // its peak |a| (g, axes clipped to +-4 g)
float    v2_min_g      = 99.0f;      // lowest |a| in the 1 s before its spike (logged with the alarm, like the forest's)
uint32_t v2_lockout    = 0;          // sample_index before which no new V2 candidate (5 s, like today's)
uint32_t n_v2_cand     = 0, n_v2_fall = 0, n_v2_no = 0;
uint32_t n_forest_fall = 0;          // V2 or C3 raises alarms: falls the forest pipeline would have alarmed (shadow)
bool     v1_alarm_waiting = false;   // forest raises alarms (FALL_ALARM_V2 0): it confirmed this spike, alarm once V2 has its verdict
float    v1_wait_turn  = -1.0f;
int8_t   gyro_sign     = 0;          // this watch's gyro rotation sign, measured at calibration (0 = not yet)
void fv2Step(uint32_t newest);
void fv2Confirm(bool data_ok);
// gyro sign at calibration: follow "up" with both signs through the turns between positions
fv2_gs_track gs_tr = {{{0, 0, 0}, {0, 0, 0}}, 0};
uint32_t gs_last_us = 0;
int      gs_votes_pos = 0, gs_votes_neg = 0;
void gsPoll();
#endif
#if FALL_ALARM_C3
// ---- C3 pipeline (fall_c3.h): raises the alarms ----
// Two slots: a candidate waits up to 8 s, and the 5 s lockout lets the next one start while it waits
// (gyro_common.candidates() does the same).
struct C3Cand {
  bool     active;
  bool     t1_done;                  // tier 1 ran (+5 s) and said "wait for tier 2"
  uint32_t impact;                   // seq of the spike
  uint32_t index;                    // sample_index of the spike
  float    score, peak, min_g;       // stage 2 score, peak |a| (axes clipped), lowest |a| in the 1 s before
  float    pa;                       // model A's score at tier 1
};
C3Cand   c3c[2]        = {};
uint32_t c3_lockout    = 0;          // sample_index before which no new C3 candidate (5 s)
uint32_t n_c3_cand = 0, n_c3_t1 = 0, n_c3_t2 = 0, n_c3_recov = 0, n_c3_none = 0, n_c3_gap = 0, n_c3_full = 0;
void fc3Step(uint32_t newest);
void fc3Confirm(bool data_ok);
void fc3Clear() { c3c[0].active = c3c[1].active = false; }
#endif
void raiseFallAlarm(float score, float peak, float turn, float min_g);

const char* ALERT_TEXT = "ALERT ALERT ALERT ALERT ALERT ALERT ALERT FALL DETECTEDDD!!!";
const char* ACTIVITY_NAME[2] = {"Still", "Moving"};   // HAR classes: 0 = still, 1 = moving
const char* LEVEL_NAME[SG_N_CLASSES] = {"Sleeping", "Resting", "Light", "Active"};   // short, for the screen
// the dashboard's names for the 4 levels (basestation/dashboard/metrics.py LABEL_NAMES), and one letter each
// for the printed timeline
const char* DASH_NAME[SG_N_CLASSES]   = {"Sleeping", "Resting", "Light activity", "Active"};
const char  DASH_CHAR[SG_N_CLASSES]   = {'z', '.', 'l', 'A'};

// ---------------- the dashboard summary (since boot: the watch has no real clock yet) ----------------
const int  TIMELINE_N = 60;                 // last 60 activity windows = 30 min, one character per 30 s
char       timeline[TIMELINE_N];
int        timeline_pos = 0, timeline_len = 0;
float      level_min[SG_N_CLASSES] = {0, 0, 0, 0};   // minutes at each level since boot
int        now_label = -1;                  // the level shown as "Right now"
uint32_t   now_since_ms = 0;                // millis() when it started
uint32_t   rejected = 0;                    // fall candidates that stage 3 (or 4) turned down
uint32_t   last_fall_ms = 0;                // millis() of the last fall alarm (0 = none)
float      last_fall_score = 0;
bool       fall_in_window = false;          // mark the next timeline slot with '!'

// where the 2.5 g spikes go (counted once per spike, not per overlapping window): shows which stage is strict
uint32_t   n_spikes = 0;                    // stage 1 fired
uint32_t   n_candidates = 0;                // stage 2 (forest) said fall -> candidate checked by stage 3
uint32_t   n_forest_no = 0;                 // spikes the forest didn't pass on (= spikes - candidates, roughly)
uint32_t   n_turn_no = 0;                   // stage 3 (wrist turn) rejected a candidate
uint32_t   n_dip_no = 0;                    // stage 4 (only if FALL_STAGE4) rejected a candidate
uint32_t   spike_lock = 0;                  // sample_index before which a trigger counts as the same spike

// ---------------- calibration in use (button result from flash, else watch_setup.h defaults) ----------------
float      cal_off[3]  = {ACC_OFFSET_G[0], ACC_OFFSET_G[1], ACC_OFFSET_G[2]};
float      cal_gain[3] = {ACC_GAIN[0], ACC_GAIN[1], ACC_GAIN[2]};
bool       cal_done    = false;             // true = measured on this watch with the calibration button
float      cal_worst   = 0;                 // worst | |a| - 1 g | over the 6 positions after calibrating
const uint32_t CAL_HOLD_MS = 3000;          // hold BOOT this long (no fall alert showing) to start calibrating
Preferences prefs;

// the 30 s activity levels are trustworthy only with this watch's calibration AND its axes
bool activityTrusted() { return cal_done && AXES_DONE; }

// ---------------- activity model (30 s windows, run on core 0) ----------------
// The main loop fills act_*; every 30 s it copies them to job_* and wakes activityTask, which works out the
// features, XGBoost and the live HMM while the main loop keeps sampling at 50 Hz on core 1.
float    act_x[SG_WIN], act_y[SG_WIN], act_z[SG_WIN];   // the window being filled (g, model axes)
int      act_n = 0;
float    job_x[SG_WIN], job_y[SG_WIN], job_z[SG_WIN];   // the window being worked on
uint32_t job_index = 0;                                 // sample_index of the window's last sample
volatile bool     job_busy = false;
TaskHandle_t      act_task = nullptr;
sg_hmm_state      hmm_state;
// results, written by activityTask, read by the main loop when act_new is set
volatile bool     act_new = false;
volatile int      act_label = -1;                       // 0 sleep, 1 sedentary, 2 light, 3 moderate-vigorous
float             act_proba[SG_N_CLASSES] = {0, 0, 0, 0};
int               shown_label = -1;                     // what the screen / summary show (SHOW_SLEEP applied)
float             shown_proba[SG_N_CLASSES] = {0, 0, 0, 0};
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

// ---------------- AXP2101 PMIC (Power & Battery) ----------------
void initPMIC() {
  // Enable ALDO1..4 and BLDO1..2 power rails (DSI_PWR_EN for CO5300 display + FT3168 touch)
  uint8_t ldo_en = readRegAddr(PMIC_ADDR, 0x90);
  if (ldo_en != 0xFF) {
    writeRegAddr(PMIC_ADDR, 0x90, ldo_en | 0x3F);
    delay(20);
  }
}

int readBatteryPercent() {
  uint8_t pct = readRegAddr(PMIC_ADDR, 0xA4);  // AXP2101 E-Gauge battery percentage (0..100)
  return (pct <= 100) ? (int)pct : -1;
}

// ---------------- FT3168 Touch Controller ----------------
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
  Wire.write(0x02);  // FT3168 TD_STATUS (number of touch points)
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

// ---------------- check-in events ----------------
// The USB prototype had no server link: the laptop bridge sends the Telegram alert. Here the watch only
// reports what happened on its screen, so the laptop log shows it too.
void sendEventToApp(const char* state, float confidence, const char* reply = "") {
  Out.printf("# app event: state=%s confidence=%.2f%s%s\n", state, confidence,
             strlen(reply) ? " reply=" : "", reply);
}

// ---------------- ES8311 codec setup ----------------
// Same register sequence as Espressif's es8311 driver (used by Waveshare's 08_ES8311 example), for
// MCLK = 4.096 MHz from the MCLK pin, 16 kHz, 16-bit I2S slave, analog mic, volume 85, mic gain 18 dB.
bool es8311Write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

uint8_t es8311Read(uint8_t reg) { return readRegAddr(ES8311_ADDR, reg); }

uint8_t volumeReg(int vol) { return vol <= 0 ? 0 : (uint8_t)(vol * 256 / 100 - 1); }

// '+' / '-': change the speaker volume now, keep it in flash, and play a short beep at the new level
void changeVolume(int delta) {
  speaker_volume = constrain(speaker_volume + delta, 0, 100);
  es8311Write(0x32, volumeReg(speaker_volume));
  Preferences p;
  p.begin("sgaudio", false); p.putInt("vol", speaker_volume); p.end();
  int db2 = (int)volumeReg(speaker_volume) - 191;      // half-dB steps from 0 dB
  Out.printf("# speaker volume %d/100 (DAC %+.1f dB), saved\n", speaker_volume, db2 / 2.0f);
}

void loadVolume() {
  Preferences p;
  p.begin("sgaudio", true);
  speaker_volume = p.getInt("vol", SPEAKER_VOLUME_DEFAULT);
  p.end();
}

// Which chips answer on the shared I2C bus. A mic ADC such as an ES7210 (0x40-0x43) would mean the mic is
// not on the ES8311 at all; no 0x18 means the ES8311 itself isn't answering.
void scanI2C() {
  Out.print("# I2C devices:");
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() != 0) continue;
    found++;
    const char* name = a == 0x18 ? "ES8311 codec" : a == 0x34 ? "AXP2101 power" : a == 0x38 ? "FT3168 touch" :
                       a == 0x51 ? "PCF85063 clock" : (a == 0x6A || a == 0x6B) ? "QMI8658 IMU" :
                       (a >= 0x40 && a <= 0x43) ? "ES7210 mic ADC?" : "?";
    Out.printf(" 0x%02X (%s)", a, name);
  }
  Out.printf("%s\n", found ? "" : " none");
}

bool initES8311() {
  bool ok = true;
  ok &= es8311Write(0x00, 0x1F);                        // reset
  ok &= es8311Write(0x00, 0x00);
  ok &= es8311Write(0x00, 0x80);                        // power-on command
  ok &= es8311Write(0x01, 0x3F);                        // all clocks on, MCLK from the MCLK pin
  ok &= es8311Write(0x06, es8311Read(0x06) & ~0x20);    // BCLK not inverted
  // clock dividers for 4.096 MHz / 16 kHz: pre_div 1, x1, adc/dac div 1, single speed, lrck 0x00FF, bclk div 4, osr 0x10
  ok &= es8311Write(0x02, es8311Read(0x02) & 0x07);
  ok &= es8311Write(0x03, 0x10);
  ok &= es8311Write(0x04, 0x10);
  ok &= es8311Write(0x05, 0x00);
  ok &= es8311Write(0x06, (es8311Read(0x06) & 0xE0) | 0x03);
  ok &= es8311Write(0x07, es8311Read(0x07) & 0xC0);
  ok &= es8311Write(0x08, 0xFF);
  ok &= es8311Write(0x00, es8311Read(0x00) & 0xBF);     // slave mode
  ok &= es8311Write(0x09, 0x0C);                        // DAC input: I2S, 16-bit
  ok &= es8311Write(0x0A, 0x0C);                        // ADC output: I2S, 16-bit
  ok &= es8311Write(0x0D, 0x01);                        // power up analog
  ok &= es8311Write(0x0E, 0x02);                        // enable PGA + ADC modulator
  ok &= es8311Write(0x12, 0x00);                        // power up DAC
  ok &= es8311Write(0x13, 0x10);                        // enable output driver
  ok &= es8311Write(0x1C, 0x6A);                        // ADC EQ bypass, remove DC offset
  ok &= es8311Write(0x37, 0x08);                        // DAC EQ bypass
  ok &= es8311Write(0x17, 0xC8);                        // ADC volume
  ok &= es8311Write(0x14, 0x1A);                        // analog mic, max PGA gain
  ok &= es8311Write(0x32, volumeReg(speaker_volume));   // DAC volume
  ok &= es8311Write(0x16, MIC_GAIN);                    // ADC gain scale
  return ok;
}

// ---------------- ES7210 mic ADC ----------------
// On this board the two mics go through an ES7210, NOT the ES8311 (Waveshare docs: "Microphone ADC | ES7210",
// GPIO42 = "I2S capture data from ES7210 to ESP32-S3"). The ES8311 only drives the speaker. Without this setup
// the ES7210 stays off and the mic reads all zeros. Register sequence ported from Espressif's esp_codec_dev
// es7210.c (open -> set 16-bit standard I2S -> start), I2S slave, MCLK 4.096 MHz from the ESP32, MIC1 + MIC2.
// MIC1 comes out on the left slot, MIC2 on the right.
uint8_t es7210_addr = 0;                             // found at boot: 0x40-0x43 depending on the AD0/AD1 straps

bool es7210Write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(es7210_addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

uint8_t es7210Read(uint8_t reg) { return readRegAddr(es7210_addr, reg); }

bool es7210Bits(uint8_t reg, uint8_t mask, uint8_t val) {   // es7210_update_reg_bit
  return es7210Write(reg, (es7210Read(reg) & ~mask) | (mask & val));
}

bool es7210MicSelect() {                             // es7210_mic_select(MIC1 | MIC2)
  bool ok = true;
  for (uint8_t i = 0; i < 4; i++) ok &= es7210Bits(0x43 + i, 0x10, 0x00);
  ok &= es7210Write(0x4B, 0xFF);
  ok &= es7210Write(0x4C, 0xFF);
  for (uint8_t mic = 0; mic < 2; mic++) {            // MIC1 (reg 0x43), MIC2 (reg 0x44)
    ok &= es7210Bits(0x01, 0x0B, 0x00);              // clocks for ADC1/2 on
    ok &= es7210Write(0x4B, 0x00);                   // MIC1/2 bias, ADC and PGA powered
    ok &= es7210Bits(0x43 + mic, 0x10, 0x10);        // PGA on
    ok &= es7210Bits(0x43 + mic, 0x0F, ES7210_MIC_GAIN);
  }
  ok &= es7210Write(0x12, 0x00);                     // not TDM
  return ok;
}

bool initES7210() {
  es7210_addr = 0;
  for (uint8_t a = 0x40; a <= 0x43 && !es7210_addr; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) es7210_addr = a;
  }
  if (!es7210_addr) return false;
  bool ok = true;
  // open
  ok &= es7210Write(0x00, 0xFF);                     // reset
  ok &= es7210Write(0x00, 0x41);
  ok &= es7210Write(0x01, 0x3F);                     // clocks off for now
  ok &= es7210Write(0x09, 0x30);                     // chip state cycle
  ok &= es7210Write(0x0A, 0x30);                     // power-on state cycle
  ok &= es7210Write(0x23, 0x2A);                     // high-pass filters
  ok &= es7210Write(0x22, 0x0A);
  ok &= es7210Write(0x20, 0x0A);
  ok &= es7210Write(0x21, 0x2A);
  ok &= es7210Bits(0x08, 0x01, 0x00);                // slave: the ESP32 drives BCLK / LRCK
  ok &= es7210Write(0x40, 0x43);                     // analog power, VDDA 3.3 V
  ok &= es7210Write(0x41, 0x70);                     // MIC1/2 bias 2.87 V
  ok &= es7210Write(0x42, 0x70);                     // MIC3/4 bias 2.87 V
  ok &= es7210Write(0x07, 0x20);                     // OSR
  ok &= es7210Write(0x02, 0xC1);                     // clock divider for MCLK 4.096 MHz / 16 kHz, clear state
  ok &= es7210MicSelect();
  uint8_t clock_on = es7210Read(0x01);               // driver keeps this as off_reg and restores it in start
  // 16-bit, standard I2S
  ok &= es7210Write(0x11, (es7210Read(0x11) & 0x1F) | 0x60);
  ok &= es7210Write(0x11, es7210Read(0x11) & 0xFC);
  // start
  ok &= es7210Write(0x01, clock_on);
  ok &= es7210Write(0x06, 0x00);                     // power up
  ok &= es7210Write(0x40, 0x43);
  for (uint8_t r = 0x47; r <= 0x4A; r++) ok &= es7210Write(r, 0x08);   // MIC1-4 power
  ok &= es7210MicSelect();
  ok &= es7210Write(0x40, 0x43);
  ok &= es7210Write(0x00, 0x71);
  ok &= es7210Write(0x00, 0x41);
  return ok;
}

void initAudio() {
  i2s.setPins(I2S_BCLK_PIN, I2S_WS_PIN, I2S_DOUT_PIN, I2S_DIN_PIN, I2S_MCLK_PIN);
  bool i2s_ok = i2s.begin(I2S_MODE_STD, AUDIO_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH);
  pinMode(PA_EN_PIN, OUTPUT);
  digitalWrite(PA_EN_PIN, HIGH);                        // speaker amplifier on
  bool codec_ok = i2s_ok && initES8311();               // the codecs need MCLK running, so I2S first
  bool mic_ok = i2s_ok && initES7210();
  audio_ok = i2s_ok && codec_ok;
  Out.printf("# audio: I2S %s, ES8311 speaker (0x%02X) %s, ES7210 mic ", i2s_ok ? "OK" : "FAILED",
             ES8311_ADDR, codec_ok ? "OK" : "FAILED");
  if (es7210_addr) Out.printf("(0x%02X) %s", es7210_addr, mic_ok ? "OK" : "FAILED");
  else Out.print("NOT FOUND at 0x40-0x43 (mic will read zeros)");
  Out.printf(" @ %lu Hz\n", (unsigned long)AUDIO_RATE);
}

void writeSilenceI2S() {
  if (!audio_ok) return;
  int16_t zeros[256] = {0};
  i2s.write((uint8_t*)zeros, sizeof(zeros));
}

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
    gsPoll();                                         // calibration: keep following the wrist's turn
#endif
  }
  writeSilenceI2S();
}

// Play one spoken prompt from flash (VP_RATE = 8 kHz) on the 16 kHz speaker: every sample is followed by the
// midpoint to the next one. Stops early if BOOT is pressed (calibration uses BOOT to cancel). false = stopped.
bool playPrompt(const int16_t* pcm, size_t n) {
  if (!audio_ok || !CAL_VOICE) return true;
  const size_t CHUNK = 128;                         // input samples per write (16 ms)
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
    gsPoll();                                         // calibration: keep following the wrist's turn
#endif
  }
  writeSilenceI2S();
  return true;
}
#define PLAY_PROMPT(arr) playPrompt(arr, sizeof(arr) / sizeof(arr[0]))

void playFallAlertTone() {
  playToneI2S(880.0f, 180);
  playToneI2S(660.0f, 180);
  playToneI2S(880.0f, 220);
}

bool readExact(Stream& src, uint8_t* dst, size_t len, uint32_t timeoutMs = 1500) {
  size_t got = 0;
  uint32_t t0 = millis();
  while (got < len && millis() - t0 < timeoutMs) {
    int avail = src.available();
    if (avail > 0) {
      size_t want = (size_t)avail < len - got ? (size_t)avail : len - got;
      got += src.readBytes(dst + got, want);
    } else {
      delay(1);
    }
  }
  return got == len;
}

// During a fall alert: is I'M OK being pressed right now (the I'm OK button, or BOOT)? Used inside the play /
// record requests, which can keep the loop busy for seconds while the laptop's check-in talks and listens.
bool okPressedNow() {
  if (!alarm_active) return false;
  if (digitalRead(BTN_BOOT_PIN) == LOW) return true;
  return uiOkPressed();
}

void noteOkTap() { user_ok_cancel = true; ok_tap_in_audio = true; }   // the loop resumes once the reply is sent

// 'P' + uint16_le(n) + int16_le[n]  -> play on the speaker, reply 'K'   (same protocol as the USB prototype)
// After I'M OK: read the samples but don't play them, and reply REPLY_CANCELLED instead of 'K'.
void handlePlay(Stream& src) {
  uint8_t hdr[2];
  if (!readExact(src, hdr, 2, 1000)) return;
  uint16_t n_total = hdr[0] | (hdr[1] << 8);
  if (n_total == 0) { writeSilenceI2S(); src.write(user_ok_cancel ? REPLY_CANCELLED : (uint8_t)'K'); return; }

  const size_t CHUNK = 128;
  int16_t pcm[CHUNK], stereo[CHUNK * 2];
  uint16_t remaining = n_total;
  while (remaining > 0) {
    uint16_t n = remaining > CHUNK ? CHUNK : remaining;
    if (!readExact(src, (uint8_t*)pcm, n * sizeof(int16_t), 1500)) return;
    if (audio_ok && !user_ok_cancel) {
      for (uint16_t i = 0; i < n; i++) stereo[2 * i] = stereo[2 * i + 1] = pcm[i];
      i2s.write((uint8_t*)stereo, n * 2 * sizeof(int16_t));
    }
    remaining -= n;
  }
  if (!user_ok_cancel && okPressedNow()) noteOkTap();
  if (user_ok_cancel) writeSilenceI2S();
  src.write(user_ok_cancel ? REPLY_CANCELLED : (uint8_t)'K');
}

// 'L' + uint16_le(n)  -> reply 'M' + int16_le[n] from the mic   (same protocol as the USB prototype)
// After I'M OK: reply REPLY_CANCELLED instead. A tap during the recording sends silence for the rest of it.
void handleListen(Stream& src) {
  uint8_t hdr[2];
  if (!readExact(src, hdr, 2, 1000)) return;
  uint16_t remaining = hdr[0] | (hdr[1] << 8);
  if (user_ok_cancel) { src.write(REPLY_CANCELLED); return; }
  src.write('M');

  const size_t CHUNK = 128;
  int16_t stereo[CHUNK * 2], mono[CHUNK];
  uint32_t chunks = 0;
  while (remaining > 0) {
    uint16_t n = remaining > CHUNK ? CHUNK : remaining;
    if (!user_ok_cancel && ++chunks % 12 == 0 && okPressedNow()) noteOkTap();   // every ~0.1 s
    size_t got = (audio_ok && !user_ok_cancel) ? i2s.readBytes((char*)stereo, n * 2 * sizeof(int16_t)) : 0;
    size_t frames = got / (2 * sizeof(int16_t));
    for (uint16_t i = 0; i < n; i++)
      mono[i] = i < frames ? micSample(stereo, i) : 0;
    src.write((const uint8_t*)mono, n * sizeof(int16_t));
    remaining -= n;
  }
}

// 'm': 2 s mic test that says WHERE it fails. Run it once in silence and once while talking near the watch.
//   no frames at all          -> the ESP32's I2S receive side isn't running (software/config)
//   frames, but every one 0   -> nothing arrives on the data-in pin: wrong DIN pin, or the ES8311 ADC isn't
//                                sending (codec setup), or the mic is on another chip (see the I2C scan)
//   noise that doesn't change when you talk -> the digital path works but the analog mic path doesn't
//                                (mic input/PGA setting, or hardware)
//   level that jumps when you talk -> the mic works
void testMicLevel() {
  scanI2C();
  if (!audio_ok) { Out.println("# mic test: audio not initialised (see the '# audio:' boot line)"); return; }
  Out.printf("# ES8311 chip id 0x%02X%02X (expect 0x8311), ADC regs: 0x0A=%02X 0x0E=%02X 0x14=%02X 0x16=%02X 0x17=%02X\n",
             es8311Read(0xFD), es8311Read(0xFE), es8311Read(0x0A), es8311Read(0x0E), es8311Read(0x14),
             es8311Read(0x16), es8311Read(0x17));
  if (es7210_addr)
    Out.printf("# ES7210 mic ADC at 0x%02X: 0x01 clocks=%02X 0x06 power=%02X 0x08 mode=%02X 0x11 format=%02X "
               "0x43/0x44 gain=%02X/%02X 0x4B power=%02X\n", es7210_addr, es7210Read(0x01), es7210Read(0x06),
               es7210Read(0x08), es7210Read(0x11), es7210Read(0x43), es7210Read(0x44), es7210Read(0x4B));
  else
    Out.println("# ES7210 mic ADC: not found at 0x40-0x43, so nothing drives the mic data pin");
  const size_t CHUNK = 128;
  int16_t stereo[CHUNK * 2];
  int32_t peak[2] = {0, 0};
  uint32_t zeros[2] = {0, 0}, frames_total = 0;
  double sum_sq[2] = {0, 0};
  for (int rem = 2 * AUDIO_RATE; rem > 0; rem -= CHUNK) {
    size_t n = rem > (int)CHUNK ? CHUNK : (size_t)rem;
    size_t frames = i2s.readBytes((char*)stereo, n * 2 * sizeof(int16_t)) / (2 * sizeof(int16_t));
    frames_total += frames;
    for (size_t i = 0; i < frames; i++) {
      for (int ch = 0; ch < 2; ch++) {
        int32_t v = stereo[2 * i + ch];
        int32_t a = v < 0 ? -v : v;
        if (a > peak[ch]) peak[ch] = a;
        if (v == 0) zeros[ch]++;
        sum_sq[ch] += (double)v * v;
      }
    }
  }
  for (int ch = 0; ch < 2; ch++) {
    float rms = frames_total ? sqrtf((float)(sum_sq[ch] / frames_total)) / 32768.0f : 0.0f;
    Out.printf("# mic test (2 s) %s channel: peak=%ld/32767, rms=%.4f, zero samples %.0f%%\n", ch ? "right" : "left",
               (long)peak[ch], rms, frames_total ? 100.0f * zeros[ch] / frames_total : 100.0f);
  }
  const char* verdict;
  if (frames_total == 0) verdict = "NO DATA from I2S: the receive side isn't running (config, not hardware)";
  else if (peak[0] == 0 && peak[1] == 0) verdict = "ALL ZEROS: nothing on the data-in pin. Check the ES7210 line above (found? registers set?), then the DIN pin (GPIO42)";
  else if (peak[0] < 50 && peak[1] < 50) verdict = "very quiet: run it again while talking. If it stays this low, the analog mic path (PGA / mic input / hardware)";
  else verdict = "signal present: compare with a run while talking; if talking raises the peak a lot, the mic works";
  Out.printf("# mic test: %lu frames (expected %lu). %s\n", (unsigned long)frames_total, (unsigned long)(2 * AUDIO_RATE), verdict);
}

// ---------------- clock: Wi-Fi time (NTP), kept in the PCF85063 clock chip across reboots ----------------
const uint8_t  RTC_ADDR   = 0x51;
volatile bool  ntp_synced = false;             // set by the SNTP callback; the loop then saves the time to the chip

uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }
bool    clockValid()       { return time(nullptr) > 1735689600; }   // later than 1 Jan 2025 = it has been set

// The chip holds LOCAL time (TIME_ZONE). PCF85063 registers 0x04..0x0A: seconds (bit 7 = the oscillator stopped,
// so the time is not valid), minutes, hours (24 h), day, weekday, month, year 00..99.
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
  Wire.write(dec2bcd(t.tm_sec));                  // writing the seconds also clears the "oscillator stopped" bit
  Wire.write(dec2bcd(t.tm_min));
  Wire.write(dec2bcd(t.tm_hour));
  Wire.write(dec2bcd(t.tm_mday));
  Wire.write((uint8_t)t.tm_wday);
  Wire.write(dec2bcd(t.tm_mon + 1));
  Wire.write(dec2bcd(t.tm_year % 100));
  bool ok = Wire.endTransmission() == 0;
  Out.printf("# clock: Wi-Fi time %04d-%02d-%02d %02d:%02d:%02d, %s\n", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
             t.tm_hour, t.tm_min, t.tm_sec, ok ? "saved in the clock chip" : "clock chip did not answer (not saved)");
}

void onTimeSync(struct timeval*) { ntp_synced = true; }

void initClock() {
  setenv("TZ", TIME_ZONE, 1);
  tzset();
  bool from_chip = rtcToSystem();
  sntp_set_time_sync_notification_cb(onTimeSync);
  configTzTime(TIME_ZONE, "pool.ntp.org", "time.google.com");   // keeps retrying until Wi-Fi is up
  if (from_chip) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    Out.printf("# clock: %02d:%02d from the clock chip; Wi-Fi time will correct it\n", t.tm_hour, t.tm_min);
  } else {
    Out.println("# clock: not set yet; it shows --:-- until the watch gets the time over Wi-Fi");
  }
}

// ---------------- battery (AXP2101) ----------------
bool batteryCharging() {
  uint8_t st = readRegAddr(PMIC_ADDR, 0x01);       // status 2: bits 6:5 = 01 while charging (as XPowersLib reads it)
  return st != 0xFF && ((st >> 5) & 0x03) == 0x01;
}

// ---------------- latest-ui: the screens of the Figma storyboard ("Fall detection watch", Concept V2) ----------------
// 410 x 502 AMOLED, black background (saves battery), mint accents. Text comes from ui_fonts.h (anti-aliased, see ui_text.h).
//
//   Quick Help  <- swipe right --  Home (clock)  -- swipe left ->  Settings -> Language / Wi-Fi / Display / ...
//   Fall detected (any screen) -> Listening -> Processing -> You're OK  |  Help requested
//
// Navigation screens react to a TAP (finger lifted without moving) or a SWIPE, so a swipe never presses a button.
// Fall screens react to a PRESS (finger down), so I'm OK / Call for help answer at once, as before.
// Drawing a whole new screen takes ~40 ms (2 missed samples: the fall windows restart, 2.5 s), as the old home screen
// did. Updates inside a screen (clock, countdown, timers) redraw one box of a few ms.
#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
// Dark theme with mint: black background (saves battery on AMOLED), white text, mint (#D4F4DC) for safe / main
// actions with black text on it, soft red for help actions.
const uint16_t C_BG = 0x0000, C_INK = 0xFFFF;
const uint16_t C_BLACK = 0x0000, C_WHITE = 0xFFFF;
const uint16_t C_DIM = RGB565(160, 164, 172), C_FAINT = RGB565(160, 164, 172);     // secondary text
const uint16_t C_MINT = RGB565(212, 244, 220), C_RED_SOFT = RGB565(253, 220, 220), C_NEUTRAL = RGB565(42, 45, 51),
               C_LINE = RGB565(40, 42, 46);
const uint16_t C_T_GREEN = RGB565(111, 214, 138), C_T_RED = RGB565(240, 123, 123), C_T_BLUE = RGB565(143, 180, 245),
               C_T_AMBER = RGB565(233, 180, 76);                                   // coloured text on black
const int WIFI_WEAK_RSSI = -80;                     // dBm: below this the Wi-Fi icon is yellow (ESP32 holds a link to ~-85)
const uint16_t C_ALERT = RGB565(255, 50, 50), C_BATT = RGB565(76, 218, 50);   // fall title, battery fill
const uint16_t C_RED = RGB565(240, 123, 123);                                        // strong red buttons (black text)
const uint16_t C_GREEN_DARK = RGB565(27, 122, 58), C_RED_DARK = RGB565(179, 38, 30); // on mint / soft red
const uint16_t C_DOT_ON = C_MINT, C_DOT_OFF = RGB565(74, 74, 74);                    // page dots

#define TOUCH_FLIP_X  0       // 1 if taps land on the mirror-image button (as in the recorder firmware)
const uint32_t UI_IDLE_MS = 30000;   // a menu screen left alone goes back to the clock
const uint32_t UI_OK_MS   = 10000;   // "You're OK" goes back to the clock
const int      UI_LISTEN_S = 7;     // seconds of voice recorded per check-in attempt (CV_RECORD_S)

// screens and buttons (plain ints: the Arduino tools put function prototypes above any enum)
enum { SCR_HOME, SCR_QUICK, SCR_CALL, SCR_SETTINGS, SCR_LANG, SCR_WIFI, SCR_DISPLAY, SCR_SOUND, SCR_CONTACTS,
       SCR_ABOUT, SCR_FALL, SCR_PROC, SCR_OK, SCR_HELP, SCR_WIFI_SCAN, SCR_WIFI_QR, SCR_WIFI_DONE };
enum { B_NONE = 0, B_HOME, B_QUICK, B_SETTINGS, B_CALL, B_SOS, B_ENDCALL, B_BACK, B_SET_WIFI, B_SET_DISPLAY,
       B_SET_SOUND, B_SET_LANG, B_SET_CONTACTS, B_SET_ABOUT, B_LANG0, B_LANG1, B_LANG2, B_LANG3, B_MINUS, B_PLUS,
       B_OK, B_HELP, B_STOP, B_WIFI_CHANGE, B_NET0, B_NET1, B_NET2, B_NET3, B_NET4, B_WIFI_CANCEL, B_WIFI_RESCAN,
       B_WIFI_BACK, B_WIFI_FORGET, B_WIFI_MANUAL };
enum { PH_ASK, PH_LISTEN, PH_COUNT, PH_SEND };       // the lower half of the fall screen
enum { EV_NONE, EV_PRESS, EV_TAP, EV_SWIPE_L, EV_SWIPE_R };

struct UiBtn { int16_t x, y, w, h; uint8_t id; };
UiBtn    ui_btn[10];
int      ui_nbtn   = 0;
int      ui_screen = SCR_HOME;
uint32_t ui_since  = 0;                              // millis() when this screen was drawn (or last touched)
int      ui_lang   = 0;                              // 0 English, 1 Mandarin Chinese, 2 Malay, 3 Tamil (saved)
int      ui_bright = 80;                             // screen brightness % (saved)
int      cur_har   = -1;                             // latest still / moving answer (runModels); not shown any more
const char* LANG_NAMES[4] = {"English", "Mandarin Chinese", "Malay", "Tamil"};

char     h_clock[6] = "", h_date[64] = "";           // what the home screen shows now ("" = not drawn)
int      h_wifi = -1, h_batt = -2;
bool     h_chg = false;

// ---- settings kept in flash ----
void uiApplyBrightness() { ((Arduino_CO5300*)gfx)->setBrightness((uint8_t)(ui_bright * 255 / 100)); }

// ---------------- screen power (battery) ----------------
// Left alone, the screen dims after 15 s and switches off after 30 s; a touch or the side button brings it back
// (the touch that wakes it does nothing else). A fall alert, and Wi-Fi setup, keep it on.
const uint32_t SCR_DIM_MS = 15000, SCR_OFF_MS = 30000;
uint32_t scr_active  = 0;        // last touch, button press or alert
int      scr_state   = 0;        // 0 on, 1 dimmed, 2 off
bool     scr_swallow = false;    // the release of the touch that woke the screen

void drawHome();

void screenWake() {
  scr_active = millis();
  if (scr_state == 0) return;
  bool was_off = scr_state == 2;
  scr_state = 0;
  if (was_off) gfx->displayOn();
  uiApplyBrightness();
  if (was_off && ui_screen == SCR_HOME) drawHome();   // nothing was drawn while it was off: fresh clock and icons
}
void uiLoadSettings() {
  Preferences p;
  p.begin("sgui", true);
  ui_lang   = p.getUChar("lang", 0) % 4;
  ui_bright = constrain((int)p.getUChar("bright", 80), 20, 100);
  p.end();
  uiApplyBrightness();
}
void uiSaveSettings() {
  Preferences p;
  p.begin("sgui", false);
  p.putUChar("lang", (uint8_t)ui_lang);
  p.putUChar("bright", (uint8_t)ui_bright);
  p.end();
}

// ---- touch: press / tap / swipe, polled at most every 20 ms ----
int uiTouchPoll(int& x, int& y) {
  static bool down = false;
  static int x0 = 0, y0 = 0, xl = 0, yl = 0;
  static uint32_t last = 0;
  if (millis() - last < 20) return EV_NONE;
  last = millis();
  uint16_t tx = 0, ty = 0;
  if (readTouch(tx, ty)) {
    int px = TOUCH_FLIP_X ? LCD_WIDTH - 1 - tx : tx;
    xl = px; yl = ty;
    if (!down) { down = true; x0 = px; y0 = ty; x = px; y = ty; return EV_PRESS; }
    return EV_NONE;
  }
  if (!down) return EV_NONE;
  down = false;
  int dx = xl - x0, dy = yl - y0;
  x = x0; y = y0;
  if (abs(dx) > 70 && abs(dx) > 2 * abs(dy)) return dx > 0 ? EV_SWIPE_R : EV_SWIPE_L;
  if (abs(dx) < 35 && abs(dy) < 35) return EV_TAP;
  return EV_NONE;
}

int uiHit(int x, int y) {
  for (int i = 0; i < ui_nbtn; i++) {
    const UiBtn& b = ui_btn[i];
    if (x >= b.x - 8 && x < b.x + b.w + 8 && y >= b.y - 8 && y < b.y + b.h + 8) return b.id;
  }
  return B_NONE;
}

// During a fall alert: the button under a NEW press (B_NONE if none).
int uiAlarmPress() {
  int x, y;
  return uiTouchPoll(x, y) == EV_PRESS ? uiHit(x, y) : B_NONE;
}

bool uiOkPressed() { return uiAlarmPress() == B_OK; }   // for okPressedNow(), above this section

// ---- drawing helpers ----
void uiAddBtn(int x, int y, int w, int h, int id) {
  if (ui_nbtn < (int)(sizeof(ui_btn) / sizeof(ui_btn[0]))) ui_btn[ui_nbtn++] = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (uint8_t)id};
}

void uiAnimClear();

void uiNew(int screen) {
  gfx->fillScreen(C_BG);
  uiAnimClear();
  ui_nbtn = 0;
  ui_screen = screen;
  ui_since = millis();
}

// Big buttons (fall, Quick Help) use a larger bold font and radius; the text is centred on the box either way.
// The first font if s fits in maxw, else the second (long Malay / Tamil words). ui_strings.py lists both fonts.
const UiFont& uiFit(const UiFont& a, const UiFont& b, const char* s, int maxw) { return uiTextWidth(a, s) <= maxw ? a : b; }

void uiButtonF(const char* label, int x, int y, int w, int h, uint16_t bg, int id, const UiFont& f0, int r) {
  const UiFont& f = &f0 == &F_BTN_L ? uiFit(F_BTN_L, F_BOLD25, label, w - 10) : f0;
  uiShape(gfx, x, y, w, h, r, bg, C_BG);
  int base = y + h / 2 + (f.ascent * 3 / 4 + 1) / 2;              // capitals (~3/4 of the ascent) centred
  uiTextCentered(gfx, f, label, base, bg == C_NEUTRAL ? C_WHITE : C_BLACK, bg, x, w);   // mint / red: black
  if (id != B_NONE) uiAddBtn(x, y, w, h, id);
}

void uiButton(const char* label, int x, int y, int w, int h, uint16_t bg, int id) {
  uiButtonF(label, x, y, w, h, bg, id, F_BOLD25, 16);   // 25 px bold: readable for older eyes
}

void uiTitle(const char* s, int baseline, uint16_t c) { uiTextCentered(gfx, F_TITLE, s, baseline, c, C_BG); }

// ---------------- "..." that counts: 1 dot, 2 dots, 3 dots, again ----------------
// Text ending in "..." is drawn by uiTextDots: the words stay put (left edge fixed where the full text would be
// centred) and only the dots change. uiAnimTick redraws them; it runs from loop() and from every wait for the server,
// so the screen keeps moving while the watch is busy.
struct UiAnim { const UiFont* f; char base[128]; int x, w, baseline; uint16_t fg; int n; };
UiAnim   ui_anim[3];
int      ui_nanim = 0;
uint32_t ui_anim_t = 0;
const uint32_t UI_ANIM_MS = 450;

void uiAnimClear() { ui_nanim = 0; }
void uiAnimDropBelow(int y) {                          // forget animations whose line is at or below y
  int k = 0;
  for (int i = 0; i < ui_nanim; i++) if (ui_anim[i].baseline < y) ui_anim[k++] = ui_anim[i];
  ui_nanim = k;
}
void uiAnimDropAt(int baseline) {
  int k = 0;
  for (int i = 0; i < ui_nanim; i++) if (ui_anim[i].baseline != baseline) ui_anim[k++] = ui_anim[i];
  ui_nanim = k;
}

void uiAnimDraw(int i) {                               // an index, not UiAnim&: Arduino puts prototypes above structs
  UiAnim& a = ui_anim[i];
  char t[136];
  snprintf(t, sizeof(t), "%s%.*s", a.base, a.n, "...");
  uiTextBox(gfx, *a.f, t, a.x, a.w, a.baseline, UI_LEFT, a.fg, C_BG);
}

// s centred in [bx, bx + bw) at baseline; if it ends in "...", the dots animate.
void uiTextDots(const UiFont& f, const char* s, int bx, int bw, int baseline, uint16_t fg) {
  uiAnimDropAt(baseline);
  s = uiTr(s);                                         // translated words keep the "..." at the end
  size_t n = strlen(s);
  uiTextBox(gfx, f, s, bx, bw, baseline, UI_CENTER, fg, C_BG);
  if (n < 4 || strcmp(s + n - 3, "...") != 0 || ui_nanim >= 3) return;
  UiAnim& a = ui_anim[ui_nanim++];
  a.f = &f;
  snprintf(a.base, sizeof(a.base), "%.*s", (int)(n - 3), s);
  a.w = uiTextWidth(f, s) + 2;
  a.x = bx + (bw - uiTextWidth(f, s)) / 2;
  a.baseline = baseline; a.fg = fg; a.n = 3;
}

void uiAnimTick() {
  if (!ui_nanim || scr_state == 2 || millis() - ui_anim_t < UI_ANIM_MS) return;
  ui_anim_t = millis();
  for (int i = 0; i < ui_nanim; i++) { ui_anim[i].n = ui_anim[i].n % 3 + 1; uiAnimDraw(i); }
}

// Stop animating (e.g. the alert went out): the line keeps its three dots.
void uiAnimStop() {
  for (int i = 0; i < ui_nanim; i++) { ui_anim[i].n = 3; uiAnimDraw(i); }
  ui_nanim = 0;
}

// ---------------- Wi-Fi icon (fan of two arcs over a wedge), smooth edges ----------------
// x, y = top-left of a 30 x 24 box; the fan's point is at the bottom centre. 4 x 4 samples per pixel.
void uiWifiIcon(int x, int y, uint16_t c) {
  const int W = 30, H = 24;
  static uint16_t buf[W * H];
  uint16_t pal[17];
  for (int a = 0; a <= 16; a++) pal[a] = uiBlend(C_BG, c, (a * 15 + 8) / 16);
  const float cx = W / 2.0f, cy = H - 1.0f, R = 21.0f;
  for (int py = 0; py < H; py++)
    for (int px = 0; px < W; px++) {
      int hit = 0;
      for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
          float dx = px + (sx + 0.5f) / 4 - cx, dy = cy - (py + (sy + 0.5f) / 4);
          if (dy <= 0 || fabsf(dx) > dy) continue;            // inside the 90 degree fan pointing up
          float r = sqrtf(dx * dx + dy * dy) / R;
          if (r <= 0.32f || (r >= 0.48f && r <= 0.68f) || (r >= 0.82f && r <= 1.0f)) hit++;
        }
      buf[py * W + px] = pal[hit];
    }
  gfx->draw16bitRGBBitmap(x, y, buf, W, H);
}

void uiBottomButton(const char* label, int id, uint16_t bg) { uiButton(label, 60, 380, 290, 60, bg, id); }

// A round icon: a filled circle with one glyph of F_ICON_BIG in the middle ('C' check, 'P' phone, 'W' warning).
void uiCircleIcon(const char* glyph, int cy, uint16_t bg, uint16_t fg) {
  uiDisc(gfx, LCD_WIDTH / 2, cy, 52, bg, C_BG);
  const UiGlyph* g = uiGlyph(F_ICON_BIG, glyph[0]);
  uiTextCentered(gfx, F_ICON_BIG, glyph, cy - (g->yo + g->h / 2), fg, bg);   // glyph box centred on the circle
}

// Page dots under Home, Quick Help and Settings: 0 Quick Help, 1 Home, 2 Settings. The current page is mint;
// the others are grey and can be tapped (a 60 x 56 area round each, the dots alone are too small to hit).
void uiDots(int active) {
  const int ids[3] = {B_QUICK, B_HOME, B_SETTINGS};
  for (int i = 0; i < 3; i++) {
    int cx = 169 + 36 * i;                           // 18 px dots (were 14), 36 px apart
    uiDisc(gfx, cx, 470, 9, i == active ? C_DOT_ON : C_DOT_OFF, C_BG);
    if (i != active) uiAddBtn(cx - 18, 444, 36, 56, ids[i]);
  }
}

// ---------------- home: the watch face ----------------
bool home_nowifi = false;   // the home layout in use (drawHome picks it; a change of Wi-Fi redraws the screen)

// level: 0 no Wi-Fi (red), 1 weak (yellow), 2 good (green)
int wifiLevel() {
  if (WiFi.status() != WL_CONNECTED) return 0;
  return WiFi.RSSI() < WIFI_WEAK_RSSI ? 1 : 2;
}

void uiHomeWifi(int level) {
  gfx->fillRect(36, 20, 190, 36, C_BG);
  const char* s = level ? "Wi-Fi" : "No Wi-Fi";
  uint16_t c = level == 2 ? C_T_GREEN : level == 1 ? C_T_AMBER : C_T_RED;
  uiWifiIcon(40, 22, c);
  uiText(gfx, F_BODY, s, 76, 45, C_INK, C_BG);
  h_wifi = level;
}

// Under the "Fall detection active" pill while there is no Wi-Fi: red, blinking.
void uiHomeNoWifiTick(bool force) {
  static uint32_t t = 0;
  static int8_t shown = -1;                          // -1 cleared, 0 off phase, 1 on phase
  if (h_wifi > 0) {
    if (shown != -1 || force) { gfx->fillRect(30, 358, 350, 34, C_BG); shown = -1; }
    return;
  }
  if (!force && shown != -1 && millis() - t < 600) return;
  t = millis();
  int on = shown == 1 ? 0 : 1;
  if (on) uiTextBox(gfx, F_BOLD25, "PLEASE CONNECT TO WI-FI", 30, 350, 385, UI_CENTER, C_ALERT, C_BG);
  else    gfx->fillRect(30, 358, 350, 34, C_BG);
  shown = on;
}

void uiHomeBattery(int pct, bool chg) {
  char t[12];
  if (pct < 0) strcpy(t, "--%");
  else snprintf(t, sizeof(t), "%s%d%%", chg ? "+" : "", pct);
  uint16_t c = pct >= 0 && pct <= 15 && !chg ? C_T_RED : chg ? C_T_GREEN : C_INK;
  uiTextBox(gfx, F_BODY, t, 222, 94, 45, UI_RIGHT, c, C_BG);
  // battery icon: white outline, filled up to the level (green, red when low, grey when unknown)
  uiShape(gfx, 318, 26, 44, 20, 6, C_WHITE, C_BG);
  uint16_t fc = pct < 0 ? C_DOT_OFF : (pct <= 15 && !chg) ? C_T_RED : C_BATT;
  int lvl = pct < 0 ? 100 : constrain(pct, 0, 100);
  int split = 322 + (36 * lvl / 100 + 1) / 2 * 2;                  // even, so the screen draws it cleanly
  uiShape(gfx, 322, 30, 36, 12, 3, fc, C_WHITE, split, C_BG);
  h_batt = pct; h_chg = chg;
}

// Called from the loop (not during a fall alert or calibration). all = draw every piece now; otherwise at most one
// piece per call, so drawing never holds up the 50 Hz sampling for long.
void homeTick(bool all = false) {
  static uint32_t last_check = 0, last_batt = 0;
  if (ui_screen != SCR_HOME) {                       // menus go back to the clock when left alone
    uint32_t idle = ui_screen == SCR_OK ? UI_OK_MS : UI_IDLE_MS;
    if (ui_screen != SCR_WIFI_QR && millis() - ui_since > idle) drawHome();   // Wi-Fi setup has its own 5 min limit
    return;
  }
  if (scr_state == 2 && !all) return;               // screen off: draw nothing (screenWake redraws the clock)
  uiHomeNoWifiTick(false);
  if (!all && millis() - last_check < 250) return;
  last_check = millis();

  char hhmm[6], date[64];
  if (clockValid()) {
    static const char* WD[7]  = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char* MO[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    snprintf(hhmm, sizeof(hhmm), "%02d:%02d", t.tm_hour, t.tm_min);
    if (ui_lang == 1) snprintf(date, sizeof(date), uiTr("%s, %d %s"), uiTr(MO[t.tm_mon]), t.tm_mday, uiTr(WD[t.tm_wday]));
    else              snprintf(date, sizeof(date), uiTr("%s, %d %s"), uiTr(WD[t.tm_wday]), t.tm_mday, uiTr(MO[t.tm_mon]));
  } else {
    strcpy(hhmm, "--:--");
    strcpy(date, "Time not set yet");
  }
  if (strcmp(hhmm, h_clock) != 0) {
    uiTextBox(gfx, F_CLOCK, hhmm, 20, 370, home_nowifi ? 222 : 218, UI_CENTER, C_INK, C_BG);
    strcpy(h_clock, hhmm);
    h_date[0] = 0;                                   // the big clock's box reaches into the date line: redraw it now
  }
  if (strcmp(date, h_date) != 0) {
    bool valid = clockValid();
    uiTextBox(gfx, valid ? F_SUB : F_MED25, date, 30, 350, home_nowifi ? 262 : 266, UI_CENTER, valid ? C_INK : C_DIM, C_BG);
    strncpy(h_date, date, sizeof(h_date) - 1);
    if (!all) return;
  }
  static uint32_t last_rssi = 0;
  if (all || millis() - last_rssi >= 2000 || (WiFi.status() == WL_CONNECTED) != (h_wifi > 0)) {
    last_rssi = millis();
    int lv = wifiLevel();
    if (!all && (lv == 0) != home_nowifi) { drawHome(); return; }   // Wi-Fi came or went: switch layouts
    if (all || lv != h_wifi) { uiHomeWifi(lv); uiHomeNoWifiTick(true); if (!all) return; }
  }
  if (all || h_batt == -2 || millis() - last_batt >= 30000) {   // the fuel gauge changes slowly
    last_batt = millis();
    int pct = readBatteryPercent();
    bool chg = batteryCharging();
    if (all || pct != h_batt || chg != h_chg) uiHomeBattery(pct, chg);
  }
}

void drawHome() {                                    // whole screen (boot, after an alert, a menu or calibration)
  uiNew(SCR_HOME);
  h_clock[0] = 0; h_date[0] = 0; h_wifi = -1; h_batt = -2;
  home_nowifi = wifiLevel() == 0;                    // no Wi-Fi: a tighter layout with the warning under the pill
  const char* s = "Fall detection active";
  int py = home_nowifi ? 286 : 294;
  uiShape(gfx, 66, py, 278, 44, 22, C_MINT, C_BG);
  const UiFont& pf = uiFit(F_BODY, F_SMALL, s, 250);
  int w = 22 + uiTextWidth(pf, s), x = (LCD_WIDTH - w) / 2;
  uiDisc(gfx, x + 6, py + 22, 6, C_GREEN_DARK, C_MINT);
  uiText(gfx, pf, s, x + 22, py + 30, C_BLACK, C_MINT);
  uiText(gfx, F_MED25, "< Quick Help", 34, 446, C_DIM, C_BG);       // where each swipe goes, either side of the dots
  uiTextBox(gfx, F_MED25, "Settings >", 226, 150, 446, UI_RIGHT, C_DIM, C_BG);
  uiDots(1);
  homeTick(true);
}

// ---------------- Quick Help ----------------
void uiShowQuick() {
  uiNew(SCR_QUICK);
  uiTextCentered(gfx, F_HUGE, "Quick Help", 134, C_INK, C_BG);
  uiTextCentered(gfx, F_SUB, "Get help anytime", 184, C_DIM, C_BG);
  uiShapeEdged(gfx, 72, 214, 264, 128, 30, C_RED, C_BG, 3, C_WHITE);        // red button with a 3 px white edge
  const UiFont& sf = uiFit(F_BTN_XL, F_BTN_L, "Send help alert", 240);
  uiTextCentered(gfx, sf, "Send help alert", 214 + 64 + (sf.ascent * 3 / 4 + 1) / 2, C_BLACK, C_RED, 76, 256);
  uiAddBtn(72, 214, 264, 128, B_SOS);
  uiBottomButton("Return home", B_HOME, C_NEUTRAL);
  uiDots(0);
}

// ---------------- Settings and its pages ----------------
const char* SET_ITEMS[6] = {"Wi-Fi", "Brightness", "Sound", "Language", "Emergency contacts", "About this watch"};
const int   SET_IDS[6]   = {B_SET_WIFI, B_SET_DISPLAY, B_SET_SOUND, B_SET_LANG, B_SET_CONTACTS, B_SET_ABOUT};

void uiShowSettings() {
  uiNew(SCR_SETTINGS);
  uiTextCentered(gfx, F_ALERT, "Settings", 88, C_INK, C_BG);
  // Six rows, then a Return home button: every page has a visible way back (swipes and dots are hard for many).
  for (int i = 0; i < 6; i++) {
    int y = 94 + i * 47;
    uiText(gfx, F_BOLD25, SET_ITEMS[i], 56, y + 33, C_INK, C_BG);
    uiTextBox(gfx, F_ICON_SMALL, ">", 300, 54, y + 33, UI_RIGHT, C_DIM, C_BG);
    uiAddBtn(36, y, 338, 47, SET_IDS[i]);
  }
  uiBottomButton("Return home", B_HOME, C_NEUTRAL);
  uiDots(2);
}

void uiShowLanguage() {
  uiNew(SCR_LANG);
  uiTitle("Language", 92, C_INK);
  uiTextCentered(gfx, F_MED25, "Choose a language", 130, C_DIM, C_BG);
  for (int i = 0; i < 4; i++) {
    int y = 148 + i * 48;
    bool sel = i == ui_lang;
    uint16_t bg = sel ? C_MINT : C_BG;
    if (sel) uiShape(gfx, 50, y, 310, 44, 12, C_MINT, C_BG);
    uiText(gfx, sel ? F_BOLD25 : F_MED25, LANG_NATIVE[i], 66, y + 31, sel ? C_BLACK : C_INK, bg);
    if (sel) uiTextBox(gfx, F_ICON_SMALL, "C", 300, 44, y + 31, UI_RIGHT, C_BLACK, C_MINT);
    uiAddBtn(50, y, 310, 44, B_LANG0 + i);
  }
  uiTextCentered(gfx, F_MED25, "More languages coming soon", 366, C_DIM, C_BG);
  uiBottomButton("Back to settings", B_BACK, C_NEUTRAL);
}

// A settings page of label / value rows.
// step: label to label; voff: label to its value (Emergency contacts has more room: 75 / 33)
void uiInfoPage(int screen, const char* title, const char* const* labels, const char* const* values, int n,
                int step = 62, int voff = 31) {
  uiNew(screen);
  uiTitle(title, 92, C_INK);
  for (int i = 0; i < n; i++) {
    int base = 140 + i * step;
    uiText(gfx, F_MED25, labels[i], 66, base, C_DIM, C_BG);
    uiText(gfx, F_BODY_L, values[i], 66, base + voff, C_INK, C_BG);
  }
  uiBottomButton("Back to settings", B_BACK, C_NEUTRAL);
}

void uiShowContacts() {
  const char* L[3] = {"Alerts go to", "Phone calls", "To change contacts"};
  const char* V[3] = {"Your caregiver", "Caregiver calls you back", "Ask your caregiver"};
  uiInfoPage(SCR_CONTACTS, "Emergency contacts", L, V, 3, 75, 33);
}

void uiShowAbout() {
  char batt[64], dev[32];
  int pct = readBatteryPercent();
  if (pct < 0) strcpy(batt, "-");
  else if (batteryCharging()) snprintf(batt, sizeof(batt), uiTr("%d%% (charging)"), pct);
  else snprintf(batt, sizeof(batt), "%d%%", pct);
#if HAS_CLOUD
  snprintf(dev, sizeof(dev), "%s", STREAM_DEVICE_ID);
#else
  strcpy(dev, "not set up");
#endif
  const char* L[4] = {"Version", "Watch name", "Battery", "Movement sensor set up"};
  const char* V[4] = {"2.1", dev, batt, cal_done ? "Yes" : "No (hold side button 3 s)"};
  uiInfoPage(SCR_ABOUT, "About this watch", L, V, 4);
}

// Display and Sound: one value with - / + buttons and a bar under it.
void uiStepperValue(const char* v) {
  uiTextBox(gfx, F_TITLE, v, 145, 120, 228, UI_CENTER, C_INK, C_BG);
  int pct = constrain(ui_screen == SCR_DISPLAY ? ui_bright : speaker_volume, 0, 100);
  uiShape(gfx, 70, 276, 270, 8, 4, C_MINT, C_BG, 70 + 270 * pct / 100, C_NEUTRAL);   // mint up to the level
}

void uiStepperPage(int screen, const char* title, const char* label, const char* note) {
  uiNew(screen);
  uiTitle(title, 92, C_INK);
  uiTextCentered(gfx, F_MED25, label, screen == SCR_DISPLAY ? 161 : 165, C_DIM, C_BG);
  uiButton("-", 50, 180, 90, 70, C_NEUTRAL, B_MINUS);
  uiButton("+", 270, 180, 90, 70, C_NEUTRAL, B_PLUS);
  if (note) uiTextCentered(gfx, F_MED25, note, 334, C_DIM, C_BG);
  uiBottomButton("Back to settings", B_BACK, C_NEUTRAL);
}

void uiShowDisplay() {
  uiStepperPage(SCR_DISPLAY, "Brightness", "Screen brightness", "Screen turns off after 30 s");
  char v[8]; snprintf(v, sizeof(v), "%d%%", ui_bright); uiStepperValue(v);
}

void uiShowSound() {
  uiStepperPage(SCR_SOUND, "Sound", "Volume", "For the voice and alarms");
  char v[8]; snprintf(v, sizeof(v), "%d%%", speaker_volume); uiStepperValue(v);
}

// ---------------- Wi-Fi: saved networks, like a phone ----------------
// The watch remembers up to 5 networks it has joined (in flash, most recent first). At boot, and whenever it is not
// connected, it scans and joins the strongest saved network in range (again every 20 s). With none saved it stays
// off Wi-Fi: fall detection runs anyway, alerts need Wi-Fi.
//
// Settings > Wi-Fi > Choose Wi-Fi lists the 5 strongest networks it can hear (2.4 GHz only: no 5 GHz radio).
//   - a saved network: joined at once with its saved password (if that fails, the QR setup below opens)
//   - an open network: joined at once
//   - any other: the watch starts its own small hotspot with a random password and shows it as a QR code. The phone
//     camera joins it and opens a sign-in page (a captive portal) asking for the network's password. The watch then
//     joins, and saves the network only if that works, so a wrong password never replaces one that works.
// The hotspot stops when this is done, cancelled, left (another screen, a fall alarm) or after 5 minutes.
// Settings > Wi-Fi > Forget this network removes the current one. Fall detection keeps running the whole time.
const uint32_t WS_PORTAL_MS  = 300000;  // hotspot gives up after 5 minutes
const uint32_t WS_CONNECT_MS = 15000;   // time to join a network
const uint32_t WS_RETRY_MIN_MS = 30000;    // not connected: look for a saved network after 30 s,
const uint32_t WS_RETRY_MAX_MS = 120000;   // then twice as long each time it finds none, up to 2 min (battery)
uint32_t ws_retry_ms = WS_RETRY_MIN_MS;
const int      WS_MAX_SAVED  = 5;

struct WsSaved { char ssid[33]; char pass[65]; };
WsSaved  ws_saved[WS_MAX_SAVED];
int      ws_nsaved = 0;
char     wifi_ssid[33] = "";            // the network joined last (shown on "Wi-Fi connected")

void wifiStoreSaved() {
  Preferences p;
  p.begin("sgwifi", false);
  p.putUChar("n", (uint8_t)ws_nsaved);
  char k[4];
  for (int i = 0; i < WS_MAX_SAVED; i++) {
    snprintf(k, sizeof(k), "s%d", i);
    if (i < ws_nsaved) p.putString(k, ws_saved[i].ssid); else p.remove(k);
    snprintf(k, sizeof(k), "p%d", i);
    if (i < ws_nsaved) p.putString(k, ws_saved[i].pass); else p.remove(k);
  }
  p.end();
}

void wifiLoadSaved() {
  Preferences p;
  p.begin("sgwifi", false);
  ws_nsaved = min((int)p.getUChar("n", 0), WS_MAX_SAVED);
  char k[4];
  for (int i = 0; i < ws_nsaved; i++) {
    snprintf(k, sizeof(k), "s%d", i);
    strlcpy(ws_saved[i].ssid, p.getString(k, "").c_str(), sizeof(ws_saved[i].ssid));
    snprintf(k, sizeof(k), "p%d", i);
    strlcpy(ws_saved[i].pass, p.getString(k, "").c_str(), sizeof(ws_saved[i].pass));
  }
  String old = p.getString("ssid", "");             // the one network an earlier 2.1 build saved
  String oldp = p.getString("pass", "");
  p.remove("ssid");
  p.remove("pass");
  p.end();
  if (old.length() > 0 && ws_nsaved == 0) {
    strlcpy(ws_saved[0].ssid, old.c_str(), sizeof(ws_saved[0].ssid));
    strlcpy(ws_saved[0].pass, oldp.c_str(), sizeof(ws_saved[0].pass));
    ws_nsaved = 1;
    wifiStoreSaved();
  }
}

int wifiFindSaved(const char* ssid) {
  for (int i = 0; i < ws_nsaved; i++) if (strcmp(ws_saved[i].ssid, ssid) == 0) return i;
  return -1;
}

// Joined: put it first (the oldest falls off past 5).
void wifiRemember(const char* ssid, const char* pass) {
  int at = wifiFindSaved(ssid);
  if (at < 0) at = min(ws_nsaved, WS_MAX_SAVED - 1);
  else if (ws_nsaved > 0) ws_nsaved--;
  for (int i = at; i > 0; i--) ws_saved[i] = ws_saved[i - 1];
  strlcpy(ws_saved[0].ssid, ssid, sizeof(ws_saved[0].ssid));
  strlcpy(ws_saved[0].pass, pass, sizeof(ws_saved[0].pass));
  ws_nsaved = min(ws_nsaved + 1, WS_MAX_SAVED);
  strlcpy(wifi_ssid, ssid, sizeof(wifi_ssid));
  wifiStoreSaved();
}

void wifiForget(const char* ssid) {
  int at = wifiFindSaved(ssid);
  if (at < 0) return;
  for (int i = at; i < ws_nsaved - 1; i++) ws_saved[i] = ws_saved[i + 1];
  ws_nsaved--;
  wifiStoreSaved();
  Out.printf("# wifi: forgot '%s'\n", ssid);
}

// The strongest saved network in the scan results, or -1.
int wifiBestSaved(int n) {
  int best = -1, best_rssi = -1000;
  for (int k = 0; k < n; k++) {
    int at = wifiFindSaved(WiFi.SSID(k).c_str());
    if (at >= 0 && WiFi.RSSI(k) > best_rssi) { best = at; best_rssi = WiFi.RSSI(k); }
  }
  return best;
}

// At boot, before sampling starts: scan once, join the strongest saved network, wait up to 15 s.
void wifiBootConnect() {
  wifiLoadSaved();
  if (ws_nsaved == 0) { Out.println("# Wi-Fi: no saved networks (set one up on the watch: Settings > Wi-Fi)"); return; }
  int n = WiFi.scanNetworks();
  int best = wifiBestSaved(max(n, 0));
  WiFi.scanDelete();
  if (best < 0) { Out.printf("# Wi-Fi: none of the %d saved networks in range (keeps looking)\n", ws_nsaved); return; }
  Out.printf("# Wi-Fi: joining saved network '%s'", ws_saved[best].ssid);
  WiFi.begin(ws_saved[best].ssid, ws_saved[best].pass);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < WS_CONNECT_MS) { delay(250); Out.print("."); }
  if (WiFi.status() == WL_CONNECTED) {
    Out.printf(" connected, IP %s\n", WiFi.localIP().toString().c_str());
    strlcpy(wifi_ssid, ws_saved[best].ssid, sizeof(wifi_ssid));
  } else Out.println(" not yet (keeps trying; fall detection runs anyway)");
}

struct WsNet { char ssid[33]; int rssi; bool open; uint8_t ch; };   // ch: Wi-Fi channel (1-14 = 2.4 GHz, 36+ = 5 GHz)
WsNet    ws_net[5];
int      ws_n = 0;
bool     ws_scanning = false;
int      ws_pick = -1;                 // index into ws_net of the network being set up
bool     ws_portal = false;            // hotspot + sign-in page running
int      ws_state = 0;                 // 0 waiting for the phone, 1 password received, 2 connecting
uint32_t ws_t0 = 0, ws_t_conn = 0;
int      ws_phones = -1;               // phones on the hotspot (redraws the hint when it changes)
bool     ws_failed = false;            // the last password did not work: keep saying so
bool     ws_try_saved = false;         // joining with a saved password (no hotspot)
bool     ws_auto_scan = false;         // a background scan to find a saved network
uint32_t ws_auto_t = 0;                // last automatic join attempt (0: try now)
char     ws_ap[24], ws_ap_pw[12], ws_new_pw[65];
DNSServer ws_dns;
WebServer ws_web(80);

// ---- the sign-in page (served by the watch's own hotspot) ----
String wsHtmlEscape(const char* s) {
  String o;
  for (; *s; s++) {
    if (*s == '<') o += "&lt;"; else if (*s == '>') o += "&gt;"; else if (*s == '&') o += "&amp;";
    else if (*s == '"') o += "&quot;"; else if (*s == '\'') o += "&#39;"; else o += *s;
  }
  return o;
}

// The page: white background, black text, mint (#D4F4DC) header and button, like the watch.
String wsPage(const String& body) {
  return String(F("<!doctype html><html lang='en'><head><meta charset='utf-8'>"
                  "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                  "<title>SilverGuard - Wi-Fi portal</title><style>"
                  "body{margin:0;background:#fff;color:#000;font:19px/1.45 system-ui,-apple-system,Roboto,sans-serif}"
                  "header{background:#d4f4dc;padding:22px 22px 18px}"
                  "h1{margin:0 auto;max-width:440px;font-size:24px}"
                  "main{max-width:440px;margin:0 auto;padding:26px 22px 40px}"
                  "h2{font-size:22px;margin:0 0 8px}p{margin:0 0 20px;color:#333}"
                  "label{display:block;font-weight:600;margin:0 0 8px}"
                  "input{box-sizing:border-box;width:100%;height:56px;font-size:20px;padding:0 14px;color:#000;"
                  "background:#fff;border:2px solid #767676;border-radius:12px}"
                  "input:focus{outline:3px solid #1b7a3a;outline-offset:1px}"
                  "input[readonly]{background:#f2f2f2;border-color:#c4c4c4}"
                  ".field{margin:0 0 22px}.pw{position:relative}.pw input{padding-right:60px}"
                  ".eye{position:absolute;right:4px;top:4px;width:48px;height:48px;border:0;background:none;"
                  "border-radius:10px;padding:0;display:flex;align-items:center;justify-content:center;cursor:pointer}"
                  ".eye:focus-visible{outline:3px solid #1b7a3a}"
                  ".go{width:100%;height:58px;font-size:21px;font-weight:600;color:#000;background:#d4f4dc;"
                  "border:2px solid #1b7a3a;border-radius:14px;cursor:pointer}"
                  "a{color:#1b7a3a;font-weight:600}"
                  "</style></head><body><header><h1>SilverGuard - Wi-Fi portal</h1></header><main>")) +
         body + F("</main></body></html>");
}

// Eye icons for the show / hide password button (drawn, no icon font).
#define WS_EYE "<svg width='26' height='26' viewBox='0 0 24 24' fill='none' stroke='#000' stroke-width='2' " \
  "stroke-linecap='round' stroke-linejoin='round' aria-hidden='true'><path d='M2 12s3.5-7 10-7 10 7 10 7-3.5 7-10 7S2 12 2 12z'/>" \
  "<circle cx='12' cy='12' r='3'/></svg>"
#define WS_EYE_OFF "<svg width='26' height='26' viewBox='0 0 24 24' fill='none' stroke='#000' stroke-width='2' " \
  "stroke-linecap='round' stroke-linejoin='round' aria-hidden='true'><path d='M2 12s3.5-7 10-7c2 0 3.8.7 5.2 1.6M22 12s-3.5 7-10 7c-2 0-3.8-.7-5.2-1.6'/>" \
  "<path d='M3 3l18 18'/></svg>"

void wsHandleRoot() {
  if (ws_pick < 0) { ws_web.send(200, "text/html", wsPage(F("<h2>Choose a network</h2><p>Pick a Wi-Fi network on the watch first.</p>"))); return; }
  if (ws_state != 0) {
    ws_web.send(200, "text/html", wsPage(F("<h2>Connecting...</h2><p>Look at the watch screen to see if it worked.</p>")));
    return;
  }
  String name = wsHtmlEscape(ws_net[ws_pick].ssid);
  // Which watch this is: its device ID (a name, not a secret; the device KEY is never shown) and its hotspot,
  // which the watch screen shows too.
#if HAS_CLOUD
  String dev = wsHtmlEscape(STREAM_DEVICE_ID) + " (" + ws_ap + ")";
#else
  String dev = ws_ap;
#endif
  ws_web.send(200, "text/html", wsPage(
    "<p>Type the Wi-Fi password, then tap Connect.</p>"
    "<form method='post' action='/connect'>"
    "<div class='field'><label for='dev'>Device:</label>"
    "<input id='dev' type='text' value='" + dev + "' readonly></div>"
    "<div class='field'><label for='ssid'>Username:</label>"
    "<input id='ssid' type='text' value='" + name + "' readonly></div>"
    "<div class='field'><label for='pw'>Password:</label><div class='pw'>"
    "<input id='pw' name='pw' type='password' autocomplete='current-password' autocapitalize='none' "
    "autocorrect='off' spellcheck='false' maxlength='63' required>"
    "<button type='button' class='eye' id='eye' aria-label='Show password' aria-pressed='false' onclick='t()'>"
    WS_EYE "</button></div></div>"
    "<button type='submit' class='go'>Connect</button></form>"
    "<script>function t(){var p=document.getElementById('pw'),e=document.getElementById('eye'),s=p.type=='password';"
    "p.type=s?'text':'password';e.setAttribute('aria-label',s?'Hide password':'Show password');"
    "e.setAttribute('aria-pressed',s?'true':'false');e.innerHTML=s?\"" WS_EYE_OFF "\":\"" WS_EYE "\";p.focus()}</script>"));
}

void wsHandleConnect() {
  String pw = ws_web.arg("pw");
  if (ws_pick < 0 || ws_state != 0) { wsHandleRoot(); return; }
  if (pw.length() < 8 || pw.length() > 63) {
    ws_web.send(200, "text/html", wsPage(F("<h2>Password too short</h2><p>Wi-Fi passwords have 8 to 63 characters.</p>"
                                           "<p><a href='/'>Try again</a></p>")));
    return;
  }
  strlcpy(ws_new_pw, pw.c_str(), sizeof(ws_new_pw));
  ws_failed = false;
  ws_state = 1;                                      // the tick starts the connection once this page is sent
  ws_t_conn = millis();
  ws_web.send(200, "text/html", wsPage(F("<h2>Connecting...</h2><p>The watch is joining the network. "
                                         "Look at the watch screen to see if it worked. You can close this page.</p>")));
}

// Phones check a fixed address to find sign-in pages: send every unknown address to ours.
void wsHandleOther() {
  ws_web.sendHeader("Location", "http://192.168.4.1/", true);
  ws_web.send(302, "text/plain", "");
}

// ---- the screens ----
void uiShowWifi() {
  uiNew(SCR_WIFI);
  uiTitle("Wi-Fi", 92, C_INK);
  bool up = WiFi.status() == WL_CONNECTED;
  char net[33], status[64];
  if (up) {
    strlcpy(net, WiFi.SSID().c_str(), sizeof(net));
    strcpy(status, "Connected");
  } else {
    strcpy(net, "None");
    strcpy(status, ws_nsaved ? "Looking for saved Wi-Fi" : "No saved Wi-Fi yet");
  }
  uiText(gfx, F_MED25, "Wi-Fi name", 66, 140, C_DIM, C_BG);
  uiTextBox(gfx, F_BODY_L, net, 66, 290, 171, UI_LEFT, C_INK, C_BG);
  uiText(gfx, F_MED25, "Status", 66, 200, C_DIM, C_BG);
  uiTextBox(gfx, F_BODY_L, status, 66, 290, 231, UI_LEFT, up ? C_T_GREEN : C_T_AMBER, C_BG);
  uiButton("Choose Wi-Fi", 60, 250, 290, 56, C_MINT, B_WIFI_CHANGE);
  if (up && wifiFindSaved(net) >= 0) uiButton("Remove this Wi-Fi", 60, 316, 290, 56, C_NEUTRAL, B_WIFI_FORGET);
  uiBottomButton("Back to settings", B_BACK, C_NEUTRAL);
}

void uiWifiScanList() {
  gfx->fillRect(0, 104, LCD_WIDTH, 266, C_BG);
  ui_nbtn = 1;                                       // keep Back, add the rows
  uiAnimDropAt(236);                                 // stop "Searching..." animating: it would draw over the list
  if (ws_scanning) { uiTextDots(F_BODY, "Searching...", 0, LCD_WIDTH, 236, C_DIM); return; }
  if (ws_n == 0) {
    uiTextCentered(gfx, F_BODY, "No networks found", 200, C_INK, C_BG);
    uiButton("Search again", 60, 240, 290, 60, C_NEUTRAL, B_WIFI_RESCAN);
    return;
  }
  for (int i = 0; i < ws_n; i++) {
    int y = 112 + i * 50;
    bool cur = WiFi.status() == WL_CONNECTED && WiFi.SSID() == ws_net[i].ssid;
    bool saved = wifiFindSaved(ws_net[i].ssid) >= 0;
    uint16_t bg = cur ? C_MINT : C_NEUTRAL, fg = cur ? C_BLACK : C_INK;
    uiShape(gfx, 40, y, 330, 44, 12, bg, C_BG);
    const char* q = ws_net[i].rssi >= -60 ? "Strong" : ws_net[i].rssi >= -72 ? "Good" : "Weak";
    char state[64], right[80];
    if (cur) strlcpy(state, uiTr("Connected"), sizeof(state));
    else if (saved) strlcpy(state, uiTr("Saved"), sizeof(state));
    else if (ws_net[i].open) snprintf(state, sizeof(state), uiTr("Open, %s"), uiTr(q));
    else strlcpy(state, uiTr(q), sizeof(state));
    // the band before the strength: "(2.4)  Strong" (this watch's radio only hears 2.4 GHz networks)
    snprintf(right, sizeof(right), "(%s)  %s", ws_net[i].ch > 14 ? "5" : "2.4", state);
    int rw = uiTextWidth(F_SMALL, right);
    uiTextBox(gfx, F_BTN, ws_net[i].ssid, 56, 288 - rw, y + 30, UI_LEFT, fg, bg);   // long names are cut
    uiTextBox(gfx, F_SMALL, right, 354 - rw, rw, y + 29, UI_LEFT, cur ? C_BLACK : C_DIM, bg);
    uiAddBtn(40, y, 330, 44, B_NET0 + i);
  }
}

void uiShowWifiScan() {
  uiNew(SCR_WIFI_SCAN);
  uiTitle("Choose Wi-Fi", 80, C_INK);
  uiBottomButton("Back", B_WIFI_BACK, C_NEUTRAL);    // button 0
  ws_n = 0;
  ws_auto_scan = false;                              // this scan's results are ours
  WiFi.scanDelete();
  ws_scanning = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;   // in the background: sampling goes on
  uiWifiScanList();
}

// Called by esp_qrcode_generate: draws the code as black squares on a white square, in even-sized strips.
int ws_qr_y = 70;
void wsDrawQr(esp_qrcode_handle_t q) {
  int n = esp_qrcode_get_size(q);
  int m = 250 / (n + 8);                             // pixels per square; 4 white squares of margin on each side
  int box = m * (n + 8);
  box += box & 1;
  int x0 = ((LCD_WIDTH - box) / 2) & ~1;
  for (int y0 = 0; y0 < box; y0 += UI_STRIP) {
    int rows = min(UI_STRIP, box - y0);
    for (int r = 0; r < rows; r++) {
      int my = (y0 + r) / m - 4;
      for (int c = 0; c < box; c++) {
        int mx = c / m - 4;
        bool dark = mx >= 0 && my >= 0 && mx < n && my < n && esp_qrcode_get_module(q, mx, my);
        ui_strip[r * box + c] = dark ? C_BLACK : C_WHITE;
      }
    }
    gfx->draw16bitRGBBitmap(x0, ws_qr_y + y0, ui_strip, box, rows);
  }
}

// The two lines under the QR code. They replace the "Can't scan?" button (and drop its tap area).
void uiWifiQrHint(const char* l1, const char* l2, uint16_t c) {
  gfx->fillRect(0, 320, LCD_WIDTH, 66, C_BG);
  for (int i = 0; i < ui_nbtn; i++) if (ui_btn[i].id == B_WIFI_MANUAL) ui_btn[i].id = B_NONE;
  uiTextDots(F_SMALL_M, l1, 4, 402, 336, c);
  uiTextBox(gfx, F_SMALL, l2, 4, 402, 364, UI_CENTER, C_DIM, C_BG);
}

void uiShowWifiQr() {
  uiNew(SCR_WIFI_QR);
  uiTextCentered(gfx, F_H2, "Scan with your phone", 50, C_INK, C_BG);
  char payload[96];
  snprintf(payload, sizeof(payload), "WIFI:T:WPA;S:%s;P:%s;;", ws_ap, ws_ap_pw);
  esp_qrcode_config_t cfg = {wsDrawQr, 6, ESP_QRCODE_ECC_MED};
  if (esp_qrcode_generate(&cfg, payload) != ESP_OK) uiTextCentered(gfx, F_BODY, "QR code failed", 190, C_T_RED, C_BG);
  uiButton("Can't scan?", 105, 328, 200, 50, C_NEUTRAL, B_WIFI_MANUAL);   // shows the hotspot name + password
  ws_phones = 0;
  uiButton("Cancel", 60, 396, 290, 60, C_NEUTRAL, B_WIFI_CANCEL);
}

// "Can't scan?": join the hotspot by hand (old phone cameras, no camera, a dim room).
void uiWifiQrManual() {
  char l1[96], l2[96];
  snprintf(l1, sizeof(l1), uiTr("Join Wi-Fi %s"), ws_ap);
  snprintf(l2, sizeof(l2), uiTr("password %s"), ws_ap_pw);
  uiWifiQrHint(l1, l2, C_INK);
}

void uiShowWifiDone() {
  uiNew(SCR_WIFI_DONE);
  uiCircleIcon("C", 116, C_MINT, C_BLACK);
  uiTextCentered(gfx, F_ALERT, "Wi-Fi Connected", 228, C_INK, C_BG);
  uiTextBox(gfx, F_BODY_L, wifi_ssid, 20, 370, 302, UI_CENTER, C_DIM, C_BG);
  uiBottomButton("Done", B_SET_WIFI, C_NEUTRAL);
}

// ---- starting and stopping ----
// Full transmit power (19.5 dBm; the library does not promise it) and a 20 MHz channel: a narrow channel is harder
// to disturb and needs a weaker signal to hold, and the watch sends little data, so it loses no speed it needs.
// Called after every WiFi.mode(): a mode change can reset these.
void wifiRadioTune() {
  WiFi.setTxPower(WIFI_POWER_19_5dBm);
  esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
}

void wifiSetupStop() {
  if (!ws_portal) return;
  ws_web.stop();
  ws_dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  wifiRadioTune();
  ws_portal = false;
  ws_state = 0;
  ws_pick = -1;
  ws_auto_t = 0;                                     // not connected? the automatic join looks again now
  Out.println("# wifi setup: hotspot stopped");
}

void wifiConnectTo(int i);

void wifiStartPortal(int i);

void wifiPick(int i) {
  if (i < 0 || i >= ws_n) return;
  if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == ws_net[i].ssid) { uiShowWifi(); return; }   // already on it
  ws_pick = i;
  int at = wifiFindSaved(ws_net[i].ssid);
  ws_try_saved = at >= 0;
  if (ws_try_saved) {                                // like a phone: a saved network joins with its saved password
    strlcpy(ws_new_pw, ws_saved[at].pass, sizeof(ws_new_pw));
    wifiConnectTo(i);
    return;
  }
  if (ws_net[i].open) { wifiConnectTo(i); return; }  // no password: nothing to type, join it now
  wifiStartPortal(i);
}

// The setup hotspot, its QR code and the sign-in page, for ws_net[i].
void wifiStartPortal(int i) {
  ws_pick = i;
  ws_try_saved = false;
  static const char CH[] = "abcdefghjkmnpqrstuvwxyz23456789";       // no 0/o, 1/l/i look-alikes
  for (int k = 0; k < 8; k++) ws_ap_pw[k] = CH[esp_random() % (sizeof(CH) - 1)];
  ws_ap_pw[8] = 0;
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(ws_ap, sizeof(ws_ap), "SilverGuard-%02X%02X", mac[4], mac[5]);
  WiFi.mode(WIFI_AP_STA);
  wifiRadioTune();
  // Address + DNS first, then start the hotspot once, fully set up (reconfiguring a running hotspot restarts its
  // DHCP, and a phone joining at that moment gets "Unable to join"). Phones must use the watch as their DNS
  // server, or their "is there a sign-in page?" check never reaches us.
  // No DHCP option 114 (captive portal URI): phones expect an HTTPS JSON address there, which we can't serve,
  // and some then refuse the network. The ordinary check (any web address -> our page) opens the page.
  IPAddress ap_ip(192, 168, 4, 1);
  WiFi.softAPConfig(ap_ip, ap_ip, IPAddress(255, 255, 255, 0), IPAddress(192, 168, 4, 2), ap_ip);
  WiFi.softAP(ws_ap, ws_ap_pw);
  ws_dns.setErrorReplyCode(DNSReplyCode::NoError);
  ws_dns.start(53, "*", WiFi.softAPIP());
  static bool routes = false;
  if (!routes) {
    ws_web.on("/", HTTP_GET, wsHandleRoot);
    ws_web.on("/connect", HTTP_POST, wsHandleConnect);
    ws_web.onNotFound(wsHandleOther);
    routes = true;
  }
  ws_web.begin();
  ws_portal = true;
  ws_state = 0;
  ws_failed = false;
  ws_t0 = millis();
  Out.printf("# wifi setup: hotspot %s up for '%s'\n", ws_ap, ws_net[i].ssid);
  uiShowWifiQr();
}

// Join ws_net[i] with ws_new_pw (or no password if it is open); the tick checks the result.
void wifiConnectTo(int i) {
  if (ws_net[i].open) ws_new_pw[0] = 0;
  ws_pick = i;
  ws_state = 2;
  ws_t_conn = millis();
  if (ui_screen == SCR_WIFI_QR) uiWifiQrHint("Connecting...", ws_net[i].ssid, C_T_BLUE);
  else {
    uiNew(SCR_WIFI_QR);                              // an open network: a plain "connecting" screen
    uiTextDots(F_H2, "Connecting...", 0, LCD_WIDTH, 200, C_T_BLUE);
    uiTextBox(gfx, F_BODY, ws_net[i].ssid, 20, 370, 244, UI_CENTER, C_DIM, C_BG);
    uiButton("Cancel", 60, 396, 290, 60, C_NEUTRAL, B_WIFI_CANCEL);
  }
  Out.printf("# wifi setup: joining '%s'\n", ws_net[i].ssid);
  WiFi.disconnect(false, false);                     // leave the old network, keep the hotspot
  WiFi.begin(ws_net[i].ssid, ws_new_pw);
}

// From the loop: the background scan, the sign-in page, the connection attempt, the time limit.
void wifiSetupTick() {
  if (ws_scanning) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    ws_scanning = false;
    ws_n = 0;
    for (int k = 0; k < max(n, 0); k++) {            // the 5 strongest, each name once, no hidden networks
      String s = WiFi.SSID(k);
      if (s.length() == 0 || s.length() > 32) continue;
      int rssi = WiFi.RSSI(k), at = -1;
      for (int j = 0; j < ws_n; j++) if (s == ws_net[j].ssid) at = j;
      if (at >= 0) { if (rssi > ws_net[at].rssi) { ws_net[at].rssi = rssi; ws_net[at].ch = WiFi.channel(k); } continue; }
      if (ws_n < 5) at = ws_n++;
      else {                                         // replace the weakest if this one is stronger
        int w = 0;
        for (int j = 1; j < 5; j++) if (ws_net[j].rssi < ws_net[w].rssi) w = j;
        if (rssi <= ws_net[w].rssi) continue;
        at = w;
      }
      strlcpy(ws_net[at].ssid, s.c_str(), sizeof(ws_net[at].ssid));
      ws_net[at].rssi = rssi;
      ws_net[at].open = WiFi.encryptionType(k) == WIFI_AUTH_OPEN;
      ws_net[at].ch = WiFi.channel(k);
    }
    WiFi.scanDelete();
    for (int a = 0; a < ws_n; a++)                   // strongest first
      for (int b = a + 1; b < ws_n; b++)
        if (ws_net[b].rssi > ws_net[a].rssi) { WsNet t = ws_net[a]; ws_net[a] = ws_net[b]; ws_net[b] = t; }
    if (ui_screen == SCR_WIFI_SCAN) uiWifiScanList();
  }

  bool setup_screen = ui_screen == SCR_WIFI_QR;
  if (ws_state == 0 && ws_portal && !setup_screen) { wifiSetupStop(); return; }   // left the screen / fall alarm
  if (ws_portal) for (int k = 0; k < 4; k++) ws_web.handleClient();   // phones send a burst of checks on joining (DNS runs on its own)

  if (ws_state == 0 && ws_portal) {
    if (millis() - ws_t0 > WS_PORTAL_MS) { wifiSetupStop(); uiShowWifi(); return; }
    int phones = WiFi.softAPgetStationNum();
    if (phones != ws_phones) {
      ws_phones = phones;
      if (phones > 0 && !ws_failed) uiWifiQrHint("Phone connected: page opening...", "No page? Open 192.168.4.1 in the browser", C_T_GREEN);
    }
  } else if (ws_state == 1) {
    if (millis() - ws_t_conn > 800) wifiConnectTo(ws_pick);   // after the phone got its "connecting" page
  } else if (ws_state == 2) {
    if (WiFi.status() == WL_CONNECTED) {
      wifiRemember(ws_net[ws_pick].ssid, ws_new_pw);
      Out.printf("# wifi setup: connected to '%s', saved\n", wifi_ssid);
      ws_state = 0;
      wifiSetupStop();
      if (ui_screen == SCR_WIFI_QR) uiShowWifiDone();
    } else if (millis() - ws_t_conn > WS_CONNECT_MS) {
      Out.printf("# wifi setup: could not join '%s'\n", ws_net[ws_pick].ssid);
      WiFi.disconnect(false, false);
      bool open = ws_net[ws_pick].open;
      ws_state = 0;
      ws_t0 = millis();
      if (ws_try_saved && !open && ui_screen == SCR_WIFI_QR) {   // the saved password stopped working
        wifiStartPortal(ws_pick);
        uiWifiQrHint("Saved password did not work", "Scan, then type the new password", C_T_AMBER);
        ws_failed = true;
      } else if (open || !ws_portal) {               // nothing to retype: the automatic join takes over
        wifiSetupStop();
        ws_auto_t = 0;
        if (ui_screen == SCR_WIFI_QR) uiShowWifiScan();
      } else if (ui_screen == SCR_WIFI_QR) {
        uiWifiQrHint("Could not connect", "Check the password, try again on the phone", C_T_RED);
        ws_failed = true;                            // don't overwrite this with "Phone connected"
      }
    }
  }
}

// From the loop: not connected and not setting up -> find the strongest saved network and join it (every 20 s).
void wifiAutoTick() {
  if (ws_portal || ws_state != 0 || ws_scanning || ws_nsaved == 0) { ws_auto_scan = false; return; }
  if (WiFi.status() == WL_CONNECTED) { ws_retry_ms = WS_RETRY_MIN_MS; return; }
  if (ws_auto_scan) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    ws_auto_scan = false;
    int best = wifiBestSaved(max(n, 0));
    WiFi.scanDelete();
    if (best >= 0) {
      Out.printf("# Wi-Fi: joining saved network '%s'\n", ws_saved[best].ssid);
      WiFi.begin(ws_saved[best].ssid, ws_saved[best].pass);
      strlcpy(wifi_ssid, ws_saved[best].ssid, sizeof(wifi_ssid));
    }
    ws_auto_t = millis();
    return;
  }
  if (ws_auto_t != 0 && millis() - ws_auto_t < ws_retry_ms) return;   // give a join time; then look again
  if (ws_auto_t != 0) ws_retry_ms = min(ws_retry_ms * 2, WS_RETRY_MAX_MS);   // nothing joined last time: back off
  ws_auto_t = millis();
  WiFi.disconnect(false, false);                     // stop a join that did not work, or the scan is refused
  ws_auto_scan = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
}

// ---------------- fall screens ----------------
int ui_fall_phase = PH_ASK;

// A status line. While listening it replaces "Answer out loud" (the heading); otherwise it goes under the buttons.
void uiFallLine3(const char* s) {
  if (ui_fall_phase == PH_LISTEN) {
    const UiFont& f = uiTextWidth(F_H1, s) <= 370 ? F_H1 : F_H2;
    uiTextDots(f, s, 20, 370, 204, C_INK);
  } else {
    uiTextDots(F_BODY_L, s, 20, 370, 350, C_INK);
  }
}

// No answer: the warning under the buttons, counting down to the alert.
void uiFallCountdown(int secs) {
  char t[96];
  snprintf(t, sizeof(t), uiTr("Alerting caregiver in %d s"), secs);
  uiTextCentered(gfx, F_BOLD25, "No answer.", 343, C_RED, C_BG);
  uiTextBox(gfx, F_BOLD25, t, 20, 370, 371, UI_CENTER, C_RED, C_BG);
}

void uiListenTimer(int sec, int total) {
  char t[24];
  snprintf(t, sizeof(t), "00:%02d / 00:%02d", sec, total);
  uiTextBox(gfx, F_BODY_L, t, 80, 250, 364, UI_CENTER, C_INK, C_BG);
}

void uiFallLower(int phase) {
  gfx->fillRect(0, 304, LCD_WIDTH, LCD_HEIGHT - 304, C_BG);
  uiAnimDropBelow(304);
  ui_fall_phase = phase;
  const char* q = phase == PH_LISTEN ? "Answer out loud" : "Are you okay?";
  uiTextDots(uiFit(F_H1, F_H2, q, 370), q, 20, 370, 204, C_INK);
  ui_nbtn = 2;                                       // keep I'm OK and Call for help, drop Stop & submit
  if (phase == PH_LISTEN) {
    uiTextDots(F_H2, "Listening...", 0, LCD_WIDTH, 339, C_T_BLUE);
    uiListenTimer(0, UI_LISTEN_S);
    uiButton("I'm done talking", 60, 378, 290, 66, C_NEUTRAL, B_STOP);
  } else if (phase == PH_ASK) {
    uiTextCentered(gfx, F_MED25, "Listen to the question,", 400, C_INK, C_BG);
    uiTextCentered(gfx, F_MED25, "then answer out loud", 430, C_INK, C_BG);
  } else if (phase == PH_COUNT) {
    uiTextCentered(gfx, F_MED25, "Tap a button, or press the", 410, C_INK, C_BG);
    uiTextCentered(gfx, F_MED25, "side button if you are OK", 440, C_INK, C_BG);
  } else {
    uiTextDots(F_H2, "Sending alert...", 0, LCD_WIDTH, 360, C_T_AMBER);
  }
}

void uiFallScreen(int phase) {
  uiNew(SCR_FALL);
  const char* t = "Fall detected";
  const UiGlyph* g = uiGlyph(F_ICON_HUGE, 'W');
  uiTextCentered(gfx, F_ICON_HUGE, "W", 84 - (g->yo + g->h / 2), C_ALERT, C_BG);   // big warning sign, centred
  uiTextCentered(gfx, uiFit(F_ALERT, F_TITLE, t, 390), t, 156, C_ALERT, C_BG);
  uiButtonF("I'm OK", 30, 226, 170, 76, C_MINT, B_OK, F_BTN_L, 16);
  uiButtonF("Call for help", 210, 226, 170, 76, C_RED, B_HELP, F_BTN_L, 16);
  uiFallLower(phase);
}

void uiShowProcessing() {
  uiNew(SCR_PROC);
  uiTextDots(uiFit(F_HUGE, F_ALERT, "Checking...", 390), "Checking...", 0, LCD_WIDTH, 118, C_T_BLUE);
  uiTextCentered(gfx, F_SUB, "Checking your answer.", 194, C_INK, C_BG);
  uiTextCentered(gfx, F_SUB, "Please wait.", 228, C_INK, C_BG);
  uiButtonF("I'm OK", 60, 290, 290, 64, C_MINT, B_OK, F_BTN_L, 16);
  uiButtonF("Need help", 60, 370, 290, 64, C_RED, B_HELP, F_BTN_L, 16);
}

void uiShowOk(const char* l1, const char* l2) {
  uiNew(SCR_OK);
  uiCircleIcon("C", 108, C_MINT, C_BLACK);
  uiTextCentered(gfx, uiFit(F_TITLE_XL, F_ALERT, "You're OK", 390), "You're OK", 225, C_INK, C_BG);
  if (l1) uiTextBox(gfx, F_MED25, l1, 20, 370, 291, UI_CENTER, C_DIM, C_BG);
  if (l2) uiTextBox(gfx, F_MED25, l2, 20, 370, 320, UI_CENTER, C_DIM, C_BG);
  uiBottomButton("Return home", B_HOME, C_NEUTRAL);
}

void uiHelpStatus(const char* s, uint16_t c) {         // 25 px, or 19 px if a long line would not fit
  if (strcmp(s, "Sending now") != 0) uiAnimStop();   // sent or failed: "Notifying caregiver..." stops moving
  const UiFont& f = uiTextWidth(F_MED25, s) <= 370 ? F_MED25 : F_SMALL_M;
  uiTextBox(gfx, f, s, 20, 370, 324, UI_CENTER, c, C_BG);
}

void uiShowHelp() {
  uiNew(SCR_HELP);
  uiCircleIcon("W", 114, C_RED_SOFT, C_RED_DARK);
  uiTextCentered(gfx, uiFit(F_TITLE_XL, F_ALERT, "Help requested", 390), "Help requested", 226, C_T_RED, C_BG);
  uiTextDots(F_BODY_L, "Notifying caregiver...", 0, LCD_WIDTH, 290, C_INK);
  uiHelpStatus("Sending now", C_T_AMBER);
  uiBottomButton("Return home", B_HOME, C_NEUTRAL);
}

// ---------------- menu touches (not during a fall alert) ----------------
void uiNavTick() {
  int x = 0, y = 0;
  int ev = uiTouchPoll(x, y);
  if (ev == EV_NONE) return;
  if (ev == EV_PRESS) {                              // a finger down keeps the screen on; on an off screen it only wakes
    if (scr_state == 2) scr_swallow = true;
    screenWake();
    return;
  }
  if (scr_swallow) { scr_swallow = false; return; }
  ui_since = millis();
  bool settings_page = ui_screen == SCR_LANG || ui_screen == SCR_WIFI || ui_screen == SCR_DISPLAY ||
                       ui_screen == SCR_SOUND || ui_screen == SCR_CONTACTS || ui_screen == SCR_ABOUT;
  if (ev == EV_SWIPE_R) {                            // finger moves right: the screen on the left comes in
    if (ui_screen == SCR_HOME) uiShowQuick();
    else if (ui_screen == SCR_SETTINGS) drawHome();
    else if (settings_page) uiShowSettings();
    else if (ui_screen == SCR_WIFI_SCAN) uiShowWifi();
    else if (ui_screen == SCR_WIFI_QR) { wifiSetupStop(); uiShowWifiScan(); }
    return;
  }
  if (ev == EV_SWIPE_L) {
    if (ui_screen == SCR_HOME) uiShowSettings();
    else if (ui_screen == SCR_QUICK) drawHome();
    return;
  }
  int id = uiHit(x, y);
  switch (id) {
    case B_QUICK:        uiShowQuick(); break;
    case B_SETTINGS:     uiShowSettings(); break;
    case B_HOME:         drawHome(); break;
    case B_BACK:         uiShowSettings(); break;
    case B_SOS:          uiSendHelp(); break;
    case B_SET_WIFI:     uiShowWifi(); break;
    case B_SET_DISPLAY:  uiShowDisplay(); break;
    case B_SET_SOUND:    uiShowSound(); break;
    case B_SET_LANG:     uiShowLanguage(); break;
    case B_SET_CONTACTS: uiShowContacts(); break;
    case B_SET_ABOUT:    uiShowAbout(); break;
    case B_WIFI_CHANGE: case B_WIFI_RESCAN: uiShowWifiScan(); break;
    case B_WIFI_BACK:    uiShowWifi(); break;
    case B_WIFI_CANCEL:  wifiSetupStop(); uiShowWifi(); break;
    case B_WIFI_MANUAL:  uiWifiQrManual(); break;
    case B_WIFI_FORGET: {
      String cur = WiFi.SSID();
      wifiForget(cur.c_str());
      WiFi.disconnect(false, false);
      ws_auto_t = millis();                          // don't jump straight back onto it: another saved one in 20 s
      uiShowWifi();
      break;
    }
    case B_NET0: case B_NET1: case B_NET2: case B_NET3: case B_NET4: wifiPick(id - B_NET0); break;
    case B_LANG0: case B_LANG1: case B_LANG2: case B_LANG3:
      ui_lang = id - B_LANG0;
      uiSaveSettings();
      Out.printf("# ui: language set to %s (screens and voice check-in)\n", LANG_NAMES[ui_lang]);
      uiShowLanguage();
      break;
    case B_MINUS: case B_PLUS: {
      int d = id == B_PLUS ? 1 : -1;
      char v[8];
      if (ui_screen == SCR_DISPLAY) {
        ui_bright = constrain(ui_bright + 20 * d, 20, 100);
        uiApplyBrightness();
        uiSaveSettings();
        snprintf(v, sizeof(v), "%d%%", ui_bright);
      } else {
        changeVolume(10 * d);
        playToneI2S(880.0f, 120);
        snprintf(v, sizeof(v), "%d%%", speaker_volume);
      }
      uiStepperValue(v);
      break;
    }
    default: break;
  }
}

// ---------------- QMI8658 Burst Read ----------------
// burst-read 12 bytes from QMI8658: ax ay az gx gy gz, each little-endian int16 (low byte first).
// Stores accel in v[0..2] and gyro in v[4..6] (leaving v[3] = 0) so downstream indexing matches MPU-6050 code.
bool readSample(int16_t v[7]) {
  Wire.beginTransmission(IMU_ADDR);
  Wire.write(REG_AX_L);
  Wire.endTransmission(false);
  if (Wire.requestFrom(IMU_ADDR, (uint8_t)12) != 12) return false;
  const int idx[6] = {0, 1, 2, 4, 5, 6};
  uint8_t b[12];
  bool all_same = true;
  for (int i = 0; i < 12; i++) { b[i] = Wire.read(); if (b[i] != b[0]) all_same = false; }
  // one byte repeated 12 times = the sensor sends the same register over and over (auto-increment lost), or is off
  if (all_same) { imu_bad_data++; return false; }
  for (int i = 0; i < 6; i++) v[idx[i]] = (int16_t)((b[2 * i + 1] << 8) | b[2 * i]);   // little-endian: low byte first
  v[3] = 0;                                      // unused temperature slot
  return true;
}

// ---------------- sensor watchdog ----------------
void configureImu() {
  writeReg(REG_CTRL1, VAL_CTRL1);
  writeReg(REG_CTRL2, VAL_CTRL2);
  writeReg(REG_CTRL3, VAL_CTRL3);
  writeReg(REG_CTRL5, VAL_CTRL5);
  writeReg(REG_CTRL7, VAL_CTRL7);
}

// Are the sensor's settings still the ones we wrote? If not (wrong twice in a row, so one bad read doesn't count),
// rewrite them. true = they were right.
bool checkImu() {
  static const uint8_t reg[5]  = {REG_CTRL1, REG_CTRL2, REG_CTRL3, REG_CTRL5, REG_CTRL7};
  static const uint8_t want[5] = {VAL_CTRL1, VAL_CTRL2, VAL_CTRL3, VAL_CTRL5, VAL_CTRL7};
  uint8_t got[5];
  bool ok = false;
  for (int t = 0; t < 2 && !ok; t++) {
    ok = true;
    for (int i = 0; i < 5; i++) { got[i] = readReg(reg[i]); if (got[i] != want[i]) ok = false; }
  }
  if (ok) return true;
  configureImu();
  imu_repairs++;
  static uint32_t said_ms = 0;
  if (imu_repairs == 1 || millis() - said_ms >= 5000) {        // a dead sensor must not flood the log
    said_ms = millis();
    Out.printf("# imu: settings were wrong, rewritten (repair %lu): CTRL1=%02X CTRL2=%02X CTRL3=%02X CTRL5=%02X CTRL7=%02X, "
               "expected %02X %02X %02X %02X %02X\n", (unsigned long)imu_repairs, got[0], got[1], got[2], got[3], got[4],
               want[0], want[1], want[2], want[3], want[4]);
  }
  return false;
}

// One sample, rescuing a failed read if it can be done quickly: retry, then check the settings and read once more.
bool readSampleRetry(int16_t v[7]) {
  uint32_t t0 = micros();
  if (readSample(v)) return true;
  for (int t = 0; t < 2 && micros() - t0 < 5000; t++)
    if (readSample(v)) { imu_retries++; return true; }
  if (micros() - t0 >= 10000) return false;                    // the bus is hanging: don't make the gap longer
  checkImu();
  if (readSample(v)) { imu_retries++; return true; }
  return false;
}

// Header: '#' lines that record.py saves at the top of each file.
void printHeader() {
  Out.printf("# firmware: %s\n", FW_VERSION);
#if HAS_CLOUD_VOICE
  Out.printf("# voice: cloud check-in on %s (the laptop bridge only watches)\n", VOICE_HOST);   // read by watch_bridge.py
#endif
  Out.printf("# sensor: QMI8658 (I2C 0x%02X on SDA=%d, SCL=%d), raw int16 counts\n", IMU_ADDR, SDA_PIN, SCL_PIN);
  Out.println("# accel_range: +-16 g");
  Out.println("# accel_lsb_per_g: 2048");
  Out.println("# gyro_range: +-2048 dps");
  Out.println("# gyro_lsb_per_dps: 16.0");
  Out.println("# dlpf: CTRL5=0x77 (accel + gyro LPF, widest mode ~16 Hz), ODR ~125 Hz, read at 50 Hz");
  Out.printf("# sample_rate_hz: %lu\n", 1000000UL / PERIOD_US);
  Out.printf("# gyro_bias_dps: %.3f,%.3f,%.3f (recorded only: the models are accelerometer-only; raw CSV is unchanged)\n",
                gyro_bias[0], gyro_bias[1], gyro_bias[2]);
  Out.printf("# calibration: %s, offset_g=%.4f,%.4f,%.4f gain=%.4f,%.4f,%.4f%s\n",
                cal_done ? "measured on this watch (button), saved in flash" : "NOT DONE (hold BOOT 3 s or send 'c')",
                cal_off[0], cal_off[1], cal_off[2], cal_gain[0], cal_gain[1], cal_gain[2], cal_done ? "" : " (defaults)");
  Out.printf("# activity axes: %s, model_axes=%c%c,%c%c,%c%c mirror=%d\n",
                AXES_DONE ? "measured" : "PLACEHOLDER (30 s activity levels not trustworthy until Stage 7 is done)",
                MODEL_SIGN[0] < 0 ? '-' : '+', 'x' + MODEL_FROM[0], MODEL_SIGN[1] < 0 ? '-' : '+', 'x' + MODEL_FROM[1],
                MODEL_SIGN[2] < 0 ? '-' : '+', 'x' + MODEL_FROM[2], MIRROR ? 1 : 0);
#if FALL_ALARM_C3
  Out.printf("# fall alarms: C3 = peak > %.1f g -> XGBoost stage 2 -> model A + stillness 5 s after the spike -> "
             "models B + C + stillness 8 s after it (see the C3 lines below)\n", FALL_TRIGGER_G);
  Out.printf("# forest pipeline (SHADOW, prints only, no alarms): peak > %.1f g then accel-only forest score >= %.3f (%d samples, %d features)\n",
                FALL_TRIGGER_G, FALL_PROBA_THRESHOLD, FALL_WIN, FALL_N_FEATURES);
  Out.printf("# forest shadow confirm: its candidate counts as a fall if the wrist turns > %.0f deg (before vs 1-2.5 s after the spike)\n",
                CONFIRM_MIN_TURN_DEG);
#elif FALL_ALARM_V2
  Out.printf("# fall alarms: V2 = peak > %.1f g -> XGBoost stage 2 -> XGBoost confirmation 3.0 s after the spike (see the V2 lines below)\n",
                FALL_TRIGGER_G);
  Out.printf("# forest pipeline (SHADOW, prints only, no alarms): peak > %.1f g then accel-only forest score >= %.3f (%d samples, %d features)\n",
                FALL_TRIGGER_G, FALL_PROBA_THRESHOLD, FALL_WIN, FALL_N_FEATURES);
  Out.printf("# forest shadow confirm: its candidate counts as a fall if the wrist turns > %.0f deg (before vs 1-2.5 s after the spike)\n",
                CONFIRM_MIN_TURN_DEG);
#else
  Out.printf("# fall alarms: peak > %.1f g then accel-only forest score >= %.3f (%d samples, %d features)\n",
                FALL_TRIGGER_G, FALL_PROBA_THRESHOLD, FALL_WIN, FALL_N_FEATURES);
  Out.printf("# confirm: a fall candidate only alarms if the wrist turns > %.0f deg (before vs 1-2.5 s after the spike)\n",
                CONFIRM_MIN_TURN_DEG);
#endif
  Out.printf("# activity (still/moving): HAR forest (still=0/moving=1, %d samples)\n", HAR_WIN);
  Out.println("# result columns: # result,sample_index,har,peak_g,fall_score,fall   (forest pipeline; fall_score -1 = trigger not fired; fall = candidate)");
  if (FALL_STAGE4)
    Out.printf("# forest confirm: also rejected if, in the 1 s before the spike, |a| stayed > %.2f g (no fall; FALL_STAGE4=1)\n", NO_DIP_ABOVE_G);
  else
    Out.println("# forest confirm: no 'falling motion' stage (FALL_STAGE4=0)");
  Out.printf("# lockout: %s\n", LOCKOUT_CONFIRMED_ONLY ? "released after a rejected candidate's spike leaves the window"
                                                       : "5 s from every candidate (as tested)");
  Out.println("# event lines: # EVENT FALL / # EVENT REJECTED,impact_sample_index,score,peak_g=..,turn_deg=..,min_g_before=..");
#if FALL_V2_SHADOW
  Out.printf("# V2 pipeline: ON, %s. Stage 2 XGBoost %d nodes, "
             "score >= %.4f; confirmation XGBoost %d nodes, score >= %.4f, 3.0 s after the spike\n",
             V2_RAISES_ALARMS ? "RAISES THE ALARMS (forest + turn pipeline in shadow: EVENT lines = its verdict)"
             : FALL_ALARM_C3  ? "shadow (prints only; C3 raises the alarms)"
                              : "shadow (prints only; the forest pipeline raises the alarms)",
             FV2_S2_N_NODES, FV2_S2_THRESHOLD, FV2_CF_N_NODES, FV2_CF_THRESHOLD);
  Out.printf("# V2 gyro sign: %s\n", gyro_sign > 0 ? "+1 (measured at calibration)" : gyro_sign < 0 ? "-1 (measured at calibration)"
             : "NOT MEASURED - run the calibration (hold BOOT 3 s); until then V2 runs without the descent features");
  Out.println("# V2 lines: # V2 EVENT FALL|NOT,impact_sample_index,stage2_score,confirm_score,still_std_g=..,moving_frac=..,"
              "impact_dv=..,v_down_gyro=..,drop_gyro_m=..,gyro_after_dps=..,turn_deg=..,gyro_sign=..,today=..");
#endif
#if FALL_ALARM_C3
  Out.printf("# C3 pipeline: RAISES THE ALARMS. Stage 2 XGBoost %d nodes, score >= %.4f; tier 1 (+5 s) model A %d nodes, "
             "alarm if A >= %.2f and still; tier 2 (+8 s) models B %d + C %d nodes, alarm if A >= %.2f, "
             "%.2f B + %.2f C >= %.2f and still\n",
             FC3_S2_N_NODES, FC3_S2_THRESHOLD, FC3_A_N_NODES, FC3_THR_HIGH, FC3_B_N_NODES, FC3_C_N_NODES,
             FC3_THR_REJECT, FC3_W_B, FC3_W_C, FC3_THR_T2);
  Out.println("# C3 lines: # C3 EVENT FALL5|FALL8|RECOVERED|NOT,impact_sample_index,stage2_score,pA,pB,pC,blend,"
              "still_15_5=..,moving_15_5=..,still_3_8=..,moving_3_8=..,step_acf=..,drift_deg=..,impact_dv=..,turn_deg=..,"
              "gyro_sign=..   (FALL5: pB pC blend = -1)");
  Out.println("#           # C3 UNDECIDED,impact_sample_index,stage2_score (data gap: alarms to be safe unless tier 1 "
              "already ruled it out)");
#endif
  Out.printf("# activity model: %s, %d trees, every %d samples (30 s) on core 0\n",
                ACTIVITY_MODEL ? "ON" : "OFF", SG_N_TREES, SG_WIN);
  Out.println("# activity lines: # EVENT ACTIVITY,last_sample_index,label,p_sleep,p_sedentary,p_light,p_mvpa,compute_us   (label 0 sleep, 1 sedentary, 2 light, 3 moderate-vigorous)");
  Out.println("# columns: sample_index,micros,ax,ay,az,gx,gy,gz");
}

// Keep still ~2 s at boot: a still gyro should read 0, whatever it reads is bias.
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
// Run the Python-made test windows through the same C code and compare the answers.
void selfTest() {
  float am[TV_WIN], f[FALL_N_FEATURES], proba[2], hf[5];
  int failed = 0;
  // fall model: 3 real FallAllD windows (fall, daily activity, still)
  for (int w = 0; w < TV_N; w++) {
    for (int i = 0; i < TV_WIN; i++) {
      const float* a = &TV_ACC[(w * TV_WIN + i) * 3];
      am[i] = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    }
    fall_features(am, TV_WIN, f);
    float worst = 0;
    for (int k = 0; k < FALL_N_FEATURES; k++) {
      float ref = TV_FEAT[w * FALL_N_FEATURES + k];
      float err = fabsf(f[k] - ref) / fmaxf(1.0f, fabsf(ref));    // relative error (absolute below 1)
      if (err > worst) worst = err;
    }
    fall_model_predict_proba(f, FALL_N_FEATURES, proba, 2);
    bool ok = worst < 1e-3f && fabsf(proba[1] - TV_SCORE[w]) < 1e-4f;
    if (!ok) failed++;
    Out.printf("# self-test fall %-15s features err %.1e, score %.3f (python %.3f)  %s\n",
                  TV_NAME[w], worst, proba[1], TV_SCORE[w], ok ? "PASS" : "FAIL");
  }
  // still / moving forest (unchanged)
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
  // activity model: 2 Capture-24 windows (features + XGBoost; also times one window's work on this core)
  uint32_t t0 = micros();
  float aerr = sg_self_test();
  uint32_t per_window = (micros() - t0) / SG_N_VECTORS;
  bool aok = aerr < 1e-3f;
  if (!aok) failed++;
  Out.printf("# self-test activity model: worst probability error %.1e, %.1f ms per 30 s window  %s\n",
                aerr, per_window / 1000.0f, aok ? "PASS" : "FAIL");
#if FALL_V2_SHADOW
  // upgraded fall pipeline: 6 real candidates (physics features + confirmation model) and 8 stage 2 windows.
  // Tolerances: a feature differing in the 4th digit can tip one tree to its other branch, which moves the
  // probability by ~1e-3 (checked on 1,641 candidates on the laptop: no decision changed).
  float v2f, v2p;
  uint32_t t1 = micros();
  fv2_self_test(&v2f, &v2p);
  uint32_t v2_us = micros() - t1;
  bool v2ok = v2f < 5e-3f && v2p < 1e-2f;
  if (!v2ok) failed++;
  Out.printf("# self-test V2 fall pipeline: worst feature error %.1e, worst probability error %.1e (%lu us)  %s\n",
                v2f, v2p, v2_us, v2ok ? "PASS" : "FAIL");
#endif
#if FALL_ALARM_C3
  // C3: a stay-down fall and a hard non-fall from our own watch (all 31 features + models A, B, C). Same tolerances
  // as V2 (checked on the laptop on 1,306 candidates: no decision changed).
  float c3f, c3p;
  uint32_t t2 = micros();
  fc3_self_test(&c3f, &c3p);
  uint32_t c3_us = micros() - t2;
  bool c3ok = c3f < 5e-3f && c3p < 1e-2f;
  if (!c3ok) failed++;
  Out.printf("# self-test C3 fall pipeline: worst feature error %.1e, worst probability error %.1e (%lu us for 2)  %s\n",
                c3f, c3p, c3_us, c3ok ? "PASS" : "FAIL");
#endif
  Out.printf("# self-test: %s\n", failed ? "FAILED - device maths does not match Python, do not trust the models" : "all PASS");
}
#endif

// ---------------- activity model task (core 0) ----------------
void activityTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);          // sleep until the main loop hands over a full window
    uint32_t t0 = micros();
    float f[SG_N_FEATURES], p[SG_N_CLASSES];
    sg_features(job_x, job_y, job_z, f);
    sg_predict_proba(f, p);
    int label = sg_hmm_step(&hmm_state, p);           // live smoothing: uses only the past
    uint32_t dt = micros() - t0;
    for (int c = 0; c < SG_N_CLASSES; c++) act_proba[c] = p[c];
    act_label = label;
    act_us = dt;
    if (dt > act_max_us) act_max_us = dt;
    act_index = job_index;
    act_windows++;
    act_new = true;                                   // set last: the main loop reads the results after this
    job_busy = false;
  }
}

// Called with every calibrated sample (model axes). Every 30 s, hand the window to activityTask.
void addActivitySample(const float acc[3]) {
#if ACTIVITY_MODEL
  act_x[act_n] = acc[0]; act_y[act_n] = acc[1]; act_z[act_n] = acc[2];
  if (++act_n < SG_WIN) return;
  act_n = 0;
  if (job_busy || act_task == nullptr) { act_skipped++; return; }   // the last window isn't done yet: skip this one
  memcpy(job_x, act_x, sizeof(act_x)); memcpy(job_y, act_y, sizeof(act_y)); memcpy(job_z, act_z, sizeof(act_z));
  job_index = sample_index - 1;
  job_busy = true;
  xTaskNotifyGive(act_task);
#endif
}

// "h:mm:ss" since boot
void fmtClock(uint32_t ms, char* out, size_t n) {
  uint32_t s = ms / 1000;
  snprintf(out, n, "%lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
}

// "1 h 05 m" like the dashboard's cards (metrics.fmt_hm)
void fmtHM(float minutes, char* out, size_t n) {
  int m = (int)(minutes + 0.5f);
  snprintf(out, n, "%d h %02d m", m / 60, m % 60);
}

// The caregiver dashboard's cards, as text: header chips, Right now, Active, Sleep, Events, the timeline.
void printDashboard() {
  char up[16], since[16], a[16], b[16], c[16], d[16];
  fmtClock(millis(), up, sizeof(up));
  int batt = readBatteryPercent();
  char bat[8];
  if (batt >= 0) snprintf(bat, sizeof(bat), "%d%%", batt); else snprintf(bat, sizeof(bat), "?");
  bool laptop = client && client.connected();
  Out.println();
  Out.println("==================== SilverGuard (on the watch) ====================");
  Out.printf("  Watch online | Battery %s | Up %s | Laptop %s%s\n", bat, up,
             laptop ? "connected" : "not connected", WiFi.status() == WL_CONNECTED ? "" : " (no Wi-Fi)");
  if (now_label >= 0) {
    fmtClock(now_since_ms, since, sizeof(since));
    fmtHM((millis() - now_since_ms) / 60000.0f, a, sizeof(a));
    Out.printf("  Right now        %-15s since %s (%s)%s\n", DASH_NAME[now_label], since, a,
               last_fall_ms && now_since_ms >= last_fall_ms ? " - after fall event" : "");
  } else {
    Out.println("  Right now        -               (first answer 30 s after boot or a gap)");
  }
  fmtHM(level_min[2] + level_min[3], a, sizeof(a));
  fmtHM(level_min[3], b, sizeof(b));
  fmtHM(level_min[2], c, sizeof(c));
  Out.printf("  Active, since boot   %s   (active %s | light %s)\n", a, b, c);
  fmtHM(level_min[0], a, sizeof(a));
  fmtHM(level_min[1], d, sizeof(d));
  if (SHOW_SLEEP) Out.printf("  Sleep, since boot    %s   (resting %s)\n", a, d);
  else            Out.printf("  Resting, since boot  %s   (sleep not shown: SHOW_SLEEP 0)\n", d);
  if (last_fall_ms) {
    fmtClock(last_fall_ms, since, sizeof(since));
    Out.printf("  Events               %lu possible fall(s), last at %s (confidence %.2f) | %lu rejected bump(s)\n",
               (unsigned long)falls, since, last_fall_score, (unsigned long)rejected);
  } else {
    Out.printf("  Events               no falls | %lu rejected bump(s)\n", (unsigned long)rejected);
  }
  // where the spikes went: which stage is strict on this watch
  Out.printf("  Fall stages          %lu spike(s) > %.1f g | forest said no: %lu | wrist didn't turn: %lu",
             (unsigned long)n_spikes, FALL_TRIGGER_G, (unsigned long)n_forest_no, (unsigned long)n_turn_no);
  if (FALL_STAGE4) Out.printf(" | no dip: %lu", (unsigned long)n_dip_no);
  Out.printf(" | alarms: %lu\n", (unsigned long)falls);
  // timeline: oldest left, newest right, one character per 30 s
  char line[TIMELINE_N + 1];
  for (int i = 0; i < timeline_len; i++) line[i] = timeline[(timeline_pos - timeline_len + i + TIMELINE_N) % TIMELINE_N];
  line[timeline_len] = 0;
  Out.printf("  Activity, last 30 min  |%-*s|\n", TIMELINE_N, line);
  Out.println(SHOW_SLEEP ? "                         z Sleeping  . Resting  l Light activity  A Active  ! Flagged event  (1 char = 30 s)"
                         : "                         . Resting  l Light activity  A Active  ! Flagged event  (1 char = 30 s)");
  // same layout with or without sleep (the bridge dashboard reads it); with SHOW_SLEEP 0 sleeping is 0.00, in resting
  Out.printf("  Model: %s %.2f (sleeping %.2f, resting %.2f, light %.2f, active %.2f), %.1f ms on core 0\n",
             DASH_NAME[shown_label], shown_proba[shown_label], shown_proba[0], shown_proba[1], shown_proba[2], shown_proba[3],
             act_us / 1000.0f);
  if (!cal_done)
    Out.println("  * Not calibrated: hold BOOT for 3 s (or send 'c') and follow the screen. Affects the 2.5 g trigger too.");
  else
    Out.printf("  Calibration: done on this watch (worst |a| error %.3f g)\n", cal_worst);
  if (!AXES_DONE)
    Out.println("  * Activity axes not set (watch_setup.h, Stage 7): activity levels are a smoke test, not real numbers.");
  Out.println("=====================================================================");
}

// Print and show a new activity result (from the main loop, so all output stays on one core).
void reportActivity() {
  if (!act_new) return;
  act_new = false;
  int label = act_label;                              // the model's real answer (kept in RAW_STREAM recordings)
  for (int c = 0; c < SG_N_CLASSES; c++) shown_proba[c] = act_proba[c];
  if (!SHOW_SLEEP) {                                  // sleep shown as resting
    shown_proba[1] += shown_proba[0];
    shown_proba[0] = 0;
    if (label == 0) label = 1;
  }
  shown_label = label;
#if HAS_CLOUD
  sgstream::onLevel(label, activityTrusted());        // CLOUD: the level as shown; queued only when it changes
#endif
  // dashboard bookkeeping: minutes per level, "right now", the timeline
  level_min[label] += 0.5f;
  if (label != now_label) { now_label = label; now_since_ms = millis(); }
  timeline[timeline_pos] = fall_in_window ? '!' : DASH_CHAR[label];
  fall_in_window = false;
  timeline_pos = (timeline_pos + 1) % TIMELINE_N;
  if (timeline_len < TIMELINE_N) timeline_len++;
#if RAW_STREAM
  Out.printf("# EVENT ACTIVITY,%lu,%d,%.4f,%.4f,%.4f,%.4f,%lu\n", act_index, act_label,
             act_proba[0], act_proba[1], act_proba[2], act_proba[3], act_us);
#elif DASHBOARD_PRINT
  printDashboard();
#else
  Out.printf("[%8.1f s]  Activity level (last 30 s): %s%s  (sleeping %.2f, resting %.2f, light %.2f, active %.2f; %.1f ms)\n",
             millis() / 1000.0f, DASH_NAME[label], activityTrusted() ? "" : " [watch not set up yet]",
             shown_proba[0], shown_proba[1], shown_proba[2], shown_proba[3], act_us / 1000.0f);
#endif
}

// Every 0.5 s: run both models on the newest samples in the rings.
void runModels() {
  uint32_t t0 = micros();
  float am[HAR_WIN];
  for (int i = 0; i < HAR_WIN; i++) {               // unroll the ring into time order (oldest first)
    am[i] = am_ring[(ring_pos + i) % HAR_WIN];
  }

  // HAR on all 128 samples
  float hf[5];
  har_features(am, HAR_WIN, hf);
  int har = har_model_predict(hf, 5);

  // fall model on the newest 125 samples
  const float* fam = am + (HAR_WIN - FALL_WIN);
  float peak = 0;
  for (int i = 0; i < FALL_WIN; i++) if (fam[i] > peak) peak = fam[i];
  float score = -1.0f;                              // -1 = stage 1 (trigger) did not fire
  bool fall = false;
  if (peak > FALL_TRIGGER_G) {                      // stage 1: big spike?
    float f[FALL_N_FEATURES], proba[2];
    fall_features(fam, FALL_WIN, f);                // stage 2: the accel-only forest decides
    fall_model_predict_proba(f, FALL_N_FEATURES, proba, 2);
    score = proba[1];
    fall = score >= FALL_PROBA_THRESHOLD;
  }

  uint32_t dt = micros() - t0;
  if (dt > max_model_us) max_model_us = dt;

  // Refresh watch screen only when HAR class changes (keeps 50 Hz sampling fast)
  bool har_changed = har != last_har;
  if (har_changed) {
    last_har = har;
    last_peak_g = peak;
    cur_har = har;                                   // the home screen's card picks it up (homeTick)
  }

  uint32_t newest = sample_index - 1;               // index of the last sample in the window
  bool new_candidate = fall && !pending && newest >= lockout_until;
  if (peak > FALL_TRIGGER_G && newest >= spike_lock) {   // a new spike (the same one shows in ~5 overlapping windows)
    n_spikes++;
    spike_lock = newest + FALL_WIN;
  }
  if (new_candidate) n_candidates++;
  n_forest_no = n_spikes > n_candidates ? n_spikes - n_candidates : 0;   // spikes the forest didn't pass on
#if RAW_STREAM
  Out.printf("# result,%lu,%d,%.2f,%.3f,%d\n", newest, har, peak, score, fall ? 1 : 0);   // machine-readable for record.py
#else
  if (score < 0) {                                  // trigger did not fire: forest not run
    if (HALF_SECOND_LINES || har_changed)           // quiet mode: only when still/moving changes
      Out.printf("[%8.1f s]  Activity: %-7s | peak %5.2f g | fall check: -\n", millis() / 1000.0f, ACTIVITY_NAME[har], peak);
  }
  else                                              // big spike: show what the forest thought
    Out.printf("[%8.1f s]  Activity: %-7s | peak %5.2f g | fall check: score %.2f (alarm at %.2f) -> %s\n",
                  millis() / 1000.0f, ACTIVITY_NAME[har], peak, score, FALL_PROBA_THRESHOLD,
                  !fall ? "not a fall" : new_candidate ? "possible fall, checking wrist position for 2.5 s..." : "possible fall (already checking)");
#endif

  // stage 3 starts here: remember where gravity pointed before the spike, decide 2.5 s later in confirmPending()
  if (new_candidate) {
    int ip = 0;                                     // where the spike is inside the 125-sample window
    for (int i = 1; i < FALL_WIN; i++) if (fam[i] > fam[ip]) ip = i;
    pend_impact = (seq - FALL_WIN) + ip;            // window = the last FALL_WIN stored samples
    pend_index  = newest - (FALL_WIN - 1) + ip;
    pend_score  = score; pend_peak = peak;
    pending     = true;
    lockout_until = newest + LOCKOUT_SAMPLES;       // the same spike will appear in the next windows: ignore it
    // mean accel vector before the spike (only as far back as we have data since the last gap)
    int32_t from = (int32_t)pend_impact + PRE_FROM, to = (int32_t)pend_impact + PRE_TO;
    if (from < 0) from = 0;
    pend_has_pre = (to - from) >= 10;
    pend_pre[0] = pend_pre[1] = pend_pre[2] = 0;
    for (int32_t k = from; k < to; k++) {
      pend_pre[0] += vx[k % VEC_RING]; pend_pre[1] += vy[k % VEC_RING]; pend_pre[2] += vz[k % VEC_RING];
    }
    // how the wrist moved in the 1 s leading into the spike: lowest |a| (stage 4, and printed for the logs)
    int32_t m0 = (int32_t)pend_impact + MOTION_FROM;
    if (m0 < 0) m0 = 0;
    pend_min_g = 99.0f;
    for (int32_t k = m0; k < (int32_t)pend_impact; k++) {
      if (amh[k % VEC_RING] < pend_min_g) pend_min_g = amh[k % VEC_RING];
    }
  }
#if FALL_V2_SHADOW
  fv2Step(newest);
#endif
#if FALL_ALARM_C3
  fc3Step(newest);
#endif
}

#if FALL_V2_SHADOW
// ---------------- V2 pipeline (fall_v2.h): XGBoost + XGBoost ----------------
// V2_RAISES_ALARMS: its verdict raises the alarm. Otherwise shadow mode, prints only.
#if V2_RAISES_ALARMS
  #define V2_TAG "[V2]"
#else
  #define V2_TAG "[V2 shadow]"
#endif
uint32_t v1_last_index = 0xFFFFFFFF;   // the forest pipeline's last decided spike, for comparing on the V2 line
bool     v1_last_alarm = false;

// Every 0.5 s, on the same 2.5 s window: stage 1 and stage 2 of V2 (each axis clipped to +-4 g, as in training).
// Mirrors gyro_common.candidates(): first largest |a| = the spike, 5 s lockout after every candidate.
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
  if (cam[ip] <= FALL_TRIGGER_G) return;                    // stage 1
  float f[FALL_N_FEATURES];
  fall_features(cam, FALL_WIN, f);
  float p = fv2_stage2_proba(f);                            // stage 2
  if (p < FV2_S2_THRESHOLD || newest < v2_lockout || v2_pending) return;
  v2_pending = true;
  v2_impact  = seq - FALL_WIN + ip;
  v2_index   = newest - (FALL_WIN - 1) + ip;
  v2_score   = p;
  v2_peak    = cam[ip];
  v2_lockout = newest + LOCKOUT_SAMPLES;
  v2_min_g   = 99.0f;                                       // lowest |a| in the 1 s before the spike (for the logs)
  for (int i = ip - 50; i < ip; i++) {
    if (i < 0) continue;
    if (cam[i] < v2_min_g) v2_min_g = cam[i];
  }
  n_v2_cand++;
#if !RAW_STREAM
  Out.printf("             " V2_TAG " candidate: stage 2 score %.2f (needs %.2f), deciding 3.0 s after the spike...\n",
             p, FV2_S2_THRESHOLD);
#endif
}

// After every sample: 3.0 s after a V2 candidate's spike, the confirmation model decides.
// V2_RAISES_ALARMS: a FALL verdict raises the alarm; a data gap before the verdict also alarms (missing a fall is
// worse than a false alarm, the same rule as the forest pipeline). 0: prints the verdict only and releases the
// forest's alarm if it was waiting for this verdict.
void fv2Confirm(bool data_ok) {
  if (!v2_pending) return;
  if (data_ok && seq < v2_impact + FV2_POST) return;       // after-spike data not complete yet
  v2_pending = false;
  if (!data_ok) {
    Out.printf("# V2 UNDECIDED,%lu,%.3f (data gap)\n", v2_index, v2_score);
#if V2_RAISES_ALARMS
    raiseFallAlarm(v2_score, v2_peak, -1.0f, v2_min_g);    // turn -1 = could not check: alarm to be safe
#endif
  } else {
    static float A[FV2_LEN][3], Gy[FV2_LEN][3];
    int first = v2_impact >= FV2_PRE ? 0 : FV2_PRE - (int)v2_impact;   // less history since the last gap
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
#if RAW_STREAM
    Out.printf("# V2 EVENT %s,%lu,%.3f,%.4f,still_std_g=%.4f,moving_frac=%.3f,impact_dv=%.3f,v_down_gyro=%.3f,"
               "drop_gyro_m=%.3f,gyro_after_dps=%.1f,turn_deg=%.1f,gyro_sign=%d,today=%s\n",
               fall ? "FALL" : "NOT", v2_index, v2_score, p, phys[0], phys[1], phys[2], phys[3], phys[4], phys[5],
               phys[6], gyro_sign, today);
#else
    Out.printf("             " V2_TAG " %s (confirmation %.3f, needs %.3f) | forest pipeline: %s\n",
               fall ? "FALL" : "not a fall", p, FV2_CF_THRESHOLD, today);
    Out.printf("             " V2_TAG " after: |a| spread %.3f g, moving %.0f%% | impact %.2f m/s | "
               "down %.2f m/s over %.2f m%s | turned %.0f deg\n",
               phys[0], 100 * phys[1], phys[2], phys[3], phys[4], gyro_sign ? "" : " (gyro sign not measured)", phys[6]);
#endif
#if V2_RAISES_ALARMS
    if (fall) raiseFallAlarm(v2_score, v2_peak, phys[6], v2_min_g);
#endif
  }
#if FOREST_RAISES_ALARMS
  if (v1_alarm_waiting) {                                   // the forest's alarm waited for this verdict: raise it now
    v1_alarm_waiting = false;
    raiseFallAlarm(pend_score, pend_peak, v1_wait_turn, pend_min_g);
  }
#endif
}
#endif

#if FALL_ALARM_C3
// ---------------- C3 pipeline (fall_c3.h): raises the alarms ----------------
// Every 0.5 s, on the same 2.5 s window: stage 1 and C3's own stage 2 (each axis clipped to +-4 g, as in training).
// Mirrors gyro_common.candidates(): first largest |a| = the spike, 5 s lockout after every candidate. Unlike V2, a
// new candidate may start while an older one still waits for its tier 2 (two slots).
void fc3Step(uint32_t newest) {
  if (seq < (uint32_t)FALL_WIN) return;
  float cam[FALL_WIN];
  int ip = 0;
  for (int i = 0; i < FALL_WIN; i++) {
    uint32_t k = (seq - FALL_WIN + i) % VEC_RING;
    float x = fv2_clip(vx[k]), y = fv2_clip(vy[k]), z = fv2_clip(vz[k]);
    cam[i] = sqrtf(x * x + y * y + z * z);
    if (cam[i] > cam[ip]) ip = i;
  }
  if (cam[ip] <= FALL_TRIGGER_G) return;                    // stage 1
  float f[FALL_N_FEATURES];
  fall_features(cam, FALL_WIN, f);
  float p = fc3_stage2_proba(f);                            // stage 2
  if (p < FC3_S2_THRESHOLD || newest < c3_lockout) return;
  c3_lockout = newest + LOCKOUT_SAMPLES;
  int slot = !c3c[0].active ? 0 : !c3c[1].active ? 1 : -1;
  if (slot < 0) { n_c3_full++; return; }                    // can't happen with the 5 s lockout and an 8 s wait
  C3Cand& c = c3c[slot];
  c.active  = true;
  c.t1_done = false;
  c.impact  = seq - FALL_WIN + ip;
  c.index   = newest - (FALL_WIN - 1) + ip;
  c.score   = p;
  c.peak    = cam[ip];
  c.pa      = -1.0f;
  c.min_g   = 99.0f;                                        // lowest |a| in the 1 s before the spike (for the logs)
  for (int i = ip - 50; i < ip; i++) {
    if (i < 0) continue;
    if (cam[i] < c.min_g) c.min_g = cam[i];
  }
  n_c3_cand++;
#if !RAW_STREAM
  Out.printf("             [C3] candidate: stage 2 score %.2f (needs %.2f), checking 5 s and 8 s after the spike...\n",
             p, FC3_S2_THRESHOLD);
#endif
}

// The slice fall_c3.h reads: 5 s before the spike to 8 s after (n samples of it exist so far), axes clipped to +-4 g.
// FC3_LEN x 3 floats each, in PSRAM (allocBuffers): read twice per candidate, so the slower memory doesn't matter.
float (*c3_acc)[3] = nullptr;
float (*c3_gyr)[3] = nullptr;
static int fc3Slice(int slot, int n) {              // slot number, not the struct: the Arduino tools declare
  const C3Cand& c = c3c[slot];                       // functions above the struct definition
  int first = c.impact >= (uint32_t)FC3_PRE ? 0 : FC3_PRE - (int)c.impact;   // less history since the last gap
  for (int i = 0; i < n; i++) {
    if (i < first) { c3_acc[i][0] = c3_acc[i][1] = c3_acc[i][2] = c3_gyr[i][0] = c3_gyr[i][1] = c3_gyr[i][2] = 0; continue; }
    uint32_t k = (c.impact - FC3_PRE + i) % VEC_RING;
    c3_acc[i][0] = fv2_clip(vx[k]); c3_acc[i][1] = fv2_clip(vy[k]); c3_acc[i][2] = fv2_clip(vz[k]);
    c3_gyr[i][0] = gxh[k]; c3_gyr[i][1] = gyh[k]; c3_gyr[i][2] = gzh[k];
  }
  return first;
}

static void fc3Log(int slot, const char* verdict, const float* F, float pa, float pb, float pc) {
  const C3Cand& c = c3c[slot];
#if RAW_STREAM
  Out.printf("# C3 EVENT %s,%lu,%.3f,%.4f,%.4f,%.4f,%.4f,still_15_5=%.4f,moving_15_5=%.3f,still_3_8=%.4f,moving_3_8=%.3f,"
             "step_acf=%.3f,drift_deg=%.1f,impact_dv=%.3f,turn_deg=%.1f,gyro_sign=%d\n",
             verdict, c.index, c.score, pa, pb, pc, pb < 0 ? -1.0f : fc3_blend(pb, pc),
             F[FC3_F_STILL_STD_15_5S], F[FC3_F_MOVING_FRAC_15_5S], F[FC3_F_STILL_STD_3_8S], F[FC3_F_MOVING_FRAC_3_8S],
             F[FC3_F_POST_STEP_ACF_3_8S], F[FC3_F_POST_ORIENT_DRIFT_3_8S], F[FC3_F_IMPACT_DV], F[FC3_F_TURN], gyro_sign);
#else
  if (pb < 0)
    Out.printf("             [C3] %s at +5 s (model A %.3f, needs %.2f) | after 1.5-5 s: |a| spread %.3f g, moving %.0f%%\n",
               verdict, pa, FC3_THR_HIGH, F[FC3_F_STILL_STD_15_5S], 100 * F[FC3_F_MOVING_FRAC_15_5S]);
  else
    Out.printf("             [C3] %s at +8 s (A %.3f, B %.3f, C %.3f -> %.3f, needs %.2f) | after 3-8 s: |a| spread %.3f g, "
               "moving %.0f%%, step rhythm %.2f, wrist drift %.0f deg\n",
               verdict, pa, pb, pc, fc3_blend(pb, pc), FC3_THR_T2, F[FC3_F_STILL_STD_3_8S], 100 * F[FC3_F_MOVING_FRAC_3_8S],
               F[FC3_F_POST_STEP_ACF_3_8S], F[FC3_F_POST_ORIENT_DRIFT_3_8S]);
#endif
}

// After every sample: tier 1 at +5 s, tier 2 at +8 s. A data gap before the verdict alarms to be safe (as V2 did),
// unless tier 1 already scored the spike below FC3_THR_REJECT (tier 2 could not have alarmed then).
void fc3Confirm(bool data_ok) {
  for (int s = 0; s < 2; s++) {
    C3Cand& c = c3c[s];
    if (!c.active) continue;
    if (!data_ok) {
      c.active = false;
      n_c3_gap++;
      bool ruled_out = c.t1_done && c.pa < FC3_THR_REJECT;
      Out.printf("# C3 UNDECIDED,%lu,%.3f (data gap%s)\n", c.index, c.score, ruled_out ? ", tier 1 had ruled it out" : "");
      if (!ruled_out) { fc3Clear(); raiseFallAlarm(c.score, c.peak, -1.0f, c.min_g); return; }
      continue;
    }
    float F[FC3_NF];
    if (!c.t1_done) {
      if (seq < c.impact + (FC3_T1_N - FC3_PRE)) continue;   // +5 s not reached yet
      int first = fc3Slice(s, FC3_T1_N);
      fc3_features(c3_acc, c3_gyr, first, FC3_T1_N, gyro_sign, c.score, F);
      c.pa = fc3_proba_a(F);
      if (fc3_tier1(F, c.pa) == FC3_ALARM_T1) {
        n_c3_t1++;
        fc3Log(s, "FALL5", F, c.pa, -1.0f, -1.0f);
        C3Cand fall = c;
        fc3Clear();
        raiseFallAlarm(c.pa, fall.peak, F[FC3_F_TURN], fall.min_g);
        return;
      }
      c.t1_done = true;
#if !RAW_STREAM
      Out.printf("             [C3] +5 s: model A %.3f (alarm now needs %.2f and stillness) -> %s\n", c.pa, FC3_THR_HIGH,
                 c.pa < FC3_THR_REJECT ? "below the tier 2 minimum; only a recovered-fall log is still possible at +8 s"
                                       : "waiting for tier 2 at +8 s");
#endif
      continue;
    }
    if (seq < c.impact + (FC3_LEN - FC3_PRE)) continue;      // +8 s not reached yet
    int first = fc3Slice(s, FC3_LEN);
    fc3_features(c3_acc, c3_gyr, first, FC3_LEN, gyro_sign, c.score, F);
    float pb = fc3_proba_b(F), pc = fc3_proba_c(F);
    int v = fc3_tier2(F, c.pa, pb, pc);
    c.active = false;
    if (v == FC3_ALARM_T2) {
      n_c3_t2++;
      fc3Log(s, "FALL8", F, c.pa, pb, pc);
      C3Cand fall = c;
      fc3Clear();
      raiseFallAlarm(fc3_blend(pb, pc), fall.peak, F[FC3_F_TURN], fall.min_g);
      return;
    }
    if (v == FC3_RECOVERED) {
      n_c3_recov++;
      fc3Log(s, "RECOVERED", F, c.pa, pb, pc);
      // a hard fall-like impact, then the wearer moved again: no alarm; logged for the caregiver dashboard
      sendEventToApp("recovered_fall", c.score);
    } else {
      n_c3_none++;
      fc3Log(s, "NOT", F, c.pa, pb, pc);
    }
  }
}
#endif

// Angle (deg) between two vectors = how far the wrist turned relative to gravity.
float angleDeg(const float* u, const float* w) {
  float d = u[0] * w[0] + u[1] * w[1] + u[2] * w[2];
  float nu = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]), nw = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
  if (nu < 1e-6f || nw < 1e-6f) return 180.0f;
  float c = d / (nu * nw);
  if (c > 1) c = 1;
  if (c < -1) c = -1;
  return acosf(c) * 57.29578f;
}

// Called after every stored sample: once 2.5 s have passed since the spike, accept or reject the candidate.
void confirmPending(bool data_ok) {
  if (!pending) return;
  if (data_ok && seq < pend_impact + POST_TO) return;   // after-spike data not complete yet

  float turn = -1.0f;                                   // -1 = could not measure
  if (data_ok && pend_has_pre) {
    float post[3] = {0, 0, 0};
    for (uint32_t k = pend_impact + POST_FROM; k < pend_impact + POST_TO; k++) {
      post[0] += vx[k % VEC_RING]; post[1] += vy[k % VEC_RING]; post[2] += vz[k % VEC_RING];
    }
    turn = angleDeg(pend_pre, post);                    // sums point the same way as means: no need to divide
  }
  pending = false;
  bool no_turn   = turn >= 0 && turn <= CONFIRM_MIN_TURN_DEG;                      // position did not change
  bool no_motion = FALL_STAGE4 && data_ok && pend_min_g > NO_DIP_ABOVE_G;          // stage 4 (off by default)
  bool confirmed = !no_turn && !no_motion;
#if FALL_V2_SHADOW
  v1_last_index = pend_index;                           // for the V2 line: what today's pipeline said about this spike
  v1_last_alarm = confirmed;
#endif

  if (!confirmed) {
    rejected++;
    if (no_turn) n_turn_no++; else n_dip_no++;
#if LOCKOUT_CONFIRMED_ONLY
    lockout_until = pend_index + FALL_WIN;            // free again once this spike has left the 2.5 s window
#endif
#if RAW_STREAM
    Out.printf("# EVENT REJECTED,%lu,%.3f,peak_g=%.2f,turn_deg=%.1f,min_g_before=%.2f\n",
                  pend_index, pend_score, pend_peak, turn, pend_min_g);
#else
    if (no_turn)
      Out.printf("             -> NOT a fall: wrist only turned %.0f deg (needs > %.0f). Probably a hit / clap / tap. (lowest %.2f g before)\n",
                    turn, CONFIRM_MIN_TURN_DEG, pend_min_g);
    else
      Out.printf("             -> NOT a fall: no drop before the knock (lowest %.2f g, needs < %.2f). Probably put down.\n",
                    pend_min_g, NO_DIP_ABOVE_G);
#endif
    return;
  }

#if RAW_STREAM
  // the forest pipeline's verdict (the recorder reads EVENT lines as the forest's, V2 EVENT lines as V2's)
  Out.printf("# EVENT FALL,%lu,%.3f,peak_g=%.2f,turn_deg=%.1f,min_g_before=%.2f\n",
                pend_index, pend_score, pend_peak, turn, pend_min_g);
#endif
#if !FOREST_RAISES_ALARMS
  // shadow only: V2 (0.5 s later) or C3 (5-8 s after the spike) decides and raises the alarm
  n_forest_fall++;
#if !RAW_STREAM
  Out.printf("             [forest shadow] FALL (score %.2f, wrist turned %.0f deg) - no alarm from this pipeline; %s decides\n",
             pend_score, turn, FALL_ALARM_C3 ? "C3" : "V2");
#endif
#else
#if FALL_V2_SHADOW
  // The check-in stops sampling, so if V2 is looking at the same spike, give it its last 0.5 s first.
  // The alarm itself is the forest's decision and always goes ahead.
  if (data_ok && v2_pending && (int32_t)(v2_index - pend_index) <= 100 && (int32_t)(pend_index - v2_index) <= 100) {
    v1_alarm_waiting = true;
    v1_wait_turn = turn;
    return;
  }
#endif
  raiseFallAlarm(pend_score, pend_peak, turn, pend_min_g);
#endif
}

// A confirmed fall (from C3 if FALL_ALARM_C3, else V2 if FALL_ALARM_V2, else the forest pipeline): count it, send it,
// start the check-in.
// score = the stage 2 score (V2: XGBoost, forest: vote fraction), peak = |a| at the spike, turn = wrist turn
// (-1 = could not check), min_g = lowest |a| in the 1 s before the spike.
// ---------------- CLOUD VOICE: the voice check-in on the Cloud Run voice server (1.2) ----------------
// Same HTTP exchange as Melv's ESP32-C3 prototype (Melv-Codes/ESP32-SpeakerWiFiVer), on this watch's ES8311 speaker
// and ES7210 mic. Everything here runs on the main loop while the fall alert is showing (sampling is paused then),
// and keeps checking the buttons. The ingest stream keeps its own TLS connection on core 0 meanwhile.
bool cv_pending = false;   // a fall alarm is up and its cloud check-in hasn't run yet (loop() starts it)
bool cv_failed  = false;   // this alarm's cloud check-in couldn't finish: the 30 s countdown alerts instead
char cv_event_id[32] = "";    // the fall's Firestore id (boot-seq): the voice server adds the check-in result to it

#if HAS_CLOUD_VOICE
const uint32_t CV_FIRST_WAIT_MS = 45000;   // first request after a quiet spell: allows the server's cold start (~30 s)
const uint32_t CV_REPLY_WAIT_MS = 40000;   // after the recording: Whisper + Claude (~6 s on a warm server)
const uint32_t CV_RECORD_S      = UI_LISTEN_S;   // seconds of mic audio per attempt (7, as on the C3 prototype)
const int      CV_MAX_ATTEMPTS  = 2;       // the server answers "retry" once if it heard nothing
const uint32_t CV_ALERT_RETRY_MS = 15000;  // /alert failed: try again after this long

enum { CV_NO_TAP = 0, CV_TAP_OK, CV_TAP_HELP, CV_TAP_STOP };          // taps (plain ints: Arduino puts prototypes above enums)
enum { CV_RES_OK, CV_RES_ALERTED, CV_RES_TAP_OK, CV_RES_TAP_HELP, CV_RES_FAILED };   // check-in results

// A new press on I'm OK (or BOOT, or End call), Call for help / Need help, or Stop & submit?
bool cv_manual = false;    // latest-ui: an alert from Quick Help (no fall): score 0, no fall event id

int cvTap() {
  if (digitalRead(BTN_BOOT_PIN) == LOW) return CV_TAP_OK;
  int id = uiAlarmPress();
  if (id == B_OK || id == B_ENDCALL) return CV_TAP_OK;
  if (id == B_HELP) return CV_TAP_HELP;
  if (id == B_STOP) return CV_TAP_STOP;
  return CV_NO_TAP;
}

// The HTTPS connect (DNS + TCP + TLS handshake) takes seconds. It used to run on the loop, so the screen froze
// and taps were ignored until it ended. Now a helper task does it (its stack is static, so it takes no heap from
// the TLS handshake) while the loop keeps the dots moving and watches the buttons.
const uint32_t CV_CONNECT_MS = 10000;               // TCP connect limit; the TLS handshake has its own (below)
const int      CV_HANDSHAKE_S = 12;
static WiFiClientSecure* volatile cvj_client = nullptr;
static volatile int cvj_state = 0;                  // 0 working, 1 connected, 2 failed
static TaskHandle_t cvj_task = nullptr;
static StaticTask_t cvj_tcb;
static StackType_t  cvj_stack[12288];

void cvConnWorker(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    bool ok = cvj_client->connect(VOICE_HOST, 443, CV_CONNECT_MS);
    cvj_state = ok ? 1 : 2;
  }
}

void cvWorkerStart() {
  if (!cvj_task)
    cvj_task = xTaskCreateStaticPinnedToCore(cvConnWorker, "cvconnect", sizeof(cvj_stack) / sizeof(StackType_t),
                                             nullptr, 1, cvj_stack, &cvj_tcb, 1);
}

// Wait ms, keeping the screen alive; a tap that counts ends it early (tap set).
void cvIdle(uint32_t ms, int* tap, bool help_counts) {
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    uiAnimTick();
    if (tap && !*tap) {
      int t = cvTap();
      if (t == CV_TAP_OK || (t == CV_TAP_HELP && help_counts)) { *tap = t; return; }
    }
    delay(20);
  }
}

// One connect on the helper task. A tap is remembered at once; the connect itself can't be cut short, so this
// still waits for it (at most the time limits above) before returning false.
bool cvConnectOnce(WiFiClientSecure& c, int* tap, bool help_counts) {
  if (!cvj_task) return c.connect(VOICE_HOST, 443, CV_CONNECT_MS);
  cvj_client = &c;
  cvj_state = 0;
  xTaskNotifyGive(cvj_task);
  while (cvj_state == 0) {
    uiAnimTick();
    if (tap && !*tap) {
      int t = cvTap();
      if (t == CV_TAP_OK || (t == CV_TAP_HELP && help_counts)) *tap = t;
    }
    delay(20);
  }
  return cvj_state == 1 && !(tap && *tap);
}

bool cvConnect(WiFiClientSecure& c, int* tap = nullptr, bool help_counts = true) {
#ifdef STREAM_ROOT_CA
  c.setCACert(STREAM_ROOT_CA);
#else
  c.setInsecure();                                  // prototype: encrypted, server not verified (as the ingest stream)
#endif
  c.setHandshakeTimeout(CV_HANDSHAKE_S);
  if (WiFi.status() != WL_CONNECTED) { Out.println("# voice: no Wi-Fi"); return false; }
  for (int i = 1; i <= 3; i++) {                    // a busy moment (memory, Wi-Fi) usually passes in a second
    if (cvConnectOnce(c, tap, help_counts)) return true;
    c.stop();
    if (tap && *tap) return false;                  // I'm OK / Call for help while connecting
    Out.printf("# voice: could not connect to %s (try %d of 3, free heap %u, largest block %u)\n", VOICE_HOST, i,
               (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    if (i < 3) { cvIdle(1000, tap, help_counts); if (tap && *tap) return false; }
  }
  return false;
}

// The watch has memory for one TLS handshake at a time (2026-12-07: the check-in's connect failed with 31 KB as
// the largest free block while the ingest stream was sending the fall). So: let the stream finish what is
// queued (the fall reaches the dashboard first), then hold it until this HTTPS work is over.
void cvHoldStream() {
#if HAS_CLOUD
  uint32_t t0 = millis();
  while (!sgstream::idle() && millis() - t0 < 6000) { uiAnimTick(); delay(20); }
  if (!sgstream::hold(true)) Out.println("# voice: the cloud stream didn't pause in time, connecting anyway");
#endif
}
void cvReleaseStream() {
#if HAS_CLOUD
  sgstream::hold(false);
#endif
}

// Wait for the server to start answering, watching the buttons. false = timeout, closed, or a tap that counts
// (help_counts = false: only I'M OK stops the wait, e.g. while an alert is being sent).
bool cvWaitReply(WiFiClientSecure& c, uint32_t timeoutMs, int& tap, bool help_counts = true) {
  uint32_t t0 = millis();
  while (!c.available()) {
    int t = cvTap();
    if (t == CV_TAP_OK || (t == CV_TAP_HELP && help_counts)) { tap = t; return false; }
    if (!c.connected() || millis() - t0 > timeoutMs) return false;
    uiAnimTick();
    delay(20);
  }
  return true;
}

bool cvReadLine(WiFiClientSecure& c, char* buf, size_t n, uint32_t timeoutMs = 5000) {
  size_t k = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    if (!c.available()) { if (!c.connected()) break; delay(2); continue; }
    char ch = (char)c.read();
    if (ch == '\n') { if (k && buf[k - 1] == '\r') k--; buf[k] = 0; return true; }
    if (k + 1 < n) buf[k++] = ch;
  }
  buf[k] = 0;
  return false;
}

// Status line + headers. Picks out Content-Length and X-Reply / X-Next (check-in) or X-Alert (alert).
bool cvReadHeaders(WiFiClientSecure& c, int& status, int32_t& len, char* reply, char* next) {
  char line[160];
  status = 0; len = -1; reply[0] = next[0] = 0;
  if (!cvReadLine(c, line, sizeof(line))) return false;
  sscanf(line, "HTTP/%*s %d", &status);
  while (cvReadLine(c, line, sizeof(line))) {
    if (!line[0]) return status > 0;                // blank line: the body starts here
    if (!strncasecmp(line, "content-length:", 15)) len = atol(line + 15);
    else if (!strncasecmp(line, "x-reply:", 8)) sscanf(line + 8, " %15s", reply);
    else if (!strncasecmp(line, "x-alert:", 8)) sscanf(line + 8, " %15s", reply);
    else if (!strncasecmp(line, "x-next:", 7))  sscanf(line + 7, " %15s", next);
  }
  return false;
}

// Play the response body (16 kHz mono 16-bit PCM) on the speaker. Stops at a tap. false = cut short.
bool cvPlayBody(WiFiClientSecure& c, int32_t len, int& tap) {
  const size_t CHUNK = 256;
  int16_t samples[CHUNK], stereo[CHUNK * 2];
  uint8_t* buf = (uint8_t*)samples;
  size_t have = 0;                                  // bytes in buf (an odd byte waits for its partner)
  int32_t left = len;                               // -1 = until the server closes
  uint32_t last_data = millis();
  while (left != 0) {
    int t = cvTap();
    if (t == CV_TAP_OK || t == CV_TAP_HELP) { tap = t; writeSilenceI2S(); return false; }
    int avail = c.available();
    if (avail <= 0) {
      if (!c.connected() || millis() - last_data > 5000) break;
      delay(2);
      continue;
    }
    size_t want = sizeof(samples) - have;
    if (left > 0 && (int32_t)want > left) want = (size_t)left;
    if ((size_t)avail < want) want = (size_t)avail;
    int got = c.read(buf + have, want);
    if (got <= 0) continue;
    last_data = millis();
    have += (size_t)got;
    if (left > 0) left -= got;
    size_t frames = have / 2;
    for (size_t i = 0; i < frames; i++) stereo[2 * i] = stereo[2 * i + 1] = samples[i];
    if (audio_ok && frames) i2s.write((uint8_t*)stereo, frames * 2 * sizeof(int16_t));
    if (have & 1) { buf[0] = buf[have - 1]; have = 1; } else have = 0;
  }
  writeSilenceI2S();
  return left <= 0;
}

// GET /prompt/<name> and play it.
bool cvPlayPrompt(const char* name, uint32_t waitMs, int& tap) {
  WiFiClientSecure c;
  if (!cvConnect(c, &tap)) return false;
  // ?lang=: the server speaks only the watch's language (not English then Mandarin), so the question is shorter
  c.printf("GET /prompt/%s?lang=%s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n", name, LANG_CODES[ui_lang], VOICE_HOST);
  int status; int32_t len; char r[16], nx[16];
  bool ok = cvWaitReply(c, waitMs, tap) && cvReadHeaders(c, status, len, r, nx) && status == 200;
  if (!ok && !tap) Out.printf("# voice: /prompt/%s failed (HTTP %d)\n", name, status);
  if (ok) ok = cvPlayBody(c, len, tap);
  c.stop();
  return ok;
}

// POST /checkin, streaming the mic while it records (the server gets the audio as it is spoken).
// false = connection problem or a tap (closing early tells the server to drop this check-in).
// ---- the microphone records in its own task, so a slow network never stalls it ----
// Before, one loop read 8 ms of mic then sent it: when Wi-Fi was slow the send waited, the timer stopped (often at
// 2 s) and the mic audio of that wait was lost. Now a task on core 0 (free: the cloud stream is held during the
// check-in) fills a ring buffer in real time, and the upload sends from it as fast as the network allows.
struct CvRec {
  int16_t* buf; uint32_t cap, total;
  volatile uint32_t wr, rd;                         // samples recorded / sent (only ever grow)
  volatile bool stop, quit, done;                   // stop: I'm done talking (rest is silence); quit: tap, give up
  volatile uint32_t waits;                          // times the ring was full (the network fell > cap behind)
};
CvRec cv_rec;

void cvRecTask(void*) {
  const uint32_t CH = 128;
  int16_t stereo[CH * 2];
  micPickReset(); micLevelReset();
  if (audio_ok) for (int i = 0; i < 12; i++)        // drop ~0.1 s of old mic data, and see which mics carry sound
    micPickAdd(stereo, i2s.readBytes((char*)stereo, sizeof(stereo)) / 4);
  micPick();
  while (!cv_rec.quit && cv_rec.wr < cv_rec.total) {
    uint32_t n = min<uint32_t>(CH, cv_rec.total - cv_rec.wr);
    size_t frames = (audio_ok && !cv_rec.stop) ? i2s.readBytes((char*)stereo, n * 2 * sizeof(int16_t)) / 4 : 0;
    if (cv_rec.wr + n - cv_rec.rd > cv_rec.cap) {   // full: wait for the upload rather than overwrite unsent audio
      cv_rec.waits++;
      while (!cv_rec.quit && cv_rec.wr + n - cv_rec.rd > cv_rec.cap) vTaskDelay(1);
    }
    uint32_t w = cv_rec.wr;
    for (uint32_t i = 0; i < n; i++) {
      int16_t v = i < frames ? micSample(stereo, i) : 0;
      if (i < frames) micLevelAdd(v);
      cv_rec.buf[(w + i) % cv_rec.cap] = v;
    }
    cv_rec.wr = w + n;
  }
  cv_rec.done = true;
  vTaskDelete(nullptr);
}

void cvRecEnd() {                                   // stop the task and free the buffer
  cv_rec.quit = true;
  uint32_t t0 = millis();
  while (!cv_rec.done && millis() - t0 < 1000) delay(2);
  if (cv_rec.done) free(cv_rec.buf);                // (if it never ended, leak the buffer rather than free it under it)
  cv_rec.buf = nullptr;
}

bool cvUploadMicInline(WiFiClientSecure& c, uint32_t total, int& tap);

// POST /checkin: the mic is recorded by cvRecTask and streamed from its buffer as it fills.
bool cvUploadMic(WiFiClientSecure& c, int attempt, int& tap) {
  uint32_t total = AUDIO_RATE * CV_RECORD_S;
  // lang: speech recognition listens for this language only (no detection step) and the reply is spoken in it
  c.printf("POST /checkin?device_id=%s&attempt=%d&score=%.2f&event_id=%s&lang=%s HTTP/1.1\r\nHost: %s\r\n"
           "Content-Type: application/octet-stream\r\nContent-Length: %lu\r\nConnection: close\r\n\r\n",
           STREAM_DEVICE_ID, attempt, pend_score, cv_event_id, LANG_CODES[ui_lang], VOICE_HOST,
           (unsigned long)(total * sizeof(int16_t)));
  // The whole 7 s (224 KB) in PSRAM; without PSRAM, as much normal RAM as allows, leaving room for Wi-Fi and TLS.
  cv_rec = CvRec{};
  uint32_t cap = 0;
  if (psramFound()) {
    cap = total;
    cv_rec.buf = (int16_t*)ps_malloc(cap * sizeof(int16_t));
  }
  if (!cv_rec.buf) {
    int32_t room = ((int32_t)ESP.getMaxAllocHeap() - 48 * 1024) / (int32_t)sizeof(int16_t);
    cap = (uint32_t)constrain(room, 0, (int32_t)total);
    cv_rec.buf = cap >= 8192 ? (int16_t*)malloc(cap * sizeof(int16_t)) : nullptr;   // at least ~0.5 s, or the old way
  }
  if (cv_rec.buf) {
    cv_rec.cap = cap; cv_rec.total = total;
    if (xTaskCreatePinnedToCore(cvRecTask, "cvrec", 4096, nullptr, 3, nullptr, 0) != pdPASS) {
      free(cv_rec.buf); cv_rec.buf = nullptr;
    }
  }
  if (!cv_rec.buf) {
    Out.printf("# voice: no memory for a recording buffer (largest block %u): recording and sending in step\n",
               (unsigned)ESP.getMaxAllocHeap());
    bool ok = cvUploadMicInline(c, total, tap);
    if (ok) micLevelPrint();
    return ok;
  }
  uint32_t t0 = millis(), lag_max = 0, last_ui = 0;
  int shown = -1;
  while (cv_rec.rd < total) {
    if (millis() - last_ui >= 100) {                // every 0.1 s: dots, taps, timer (it follows the recording)
      last_ui = millis();
      uiAnimTick();
      int t = cv_rec.stop ? CV_NO_TAP : cvTap();
      if (t == CV_TAP_STOP) { cv_rec.stop = true; Out.println("# voice: Stop & submit"); }
      else if (t != CV_NO_TAP) { tap = t; cvRecEnd(); return false; }
      int sec = (int)(cv_rec.wr / AUDIO_RATE);
      if (!cv_rec.stop && sec != shown) { shown = sec; uiListenTimer(sec, CV_RECORD_S); }
    }
    uint32_t rd = cv_rec.rd, avail = cv_rec.wr - rd;
    if (avail == 0) { delay(2); continue; }
    lag_max = max(lag_max, avail);
    uint32_t at = rd % cv_rec.cap;
    uint32_t n = min(min(avail, cv_rec.cap - at), (uint32_t)1024);   // contiguous, at most 2 KB per write
    if (c.write((const uint8_t*)(cv_rec.buf + at), n * sizeof(int16_t)) != n * sizeof(int16_t)) {
      Out.println("# voice: upload failed (connection dropped)");
      cvRecEnd();
      return false;
    }
    cv_rec.rd = rd + n;
  }
  Out.printf("# voice: sent %.1f s of audio in %.1f s; the upload fell up to %.2f s behind (buffer %.1f s, full %lu times)\n",
             total / (float)AUDIO_RATE, (millis() - t0) / 1000.0f, lag_max / (float)AUDIO_RATE,
             cv_rec.cap / (float)AUDIO_RATE, (unsigned long)cv_rec.waits);
  micLevelPrint();
  cvRecEnd();
  return true;
}

// The old way (no memory for a buffer): read 8 ms of mic, send it, repeat. A slow send stalls the mic.
bool cvUploadMicInline(WiFiClientSecure& c, uint32_t total, int& tap) {
  const size_t CHUNK = 128;
  int16_t stereo[CHUNK * 2], mono[CHUNK];
  micPickReset(); micLevelReset();
  if (audio_ok) for (int i = 0; i < 12; i++)        // drop ~0.1 s of old mic data, and see which mics carry sound
    micPickAdd(stereo, i2s.readBytes((char*)stereo, sizeof(stereo)) / 4);
  micPick();
  uint32_t left = total, chunks = 0;
  int shown = -1;
  bool stop = false;                                // Stop & submit: the rest of the recording is sent as silence
  while (left > 0) {
    if (!stop && ++chunks % 12 == 0) {              // every ~0.1 s
      uiAnimTick();
      int t = cvTap();
      if (t == CV_TAP_STOP) { stop = true; Out.println("# voice: Stop & submit"); }
      else if (t != CV_NO_TAP) { tap = t; return false; }
    }
    int sec = (int)((total - left) / AUDIO_RATE);
    if (!stop && sec != shown) { shown = sec; uiListenTimer(sec, CV_RECORD_S); }
    size_t n = left > CHUNK ? CHUNK : left;
    size_t got = (audio_ok && !stop) ? i2s.readBytes((char*)stereo, n * 2 * sizeof(int16_t)) : 0;
    size_t frames = got / (2 * sizeof(int16_t));
    for (size_t i = 0; i < n; i++) {
      mono[i] = i < frames ? micSample(stereo, i) : 0;
      if (i < frames) micLevelAdd(mono[i]);
    }
    if (c.write((const uint8_t*)mono, n * sizeof(int16_t)) != n * sizeof(int16_t)) {
      Out.println("# voice: upload failed (connection dropped)");
      return false;
    }
    left -= n;
  }
  return true;
}

int cvTapResult(int tap) { return tap == CV_TAP_OK ? CV_RES_TAP_OK : CV_RES_TAP_HELP; }

int cloudCheckInSteps();

// The whole check-in, with the cloud stream paused around it.
int cloudCheckIn() {
  uiFallLine3("Connecting...");
  cvHoldStream();
  int r = cloudCheckInSteps();
  cvReleaseStream();
  return r;
}

// Question -> record -> reply, up to CV_MAX_ATTEMPTS times.
int cloudCheckInSteps() {
  int tap = CV_NO_TAP;
  uint32_t t0 = millis();
  Out.printf("# voice: cloud check-in with %s (free heap %u, largest block %u, PSRAM free %u)\n", VOICE_HOST,
             (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap(), (unsigned)ESP.getFreePsram());
  uiFallLine3("Connecting...");
  if (!cvPlayPrompt("question", CV_FIRST_WAIT_MS, tap)) return tap ? cvTapResult(tap) : CV_RES_FAILED;
  Out.printf("# voice: question played (%.1f s)\n", (millis() - t0) / 1000.0f);

  for (int attempt = 1; attempt <= CV_MAX_ATTEMPTS; attempt++) {
    WiFiClientSecure c;
    if (!cvConnect(c, &tap)) return tap ? cvTapResult(tap) : CV_RES_FAILED;
    if (ui_screen != SCR_FALL) uiFallScreen(PH_LISTEN); else uiFallLower(PH_LISTEN);
    if (attempt > 1) uiFallLine3("Sorry, please say it again");   // the heading already says "Answer out loud"
    Out.printf("# voice: listening %lu s (attempt %d)\n", (unsigned long)CV_RECORD_S, attempt);
    if (!cvUploadMic(c, attempt, tap)) { c.stop(); return tap ? cvTapResult(tap) : CV_RES_FAILED; }

    uiShowProcessing();
    uint32_t tw = millis();
    int status = 0; int32_t len; char reply[16], next[16];
    if (!cvWaitReply(c, CV_REPLY_WAIT_MS, tap) || !cvReadHeaders(c, status, len, reply, next) || status != 200) {
      c.stop();
      if (tap) return cvTapResult(tap);
      Out.printf("# voice: no answer from the server (HTTP %d after %.1f s)\n", status, (millis() - tw) / 1000.0f);
      return CV_RES_FAILED;
    }
    Out.printf("# voice: server -> reply=%s next=%s (%.1f s after the recording)\n", reply, next,
               (millis() - tw) / 1000.0f);
    if (strcmp(next, "retry") == 0) { uiFallScreen(PH_ASK); uiFallLine3("Sorry, I didn't catch that"); }
    cvPlayBody(c, len, tap);
    c.stop();
    if (tap) return cvTapResult(tap);
    if (strcmp(next, "retry") != 0) {
      Out.printf("# voice: check-in done in %.1f s\n", (millis() - t0) / 1000.0f);
      return strcmp(reply, "ok") == 0 ? CV_RES_OK : CV_RES_ALERTED;
    }
  }
  return CV_RES_ALERTED;                            // not reached: the server's last attempt always says "done"
}

// POST /alert: the server sends the caregiver a Telegram message. 1 = sent (or sent in the last 30 s),
// 0 = failed, -1 = I'M OK tapped while waiting.
int cvSendAlertSteps(const char* reason);

int cvSendAlert(const char* reason) {
  cvHoldStream();
  int r = cvSendAlertSteps(reason);
  cvReleaseStream();
  return r;
}

int cvSendAlertSteps(const char* reason) {
  WiFiClientSecure c;
  int tap0 = CV_NO_TAP;
  if (!cvConnect(c, &tap0, false)) return tap0 == CV_TAP_OK ? -1 : 0;
  c.printf("POST /alert?device_id=%s&reason=%s&score=%.2f&event_id=%s HTTP/1.1\r\nHost: %s\r\nContent-Length: 0\r\n"
           "Connection: close\r\n\r\n", STREAM_DEVICE_ID, reason, cv_manual ? 0.0f : last_fall_score,
           cv_manual ? "" : cv_event_id, VOICE_HOST);
  int tap = CV_NO_TAP;
  int status = 0; int32_t len; char result[16], nx[16];
  bool ok = cvWaitReply(c, CV_FIRST_WAIT_MS, tap, false) && cvReadHeaders(c, status, len, result, nx) && status == 200;
  c.stop();
  if (tap == CV_TAP_OK) return -1;
  if (!ok) { Out.printf("# voice: /alert failed (HTTP %d)\n", status); return 0; }
  Out.printf("# voice: /alert %s -> %s\n", reason, result);
  return strcmp(result, "not_sent") == 0 ? 0 : 1;
}
#endif  // HAS_CLOUD_VOICE

void raiseFallAlarm(float score, float peak, float turn, float min_g) {
  falls++;
#if HAS_CLOUD
  sgstream::sendFall(score, peak, turn, cv_event_id);   // CLOUD: confirmed fall goes online at once (queued if offline)
#endif
  last_fall_ms = millis();
  last_fall_score = score;                             // this alarm's score (the check-in's messages use it too)
  fall_in_window = true;                              // the dashboard's timeline marks this 30 s with '!'
  // RAW_STREAM: the decision's own line is already out ("# EVENT FALL" = forest, "# V2 EVENT FALL" = V2)
#if HAS_CLOUD_VOICE
  Out.println("# voice: cloud check-in for this fall (the laptop bridge only watches)");   // before the fall line
#endif
  Out.println(ALERT_TEXT);
  if (turn < 0) Out.println("(could not check the wrist position: data gap, alarming to be safe)");
  else Out.printf("%s fall: score %.2f, peak %.2f g, wrist turned %.0f deg, lowest %.2f g in the 1 s before the impact.\n",
                     FALL_ALARM_C3 ? "C3 (stage 2 + two tiers)" : FALL_ALARM_V2 ? "V2 (XGBoost + XGBoost)" : "Forest",
                     score, peak, turn, min_g);

  sendEventToApp("fall", score);
  playFallAlertTone();                                  // same alert tone as the USB prototype

#if HALT_ON_FALL
  screenWake();                                       // the alert must be seen
  alarm_active   = true;
  help_sent      = false;
  alarm_start_ms = millis();
  last_alert_ms  = millis();
  user_ok_cancel = false;                              // a new alarm: the laptop's check-in may talk and listen
  uiFallScreen(HAS_CLOUD_VOICE ? PH_ASK : PH_COUNT);  // latest-ui: overrides whatever screen was showing
  if (HAS_CLOUD_VOICE) uiFallLine3("Connecting..."); else uiFallCountdown(30);
  Out.println("Check-in active on watch screen: tap I'm OK, tap Call for help, press BOOT, or send 'r'.");
  cv_failed  = false;
#if HAS_CLOUD_VOICE
  cv_pending = true;                                   // CLOUD VOICE: loop() runs the check-in next
#endif
#endif
}

#if HAS_CLOUD_VOICE
// CLOUD VOICE: run the check-in and act on its result (called from loop() while the alarm is up).
void runCloudCheckIn() {
  int r = cloudCheckIn();
  switch (r) {
    case CV_RES_OK:
      resumeFromAlarm("voice check-in: ok", false);
      break;
    case CV_RES_TAP_OK:
      resumeFromAlarm("I'M OK during the voice check-in", true);
      break;
    case CV_RES_ALERTED:                               // the server already sent the Telegram alert
      help_sent = true;
      Out.println("# voice: the server alerted the caregiver (help or no reply)");
      sendEventToApp("fall", last_fall_score, "help");
      uiShowHelp();
      uiHelpStatus("Caregiver notified", C_T_GREEN);
      break;
    case CV_RES_TAP_HELP:
      escalateHelp("touchscreen: need help");
      break;
    case CV_RES_FAILED:
      cv_failed = true;
      Out.println("# voice: cloud check-in failed: the on-watch buttons and the 30 s countdown take over");
      alarm_start_ms = millis();                       // a full 30 s from now
      uiFallScreen(PH_COUNT);
      uiFallCountdown(30);
      break;
  }
  next_time = micros() + PERIOD_US;
}
#endif

// by_user = I'M OK on the watch (screen or BOOT): the laptop's voice check-in must stop too (user_ok_cancel).
void resumeFromAlarm(const char* reason, bool by_user) {
  Out.printf("# Check-in resolved (%s): resuming monitoring.\n", reason);
  bool was_help = help_sent;                           // latest-ui: after Help requested, go straight to the clock
  if (by_user) {
    user_ok_cancel  = true;                            // stays until the laptop sends 'r' (or the next fall)
    Out.println("# I'M OK on the watch: the voice check-in stops (no alert)");
  }
  sendEventToApp("still", last_fall_score, "ok");
  alarm_active = false;
  help_sent    = false;
  ring_filled  = 0;                                     // start fresh windows: the old ones contain the fall
  seq          = 0;
  pending      = false;                                 // seq restarts: a forest candidate (shadow, if V2 alarmed) is stale
#if FALL_V2_SHADOW
  v2_pending   = false;
#endif
#if FALL_ALARM_C3
  fc3Clear();                                          // C3's other slot is stale too
#endif
  since_result = 0;
  act_n        = 0;                                     // the 30 s window broke while sampling was paused
  last_har     = -1;
  cur_har      = -1;
  if (was_help || strcmp(reason, "laptop 'r'") == 0) drawHome();
  else uiShowOk("Fall event recorded.", "Alert cancelled.");
  if (by_user) { playToneI2S(660.0f, 90); playToneI2S(880.0f, 130); }   // soft "OK" chime
  next_time    = micros() + PERIOD_US;
  Out.println("Resumed: monitoring again (first result after 2.56 s).");
}

void escalateHelp(const char* reason) {
  if (help_sent) return;
  help_sent = true;
  Out.printf("# ESCALATING FALL ALERT (%s) -> notifying caregiver!\n", reason);
  sendEventToApp("fall", last_fall_score, "help");
  if (ui_screen != SCR_HELP) uiShowHelp();
  uiHelpStatus("Sending now", C_T_AMBER);
#if HAS_CLOUD_VOICE
  // CLOUD VOICE: without the laptop nobody else sends this alert, so ask the voice server to.
  const char* why = strstr(reason, "need help") ? "help_button" : (cv_failed ? "checkin_failed" : "no_answer");
  int sent = cvSendAlert(why);
  if (sent < 0) { noteOkTap(); return; }               // I'M OK while sending: loop() resumes
  if (sent == 0) {                                     // not sent: retry from the countdown in CV_ALERT_RETRY_MS
    help_sent = false;
    alarm_start_ms = millis() - CHECKIN_MS + CV_ALERT_RETRY_MS;
    uiHelpStatus("Not sent yet. Trying again", C_T_RED);
    Out.println("# voice: the caregiver was NOT notified yet: retrying");
    return;
  }
  uiHelpStatus("Caregiver notified", C_T_GREEN);
#else
  uiHelpStatus("Sent to your caregiver", C_T_GREEN);   // the laptop bridge sends the Telegram alert
#endif
}

// ---------------- latest-ui: Quick Help actions (no fall) ----------------
// Both block the loop while the voice server answers (up to ~45 s on a cold start), as the fall check-in does;
// sampling restarts afterwards. I'm OK / BOOT / End call cancels the wait.
void uiSendHelp() {
  uiShowHelp();
#if HAS_CLOUD_VOICE
  Out.println("# ui: Send help alert -> /alert help_button");
  cv_manual = true;
  int r = cvSendAlert("help_button");
  cv_manual = false;
  if (r < 0) { resumeSampling(); drawHome(); return; }
  if (r > 0) uiHelpStatus("Caregiver notified", C_T_GREEN);
  else       uiHelpStatus("Not sent. Check the Wi-Fi.", C_T_RED);
#else
  sendEventToApp("help", 0.0f, "help");
  uiHelpStatus("Sent to your caregiver", C_T_GREEN);
#endif
  resumeSampling();
}

// ---------------- calibration button: 6 still positions -> per-axis offset and gain ----------------
// Hold BOOT 3 s (no fall alert showing) or send 'c'. Each position: hold the watch still ~3 s; it beeps when it
// has it. Face up / down and the 4 edges down point each axis up and down once, so for every axis the highest and
// lowest readings are +1 g and -1 g: offset = (high + low) / 2, gain = 2 / (high - low). Saved in flash.
// Send 'x' to forget it (back to watch_setup.h's defaults).
const char* CAL_POS[6] = {"FACE UP", "FACE DOWN", "LEFT EDGE DOWN", "RIGHT EDGE DOWN", "TOP EDGE DOWN", "BOTTOM EDGE DOWN"};
const float CAL_STILL_G = 0.015f;          // per-axis spread (g) over 3 s that counts as still (GGIR uses 13 mg)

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
  gyro_sign = prefs.getChar("gsign", 0);              // 0 if never measured (e.g. calibrated by an older sketch)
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

void clearCalibration() {
  prefs.begin("sgcal", false);
  prefs.clear();
  prefs.end();
  for (int i = 0; i < 3; i++) { cal_off[i] = ACC_OFFSET_G[i]; cal_gain[i] = ACC_GAIN[i]; }
  cal_done = false;
  cal_worst = 0;
#if FALL_V2_SHADOW
  gyro_sign = 0;
#endif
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
// ---- gyro sign (fall_v2.h fv2_gs_*): readings go into the model's axes; only directions matter here ----
static const float GS_ZERO[3] = {0, 0, 0}, GS_ONE[3] = {1, 1, 1};

void gsFeed(const int16_t v[7]) {
  if (!gs_tr.active) return;
  uint32_t now = micros();
  float dt = (now - gs_last_us) / 1e6f;
  gs_last_us = now;
  if (dt > 0.1f) dt = 0.1f;                            // a long stall: the turn in it is lost (that turn won't vote)
  float raw_g[3]   = {v[0] / ACC_LSB_PER_G, v[1] / ACC_LSB_PER_G, v[2] / ACC_LSB_PER_G};
  float raw_dps[3] = {v[4] / GYRO_LSB_PER_DPS - gyro_bias[0], v[5] / GYRO_LSB_PER_DPS - gyro_bias[1],
                      v[6] / GYRO_LSB_PER_DPS - gyro_bias[2]};
  float acc[3], gyro[3];
  to_model_frame(raw_g, raw_dps, GS_ZERO, GS_ONE, acc, gyro);
  fv2_gs_step(&gs_tr, gyro, dt);
}

void gsPoll() {                                        // during prompts and beeps: read the sensor ourselves
  if (!gs_tr.active || micros() - gs_last_us < 15000) return;
  int16_t v[7];
  if (readSample(v)) gsFeed(v);
}

// A still position (mean raw accel) -> "up" in the model's axes. At each new position: score the turn that led
// here (vote), then start following from here.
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

// Wait until the watch has been still for 3 s, then return the mean raw accel (g, before calibration).
// false = timed out or BOOT pressed (cancel).
bool captureStill(float mean[3], uint32_t timeout_ms) {
  const int N = 150;                                   // 3 s at 50 Hz
  static float buf[N][3];
  int n = 0, pos = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < timeout_ms) {
    if (digitalRead(BTN_BOOT_PIN) == LOW) return false;
    delay(PERIOD_US / 1000);
    int16_t v[7];
    if (!readSample(v)) { n = 0; continue; }
#if FALL_V2_SHADOW
    gsFeed(v);                                         // calibration: follow the turn into this position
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

void resumeSampling() {                                // after any pause in sampling
#if FALL_ALARM_C3
  fc3Clear();                                          // its slice would span the pause
#endif
#if FALL_V2_SHADOW
  v2_pending = false;
  if (v1_alarm_waiting) {                              // forest alarm waiting for V2 (FALL_ALARM_V2 0): never lose it
    v1_alarm_waiting = false;
    raiseFallAlarm(pend_score, pend_peak, v1_wait_turn, pend_min_g);
  }
#endif
  ring_filled = 0; seq = 0; imu_ok_seq = 0; since_result = 0; act_n = 0; pending = false;
  last_har = -1;
  cur_har = -1;
  next_time = micros() + PERIOD_US;
}

void restartWindows() {                                // ... and back to the clock (after calibration)
  resumeSampling();
  if (!alarm_active) drawHome();
}

void calibrationFailed(const char* why) {
#if FALL_V2_SHADOW
  gs_tr.active = 0;
#endif
  Out.printf("# CALIBRATION FAILED: %s. Nothing changed (still using the %s calibration).\n", why, cal_done ? "saved" : "default");
  drawCalScreen("CALIBRATION", "FAILED", why, 0xF800);
  playToneI2S(330.0f, 300);
  while (digitalRead(BTN_BOOT_PIN) == LOW) delay(10);  // if BOOT cancelled it, let go first so the voice plays
  if (CAL_VOICE) PLAY_PROMPT(VP_FAILED); else delay(2500);
  restartWindows();
}

void runCalibration() {
  Out.println("# CALIBRATION: hold the watch still in 6 positions (about 3 s each). Fall detection pauses meanwhile.");
  while (digitalRead(BTN_BOOT_PIN) == LOW) delay(10);  // let go of the button first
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
      // the instruction plays BEFORE measuring: the speaker shakes the watch a little. The 3 s still window
      // starts afresh in captureStill, so moving the watch into place while it talks doesn't matter.
      if (CAL_VOICE) { if (!playPrompt(VP_POS[p], VP_POS_LEN[p])) { calibrationFailed("cancelled"); return; } }
      else playToneI2S(660.0f, 80);
      if (!captureStill(m[p], 30000)) { calibrationFailed("cancelled or never still"); return; }
      bool same = false;                               // each position must point a new way (> 45 deg from the others)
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
  // Only 2 of the 5 turns above can vote (the other 3 are 180-degree flips, which look the same either way), so one
  // more 90-degree turn: back to FACE UP. It only measures the gyro sign; it doesn't change the calibration.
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
  float worst = 0;                                     // how close to 1 g each position is now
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
// Big history buffers go to PSRAM (8 MB on this watch) when it's there, else to the normal heap.
static void* bigAlloc(size_t bytes) {
  void* p = psramFound() ? ps_malloc(bytes) : nullptr;
  if (!p) p = malloc(bytes);
  if (!p) { Serial.printf("# FATAL: out of memory for %u bytes\n", (unsigned)bytes); for (;;) delay(1000); }
  memset(p, 0, bytes);
  return p;
}

void allocBuffers() {
#if FALL_V2_SHADOW
  gxh = (float*)bigAlloc(VEC_RING * sizeof(float));
  gyh = (float*)bigAlloc(VEC_RING * sizeof(float));
  gzh = (float*)bigAlloc(VEC_RING * sizeof(float));
#endif
#if FALL_ALARM_C3
  c3_acc = (float (*)[3])bigAlloc(FC3_LEN * 3 * sizeof(float));
  c3_gyr = (float (*)[3])bigAlloc(FC3_LEN * 3 * sizeof(float));
#endif
}

void setup() {
  allocBuffers();                       // before anything samples (gyro history, C3 slice)
  Serial.begin(115200);                 // baud is ignored over native USB, but keep it standard
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);             // on battery (no USB host) never wait for USB: lines just go to Wi-Fi
#endif
  delay(1500);                          // give the PC time to open the USB serial port

  pinMode(BTN_BOOT_PIN, INPUT_PULLUP);  // top side button (GPIO 0, active LOW)
  pinMode(IMU_INT_PIN, INPUT);          // QMI8658 interrupt pin (GPIO 21)

  Wire.begin(SDA_PIN, SCL_PIN);         // SDA (GPIO 15) first, then SCL (GPIO 14)
  Wire.setClock(I2C_HZ);

  // Power on display/touch rails via AXP2101 PMIC & reset FT3168 touch controller
  initPMIC();
  initTouch();

#if HAS_ARDUINO_GFX
  if (gfx->begin()) {
    uiLoadSettings();                   // latest-ui: brightness and language from flash
    drawHome();
  }
#else
  Out.println("# note: install 'GFX Library for Arduino' in Library Manager to enable the 2.06\" AMOLED screen UI");
#endif

  scanI2C();                            // which chips answer (a mic on another chip would show here)
  loadVolume();                         // the speaker volume last set with '+' / '-'
  initAudio();
  Out.printf("# speaker volume %d/100 ('+' / '-' to change)\n", speaker_volume);
  playToneI2S(523.25f, 100);            // short boot chime, like the USB prototype
  playToneI2S(659.25f, 140);

  // Wi-Fi: the laptop bridge connects to us on TCP_PORT
  // Wi-Fi: saved networks only (set up on the watch: Settings > Wi-Fi), no wifi_config.h any more
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                 // no modem sleep: audio chunks arrive without stalls
  wifiRadioTune();
  WiFi.setAutoReconnect(false);         // wifiAutoTick picks the strongest saved network instead
  wifiBootConnect();
  if (MDNS.begin("espwatch")) MDNS.addService("silverguard", "tcp", TCP_PORT);
  server.begin();
  server.setNoDelay(true);
  Out.printf("# laptop link: TCP port %u (espwatch.local)\n", TCP_PORT);
#if HAS_CLOUD
  sgstream::begin();                    // CLOUD: network task on core 0; uses the Wi-Fi started above
#if HAS_CLOUD_VOICE
  cvWorkerStart();                      // helper task for the voice server's HTTPS connect (keeps the screen alive)
#endif
  Out.printf("# cloud: streaming to %s as %s (30 s activity level changes, falls, heartbeat every %lu s)\n",
             STREAM_URL, STREAM_DEVICE_ID, (unsigned long)(STREAM_HEARTBEAT_MS / 1000));
#elif CLOUD_STREAM
  Out.println("# cloud: OFF (no stream_config.h: copy stream_config.example.h and fill in the URL + device key)");
#else
  Out.println("# cloud: OFF (CLOUD_STREAM 0)");
#endif
  initClock();                          // time from the clock chip now, from Wi-Fi when it connects

  uint8_t who = readReg(REG_WHO_AM_I);
  if (who != VAL_WHO_AM_I) {
    IMU_ADDR = 0x6A;                    // Check alternate QMI8658 address
    if (readReg(REG_WHO_AM_I) == VAL_WHO_AM_I) {
      who = VAL_WHO_AM_I;
    } else {
      IMU_ADDR = 0x6B;
    }
  }
  Out.printf("# QMI8658 I2C addr: 0x%02X, WHO_AM_I: 0x%02X, Battery: %d%%\n",
                IMU_ADDR, who, readBatteryPercent());
  if (who != VAL_WHO_AM_I) Out.println("# WARNING: WHO_AM_I is not 0x05 (check QMI8658 connection / power), continuing");

  configureImu();
  delay(100);                           // let the gyro and accel settle after enabling

  // read back to prove the settings stuck
  checkReg("CTRL1", REG_CTRL1, VAL_CTRL1);
  checkReg("CTRL2", REG_CTRL2, VAL_CTRL2);
  checkReg("CTRL3", REG_CTRL3, VAL_CTRL3);
  checkReg("CTRL5", REG_CTRL5, VAL_CTRL5);
  checkReg("CTRL7", REG_CTRL7, VAL_CTRL7);

  Out.println("# calibrating gyro: keep the watch STILL for 2 s...");
  calibrateGyro();
#if SELF_TEST
  selfTest();
#endif

  sg_hmm_reset(&hmm_state);
#if ACTIVITY_MODEL
  // core 0, low priority: the 50 Hz sampling (loop, core 1) never waits for the 30 s activity model
  if (xTaskCreatePinnedToCore(activityTask, "activity", 8192, nullptr, 1, &act_task, 0) != pdPASS) {
    act_task = nullptr;
    Out.println("# WARNING: could not start the activity model task; activity levels are off");
  }
#endif
  loadCalibration();
  if (!cal_done)
    Out.println("# WARNING: not calibrated yet. Hold BOOT for 3 s (or send 'c') and follow the screen: 6 still positions,"
                " about a minute. Calibration moves |a| and so the 2.5 g fall trigger.");
  else
    Out.printf("# calibration loaded from flash (worst |a| error %.3f g when measured)\n", cal_worst);
  if (!AXES_DONE)
    Out.println("# WARNING: the activity model's axes are placeholders (watch_setup.h). Fall and still/moving run;"
                " the 30 s activity levels are NOT trustworthy until Stage 7 (still-moving-DL) is done for this watch.");
  drawHome();                           // calibration and models are loaded: draw everything fresh

  printHeader();
  next_time   = micros() + PERIOD_US;
  last_status = micros();
}

// ---------------- loop ----------------
void screenTick() {
  bool keep = alarm_active || ui_screen == SCR_WIFI_QR || ui_screen == SCR_WIFI_SCAN;
  if (keep) { screenWake(); return; }
  uint32_t idle = millis() - scr_active;
  if (scr_state == 0 && idle >= SCR_DIM_MS) {
    scr_state = 1;
    ((Arduino_CO5300*)gfx)->setBrightness((uint8_t)max(ui_bright * 255 / 100 / 4, 10));
  }
  if (scr_state == 1 && idle >= SCR_OFF_MS) {
    scr_state = 2;
    ((Arduino_CO5300*)gfx)->setBrightness(0);
    gfx->displayOff();
  }
}

void loop() {
  uiAnimTick();
  // 1. laptop link: accept a (new) TCP connection; the newest one wins
  if (server.hasClient()) {
    WiFiClient c = server.accept();
    if (client && client.connected()) client.stop();
    client = c;
    client.setNoDelay(true);
    Serial.printf("# laptop connected over Wi-Fi from %s\n", client.remoteIP().toString().c_str());
    printHeader();
  }

  // 2. commands from the laptop (Wi-Fi) or USB, same as the USB prototype:
  //   'h' header, 'r' resume after a fall alert, 'P' play audio chunk, 'L' record mic chunk,
  //   'b' speaker test, 'm' mic test
  Stream* sources[2] = {&Serial, (client && client.connected()) ? (Stream*)&client : nullptr};
  for (Stream* src : sources) {
    while (src && src->available()) {
      char c = src->read();
      if (c == 'h') printHeader();
      else if (c == 'P' || c == 'L') {
#if HAS_CLOUD_VOICE
        if (alarm_active) user_ok_cancel = true;      // CLOUD VOICE: the watch runs this check-in, refuse the laptop's audio
#endif
        if (c == 'P') handlePlay(*src); else handleListen(*src);
        next_time = micros() + PERIOD_US;
      }
      else if (c == 'b') { Out.println("# speaker test: playing the alert tone"); playFallAlertTone(); next_time = micros() + PERIOD_US; }
      else if (c == 'm') { testMicLevel(); next_time = micros() + PERIOD_US; }
      else if (c == 'r' || c == 'R') {                 // the laptop's check-in is over
        user_ok_cancel = false;
        if (alarm_active) resumeFromAlarm("laptop 'r'", false);
      }
      else if (c == 'Q') src->write(user_ok_cancel ? REPLY_CANCELLED : REPLY_STILL_ON);   // "did they tap I'M OK?"
      else if (c == '+' || c == '=') { changeVolume(+5); playToneI2S(880.0f, 150); next_time = micros() + PERIOD_US; }
      else if (c == '-' || c == '_') { changeVolume(-5); playToneI2S(880.0f, 150); next_time = micros() + PERIOD_US; }
      else if (c == 'i') scanI2C();
      else if (c == 'c' && !alarm_active) { runCalibration(); return; }
      else if (c == 'x' && !alarm_active) {
        clearCalibration();
        Out.println("# calibration cleared: back to watch_setup.h's defaults (no offset, gain 1)");
        printHeader();
      }
    }
  }

  // I'M OK was tapped inside a play / record request: its reply has gone, now end the alert
  if (ok_tap_in_audio) {
    ok_tap_in_audio = false;
    if (alarm_active) { resumeFromAlarm("I'M OK during the voice check-in", true); return; }
  }

  if (ntp_synced) { ntp_synced = false; systemToRtc(); }   // fresh Wi-Fi time: keep it in the clock chip

  reportActivity();                                // a 30 s activity result from core 0, if there is a new one

  // calibration button: hold BOOT for 3 s while no fall alert is showing (during an alert BOOT means "I'M OK")
  if (!alarm_active) {
    static uint32_t boot_down_ms = 0;
    if (digitalRead(BTN_BOOT_PIN) == LOW) {
      screenWake();                                  // a press wakes the screen; holding 3 s still calibrates
      if (boot_down_ms == 0) boot_down_ms = millis() | 1;
      else if (millis() - boot_down_ms >= CAL_HOLD_MS) { boot_down_ms = 0; runCalibration(); return; }
    } else {
      boot_down_ms = 0;
    }
  }

  static uint32_t last_ip_print = 0;
  if (!(client && client.connected()) && WiFi.status() == WL_CONNECTED && millis() - last_ip_print > 10000) {
    last_ip_print = millis();
    Serial.printf("# waiting for laptop: python -m basestation.voice.watch_bridge --host %s\n",
                  WiFi.localIP().toString().c_str());
  }

  // 2. Fall Check-In Mode: check BOOT button, touchscreen ("I'M OK" vs "NEED HELP"), and 30 s countdown
  if (alarm_active) {
#if HAS_CLOUD_VOICE
    if (cv_pending) { cv_pending = false; runCloudCheckIn(); return; }   // CLOUD VOICE: blocks until it's over
#endif
    // Physical BOOT button on watch side cancels alert ("I'M OK")
    if (digitalRead(BTN_BOOT_PIN) == LOW) {
      delay(50);
      while (digitalRead(BTN_BOOT_PIN) == LOW) delay(10);
      resumeFromAlarm("watch BOOT button", true);
      return;
    }

    // Touchscreen: I'm OK / Call for help (fall screen), Return home (Help requested screen)
    int id = uiAlarmPress();
    if (id == B_OK) { resumeFromAlarm("touchscreen: i'm ok", true); return; }
    if (id == B_HOME) { resumeFromAlarm("touchscreen: return home", true); return; }
    if (id == B_HELP && !help_sent) escalateHelp("touchscreen: need help");

    // Repeat serial alert & update countdown every 1 s; auto-escalate if no response after 30 s
    if (millis() - last_alert_ms >= 1000) {
      last_alert_ms = millis();
      Out.println(ALERT_TEXT);
      uint32_t elapsed = millis() - alarm_start_ms;
      if (!help_sent) {
        if (elapsed >= CHECKIN_MS) {
          escalateHelp("30s check-in timeout (no reply)");
        } else {
          int secs_left = (CHECKIN_MS - elapsed + 999) / 1000;
          char t[96];
          if (ui_screen == SCR_HELP) {                 // an alert that didn't go out is retried
            snprintf(t, sizeof(t), uiTr("Not sent yet. Trying again in %d s"), secs_left);
            uiHelpStatus(t, C_T_RED);
          } else {
            uiFallCountdown(secs_left);
          }
        }
      }
    }
    return;
  }

  uint32_t now = micros();
  if ((int32_t)(now - next_time) < 0) return;   // not time yet (signed difference survives micros() wrap-around)

  // more than one period late -> those slots are lost: count them and skip ahead
  uint32_t late = now - next_time;
  if (late >= PERIOD_US) {
    uint32_t missed = late / PERIOD_US;
    dropped      += missed;
    sample_index += missed;
    next_time    += missed * PERIOD_US;
    ring_filled   = 0;                           // the window now has a hole: start filling it again
    act_n         = 0;                           // the 30 s activity window too
    confirmPending(false);                       // a check in progress can't finish: alarm to be safe
#if FALL_V2_SHADOW
    fv2Confirm(false);
#endif
#if FALL_ALARM_C3
    fc3Confirm(false);
#endif
    seq           = 0;
    imu_ok_seq    = 0;
  }
  next_time += PERIOD_US;                        // schedule the next sample from the plan, not from 'now' (no drift)

  if (millis() - imu_check_ms >= IMU_CHECK_MS) {
    imu_check_ms = millis();
    if (checkImu()) {
      imu_ok_seq = seq;
    } else {
      // A spike newer than the last good check may be the broken sensor, not the wearer: drop that candidate. An older
      // spike was real: it keeps the data-gap rule (alarm to be safe).
#if FALL_ALARM_C3
      for (int s = 0; s < 2; s++)
        if (c3c[s].active && c3c[s].impact >= imu_ok_seq) {
          c3c[s].active = false;
          Out.printf("# C3 DROPPED,%lu,%.3f (sensor settings were wrong)\n", (unsigned long)c3c[s].index, c3c[s].score);
        }
#endif
#if FALL_V2_SHADOW
      if (v2_pending && v2_impact >= imu_ok_seq) v2_pending = false;
#endif
      if (pending && pend_impact >= imu_ok_seq) pending = false;
      confirmPending(false);
#if FALL_V2_SHADOW
      fv2Confirm(false);
#endif
#if FALL_ALARM_C3
      fc3Confirm(false);
#endif
      ring_filled = 0; act_n = 0; seq = 0; imu_ok_seq = 0;       // the windows hold untrusted samples: start again
      sample_index++;                                            // leave a gap, as for a failed read
      return;
    }
  }

  int16_t v[7];
  if (!readSampleRetry(v)) {
    read_errors++; sample_index++;               // leave a gap so Python can see it
    ring_filled = 0;
    act_n = 0;
    confirmPending(false);
#if FALL_V2_SHADOW
    fv2Confirm(false);
#endif
#if FALL_ALARM_C3
    fc3Confirm(false);
#endif
    seq = 0;
    imu_ok_seq = 0;
    return;
  }

#if RAW_STREAM
  Out.printf("%lu,%lu,%d,%d,%d,%d,%d,%d\n",
                sample_index, now, v[0], v[1], v[2], v[4], v[5], v[6]);
#endif
  sample_index++;
  sent++;

  // convert to real units (g, deg/s; gyro bias removed), then calibrate and turn into the model's axes
  // (watch_setup.h). Every model below sees the same calibrated accel.
  float raw_g[3]   = {v[0] / ACC_LSB_PER_G, v[1] / ACC_LSB_PER_G, v[2] / ACC_LSB_PER_G};
  float raw_dps[3] = {v[4] / GYRO_LSB_PER_DPS - gyro_bias[0], v[5] / GYRO_LSB_PER_DPS - gyro_bias[1],
                      v[6] / GYRO_LSB_PER_DPS - gyro_bias[2]};
  float acc[3], gyro[3];
  to_model_frame(raw_g, raw_dps, cal_off, cal_gain, acc, gyro);   // gyro: read by the V2 shadow pipeline only
  float ax = acc[0], ay = acc[1], az = acc[2];
  am_ring[ring_pos] = sqrtf(ax * ax + ay * ay + az * az);
  ring_pos = (ring_pos + 1) % HAR_WIN;
  if (ring_filled < HAR_WIN) ring_filled++;
  vx[seq % VEC_RING] = ax; vy[seq % VEC_RING] = ay; vz[seq % VEC_RING] = az;   // x/y/z history for stage 3
  amh[seq % VEC_RING] = am_ring[(ring_pos + HAR_WIN - 1) % HAR_WIN];              // the magnitude just computed
#if FALL_V2_SHADOW
  gxh[seq % VEC_RING] = gyro[0]; gyh[seq % VEC_RING] = gyro[1]; gzh[seq % VEC_RING] = gyro[2];
#endif
  seq++;
  since_result++;
  addActivitySample(acc);                          // every 30 s this wakes the activity model on core 0

  if (ring_filled == HAR_WIN && since_result >= RESULT_EVERY) {
    since_result = 0;
    runModels();
  }
  confirmPending(true);                          // is a possible fall waiting for its after-spike data?
#if FALL_V2_SHADOW
  fv2Confirm(true);                              // ... and the V2 pipeline's candidate (3.0 s after)
#endif
#if FALL_ALARM_C3
  fc3Confirm(true);                              // ... and C3's candidates (5 s and 8 s after); may raise the alarm
#endif

  if (now - last_status >= STATUS_US) {
    last_status = now;
    Out.printf("# status: sent=%lu dropped=%lu read_errors=%lu falls=%lu max_model_us=%lu activity_windows=%lu activity_skipped=%lu activity_max_ms=%.1f batt=%d%%\n",
                  sent, dropped, read_errors, falls, max_model_us, act_windows, act_skipped, act_max_us / 1000.0f,
                  readBatteryPercent());
    Out.printf("# status_imu: repairs=%lu retries=%lu bad_data=%lu accel_g=%.2f\n", (unsigned long)imu_repairs,
               (unsigned long)imu_retries, (unsigned long)imu_bad_data, am_ring[(ring_pos + HAR_WIN - 1) % HAR_WIN]);
#if FALL_V2_SHADOW
    Out.printf("# status_v2: candidates=%lu falls=%lu not_falls=%lu gyro_sign=%d alarms_from=%s forest_falls=%lu\n",
               (unsigned long)n_v2_cand, (unsigned long)n_v2_fall, (unsigned long)n_v2_no, gyro_sign,
               FALL_ALARM_C3 ? "c3" : FALL_ALARM_V2 ? "v2" : "forest",
               (unsigned long)(FOREST_RAISES_ALARMS ? falls : n_forest_fall));
#endif
#if FALL_ALARM_C3
    Out.printf("# status_c3: candidates=%lu falls_5s=%lu falls_8s=%lu recovered=%lu not_falls=%lu gaps=%lu slots_full=%lu\n",
               (unsigned long)n_c3_cand, (unsigned long)n_c3_t1, (unsigned long)n_c3_t2, (unsigned long)n_c3_recov,
               (unsigned long)n_c3_none, (unsigned long)n_c3_gap, (unsigned long)n_c3_full);
#endif
#if HAS_CLOUD
    if (WiFi.status() == WL_CONNECTED) {
      int8_t txq = 0;
      esp_wifi_get_max_tx_power(&txq);                 // quarter-dBm units
      Out.printf("# cloud: posted=%lu failed=%lu dropped=%lu waiting=%u wifi=up rssi=%d dBm ch=%d tx=%.1f dBm\n",
                 (unsigned long)sgstream::sent_ok, (unsigned long)sgstream::send_fail,
                 (unsigned long)sgstream::dropped, (unsigned)uxQueueMessagesWaiting(sgstream::q),
                 (int)WiFi.RSSI(), (int)WiFi.channel(), txq / 4.0f);
    } else {
      Out.printf("# cloud: posted=%lu failed=%lu dropped=%lu waiting=%u wifi=down\n",
                 (unsigned long)sgstream::sent_ok, (unsigned long)sgstream::send_fail,
                 (unsigned long)sgstream::dropped, (unsigned)uxQueueMessagesWaiting(sgstream::q));
    }
#endif
  }
  screenTick();                                    // battery: dim, then switch off, the screen when left alone
  homeTick();                                      // right after a sample: the most time before the next one
  uiNavTick();                                     // latest-ui: taps and swipes on the menus
  wifiSetupTick();                                 // latest-ui: Wi-Fi scan, setup hotspot and sign-in page
  wifiAutoTick();                                  // latest-ui: join the strongest saved network when not connected
}
