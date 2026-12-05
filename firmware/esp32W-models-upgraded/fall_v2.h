// fall_v2.h: the upgraded fall pipeline ("P4 + score"), plain C so the same file is tested on the laptop.
//
//   stage 1   peak |a| (each axis clipped to +-4 g) above 2.5 g in the newest 2.5 s
//   stage 2   XGBoost on the 8 accel features of that window (replaces the 30-tree forest)  -> candidate
//   confirm   3.0 s after the spike, a second XGBoost decides, from:
//               the stage 2 score, the wrist turn (stage 3's angle), and physics around the spike:
//               still_std_g, moving_frac       how still the wrist is 1.5-3.0 s after   (accel)
//               impact_dv                      momentum change at the impact (m/s)      (accel)
//               v_down_gyro, drop_gyro_m       downward speed and drop in the 1 s before, with "up" tracked by the gyro
//               gyro_after_dps                 rotation speed 1.5-3.0 s after            (gyro)
//
// Python twin: notebooks/fall/fall physics features/physics_features.py and gyro_common.candidates().
// Models and test vectors: fall_v2_model.h, fall_v2_test_vectors.h, written by
// notebooks/fall/fall physics features/export_upgraded_models.py. Tested on the laptop by that script (zig cc).
//
// Inputs are in the model's axes (watch_setup.h to_model_frame), accel in g, gyro in deg/s with its bias removed.
// A slice is FV2_LEN samples: FV2_PRE before the spike and FV2_POST from the spike on (the spike is sample FV2_PRE).
// `first` = the first valid sample of the slice (> 0 when the data since the last gap is shorter than FV2_PRE).
//
// gyro_sign: the gyro's rotation sign convention on this watch (+1 or -1), measured at calibration (fv2_gs_*).
// 0 = not measured yet: v_down_gyro and drop_gyro_m are then "missing" (NaN), which the trees handle with their
// default branch (gyro_after_dps needs no sign and is always computed).
#ifndef FALL_V2_H
#define FALL_V2_H

#include <math.h>
#include <stdint.h>

#include "fall_v2_model.h"

#define FV2_FS        50
#define FV2_G         9.81f
#define FV2_PRE       100      // slice starts 2.0 s before the spike
#define FV2_POST      150      // ... and ends 3.0 s after it (the decision is made then)
#define FV2_LEN       (FV2_PRE + FV2_POST)
#define FV2_N_PHYS    7        // still_std_g, moving_frac, impact_dv, v_down_gyro, drop_gyro_m, gyro_after_dps, turn

// ---------------------------------------------------------------- trees
// Each node: feature (-1 = leaf), value (split threshold, or the leaf's value), left / right / missing child.
// XGBoost's rule: go left if x < threshold, take the "missing" branch if x is NaN.
static float fv2_margin(const int8_t* feat, const float* val, const uint16_t* left, const uint16_t* right,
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

static float fv2_sigmoid(float m) { return 1.0f / (1.0f + expf(-m)); }

// stage 2: f = the 8 accel features of the window (fall_features.h order), on |a| with each axis clipped to +-4 g
static float fv2_stage2_proba(const float* f) {
  return fv2_sigmoid(fv2_margin(FV2_S2_FEAT, FV2_S2_VAL, FV2_S2_LEFT, FV2_S2_RIGHT, FV2_S2_MISS, FV2_S2_ROOT,
                                FV2_S2_N_TREES, FV2_S2_BASE, f));
}

// confirmation: x = still_std_g, moving_frac, impact_dv, v_down_gyro, drop_gyro_m, gyro_after_dps, turn, stage 2 score
static float fv2_confirm_proba(const float* x) {
  return fv2_sigmoid(fv2_margin(FV2_CF_FEAT, FV2_CF_VAL, FV2_CF_LEFT, FV2_CF_RIGHT, FV2_CF_MISS, FV2_CF_ROOT,
                                FV2_CF_N_TREES, FV2_CF_BASE, x));
}

// ---------------------------------------------------------------- physics helpers
static float fv2_clip(float a) { return a > FV2_CLIP_G ? FV2_CLIP_G : (a < -FV2_CLIP_G ? -FV2_CLIP_G : a); }

static float fv2_norm(const float* v) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

static float fv2_angle(const float* u, const float* w) {        // degrees; 180 if either is ~0 (as in Python)
  float nu = fv2_norm(u), nw = fv2_norm(w);
  if (nu < 1e-6f || nw < 1e-6f) return 180.0f;
  float c = (u[0] * w[0] + u[1] * w[1] + u[2] * w[2]) / (nu * nw);
  if (c > 1) c = 1;
  if (c < -1) c = -1;
  return acosf(c) * 57.29578f;
}

// A direction fixed in the room, seen from a chip turning at w (deg/s): du/dt = -w x u. One step of dt seconds.
static void fv2_rotate_up(float* u, const float* w_dps, float sign, float dt) {
  const float k = 0.01745329252f * sign;
  float wx = w_dps[0] * k, wy = w_dps[1] * k, wz = w_dps[2] * k;
  float cx = wy * u[2] - wz * u[1], cy = wz * u[0] - wx * u[2], cz = wx * u[1] - wy * u[0];
  u[0] -= cx * dt; u[1] -= cy * dt; u[2] -= cz * dt;
  float n = fv2_norm(u);
  if (n > 1e-9f) { u[0] /= n; u[1] /= n; u[2] /= n; }
}

// The 7 physics inputs of the confirmation model. acc, gyr: FV2_LEN x 3 (acc already clipped to +-4 g).
// Window positions match physics_features.py (REF, DESCENT, IMPACT, AFTER) and the watch's stage 3 (turn).
static void fv2_physics(const float acc[][3], const float gyr[][3], int first, int gyro_sign, float out[FV2_N_PHYS]) {
  const int imp = FV2_PRE;
  for (int i = 0; i < FV2_N_PHYS; i++) out[i] = NAN;

  // AFTER: +1.5 to +3.0 s
  {
    int a = imp + 75, b = imp + 150, n = b - a;
    float s = 0, gs = 0, ss = 0; int moving = 0;
    for (int t = a; t < b; t++) {
      float m = fv2_norm(acc[t]);
      s += m;
      if (fabsf(m - 1.0f) > 0.1f) moving++;
      gs += fv2_norm(gyr[t]);
    }
    float mean = s / n;
    // two passes (spread around the mean): mean-of-squares minus squared-mean loses float precision when |a| ~ 1 g
    // and the wrist is very still, which is exactly the case this feature is about
    for (int t = a; t < b; t++) { float d = fv2_norm(acc[t]) - mean; ss += d * d; }
    out[0] = sqrtf(ss / n);                                       // still_std_g (population std, as numpy)
    out[1] = (float)moving / n;                                   // moving_frac
    out[5] = gs / n;                                              // gyro_after_dps (needs no sign)
  }
  // IMPACT: -0.1 to +0.2 s
  if (imp - 5 >= first) {
    float s = 0;
    for (int t = imp - 5; t < imp + 10; t++) { float d = fv2_norm(acc[t]) - 1.0f; if (d > 0) s += d; }
    out[2] = s * FV2_G / FV2_FS;                                  // impact_dv (m/s)
  }
  // DESCENT with "up" from -2.0 to -1.0 s, tracked by the gyro from -1.0 s to just before the spike
  if (imp - 100 >= first && gyro_sign) {
    float up[3] = {0, 0, 0};
    for (int t = imp - 100; t < imp - 50; t++) { up[0] += acc[t][0]; up[1] += acc[t][1]; up[2] += acc[t][2]; }
    up[0] /= 50; up[1] /= 50; up[2] /= 50;
    float n0 = fv2_norm(up);
    if (n0 > 0.5f) {
      up[0] /= n0; up[1] /= n0; up[2] /= n0;
      float v_up = 0, h = 0, v_min = 0, h_min = 0;
      for (int t = imp - 50; t < imp - 2; t++) {
        float a_up = (acc[t][0] * up[0] + acc[t][1] * up[1] + acc[t][2] * up[2] - 1.0f) * FV2_G;
        v_up += a_up / FV2_FS;                                    // speed: adding up the vertical acceleration
        h += v_up / FV2_FS;                                       // height: adding up the speed
        if (v_up < v_min) v_min = v_up;
        if (h < h_min) h_min = h;
        fv2_rotate_up(up, gyr[t], (float)gyro_sign, 1.0f / FV2_FS);
      }
      out[3] = -v_min;                                            // v_down_gyro (m/s)
      out[4] = -h_min;                                            // drop_gyro_m (m)
    }
  }
  // TURN (stage 3): gravity -1.5 to -0.5 s vs +1.0 to +2.5 s; -1 = can't measure (passes, as on the watch)
  {
    int a0 = imp - 75 > first ? imp - 75 : first, a1 = imp - 25;
    if (a1 - a0 < 10) out[6] = -1.0f;
    else {
      float pre[3] = {0, 0, 0}, post[3] = {0, 0, 0};
      for (int t = a0; t < a1; t++) { pre[0] += acc[t][0]; pre[1] += acc[t][1]; pre[2] += acc[t][2]; }
      for (int t = imp + 50; t < imp + 125; t++) { post[0] += acc[t][0]; post[1] += acc[t][1]; post[2] += acc[t][2]; }
      out[6] = fv2_angle(pre, post);
    }
  }
}

// ---------------------------------------------------------------- gyro sign, measured at calibration
// Between two still calibration positions the wrist turns. Starting from "up" at the first position, follow it with
// the gyro using both signs; the right sign ends close to "up" measured at the next position (the same physics check
// as notebook 01). A 180-degree turn looks the same either way, so a turn only votes when one sign is clearly better.
typedef struct { float up[2][3]; int active; } fv2_gs_track;

static void fv2_gs_start(fv2_gs_track* tr, const float* up0) {
  float n = fv2_norm(up0);
  for (int s = 0; s < 2; s++) for (int k = 0; k < 3; k++) tr->up[s][k] = up0[k] / n;
  tr->active = 1;
}

static void fv2_gs_step(fv2_gs_track* tr, const float* gyro_dps, float dt) {
  if (!tr->active) return;
  fv2_rotate_up(tr->up[0], gyro_dps, +1.0f, dt);
  fv2_rotate_up(tr->up[1], gyro_dps, -1.0f, dt);
}

// -> +1 or -1 if one sign clearly wins this turn, 0 if neither does. err: the two errors in degrees (+1, -1).
static int fv2_gs_vote(const fv2_gs_track* tr, const float* up1, float err[2]) {
  err[0] = fv2_angle(tr->up[0], up1);
  err[1] = fv2_angle(tr->up[1], up1);
  float best = fminf(err[0], err[1]), worst = fmaxf(err[0], err[1]);
  if (best > 25.0f || worst < best + 20.0f) return 0;
  return err[0] < err[1] ? 1 : -1;
}

#endif
