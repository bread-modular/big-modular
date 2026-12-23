#include "audio/bm_ladder.h"

#include <string.h>

#include "audio/bm_dsp.h"

// Same levels as CPX4: 0.25 into the ladder keeps its tanh nearly linear for Off / Peak,
// Sing (self-oscillation) is trimmed 6 dB.
#define DRIVE 0.25f
#define SMOOTH 0.07f                 // per 16-sample chunk: ~5 ms
#define TOP_FADE_OCT 1.0f            // resonance fades out over the top octave (no 17 kHz whistle)

static const float STEP_K[BM_LADDER_STEPS] = {0.0f, 3.0f, 4.1f};
static const float STEP_TRIM[BM_LADDER_STEPS] = {1.0f, 1.0f, 0.5f};

void bm_ladder_init(bm_ladder_t *f) {
    memset(f, 0, sizeof(*f));
    f->cutoff = 1.0f;
    f->oct = BM_LADDER_OCTAVES;
    f->trim = 1.0f;
}

float bm_ladder_hz(const bm_ladder_t *f) {
    return BM_LADDER_MIN_HZ * exp2f(f->oct);
}

// The coefficients ramp across each chunk: no zipper on a cutoff sweep or a resonance step.
typedef struct {
    float G, k, inv, gain;
} coeffs_t;

static void coeffs(const bm_ladder_t *f, coeffs_t *c) {
    const float g = tanf(fminf(3.14159265f / BM_FS * bm_ladder_hz(f), 0.4f * 3.14159265f));
    c->G = g / (1.0f + g);
    c->k = f->k;
    c->inv = 1.0f / (1.0f + f->k * c->G * c->G * c->G * c->G);
    c->gain = (1.0f + f->k) * f->trim / DRIVE;
}

static void run(float *s, float *x, int n, coeffs_t c, const coeffs_t *d) {
    float s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
    for (int i = 0; i < n; i++) {
        c.G += d->G;
        c.k += d->k;
        c.inv += d->inv;
        c.gain += d->gain;
        const float G = c.G;
        // Loop solved for the stage input u: y4 = G^4 u + S.
        const float S = (((s0 * G + s1) * G + s2) * G + s3) * (1.0f - G);
        const float u = bm_tanh((x[i] * DRIVE - c.k * S) * c.inv);
        float v = (u - s0) * G;
        float y = v + s0;
        s0 = y + v;
        v = (y - s1) * G; y = v + s1; s1 = y + v;
        v = (y - s2) * G; y = v + s2; s2 = y + v;
        v = (y - s3) * G; y = v + s3; s3 = y + v;
        x[i] = y * c.gain;
    }
    s[0] = s0 + 1e-20f; s[1] = s1; s[2] = s2; s[3] = s3;   // keeps the tail out of denormals
}

void bm_ladder_process(bm_ladder_t *f, float *l, float *r, int frames) {
    const int step = f->step;
    coeffs_t from, to;
    coeffs(f, &from);
    for (int pos = 0; pos < frames; pos += BM_CHUNK) {
        const int n = frames - pos < BM_CHUNK ? frames - pos : BM_CHUNK;
        f->oct += SMOOTH * (f->cutoff * BM_LADDER_OCTAVES - f->oct);
        f->trim += SMOOTH * (STEP_TRIM[step] - f->trim);
        const float top = bm_clampf((BM_LADDER_OCTAVES - f->oct) / TOP_FADE_OCT, 0.0f, 1.0f);
        f->k += SMOOTH * (STEP_K[step] * top - f->k);
        coeffs(f, &to);
        const float r_n = 1.0f / (float)n;
        const coeffs_t d = {(to.G - from.G) * r_n, (to.k - from.k) * r_n,
                            (to.inv - from.inv) * r_n, (to.gain - from.gain) * r_n};
        run(f->s[0], l + pos, n, from, &d);
        run(f->s[1], r + pos, n, from, &d);
        from = to;
    }
}
