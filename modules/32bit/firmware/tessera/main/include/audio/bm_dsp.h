#pragma once

// Small inline helpers shared by the tessera DSP files.

#include <math.h>
#include <stdint.h>

#define BM_FS 44100.0f
#define BM_BLOCK 64      // frames per audio block (one I2S DMA buffer)
#define BM_CHUNK 16      // control rate: gains and coefficients are ramped / held over this

static inline float bm_clampf(float x, float lo, float hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

// Pade tanh, exact +-1 at +-3 (as the CPX4 / BM ladder).
static inline float bm_tanh(float x) {
    if (x < -3.0f) return -1.0f;
    if (x > 3.0f) return 1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

static inline float bm_rand01(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return (float)(*state >> 8) * (1.0f / 16777216.0f);
}

static inline float bm_rand11(uint32_t *state) {
    return 2.0f * bm_rand01(state) - 1.0f;
}
