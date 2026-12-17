// fall_c3.h: the C3 fall pipeline (Neon Swarm, "Dual-Branch 6-DoF Learned 2-Tier, +5/+8 s"), plain C so the same
// file is tested on the laptop.
//
//   stage 1   peak |a| (each axis clipped to +-4 g) above 2.5 g in the newest 2.5 s           (same as V2)
//   stage 2   XGBoost (100 trees) on the 8 accel features of that window -> candidate      (C3's own model)
//   tier 1    5.0 s after the spike: model A (accel) scores it.
//               A >= FC3_THR_HIGH and dead still 1.5-5 s          -> ALARM at +5 s
//               otherwise                                         -> wait for tier 2
//   tier 2    8.0 s after the spike: models B (accel) and C (accel + gyro), blended 0.55 B + 0.45 C.
//               A >= FC3_THR_REJECT, blend >= FC3_THR_T2 and still 3-8 s (no walking rhythm, wrist not turned)
//                                                                 -> ALARM at +8 s
//               otherwise, a hard isolated impact followed by movement -> RECOVERED (silent log, no alarm)
//               otherwise                                         -> nothing
//
// Python twin: "neon swarm/ns_models.py" extract_rich_features() + apply_two_tier_fsm(), settings frozen from
// "neon swarm/03_esp32_candidate_benchmark.ipynb". Models + test vectors: fall_c3_model.h, fall_c3_test_vectors.h,
// written by "neon swarm/export_c3.py", which also compiles this file on the laptop and compares it with Python.
//
// Inputs are in the model's axes (watch_setup.h to_model_frame): accel in g with EACH AXIS CLIPPED TO +-4 g (as in
// training), gyro in deg/s with its bias removed. A slice is FC3_LEN samples from 5.0 s before the spike; the spike is
// sample FC3_PRE. `first` = the first valid sample (> 0 when the data since the last gap is shorter than 5 s).
// `n` = how many samples of the slice exist yet: FC3_T1_N at tier 1, FC3_LEN at tier 2. A feature whose window isn't
// there yet is NaN (tier 1's model only uses features that are complete at +5 s).
// gyro_sign: the gyro's rotation sign on this watch (fall_v2.h, measured at calibration). 0 = not measured yet: the
// three "up"-tracking features are then missing (NaN), which the trees handle with their default branch.
#ifndef FALL_C3_H
#define FALL_C3_H

#include <math.h>
#include <stdint.h>

#include "fall_c3_model.h"

#define FC3_FS      50
#define FC3_G       9.81f
#define FC3_PRE     250                  // slice starts 5.0 s before the spike
#define FC3_LEN     (FC3_PRE + 400)      // ... and ends 8.0 s after it (tier 2)
#define FC3_T1_N    (FC3_PRE + 250)      // tier 1 decides 5.0 s after it
#define FC3_NF      31

// feature order = fall_c3_model.h (model A uses 0-15, B 0-20, C 0-29; 30 is for the tier 1 stillness check only)
enum {
  FC3_F_STILL_STD_G, FC3_F_MOVING_FRAC, FC3_F_STILL_STD_15_5S, FC3_F_MOVING_FRAC_15_5S, FC3_F_IMPACT_DV, FC3_F_TURN,
  FC3_F_SCORE, FC3_F_BURSTS_BEFORE_3S, FC3_F_BURSTS_AFTER_3S, FC3_F_BURSTS_18G_PRE5S, FC3_F_BURSTS_18G_POST5S,
  FC3_F_ACF_MAX_PREPOST, FC3_F_PEAK_DOMINANCE_3S, FC3_F_EFF_IMPACT_DUR_S, FC3_F_IMPACT_WIDTH_2G_MS, FC3_F_REBOUND_RATIO,
  FC3_F_STILL_STD_3_8S, FC3_F_MOVING_FRAC_3_8S, FC3_F_POST_ORIENT_DRIFT_3_8S, FC3_F_POST_STEP_ACF_3_8S,
  FC3_F_POST_GAIT_GOERTZEL_3_8S,
  FC3_F_V_DOWN_ROD, FC3_F_DROP_ROD_M, FC3_F_VERT_HORIZ_ENERGY_RATIO, FC3_F_GYRO_AFTER_DPS, FC3_F_GYRO_AFTER_15_5S,
  FC3_F_GYRO_AFTER_3_8S, FC3_F_GYRO_PATH_POST3S, FC3_F_ROT_IMPULSE, FC3_F_GYRO_IMP_TO_POST_RATIO,
  FC3_F_BURSTS_25G_POST5S
};

// verdicts
enum { FC3_NONE = 0, FC3_ALARM_T1 = 1, FC3_ALARM_T2 = 2, FC3_RECOVERED = 3, FC3_WAIT = 4 };

// ---------------------------------------------------------------- trees (XGBoost: left if x < split, NaN -> missing)
static float fc3_margin(const int8_t* feat, const float* val, const uint16_t* left, const uint16_t* right,
                        const uint16_t* miss, const uint16_t* roots, int n_trees, float base, const float* x) {
  float m = base;
  for (int t = 0; t < n_trees; t++) {
    uint16_t n = roots[t];
    while (feat[n] >= 0) {
      float v = x[feat[n]];
      n = isnan(v) ? miss[n] : (v < val[n] ? left[n] : right[n]);
    }
    m += val[n];
  }
  return m;
}

static float fc3_sigmoid(float m) { return 1.0f / (1.0f + expf(-m)); }

#define FC3_PROBA(tag, x) fc3_sigmoid(fc3_margin(FC3_##tag##_FEAT, FC3_##tag##_VAL, FC3_##tag##_LEFT, \
    FC3_##tag##_RIGHT, FC3_##tag##_MISS, FC3_##tag##_ROOT, FC3_##tag##_N_TREES, FC3_##tag##_BASE, x))

// stage 2: the 8 accel features of the 2.5 s window (fall_features.h order)
static float fc3_stage2_proba(const float* f8) { return FC3_PROBA(S2, f8); }
static float fc3_proba_a(const float* F) { return FC3_PROBA(A, F); }
static float fc3_proba_b(const float* F) { return FC3_PROBA(B, F); }
static float fc3_proba_c(const float* F) { return FC3_PROBA(C, F); }

// ---------------------------------------------------------------- helpers (ns_data.py / ns_models.py twins)
static float fc3_norm(const float* v) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

static float fc3_angle(const float* u, const float* w) {       // degrees; 180 if either is ~0 (gyro_common._angle)
  float nu = fc3_norm(u), nw = fc3_norm(w);
  if (nu < 1e-6f || nw < 1e-6f) return 180.0f;
  float c = (u[0] * w[0] + u[1] * w[1] + u[2] * w[2]) / (nu * nw);
  if (c > 1) c = 1;
  if (c < -1) c = -1;
  return acosf(c) * 57.29578f;
}

static void fc3_sum3(const float a[][3], int lo, int hi, float* s) {
  s[0] = s[1] = s[2] = 0;
  for (int t = lo; t < hi; t++) { s[0] += a[t][0]; s[1] += a[t][1]; s[2] += a[t][2]; }
}

// distinct spikes above thr, at least 10 samples (0.2 s) apart (count_bursts)
static float fc3_bursts(const float* am, int lo, int hi, int first, int n, float thr) {
  if (lo < first) lo = first;
  if (hi > n) hi = n;
  int count = 0, last = 0;
  for (int t = lo; t < hi; t++) {
    if (am[t] > thr) {
      if (count == 0 || t - last >= 10) { count++; last = t; }
    }
  }
  return (float)count;
}

// population std and fraction of samples with | |a| - 1 g | > 0.1 g (two passes, as numpy)
static void fc3_still(const float* am, int lo, int hi, float* std_out, float* moving_out) {
  int n = hi - lo, moving = 0;
  float s = 0, ss = 0;
  for (int t = lo; t < hi; t++) { s += am[t]; if (fabsf(am[t] - 1.0f) > 0.1f) moving++; }
  float mean = s / n;
  for (int t = lo; t < hi; t++) { float d = am[t] - mean; ss += d * d; }
  *std_out = sqrtf(ss / n);
  *moving_out = (float)moving / n;
}

static float fc3_mean(const float* x, int lo, int hi) {
  float s = 0;
  for (int t = lo; t < hi; t++) s += x[t];
  return s / (hi - lo);
}

// max normalized autocorrelation over lags min_lag..max_lag (max_norm_acf)
static float fc3_acf(const float* x, int len, int min_lag, int max_lag) {
  static float xc[300];
  if (len <= min_lag + 4 || len > 300) return NAN;
  float mean = 0;
  for (int i = 0; i < len; i++) mean += x[i];
  mean /= len;
  float denom = 0;
  for (int i = 0; i < len; i++) { xc[i] = x[i] - mean; denom += xc[i] * xc[i]; }
  if (denom < 1e-6f) return 0.0f;
  int hi = max_lag < len - 2 ? max_lag : len - 2;
  float best = 0.0f;
  for (int lag = min_lag; lag <= hi; lag++) {
    float s = 0;
    for (int i = 0; i + lag < len; i++) s += xc[i] * xc[i + lag];
    if (s / denom > best) best = s / denom;
  }
  return best;
}

// band power at walking cadence 1.2 / 1.6 / 2.0 / 2.4 Hz, divided by N^2 (goertzel_gait_power)
static float fc3_goertzel(const float* x, int len) {
  if (len < 25) return NAN;
  static const float FREQ[4] = {1.2f, 1.6f, 2.0f, 2.4f};
  float mean = 0;
  for (int i = 0; i < len; i++) mean += x[i];
  mean /= len;
  float total = 0;
  for (int k = 0; k < 4; k++) {
    float coeff = 2.0f * cosf(2.0f * 3.14159265f * FREQ[k] / FC3_FS);
    float s1 = 0, s2 = 0;
    for (int i = 0; i < len; i++) { float s0 = (x[i] - mean) + coeff * s1 - s2; s2 = s1; s1 = s0; }
    float p = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    total += (p > 0 ? p : 0) / ((float)len * len);
  }
  return total;
}

// width (ms) of the run around the spike where |a| >= thr, at most 25 samples each side (_contiguous_width_ms)
static float fc3_width_ms(const float* am, int pk, float thr, int first, int n) {
  if (am[pk] < thr) return 0.0f;
  int lo = pk - 25 > first ? pk - 25 : first, hi = pk + 25 < n - 1 ? pk + 25 : n - 1;
  int l = pk, r = pk;
  while (l > lo && am[l - 1] >= thr) l--;
  while (r < hi && am[r + 1] >= thr) r++;
  return (float)(r - l + 1) * (1000.0f / FC3_FS);
}

// exact rotation of a room-fixed "up" through the wrist's turn: du/dt = -w x u (track_up_rodrigues; ups[t] before step t)
static void fc3_track_up(const float* up0, const float gyr[][3], int len, int sign, float ups[][3]) {
  const float k = 0.01745329252f * (float)sign / FC3_FS;
  float u[3] = {up0[0], up0[1], up0[2]};
  for (int t = 0; t < len; t++) {
    ups[t][0] = u[0]; ups[t][1] = u[1]; ups[t][2] = u[2];
    float rx = -gyr[t][0] * k, ry = -gyr[t][1] * k, rz = -gyr[t][2] * k;
    float th = sqrtf(rx * rx + ry * ry + rz * rz);
    if (th > 1e-7f) {
      float kx = rx / th, ky = ry / th, kz = rz / th, ct = cosf(th), st = sinf(th), omc = 1.0f - ct;
      float cx = ky * u[2] - kz * u[1], cy = kz * u[0] - kx * u[2], cz = kx * u[1] - ky * u[0];
      float dot = kx * u[0] + ky * u[1] + kz * u[2];
      float nx = u[0] * ct + cx * st + kx * dot * omc;
      float ny = u[1] * ct + cy * st + ky * dot * omc;
      float nz = u[2] * ct + cz * st + kz * dot * omc;
      float nn = sqrtf(nx * nx + ny * ny + nz * nz);
      if (nn > 1e-9f) { nx /= nn; ny /= nn; nz /= nn; }
      u[0] = nx; u[1] = ny; u[2] = nz;
    }
  }
}

// ---------------------------------------------------------------- all features of one candidate
static void fc3_features(const float acc[][3], const float gyr[][3], int first, int n, int gyro_sign, float score,
                         float F[FC3_NF]) {
  static float am[FC3_LEN], gm[FC3_LEN];
  const int imp = FC3_PRE;
  for (int i = 0; i < FC3_NF; i++) F[i] = NAN;
  for (int t = 0; t < n; t++) { am[t] = fc3_norm(acc[t]); gm[t] = fc3_norm(gyr[t]); }
  F[FC3_F_SCORE] = score;

  // stillness and rotation after the spike: 1.5-3 s, 1.5-5 s, 3-8 s
  if (imp + 150 <= n) {
    fc3_still(am, imp + 75, imp + 150, &F[FC3_F_STILL_STD_G], &F[FC3_F_MOVING_FRAC]);
    F[FC3_F_GYRO_AFTER_DPS] = fc3_mean(gm, imp + 75, imp + 150);
    F[FC3_F_GYRO_PATH_POST3S] = fc3_mean(gm, imp + 20, imp + 150) * 130.0f / FC3_FS;
    F[FC3_F_BURSTS_AFTER_3S] = fc3_bursts(am, imp + 15, imp + 150, first, n, 2.5f);
  }
  if (imp + 250 <= n) {
    fc3_still(am, imp + 75, imp + 250, &F[FC3_F_STILL_STD_15_5S], &F[FC3_F_MOVING_FRAC_15_5S]);
    F[FC3_F_GYRO_AFTER_15_5S] = fc3_mean(gm, imp + 75, imp + 250);
    F[FC3_F_BURSTS_18G_POST5S] = fc3_bursts(am, imp + 15, imp + 250, first, n, 1.8f);
    F[FC3_F_BURSTS_25G_POST5S] = fc3_bursts(am, imp + 15, imp + 250, first, n, 2.5f);
  }
  if (imp + 400 <= n) {
    fc3_still(am, imp + 150, imp + 400, &F[FC3_F_STILL_STD_3_8S], &F[FC3_F_MOVING_FRAC_3_8S]);
    F[FC3_F_GYRO_AFTER_3_8S] = fc3_mean(gm, imp + 150, imp + 400);
    F[FC3_F_POST_STEP_ACF_3_8S] = fc3_acf(am + imp + 150, 250, 18, 38);
    F[FC3_F_POST_GAIT_GOERTZEL_3_8S] = fc3_goertzel(am + imp + 150, 250);
    float ge[3], gl[3];
    fc3_sum3(acc, imp + 75, imp + 150, ge);
    fc3_sum3(acc, imp + 250, imp + 400, gl);
    F[FC3_F_POST_ORIENT_DRIFT_3_8S] = fc3_angle(ge, gl);
  }

  // bursts before the spike (clapping, table hits come in trains; a fall comes alone)
  F[FC3_F_BURSTS_BEFORE_3S] = fc3_bursts(am, imp - 150, imp - 10, first, n, 2.5f);
  F[FC3_F_BURSTS_18G_PRE5S] = fc3_bursts(am, imp - 250, imp - 10, first, n, 1.8f);

  // the impact itself: momentum change, peak, width, rebound
  if (imp - 5 >= first && imp + 10 <= n) {
    float s = 0, pk = 0;
    for (int t = imp - 5; t < imp + 10; t++) { float d = am[t] - 1.0f; if (d > 0) s += d; if (am[t] > pk) pk = am[t]; }
    float dv = s * FC3_G / FC3_FS;
    F[FC3_F_IMPACT_DV] = dv;
    F[FC3_F_EFF_IMPACT_DUR_S] = dv / (FC3_G * (pk - 1.0f > 0.1f ? pk - 1.0f : 0.1f));
    F[FC3_F_IMPACT_WIDTH_2G_MS] = fc3_width_ms(am, imp, 2.0f, first, n);
  }
  if (imp - 4 >= first && imp + 23 <= n) {
    float ic = 0, ir = 0;
    for (int t = imp - 4; t < imp + 6; t++) { float d = am[t] - 1.0f; if (d > 0) ic += d; }
    for (int t = imp + 6; t < imp + 23; t++) { float d = am[t] - 1.0f; if (d > 0) ir += d; }
    F[FC3_F_REBOUND_RATIO] = ir / (ic > 0.1f ? ic : 0.1f);
  }
  // isolation of the spike within +-3 s, and repetition (clapping, waving)
  if (imp - 150 >= first && imp + 150 <= n) {
    float ec = 0, ew = 0;
    for (int t = imp - 10; t < imp + 15; t++) ec += (am[t] - 1.0f) * (am[t] - 1.0f);
    for (int t = imp - 150; t < imp + 150; t++) ew += (am[t] - 1.0f) * (am[t] - 1.0f);
    F[FC3_F_PEAK_DOMINANCE_3S] = ec / (ew > 1e-6f ? ew : 1e-6f);
    F[FC3_F_ACF_MAX_PREPOST] = fc3_acf(am + imp - 150, 300, 8, 60);
  }

  // wrist turn (gravity -1.5..-0.5 s vs +1.0..+2.5 s); -1 = can't measure
  if (imp + 125 <= n) {
    int a0 = imp - 75 > first ? imp - 75 : first, a1 = imp - 25;
    if (a1 - a0 < 10) F[FC3_F_TURN] = -1.0f;
    else {
      float pre[3], post[3];
      fc3_sum3(acc, a0, a1, pre);
      fc3_sum3(acc, imp + 50, imp + 125, post);
      F[FC3_F_TURN] = fc3_angle(pre, post);
    }
  }

  // gyro around the impact
  if (imp - 40 >= first && imp + 15 <= n) {
    float s = 0;
    for (int t = imp - 40; t < imp + 15; t++) s += gm[t];
    F[FC3_F_ROT_IMPULSE] = s / FC3_FS;
  }
  if (imp - 10 >= first && imp + 20 <= n && !isnan(F[FC3_F_GYRO_AFTER_DPS])) {
    float ss = 0;
    for (int t = imp - 10; t < imp + 20; t++) ss += gm[t] * gm[t];
    F[FC3_F_GYRO_IMP_TO_POST_RATIO] = sqrtf(ss / 30.0f) / (F[FC3_F_GYRO_AFTER_DPS] + 5.0f);
  }

  // descent with "up" from -2.0..-1.0 s, tracked by the gyro (exact rotation) into the impact
  if (imp - 100 >= first && gyro_sign != 0 && imp + 10 <= n) {
    float up0[3];
    fc3_sum3(acc, imp - 100, imp - 50, up0);
    up0[0] /= 50; up0[1] /= 50; up0[2] /= 50;
    float n0 = fc3_norm(up0);
    if (n0 > 0.5f) {
      static float ups[60][3];
      up0[0] /= n0; up0[1] /= n0; up0[2] /= n0;
      fc3_track_up(up0, gyr + imp - 50, 60, gyro_sign, ups);
      float v = 0, h = 0, v_min = 0, h_min = 0;
      for (int i = 0; i < 48; i++) {                        // -1.0 s .. -0.04 s
        const float* a = acc[imp - 50 + i];
        v += (a[0] * ups[i][0] + a[1] * ups[i][1] + a[2] * ups[i][2] - 1.0f) * FC3_G / FC3_FS;
        h += v / FC3_FS;
        if (v < v_min) v_min = v;
        if (h < h_min) h_min = h;
      }
      F[FC3_F_V_DOWN_ROD] = -v_min;
      F[FC3_F_DROP_ROD_M] = -h_min;
      float ev = 0, eh = 0;                                 // -0.6 .. +0.2 s: vertical vs horizontal energy
      for (int i = 20; i < 60; i++) {
        const float* a = acc[imp - 50 + i];
        float par = a[0] * ups[i][0] + a[1] * ups[i][1] + a[2] * ups[i][2];
        float px = a[0] - par * ups[i][0], py = a[1] - par * ups[i][1], pz = a[2] - par * ups[i][2];
        ev += (par - 1.0f) * (par - 1.0f);
        eh += px * px + py * py + pz * pz;
      }
      ev /= 40; eh /= 40;
      F[FC3_F_VERT_HORIZ_ENERGY_RATIO] = ev / (eh > 0.05f ? eh : 0.05f);
    }
  }
}

// ---------------------------------------------------------------- the two tiers (apply_two_tier_fsm)
// tier 1 (+5 s): FC3_ALARM_T1 or FC3_WAIT. F = features with n >= FC3_T1_N, pa = model A.
static int fc3_tier1(const float* F, float pa) {
  float s1 = isnan(F[FC3_F_STILL_STD_15_5S]) ? F[FC3_F_STILL_STD_G] : F[FC3_F_STILL_STD_15_5S];
  float m1 = isnan(F[FC3_F_MOVING_FRAC_15_5S]) ? F[FC3_F_MOVING_FRAC] : F[FC3_F_MOVING_FRAC_15_5S];
  float g1 = F[FC3_F_GYRO_AFTER_15_5S], b = isnan(F[FC3_F_BURSTS_25G_POST5S]) ? 0.0f : F[FC3_F_BURSTS_25G_POST5S];
  int still = s1 <= FC3_T1_STILL_STD_MAX && m1 <= FC3_T1_MOVING_MAX && (isnan(g1) || g1 <= FC3_T1_GYRO_MAX) &&
              b <= FC3_T1_BURSTS_POST_MAX;
  return (pa >= FC3_THR_HIGH && still) ? FC3_ALARM_T1 : FC3_WAIT;
}

static float fc3_blend(float pb, float pc) { return FC3_W_B * pb + FC3_W_C * pc; }

// tier 2 (+8 s), for a candidate tier 1 didn't alarm: FC3_ALARM_T2, FC3_RECOVERED or FC3_NONE. F with n = FC3_LEN.
static int fc3_tier2(const float* F, float pa, float pb, float pc) {
  float s1 = isnan(F[FC3_F_STILL_STD_15_5S]) ? F[FC3_F_STILL_STD_G] : F[FC3_F_STILL_STD_15_5S];
  float m1 = isnan(F[FC3_F_MOVING_FRAC_15_5S]) ? F[FC3_F_MOVING_FRAC] : F[FC3_F_MOVING_FRAC_15_5S];
  float s2 = isnan(F[FC3_F_STILL_STD_3_8S]) ? s1 : F[FC3_F_STILL_STD_3_8S];
  float m2 = isnan(F[FC3_F_MOVING_FRAC_3_8S]) ? m1 : F[FC3_F_MOVING_FRAC_3_8S];
  float acf = F[FC3_F_POST_STEP_ACF_3_8S], odr = F[FC3_F_POST_ORIENT_DRIFT_3_8S], g2 = F[FC3_F_GYRO_AFTER_3_8S];
  int still = s2 <= FC3_T2_STILL_STD_MAX && m2 <= FC3_T2_MOVING_MAX && (isnan(acf) || acf <= FC3_T2_GAIT_ACF_MAX) &&
              (isnan(odr) || odr <= FC3_T2_DRIFT_MAX) && (isnan(g2) || g2 <= FC3_T2_GYRO_MAX);
  if (pa >= FC3_THR_REJECT && still && fc3_blend(pb, pc) >= FC3_THR_T2) return FC3_ALARM_T2;
  float bp = isnan(F[FC3_F_BURSTS_BEFORE_3S]) ? 0.0f : F[FC3_F_BURSTS_BEFORE_3S];
  float b18 = isnan(F[FC3_F_BURSTS_18G_PRE5S]) ? 0.0f : F[FC3_F_BURSTS_18G_PRE5S];
  if (F[FC3_F_SCORE] >= FC3_RECOVER_SCORE && F[FC3_F_IMPACT_DV] >= FC3_RECOVER_DV && bp <= FC3_RECOVER_BURSTS &&
      b18 <= 2.0f && (m1 >= FC3_RECOVER_MOVING || m2 >= FC3_RECOVER_MOVING))
    return FC3_RECOVERED;
  return FC3_NONE;
}

#endif
