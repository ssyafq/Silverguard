# SilverGuard — Project Context

> Read this file at the start of every session. It is the source of truth for what SilverGuard is, how it is built, and where it stands. If anything in a prompt conflicts with this file, ask before acting. Update the **Status** and **Session log** sections at the end of each session. The team-facing summary of the same picture is `docs/SilverGuard_Progress_Update.docx`.

---

## 1. What we are building

**SilverGuard** is a final-semester Major Project (MP) at Temasek Polytechnic (Biomedical Engineering diploma), running Oct 2026 – Feb 2027. It is a team project.

**Overall aim:** a wrist-worn safety watch for older adults. The watch (**Waveshare ESP32-S3-Touch-AMOLED-2.06**: QMI8658 motion sensor, touchscreen, its own **speaker and mic**; the first prototypes were an ESP32-C3 / ESP32 + MPU-6050) detects likely falls, **talks to the wearer** to check they are okay through a cloud voice assistant, and sends a *simulated* caregiver alert if they ask for help or don't reply.

**Why voice:** many elderly users may not read or write, so the check-in must be spoken, not text.

**This is a prototype, not a medical device.** It is not a certified fall detector, and the report must say so. The demo never contacts real emergency services. Alerts go to a teammate's phone (Telegram).

---

## 2. Team and ownership

| Objective | Scope | Owner |
|---|---|---|
| **Obj 1** · Watch hardware | Waveshare ESP32-S3 watch (QMI8658, ES8311 speaker codec, ES7210 mic ADC), power, housing, Wi-Fi link to the server | Groupmate(s) |
| **Obj 2** · Event detection + dashboard | Fall + still/moving models (on the watch), Firestore (Firebase) data, Streamlit caregiver dashboard, "can't see" / dropout handling | **Syafiq (me)** |
| **Obj 3** · Voice check-in + rules engine | Google Cloud Run server: speech-to-text → Claude → text-to-speech, English/Mandarin, check-in dialogue, rules that decide alerts, Telegram | Groupmate(s) |
| **Obj 4** · Evaluation | Own recordings, detection metrics, false alarms/hour, fall → alert time, dialogue errors, usability, privacy check | **Syafiq (me)** |

Everyone helps each other, but **changes to Obj 1 or Obj 3 code should be coordinated with the owners first.** If I ask for work in their area, flag it.

---

## 3. Architecture

Four parts, plus a Telegram alert:

```
WATCH (Obj 1 + 2)              SERVER on Cloud Run (Obj 3)             ONLINE (Obj 2)
─────────────────────          ─────────────────────────────           ─────────────────────
QMI8658 @ 50 Hz                receive event + audio clip              Firestore (Firebase)
   │                              │                                     events, check-ins,
ESP32-S3 runs the models:        speech-to-text (cloud)                 status, activity
 fall (3 stages), still/moving,   │                                          ▲
 30 s activity level              │                                          │
   │ fall detected                Claude Haiku 5.5 → ok / help / none        │
   ▼                              │                                     Streamlit dashboard
speaker: "Are you okay?"         fixed rules decide alert ──────────►   (caregiver, private)
mic: records reply ── Wi-Fi ──►   │
   ◄── spoken answer ─────────   text-to-speech back to the watch
                                  │
                                  └── help / no reply ──► Telegram bot ──► caregiver's phone
```

- **The server is Google Cloud Run** (Singapore, `asia-southeast1`), decided 2026-11-20 to replace Railway. First version: `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py` + `Dockerfile` (Obj 3, 2026-11-25): `GET /health`, `GET /prompt/<name>` (16 kHz PCM prompt), `POST /checkin` (raw 16 kHz 16-bit mono PCM from the watch mic → STT → Claude → rules → Telegram, spoken PCM reply back). "Base station" in folder names means this server. There is no laptop or home hub in the design.
- **Data is Firestore (Firebase). Supabase is no longer used** (dropped 2026-11-20). Any Supabase code still in the repo (`basestation/sync/`, `basestation/dashboard/data.py`, the logging step in `wifi_server.py`) is **legacy**: port it to Firestore or delete it, don't build on it.
- Cloud Run only accepts **HTTPS**, so the watch must use `WiFiClientSecure`. Cloud Run sleeps when idle; a cold start after a fall must not delay the check-in (keep one instance warm or use cloud STT, see §7).
- **How it runs today (2 Dec 2026):** the watch talks to a **laptop**, not yet to Cloud Run. `python -m basestation.voice.watch_bridge --host <watch IP>` connects over Wi-Fi (TCP port 3333), uses the watch's own speaker and mic, runs faster-whisper → Claude → rules → Telegram on the laptop, and serves a local test dashboard (`http://localhost:8765/`). The diagram above is the target.
- **Cloud pieces so far:** the ingest service `silverguard-ingest` (`streaming/server/main.py`, deployed with `streaming/server/deploy.ps1`) is live and writes to Firestore, tested from a PC and an ESP32-C3 but not yet from the S3 watch. Melv's voice server (`wifi_server.py`) has a Dockerfile but no record of being deployed. The caregiver dashboard still reads sample data.
- **The watch does the detection itself.** The current firmware, `firmware/Esp32Watch_NewModel/`, runs the fall model, the still/moving model and the 30 s activity model in C on the ESP32-S3, and needs no internet for that. The server only handles the voice part and the alerts. On a fall the watch also shows "I'M OK" / "NEED HELP" buttons with a 30 s countdown that escalates to help.
- **Two kinds of model, not two LLMs:** the watch runs small classifiers (random forests). The voice side is a cascaded pipeline (STT → LLM → TTS). Don't call the classifier an LLM.
- **Escalation is rule-based, never LLM-decided.** Claude only sorts the reply. The rules decide whether to alert.
- Voice stays **cascaded** (not speech-to-speech) so transcripts can be logged, each stage tested on its own, and there's a fallback if one stage fails.
- **Offline backup:** with no Wi-Fi, the watch plays a pre-recorded "Are you okay?" and uses a button to answer. With no LLM, the server uses the keyword backup.
- The voice code was first tested **on a laptop** as an early check of the pipeline. Those parts (`basestation/voice/`, `sync/`, `alerts/`) get reused on the Cloud Run server.

---

## 4. Interface contracts (agree early, change only with the whole team)

### Watch → server: fall event (Wi-Fi). **Draft, to agree with Obj 1 + Obj 3.**
```json
{
  "t": "2026-12-10T14:03:22+08:00",
  "device_id": "watch-01",
  "state": "fall",
  "confidence": 0.91,
  "detector": "fall_rf30_v0.4"
}
```
`state`: `still | moving | fall` (label set may be revised, see §5). The audio clip format (sample rate, encoding, how it's sent) is **not yet agreed**.

### Raw sensor log (for recordings over USB serial), one line per sample
```
t_ms,ax,ay,az,gx,gy,gz
10420,0.02,-0.98,0.11,1.4,-0.7,0.3
# accel in g, gyro in deg/s, 50 Hz
```

### Rules engine ↔ voice (server internal, logged for Obj 4)
```
→ { "action": "check_in", "reason": "fall", "attempt": 1 }
← { "reply": "none", "transcript": "", "latency_s": 30.0 }
# reply: ok | help | none
```
Implemented by `basestation/voice/checkin.py` (`run_check_in`).

### Server → Firestore
The same data the old Supabase schema held (`basestation/sync/schema.sql`, legacy): `events`, `checkins`, `event_steps`, `status` (heartbeat), `activity_minutes`. The dashboard only reads these (plus the acknowledge / resolve buttons).
Firestore layout:
- `events/{id}` with subcollections `checkins/` and `steps/` (avoids Firestore's 30-value `in` limit).
- `status/current`: one heartbeat document.
- `activity_days/{YYYY-MM-DD}`: **one document per day** holding the 1,440 minutes, not one per minute. Firestore bills per document read (free tier 50k/day); 7 days of per-minute docs would be ~10k reads per dashboard load.
- Security rules deny all client access; only the server and dashboard read/write, using the Admin SDK with a service account.

---

## 5. Detection design (Obj 2)

**On the watch now (`firmware/Esp32Watch_NewModel/`), every half second.** Only if all three stages say yes is a fall raised:
1. **Spike?** Acceleration magnitude above 2.5 g.
2. **Model agrees?** 30-tree random forest on **8 accel-only features** says fall (vote share ≥ 0.233).
3. **Wrist turned?** More than 20° after the spike.

A 5 s lockout follows each candidate. The gyro is read and recorded but no model uses it. A 4th stage ("fell before the knock") exists behind the switch `FALL_STAGE4`, **off** by default: on the datasets it did almost nothing, and its accel-only version loses real falls. Turn it on only if putting the watch down keeps alarming.

**Earlier prototypes** (v0.4 / FinalPrototype, ESP32 + MPU-6050) ran 4 stages with a 14-feature accel + gyro forest; stage 4 there was "the arm dropped **and** spun before the knock". Stages 3–4 were added after testing on that prototype, where hitting the table and putting the watch down used to set it off. The switch to accel only and no stage 4 follows `notebooks/fall/falling-DL/` Stage 3 (below).

**Calibration on the watch:** hold BOOT 3 s, 6 positions (spoken instructions), per-axis offset + gain saved in flash. The activity model's **axes** still need hours of normal wear analysed with Stage 7 (`watch_setup.h`, `AXES_DONE`), not done yet.

**Fall model results** (held-out people, FallAllD wrist):

| Method | Recall | False alarms/h | Falls caught |
|---|---|---|---|
| Rule: spike > 2.5 g | 100% | ~313 | 73/73 |
| Rule: spike > 3 g | 93% | ~214 | 68/73 |
| Logistic regression | 99% | ~48 | 73/73 |
| Random forest | 97% | ~30 | 73/73 |
| Random forest, 30 trees (on watch) | 94% | ~86 | 73/73 |
| Same, **leave one person out (all 13)** | **91.6%** (87.8–95.0%) | **102** (77–130) | 497/523 |

**Whole watch pipeline** (all 4 stages, 5 s lockout, counted as events; FallAllD leave one person out): **464/523 falls (88.7%), 38.7 false alarms per hour** of daily activity. Accel only without stage 4 does the same (and better on WEDA-FALL), so the gyro may not be needed (`notebooks/fall/falling-DL/stage3_on_device_pipeline.ipynb`).

**Other stage 2 models** (accel only, same pipeline and tests): XGBoost, a 1D CNN and an RBF SVM all land within a few falls and a few false alarms per hour of the forest; none beats it on both FallAllD and WEDA-FALL, so the forest stays (`stage4_xgb_cnn.ipynb`, `stage5_svm.ipynb`).

The rows above use one split (people 1, 11, 12), whose 73 falls are all person 1's: only 9 of 13 people recorded falls. The cross-validated row is the one to quote (`notebooks/fall/falling-DL/stage1_cv_by_person.ipynb`).

- Gyroscope helps a little (~10–17% fewer false alarms).
- **Gyro study (2026-12-06, `notebooks/fall/testing for gyro/`, FallAllD + WEDA-FALL merged, CV by person):** gyro **alone** is worse than accel (2.7× the false alarms; 1.3× after the 2.5 g spike). Accel + gyro through stages 1–3: **~10% fewer false alarms, no falls lost**, but clear only on FallAllD (−14%), not on WEDA-FALL (−2 to −4%, ranges cross 0). It is not a repeat of stage 3 (38% overlap) and can't rescue the falls stage 3 loses (they rotate less). **Decision: stay accel-only; re-test accel + gyro on our own recordings.** The two datasets' x/y/z axes don't line up, so only axis-free features are used.
- **Physics features (2026-12-06, `notebooks/fall/fall physics features/`):** a confirmation model after stage 3 on stillness after the spike, momentum change at impact and gyro-tracked downward speed / drop height. Cross-validated: −40% false alarms, −1.0 point falls. **Confirmatory test on the 7 untouched test people: −38% false alarms but −2.2 points falls (4 of 154 lost) → fails the pre-set rule (≤1 point); not put on the watch.** The test people are used up; the next test must be our own recordings. **Real-life check (Capture-24, 151 people, 2,510 h, 2026-12-06): today's design would raise ~236 false alarms per day (~10 /h while active); the accel-only stacked model ~233. Not usable as tuned on the fall datasets; next is training with real-life negatives (`06_capture24_false_alarms.ipynb`).** **Training with Capture-24 as "not a fall" (2026-12-08, held-out people): best version (3-class stage 2: fall / active / other) 216 → 196 per day, recall 92.1 → 93.6%: only −9%, still not usable. The 2.5 s window + 3 s after don't carry enough information; next is a longer look after the spike (10–30 s), the 30 s activity level as context, and a false-alarm target first (`07_capture24_hard_negatives.ipynb`).** **Longer stillness check (2026-12-08): 5 s −10%, 8–10 s worse, because the fall datasets' volunteers get up (30% moving 5–8 s after the impact); a 10–30 s check can only be tested on recordings where the person stays down. The 99% confirmation rule is also costly (~69 /day at 90% recall vs 187 under it, optimistic picture) (`08_longer_after_window.ipynb`).** The gyro tracks "down" well (error 18–27° vs 69–80° untracked), so the gyro is useful as a physics tool even though it adds little as rotation-speed features.
- WEDA-FALL (different smartwatch): 322–340/350 falls caught, but false alarms 4–8× higher. That's **domain shift**, so testing on our own watch matters most.
- Stages 3–4 on WEDA-FALL: table hits 54→28/73, clapping 63→39/74, older adults' daily activities 49→26/157, real falls 342→338/350.

**Still / moving model:**
- UCI HAR, labels merged into still vs moving. On HAR70+ (age 70+): 93% vs a one-rule baseline at 86%.
- Wrist data (Capture-24): model, second model and one-rule baseline all score about **0.74 balanced accuracy**, a tie.
- Richer features (10 s windows): +6 points on Capture-24 but −1 on GOTOV. That failed the pre-set test, so the 0.5 s still/moving forest stays as it was (it still runs on the watch).
- **Activity model v2** (`notebooks/adl/still-moving-DL/`): XGBoost + HMM on 30 s windows, 4 levels (sleep / sedentary / light / moderate-vigorous), Capture-24 cross-validated (4-class kappa 0.822), carries over to GOTOV. Exported to C and **running on the watch** every 30 s on the second core. Sleep is shown as Resting for now (`SHOW_SLEEP 0`), and the levels are a smoke test until the axes are set.
- Inactivity alert ("no movement for N minutes during waking hours") is a rule on top. Not built yet.

**Priority: high fall recall.** A missed fall is worse than a false alert, but false alarms per hour must still be measured and kept tolerable.

**Known hard problems:**
- No dataset has older adults really falling. All falls were staged by younger people onto mattresses.
- Hands move even when the person sits still, which makes still/moving hard on the wrist.
- Sleep vs inactivity both look like stillness. Time of day and posture will likely matter more than the model.
- Seizure detection is a stretch goal / future work.

---

## 6. Dashboard (Obj 2)

**Streamlit app on Streamlit Community Cloud** (private, password-protected), reading from **Firestore** (Firebase). Built from `basestation/dashboard/Caregiver dashboard@1x.png`.

- Shows the alert banner, today's activity, event log, event detail (what the voice check-in did), and system health. Works on a phone.
- **Red "Can't see" state** when the heartbeat or watch data stops. A dead device must never look like "all fine".
- Acknowledge / resolve buttons. No "emergency" wording.
- Runs on **sample data** until the server writes real rows (sidebar toggle).
- Setup steps: `basestation/dashboard/README.md`.

---

## 7. Voice check-in (Obj 3, groupmates own this)

Flow after a fall: watch speaker asks *"Are you okay?"* (English, then Mandarin) → watch mic records → server: speech-to-text → Claude sorts into `ok / help / none` → one retry if nothing heard → `help` or `none` → Telegram alert (~45 s total, starting value).

- **LLM:** Claude Haiku 5.5 (`claude-haiku-5-5`, effort low, 8 s timeout, structured output). If unsure, it picks `help`. 41/41 test replies correct (English, Mandarin, Singlish, mixed). About US$0.20 per 1,000 check-ins.
- **Keyword backup** (`keywords.py`) when the LLM can't be reached.
- **Speech-to-text on the server: not yet chosen.** Needs a cloud service that handles English + Mandarin + mixed. faster-whisper was used in the laptop test.
- **Text-to-speech:** edge-tts voices (en-SG-LunaNeural, zh-CN-XiaoxiaoNeural) in the laptop test. Fixed lines can be pre-recorded on the watch.
- Mic only listens during a check-in, never always-on (privacy).
- The Claude API key lives only on the server (Cloud Run secrets via Secret Manager / `.env`), **never** in the dashboard.

---

## 8. Evaluation (Obj 4)

Measure:
- Detection: confusion matrix, fall recall, false alarms per hour of normal activity, on **our own recordings**.
- End-to-end time (impact → question → alert).
- Dialogue errors: misheard replies, wrong decisions, failed English/Mandarin code-switching, on scripted prompts.
- Usability: short wear-and-respond sessions + a questionnaire such as the System Usability Scale.
- Privacy check: what is stored, where, how long. Audio goes to a cloud speech service, so cover that. Write the "not a certified fall detector" statement.

Rules:
- **Split data by person/session, never by random window.** Random-window splits leak and inflate results.
- Hold out sessions for testing only. Never tune on them.
- All falls are **simulated by healthy teammates onto a mattress**. State this as a limitation.
- Ask the supervisor early whether trials with older adults need consent forms or ethics approval.

---

## 9. Roadmap (order matters more than exact dates)

| Phase | What | Who | Done when |
|---|---|---|---|
| A. Own data | Record with our watch: staged falls onto a mattress, table hits, put-downs, walking, sitting, lying | Obj 2 + all | A labelled set to test both models on |
| B. Watch audio + Wi-Fi | I2S mic + speaker amp; send events and audio over Wi-Fi | Obj 1 | The watch plays a sound and sends a recording to a test server |
| C. Cloud Run server | Watch audio → STT → Claude → TTS → back to watch; reuse voice brain, backup, alert code | Obj 3 + Obj 2 | A fake watch (file or phone) gets a spoken answer back |
| D. Real data on dashboard | Server writes events, check-ins, heartbeat, activity to Firestore | Obj 2 | A staged fall shows on the dashboard within seconds |
| E. Offline backup | No Wi-Fi: pre-recorded prompt on the watch + answer button | Obj 1 + Obj 3 | Check-in still works with Wi-Fi off |
| F. Evaluation | Recall, false alarms/h, fall → alert time, misheard replies, usability, privacy | Obj 4 | Numbers for every objective + repeatable demo |

Final deadline: report, poster and video by ~7 Feb 2027 (presentation the week of 1 Feb, assumed).

**Nobody waits for hardware:** detection works from recordings, the server works with a fake watch.

---

## 10. Tech stack and conventions

- **Watch:** Arduino/C++ on the ESP32-S3 (Waveshare watch; ESP32S3 Dev Module, Huge APP partition). Current sketch `firmware/Esp32Watch_NewModel/`; models exported to C, boot self-test against Python outputs. Older sketches: `firmware/ESP32(Gyro+model)/`, `firmware/FinalPrototype/`, `firmware/espwatch_prototype/`.
- **Server:** Python in a container on Google Cloud Run. **Dashboard:** Streamlit + Plotly. **Data:** Firestore (Firebase). **Alerts:** Telegram Bot API.
- Notebooks are for exploration only. **Reusable code goes in `.py` modules.**
- Gyro and accel units are not interconvertible. Keep them as separate channels (g and deg/s).
- Thresholds, window sizes and timings are **starting values** in `basestation/config.yaml`, not hard-coded.
- Secrets only in `.env` (git-ignored) / Google Secret Manager (Cloud Run) / Streamlit secrets. Never in `.env.example` or git.
- Python 3.11 venv; `requirements.txt` at the root. Run tests with `pytest`.

**Repo layout (current):**
```
├── context.md
├── docs/                 # team-facing documents (progress update)
├── firmware/             # watch code + models in C (current: Esp32Watch_NewModel/)
├── streaming/            # watch → Cloud Run ingest → Firestore (live service + tools)
├── basestation/          # = the server side (name kept from early on)
│   ├── voice/            # STT → Claude → TTS, keyword backup, check-in, watch_bridge (main program)
│   ├── bridge_dashboard/ # local test page served by watch_bridge
│   ├── sync/             # cloud uploader + schema (Firestore; old Supabase code is legacy)
│   ├── alerts/           # Telegram
│   ├── dashboard/        # Streamlit app + setup README
│   ├── detection/ ingest/ rules/   # placeholders
│   └── config.yaml
├── evaluation/           # Obj 4 metrics (to fill)
├── data/raw/, data/labels/   # recordings (personal data not committed)
├── notebooks/            # model exploration (README there)
│   ├── fall/             # fall detection: fall model, falling-DL, testing for gyro, fall physics features, fall gridsearch
│   └── adl/              # daily activity: still/moving + activity levels (Model based of UCI DataSet, Developing stronger movement classifier, still-moving-DL)
└── tests/
```

---

## 11. How to work with me (for Claude Code)

- I'm a BME diploma student learning ML and systems as I go. **Explain the "why"** behind design choices, briefly, in short paragraphs.
- **Give honest, direct feedback.** If my idea is wrong or a plan has a flaw, say so plainly and explain why.
- Before large changes, state what you're about to do and which files you'll touch.
- Don't silently change the interface contracts in §4. They affect teammates.
- If a request falls in Obj 1 or Obj 3, remind me to check with the owner.
- When something here is out of date, tell me and propose the edit.

---

## 12. Status (update every session)

**As of 2 Dec 2026:**

| Piece | Status | Notes |
|---|---|---|
| Fall detector on the watch | Working | Accel-only 3-stage pipeline on the Waveshare watch, self-test PASS; sensor filter fixed 2026-12-01; not yet measured on our own falls |
| Still / moving on the watch | Working | 0.5 s forest, unchanged |
| Activity levels (30 s) on the watch | Working | XGBoost + HMM runs on core 0; smoke test only until the axes are set |
| Calibration on the watch | Working | BOOT 3 s, 6 positions, saved in flash; spoken instructions compiled, not yet tested |
| Own watch recordings | Not started | Needed to test and improve both models |
| Voice brain (Claude) | Done | 41/41 test replies; keyword backup |
| Speaker + mic on the watch | Working | ES8311 speaker; mic works since the ES7210 fix (2026-12-02) |
| Watch ↔ laptop bridge | Working | Main program today: Wi-Fi, watch speaker + mic, Whisper → Claude → rules → Telegram, local test dashboard |
| Cloud Run ingest (`silverguard-ingest`) | Live | Writes to Firestore; not yet fed by the S3 watch. Device key to rotate (seen in a screenshot) |
| Cloud Run voice server | Started | `wifi_server.py` + `Dockerfile` (Obj 3); no record of a deploy yet |
| Firestore (Firebase) | In use | Supabase dropped; remaining Supabase code in the repo is legacy to port/remove |
| Telegram alerts | Working | Bot set up in `.env` |
| Caregiver dashboard | Done | Live on sample data; real data once it reads Firestore |
| Evaluation (Obj 4) | Not started | Needs own recordings first |

**Next two weeks:** record own data on the watch (falls onto a mattress, hard non-falls, normal wear for the axes); test the untested firmware changes (spoken calibration, faster Wi-Fi recording); rotate the device key and stream from the S3 watch to the ingest service; port the dashboard and uploader to Firestore and remove the Supabase code; agree the watch ↔ server message format; pick a cloud STT; ask the supervisor about ethics approval.

**Open decisions:**
- [x] LLM: Claude Haiku 5.5 (keyword backup offline)
- [x] Dashboard: Streamlit Community Cloud + Telegram (2026-11-10)
- [x] ~~Server: Railway (2026-11-11)~~ → **Server: Google Cloud Run** (2026-11-20, team agreed)
- [x] ~~Data: Supabase (2026-11-10)~~ → **Data: Firestore / Firebase** (2026-11-20, team agreed)
- [ ] Cloud Run cold start: keep one instance warm (`--min-instances=1`) vs. cloud STT only
- [ ] Dashboard hosting: stay on Streamlit Community Cloud or move to Cloud Run
- [ ] Cloud speech-to-text service (English + Mandarin + mixed)
- [ ] Watch ↔ server message + audio format and transport (HTTP / WebSocket / MQTT)
- [ ] Final label set (still/moving/fall; inactivity rule)
- [ ] Whether trials need consent/ethics approval

---

## 13. Session log

Add one or two lines per session: date, what was done, what's next.

- **2026-10-24** — Created this context file and the repo skeleton, `basestation/config.yaml`, `.gitignore`.
- **2026-11-06** — Dataset EDA of Capture-24 and GOTOV vs UCI-HAR (`notebooks/adl/Developing stronger movement classifier/`). Neither has a gyroscope; GOTOV's real rate is 85.7 Hz and is kept as a fair test.
- **2026-11-10** — Voice check-in pipeline built and tested on a laptop (`basestation/voice/`: faster-whisper, Claude Haiku 5.5 + keyword backup, edge-tts + pyttsx3). Caregiver dashboard built from the PNG (Streamlit), Supabase uploader with offline outbox, Telegram alerts. 97 tests pass (LLM 41/41). Pushed to the private GitHub repo.
- **2026-11-11** — Wrote `docs/SilverGuard_Progress_Update.docx` for the team. Rewrote this file to match: watch with its own speaker + mic, Railway server, detection on the watch (firmware v0.4), roadmap phases A–F. Next: own recordings, agree the watch ↔ server format, choose cloud STT, start the Railway server.
- **2026-11-20** — Team agreed to drop Railway and Supabase: server moves to **Google Cloud Run**, data to **Firestore (Firebase)**. Updated this file (decision only; code still uses Supabase). Next: create the Firebase project, port `sync/uploader.py` and `dashboard/data.py` to Firestore, HTTPS on the watch.
- **2026-12-02** — Updated this file: Supabase is **no longer used**; data is Firestore (Firebase), server is Google Cloud Run (first version `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py`). Leftover Supabase code is legacy. Next: port `sync/uploader.py`, `dashboard/data.py` and the server's logging to Firestore.
- **2026-12-02 (later)** — Brought this file up to date with the hardware and firmware: the watch is the Waveshare ESP32-S3 (QMI8658, ES8311 + ES7210), current sketch `firmware/Esp32Watch_NewModel/` (accel-only 3-stage fall pipeline, 30 s activity model, calibration), speaker and mic working, the laptop bridge is how it runs today, ingest service live. Updated §1, §2, §3, §5, §10, §12. Next: own recordings on the watch.
- **2026-12-06** — Gyro study concluded (`notebooks/fall/testing for gyro/`, README there): stay accelerometer-only; the gyro adds ~10% fewer false alarms on FallAllD only. Next: real false alarms per day on Capture-24 (current pipeline), physics features (downward speed, stillness after impact), own recordings.
