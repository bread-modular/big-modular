#include "audio/bm_glue.h"

#include <string.h>

#include "audio/bm_dsp.h"

#define BIAS 0.12f                   // even harmonics
#define PRE 0.55f                    // into the tanh: ~1 % THD at half scale
#define DC_COEFF 0.9985f             // ~10 Hz
#define THRESH 0.25f                 // -12 dBFS
#define SLOPE (1.0f - 1.0f / 2.5f)   // 2.5 : 1
#define MAKEUP 1.25f
#define ATTACK 0.045f                // per 16-sample chunk: ~8 ms
#define RELEASE 0.0018f              // ~200 ms
#define KNEE 0.7f
#define CEIL 0.97f

void bm_glue_init(bm_glue_t *g) {
    memset(g, 0, sizeof(*g));
    g->gain = 1.0f;
}

void bm_glue_drive(bm_glue_t *g, float *l, float *r, int frames) {
    const float off = bm_tanh(BIAS);
    const float norm = 1.0f / (PRE * (1.0f - off * off));    // unity gain for small signals
    float *ch[2] = {l, r};
    for (int c = 0; c < 2; c++) {
        float x1 = g->dc_x[c], y1 = g->dc_y[c];
        for (int i = 0; i < frames; i++) {
            const float x = (bm_tanh(ch[c][i] * PRE + BIAS) - off) * norm;
            y1 = x - x1 + DC_COEFF * y1 + 1e-20f;
            x1 = x;
            ch[c][i] = y1;
        }
        g->dc_x[c] = x1;
        g->dc_y[c] = y1;
    }
}

static inline float ceiling(float x) {
    const float a = fabsf(x);
    if (a <= KNEE) return x;
    const float y = KNEE + (CEIL - KNEE) * bm_tanh((a - KNEE) / (CEIL - KNEE));
    return x < 0.0f ? -y : y;
}

void bm_glue_finish(bm_glue_t *g, float *l, float *r, int frames) {
    for (int pos = 0; pos < frames; pos += BM_CHUNK) {
        const int n = frames - pos < BM_CHUNK ? frames - pos : BM_CHUNK;
        float pk = 0.0f;
        for (int i = pos; i < pos + n; i++) {
            const float a = fabsf(l[i]), b = fabsf(r[i]);
            if (a > pk) pk = a;
            if (b > pk) pk = b;
        }
        g->env += (pk - g->env) * (pk > g->env ? ATTACK : RELEASE);
        const float target = MAKEUP * (g->env > THRESH ? powf(g->env / THRESH, -SLOPE) : 1.0f);
        float now = g->gain;
        const float step = (target - now) / (float)n;
        for (int i = pos; i < pos + n; i++) {
            now += step;
            l[i] = ceiling(l[i] * now);
            r[i] = ceiling(r[i] * now);
        }
        g->gain = target;
    }
}
