#include "lib/bm_motion_recorder.h"

#include <string.h>

static int cc_index(uint8_t cc) {
    if (cc >= BM_REC_FIRST_CC && cc < BM_REC_FIRST_CC + BM_REC_CC_COUNT) {
        return cc - BM_REC_FIRST_CC;
    }
    return -1;
}

static float clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static uint8_t shifted_cc(uint8_t stored, int offset) {
    int v = (int)stored + offset;
    if (v < 0) return 0;
    if (v > BM_REC_CC_MAX) return BM_REC_CC_MAX;
    return (uint8_t)v;
}

void bm_rec_init(bm_motion_recorder_t *rec) {
    memset(rec, 0, sizeof(*rec));
    rec->state = BM_REC_LIVE;
    memset(rec->live_cc, BM_REC_CC_UNSET, sizeof(rec->live_cc));
}

void bm_rec_press(bm_motion_recorder_t *rec) {
    if (rec->state == BM_REC_PLAYBACK) {
        // Overdub hold: a value counts once it leaves its position here.
        rec->holding = true;
        rec->overdub_cvs = 0;
        rec->overdub_ccs = 0;
        memcpy(rec->hold_cv, rec->live_cv, sizeof(rec->hold_cv));
        memcpy(rec->hold_cc, rec->live_cc, sizeof(rec->hold_cc));
        return;
    }
    // An aborted take is never exposed as a loop.
    rec->state = rec->state == BM_REC_LIVE ? BM_REC_RECORDING : BM_REC_LIVE;
    rec->tick = 0;
    rec->recorded_cvs = 0;
    rec->recorded_ccs = 0;
}

void bm_rec_release(bm_motion_recorder_t *rec) {
    if (!rec->holding) {
        return;
    }
    rec->holding = false;
    if (rec->overdub_cvs == 0 && rec->overdub_ccs == 0) {
        rec->state = BM_REC_LIVE;  // a click
        rec->tick = 0;
        rec->recorded_cvs = 0;
        rec->recorded_ccs = 0;
        return;
    }
    // The overdubbed curves restart with no offset at the release position.
    for (int i = 0; i < BM_REC_CV_COUNT; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        if (rec->overdub_cvs & bit) {
            rec->cv_ref[i] = rec->live_cv[i];
            rec->offset_cvs &= (uint8_t)~bit;
        }
    }
    for (int i = 0; i < BM_REC_CC_COUNT; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        if (rec->overdub_ccs & bit) {
            rec->cc_ref[i] = rec->live_cc[i];
            rec->offset_ccs &= (uint8_t)~bit;
        }
    }
    rec->overdub_cvs = 0;
    rec->overdub_ccs = 0;
}

bool bm_rec_overdubbing(const bm_motion_recorder_t *rec) {
    return rec->holding && (rec->overdub_cvs != 0 || rec->overdub_ccs != 0);
}

void bm_rec_set_live_cv(bm_motion_recorder_t *rec, uint8_t index, float value) {
    if (index < BM_REC_CV_COUNT) {
        rec->live_cv[index] = clamp01(value);
    }
}

bool bm_rec_set_live_cc(bm_motion_recorder_t *rec, uint8_t cc, uint8_t value) {
    int i = cc_index(cc);
    if (i < 0) {
        return false;
    }
    rec->live_cc[i] = value & 0x7F;
    return true;
}

bool bm_rec_owns_cv(const bm_motion_recorder_t *rec, uint8_t index) {
    return rec->state == BM_REC_PLAYBACK && index < BM_REC_CV_COUNT &&
           (rec->recorded_cvs & (1u << index)) != 0;
}

bool bm_rec_owns_cc(const bm_motion_recorder_t *rec, uint8_t cc) {
    int i = cc_index(cc);
    return rec->state == BM_REC_PLAYBACK && i >= 0 && (rec->recorded_ccs & (1u << i)) != 0;
}

// Take complete: only controls that actually moved (beyond noise/flicker) join
// the loop; untouched ones stay live. CCs first moved part-way through are
// back-filled with their first value.
static void finish_take(bm_motion_recorder_t *rec) {
    rec->recorded_cvs = 0;
    for (int i = 0; i < BM_REC_CV_COUNT; i++) {
        float lo = rec->frames[0].cv[i];
        float hi = lo;
        for (int t = 1; t < BM_REC_LOOP_TICKS; t++) {
            float v = rec->frames[t].cv[i];
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        if (hi - lo > BM_REC_CV_MOVE_THRESHOLD) {
            rec->recorded_cvs |= (uint8_t)(1u << i);
        }
    }
    rec->recorded_ccs = 0;
    for (int i = 0; i < BM_REC_CC_COUNT; i++) {
        int first = 0;
        while (first < BM_REC_LOOP_TICKS && rec->frames[first].cc[i] == BM_REC_CC_UNSET) {
            first++;
        }
        if (first == BM_REC_LOOP_TICKS) {
            continue;  // never arrived: stays live
        }
        uint8_t lo = rec->frames[first].cc[i];
        uint8_t hi = lo;
        for (int t = first + 1; t < BM_REC_LOOP_TICKS; t++) {
            uint8_t v = rec->frames[t].cc[i];
            if (v == BM_REC_CC_UNSET) continue;
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        if ((int)hi - (int)lo <= BM_REC_CC_MOVE_THRESHOLD) {
            continue;  // never moved for real: stays live
        }
        for (int t = 0; t < first; t++) {
            rec->frames[t].cc[i] = rec->frames[first].cc[i];
        }
        rec->recorded_ccs |= (uint8_t)(1u << i);
    }
    rec->state = BM_REC_PLAYBACK;
    rec->guard_ticks = 0;
    rec->offset_cvs = 0;
    rec->offset_ccs = 0;
    memcpy(rec->cv_ref, rec->live_cv, sizeof(rec->cv_ref));
    memcpy(rec->cc_ref, rec->live_cc, sizeof(rec->cc_ref));
}

// MODE held in PLAYBACK: write the moved values into the frame at the playhead.
static void overdub(bm_motion_recorder_t *rec) {
    bm_rec_frame_t *frame = &rec->frames[rec->tick];
    for (int i = 0; i < BM_REC_CV_COUNT; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        if (!(rec->overdub_cvs & bit)) {
            float moved = rec->live_cv[i] - rec->hold_cv[i];
            if (moved <= BM_REC_CV_MOVE_THRESHOLD && moved >= -BM_REC_CV_MOVE_THRESHOLD) {
                continue;
            }
            rec->overdub_cvs |= bit;
            if (!(rec->recorded_cvs & bit)) {
                // New to the take: the rest of the loop keeps its pre-hold value.
                float fill = rec->hold_cv[i];
                for (int t = 0; t < BM_REC_LOOP_TICKS; t++) {
                    rec->frames[t].cv[i] = fill;
                }
                rec->recorded_cvs |= bit;
            }
        }
        frame->cv[i] = rec->live_cv[i];
    }
    for (int i = 0; i < BM_REC_CC_COUNT; i++) {
        uint8_t bit = (uint8_t)(1u << i);
        if (rec->live_cc[i] == BM_REC_CC_UNSET) {
            continue;
        }
        if (!(rec->overdub_ccs & bit)) {
            if (rec->hold_cc[i] != BM_REC_CC_UNSET) {
                int moved = (int)rec->live_cc[i] - (int)rec->hold_cc[i];
                if (moved <= BM_REC_CC_MOVE_THRESHOLD && moved >= -BM_REC_CC_MOVE_THRESHOLD) {
                    continue;
                }
            }
            rec->overdub_ccs |= bit;
            if (!(rec->recorded_ccs & bit)) {
                // New to the take: the rest of the loop keeps the value it
                // had before the hold (or the first move's value).
                uint8_t fill = rec->hold_cc[i] != BM_REC_CC_UNSET ? rec->hold_cc[i] : rec->live_cc[i];
                for (int t = 0; t < BM_REC_LOOP_TICKS; t++) {
                    rec->frames[t].cc[i] = fill;
                }
                rec->recorded_ccs |= bit;
            }
        }
        frame->cc[i] = rec->live_cc[i];
    }
}

static void advance(bm_motion_recorder_t *rec) {
    if (++rec->tick >= BM_REC_LOOP_TICKS) {
        rec->tick = 0;
    }
}

bool bm_rec_clock(bm_motion_recorder_t *rec, bm_rec_frame_t *out) {
    if (rec->state == BM_REC_RECORDING) {
        bm_rec_frame_t *frame = &rec->frames[rec->tick];
        memcpy(frame->cv, rec->live_cv, sizeof(frame->cv));
        memcpy(frame->cc, rec->live_cc, sizeof(frame->cc));
        advance(rec);
        if (rec->tick == 0) {
            finish_take(rec);
        }
        return false;
    }

    if (rec->state != BM_REC_PLAYBACK) {
        return false;  // LIVE: playhead idle
    }

    if (rec->holding) {
        overdub(rec);
    }

    const bm_rec_frame_t *stored = &rec->frames[rec->tick];
    if (rec->guard_ticks < BM_REC_GUARD_TICKS) {
        // Brief settle after the take: live controls ignored while the hand
        // leaves them, latched as the reference on the last guard tick.
        rec->guard_ticks++;
        memcpy(rec->cv_ref, rec->live_cv, sizeof(rec->cv_ref));
        memcpy(rec->cc_ref, rec->live_cc, sizeof(rec->cc_ref));
        for (int i = 0; i < BM_REC_CV_COUNT; i++) {
            out->cv[i] = (rec->recorded_cvs & (1u << i)) ? stored->cv[i] : BM_REC_CV_UNSET;
        }
        for (int i = 0; i < BM_REC_CC_COUNT; i++) {
            out->cc[i] = (rec->recorded_ccs & (1u << i)) ? stored->cc[i] : BM_REC_CC_UNSET;
        }
    } else {
        // An overdubbed value plays what was just written, no offset.
        // Recorded values shift by (live - ref) once moved past the deadband;
        // unrecorded controls stay live (UNSET).
        for (int i = 0; i < BM_REC_CV_COUNT; i++) {
            uint8_t bit = (uint8_t)(1u << i);
            if (!(rec->recorded_cvs & bit)) {
                out->cv[i] = BM_REC_CV_UNSET;
            } else if (rec->overdub_cvs & bit) {
                out->cv[i] = stored->cv[i];
            } else {
                float delta = rec->live_cv[i] - rec->cv_ref[i];
                if (!(rec->offset_cvs & bit)) {
                    if (delta > BM_REC_CV_MOVE_THRESHOLD || delta < -BM_REC_CV_MOVE_THRESHOLD) {
                        rec->offset_cvs |= bit;
                    } else {
                        delta = 0.0f;
                    }
                }
                out->cv[i] = clamp01(stored->cv[i] + delta);
            }
        }
        for (int i = 0; i < BM_REC_CC_COUNT; i++) {
            uint8_t bit = (uint8_t)(1u << i);
            if (!(rec->recorded_ccs & bit)) {
                out->cc[i] = BM_REC_CC_UNSET;
            } else if (rec->overdub_ccs & bit ||
                       rec->live_cc[i] == BM_REC_CC_UNSET ||
                       rec->cc_ref[i] == BM_REC_CC_UNSET) {
                out->cc[i] = stored->cc[i];
            } else {
                int delta = (int)rec->live_cc[i] - (int)rec->cc_ref[i];
                if (!(rec->offset_ccs & bit)) {
                    if (delta > BM_REC_CC_MOVE_THRESHOLD || delta < -BM_REC_CC_MOVE_THRESHOLD) {
                        rec->offset_ccs |= bit;
                    } else {
                        delta = 0;
                    }
                }
                out->cc[i] = shifted_cc(stored->cc[i], delta);
            }
        }
    }
    advance(rec);
    return true;
}

void bm_rec_start(bm_motion_recorder_t *rec) {
    if (rec->state != BM_REC_LIVE) {
        rec->tick = 0;
    }
}
