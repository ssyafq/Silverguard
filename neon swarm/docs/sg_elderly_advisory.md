# Singapore Older Adult Wearer Advisory — SilverGuard Wrist PMT Safety Watch

**Author:** `sg-elderly` (Voice of Singapore Older Adults, aged 65–85+)  
**Target Device:** Waveshare ESP32-S3-Touch-AMOLED-2.06 (QMI8658 6-axis IMU @ 50 Hz, on-watch speaker/mic, 4 languages: EN / ZH / MS / TA, spoken check-in after fall)  
**Scope & Disclaimer:** Ground-truth wearer requirements, Singapore daily-living false-alarm hazards, fall post-impact dynamics, UX tolerances, and concrete ML/data guidance for `data-scientist` and `ml-engineer`. **SilverGuard is an academic BME prototype (Temasek Polytechnic), NOT an HSA-certified medical device.**

---

## Executive Summary (Top 5 Takeaways)

1. **False-alarm tolerance is the #1 adoption gate:** In Singapore's communal spaces (kopitiam, MRT, mahjong table, Active Ageing Centre), a watch that loudly asks *"Are you okay?"* causes *paiseh* (social embarrassment). **≥ 2–3 false alarms/day leads to abandonment within 48 hours.** Target **≤ 1–2 false alarms/week** (≤ 0.15–0.3 FA/day) for real adoption, and **≤ 0.5–1.0 FA/day** as an honest prototype upper bound (vs today's ~196–236 FA/day on Capture-24).
2. **SG elderly ADLs create distinct wrist-IMU traps beyond Western datasets:** *Pai da* (`拍打功`) and AAC clapping, kitchen cleaver chopping / *lesung batu* pounding, shaking water off wet hands, mahjong tile slapping (`打牌`), sudden MRT/bus pole grabs, flopping onto low HDB sofas/plastic stools (`sit_hard`), bamboo laundry poles, and *solat* / altar kneeling (`floor_sit`) all trigger 3–12 g wrist spikes.
3. **5–8 seconds is the wearer-optimal confirmation window (not 3 s):** Waiting **5–8 s** after impact before speaking *"Are you okay?"* feels calm and natural — a senior who truly fell needs 3–5 s just to catch their breath and register what happened (speaking at 3 s causes garbled speech during a gasp/groan), while 5–8 s lets the ML model cancel most active ADL false alarms. Do **not** exceed **10 s** for obvious stay-down falls, or a conscious senior on the floor will panic thinking the watch failed.
4. **Do NOT let `fall_get_up` sabotage stillness-based FA suppression:** Separate evaluation into **Stay-Down / Incapacitated Falls (critical — must catch)** vs **`fall_get_up` (secondary — silent log / Tier-2 check)**. A **2-tier confirmation state machine** (Tier 1: ~5–6 s voice prompt for high-confidence impact + stillness; Tier 2: silent wait to 8–10 s to auto-cancel if the wearer gets up and walks away normally) protects safety *and* dignity.
5. **Protect low-g slow falls & frail-senior reality:** Slow collapses (`fall_slow_collapse`) from dizziness/postural hypotension and chair/bed slides (`fall_from_sitting`) produce modest peaks (3.1–4.5 g in P01–P03) and small drop heights — do **not** suppress false alarms by simply raising the Stage-1 acceleration threshold above ~2.5–3.0 g.

---

## 1. High-Risk Singapore Daily Activities (Wrist-IMU False-Alarm Traps)

Most SG seniors wear a watch on the **non-dominant (left) wrist**, which slightly reduces one-handed dominant-arm shocks, **but** two-handed activities, bracing movements, and whole-body plops still generate large shocks on either wrist. Below are the highest-frequency SG daily triggers mapped to IMU physics and existing P01–P03 Session C proxies.

| SG Context & Daily Activity | Typical Wrist-IMU Signature | Closest P01–P03 Proxy | Key Signal That Separates It From a Real Fall |
|---|---|---|---|
| **HDB Kitchen: Cleaver chopping (`菜刀`), pounding *rempah*/*sambal* (*lesung batu*), cracking crab/bones** | Sharp, narrow 4–12 g shock spikes; **repetitive rhythmic bursts** (0.3–1.5 s apart); upright torso | `table_hit` / `clap` | Narrow pulse width, high crest factor, **multi-burst periodicity** before/after, continued upright hand motion at 3–8 s |
| **Washing hands & forcefully shaking water off over sink/toilet** | Very high wrist whip (5–10 g) + **extreme gyro angular velocity** (`> 400 °/s`); 2–4 rapid shakes | `wave` | Pure distal wrist whip (zero trunk free-fall/descent), multi-burst oscillation, immediate return to normal standing/walking |
| **Mahjong (`洗牌` shuffling & `打牌` / `碰` tile slapping on hard table); Chinese chess (`象棋`); slamming kopi mug** | Crisp single 5–10 g impulse onto hard surface; **WARNING: followed by seated stillness!** | `table_hit` | Ultra-sharp 1–3 sample impact width, **no pre-impact free-fall or downward trunk drop**, minimal whole-body momentum transfer (`impact_dv`), subtle hand micro-motion resumes within 5–8 s |
| **AAC / Void-Deck Morning Exercise: Clapping (`拍手操`), *Pai Da* (`拍打功` slapping arms/knees), *Qigong* arm-swing (`甩手功`), chair Zumba** | Repeated 4–9 g spikes over 10–60+ s; high rhythmic gyro & accel energy | `clap`, `arm_swing`, `jog` | **Strong multi-burst repetition** + elevated 30 s activity context (light/moderate-vigorous) both before *and* after the spike |
| **MRT / SBS / SMRT Bus: Sudden pole/handgrip grab on harsh braking; brisk EZ-Link card tap; hoisting market trolley up bus step** | Single abrupt 3–8 g jolt + rapid arm raise + **standing stillness** while holding pole | `stumble_recover`, `table_hit` | Arm moves **upward/forward** (not sustained downward drop), low-frequency vehicle vibration (~1–3 Hz) continues, no horizontal floor posture |
| **HDB Living Room / Kopitiam: Flopping onto low sofa, firm mattress, or plastic stool (weak knees/quads)** | **HARDEST CONFOUNDER:** 2.8–8.5 g downward deceleration + **prolonged post-impact stillness** (watching TV / resting) | `sit_hard` | Shorter drop (~0.15–0.30 m), controlled/braced descent vs chaotic tumble, lower gyro spin & gentler impact-to-still transition; requires careful feature separation from `fall_from_sitting` |
| **HDB Laundry & Chores: Lifting/banging bamboo laundry poles (`竹竿`), snapping wet clothes/sheets, wringing mops, slamming HDB metal gate** | Sudden 4–9 g overhead whip or horizontal shock; brief pause then continued chore motion | `wave`, `table_hit` | Overhead/upward pre-spike trajectory, brief or zero post-impact stillness (wearer keeps hanging/folding within 3–8 s) |
| **Slapping mosquitoes / cockroaches; patting grandchildren's backs; burping babies** | Single sharp slap (6–10 g) or rhythmic gentle-to-firm pats (2.5–5 g) | `clap`, `table_hit` | Ultra-narrow impulse (slap) or periodic bursts (patting), zero downward trunk drop, immediate resumed hand use |
| **Religious Practice: *Solat* (standing → *ruku'* → *sujud* kneeling/prostration on mat) or kneeling at Buddhist/Taoist home altar** | Controlled descent to floor level + **5–15 s of genuine stillness** | `floor_sit` | Smooth, controlled low-jerk descent (typically < 2.5–3.0 g unless knees/hands drop firmly); no chaotic pre-impact spike or high-jerk floor slam |
| **Taking watch off before shower / bedtime charging** | Brief 2.0–3.5 g tap on wooden bedside table followed by **complete 0-motion stillness** (`still_std_g ≈ 0`) | `put_down` | Very low peak g, near-zero gyro energy & `impact_dv`, **unnaturally dead-flat stillness** (`still_std_g < 0.005 g`, flatter than a breathing human wrist!) |

> **Gap Alert for `data-scientist`:** Current P01–P03 Session C covers `sit_hard`, `floor_sit`, `clap`, `table_hit`, `put_down`, `wave`, `stumble_recover`, `jump`, `jog`, which map reasonably well to several traps above — **but** high-frequency SG elderly motions like *hand-shaking water dry*, *cleaver chopping*, *mahjong slapping + seated rest*, *MRT braking grab*, and *solat kneeling* are not yet explicitly recorded. Capture-24 real-life daily wear (151 adults, ~2,510 h) is therefore **essential** as an unbiased proxy for everyday wrist shocks, while flagging these SG-specific ADLs for future Obj 4 validation.

---

## 2. High-Risk Singapore Fall Scenarios & the 3–15 s Post-Impact Window

### 2.1 Highest-Risk SG Fall Scenarios

| Fall Scenario | SG Context & Frequency | Biomechanical / IMU Profile | Critical Detection Risk |
|---|---|---|---|
| **1. Wet HDB Toilet / Bathroom Slip** | #1 severe indoor fall site. Smooth/soapy ceramic tiles, wet slippers, older HDB 5–10 cm bathroom entrance kerb. Frequently occurs during **2–5 AM night-time toilet trips** (dim light, groggy, barefoot/slippers) or dry-adjacent washing/wudu when watch is still worn. | Rapid slip → high-energy hard-tile impact (5–14 g) — often backward onto tailbone/head or sideways onto hip. High gyro rotation + sharp stop. | High risk of head injury or hip fracture; wearer may be stunned, silent, or unable to reach the bathroom door/pull-cord. **Must NEVER miss.** |
| **2. Slow Slump / Collapse (Syncope, Orthostatic Hypotension, Hypoglycaemia, Heat)** | Very common in SG seniors on blood-pressure / diabetes meds (polypharmacy), standing up too fast from bed/toilet/kopitiam chair, or feeling faint in humid weather. | Knees buckle; senior slides down HDB wall, kitchen counter, or bed edge. **Low-to-moderate peak g (2.8–5.5 g)**, weak or absent free-fall phase, prolonged slump stillness. (`fall_slow_collapse`) | **Easily lost** if Stage-1 threshold is raised too high or if model over-relies on dramatic free-fall / huge impact spikes. |
| **3. HDB Kerb / Threshold / Wet-Market Trip** | Tripping over older HDB toilet kerbs, loose living-room floor mats, clutter/cords, uneven void-deck aprons, or wet-market drainage grates. | Forward stumble → reflexive outstretched-hand catch (FOOSH) → secondary torso impact. Large wrist spike (6–12 g) + strong wrist turn (`fall_trip`, `fall_forward`). | High wrist fracture risk; wearer often **clutches injured wrist or tries to push up** during 2–6 s after impact (not 100% motionless!). |
| **4. Bed / Low Chair / Plastic Stool / Toilet Slide** | Sliding off a soft bed edge at night, tipping a lightweight plastic kopitiam stool, or losing balance standing up from a low toilet/chair. | Short drop height (0.4–0.6 m), modest `v_down_gyro` and `drop_gyro_m`, peak g can be **3.1–4.5 g** (`fall_from_sitting`), followed by inability to stand up. | **Overlaps with `sit_hard`** in peak g and short drop height — must distinguish via post-impact trajectory/orientation/impact dynamics, not crude g-cutoffs. |

### 2.2 What Actually Happens 3–15 Seconds *After* Impact

A major limitation of public fall datasets (FallAllD, WEDA-FALL) is that young volunteers fall onto soft mattresses and **30% start getting up within 5–8 s** (`context.md` §5). Real older adults on hard HDB floors behave very differently across four post-impact trajectories:

- **0–2 s (Impact & Reflex):** Primary impact, possible secondary roll/rebound, involuntary gasp or groan (*"Aiyah!"*). **Do not evaluate stillness or start speech recognition here.**
- **2–5 s (Stunned Freeze vs Painful Bracing):**
  - *Unconscious / fainted:* Immediately still.
  - *Conscious & hurt (hip/wrist/knee pain):* Often **briefly moves** during 2–5 s — grabbing a painful limb, pushing off the floor once, reaching for spectacles or a grab bar — before realizing they cannot stand. **Implication:** Requiring dead-flat zero motion at 1.5–3.0 s (`still_std_g ≈ 0`) will falsely reject painful conscious falls!
- **5–10 s (The Golden Separation Window):**
  - **Incapacitated / Stay-Down Fall:** Remains on the floor — either still, or showing only slow, weak, non-periodic shifting/struggling (low average accel variance, no walking cadence).
  - **Struggling to Get Up ("Stuck on Floor"):** Slow, high-effort pushes (1.1–1.8 g) interspersed with pauses — looks *nothing* like brisk walking, jogging, clapping, or normal kitchen work.
  - **Minor Tumble & Self-Recovery (`fall_get_up`):** Senior catches breath, pushes up via furniture, and resumes upright standing/walking within ~6–12 s.
  - **Daily-Living False Alarms:** By 5–8 s after a sharp wrist jolt (`clap`, `wave`, `chopping`, `laundry`, `MRT grab`, `stumble_recover`), the wearer has either continued rhythmic activity or resumed normal upright hand motion.
- **10–15 s+ (Emotional & Clinical Window):**
  - A conscious, shaken senior on a wet bathroom floor who hears **nothing** for >10 s begins to worry (*"Why didn't it talk? Is the battery dead?"*) and may try an unsafe solo climb to reach a phone.
  - Conversely, hearing a warm, clear voice at **5–8 s** (*"Are you okay? / 你还好吗？ / Anda okay? / நீங்கள் நலமாக இருக்கிறீர்களா?"*) feels timely, calm, and reassuring — giving them a moment to catch their breath so their spoken reply is intelligible to cloud STT.

---

## 3. Wearer Tolerance & UX Constraints (SG Ah Gong / Ah Ma Reality)

### 3.1 False-Alarm Abandonment Threshold ("The Drawer Cliff")

Older adults in Singapore value independence and strongly dislike causing a scene (*paiseh*) in public or worrying their working children unnecessarily. Every false *"Are you okay?"* voice prompt — **even if the wearer cancels it before Telegram fires** — carries social and emotional cost.

| Real-Life Watch Prompt Rate | Wearer Behavioral Outcome (SG 65–85+) | Verdict |
|---|---|---|
| **≥ 2–3 false alarms / day** (or today's ~196–236/day on Capture-24) | Immediate frustration & embarrassment at kopitiam / AAC / home; **watch removed and abandoned in a drawer within 24–48 hours.** | **Unusable** |
| **~1 false alarm / day (5–7 / week)** | Tolerated briefly during a 1–2 week pilot if cancelling is effortless, **but chronic annoyance causes progressive non-wear** (taking it off while cooking, exercising, or going out — leaving them unprotected). | **Prototype Ceiling Only (Not Adoption-Ready)** |
| **≤ 1–2 false alarms / week (≤ 0.15–0.30 FA / day)** | Perceived as an occasional understandable quirk ("*oh, I hit the table too hard lah*"); senior keeps wearing it daily. | **Target for Real-World Adoption** |

> **UX Recommendation (Obj 1 / Obj 3 — Low-Stigma Public Cancel):** Before blasting loud audio *"Are you okay?"* in a quiet MRT carriage or kopitiam, use a **2-second gentle vibration + soft chime + large green "I'M OK" button** on screen (or trigger voice immediately only if no tap / high-confidence fall). A silent haptic pre-cue lets a conscious wearer cancel a borderline false alarm discreetly without *paiseh*.

### 3.2 Acceptable Post-Impact Wait Time Before Voice Check-In

| Wait Time After Impact | Wearer Experience (Real Fall) | False-Alarm Impact | Verdict |
|---|---|---|---|
| **3 s** (current V2) | Often **too abrupt** — speaks while senior is still mid-gasp, rolling, or groaning (hurts STT comprehension) AND fires before a stumble recovery finishes. | High false-alarm rate (3 s is too short to distinguish sustained post-fall stillness from brief pauses). | **Too Early for Default** |
| **5–8 s** | **Ideal sweet spot.** Feels calm, natural, and responsive. Senior has caught their breath and can clearly say *"Help"* / *"I'm okay"*. Adds only 2–5 s to an already ~35–50 s end-to-end Telegram escalation flow. | Unlocks much stronger post-impact stillness & recovery discrimination (cuts active-ADL false alarms substantially). | **RECOMMENDED (Primary = 5–6 s; Tier-2 max = 8–10 s)** |
| **10 s+** | Noticeable silence after a hard fall; a frightened conscious senior may panic or attempt a risky crawl to the phone. | Diminishing returns beyond ~8–10 s for single-event classification. | **Max Hard Cap (Borderline Tier-2 Only)** |

### 3.3 Battery Life & Charging Habits

- **Hard Minimum:** **≥ 18–24 hours (1 full waking day + overnight margin)** on a single charge. If the watch dies before dinner (e.g., 8–10 h), seniors will stop trusting it.
- **Target for Overnight Bathroom Protection:** **48–72 hours (2–3 days)** so seniors can wear it overnight for **2–5 AM HDB toilet trips** and charge during a predictable seated routine (e.g., 45–60 min while watching evening Channel 8/Suria/Vasantham news or bathing), forgiving an occasional missed charge.
- **ML/Firmware Power Implication:** Every false alarm wakes the 2.06" AMOLED screen, speaker codec (ES8311), mic ADC (ES7210), and Wi-Fi HTTPS upload — burning disproportionate battery. Cutting false alarms directly extends battery life! Keep continuous 50 Hz IMU + on-device inference lightweight (`< 5 ms` per 0.5 s tick) so the MCU stays mostly low-power.

### 3.4 Non-Stigmatizing PMT Framing, Accessibility & Honest Disclaimer

- **Non-stigmatizing identity:** Never market or describe SilverGuard as a "panic button" or "old-folks medical tracker." Present it as an **everyday modern smartwatch** (large clear time display, daily activity/step awareness, and quiet *"peace of mind so your children don't keep calling to check on you"*).
- **Senior-friendly multimodal UX (4 languages: EN / ZH / MS / TA):**
  - **Voice first:** Many seniors aged 75+ have presbyopia (*lao hua yan*), cataracts, or limited literacy in English; spoken prompts must be warm, slow, and clear, and cloud NLU must gracefully accept colloquial SG replies (*"okay lah"*, *"没事"*, *"没关系"*, *"tak apa"*, *"saya okay"*, *"பரவாயில்லை"*). Note that some seniors speak Hokkien/Teochew/Cantonese/Malay-mixed Singlish — if STT returns low-confidence speech or silence, the fallback big touchscreen buttons are vital.
  - **Touchscreen buttons:** Oversized, high-contrast **"I'M OK" (Green)** and **"NEED HELP" (Red)** targets with large font/icons for stiff or shaky fingers.
- **Honest Prototype Framing:** Clearly inform seniors and families that SilverGuard is a **polytechnic BME student prototype, NOT an HSA-certified medical device**, does not auto-dial 995/SCDF, and complements (never replaces) home safety measures like HDB EASE grab bars and anti-slip toilet tiles.

---

## 4. Concrete Recommendations for `data-scientist` & `ml-engineer`

### 4.1 How to Handle `fall_get_up` (Do NOT Treat Identically to Stay-Down Falls)

From both a senior's dignity and a clinical risk lens:
- A `fall_get_up` (person falls, then stands up fine within seconds) is **clinically noteworthy** (indicates balance decline/fall risk) **but is NOT a loud emergency** if the senior immediately stands and walks off safely.
- **Crucial ML pitfall (`context.md` §5):** In FallAllD/WEDA-FALL, ~30% of staged falls have young volunteers getting up at 5–8 s, which previously made longer post-impact windows look like they "lost recall." In reality, **optimizing for stay-down/incapacitated falls is what saves lives.**
- **Actionable split:**
  1. **`data-scientist`:** In `ns_data.py` and `01_data_audit_eda.ipynb`, report metrics **separately** for:
     - **Stay-Down Falls (Primary / Critical):** `fall_forward`, `fall_backward`, `fall_side_left`, `fall_side_right`, `fall_trip`, `fall_from_sitting`, `fall_slow_collapse` (20–21 trials across P01–P03).
     - **Quick-Recovery Falls (Secondary):** `fall_get_up` (3 trials across P01–P03).
     - Explicitly inspect FallAllD/WEDA-FALL post-impact motion at 3–8 s to quantify how many public "falls" are actually volunteer `fall_get_up` artefacts!
  2. **`ml-engineer`:** Implement a **2-Tier Confirmation State Machine** instead of a single rigid 3 s cutoff:
     - **Tier 1 (High-Confidence Stay-Down Fall → Trigger at 5–6 s):** High Stage-2 + physics fall score AND post-impact stillness / low-energy struggle from +1.5 s to +5.5 s → speak *"Are you okay?"* promptly at **~5.5–6.0 s**.
     - **Tier 2 (Borderline / Ambiguous Impact → Silent Extend to 8–10 s):** Moderate score OR significant movement at 3–5 s (covers `sit_hard`, `clap`, `stumble_recover`, `table_hit`, and `fall_get_up`). Keep monitoring silently up to **8–10 s**:
       - If wearer clearly resumes continuous normal motion / upright activity → **auto-cancel voice prompt** (for high-impact recovery like `fall_get_up`, optionally send a **silent dashboard-only log** *"possible stumble / quick recovery"* with zero watch audio and zero Telegram alarm!).
       - If wearer remains still/slumped or weakly struggling at 8–10 s → trigger the voice check-in.

### 4.2 High-Value Discriminating Features to Prioritize (SG ADL-Driven)

| Confounder Family (SG ADLs) | Recommended Causal 50 Hz Wrist-IMU Features (Axis-Free!) | Why It Works Biomechanically |
|---|---|---|
| **Clapping, *pai da*, chopping, hand-shaking dry, jogging, *qigong* arm-swing** | **Multi-burst / spike count** in `[-2.5 s, +5.0 s]`, **inter-burst periodicity**, and **30 s activity-level context** (already on watch!) | True falls are isolated impact events (1 primary shock + optional 1 quick bounce within <0.8 s), not repeated spikes across several seconds. |
| **Mahjong tile slap, `table_hit`, mosquito slap, EZ-Link tap** | **Impact pulse width** (samples above 1.8 g / 2.5 g), **crest factor** (`peak_g / rms`), **unclipped peak g vs `impact_dv` ratio**, and **pre-impact descent / weightlessness** | Hard distal wrist slaps are ultra-brief (20–60 ms) with high peak g but low total body momentum change (`impact_dv`) and zero trunk drop. |
| **`sit_hard` (plopping onto HDB sofa/stool) vs `fall_from_sitting` / `fall_slow_collapse`** | **Pre-impact jerk/control**, **gyro energy & peak angular speed around impact**, **post-impact orientation change stability** (3 s vs 6–8 s), and **ratio of post-impact micro-adjustment** | **Do NOT raise Stage-1 peak g above ~2.5–2.8 g** (P01–P03 real falls dip to 3.11–3.39 g!). Use waveform shape, rotational energy, and 5–8 s post-impact confirmation instead. |
| **`put_down` (removing watch before shower/sleep)** | **Dead-still floor** (`still_std_g < 0.005–0.01 g` + near-zero gyro `< 2–3 °/s`) + low `impact_dv` | A watch lying on a wooden table is unnaturally quieter than a living, breathing human wrist (which has subtle respiratory/tremor micro-motion). |
| **Left vs Right Wrist Wear (P01/P02 = R, P03 = L)** | **Strictly axis-free features** (`|a|`, `|g|`, orientation angle change, gyro-tracked vertical projection) | SG seniors wear watches on either wrist (mostly left); signed raw axis features will fail LOPO and real deployment. |

### 4.3 Wearer-Centric Success Criteria Summary (For `orchestrator` & `ml-engineer`)

- **Stay-Down Fall Recall (Primary):** Maximize — target **≥ 95% (ideally ~100%) on P01–P03 stay-down LOPO** and **≥ 90% on FallAllD+WEDA stay-down CV**, explicitly checking `fall_slow_collapse` and `fall_from_sitting`.
- **Real-Life Daily False Alarms (Capture-24 held-out folds):** Drive down aggressively from ~196–236 FA/day toward **≤ 0.5–1.0 FA/day** (prototype target) and ideally **≤ 0.3 FA/day (~2/week)** (adoption target), alongside sharp reductions on P01–P03 Session C hard non-falls (`clap`, `table_hit`, `wave`, `sit_hard`, `jog`, `jump`).
- **Confirmation Latency:** **5–6 s** for high-confidence stay-down falls; **≤ 8–10 s** maximum for Tier-2 borderline confirmation.
- **No Unclipped-vs-Clipped Leakage:** Remember QMI8658 runs at ±16 g natively (whereas WEDA-FALL clips at ±4 g) — any unclipped feature (`> 4 g`) must be validated strictly on own-watch LOPO and never used as a dataset-ID shortcut.
