# SilverGuard — Singapore Caregiver Advisory & Target Metrics

**Author:** `sg-caregiver` (Neon Swarm — Singapore Caregiver Perspective)  
**Target System:** SilverGuard Wrist PMT Safety Watch (Waveshare ESP32-S3-Touch-AMOLED-2.06, 50 Hz QMI8658 IMU, EN/ZH/MS/TA voice check-in, Telegram caregiver alerts & Firestore/Streamlit Caregiver Dashboard)  
**Status:** Prototype advisory (NOT a certified medical device)

---

## Executive Summary

From the perspective of Singapore caregivers—working adult children commuting across the island, live-in migrant domestic workers (MDWs/helpers), and Active Ageing Centre (AAC) / community care staff—**today's baseline false-alarm rate (~196–236 false alarms/day on Capture-24 real-life wear) renders the watch unusable in practice**. Even with SilverGuard's 4-language voice check-in acting as a safety filter before Telegram fires, frequent watch prompts cause seniors to abandon the watch (*paiseh* in public, annoyed at home), train reflexive "I'm OK" dismissals, and inevitably leak uncancelled alerts to caregivers' phones.

At the same time, **missing a stay-down or unresponsive fall—or a low-impact slow collapse—is clinically unacceptable**, especially for older Singaporeans living alone during work hours or taking blood thinners (e.g., warfarin/DOACs) and blood-pressure medication.

**Core recommendations for `ml-engineer` and `data-scientist`:**
1. **Split recall evaluation by clinical urgency:** Protect **stay-down falls (`≥ 90%` floor, `≥ 95%` target)** and **slow collapses / chair slides (`≥ 85–90%` floor)** as hard safety constraints; **do NOT force `fall_get_up` to raise emergency alerts**—log self-recovered falls silently to the Caregiver Dashboard instead.
2. **Trade 5–8 s of confirmation latency for massive false-alarm suppression:** Waiting **5–8 s** post-impact (or a **2-tier state machine**: 3–5 s for obvious falls, 6–8 s [max 10 s] for borderline events) is clinically negligible inside a ~45 s voice check-in + multi-minute human response loop, yet decisive for rejecting clapping, table hits, hard sits, and stumble recoveries.
3. **Target watch-level false alarms of `≤ 1–2/day` (hard prototype ceiling `≤ 5/day`)** on Capture-24 real-life daily wear so that caregiver-facing Telegram false alerts remain **`≤ 1–2/week`**.

---

## 0. Singapore Caregiver Profiles & Alert Ecosystem

SilverGuard serves a **care circle**, not a single generic user:

| Caregiver Persona | Typical SG Setting | Primary Channel | Core Pain Point & Need |
|---|---|---|---|
| **Working Adult Children ("Sandwich Generation")** | Commuting 45–75 min on MRT/expressways (e.g., Tampines/Woodlands ↔ CBD/Jurong/One-North); in office meetings | Telegram (personal or family group) + Caregiver Dashboard on phone | Cannot rush home for false alarms; needs high-confidence alerts with voice check-in outcome, clear context, and neighbour/door-access playbook |
| **Live-in Migrant Domestic Workers (MDWs / Helpers)** | On-site in 3–5 room HDB flat; often in kitchen (hood/water noise), service yard, or grocery run | Watch speaker (audible in flat) + Family Telegram group | Needs fast, calm, low-jargon alerts to check the next room immediately; excessive false alarms create stress and friction with employers |
| **AAC / Senior Care Centre / Befriender Staff** | Void-deck Active Ageing Centres, Senior Care Centres, befriending programmes (15–40+ seniors/staff) | Caregiver Dashboard + group alerts | Group activities (clapping, chair aerobics, mahjong) cause multi-watch alarm storms if false-alarm rates are high; staff will ask seniors to remove the watch |

---

## 1. Alert Fatigue vs. Missed-Fall Risk

SilverGuard has **two distinct false-alarm surfaces**, and both must be engineered together:

```
Impact / Event ──► [Tier A: Watch False Alarm] ──► Watch speaks "Are you okay?" (EN/ZH/MS/TA)
                     ("Are you okay?" prompt)         │  listens 7 s (+ 1 retry, ~30–45 s total)
                                                      ├──► Wearer says "I'm fine" / taps "I'M OK"
                                                      │       └─► Cancelled (logged as FA; NO Telegram)
                                                      └──► Says "help" OR no reply / misheard / missed
                                                              └─► [Tier B: Caregiver False Alarm]
                                                                    Telegram alert sent to care circle
```

### 1.1 Acceptable False-Alarm Rates

| Surface | Current Baseline (V1/V2) | Hard Prototype Ceiling | Target (SG Real-World Viable) | Stretch / Ideal |
|---|---|---|---|---|
| **(a) Watch prompt ("Are you okay?")** — real-life daily wear (Capture-24) | ~196–236 / day (~10 / active hr) | **≤ 5 / day** | **≤ 1–2 / day** (and `< 0.1 / night` at night) | **≤ 0.5 / day** (~3–4 / week) |
| **(b) Caregiver Telegram alert** — uncancelled false alerts reaching phone | ~30–60 / day *(assuming 15–25% leak)* | **≤ 1 / day** (short pilot only) | **≤ 1–2 / week** (`≤ 0.25 / day`) | **≤ 1–2 / month** |

> **Why the two numbers are mathematically coupled:** In real SG eldercare, the voice check-in is a **safety net, not a magic eraser**. Roughly **15–25%** of watch-level false prompts will fail to cancel and leak into Telegram because:
> - The senior is washing hands/dishes, showering, or cooking near a noisy kitchen hood or kopitiam crowd (poor mic SNR during the 7 s recording window).
> - Presbycusis (age-related hearing loss) causes the senior not to notice the prompt before the 30–45 s timeout expires.
> - Wet/soapy hands prevent tapping `"I'M OK"`, or the senior replies softly or in a dialect (Hokkien, Teochew, Cantonese) that EN/ZH/MS/TA STT mishears or classifies as `none`.
> - The watch was set down on a table (`put_down` false alarm)—nobody is wearing it to reply, so it **100% escalates to Telegram**!
>
> At a 20% leak rate, **10 watch prompts/day produces ~2 false Telegram alerts/day** (guaranteed chat muting within 3 days). Holding watch prompts to **≤ 1–1.5/day** keeps Telegram false alerts at **~1–2/week**.

### 1.2 Why Even *Cancelled* Watch Prompts Hurt Safety & Compliance

1. **Social embarrassment (*paiseh*) → watch abandonment:** If a watch loudly announces *"Are you okay?"* while an ah gong or ah ma is clapping at an AAC, slapping mahjong tiles, grabbing an MRT stanchion, or chopping vegetables, they feel embarrassed and take the watch off. **A watch sitting on the dining table has 0% recall.**
2. **Reflexive dismissal ("cry-wolf muscle memory"):** Seniors who cancel 5–10 false prompts per day build an automatic reflex to tap `"I'M OK"` or say *"mei shi / okay lah"*. During a genuine fall—when a senior is startled, mildly concussed, or downplaying pain so as not to "trouble the children"—that reflex increases the risk of cancelling a real emergency.
3. **Battery & cloud pipeline exhaustion:** Every cancelled prompt still wakes Wi-Fi, drives the ES8311 speaker + ES7210 mic, streams 7 s PCM audio to Cloud Run STT + Claude Haiku + TTS, and drains the watch battery—raising the risk of the watch dying before a high-risk 3 AM bathroom trip.

### 1.3 Asymmetry of Risk (Missed Fall vs. False Alarm)

- A **missed unresponsive stay-down fall** can cause a "long lie" (> 1 hour on the floor), sharply increasing risks of rhabdomyolysis, dehydration, hypothermia, untreated hip fracture, or fatal intracranial haemorrhage (especially for seniors on warfarin/DOACs).
- A **false Telegram alert once a week** causes temporary stress and a 2-minute phone call home, which caregivers tolerate *if* alerts are rare and trustworthy.
- **Design principle:** **Stay-down fall recall is the non-negotiable safety floor.** Suppress false alarms aggressively *only* through features and confirmation logic that preserve stay-down and slow-collapse recall.

---

## 2. Clinical & Caregiver Priority Across Fall Types

Not all falls carry equal clinical urgency or require the same notification channel. `ml-engineer` should treat SilverGuard's P01–P03 fall classes in three explicit priority tiers:

| Priority Tier | P01–P03 Trial Classes | Real SG Clinical Risk | Watch & Caregiver Action | ML Optimisation Priority |
|---|---|---|---|---|
| **Tier 1: CRITICAL (Must NOT Miss)** | `fall_forward`, `fall_backward`, `fall_side_left`, `fall_side_right`, `fall_trip` *(stay-down / unresponsive)* | Hip fracture, head impact (critical if on blood thinners), loss of consciousness, "long lie" alone in HDB flat | **Full flow:** Watch voice check-in → **Urgent Telegram alert** if "help" or no reply | **Hard safety floor (`≥ 90%`, target `≥ 95%`)**; zero systematic miss on any single user or fall direction |
| **Tier 2: HIGH PRIORITY (Must Catch Reliably)** | `fall_slow_collapse`, `fall_from_sitting` | Very common in frail SG seniors: orthostatic hypotension (standing from bed/chair/toilet), hypoglycaemia, syncope, leg buckling. Lower peak `g` (can be `3.1–4.5 g`!) + prolonged floor stillness | **Full flow:** Watch voice check-in → **Urgent Telegram alert** if "help" or no reply | **Protected subclass (`≥ 85–90%`, target `≥ 92%+`)**; do NOT rely solely on extreme `> 6 g` impact thresholds |
| **Tier 3: LOW URGENCY / TIERED (`fall_get_up`)** | `fall_get_up` *(falls, immediately stands up and moves fine)* | Low immediate emergency risk, **but high preventative clinical value**: a self-recovered fall is the strongest predictor of a future injurious fall (wet bathroom floor, muscle weakness, medication side effect, or delayed head-injury symptoms) | **NO emergency Telegram alert.** Preferred: **Silent Dashboard Log** (`possible_recovered_fall`, calm amber/info tag) + optional daily/weekly caregiver summary | **Separate from primary recall!** Do NOT sacrifice 5–8 s stillness confirmation (and a 10× FA drop) just to make `fall_get_up` alarm |

### Specific Guidance on `fall_get_up`

- **Should `fall_get_up` trigger a full Telegram emergency alert?** **No.** Sending an urgent alert to an adult child on the MRT when Mum already stood up and walked back to the living room creates needless panic and accelerates alert fatigue.
- **Should `fall_get_up` be completely ignored?** **Ideally no—make it a silent Caregiver Dashboard log.** In a 2-tier confirmation pipeline, if Stages 1–3 detect a convincing fall impact + orientation change, and Stage 4 (post-impact stillness over 5–8 s) cancels the alarm because the wearer got right back up and resumed normal movement, the watch can emit a **non-urgent `recovered_fall` telemetry event** to Firestore (zero watch voice interruption, zero Telegram ping).
- **Why SG caregivers love silent dashboard logging for recovered falls:** During a weekend visit or before a polyclinic appointment, the adult child opens the dashboard, sees *"2 possible slips/recovered falls logged this week (Tue 07:15, Fri 06:40)"*, and takes preventative action—installing HDB EASE grab bars, placing anti-slip bathroom mats, checking slippers, or reviewing blood-pressure meds with the GP.
- **Evaluation consequence for `ml-engineer`:** Always report **Stay-Down Fall Recall (Tier 1 + Tier 2)** as the primary safety metric, and report **`fall_get_up` Recall / Silent-Log Capture** as a separate column. Note also that ~30% of public FallAllD/WEDA-FALL volunteers start getting up 5–8 s post-impact (`context.md` §5)—do not let public-dataset young volunteers getting off a mattress artificially veto a stillness window that saves real SG seniors from 200 FA/day!

---

## 3. Acceptable Detection Latency (`T_detect`: Impact → "Are You Okay?")

Caregivers do not experience watch detection latency in isolation—they experience the **end-to-end alert timeline**:

```
[Impact] ── T_detect (3–10 s) ──► [Watch speaks "Are you okay?"]
         ── T_checkin (~30–45 s: 7 s listen + STT/LLM + 1 retry) ──► [Telegram Alert]
         ── T_human (1–5 min: read msg, call home/helper/neighbour, or call 995)
         ── [SCDF ambulance in SG: ~8–11 min if needed]
```

### Latency Trade-Off Analysis

| Confirmation Wait (`T_detect`) | Total Impact → Telegram (Unresponsive) | Caregiver / Clinical Impact | Wearer UX Impact | False-Alarm Reduction Potential | Verdict |
|---|---|---|---|---|---|
| **3 s** *(current V2)* | ~35–48 s | Baseline | Can speak *too early* while a senior is still sliding, catching breath, or recovering from a stumble | Poor — hand motion after claps, table hits, hard sits, and stumbles hasn't cleanly differentiated yet | **Too short** as sole gate |
| **5–8 s** *(Recommended)* | ~38–53 s *(+2–5 s)* | **Clinically identical** to 3 s within a multi-minute response loop | **Feels natural & calmer** — gives a fallen senior 5 s to pause and orient before answering clearly | **High** — separates sustained floor stillness (stay-down/slow collapse) from resumed normal hand/body motion | **RECOMMENDED SWEET SPOT** |
| **10 s** *(Hard Max)* | ~42–55 s *(+7 s)* | Still acceptable clinically for borderline cases; beyond 10–12 s feels slow in usability tests and risks missing a brief pre-syncope conscious window | Slightly slow if used on an obvious hard fall, fine as a silent wait for ambiguous events | Very high for cancelling brief pauses after hard sits or bumps | **Acceptable ONLY as Tier-2 max cap** |

### Recommended Architecture: 2-Tier Confirmation State Machine

Rather than one rigid timer, caregivers strongly favour a **2-tier confirmation wait**:
- **Tier A — High-confidence obvious fall** (clear body impact + descent/orientation change + immediate stillness): confirm and speak **"Are you okay?" in `3–5 s`**.
- **Tier B — Borderline / high-FA-risk event** (moderate impact, seated-plop/table-hit/clap-like signature, or ambiguous orientation): **wait silently up to `6–8 s` (hard max `10 s`)**.
  - If wrist resumes active/upright ADL movement → **self-cancel silently** (0 watch audio, 0 Telegram alert; optionally log `recovered_fall` if impact was strong).
  - If wrist stays still / flat / low-energy → **trigger "Are you okay?"**.
- **Manual Override:** Keep the watch's manual **"NEED HELP" / SOS** trigger at **0 s detection wait** so a conscious senior experiencing dizziness, chest pain, or a very gentle slide can always summon help immediately.

---

## 4. Practical Singapore Caregiver Scenarios, Privacy & Honest Communication

### 4.1 Working Adult Child at Work (CBD / Jurong / Commuting on MRT)
- **Reality:** An adult child in Marina Bay or Jurong Industrial Estate cannot physically get to an HDB flat in Punggol or Bedok for 45–60 minutes. They act as a **remote triage coordinator**: call the senior's phone → call the helper or corridor neighbour → check the dashboard → call SCDF 995 if unresponsive.
- **What the Telegram alert MUST contain (actionable, calm, zero panic jargon):**
  1. **Clear event summary:** *"SilverGuard Check-In Alert: Possible fall detected for [Name] at 14:03 SGT."*
  2. **Voice check-in outcome & transcript:** Distinguish **"Wearer asked for help (`'痛，帮我'`)"** vs. **"No reply after 2 voice check-ins (~45 s)"** vs. **"Offline check-in timeout"**—this immediately tells the caregiver how urgently to escalate.
  3. **Post-impact stillness context:** e.g., *"No movement detected for 45 s after impact."*
  4. **One-tap Caregiver Dashboard link:** Opens straight to the emergency action card (elder phone, helper phone, corridor neighbour e.g. `#08-219`, door code / spare-key location, critical medical note such as *"On Warfarin — head knock requires hospital check"*).
  5. **Care-circle acknowledgement:** In a family Telegram group (siblings + helper), allow quick dashboard/chat acknowledgement (*"Calling Mum now"* / *"Helper checking"*) to prevent duplicate panic calls or bystander inaction.

### 4.2 Live-in Helper (MDW) in the Next Room
- **Reality:** Inside an HDB flat, the helper may be frying food under an extractor hood, washing clothes in the service yard, or downstairs at the Sheng Siong / wet market for 15 minutes.
- **Implications:**
  - The watch's spoken **"Are you okay?"** prompt should be loud and clear enough to double as a local cue in the next room, while staying calm and respectful (never a piercing hospital siren).
  - Telegram alerts in the family group should use **plain, simple English** (avoid clinical acronyms) so helpers of any nationality can immediately understand and respond (*"Possible fall — no reply. Please check on Ah Ma now."*).
  - **Low false alarms protect the employer–helper relationship:** Repeated false alerts while the helper is briefly in the kitchen cause unfair blame and workplace stress.

### 4.3 Night-Time Toilet Trips (2:00 AM – 5:00 AM)
- **Reality:** Night-time walks to the HDB bathroom are the **#1 high-risk unmonitored fall window** (dark hallway, grogginess, postural drop on standing from bed, wet bathroom tiles, locked toilet door).
- **Double-edged constraint:**
  - **Recall must stay high** even on slow bathroom collapses or low-g toilet-seat slides.
  - **Night-time false alarms are 10× more damaging than daytime ones:** A 3 AM false alarm from rolling over in bed, knocking the headboard, sitting firmly onto the toilet seat, or shaking water off hands at the sink wakes both the senior (startling them in the dark—a fall hazard itself!) and the adult child/helper. Two 3 AM false alarms in a week guarantee the senior refuses to wear the watch overnight.
- **Acoustic challenge:** Small tiled HDB bathrooms echo and running taps/flush water drown out soft voices during the 7 s check-in—meaning a night-time false watch prompt is *much* more likely to leak to Telegram.
- **Operational requirement:** Target **`< 0.1 false alarms/night`**, ensure battery lasts a full 24 h cycle (or define a reliable daytime charging routine e.g. 30–45 min during morning kopi/TV when caregiver or helper is present), and rely on the dashboard's **red "Can't see" banner** (120 s stale heartbeat) if the watch disconnects or dies before bedtime.

### 4.4 Privacy, Singapore PDPA & Honest "Not a Certified Medical Device" Framing

1. **Honest Prototype / Non-Medical-Device Disclaimer (HSA & Liability Hygiene):**
   - SilverGuard is a **polytechnic prototype wrist safety watch**, **NOT an HSA-registered or certified medical device**.
   - Every caregiver-facing touchpoint (onboarding, Telegram bot bio/alert footer, Caregiver Dashboard footer) must state plainly:
     > *"Prototype safety aid — not a certified medical device. May miss falls or trigger false alarms. Does NOT automatically contact SCDF 995 or emergency services. In a real emergency, call 995 immediately."*
   - Avoid wording like *"Emergency Dispatched"*, *"995 Alert"*, or *"Medical Guarantee"* (consistent with `context.md` §6).
2. **Singapore PDPA & Elderly Dignity:**
   - **Consent & Non-Stigmatising PMT Framing:** Present SilverGuard to the senior as a supportive independence watch (*Personal Mobility / Safety tool*) with explicit informed consent—never covert tracking.
   - **Data Minimisation & No NRIC:** Follow PDPC NRIC Advisory Guidelines strictly—use SilverGuard's internal `patient_id` (e.g., `SG-P0142`), **never NRIC/FIN** in Firestore, Telegram messages, or logs. Keep real addresses, door codes, and medication details out of git/public demos.
   - **Voice & Cloud Audio Privacy:** Retain the **event-triggered-only microphone** design (never always-on listening). Because post-fall check-in audio is processed via Cloud Run (`asia-southeast1`, Singapore region preferred) and cloud STT/LLM, disclose this clearly to both wearer and caregiver, discard raw PCM audio immediately after classification/transcription, and retain only minimal event logs/transcripts needed for care follow-up.
   - **Never Mask Disconnection:** Keep the dashboard's red **"Can't see"** banner (stale watch/server heartbeat > 120 s) prominent so caregivers never mistake a dead watch or dropped HDB Wi-Fi for *"everything is fine"*.

---

## 5. Target Metrics Table for `ml-engineer`

Use the table below as the **caregiver acceptance contract** when benchmarking candidates in `02_feature_engineering_experiments.ipynb` and `03_esp32_candidate_benchmark.ipynb`. All metrics must be measured with **strict zero-leakage person splits** (LOPO on P01–P03, 5-fold person CV on FallAllD+WEDA, held-out people on Capture-24).

| Metric | Evaluation Dataset / Slice | Current Baseline (V2 / Today) | Minimum Acceptable (Hard Floor) | Target (SG Real-World Viable) | Stretch / Ideal | Rationale |
|---|---|---|---|---|---|---|
| **Stay-Down Fall Recall *(Primary Safety KPI)*** | P01–P03 LOPO — Session B **excluding `fall_get_up`** (`fall_forward`, `backward`, `side_left`, `side_right`, `trip`, `from_sitting`, `slow_collapse`) | ~95–100% *(at unusable FA cost)* | **≥ 90%** *(no person < 85%)* | **≥ 95%** | **≥ 97–100%** | Unresponsive / stay-down falls are catastrophic; hard safety floor |
| **Slow Collapse & Chair-Slide Recall *(High-Risk Subclass)*** | P01–P03 LOPO — `fall_slow_collapse` + `fall_from_sitting` | ~92–100% | **≥ 85–90%** | **≥ 92%** | **100%** | Frail SG seniors frequently suffer low-g orthostatic slumps (`3–5 g`) |
| **`fall_get_up` Handling *(Separate KPI)*** | P01–P03 LOPO — `fall_get_up` | Alarms as full fall | **0% emergency alarm OK** *(report separately!)* | **Silent dashboard log** (`recovered_fall`) via Stage 2/3 hit + Stage 4 recovery cancel | Silent dashboard log ≥ 80%, Telegram alert 0% | Prevents panic on self-recovery while keeping preventative clinical value |
| **Public Benchmark Fall Recall** | FallAllD + WEDA-FALL (5-fold person CV) | ~88.7–93.6% | **≥ 85%** *(or ≥ 90% on stay-still subset if `T_detect > 5 s`)* | **≥ 88–90%** | **≥ 92%** | Accounts for ~30% of public-dataset volunteers rising at 5–8 s |
| **Watch-Level Real-Life False Alarms / Day *(Primary FA KPI)*** | Capture-24 held-out people (24 h real-life wear) | **~196–236 FA/day** *(unusable)* | **≤ 5.0 FA/day** *(≥ 97% cut vs baseline)* | **≤ 1.0–2.0 FA/day** | **≤ 0.5 FA/day** | Keeps wearer compliance high & prevents *paiseh* abandonment |
| **Estimated Caregiver Telegram False Alerts** | Derived from Capture-24 watch FA × 15–25% uncancelled leak | ~30–60 / day | **≤ 1.0 / day** *(pilot only)* | **≤ 1–2 / week** (`≤ 0.25 / day`) | **≤ 1–2 / month** | Threshold below which working SG caregivers keep Telegram unmuted |
| **Night-Time / Sleep False Alarms** | Capture-24 sleep/sedentary night hours (23:00–06:00) | High | **≤ 0.2 / night** | **≤ 0.05–0.1 / night** | **0 / night** | 3 AM false alarms destroy overnight wear compliance |
| **Hard Non-Fall False-Alarm Rate** | P01–P03 LOPO — Session C (`sit_hard`, `floor_sit`, `clap`, `table_hit`, `put_down`, `wave`, `stumble_recover`, `jump`, `jog`) | ~70–85% FA rate | **≤ 20% overall** (`0%` on `put_down`; `≤ 15%` on `clap`/`table_hit`/`sit_hard`) | **≤ 10% overall** | **≤ 5% overall** | Directly tests SG everyday triggers (AAC clapping, mahjong, hard sit, watch put-down) |
| **Routine Check False Alarms** | P01–P03 LOPO — Session A (`still_table`, `still_wrist`, `walk`, `arm_swing`) | 0% | **0% (0 FAs)** | **0% (0 FAs)** | **0% (0 FAs)** | Zero tolerance on normal walking, resting, or arm swinging |
| **Max Watch Confirmation Latency (`T_detect`)** | Causal post-impact buffer before speaking *"Are you okay?"* | 3 s | **≤ 10 s** *(hard cap)* | **5–8 s** *(or 2-tier: 3–5 s obvious / 6–8 s borderline)* | 4 s obvious / 7 s borderline | Clinically negligible inside ~45 s voice check-in; unlocks major FA drop |
| **End-to-End Alert Latency (`T_detect + T_checkin`)** | Impact → Telegram alert on unresponsive fall (with 1 voice retry) | ~48 s | **≤ 60 s** | **≤ 50–55 s** | **≤ 45 s** | Fast enough for helper in next room or working adult child to initiate triage |

### Decision Rule for Choosing the Winning Model (`ml-engineer` & `orchestrator`)
1. **Filter first on hard floors:** Stay-down LOPO recall `≥ 90%`, slow-collapse/chair-slide recall `≥ 85%`, Session A `0` FAs, `T_detect ≤ 10 s`, and ESP32-S3 hardware fit (flash/RAM/CPU budgets from `bme-lead`).
2. **Rank qualifying models primarily by Capture-24 real-life FA/day (lowest wins) + Session C hard non-fall rejection**, breaking ties in favour of higher stay-down & slow-collapse recall and lower flash footprint.
3. **Never choose a model with 100% `fall_get_up` recall if it doubles real-life FA/day**—prefer a 2-tier confirmation model that stays quiet (or logs silently to the dashboard) when the wearer gets back up within 5–8 s.
