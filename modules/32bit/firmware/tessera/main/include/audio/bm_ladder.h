#pragma once

// Stereo 4-pole ladder low-pass: the CPX4 filter (modules/16bit, poly_filter.h) in C.
// Zero-delay-feedback stages, tanh at the input, full passband makeup, 55 Hz .. 17.6 kHz.
//
//   cutoff 0..1 (1 = open), resonance step Off / Peak / Sing (k = 0 / 3 / 4.1)

#ifdef __cplusplus
extern "C" {
#endif

#define BM_LADDER_STEPS 3
#define BM_LADDER_MIN_HZ 55.0f
#define BM_LADDER_OCTAVES 8.32193f   // 55 Hz -> 17.6 kHz

typedef struct {
    volatile float cutoff;           // target, 0..1
    volatile int step;               // target resonance step
    float oct, k, trim;              // smoothed
    float s[2][4];
} bm_ladder_t;

void bm_ladder_init(bm_ladder_t *f);
void bm_ladder_process(bm_ladder_t *f, float *l, float *r, int frames);
float bm_ladder_hz(const bm_ladder_t *f);

#ifdef __cplusplus
}
#endif
