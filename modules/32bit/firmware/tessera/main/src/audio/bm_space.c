#include "audio/bm_space.h"

#include <string.h>

#include "audio/bm_dsp.h"
#include "lib/bm_utils.h"

#define TWO_PI 6.28318531f
#define ECHO_MAX (1u << 17)          // 2.97 s
#define ECHO_MIN (1u << 13)
#define ECHO_MOD 26.0f               // frames of tap modulation
#define LINE_MOD 11.0f
#define AP_G 0.62f
#define DENORM 1e-20f

// Primes, 47..115 ms: long lines for a smooth late field, one set for both sides.
static const int32_t LINE_LEN[BM_SPACE_LINES] = {2089, 2423, 2753, 3137, 3547, 4001, 4513, 5077};
static const int32_t AP_LEN[2][BM_SPACE_AP] = {{149, 331, 607, 1093}, {173, 367, 571, 1151}};
static const int32_t ECHO_AP_LEN[2][2] = {{421, 937}, {479, 859}};

static float smoothstep(float a, float b, float x) {
    const float t = bm_clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static void line_init(bm_space_line_t *d, int32_t size) {
    d->buf = (float *)allocate_fast(sizeof(float) * (size_t)size);
    d->size = d->buf != NULL ? size : 0;
    d->pos = 0;
}

static void line_free(bm_space_line_t *d) {
    if (d->buf != NULL) free_psram(d->buf);
    d->buf = NULL;
    d->size = 0;
}

void bm_space_init(bm_space_t *s) {
    memset(s, 0, sizeof(*s));
    for (uint32_t n = ECHO_MAX; n >= ECHO_MIN && s->echo == NULL; n >>= 1) {
        s->echo = (int16_t *)allocate_fast_or_psram(sizeof(int16_t) * 2 * n, n > (1u << 14));
        s->echo_size = n;
    }
    for (int i = 0; i < BM_SPACE_LINES; i++) line_init(&s->line[i], LINE_LEN[i] + (int32_t)LINE_MOD + 4);
    for (int c = 0; c < 2; c++) {
        for (int i = 0; i < BM_SPACE_AP; i++) line_init(&s->ap[c][i], AP_LEN[c][i]);
        for (int i = 0; i < 2; i++) line_init(&s->echo_ap[c][i], ECHO_AP_LEN[c][i]);
    }
    s->delay_frames = s->tap[0] = s->tap[1] = 0.375f * BM_FS;
    s->g_dry = 1.0f;
}

void bm_space_destroy(bm_space_t *s) {
    if (s->echo != NULL) free_psram(s->echo);
    s->echo = NULL;
    for (int i = 0; i < BM_SPACE_LINES; i++) line_free(&s->line[i]);
    for (int c = 0; c < 2; c++) {
        for (int i = 0; i < BM_SPACE_AP; i++) line_free(&s->ap[c][i]);
        for (int i = 0; i < 2; i++) line_free(&s->echo_ap[c][i]);
    }
}

static void allpass(bm_space_line_t *d, float *x, int n) {
    int32_t p = d->pos;
    float *b = d->buf;
    for (int i = 0; i < n; i++) {
        const float z = b[p];
        const float v = x[i] - AP_G * z;
        b[p] = v;
        x[i] = z + AP_G * v;
        if (++p == d->size) p = 0;
    }
    d->pos = p;
}

static inline int16_t to_i16(float x) {
    return (int16_t)(bm_tanh(x * 0.8f) * 32767.0f);
}

// Delay tap `t` frames back, linear interpolation, `slide` frames of change across the block.
static void echo_read(const bm_space_t *s, float t, float slide, int c, float gain, float *out) {
    const uint32_t mask = s->echo_size - 1;
    const float step = 1.0f - slide / (float)BM_BLOCK;
    const float whole = floorf(t);
    float at = 1.0f - (t - whole);                    // 0..1 past the base frame
    const uint32_t base = s->echo_pos - (uint32_t)whole - 1;
    for (int i = 0; i < BM_BLOCK; i++) {
        const int32_t k = (int32_t)at;
        const float f = at - (float)k;
        const float a = s->echo[2 * ((base + (uint32_t)k) & mask) + (uint32_t)c];
        const float b = s->echo[2 * ((base + (uint32_t)k + 1) & mask) + (uint32_t)c];
        out[i] += gain * (a + f * (b - a));
        at += step;
    }
}

static void echo_process(bm_space_t *s, const float *l, const float *r, float *el, float *er) {
    memset(el, 0, sizeof(float) * BM_BLOCK);
    memset(er, 0, sizeof(float) * BM_BLOCK);
    if (s->echo == NULL) return;

    // A new delay time (tempo) fades in over ~60 ms instead of bending the pitch.
    float want = s->delay_frames;
    const float longest = (float)s->echo_size - 256.0f;
    while (want > longest) want *= 0.5f;
    if (want < 256.0f) want = 256.0f;
    if (s->xfade <= 0.0f && fabsf(want - s->tap[0]) > 0.004f * s->tap[0]) {
        s->tap[1] = want;
        s->xfade = 1e-6f;
    }
    const float x = s->xfade;
    const float m0 = ECHO_MOD * sinf(s->lfo), n0 = ECHO_MOD * cosf(s->lfo);
    s->lfo += TWO_PI * 0.37f * (float)BM_BLOCK / BM_FS;
    if (s->lfo > TWO_PI) s->lfo -= TWO_PI;
    const float m1 = ECHO_MOD * sinf(s->lfo), n1 = ECHO_MOD * cosf(s->lfo);
    const float unit = 1.25f / 32767.0f;
    echo_read(s, s->tap[0] + m0, m1 - m0, 0, unit * (1.0f - x), el);
    echo_read(s, s->tap[0] + n0, n1 - n0, 1, unit * (1.0f - x), er);
    if (x > 0.0f) {
        echo_read(s, s->tap[1] + m0, m1 - m0, 0, unit * x, el);
        echo_read(s, s->tap[1] + n0, n1 - n0, 1, unit * x, er);
        s->xfade += (float)BM_BLOCK / (0.06f * BM_FS);
        if (s->xfade >= 1.0f) {
            s->tap[0] = s->tap[1];
            s->xfade = 0.0f;
        }
    }

    // Tone in the loop: 160 Hz high-pass, 4.5 kHz low-pass; then diffusion.
    float *e[2] = {el, er};
    for (int c = 0; c < 2; c++) {
        float lp = s->lp[c], hp = s->hp[c];
        for (int i = 0; i < BM_BLOCK; i++) {
            lp += 0.473f * (e[c][i] - lp) + DENORM;
            hp += 0.0225f * (lp - hp);
            e[c][i] = lp - hp;
        }
        s->lp[c] = lp;
        s->hp[c] = hp;
        for (int i = 0; i < 2; i++) allpass(&s->echo_ap[c][i], e[c], BM_BLOCK);
    }

    // Ping-pong: the input goes in on the left, each side feeds the other.
    const uint32_t mask = s->echo_size - 1;
    int16_t *p = s->echo + 2 * (s->echo_pos & mask);
    for (int i = 0; i < BM_BLOCK; i++) {
        p[2 * i] = to_i16(0.5f * (l[i] + r[i]) + s->fb * er[i]);
        p[2 * i + 1] = to_i16(s->fb * el[i] + 0.25f * (r[i] - l[i]));
    }
    s->echo_pos += BM_BLOCK;
}

static inline void hadamard8(float *x) {
#define BF(a, b) do { const float t_ = x[a]; x[a] = t_ + x[b]; x[b] = t_ - x[b]; } while (0)
    BF(0, 1); BF(2, 3); BF(4, 5); BF(6, 7);
    BF(0, 2); BF(1, 3); BF(4, 6); BF(5, 7);
    BF(0, 4); BF(1, 5); BF(2, 6); BF(3, 7);
#undef BF
}

static void reverb_process(bm_space_t *s, float *l, float *r) {
    if (s->line[BM_SPACE_LINES - 1].size == 0) {
        memset(l, 0, sizeof(float) * BM_BLOCK);
        memset(r, 0, sizeof(float) * BM_BLOCK);
        return;
    }
    float *in[2] = {l, r};
    for (int c = 0; c < 2; c++) {
        float lp = s->in_lp[c], hp = s->in_hp[c];
        for (int i = 0; i < BM_BLOCK; i++) {
            lp += 0.68f * (in[c][i] - lp) + DENORM;   // ~8 kHz
            hp += 0.0142f * (lp - hp);                // 100 Hz
            in[c][i] = lp - hp;
        }
        s->in_lp[c] = lp;
        s->in_hp[c] = hp;
        for (int i = 0; i < BM_SPACE_AP; i++) allpass(&s->ap[c][i], in[c], BM_BLOCK);
    }

    float mod_to[BM_SPACE_LINES];
    for (int k = 0; k < 2; k++) {
        s->rlfo[k] += TWO_PI * (k ? 0.71f : 0.43f) * (float)BM_BLOCK / BM_FS;
        if (s->rlfo[k] > TWO_PI) s->rlfo[k] -= TWO_PI;
    }
    const float q[4] = {sinf(s->rlfo[0]), cosf(s->rlfo[0]), sinf(s->rlfo[1]), cosf(s->rlfo[1])};
    for (int k = 0; k < BM_SPACE_LINES; k++) {
        mod_to[k] = LINE_MOD * (0.5f + 0.5f * (k < 4 ? q[k] : -q[k - 4]));
    }

    for (int pos = 0; pos < BM_BLOCK; pos += BM_CHUNK) {
        float y[BM_CHUNK][BM_SPACE_LINES];
        for (int k = 0; k < BM_SPACE_LINES; k++) {
            const bm_space_line_t *d = &s->line[k];
            const float dm = (mod_to[k] - s->mod[k]) / (float)BM_BLOCK;
            float back = (float)LINE_LEN[k] + s->mod[k] + dm * (float)pos;
            const float gain = s->gain[k], pole = s->pole[k];
            float z = s->damp[k];
            int32_t p = d->pos;
            for (int i = 0; i < BM_CHUNK; i++) {
                const int32_t b = (int32_t)back;
                const float f = back - (float)b;
                int32_t a = p - b;
                if (a < 0) a += d->size;
                const int32_t a1 = a == 0 ? d->size - 1 : a - 1;
                const float v = d->buf[a] + f * (d->buf[a1] - d->buf[a]);
                z = gain * v + pole * (z - gain * v) + DENORM;
                y[i][k] = z;
                back += dm;
                if (++p == d->size) p = 0;
            }
            s->damp[k] = z;
        }
        for (int i = 0; i < BM_CHUNK; i++) {
            const float il = l[pos + i], ir = r[pos + i];
            float *v = y[i];
            l[pos + i] = 0.5f * (v[0] - v[2] + v[4] - v[6]);
            r[pos + i] = 0.5f * (v[1] - v[3] + v[5] - v[7]);
            hadamard8(v);
            for (int k = 0; k < BM_SPACE_LINES; k++) {
                bm_space_line_t *d = &s->line[k];
                d->buf[d->pos] = 0.35355339f * v[k] + ((k & 1) ? ir : il) * 0.5f;
                if (++d->pos == d->size) d->pos = 0;
            }
        }
    }
    memcpy(s->mod, mod_to, sizeof(mod_to));
}

void bm_space_process(bm_space_t *s, float *l, float *r) {
    s->amt += 0.03f * (bm_clampf(s->amount, 0.0f, 1.0f) - s->amt);
    const float a = s->amt;
    const float rt = 1.2f * powf(10.0f, a);           // 1.2 .. 12 s
    s->fb = 0.3f + 0.4f * a;
    const float dry_to = 1.0f - 0.65f * smoothstep(0.55f, 1.0f, a);
    const float echo_to = 0.6f * smoothstep(0.01f, 0.35f, a);
    // Longer tails hold more energy: lower them so the level stays even along the knob.
    const float rev_to = 1.5f * smoothstep(0.08f, 0.85f, a) / sqrtf(rt);
    for (int k = 0; k < BM_SPACE_LINES; k++) {
        // RT60 at DC, a quarter to a half of it at the top.
        const float dc = exp2f(-9.9657843f * (float)LINE_LEN[k] / (BM_FS * rt));
        const float ny = exp2f(-9.9657843f * (float)LINE_LEN[k] / (BM_FS * rt * 0.3f));
        s->gain[k] = dc;
        s->pole[k] = (dc - ny) / (dc + ny);
    }

    float el[BM_BLOCK], er[BM_BLOCK], rl[BM_BLOCK], rr[BM_BLOCK];
    echo_process(s, l, r, el, er);
    for (int i = 0; i < BM_BLOCK; i++) {
        rl[i] = 0.7f * l[i] + 0.6f * el[i];
        rr[i] = 0.7f * r[i] + 0.6f * er[i];
    }
    reverb_process(s, rl, rr);

    float gd = s->g_dry, ge = s->g_echo, gr = s->g_rev;
    const float dd = (dry_to - gd) / BM_BLOCK, de = (echo_to - ge) / BM_BLOCK, dr = (rev_to - gr) / BM_BLOCK;
    for (int i = 0; i < BM_BLOCK; i++) {
        l[i] = gd * l[i] + ge * el[i] + gr * rl[i];
        r[i] = gd * r[i] + ge * er[i] + gr * rr[i];
        gd += dd;
        ge += de;
        gr += dr;
    }
    s->g_dry = dry_to;
    s->g_echo = echo_to;
    s->g_rev = rev_to;
}
