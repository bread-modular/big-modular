// 32bit master: end-of-chain processor for a live set, in place of a DAW.
//
//   IN L  kick   -> filter -> limiter
//   IN R  mix    -> filter -> 3-band dynamics keyed by the kick
//   both         -> send -> parallel compressor -> return
//   sum          -> glue compressor -> filter -> limiter -> OUT L = OUT R (mono)
//   (the effects of each strip in any order, set from the page)
//
// Every setting is made from web/index.html over the USB-C port (Web Serial,
// text protocol in ms_proto.h) and saved in flash; at power-up the module runs
// alone with the saved settings. The chain is src/ms_dsp.c (host-tested).
//
// The panel (ms_ctl.h, set up from the page and saved with the settings):
//   CV1 / CV2  each moves the settings mapped to it, each between its own two values
//   MODE       click / hold / push actions switch on / off settings (bypass,
//              channel off / solo, an effect's switch)
//   LED        led_mode: status (dim = running, slow blink = bypass), output or
//              kick level, gain reduction, MODE actions, or off; bright while an
//              input clips the converter
// They only change settings, like the page does: the audio task gets new
// coefficients at a block boundary and runs nothing more. The knobs and the
// button are polled here on core 0 every 10 ms; MIDI in is not used.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bm_audio.h"
#include "bm_led.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_attr.h"
#include "esp_freertos_hooks.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ms_dsp.h"
#include "ms_io.h"
#include "ms_params.h"
#include "ms_proto.h"
#include "nvs.h"
#include "nvs_flash.h"

#define TAG "master"

// Converter filters (ADC + DAC) and the analog stages: what the in -> out delay has
// on top of the buffers below. CS4272 (S4): measured, `test latency` over a loop
// cable on the first board (2026-12-07): 104..105 frames = 2.17..2.19 ms in all,
// less 1.17 ms of buffers. ES8388: not in the data used here, an estimate.
#if CODEC_CS4272
#define CODEC_DELAY_MS 1.02f
#else
#define CODEC_DELAY_MS 1.0f
#endif
// Buffers: bm_audio.h (DMA_DESC_NUM blocks, + up to one more by the start phase).
#define BUFFER_DELAY_MS (1000.0f * (BM_AUDIO_DMA_DESC_NUM + 0.5f) * BM_AUDIO_FRAMES / bm_SAMPLE_RATE)
#define BLOCK_US (1000000.0f * BM_AUDIO_FRAMES / bm_SAMPLE_RATE)

#define NVS_NAMESPACE "master"
#define NVS_KEY "settings"

#define TICK_US 10000
#define PUSH_US 50000      // settings moved by the panel go to the page at most this often,
#define PAGE_IDLE_US 1000000  // and only while it polls (it asks for the meters every 50 ms)

static ms_dsp_t dsp;
static ms_proto_t proto;

// New coefficients from the protocol task to the audio task.
static ms_coefs_t coefs_next;
static volatile bool coefs_new;
static portMUX_TYPE coefs_mux = portMUX_INITIALIZER_UNLOCKED;

static volatile uint32_t block_us_sum, block_us_max, block_count;
// `diag` (bench): since the last `diag`, blocks over their period and the
// longest block / gap between block starts.
static volatile uint32_t diag_blocks, diag_over, diag_max_us, diag_max_gap_us;
static int64_t diag_last_start_us;

// Largest meter values since the page last asked.
static ms_meters_t page_meters;
static float led_level;
static ms_led_t led;

// ---------------------------------------------------------------- noise check (bench)
//
// `noise ...` (bench, not used by the page; noise_line below): turns master's own suspected noise
// sources off one at a time, to find which one the outputs carry (noop, which has none of them, was far
// quieter than master on the S4 board, user 2026-12-07). Not saved: power-up is always normal.

enum { NOISE_LED_PWM, NOISE_LED_ON, NOISE_LED_OFF };
enum { NOISE_DSP_CHAIN, NOISE_DSP_SUM, NOISE_DSP_MUTE };
static volatile int noise_led = NOISE_LED_PWM;  // LED: PWM as the settings say, or held steady
static volatile bool noise_knobs = true;        // CV knobs read (ADC) every tick
// Idle cores: both wait for an interrupt (clock gated), the audio core (1) keeps running, or both do.
// Default spin since 0.5.2: sleeping cores wake for every 16-frame block, so the supply current steps at
// 3 kHz and the inputs picked up a 3 kHz tone at about -96 dBFS that the chain's make-up gain lifted to
// -67 dBFS at the outputs. Both cores running: -86 to -90 dBFS; the audio core alone: -80 to -83 (bench
// 2026-12-07, firmware/README.md). Costs ESP32-S3 current inside the +3V3 budget (Code.md).
enum { NOISE_IDLE_SLEEP, NOISE_IDLE_SPIN1, NOISE_IDLE_SPIN };
static volatile int noise_idle = NOISE_IDLE_SPIN;
static volatile int noise_dsp = NOISE_DSP_CHAIN;  // the chain, IN1 + IN2 to both outputs (noop), or the chain
                                                  // run with the outputs at digital zero

// The idle task of each core asks this before it waits for an interrupt: false = do not wait.
static bool noise_idle_hook0(void) { return noise_idle != NOISE_IDLE_SPIN; }
static bool noise_idle_hook1(void) { return noise_idle == NOISE_IDLE_SLEEP; }

// ---------------------------------------------------------------- bench test (core 1 part)
//
// `test ...` (bench, not used by the page; ms_bench_line below): the outputs play a
// test signal in place of the chain and the inputs are measured, for a loopback
// cable OUT L -> IN L, OUT R -> IN R. The chain stays off (outputs silent) after a
// measurement until `test off`: with the loop cable in, the chain would feed back.

enum { TEST_CHAIN, TEST_SILENT, TEST_TONE, TEST_IMPULSE };
// The tone fades in (raised cosine) and is measured from 500 ms on: a tone that starts at once
// throws the ADC's high-pass filter off DC, and its slow return read as -47 dB THD+N at 20 Hz.
#define TEST_FADE_FRAMES (bm_SAMPLE_RATE / 5)    // 200 ms
#define TEST_SETTLE_FRAMES (bm_SAMPLE_RATE / 2)  // 500 ms
#define TEST_IMPULSE_WINDOW 4096

typedef struct {
    int kind;
    float amp[2];          // OUT L / OUT R (tone amplitude, impulse height)
    float rot_c, rot_s;    // tone: rotation per frame
    double nb0, nb1, na1, na2;  // tone: notch at its frequency (b2 = b0), for THD+N; double: in float
                                // its zeros miss a low tone (only -32 dB at 20 Hz)
    uint32_t measure;      // frames measured after TEST_SETTLE_FRAMES
    int32_t *cap;          // capture: the measured input frames (L, R; 24-bit), or NULL
} test_cfg_t;

typedef struct {
    test_cfg_t cfg;
    float osc_c, osc_s;
    uint32_t t;            // frames since the start
    double sum[2], sum2[2], ic[2], qs[2], nsum[2], nsum2[2];
    double nz1[2], nz2[2];  // notch state (transposed direct form II)
    float peak[2], res_peak[2];
    uint32_t peak_at[2], res_peak_at[2];
    int64_t t0_us, t1_us;
    uint32_t f0, f1;
} test_run_t;

static test_cfg_t test_cfg_next;
static volatile bool test_start, test_done;
static volatile int test_kind = TEST_CHAIN;
static test_run_t test_run;
static portMUX_TYPE test_mux = portMUX_INITIALIZER_UNLOCKED;

static void IRAM_ATTR test_block(size_t frames, const int32_t *in, int32_t *out, int64_t start_us) {
    test_run_t *r = &test_run;
    if (test_start) {
        portENTER_CRITICAL(&test_mux);
        memset(r, 0, sizeof(*r));
        r->cfg = test_cfg_next;
        test_start = false;
        portEXIT_CRITICAL(&test_mux);
        r->osc_c = 1.0f;
        test_kind = r->cfg.kind;
    }
    const int kind = test_kind;
    const uint32_t m0 = TEST_SETTLE_FRAMES, m1 = TEST_SETTLE_FRAMES + r->cfg.measure;
    if (!test_done && kind >= TEST_SILENT && r->t >= m0 && r->t0_us == 0) {
        r->t0_us = start_us;
        r->f0 = r->t;
    }
    // fs_meas: frames between two block starts over their times (the block that reaches m1 ends the run
    // of a silent / impulse measurement, so its start is the second one).
    if (!test_done && kind >= TEST_SILENT && r->t0_us && r->t + frames >= m1 && r->t1_us == 0) {
        r->t1_us = start_us;
        r->f1 = r->t;
    }
    // A tone fades out after the measurement too: stopping at once kicks the ADC high-pass, and
    // the next run would measure its return.
    const uint32_t end = kind == TEST_TONE ? m1 + TEST_FADE_FRAMES : m1;
    float bs[2] = {0}, bs2[2] = {0}, bic[2] = {0}, bqs[2] = {0}, bns[2] = {0}, bns2[2] = {0};
    for (size_t i = 0; i < frames; i++) {
        float x[2] = {(float)(in[2 * i] >> 8) * (1.0f / 8388608.0f), (float)(in[2 * i + 1] >> 8) * (1.0f / 8388608.0f)};
        float y[2] = {0.0f, 0.0f};
        const float ref_c = r->osc_c, ref_s = r->osc_s;
        if (kind == TEST_TONE) {
            float env = 1.0f;
            if (r->t < TEST_FADE_FRAMES) env = 0.5f - 0.5f * cosf((float)M_PI * r->t / TEST_FADE_FRAMES);
            else if (r->t >= end) env = 0.0f;
            else if (r->t >= m1) env = 0.5f + 0.5f * cosf((float)M_PI * (r->t - m1) / TEST_FADE_FRAMES);
            y[0] = env * r->cfg.amp[0] * ref_s;
            y[1] = env * r->cfg.amp[1] * ref_s;
            float c = r->osc_c * r->cfg.rot_c - r->osc_s * r->cfg.rot_s;
            r->osc_s = r->osc_s * r->cfg.rot_c + r->osc_c * r->cfg.rot_s;
            r->osc_c = c;
        } else if (kind == TEST_IMPULSE && r->t == m0) {
            y[0] = r->cfg.amp[0];
            y[1] = r->cfg.amp[1];
        }
        float res[2] = {0.0f, 0.0f};
        if (kind == TEST_TONE) {
            for (int ch = 0; ch < 2; ch++) {
                double xd = x[ch], yd = r->cfg.nb0 * xd + r->nz1[ch];
                r->nz1[ch] = r->cfg.nb1 * xd - r->cfg.na1 * yd + r->nz2[ch];
                r->nz2[ch] = r->cfg.nb0 * xd - r->cfg.na2 * yd;
                res[ch] = (float)yd;
            }
        }
        if (!test_done && kind >= TEST_SILENT && r->t >= m0 && r->t < m1) {
            for (int ch = 0; ch < 2; ch++) {
                if (r->cfg.cap) r->cfg.cap[2 * (r->t - m0) + ch] = in[2 * i + ch] >> 8;
                bns[ch] += res[ch];
                if (fabsf(res[ch]) > r->res_peak[ch]) {
                    r->res_peak[ch] = fabsf(res[ch]);
                    r->res_peak_at[ch] = r->t - m0;
                }
                bns2[ch] += res[ch] * res[ch];
                bs[ch] += x[ch];
                bs2[ch] += x[ch] * x[ch];
                bic[ch] += x[ch] * ref_c;
                bqs[ch] += x[ch] * ref_s;
                float a = fabsf(x[ch]);
                if (a > r->peak[ch]) {
                    r->peak[ch] = a;
                    r->peak_at[ch] = r->t - m0;
                }
            }
        }
        for (int ch = 0; ch < 2; ch++) {
            float v = y[ch] > 0.99999f ? 0.99999f : (y[ch] < -1.0f ? -1.0f : y[ch]);
            out[2 * i + ch] = (int32_t)(v * 8388607.0f) * 256;
        }
        r->t++;
    }
    // The oscillator's length drifts with float rounding: pull it back to 1 once a block.
    if (kind == TEST_TONE) {
        float g = 1.5f - 0.5f * (r->osc_c * r->osc_c + r->osc_s * r->osc_s);
        r->osc_c *= g;
        r->osc_s *= g;
    }
    for (int ch = 0; ch < 2; ch++) {
        r->sum[ch] += bs[ch];
        r->sum2[ch] += bs2[ch];
        r->ic[ch] += bic[ch];
        r->qs[ch] += bqs[ch];
        r->nsum[ch] += bns[ch];
        r->nsum2[ch] += bns2[ch];
    }
    // Under the lock: a new run may have been asked for during this block (test_start set,
    // test_done cleared); this one must not mark that one done.
    portENTER_CRITICAL(&test_mux);
    if (!test_start && !test_done && kind >= TEST_SILENT && r->t >= end) {
        test_kind = TEST_SILENT;
        test_done = true;
    }
    portEXIT_CRITICAL(&test_mux);
}

// ---------------------------------------------------------------- audio (core 1)

static void IRAM_ATTR audio_loop(size_t frames, const int32_t *in, int32_t *out) {
    int64_t start_us = esp_timer_get_time();
    if (diag_last_start_us) {
        uint32_t gap = (uint32_t)(start_us - diag_last_start_us);
        if (gap > diag_max_gap_us) diag_max_gap_us = gap;
    }
    diag_last_start_us = start_us;
    if (coefs_new) {
        static ms_coefs_t c;
        portENTER_CRITICAL(&coefs_mux);
        c = coefs_next;
        coefs_new = false;
        portEXIT_CRITICAL(&coefs_mux);
        ms_dsp_set_coefs(&dsp, &c);
    }

    if (frames > BM_AUDIO_FRAMES) frames = BM_AUDIO_FRAMES;
    if (test_start || test_kind != TEST_CHAIN) {
        test_block(frames, in, out, start_us);
        diag_blocks++;
        return;
    }

    float kick[BM_AUDIO_FRAMES], mix[BM_AUDIO_FRAMES], y[BM_AUDIO_FRAMES];
    for (size_t i = 0; i < frames; i++) {
        kick[i] = (float)(in[2 * i] >> 8) * (1.0f / 8388608.0f);
        mix[i] = (float)(in[2 * i + 1] >> 8) * (1.0f / 8388608.0f);
    }
    const int dsp_mode = noise_dsp;
    if (dsp_mode == NOISE_DSP_SUM) {
        // noop's work: IN1 + IN2 to both outputs, clipped at full scale.
        for (size_t i = 0; i < frames; i++) {
            float s = kick[i] + mix[i];
            y[i] = s > 0.99999f ? 0.99999f : (s < -1.0f ? -1.0f : s);
        }
    } else {
        ms_dsp_process(&dsp, kick, mix, y, (int)frames);
    }
    const float out_gain = dsp_mode == NOISE_DSP_MUTE ? 0.0f : 1.0f;
    for (size_t i = 0; i < frames; i++) {
        int32_t q = (int32_t)(out_gain * y[i] * 8388607.0f) * 256;
        out[2 * i] = q;
        out[2 * i + 1] = q;
    }

    uint32_t used_us = (uint32_t)(esp_timer_get_time() - start_us);
    block_us_sum += used_us;
    block_count++;
    if (used_us > block_us_max) block_us_max = used_us;
    diag_blocks++;
    if (used_us > (uint32_t)BLOCK_US) diag_over++;
    if (used_us > diag_max_us) diag_max_us = used_us;
}

static void host_out(void *ctx, const char *line);

// diag|blocks=<n>|over=<n>|max_us=<us>|max_gap_us=<us>|period_us=<us>|rx_ovf=<n>|tx_ovf=<n>|tx_late=<n>
// The first four since the last `diag`, the I2S counts since power-up.
static void diag_line(void) {
    bm_audio_stats_t st;
    bm_audio_get_stats(&st);
    char line[200];
    snprintf(line, sizeof(line),
             "diag|blocks=%lu|over=%lu|max_us=%lu|max_gap_us=%lu|period_us=%.1f|rx_ovf=%lu|tx_ovf=%lu|tx_late=%lu",
             (unsigned long)diag_blocks, (unsigned long)diag_over, (unsigned long)diag_max_us,
             (unsigned long)diag_max_gap_us, (double)BLOCK_US, (unsigned long)st.rx_ovf, (unsigned long)st.tx_ovf,
             (unsigned long)st.tx_late);
    diag_blocks = diag_over = diag_max_us = diag_max_gap_us = 0;
    host_out(NULL, line);
}

static float db_of(double x) { return x > 1e-12 ? (float)(20.0 * log10(x)) : -240.0f; }

static bool parse_channels(const char *w, float amp, float out[2]) {
    if (!w || strcmp(w, "lr") == 0) out[0] = out[1] = amp;
    else if (strcmp(w, "l") == 0) out[0] = amp, out[1] = 0.0f;
    else if (strcmp(w, "r") == 0) out[0] = 0.0f, out[1] = amp;
    else return false;
    return true;
}

// Starts a run and waits for it (the main loop stops meanwhile; the audio does not).
static bool test_run_wait(const test_cfg_t *cfg) {
    portENTER_CRITICAL(&test_mux);
    test_cfg_next = *cfg;
    test_done = false;
    test_start = true;
    portEXIT_CRITICAL(&test_mux);
    uint32_t wait_ms = 2000 + 1000u * (TEST_SETTLE_FRAMES + TEST_FADE_FRAMES + cfg->measure) / bm_SAMPLE_RATE;
    for (uint32_t ms = 0; ms < wait_ms && !test_done; ms += 10) vTaskDelay(pdMS_TO_TICKS(10));
    if (!test_done) {
        test_start = false;
        test_kind = TEST_SILENT;
        host_out(NULL, "err|test: no audio blocks (no I2S clocks from the codec?)");
        return false;
    }
    return true;
}

// test codec | test off | test quiet [ms] | test tone <hz> <dBFS> [l|r|lr] [ms] | test latency [dBFS] [l|r|lr]
// | test capture <hz> <dBFS> [l|r|lr] [frames]
//   tone:    test|tone|hz=|dbfs=|ch=|frames=|fs_meas=|<c>_rms=|<c>_fund=|<c>_gain=|<c>_thdn=|<c>_dc=|<c>_peak=
//            |<c>_res_peak=<dBFS>@<frame>
//            (<c> = l, r: input level dBFS, the tone's level dBFS, in - out dB, THD+N dB (a Q 3 notch takes the tone out),
//            DC dBFS, peak dBFS, the largest residual sample and where it was: a click shows there)
//   quiet:   as tone, outputs silent (noise floor)
//   latency: test|latency|dbfs=|ch=|<c>_frames=|<c>_ms=|<c>_peak= (output frame -> input peak, the whole
//            loop: buffers + DAC + cable + ADC)
//   capture: a tone (0 Hz = silent outputs) and the raw input after the settling time:
//            test|capture|..., then cap|<frame>|<L R 24-bit hex, 32 frames per line> lines, cap|end
static void test_line(char *args) {
    char *argv[6] = {0};
    int argc = 0;
    for (char *w = strtok(args, " "); w && argc < 6; w = strtok(NULL, " ")) argv[argc++] = w;
    char line[512];
    test_cfg_t cfg = {.kind = TEST_SILENT};
    if (argc == 0 || strcmp(argv[0], "codec") == 0) {
        snprintf(line, sizeof(line), "test|codec|%s|ok=%d|id=0x%02x|fs=%d|mode=%s", CODEC_CS4272 ? "cs4272" : "es8388",
                 bm_audio_codec_ok(), bm_audio_codec_id(), bm_SAMPLE_RATE, test_kind == TEST_CHAIN ? "chain" : "test");
        host_out(NULL, line);
        return;
    }
    if (strcmp(argv[0], "off") == 0) {
        test_kind = TEST_CHAIN;
        host_out(NULL, "test|off");
        return;
    }
    const bool tone = strcmp(argv[0], "tone") == 0, quiet = strcmp(argv[0], "quiet") == 0;
    if (tone || quiet) {
        float hz = tone && argc > 1 ? strtof(argv[1], NULL) : 0.0f;
        float dbfs = tone && argc > 2 ? strtof(argv[2], NULL) : -240.0f;
        const char *ch = tone ? (argc > 3 ? argv[3] : NULL) : NULL;
        const char *ms_arg = tone ? (argc > 4 ? argv[4] : NULL) : (argc > 1 ? argv[1] : NULL);
        int ms = ms_arg ? atoi(ms_arg) : 1000;
        if ((tone && (argc < 3 || hz <= 0.0f || hz >= 0.5f * bm_SAMPLE_RATE || dbfs > 0.0f)) || ms < 10 || ms > 10000 ||
            !parse_channels(ch, powf(10.0f, dbfs / 20.0f), cfg.amp)) {
            host_out(NULL, "err|test tone <hz> <dBFS <= 0> [l|r|lr] [ms 10..10000] | test quiet [ms]");
            return;
        }
        uint32_t n = (uint32_t)ms * bm_SAMPLE_RATE / 1000;
        if (tone) {
            // A whole number of periods, so the tone's own power does not leak into the residual.
            uint32_t periods = (uint32_t)((float)n * hz / bm_SAMPLE_RATE);
            if (periods >= 1) n = (uint32_t)lroundf((float)periods * bm_SAMPLE_RATE / hz);
            float w = 2.0f * (float)M_PI * hz / bm_SAMPLE_RATE;
            cfg.kind = TEST_TONE;
            cfg.rot_c = cosf(w);
            cfg.rot_s = sinf(w);
            // RBJ notch, Q = 3: removes the tone, passes its harmonics (2nd: -0.2 dB). At the
            // oscillator's own frequency (its float rotation), so the zeros sit on the tone.
            double wd = atan2((double)cfg.rot_s, (double)cfg.rot_c);
            double alpha = sin(wd) / (2.0 * 3.0), a0 = 1.0 + alpha;
            cfg.nb0 = 1.0 / a0;
            cfg.nb1 = -2.0 * cos(wd) / a0;
            cfg.na1 = cfg.nb1;
            cfg.na2 = (1.0 - alpha) / a0;
        }
        cfg.measure = n;
        if (!test_run_wait(&cfg)) return;
        const test_run_t *r = &test_run;
        double fs_meas = r->t1_us > r->t0_us ? (double)(r->f1 - r->f0) * 1e6 / (double)(r->t1_us - r->t0_us) : 0.0;
        int len = snprintf(line, sizeof(line), "test|%s|hz=%.1f|dbfs=%.1f|ch=%s|frames=%lu|fs_meas=%.1f",
                           tone ? "tone" : "quiet", (double)hz, (double)dbfs, ch ? ch : "lr", (unsigned long)n, fs_meas);
        const char *names[2] = {"l", "r"};
        for (int c = 0; c < 2 && len < (int)sizeof(line); c++) {
            double mean = r->sum[c] / n;
            double ac = r->sum2[c] / n - mean * mean;
            if (ac < 0.0) ac = 0.0;
            // Lock-in: the tone's amplitude from the input against the generated sine / cosine.
            double fund = 2.0 * sqrt(r->ic[c] * r->ic[c] + r->qs[c] * r->qs[c]) / n;
            double fund_p = 0.5 * fund * fund;
            // All but the tone: the notched input's AC power.
            double nmean = r->nsum[c] / n;
            double rest = r->nsum2[c] / n - nmean * nmean;
            if (rest < 1e-24) rest = 1e-24;
            len += snprintf(line + len, sizeof(line) - len, "|%s_rms=%.2f|%s_fund=%.2f|%s_gain=%.2f|%s_thdn=%.1f|%s_dc=%.1f|%s_peak=%.2f|%s_res_peak=%.1f@%lu",
                            names[c], (double)db_of(sqrt(ac)), names[c], (double)db_of(fund / M_SQRT2), names[c],
                            tone && cfg.amp[c] > 0.0f ? (double)(db_of(fund) - db_of(cfg.amp[c])) : 0.0, names[c],
                            tone && fund_p > 0.0 ? 10.0 * log10(rest / fund_p) : 0.0, names[c], (double)db_of(fabs(mean)),
                            names[c], (double)db_of(r->peak[c]), names[c], (double)db_of(r->res_peak[c]),
                            (unsigned long)r->res_peak_at[c]);
        }
        host_out(NULL, line);
        return;
    }
    if (strcmp(argv[0], "capture") == 0) {
        float hz = argc > 1 ? strtof(argv[1], NULL) : 0.0f;
        float dbfs = argc > 2 ? strtof(argv[2], NULL) : -240.0f;
        const char *ch = argc > 3 ? argv[3] : NULL;
        int n = argc > 4 ? atoi(argv[4]) : 16384;
        if (hz < 0.0f || hz >= 0.5f * bm_SAMPLE_RATE || dbfs > 0.0f || n < 16 || n > 32768 ||
            !parse_channels(ch, hz > 0.0f ? powf(10.0f, dbfs / 20.0f) : 0.0f, cfg.amp)) {
            host_out(NULL, "err|test capture <hz, 0 = silent> <dBFS <= 0> [l|r|lr] [frames 16..32768]");
            return;
        }
        cfg.cap = malloc((size_t)n * 2 * sizeof(int32_t));
        if (!cfg.cap) {
            host_out(NULL, "err|test capture: no memory");
            return;
        }
        if (hz > 0.0f) {
            float w = 2.0f * (float)M_PI * hz / bm_SAMPLE_RATE;
            cfg.kind = TEST_TONE;
            cfg.rot_c = cosf(w);
            cfg.rot_s = sinf(w);
            cfg.nb0 = 1.0;  // notch unused: pass-through
        }
        cfg.measure = (uint32_t)n;
        if (test_run_wait(&cfg)) {
            snprintf(line, sizeof(line), "test|capture|hz=%.1f|dbfs=%.1f|ch=%s|frames=%d", (double)hz, (double)dbfs,
                     ch ? ch : "lr", n);
            host_out(NULL, line);
            // cap|<first frame>|<L R as 6 hex digits each, 32 frames per line>
            for (int f = 0; f < n; f += 32) {
                int len = snprintf(line, sizeof(line), "cap|%d|", f);
                for (int k = f; k < f + 32 && k < n; k++) {
                    len += snprintf(line + len, sizeof(line) - len, "%06lx%06lx",
                                    (unsigned long)(cfg.cap[2 * k] & 0xFFFFFF), (unsigned long)(cfg.cap[2 * k + 1] & 0xFFFFFF));
                }
                host_out(NULL, line);
            }
            host_out(NULL, "cap|end");
        }
        free(cfg.cap);
        return;
    }
    if (strcmp(argv[0], "latency") == 0) {
        float dbfs = argc > 1 ? strtof(argv[1], NULL) : -6.0f;
        const char *ch = argc > 2 ? argv[2] : NULL;
        if (dbfs > 0.0f || !parse_channels(ch, powf(10.0f, dbfs / 20.0f), cfg.amp)) {
            host_out(NULL, "err|test latency [dBFS <= 0] [l|r|lr]");
            return;
        }
        cfg.kind = TEST_IMPULSE;
        cfg.measure = TEST_IMPULSE_WINDOW;
        if (!test_run_wait(&cfg)) return;
        const test_run_t *r = &test_run;
        snprintf(line, sizeof(line),
                 "test|latency|dbfs=%.1f|ch=%s|l_frames=%lu|l_ms=%.3f|l_peak=%.2f|r_frames=%lu|r_ms=%.3f|r_peak=%.2f",
                 (double)dbfs, ch ? ch : "lr", (unsigned long)r->peak_at[0],
                 1000.0 * r->peak_at[0] / bm_SAMPLE_RATE, (double)db_of(r->peak[0]), (unsigned long)r->peak_at[1],
                 1000.0 * r->peak_at[1] / bm_SAMPLE_RATE, (double)db_of(r->peak[1]));
        host_out(NULL, line);
        return;
    }
    host_out(NULL, "err|test codec | off | quiet [ms] | tone <hz> <dBFS> [l|r|lr] [ms] | latency [dBFS] [l|r|lr] | capture <hz> <dBFS> [l|r|lr] [frames]");
}

// noise | noise led pwm|on|off | noise knobs on|off | noise idle sleep|spin1|spin | noise dsp chain|sum|mute
//   led:   the MODE LED as the settings say (PWM, 5 kHz) or held steady on / off
//   knobs: the CV knobs read every 10 ms (ADC), or not (the settings keep the last reading)
//   idle:  idle cores wait for an interrupt (sleep: the clock stops, the supply current follows the
//          audio blocks, 3 kHz), the audio core keeps running (spin1) or both do (spin, the default)
//   dsp:   the chain, noop's IN1 + IN2 to both outputs, or the chain with the outputs at digital zero
//   answer: noise|led=..|knobs=..|idle=..|dsp=.. (the state after the change)
static void noise_line(char *args) {
    static const char *led_names[] = {"pwm", "on", "off"}, *dsp_names[] = {"chain", "sum", "mute"},
                      *idle_names[] = {"sleep", "spin1", "spin"};
    char *what = strtok(args, " "), *val = strtok(NULL, " ");
    bool ok = !what;
    if (what && val) {
        if (strcmp(what, "led") == 0) {
            for (int i = 0; i < 3; i++) {
                if (strcmp(val, led_names[i]) == 0) {
                    noise_led = i;
                    if (i == NOISE_LED_PWM) led_level = -1.0f;  // update_led sets the duty (and the PWM) again
                    else bm_led_steady(i == NOISE_LED_ON);
                    ok = true;
                }
            }
        } else if (strcmp(what, "knobs") == 0 && (strcmp(val, "on") == 0 || strcmp(val, "off") == 0)) {
            noise_knobs = strcmp(val, "on") == 0;
            ok = true;
        } else if (strcmp(what, "idle") == 0) {
            for (int i = 0; i < 3; i++) {
                if (strcmp(val, idle_names[i]) == 0) {
                    noise_idle = i;
                    ok = true;
                }
            }
        } else if (strcmp(what, "dsp") == 0) {
            for (int i = 0; i < 3; i++) {
                if (strcmp(val, dsp_names[i]) == 0) {
                    noise_dsp = i;
                    ok = true;
                }
            }
        }
    }
    if (!ok) {
        host_out(NULL, "err|noise [led pwm|on|off] [knobs on|off] [idle sleep|spin1|spin] [dsp chain|sum|mute]");
        return;
    }
    char line[100];
    snprintf(line, sizeof(line), "noise|led=%s|knobs=%s|idle=%s|dsp=%s", led_names[noise_led],
             noise_knobs ? "on" : "off", idle_names[noise_idle], dsp_names[noise_dsp]);
    host_out(NULL, line);
}

// ---------------------------------------------------------------- protocol host

static void host_out(void *ctx, const char *line) {
    if (!usb_serial_jtag_is_connected()) return;
    usb_serial_jtag_write_bytes(line, strlen(line), pdMS_TO_TICKS(100));
    usb_serial_jtag_write_bytes("\n", 1, pdMS_TO_TICKS(100));
}

// A flash write stops the audio for a moment: saving is a setup step.
static bool host_save(void *ctx, const char *text) {
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(nvs, NVS_KEY, text, strlen(text) + 1);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    return err == ESP_OK;
}

static bool host_load(void *ctx, char *text, size_t cap) {
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) return false;
    size_t len = cap;
    esp_err_t err = nvs_get_blob(nvs, NVS_KEY, text, &len);
    nvs_close(nvs);
    if (err != ESP_OK || len == 0) return false;
    text[len - 1] = 0;
    return true;
}

static void host_apply(void *ctx, const float values[MS_P_COUNT]) {
    static ms_coefs_t c;
    ms_coefs_from_params(values, (float)bm_SAMPLE_RATE, BM_AUDIO_FRAMES, &c);
    portENTER_CRITICAL(&coefs_mux);
    coefs_next = c;
    coefs_new = true;
    portEXIT_CRITICAL(&coefs_mux);
}

static void merge_meters(ms_meters_t *into, const ms_meters_t *from) {
    const float *src = (const float *)from;
    float *dst = (float *)into;
    for (size_t i = 0; i < sizeof(ms_meters_t) / sizeof(float); i++) {
        if (src[i] > dst[i]) dst[i] = src[i];
    }
}

static void host_meters(void *ctx, ms_meters_t *m) {
    *m = page_meters;
    memset(&page_meters, 0, sizeof(page_meters));
}

static void host_status(void *ctx, ms_status_t *st) {
    st->fs = (float)bm_SAMPLE_RATE;
    st->block = BM_AUDIO_FRAMES;
    st->io_ms = CODEC_DELAY_MS + BUFFER_DELAY_MS;
    uint32_t sum = block_us_sum, count = block_count, max = block_us_max;
    block_us_sum = 0;
    block_count = 0;
    block_us_max = 0;
    st->cpu = count ? 100.0f * (float)sum / ((float)count * BLOCK_US) : 0.0f;
    st->cpu_max = 100.0f * (float)max / BLOCK_US;
    st->led = led_level;
}

// ---------------------------------------------------------------- main task

static void setup_storage(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

static void setup_serial(void) {
    // Room for the whole `desc` answer; the log goes through the same driver.
    usb_serial_jtag_driver_config_t config = {.tx_buffer_size = 12288, .rx_buffer_size = 1024};
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&config));
    usb_serial_jtag_vfs_use_driver();
}

static void update_led(int64_t now_us, float dt_s, const ms_meters_t *m) {
    float level = ms_led_run(&led, proto.values, m, ms_ctl_engaged(&proto.ctl, proto.values),
                             (uint32_t)(now_us / 1000), dt_s);
    if (noise_led != NOISE_LED_PWM) return;  // held steady by `noise led`
    if (level != led_level) bm_set_led_brightness(level);
    led_level = level;
}

void app_main(void) {
    ESP_LOGI(TAG, "Starting %s_%s", FIRMWARE_NAME, FIRMWARE_VERSION);
    bm_setup_led();
    led_level = -1.0f;
    ms_io_setup();
    setup_storage();
    setup_serial();

    // Saved settings (or the factory ones) into the chain, then start the audio.
    ms_host_t host = {
        .out = host_out,
        .save = host_save,
        .load = host_load,
        .apply = host_apply,
        .meters = host_meters,
        .status = host_status,
    };
    ms_proto_init(&proto, &host);
    ms_dsp_init(&dsp, &coefs_next);
    coefs_new = false;
    bm_audio_config_t audio_config = {.audio_loop = audio_loop};
    bm_setup_audio(audio_config);
    ESP_ERROR_CHECK(esp_register_freertos_idle_hook_for_cpu(noise_idle_hook0, PRO_CPU_NUM));
    ESP_ERROR_CHECK(esp_register_freertos_idle_hook_for_cpu(noise_idle_hook1, APP_CPU_NUM));

    static char line[160];
    size_t line_len = 0;
    bool line_overflow = false;
    int64_t next_tick_us = 0, next_push_us = 0, last_tick_us = esp_timer_get_time(), last_rx_us = -PAGE_IDLE_US;
    while (1) {
        uint8_t rx[64];
        int n = usb_serial_jtag_read_bytes(rx, sizeof(rx), pdMS_TO_TICKS(10));
        if (n > 0) last_rx_us = esp_timer_get_time();
        for (int i = 0; i < n; i++) {
            if (rx[i] != '\n' && rx[i] != '\r') {
                if (line_len < sizeof(line) - 1) line[line_len++] = (char)rx[i];
                else line_overflow = true;
                continue;
            }
            line[line_len] = 0;
            if (line_overflow) host_out(NULL, "err|line too long");
            else if (strcmp(line, "diag") == 0) diag_line();
            else if (strcmp(line, "test") == 0 || strncmp(line, "test ", 5) == 0) test_line(line + 4);
            else if (strcmp(line, "noise") == 0 || strncmp(line, "noise ", 6) == 0) noise_line(line + 5);
            else if (line_len) ms_proto_line(&proto, line);
            line_len = 0;
            line_overflow = false;
        }

        int64_t now_us = esp_timer_get_time();
        if (now_us < next_tick_us) continue;
        next_tick_us = now_us + TICK_US;
        float dt_s = (float)(now_us - last_tick_us) * 1e-6f;
        last_tick_us = now_us;

        // The panel: knobs and button into the settings (applied like a `set`).
        static float cv[2];
        if (noise_knobs) ms_io_read_cv(cv);
        ms_proto_controls(&proto, cv, ms_io_button(), (uint32_t)(now_us / 1000));
        if (now_us >= next_push_us && now_us - last_rx_us < PAGE_IDLE_US) {
            next_push_us = now_us + PUSH_US;
            ms_proto_push(&proto);
        }

        ms_meters_t fresh;
        ms_dsp_take_meters(&dsp, &fresh);
        merge_meters(&page_meters, &fresh);
        update_led(now_us, dt_s, &fresh);
    }
}
