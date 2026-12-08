// SilverGuard "esp32W-models-upgraded": Esp32Watch_NewModel 0.9 + the upgraded fall pipeline running in SHADOW MODE.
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
// Wi-Fi: copy wifi_config.example.h to wifi_config.h and put in your hotspot (2.4 GHz). git-ignored.
// Cloud: copy stream_config.example.h to stream_config.h and put in the ingest URL + device key. git-ignored.
//        Without it the sketch still builds; it just doesn't stream (the boot log says so).

#include <Wire.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ESP_I2S.h>
#include <Preferences.h>    // the calibration is kept in flash (NVS) across reboots
#include <time.h>
#include <sys/time.h>
#include <esp_sntp.h>       // Wi-Fi time (NTP)

#include "fall_features.h"
#include "fall_model.h"     // fall forest + FALL_TRIGGER_G, FALL_PROBA_THRESHOLD, FALL_WIN
#include "har_model.h"      // still / moving forest
#include "watch_setup.h"    // calibration + the activity model's axes (placeholders until measured)
#include "sg_xgb.h"         // activity model: features + XGBoost + live HMM (includes sg_xgb_model.h)
#include "voice_prompts.h"  // spoken calibration instructions (generated by make_voice_prompts.py), in flash

#if __has_include("wifi_config.h")
  #include "wifi_config.h"
#else
  #error "Copy wifi_config.example.h to wifi_config.h and put in your hotspot name and password."
#endif

// CLOUD: Wi-Fi -> Cloud Run ingest -> Firestore. 1 = on when stream_config.h exists, 0 = off.
#define CLOUD_STREAM  1
#if CLOUD_STREAM && __has_include("stream_config.h")
  #define HAS_CLOUD 1
  #define STREAM_SKETCH_WIFI                                     // share this sketch's Wi-Fi (wifi_config.h)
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
#define FALL_V2_SHADOW 1    // 1 = run the upgraded fall pipeline (fall_v2.h) alongside today's and print its verdict
                            //     ("V2 ..."); today's pipeline still raises the alarms. 0 = today's pipeline only.

#if SELF_TEST
  #include "test_vectors.h"
  #include "sg_xgb_test_vectors.h"
#endif
#if FALL_V2_SHADOW
  #include "fall_v2_test_vectors.h"   // includes fall_v2.h and fall_v2_model.h (the vectors also serve the self-test)
#endif

// A plain #include, not behind __has_include: the Arduino tools only add a library to the build when they see its
// #include, and __has_include is false until it's added, so the old guard compiled the screen out every time.
// If this line fails, install "GFX Library for Arduino" (by moononournation), or set ENABLE_SCREEN 0.
#if ENABLE_SCREEN
  #include <Arduino_GFX_Library.h>
  #define HAS_ARDUINO_GFX 1
#else
  #define HAS_ARDUINO_GFX 0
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
const uint8_t  ES7210_MIC_GAIN = 10;      // the real mic gain (ES7210 PGA): 0..14 = 0..37.5 dB in 3 dB steps, 10 = 30 dB
                                          // (Espressif's default). Raise to 11-14 if recordings are too quiet.
const int16_t  TONE_AMP     = 8000;       // alert / test tone amplitude (0..32767); was 10000

I2SClass i2s;
bool     audio_ok = false;

// ---------------- smartwatch hardware pinout ----------------
// From Waveshare ESP32-S3-Touch-AMOLED-2.06 Pin Definition diagram:
//   Shared I2C (QMI8658, FT3168, AXP2101, PCF85063, ES8311): SDA = GPIO 15, SCL = GPIO 14
//   CO5300 Display QSPI: CS = 12, SCK = 11, SIO0 = 4, SIO1 = 5, SIO2 = 6, SIO3 = 7, RST = 8, TE = 13
//   FT3168 Touch: RST = 9, INT = 38, I2C addr = 0x38
//   AXP2101 PMIC: I2C addr = 0x34 (controls DSI_PWR_EN & battery fuel gauge)
//   QMI8658 IMU: INT = 21, I2C addr = 0x6B
//   Buttons: BOOT = GPIO 0 (active LOW), PWR = GPIO 10
const char*    FW_VERSION    = "esp32W-models-upgraded 1.2 (NewModel 0.9 + upgraded fall pipeline P4+score in shadow mode, streams 30 s levels, cloud voice check-in)";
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
const int      VEC_RING  = 256;                  // 5.1 s of accel x/y/z history (enough for before + after)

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
// ---- upgraded pipeline (fall_v2.h), shadow mode ----
float    gxh[VEC_RING], gyh[VEC_RING], gzh[VEC_RING];  // gyro history (deg/s, model axes, bias removed)
bool     v2_pending    = false;      // a V2 candidate waiting for 3.0 s of after-spike data
uint32_t v2_impact     = 0;          // seq of its spike
uint32_t v2_index      = 0;          // sample_index of its spike
float    v2_score      = 0;          // its stage 2 score
uint32_t v2_lockout    = 0;          // sample_index before which no new V2 candidate (5 s, like today's)
uint32_t n_v2_cand     = 0, n_v2_fall = 0, n_v2_no = 0;
bool     v1_alarm_waiting = false;   // today's pipeline confirmed this spike: alarm once V2 has its verdict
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
void raiseFallAlarm(float turn);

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

// During a fall alert: is I'M OK being pressed right now (top half of the screen, or BOOT)? Used inside the play /
// record requests, which can keep the loop busy for seconds while the laptop's check-in talks and listens.
bool okPressedNow() {
  if (!alarm_active) return false;
  if (digitalRead(BTN_BOOT_PIN) == LOW) return true;
  uint16_t tx, ty;
  return readTouch(tx, ty) && ty < (LCD_HEIGHT / 2);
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
      mono[i] = i < frames ? (stereo[2 * i] != 0 ? stereo[2 * i] : stereo[2 * i + 1]) : 0;   // mic is on one slot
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

// ---------------- CO5300 AMOLED screen: home screen ----------------
// 410 x 502. Drawn in pieces, each only when it changes, and at most one piece per loop pass, so drawing never
// holds up the 50 Hz sampling for long (a full-screen fill takes ~40 ms = 2 missed samples; one clock digit ~2 ms).
//   status row : link dot (green = laptop connected, so the voice check-in works; yellow = Wi-Fi only) | battery
//   clock      : HH:MM, big            date: "Fri 4 Dec"
//   card       : Still / Moving + the 30 s level; for 4 s after I'M OK: "OK, glad you're fine"
const uint16_t C_BLACK = 0x0000, C_WHITE = 0xFFFF, C_GREY = 0x8410, C_LIGHT = 0xC618, C_DIM = 0x4208,
               C_GREEN = 0x07E0, C_YELLOW = 0xFFE0, C_RED = 0xF800, C_CYAN = 0x07FF,
               C_TEAL = 0x03EF, C_CARD = 0x2104, C_OKGREEN = 0x05E0;
const int      CLOCK_SIZE = 12, CLOCK_Y = 92;      // text size 12: each character is 72 x 96 px
char     home_clock[6] = "";                        // what is on the screen now ("" = not drawn)
char     home_date[24] = "";
int      home_batt = -2, home_link = -1, home_har = -2, home_level = -2;
bool     home_chg = false, home_banner = false, home_card = false;
int      cur_har = -1;                              // latest still / moving answer (runModels)
uint32_t ok_banner_until = 0;                       // millis() until "OK, glad you're fine" covers the card

int textW(const char* s, int size) { return (int)strlen(s) * 6 * size; }

void printCentered(const char* s, int y, int size, uint16_t fg) {
#if HAS_ARDUINO_GFX
  gfx->setTextSize(size);
  gfx->setTextColor(fg);
  gfx->setCursor((LCD_WIDTH - textW(s, size)) / 2, y);
  gfx->print(s);
#endif
}

void drawClockText(const char* hhmm) {               // redraw only the characters that changed
#if HAS_ARDUINO_GFX
  int x0 = (LCD_WIDTH - textW("00:00", CLOCK_SIZE)) / 2;
  gfx->setTextSize(CLOCK_SIZE);
  gfx->setTextColor(C_WHITE, C_BLACK);               // with a background colour each glyph clears its own cell
  for (int i = 0; i < 5; i++) {
    if (home_clock[0] && home_clock[i] == hhmm[i]) continue;
    gfx->setCursor(x0 + i * 6 * CLOCK_SIZE, CLOCK_Y);
    gfx->print(hhmm[i]);
  }
#endif
  strcpy(home_clock, hhmm);
}

void drawDate(const char* d, bool valid) {
#if HAS_ARDUINO_GFX
  gfx->fillRect(0, 200, LCD_WIDTH, 36, C_BLACK);
  printCentered(d, valid ? 205 : 210, valid ? 3 : 2, valid ? C_LIGHT : C_GREY);
#endif
  strncpy(home_date, d, sizeof(home_date) - 1);
}

void drawLink(int link) {                            // 0 offline, 1 Wi-Fi only, 2 laptop connected
#if HAS_ARDUINO_GFX
  gfx->fillRect(0, 14, 215, 40, C_BLACK);
  uint16_t c = link == 2 ? C_GREEN : link == 1 ? C_YELLOW : C_GREY;
  gfx->fillCircle(38, 34, 8, c);
  gfx->setTextSize(2);
  gfx->setTextColor(c);
  gfx->setCursor(54, 27);
  gfx->print(link == 2 ? "Connected" : link == 1 ? "Wi-Fi only" : "Offline");
#endif
  home_link = link;
}

void drawBattery(int pct, bool chg) {
#if HAS_ARDUINO_GFX
  const int bx = 322, by = 21, bw = 54, bh = 26;
  gfx->fillRect(215, 14, LCD_WIDTH - 215, 40, C_BLACK);
  uint16_t c = pct < 0 ? C_GREY : chg ? C_CYAN : pct <= 15 ? C_RED : pct <= 35 ? C_YELLOW : C_GREEN;
  gfx->drawRoundRect(bx, by, bw, bh, 5, C_WHITE);
  gfx->fillRect(bx + bw, by + 8, 4, bh - 16, C_WHITE);                         // the battery's nub
  if (pct > 0) gfx->fillRect(bx + 3, by + 3, (bw - 6) * pct / 100, bh - 6, c);
  char t[8];
  if (pct < 0) strcpy(t, "--%");
  else snprintf(t, sizeof(t), "%s%d%%", chg ? "+" : "", pct);
  gfx->setTextSize(2);
  gfx->setTextColor(c);
  gfx->setCursor(bx - 10 - textW(t, 2), by + 5);
  gfx->print(t);
#endif
  home_batt = pct; home_chg = chg;
}

void drawCard() {
  bool banner = millis() < ok_banner_until;
#if HAS_ARDUINO_GFX
  const int x = 30, y = 262, w = 350, h = 150;
  if (banner) {
    gfx->fillRoundRect(x, y, w, h, 24, C_OKGREEN);
    printCentered("OK", y + 22, 6, C_WHITE);
    printCentered("Glad you're fine", y + 98, 3, C_WHITE);
  } else {
    gfx->fillRoundRect(x, y, w, h, 24, cur_har == 1 ? C_TEAL : C_CARD);
    printCentered((cur_har >= 0 && cur_har <= 1) ? ACTIVITY_NAME[cur_har] : "Ready", y + 30, 5, C_WHITE);
    char lv[40];
    if (shown_label >= 0 && shown_label < SG_N_CLASSES)
      snprintf(lv, sizeof(lv), "Level (30 s): %s%s", LEVEL_NAME[shown_label], activityTrusted() ? "" : "*");
    else
      strcpy(lv, "Level (30 s): ...");
    printCentered(lv, y + 105, 2, activityTrusted() ? C_YELLOW : C_LIGHT);
  }
#endif
  home_card = true; home_banner = banner; home_har = cur_har; home_level = shown_label;
}

// Called from the loop (not during a fall alert or calibration). all = draw every piece now.
void homeTick(bool all = false) {
#if HAS_ARDUINO_GFX
  static uint32_t last_check = 0, last_batt = 0;
  if (!all && millis() - last_check < 250) return;
  last_check = millis();

  char hhmm[6], date[24];
  bool valid = clockValid();
  if (valid) {
    static const char* WD[7]  = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char* MO[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    snprintf(hhmm, sizeof(hhmm), "%02d:%02d", t.tm_hour, t.tm_min);
    snprintf(date, sizeof(date), "%s %d %s", WD[t.tm_wday], t.tm_mday, MO[t.tm_mon]);
  } else {
    strcpy(hhmm, "--:--");
    strcpy(date, "Waiting for Wi-Fi time");
  }
  if (strcmp(hhmm, home_clock) != 0) { drawClockText(hhmm); if (!all) return; }
  if (strcmp(date, home_date) != 0)  { drawDate(date, valid); if (!all) return; }

  int link = (client && client.connected()) ? 2 : (WiFi.status() == WL_CONNECTED ? 1 : 0);
  if (all || link != home_link) { drawLink(link); if (!all) return; }

  if (all || home_batt == -2 || millis() - last_batt >= 30000) {   // the fuel gauge changes slowly
    last_batt = millis();
    int pct = readBatteryPercent();
    bool chg = batteryCharging();
    if (all || pct != home_batt || chg != home_chg) { drawBattery(pct, chg); if (!all) return; }
  }

  bool banner = millis() < ok_banner_until;
  if (all || !home_card || banner != home_banner || cur_har != home_har || shown_label != home_level) drawCard();
#endif
}

void drawHome() {                                    // whole screen (boot, after an alert or calibration)
#if HAS_ARDUINO_GFX
  gfx->fillScreen(C_BLACK);                          // black background saves AMOLED battery
  home_clock[0] = 0; home_date[0] = 0; home_card = false;
  printCentered("SilverGuard", 458, 2, C_DIM);
  homeTick(true);
#endif
}

void drawFallAlertScreen(int seconds_left, bool escalated) {
#if HAS_ARDUINO_GFX
  if (escalated) {
    gfx->fillScreen(0xF800);  // Full Red
    gfx->setTextColor(0xFFFF);
    gfx->setTextSize(4);
    gfx->setCursor(45, 140);
    gfx->print("ALERT SENT!");
    gfx->setTextSize(2);
    gfx->setCursor(45, 220);
    gfx->print("Caregiver notified.");
    gfx->setCursor(35, 340);
    gfx->print("Tap green / press BOOT");
    gfx->setCursor(85, 370);
    gfx->print("when you are safe.");
    return;
  }

  // Top half (y: 0..250): Giant GREEN "I'M OK" button
  gfx->fillRect(0, 0, LCD_WIDTH, LCD_HEIGHT / 2, 0x05E0);
  gfx->setTextColor(0xFFFF);
  gfx->setTextSize(5);
  gfx->setCursor(95, 75);
  gfx->print("I'M OK");
  printCentered("Tap here if you're OK", 150, 2, 0xFFFF);
  printCentered("(stops the voice check-in)", 180, 2, 0xFFFF);

  // Bottom half (y: 251..502): Giant RED "NEED HELP" button + countdown
  gfx->fillRect(0, LCD_HEIGHT / 2, LCD_WIDTH, LCD_HEIGHT / 2, 0xF800);
  gfx->setTextColor(0xFFFF);
  gfx->setTextSize(4);
  gfx->setCursor(65, 310);
  gfx->print("NEED HELP");
  gfx->setTextSize(2);
  gfx->setCursor(45, 385);
  gfx->printf("Auto-alert in %d s...", seconds_left);
#endif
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
  for (int i = 0; i < 6; i++) {
    uint8_t lo = Wire.read();                    // QMI8658 is little-endian: low byte first
    uint8_t hi = Wire.read();
    v[idx[i]] = (int16_t)((hi << 8) | lo);
  }
  v[3] = 0;                                      // unused temperature slot
  return true;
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
  Out.printf("# models: HAR forest (still=0/moving=1, %d samples), fall = peak > %.1f g then accel-only forest score >= %.3f (%d samples, %d features)\n",
                HAR_WIN, FALL_TRIGGER_G, FALL_PROBA_THRESHOLD, FALL_WIN, FALL_N_FEATURES);
  Out.printf("# confirm: a fall candidate only alarms if the wrist turns > %.0f deg (before vs 1-2.5 s after the spike)\n",
                CONFIRM_MIN_TURN_DEG);
  Out.println("# result columns: # result,sample_index,har,peak_g,fall_score,fall   (fall_score -1 = trigger not fired; fall = candidate)");
  if (FALL_STAGE4)
    Out.printf("# confirm: also rejected if, in the 1 s before the spike, |a| stayed > %.2f g (no fall; FALL_STAGE4=1)\n", NO_DIP_ABOVE_G);
  else
    Out.println("# confirm: no 'falling motion' stage (FALL_STAGE4=0)");
  Out.printf("# lockout: %s\n", LOCKOUT_CONFIRMED_ONLY ? "released after a rejected candidate's spike leaves the window"
                                                       : "5 s from every candidate (as tested)");
  Out.println("# event lines: # EVENT FALL / # EVENT REJECTED,impact_sample_index,score,peak_g=..,turn_deg=..,min_g_before=..");
#if FALL_V2_SHADOW
  Out.printf("# V2 shadow pipeline: ON (prints only; today's pipeline raises the alarms). Stage 2 XGBoost %d nodes, "
             "score >= %.4f; confirmation XGBoost %d nodes, score >= %.4f, 3.0 s after the spike\n",
             FV2_S2_N_NODES, FV2_S2_THRESHOLD, FV2_CF_N_NODES, FV2_CF_THRESHOLD);
  Out.printf("# V2 gyro sign: %s\n", gyro_sign > 0 ? "+1 (measured at calibration)" : gyro_sign < 0 ? "-1 (measured at calibration)"
             : "NOT MEASURED - run the calibration (hold BOOT 3 s); until then V2 runs without the descent features");
  Out.println("# V2 lines: # V2 EVENT FALL|NOT,impact_sample_index,stage2_score,confirm_score,still_std_g=..,moving_frac=..,"
              "impact_dv=..,v_down_gyro=..,drop_gyro_m=..,gyro_after_dps=..,turn_deg=..,gyro_sign=..,today=..");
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
}

#if FALL_V2_SHADOW
// ---------------- V2 shadow pipeline (fall_v2.h) ----------------
uint32_t v1_last_index = 0xFFFFFFFF;   // today's last decided spike, for comparing on the V2 line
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
  v2_lockout = newest + LOCKOUT_SAMPLES;
  n_v2_cand++;
#if !RAW_STREAM
  Out.printf("             [V2 shadow] candidate: stage 2 score %.2f (needs %.2f), deciding 3.0 s after the spike...\n",
             p, FV2_S2_THRESHOLD);
#endif
}

// After every sample: 3.0 s after a V2 candidate's spike, the confirmation model decides. Prints the verdict only;
// today's pipeline raises the alarms. Releases today's alarm if it was waiting for this verdict.
void fv2Confirm(bool data_ok) {
  if (!v2_pending) return;
  if (data_ok && seq < v2_impact + FV2_POST) return;       // after-spike data not complete yet
  v2_pending = false;
  if (!data_ok) {
    Out.printf("# V2 UNDECIDED,%lu,%.3f (data gap)\n", v2_index, v2_score);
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
    Out.printf("             [V2 shadow] %s (confirmation %.3f, needs %.3f) | today's pipeline: %s\n",
               fall ? "FALL" : "not a fall", p, FV2_CF_THRESHOLD, today);
    Out.printf("             [V2 shadow] after: |a| spread %.3f g, moving %.0f%% | impact %.2f m/s | "
               "down %.2f m/s over %.2f m%s | turned %.0f deg\n",
               phys[0], 100 * phys[1], phys[2], phys[3], phys[4], gyro_sign ? "" : " (gyro sign not measured)", phys[6]);
#endif
  }
  if (v1_alarm_waiting) {                                   // today's alarm waited for this verdict: raise it now
    v1_alarm_waiting = false;
    raiseFallAlarm(v1_wait_turn);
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

#if FALL_V2_SHADOW
  // The check-in stops sampling, so if V2 is looking at the same spike, give it its last 0.5 s first.
  // The alarm itself is today's decision and always goes ahead.
  if (data_ok && v2_pending && (int32_t)(v2_index - pend_index) <= 100 && (int32_t)(pend_index - v2_index) <= 100) {
    v1_alarm_waiting = true;
    v1_wait_turn = turn;
    return;
  }
#endif
  raiseFallAlarm(turn);
}

// Today's pipeline confirmed a fall (pend_* describe it): count it, send it, and start the check-in.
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
const uint32_t CV_RECORD_S      = 7;       // seconds of mic audio per attempt (as on the C3 prototype)
const int      CV_MAX_ATTEMPTS  = 2;       // the server answers "retry" once if it heard nothing
const uint32_t CV_ALERT_RETRY_MS = 15000;  // /alert failed: try again after this long

enum { CV_NO_TAP = 0, CV_TAP_OK, CV_TAP_HELP };                       // taps (plain ints: Arduino puts prototypes above enums)
enum { CV_RES_OK, CV_RES_ALERTED, CV_RES_TAP_OK, CV_RES_TAP_HELP, CV_RES_FAILED };   // check-in results

// I'M OK (top half of the screen, or BOOT) or NEED HELP (bottom half) right now?
int cvTap() {
  if (digitalRead(BTN_BOOT_PIN) == LOW) return CV_TAP_OK;
  uint16_t tx, ty;
  if (readTouch(tx, ty)) return ty < (LCD_HEIGHT / 2) ? CV_TAP_OK : CV_TAP_HELP;
  return CV_NO_TAP;
}

// One line of status under NEED HELP, in place of the countdown, while the check-in runs.
void drawCheckinStatus(const char* msg) {
#if HAS_ARDUINO_GFX
  gfx->fillRect(0, 375, LCD_WIDTH, 40, 0xF800);
  printCentered(msg, 385, 2, 0xFFFF);
#endif
}

bool cvConnect(WiFiClientSecure& c) {
#ifdef STREAM_ROOT_CA
  c.setCACert(STREAM_ROOT_CA);
#else
  c.setInsecure();                                  // prototype: encrypted, server not verified (as the ingest stream)
#endif
  if (WiFi.status() != WL_CONNECTED) { Out.println("# voice: no Wi-Fi"); return false; }
  for (int i = 1; i <= 3; i++) {                    // a busy moment (memory, Wi-Fi) usually passes in a second
    if (c.connect(VOICE_HOST, 443)) return true;
    Out.printf("# voice: could not connect to %s (try %d of 3, free heap %u, largest block %u)\n", VOICE_HOST, i,
               (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    c.stop();
    if (i < 3) delay(1000);
  }
  return false;
}

// The watch has memory for one TLS handshake at a time (2026-12-07: the check-in's connect failed with 31 KB as
// the largest free block while the ingest stream was sending the fall). So: let the stream finish what is
// queued (the fall reaches the dashboard first), then hold it until this HTTPS work is over.
void cvHoldStream() {
#if HAS_CLOUD
  uint32_t t0 = millis();
  while (!sgstream::idle() && millis() - t0 < 6000) delay(20);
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
    if ((tap = cvTap()) != CV_NO_TAP) { writeSilenceI2S(); return false; }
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
  if (!cvConnect(c)) return false;
  c.printf("GET /prompt/%s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n", name, VOICE_HOST);
  int status; int32_t len; char r[16], nx[16];
  bool ok = cvWaitReply(c, waitMs, tap) && cvReadHeaders(c, status, len, r, nx) && status == 200;
  if (!ok && !tap) Out.printf("# voice: /prompt/%s failed (HTTP %d)\n", name, status);
  if (ok) ok = cvPlayBody(c, len, tap);
  c.stop();
  return ok;
}

// POST /checkin, streaming the mic while it records (the server gets the audio as it is spoken).
// false = connection problem or a tap (closing early tells the server to drop this check-in).
bool cvUploadMic(WiFiClientSecure& c, int attempt, int& tap) {
  uint32_t total = AUDIO_RATE * CV_RECORD_S;
  c.printf("POST /checkin?device_id=%s&attempt=%d&score=%.2f&event_id=%s HTTP/1.1\r\nHost: %s\r\n"
           "Content-Type: application/octet-stream\r\nContent-Length: %lu\r\nConnection: close\r\n\r\n",
           STREAM_DEVICE_ID, attempt, pend_score, cv_event_id, VOICE_HOST, (unsigned long)(total * sizeof(int16_t)));
  const size_t CHUNK = 128;
  int16_t stereo[CHUNK * 2], mono[CHUNK];
  if (audio_ok) for (int i = 0; i < 12; i++) i2s.readBytes((char*)stereo, sizeof(stereo));   // drop ~0.1 s of old mic data
  uint32_t left = total, chunks = 0;
  while (left > 0) {
    if (++chunks % 12 == 0 && (tap = cvTap()) != CV_NO_TAP) return false;   // every ~0.1 s
    size_t n = left > CHUNK ? CHUNK : left;
    size_t got = audio_ok ? i2s.readBytes((char*)stereo, n * 2 * sizeof(int16_t)) : 0;
    size_t frames = got / (2 * sizeof(int16_t));
    for (size_t i = 0; i < n; i++)
      mono[i] = i < frames ? (stereo[2 * i] != 0 ? stereo[2 * i] : stereo[2 * i + 1]) : 0;   // mic is on one slot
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
  drawCheckinStatus("Connecting...");
  cvHoldStream();
  int r = cloudCheckInSteps();
  cvReleaseStream();
  return r;
}

// Question -> record -> reply, up to CV_MAX_ATTEMPTS times.
int cloudCheckInSteps() {
  int tap = CV_NO_TAP;
  uint32_t t0 = millis();
  Out.printf("# voice: cloud check-in with %s (free heap %u, largest block %u)\n", VOICE_HOST,
             (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
  drawCheckinStatus("Connecting...");
  if (!cvPlayPrompt("question", CV_FIRST_WAIT_MS, tap)) return tap ? cvTapResult(tap) : CV_RES_FAILED;
  Out.printf("# voice: question played (%.1f s)\n", (millis() - t0) / 1000.0f);

  for (int attempt = 1; attempt <= CV_MAX_ATTEMPTS; attempt++) {
    WiFiClientSecure c;
    if (!cvConnect(c)) return CV_RES_FAILED;
    drawCheckinStatus("Listening... speak now");
    Out.printf("# voice: listening %lu s (attempt %d)\n", (unsigned long)CV_RECORD_S, attempt);
    if (!cvUploadMic(c, attempt, tap)) { c.stop(); return tap ? cvTapResult(tap) : CV_RES_FAILED; }

    drawCheckinStatus("Thinking...");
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
    drawCheckinStatus(strcmp(next, "retry") == 0 ? "Sorry, again please" : "");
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
  if (!cvConnect(c)) return 0;
  c.printf("POST /alert?device_id=%s&reason=%s&score=%.2f&event_id=%s HTTP/1.1\r\nHost: %s\r\nContent-Length: 0\r\n"
           "Connection: close\r\n\r\n", STREAM_DEVICE_ID, reason, pend_score, cv_event_id, VOICE_HOST);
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

void raiseFallAlarm(float turn) {
  falls++;
#if HAS_CLOUD
  sgstream::sendFall(pend_score, pend_peak, turn, cv_event_id);   // CLOUD: confirmed fall goes online at once (queued if offline)
#endif
  last_fall_ms = millis();
  last_fall_score = pend_score;
  fall_in_window = true;                              // the dashboard's timeline marks this 30 s with '!'
#if RAW_STREAM
  Out.printf("# EVENT FALL,%lu,%.3f,peak_g=%.2f,turn_deg=%.1f,min_g_before=%.2f\n",
                pend_index, pend_score, pend_peak, turn, pend_min_g);
#endif
#if HAS_CLOUD_VOICE
  Out.println("# voice: cloud check-in for this fall (the laptop bridge only watches)");   // before the fall line
#endif
  Out.println(ALERT_TEXT);
  if (turn < 0) Out.println("(could not check the wrist position: data gap, alarming to be safe)");
  else Out.printf("Fall score %.2f, peak %.2f g, wrist turned %.0f deg, lowest %.2f g in the 1 s before the impact.\n",
                     pend_score, pend_peak, turn, pend_min_g);

  sendEventToApp("fall", pend_score);
  playFallAlertTone();                                  // same alert tone as the USB prototype

#if HALT_ON_FALL
  alarm_active   = true;
  help_sent      = false;
  alarm_start_ms = millis();
  last_alert_ms  = millis();
  user_ok_cancel = false;                              // a new alarm: the laptop's check-in may talk and listen
  drawFallAlertScreen(CHECKIN_MS / 1000, false);
  Out.println("Check-in active on watch screen: tap green (i'm ok), tap red (need help), press BOOT, or send 'r'.");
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
      sendEventToApp("fall", pend_score, "help");
      drawFallAlertScreen(0, true);
      break;
    case CV_RES_TAP_HELP:
      escalateHelp("touchscreen: need help");
      break;
    case CV_RES_FAILED:
      cv_failed = true;
      Out.println("# voice: cloud check-in failed: the on-watch buttons and the 30 s countdown take over");
      alarm_start_ms = millis();                       // a full 30 s from now
      drawFallAlertScreen(CHECKIN_MS / 1000, false);
      break;
  }
  next_time = micros() + PERIOD_US;
}
#endif

// by_user = I'M OK on the watch (screen or BOOT): the laptop's voice check-in must stop too (user_ok_cancel).
void resumeFromAlarm(const char* reason, bool by_user) {
  Out.printf("# Check-in resolved (%s): resuming monitoring.\n", reason);
  if (by_user) {
    user_ok_cancel  = true;                            // stays until the laptop sends 'r' (or the next fall)
    ok_banner_until = millis() + 4000;
    Out.println("# I'M OK on the watch: the voice check-in stops (no alert)");
  }
  sendEventToApp("still", pend_score, "ok");
  alarm_active = false;
  help_sent    = false;
  ring_filled  = 0;                                     // start fresh windows: the old ones contain the fall
  seq          = 0;
#if FALL_V2_SHADOW
  v2_pending   = false;
#endif
  since_result = 0;
  act_n        = 0;                                     // the 30 s window broke while sampling was paused
  last_har     = -1;
  cur_har      = -1;
  drawHome();
  if (by_user) { playToneI2S(660.0f, 90); playToneI2S(880.0f, 130); }   // soft "OK" chime
  next_time    = micros() + PERIOD_US;
  Out.println("Resumed: monitoring again (first result after 2.56 s).");
}

void escalateHelp(const char* reason) {
  if (help_sent) return;
  help_sent = true;
  Out.printf("# ESCALATING FALL ALERT (%s) -> notifying caregiver!\n", reason);
  sendEventToApp("fall", pend_score, "help");
#if HAS_CLOUD_VOICE
  // CLOUD VOICE: without the laptop nobody else sends this alert, so ask the voice server to.
  drawCheckinStatus("Sending alert...");
  const char* why = strstr(reason, "need help") ? "help_button" : (cv_failed ? "checkin_failed" : "no_answer");
  int sent = cvSendAlert(why);
  if (sent < 0) { noteOkTap(); return; }               // I'M OK while sending: loop() resumes
  if (sent == 0) {                                     // not sent: retry from the countdown in CV_ALERT_RETRY_MS
    help_sent = false;
    alarm_start_ms = millis() - CHECKIN_MS + CV_ALERT_RETRY_MS;
    drawFallAlertScreen(CV_ALERT_RETRY_MS / 1000, false);
    drawCheckinStatus("Alert NOT sent - retrying");
    Out.println("# voice: the caregiver was NOT notified yet: retrying");
    return;
  }
#endif
  drawFallAlertScreen(0, true);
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

void restartWindows() {                                // after any pause in sampling
#if FALL_V2_SHADOW
  v2_pending = false;
  if (v1_alarm_waiting) { v1_alarm_waiting = false; raiseFallAlarm(v1_wait_turn); }   // never lose an alarm
#endif
  ring_filled = 0; seq = 0; since_result = 0; act_n = 0; pending = false;
  last_har = -1;
  cur_har = -1;
  drawHome();
  next_time = micros() + PERIOD_US;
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
void setup() {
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
  Out.printf("# connecting to Wi-Fi '%s'", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                 // no modem sleep: audio chunks arrive without stalls
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) { delay(250); Out.print("."); }
  if (WiFi.status() == WL_CONNECTED)
    Out.printf(" connected, IP %s\n", WiFi.localIP().toString().c_str());
  else
    Out.println(" not yet (keeps retrying in the background; fall detection runs anyway)");
  if (MDNS.begin("espwatch")) MDNS.addService("silverguard", "tcp", TCP_PORT);
  server.begin();
  server.setNoDelay(true);
  Out.printf("# laptop link: TCP port %u (espwatch.local)\n", TCP_PORT);
#if HAS_CLOUD
  sgstream::begin();                    // CLOUD: network task on core 0; uses the Wi-Fi started above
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

  writeReg(REG_CTRL1, VAL_CTRL1);
  writeReg(REG_CTRL2, VAL_CTRL2);
  writeReg(REG_CTRL3, VAL_CTRL3);
  writeReg(REG_CTRL5, VAL_CTRL5);
  writeReg(REG_CTRL7, VAL_CTRL7);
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
void loop() {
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

    // Touchscreen tap check (top half = GREEN "I'M OK", bottom half = RED "NEED HELP")
    uint16_t tx = 0, ty = 0;
    if (readTouch(tx, ty)) {
      if (ty < (LCD_HEIGHT / 2)) {
        resumeFromAlarm("touchscreen: i'm ok", true);
        delay(300);
        return;
      } else if (!help_sent) {
        escalateHelp("touchscreen: need help");
        delay(300);
      }
    }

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
          drawFallAlertScreen(secs_left, false);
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
    seq           = 0;
  }
  next_time += PERIOD_US;                        // schedule the next sample from the plan, not from 'now' (no drift)

  int16_t v[7];
  if (!readSample(v)) {
    read_errors++; sample_index++;               // leave a gap so Python can see it
    ring_filled = 0;
    act_n = 0;
    confirmPending(false);
#if FALL_V2_SHADOW
    fv2Confirm(false);
#endif
    seq = 0;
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
  fv2Confirm(true);                              // ... and the V2 shadow pipeline's candidate (3.0 s after)
#endif

  if (now - last_status >= STATUS_US) {
    last_status = now;
    Out.printf("# status: sent=%lu dropped=%lu read_errors=%lu falls=%lu max_model_us=%lu activity_windows=%lu activity_skipped=%lu activity_max_ms=%.1f batt=%d%%\n",
                  sent, dropped, read_errors, falls, max_model_us, act_windows, act_skipped, act_max_us / 1000.0f,
                  readBatteryPercent());
#if FALL_V2_SHADOW
    Out.printf("# status_v2: candidates=%lu falls=%lu not_falls=%lu gyro_sign=%d (today's pipeline: falls=%lu)\n",
               (unsigned long)n_v2_cand, (unsigned long)n_v2_fall, (unsigned long)n_v2_no, gyro_sign, (unsigned long)falls);
#endif
#if HAS_CLOUD
    Out.printf("# cloud: posted=%lu failed=%lu dropped=%lu waiting=%u wifi=%s\n",
               (unsigned long)sgstream::sent_ok, (unsigned long)sgstream::send_fail,
               (unsigned long)sgstream::dropped, (unsigned)uxQueueMessagesWaiting(sgstream::q),
               WiFi.status() == WL_CONNECTED ? "up" : "down");
#endif
  }
  homeTick();                                      // right after a sample: the most time before the next one
}
