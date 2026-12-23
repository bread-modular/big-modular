#pragma once

// bm_motion_recorder: MIDI-clock-synced, RAM-only 4-bar recorder for CV1/CV2
// and the four tessera MCC knobs (CC 20..23):
//
//   LIVE --press--> RECORDING --(384 clocks = 4 bars of 4/4)--> PLAYBACK
//     ^                                                            |
//     +------- click in PLAYBACK / press (aborts) in RECORDING ----+
//
//   * RECORDING: every MIDI clock stores the live CV1/CV2 and CC values; the
//     live controls keep driving the sound.
//   * PLAYBACK: only controls that actually moved during the take (more than
//     BM_REC_CV_MOVE_THRESHOLD / BM_REC_CC_MOVE_THRESHOLD) are owned by the
//     loop; untouched controls stay live with their actual values. After a
//     brief settle guard (BM_REC_GUARD_TICKS, 1 beat) the live position of
//     each recorded control is latched as its reference, and once moved past
//     the noise deadband it shifts its whole recorded curve by
//     (live - reference), clamped.
//   * OVERDUB: hold MODE in PLAYBACK and move any CV or CC 20..23 control
//     past the move threshold. Until MODE is released, that control's live
//     value replaces the recording at the playhead while the others keep
//     playing. Releasing MODE keeps the loop with the new curve, re-referenced
//     at the release position (no offset until moved again). A control that
//     wasn't in the take joins it, keeping its pre-hold value outside the
//     overdubbed span. A click (press and release, nothing moved) returns to
//     LIVE on the release.
//   * MIDI Start rewinds an active take or loop.
//
// No locking, no IO: the app serialises the calls and applies the frames.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BM_REC_PPQN 24
#define BM_REC_BEATS_PER_BAR 4
#define BM_REC_BARS 4
#define BM_REC_LOOP_TICKS (BM_REC_PPQN * BM_REC_BEATS_PER_BAR * BM_REC_BARS)  // 384
#define BM_REC_GUARD_TICKS BM_REC_PPQN        // 1 beat settle (~0.5 s at 120 BPM)
#define BM_REC_CV_COUNT 2
#define BM_REC_FIRST_CC 20                    // BM_MCC_BANK_A_CV1
#define BM_REC_CC_COUNT 4                     // CC 20..23
#define BM_REC_CV_UNSET (-1.0f)
#define BM_REC_CC_UNSET 0xFF
#define BM_REC_CC_MAX 127
#define BM_REC_CV_MOVE_THRESHOLD 0.012f       // ~48 of 4095 ADC steps (noise)
#define BM_REC_CC_MOVE_THRESHOLD 1            // ignore 1-step MCC knob flicker
#define BM_REC_OVERDUB_CV_THRESHOLD BM_REC_CV_MOVE_THRESHOLD

typedef enum {
    BM_REC_LIVE = 0,
    BM_REC_RECORDING,
    BM_REC_PLAYBACK,
} bm_rec_state_t;

typedef struct {
    float cv[BM_REC_CV_COUNT];      // 0..1, BM_REC_CV_UNSET = not recorded
    uint8_t cc[BM_REC_CC_COUNT];    // 0..127, BM_REC_CC_UNSET = not recorded
} bm_rec_frame_t;

typedef struct {
    bm_rec_state_t state;
    uint16_t tick;
    uint16_t guard_ticks;
    uint8_t recorded_cvs;           // bit i: cv[i] recorded in the take
    uint8_t recorded_ccs;           // bit i: cc[i] recorded in the take
    uint8_t offset_cvs;             // bit i: cv[i] left its post-guard deadband
    uint8_t offset_ccs;             // bit i: cc[i] left its post-guard deadband
    float live_cv[BM_REC_CV_COUNT];
    uint8_t live_cc[BM_REC_CC_COUNT];
    float cv_ref[BM_REC_CV_COUNT];  // live values latched after the guard
    uint8_t cc_ref[BM_REC_CC_COUNT];
    // Overdub hold (MODE held in PLAYBACK).
    bool holding;
    uint8_t overdub_cvs;            // bit i: cv[i] overdubbed
    uint8_t overdub_ccs;            // bit i: cc[i] overdubbed
    float hold_cv[BM_REC_CV_COUNT]; // live values at the press
    uint8_t hold_cc[BM_REC_CC_COUNT];
    bm_rec_frame_t frames[BM_REC_LOOP_TICKS];  // 4.6 KB
} bm_motion_recorder_t;

void bm_rec_init(bm_motion_recorder_t *rec);

// MODE press edge: LIVE -> RECORDING, RECORDING (abort) -> LIVE; in PLAYBACK
// it starts an overdub hold.
void bm_rec_press(bm_motion_recorder_t *rec);

// MODE release edge: ends an overdub hold; nothing moved -> LIVE.
void bm_rec_release(bm_motion_recorder_t *rec);

// MODE held in PLAYBACK and at least one value moved.
bool bm_rec_overdubbing(const bm_motion_recorder_t *rec);

// Latest live values. The CC setter returns false for CCs outside 20..23.
void bm_rec_set_live_cv(bm_motion_recorder_t *rec, uint8_t index, float value);
bool bm_rec_set_live_cc(bm_motion_recorder_t *rec, uint8_t cc, uint8_t value);

// True while PLAYBACK drives the value: the app must not apply it live.
bool bm_rec_owns_cv(const bm_motion_recorder_t *rec, uint8_t index);
bool bm_rec_owns_cc(const bm_motion_recorder_t *rec, uint8_t cc);

// One MIDI timing clock. Returns true in PLAYBACK with the frame to apply in
// *out (an unrecorded CV is BM_REC_CV_UNSET, an unrecorded CC is
// BM_REC_CC_UNSET: leave them live).
bool bm_rec_clock(bm_motion_recorder_t *rec, bm_rec_frame_t *out);

// MIDI Start: the next clock records or plays frame 0.
void bm_rec_start(bm_motion_recorder_t *rec);

#ifdef __cplusplus
}
#endif
