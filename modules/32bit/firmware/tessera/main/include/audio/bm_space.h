#pragma once

// bm_space: delay into reverb on one knob, in the manner of the S-4's VAST.
//
//   dotted-1/8 ping-pong delay on the clock (diffused, darker every repeat, slightly modulated)
//     -> stereo reverb: 4 allpass diffusers per side, 8-line modulated FDN (Hadamard)
//
//   amount 0      dry
//          ..0.35 the delay comes in
//          ..0.8  the reverb opens (1.2 -> ~8 s)
//          ..1    dry steps back, 12 s wash

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BM_SPACE_LINES 8
#define BM_SPACE_AP 4

typedef struct {
    float *buf;
    int32_t size, pos;
} bm_space_line_t;

typedef struct {
    volatile float amount;
    volatile float delay_frames;     // wanted delay time

    float amt;
    // Delay
    int16_t *echo;
    uint32_t echo_size, echo_pos;    // frames, power of 2
    float tap[2];                    // playing / fading-in delay time
    float xfade;                     // 0..1 towards tap[1]
    float lfo;
    float lp[2], hp[2];
    bm_space_line_t echo_ap[2][2];
    // Reverb
    bm_space_line_t ap[2][BM_SPACE_AP];
    bm_space_line_t line[BM_SPACE_LINES];
    float damp[BM_SPACE_LINES], gain[BM_SPACE_LINES], pole[BM_SPACE_LINES];
    float in_hp[2], in_lp[2];
    float rlfo[2];
    float mod[BM_SPACE_LINES];
    float g_dry, g_echo, g_rev;      // applied at the end of the last block
    float fb;
} bm_space_t;

void bm_space_init(bm_space_t *s);
void bm_space_destroy(bm_space_t *s);
void bm_space_process(bm_space_t *s, float *l, float *r);   // one 64-frame block, in place

#ifdef __cplusplus
}
#endif
