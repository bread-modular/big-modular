// 32bit tessera app: a stereo clocked granular processor with the signal path of the Torso S-4
// (granular -> filter -> colour -> delay + reverb), played from the 32bit and one MCC.
//
//   IN L / IN R -> bm_mosaic -> bm_ladder (CPX4 filter) -> bm_glue drive -> bm_space -> glue -> OUT L / R
//   (nothing on IN R: IN L feeds both sides)
//
//   32bit CV1    PITCH    -24..+24 st in octaves and fifths
//   32bit CV2    SPACE    delay, then reverb, then mostly wash
//   32bit MODE   4-bar motion recorder on the MIDI clock (CV1, CV2, CC 20..23)
//   MCC knob 1   RATE     CC 20, 1/2 .. 1/64 of the clock
//   MCC knob 2   SIZE     CC 21, 0.5 .. 10 grain periods: plucks .. cloud
//   MCC knob 3   TEXTURE  CC 22, see bm_mosaic.h
//   MCC knob 4   CUTOFF   CC 23, 0 = open
//   MCC button   tap CC 24 RESONANCE Off / Peak / Sing, hold CC 25 LOCK
//   MIDI notes transpose the grains (C4 = 0)

#include "apps/bm_app_tessera.h"

#include <math.h>
#include <string.h>

#include "audio/bm_dsp.h"
#include "audio/bm_glue.h"
#include "audio/bm_ladder.h"
#include "audio/bm_mosaic.h"
#include "audio/bm_space.h"
#include "bm_audio.h"
#include "bm_led.h"
#include "esp_timer.h"
#include "lib/bm_motion_recorder.h"

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
// Recorder, clock and notes are reached from the MIDI, CV, button, main and audio tasks.
static portMUX_TYPE ctrl_mux = portMUX_INITIALIZER_UNLOCKED;
#define CTRL_LOCK() portENTER_CRITICAL(&ctrl_mux)
#define CTRL_UNLOCK() portEXIT_CRITICAL(&ctrl_mux)
#else
#define CTRL_LOCK()
#define CTRL_UNLOCK()
#endif

#define DEBOUNCE_US 30000
#define REC_BLINK_MS 150
#define MAX_NOTES 8
#define DEFAULT_BPM 120.0f
#define CLOCK_TIMEOUT_US 1000000
#define CLOCK_TICKS 24
// Codec full scale is +-7.05 V: +-5 V of input reads as 1.0 after the buffer.
#define INPUT_GAIN 1.4125f
#define SETTLE_BLOCKS 345            // 0.5 s: the codec's inputs jump while they power up
// IN R counts as patched above -40 dBFS; it stays patched for 4 s of quiet.
#define STEREO_PEAK 328
#define STEREO_HOLD_BLOCKS 2756
// Time guard: a block must leave room before the next one is due (1451 us).
#define BLOCK_LIMIT_US 1250
#define MIN_GRAINS 8

static bm_mosaic_t mosaic;
static bm_ladder_t ladder;
static bm_glue_t glue;
static bm_space_t space;
static bm_motion_recorder_t recorder;

static const struct {
    const char *name;
    float beats;
} RATES[BM_TESSERA_RATES] = {
    {"1/2", 2.0f}, {"1/4", 1.0f}, {"1/4T", 2.0f / 3.0f}, {"1/8", 0.5f}, {"1/8T", 1.0f / 3.0f},
    {"1/16", 0.25f}, {"1/16T", 1.0f / 6.0f}, {"1/32", 0.125f}, {"1/32T", 1.0f / 12.0f}, {"1/64", 0.0625f},
};

static int rate_index;
static float pitch_st;
static int resonance_cc;             // last CC 24, -1 = none yet
static bool lock_cc_seen;
static uint8_t notes[MAX_NOTES];
static int note_count;

// MIDI clock (CTRL_LOCK).
static float bpm;
static bool clocked;
static bool start_pending;
static int64_t tick_last_us;
static int64_t tick_hist[CLOCK_TICKS + 1];
static int tick_hist_n;
static uint32_t ticks;
static bool sync_pending, sync_snap;
static double sync_beat;
static int64_t sync_us;

static bool button_raw, button_down;
static int64_t button_edge_us;
static bool blink_restart;
static uint32_t blink_start_ms;
static float led_level;

static int settle_blocks;
static int stereo_hold;
static float stereo_mix;             // 0 = IN L on both sides, 1 = stereo
static uint32_t slow_quiet;
static float in_peak, out_peak;

int bm_tessera_rate_index(uint8_t cc, int current) {
    const int v = cc & 127;
    const int raw = v * BM_TESSERA_RATES / 128;
    // The MCC knob flickers by one step: change only one step past a border.
    if (raw > current && (v > 0 ? v - 1 : 0) * BM_TESSERA_RATES / 128 <= current) return current;
    if (raw < current && (v < 127 ? v + 1 : 127) * BM_TESSERA_RATES / 128 >= current) return current;
    return raw;
}

float bm_tessera_rate_beats(int index) { return RATES[index].beats; }
const char *bm_tessera_rate_name(int index) { return RATES[index].name; }

float bm_tessera_overlap(uint8_t cc) {
    return 0.5f * powf(20.0f, (float)(cc & 127) / 127.0f);
}

float bm_tessera_pitch(float cv, float current) {
    static const float STEPS[9] = {-24, -17, -12, -5, 0, 7, 12, 19, 24};
    const float x = bm_clampf(cv, 0.0f, 1.0f) * 9.0f;
    int now = 4;
    for (int i = 0; i < 9; i++) {
        if (STEPS[i] == current) now = i;
    }
    // Leave a zone only 8 % of its width past its border (ADC noise).
    if (x > (float)now - 0.08f && x < (float)now + 1.08f) return STEPS[now];
    const int i = (int)x;
    return STEPS[i > 8 ? 8 : i];
}

static void apply_pitch(void) {
    CTRL_LOCK();
    const int note = note_count > 0 ? notes[note_count - 1] - 60 : 0;
    CTRL_UNLOCK();
    float st = pitch_st + (float)note;
    while (st > 24.0f) st -= 12.0f;
    while (st < -36.0f) st += 12.0f;
    mosaic.pitch_st = st;
}

static void apply_cv(int index, float value) {
    if (index == 0) {
        pitch_st = bm_tessera_pitch(value, pitch_st);
        apply_pitch();
    } else if (index == 1) {
        // The last 2 % at each end are the end (a knob never quite reaches them).
        space.amount = bm_clampf((value - 0.02f) / 0.96f, 0.0f, 1.0f);
    }
}

static void apply_cc(uint8_t cc, uint8_t value) {
    const float v = (float)(value & 127) / 127.0f;
    switch (cc) {
        case BM_TESSERA_CC_RATE:
            rate_index = bm_tessera_rate_index(value, rate_index);
            mosaic.rate_beats = RATES[rate_index].beats;
            break;
        case BM_TESSERA_CC_SIZE: mosaic.overlap = bm_tessera_overlap(value); break;
        case BM_TESSERA_CC_TEXTURE: mosaic.texture = value <= 1 ? 0.0f : v; break;
        case BM_TESSERA_CC_CUTOFF: ladder.cutoff = value <= 1 ? 1.0f : 1.0f - v; break;
        case BM_TESSERA_CC_RESONANCE:
            // The tessera MCC sends the step, and always CC 25 with it. A controller that
            // never sends CC 25 and flips CC 24 at each press (a toggle button): a flip = one tap.
            if (lock_cc_seen) ladder.step = (value & 127) * BM_LADDER_STEPS / 128;
            else if (resonance_cc >= 0 && value != resonance_cc) ladder.step = (ladder.step + 1) % BM_LADDER_STEPS;
            resonance_cc = value;
            break;
        case BM_TESSERA_CC_LOCK:
            if (!lock_cc_seen && resonance_cc >= 0) ladder.step = (resonance_cc & 127) * BM_LADDER_STEPS / 128;
            lock_cc_seen = true;
            mosaic.lock = value >= 64;
            break;
        default: break;
    }
}

static void on_midi_cc(uint8_t channel, uint8_t cc, uint8_t value) {
    (void)channel;
    CTRL_LOCK();
    bm_rec_set_live_cc(&recorder, cc, value);
    const bool owned = bm_rec_owns_cc(&recorder, cc);
    CTRL_UNLOCK();
    if (!owned) apply_cc(cc, value);
}

static void on_cv_change(uint8_t index, float value) {
    CTRL_LOCK();
    bm_rec_set_live_cv(&recorder, index, value);
    const bool owned = bm_rec_owns_cv(&recorder, index);
    CTRL_UNLOCK();
    if (!owned) apply_cv(index, value);
}

static void settle_button(int64_t now) {
    float cv[BM_REC_CV_COUNT];
    uint8_t cc[BM_REC_CC_COUNT];
    CTRL_LOCK();
    const bool change = button_raw != button_down && now - button_edge_us >= DEBOUNCE_US;
    bool left_playback = false;
    if (change) {
        button_down = button_raw;
        button_edge_us = now;
        const bool was_playing = recorder.state == BM_REC_PLAYBACK;
        if (button_down) bm_rec_press(&recorder);
        else bm_rec_release(&recorder);
        left_playback = was_playing && recorder.state != BM_REC_PLAYBACK;
        memcpy(cv, recorder.live_cv, sizeof(cv));
        memcpy(cc, recorder.live_cc, sizeof(cc));
        blink_restart = true;
    }
    CTRL_UNLOCK();
    if (!left_playback) return;
    for (int i = 0; i < BM_REC_CV_COUNT; i++) apply_cv(i, cv[i]);
    for (int i = 0; i < BM_REC_CC_COUNT; i++) {
        if (cc[i] != BM_REC_CC_UNSET) apply_cc((uint8_t)(BM_REC_FIRST_CC + i), cc[i]);
    }
}

static void on_button_event(bool pressed) {
    CTRL_LOCK();
    button_raw = pressed;
    CTRL_UNLOCK();
    settle_button(esp_timer_get_time());
}

void bm_app_tessera_on_midi_realtime(uint8_t message) {
    if (message == 0xFA) {
        CTRL_LOCK();
        start_pending = true;
        bm_rec_start(&recorder);
        CTRL_UNLOCK();
        return;
    }
    if (message == 0xFC) {
        CTRL_LOCK();
        clocked = false;
        CTRL_UNLOCK();
        return;
    }
    if (message != 0xF8) return;

    const int64_t now = esp_timer_get_time();
    bm_rec_frame_t frame;
    CTRL_LOCK();
    const bool fresh = !clocked || now - tick_last_us > CLOCK_TIMEOUT_US;
    if (fresh) tick_hist_n = 0;
    // Without a Start the bar position is unknown: the count just goes on.
    if (start_pending) ticks = 0;
    else ticks++;
    sync_snap = sync_snap || fresh || start_pending;
    start_pending = false;
    clocked = true;
    tick_last_us = now;

    // Tempo: the average over the last beat.
    if (tick_hist_n == CLOCK_TICKS + 1) {
        memmove(tick_hist, tick_hist + 1, sizeof(tick_hist[0]) * CLOCK_TICKS);
        tick_hist_n--;
    }
    tick_hist[tick_hist_n++] = now;
    if (tick_hist_n > 6) {
        const float span = (float)(now - tick_hist[0]);
        if (span > 0.0f) {
            bpm = bm_clampf(60e6f * (float)(tick_hist_n - 1) / (24.0f * span), 20.0f, 300.0f);
        }
    }
    sync_beat = (double)ticks / 24.0;
    sync_us = now;
    sync_pending = true;
    const bool play = bm_rec_clock(&recorder, &frame);
    CTRL_UNLOCK();

    if (!play) return;
    for (int i = 0; i < BM_REC_CV_COUNT; i++) {
        if (frame.cv[i] >= 0.0f) apply_cv(i, frame.cv[i]);
    }
    for (int i = 0; i < BM_REC_CC_COUNT; i++) {
        if (frame.cc[i] != BM_REC_CC_UNSET) apply_cc((uint8_t)(BM_REC_FIRST_CC + i), frame.cc[i]);
    }
}

void bm_app_tessera_update(uint32_t now_ms) {
    settle_button(esp_timer_get_time());
    CTRL_LOCK();
    const bool restart = blink_restart;
    blink_restart = false;
    const bm_rec_state_t state = recorder.state;
    const bool overdubbing = bm_rec_overdubbing(&recorder);
    CTRL_UNLOCK();
    if (restart) {
        blink_start_ms = now_ms;
    }
    float level;
    if (state == BM_REC_RECORDING || overdubbing) {
        level = ((now_ms - blink_start_ms) / REC_BLINK_MS) % 2 == 0 ? 1.0f : 0.0f;
    } else if (state == BM_REC_PLAYBACK) {
        level = 1.0f;
    } else {
        level = 0.0f;
    }
    if (level != led_level) {
        led_level = level;
        bm_set_led_brightness(level);
    }
}

static void remove_note(uint8_t note) {
    int n = 0;
    for (int i = 0; i < note_count; i++) {
        if (notes[i] != note) notes[n++] = notes[i];
    }
    note_count = n;
}

static void on_midi_note_off(uint8_t channel, uint8_t note, uint8_t velocity) {
    (void)channel;
    (void)velocity;
    CTRL_LOCK();
    remove_note(note);
    CTRL_UNLOCK();
    apply_pitch();
}

static void on_midi_note_on(uint8_t channel, uint8_t note, uint8_t velocity) {
    if (velocity == 0) {
        on_midi_note_off(channel, note, 0);
        return;
    }
    CTRL_LOCK();
    remove_note(note);
    if (note_count == MAX_NOTES) {
        memmove(notes, notes + 1, MAX_NOTES - 1);
        note_count--;
    }
    notes[note_count++] = note;
    CTRL_UNLOCK();
    apply_pitch();
}

static void take_clock(int64_t now) {
    CTRL_LOCK();
    const float tempo = bpm;
    const bool sync = sync_pending, snap = sync_snap;
    const double beat = sync_beat;
    const int64_t at = sync_us;
    sync_pending = false;
    sync_snap = false;
    CTRL_UNLOCK();
    bm_mosaic_set_bpm(&mosaic, tempo);
    if (sync) bm_mosaic_sync(&mosaic, beat + (double)(now - at) * (double)tempo / 60e6, snap);
    space.delay_frames = 0.75f * 60.0f / tempo * BM_FS;
}

// IN R is not normalled to IN L: nothing patched there = use IN L for both sides.
static void read_input(const int16_t *input, int16_t *l, int16_t *r) {
    int pl = 0, pr = 0;
    for (int i = 0; i < BM_BLOCK; i++) {
        l[i] = input[2 * i];
        r[i] = input[2 * i + 1];
        const int a = l[i] < 0 ? -l[i] : l[i], b = r[i] < 0 ? -r[i] : r[i];
        if (a > pl) pl = a;
        if (b > pr) pr = b;
    }
    if (settle_blocks > 0) {
        settle_blocks--;
        memset(l, 0, sizeof(int16_t) * BM_BLOCK);
        memset(r, 0, sizeof(int16_t) * BM_BLOCK);
        return;
    }
    if (pr >= STEREO_PEAK) stereo_hold = STEREO_HOLD_BLOCKS;
    else if (stereo_hold > 0) stereo_hold--;
    const float to = stereo_hold > 0 ? 1.0f : 0.0f;
    const float from = stereo_mix;
    stereo_mix += bm_clampf(to - from, -0.05f, 0.05f);
    if (from < 1.0f || stereo_mix < 1.0f) {
        const float d = (stereo_mix - from) / (float)BM_BLOCK;
        float m = from;
        for (int i = 0; i < BM_BLOCK; i++) {
            r[i] = (int16_t)((float)l[i] + m * (float)(r[i] - l[i]));
            m += d;
        }
    }
    const float pk = (float)(pl > pr ? pl : pr) * (1.0f / 32768.0f);
    if (pk > in_peak) in_peak = pk;
}

static void process_audio(size_t n_samples, const int16_t *input, int16_t *output) {
    // One DMA buffer = one 64-frame block; a short read (never seen) stays silent.
    if (n_samples != 2 * BM_BLOCK) {
        memset(output, 0, n_samples * sizeof(int16_t));
        return;
    }
    static int16_t il[BM_BLOCK], ir[BM_BLOCK];
    static float l[BM_BLOCK], r[BM_BLOCK];
    const int64_t start = esp_timer_get_time();
    take_clock(start);
    read_input(input, il, ir);
    bm_mosaic_process(&mosaic, il, ir, l, r);
    for (int i = 0; i < BM_BLOCK; i++) {
        l[i] *= INPUT_GAIN;
        r[i] *= INPUT_GAIN;
    }
    bm_ladder_process(&ladder, l, r, BM_BLOCK);
    bm_glue_drive(&glue, l, r, BM_BLOCK);
    bm_space_process(&space, l, r);
    bm_glue_finish(&glue, l, r, BM_BLOCK);
    float pk = out_peak;
    for (int i = 0; i < BM_BLOCK; i++) {
        const float a = fabsf(l[i]), b = fabsf(r[i]);
        if (a > pk) pk = a;
        if (b > pk) pk = b;
        // The ceiling (0.97) keeps both inside int16.
        output[2 * i] = (int16_t)(l[i] * 32767.0f);
        output[2 * i + 1] = (int16_t)(r[i] * 32767.0f);
    }
    out_peak = pk;

    // Too slow: allow fewer new grains; slowly give them back.
    if (esp_timer_get_time() - start > BLOCK_LIMIT_US) {
        const int fewer = mosaic.active - 1;
        mosaic.max_grains = fewer < MIN_GRAINS ? MIN_GRAINS
            : (fewer < mosaic.max_grains ? fewer : mosaic.max_grains);
        slow_quiet = 0;
    } else if (mosaic.max_grains < BM_MOSAIC_GRAINS && ++slow_quiet > 2000) {
        mosaic.max_grains++;
        slow_quiet = 0;
    }
}

static void init(bm_app_host_t host) {
    (void)host;
    bm_rec_init(&recorder);
    bm_mosaic_init(&mosaic);
    bm_ladder_init(&ladder);
    bm_glue_init(&glue);
    bm_space_init(&space);
    note_count = 0;
    pitch_st = 0.0f;
    resonance_cc = -1;
    lock_cc_seen = false;
    bpm = DEFAULT_BPM;
    clocked = start_pending = sync_pending = sync_snap = false;
    ticks = 0;
    tick_hist_n = 0;
    button_raw = button_down = blink_restart = false;
    button_edge_us = 0;
    led_level = -1.0f;
    settle_blocks = SETTLE_BLOCKS;
    stereo_hold = 0;
    stereo_mix = 0.0f;
    slow_quiet = 0;
    // Until the MCC reports (it repeats every second): 1/16, 2.5 periods, some texture, open.
    rate_index = 5;
    apply_cc(BM_TESSERA_CC_RATE, 70);
    apply_cc(BM_TESSERA_CC_SIZE, 68);
    apply_cc(BM_TESSERA_CC_TEXTURE, 40);
    apply_cc(BM_TESSERA_CC_CUTOFF, 0);
}

static void destroy(void) {
    bm_mosaic_destroy(&mosaic);
    bm_space_destroy(&space);
}

void bm_app_tessera_diag(bm_tessera_diag_t *d) {
    d->bpm = bpm;
    d->clocked = clocked && esp_timer_get_time() - tick_last_us < CLOCK_TIMEOUT_US;
    d->rate = rate_index;
    d->overlap = mosaic.overlap;
    d->texture = mosaic.texture;
    d->pitch = mosaic.pitch_st;
    d->cutoff_hz = bm_ladder_hz(&ladder);
    d->space = space.amount;
    d->resonance = ladder.step;
    d->note = note_count > 0 ? notes[note_count - 1] : -1;
    d->locked = mosaic.locked;
    d->stereo_in = stereo_hold > 0;
    d->psram = mosaic.frames >= (1u << 16);
    d->grains = mosaic.active;
    d->max_grains = mosaic.max_grains;
    d->spawned = mosaic.spawned;
    d->dropped = mosaic.dropped;
    d->recorder = (int)recorder.state;
    d->in_peak = in_peak;
    d->out_peak = out_peak;
    in_peak = out_peak = 0.0f;
}

static void on_midi_bpm(uint16_t value) { (void)value; }
static void on_usb_serial_message(const char *message, size_t len) { (void)message; (void)len; }

bm_app_t bm_load_app_tessera(void) {
    bm_app_t app = {
        .init = init,
        .destroy = destroy,
        .process_audio = process_audio,
        .on_button_event = on_button_event,
        .on_midi_note_on = on_midi_note_on,
        .on_midi_note_off = on_midi_note_off,
        .on_midi_cc = on_midi_cc,
        .on_midi_bpm = on_midi_bpm,
        .on_cv_change = on_cv_change,
        .on_usb_serial_message = on_usb_serial_message,
    };
    return app;
}
