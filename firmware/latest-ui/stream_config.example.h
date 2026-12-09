// stream_config.example.h: TEMPLATE for the watch's cloud streaming (Cloud Run ingest -> Firestore).
//
// Copy it to "stream_config.h" in this folder and fill it in. stream_config.h is git-ignored because
// it holds the device key. Without stream_config.h the sketch still builds and runs, just without
// cloud streaming (the boot log says so).
//
// Wi-Fi is NOT set here: this sketch joins the network in wifi_config.h and the streaming code shares it.
#pragma once

// URL printed at the end of streaming/server/deploy.ps1, ending in /ingest. Or:
//   gcloud run services describe silverguard-ingest --region asia-southeast1 --format="value(status.url)"
#define STREAM_URL            "https://silverguard-ingest-XXXXXXXX.a.run.app/ingest"

// Must match Secret Manager "silverguard-device-keys" ("watch-01=<key>"). Read it with:
//   gcloud secrets versions access latest --secret=silverguard-device-keys
#define STREAM_DEVICE_ID      "watch-01"
#define STREAM_DEVICE_KEY     "paste-the-device-key-here"

// CLOUD VOICE (firmware 1.2+): the voice check-in server (Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py on
// Cloud Run), host name only, no https:// or path. Leave it out and the watch keeps the old behaviour
// (the laptop bridge runs the check-in). Find it with:
//   gcloud run services describe silverguard-voice --region asia-southeast1 --format="value(status.url)"
#define VOICE_HOST            "silverguard-voice-XXXXXXXX.a.run.app"

// Optional: verify the server's certificate. Paste the PEM of Google Trust Services "GTS Root R1"
// (https://pki.goog/repository/). Left out: setInsecure(), still encrypted but the server isn't verified.
// #define STREAM_ROOT_CA "-----BEGIN CERTIFICATE-----\n...\n-----END CERTIFICATE-----\n"

// Optional tuning (defaults shown)
// #define STREAM_HEARTBEAT_MS    60000
// #define STREAM_QUEUE_LEN       32
