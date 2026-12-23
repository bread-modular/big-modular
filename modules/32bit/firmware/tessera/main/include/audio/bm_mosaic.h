#pragma once

// bm_mosaic: stereo granular processor on a rolling live buffer, in the manner of the Torso
// S-4's MOSAIC: clock-locked grain rate, size relative to that rate, playhead stretch, warp and
// spray, a fixed pitch pattern, and a lockable buffer.
//
//   rate     beats between grains (locked to the beat position)
//   overlap  grain length / grain period, 0.5 (separate plucks) .. 10 (dense cloud)
//   texture  0..1 macro. 0: grains read the present, in time and centred (transparent at 0 st).
//            Up: twin grains spread left / right, the playhead stretches to 1/4 speed (it
//            rejoins the input on every bar), scatter and slow drift, looser onsets, a few cents
//            of detune; from 0.45 a fixed pattern of octaves and fifths; from 0.7 some reversed.
//   locked   recording stops, the grains play the last 4 bars as a loop (2 under 81 BPM)
//
// 16-bit stereo ring in PSRAM plus copies at 1/2 and 1/4 rate: grains pitched up read the copy
// that keeps them at or under 1x, so they don't alias.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BM_MOSAIC_GRAINS 24
#define BM_MOSAIC_LEVELS 3
#define BM_MOSAIC_LUT 256
#define BM_MOSAIC_HIST 22            // half-band FIR history

typedef struct {
    uint64_t pos;                    // Q32.32 in samples of its level
    int64_t step;
    float gl, gr;
    float inv_len, peak;             // peak: envelope maximum, 0..1 of the length
    int32_t delay, age, len;         // frames
    uint8_t level;
    bool on;
} bm_grain_t;

typedef struct {
    // Controls (plain writes from other tasks).
    volatile float rate_beats, overlap, texture, pitch_st;
    volatile bool lock;
    volatile int max_grains;         // lowered by the app if a block takes too long

    int16_t *ring[BM_MOSAIC_LEVELS];
    uint32_t frames;                 // level 0 size, a power of 2
    int64_t w;                       // frames written
    float hist[2][2][BM_MOSAIC_HIST + 64];   // [level][channel]
    float hb[6];

    double beat, beats_per_frame;
    int64_t slot;
    float slot_beats;

    bool locked;
    float rec_gain;                  // input fade around a lock (no step in the buffer)
    int64_t lock_end;
    float lock_len, lock_span;       // the loop in frames / in beats
    double lock_beats;

    float tex, ratio;                // smoothed / applied
    float drift[2];
    uint32_t rng;
    uint32_t pattern;
    int active;
    uint32_t spawned, dropped;
    float window[BM_MOSAIC_LUT + 2];
    bm_grain_t grain[BM_MOSAIC_GRAINS];
} bm_mosaic_t;

void bm_mosaic_init(bm_mosaic_t *m);
void bm_mosaic_destroy(bm_mosaic_t *m);
void bm_mosaic_set_bpm(bm_mosaic_t *m, float bpm);
// Clock: the beat position now should be `beat` (snap: jump there).
void bm_mosaic_sync(bm_mosaic_t *m, double beat, bool snap);
// One 64-frame block: records in_l / in_r, renders the grains into out_l / out_r.
void bm_mosaic_process(bm_mosaic_t *m, const int16_t *in_l, const int16_t *in_r, float *out_l, float *out_r);

#ifdef __cplusplus
}
#endif
