// watch_setup.h: per-axis calibration and the turn into the activity model's axes, for THIS watch.
//
// 1. CALIBRATION (offset + gain on each axis): done ON THE WATCH with the calibration button
//    (hold BOOT for 3 s, or send 'c'): 6 still positions, about a minute. The result is saved in the watch's
//    flash and loaded at every boot. ACC_OFFSET_G / ACC_GAIN below are only used until that has been done
//    (or after 'x' clears it).
// 2. AXES for the 30 s activity model (MODEL_FROM, MODEL_SIGN, MIRROR): need 3+ hours of normal wear from
//    3-5 people, analysed on the laptop: notebooks/adl/still-moving-DL/stage7_axis_alignment.ipynb, section 6
//    (watch_alignment.py). Until then: the watch's own axes, and AXES_DONE = false.
//
// The fall model and the still/moving model use only magnitudes and the angle between two gravity directions,
// so the axes don't change them (calibration does: it moves |a|, and so the 2.5 g trigger). The 30 s activity
// model reads x, y, z separately, so its answers are NOT trustworthy until the axes are set.
#pragma once
#include <stdint.h>

const bool    AXES_DONE = false;                             // set true once MODEL_FROM / SIGN / MIRROR are measured

// default calibration (no offset, gain 1), in the watch's own axes: subtract the offset (g), then multiply by the gain
const float   ACC_OFFSET_G[3] = {0.0f, 0.0f, 0.0f};
const float   ACC_GAIN[3]     = {1.0f, 1.0f, 1.0f};

// model axis i = MODEL_SIGN[i] * watch axis MODEL_FROM[i]
const uint8_t MODEL_FROM[3]   = {0, 1, 2};
const int8_t  MODEL_SIGN[3]   = {+1, +1, +1};
const bool    MIRROR          = false;                       // true if the matrix is a mirror image (other wrist)

// raw_g: accel in g in the watch's axes. raw_dps: gyro in deg/s. offset_g, gain: the calibration in use.
// -> calibrated, in the model's axes.
static inline void to_model_frame(const float raw_g[3], const float raw_dps[3], const float offset_g[3],
                                  const float gain[3], float acc[3], float gyro[3]) {
  float cal[3];
  for (int i = 0; i < 3; i++) cal[i] = (raw_g[i] - offset_g[i]) * gain[i];
  for (int i = 0; i < 3; i++) {
    acc[i]  = MODEL_SIGN[i] * cal[MODEL_FROM[i]];
    gyro[i] = MODEL_SIGN[i] * raw_dps[MODEL_FROM[i]] * (MIRROR ? -1 : 1);   // rotation flips under a mirror
  }
}
