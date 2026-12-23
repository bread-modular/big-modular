#include "audio/bm_mosaic.h"

#include <string.h>

#include "audio/bm_dsp.h"
#include "lib/bm_utils.h"

#define RING_MAX (1u << 19)          // 11.9 s
#define RING_MIN (1u << 13)
#define MARGIN 48                    // frames behind the input (decimator delay + interpolation)
#define MIN_LEN 530                  // 12 ms
#define MAX_LEN 176400               // 4 s
#define LOCK_BEATS 16.0f              // 4 bars
#define LOCK_SPARE 1024.0f            // ring kept free of the loop: fade-out, margin, decimator delay
#define BAR_BEATS 4.0
#define PATTERN_LEN 32
#define Q32 4294967296.0

// Delay of each level's samples, in input frames.
static const int LEVEL_DELAY[BM_MOSAIC_LEVELS] = {0, 11, 33};

// The pitch pattern: threshold (used while below the amount) and interval. Fixed, so it repeats.
static const uint8_t PATTERN_T[PATTERN_LEN] = {
    90, 12, 70, 45, 99, 30, 82, 5, 60, 95, 22, 75, 88, 38, 97, 16,
    93, 50, 8, 80, 65, 98, 27, 72, 85, 3, 91, 55, 34, 96, 19, 78};
static const int8_t PATTERN_ST[PATTERN_LEN] = {
    12, 12, 7, 12, -12, 12, 7, 12, 12, 7, -12, 12, 12, 19, 12, 12,
    -12, 12, 7, 12, 12, 12, 12, -12, 7, 12, 12, 12, 12, 7, -12, 12};

static float smoothstep(float a, float b, float x) {
    const float t = bm_clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

void bm_mosaic_init(bm_mosaic_t *m) {
    memset(m, 0, sizeof(*m));
    m->rate_beats = 0.25f;
    m->overlap = 2.0f;
    m->max_grains = BM_MOSAIC_GRAINS;
    m->rng = 0x1F123BB5u;
    m->rec_gain = 1.0f;

    for (uint32_t n = RING_MAX; n >= RING_MIN && m->frames == 0; n >>= 1) {
        for (int k = 0; k < BM_MOSAIC_LEVELS; k++) {
            m->ring[k] = (int16_t *)allocate_fast_or_psram(sizeof(int16_t) * 2 * (n >> k), n > (1u << 14));
        }
        if (m->ring[0] != NULL && m->ring[1] != NULL && m->ring[2] != NULL) {
            m->frames = n;
        } else {
            bm_mosaic_destroy(m);
        }
    }

    // Half-band low-pass, 23 taps, Blackman-windowed sinc: centre + 6 odd pairs.
    float sum = 0.5f;
    for (int i = 0; i < 6; i++) {
        const float x = (float)(2 * i + 1);
        const float p = 3.14159265f * x / 12.0f;
        const float win = 0.42f + 0.5f * cosf(p) + 0.08f * cosf(2.0f * p);
        m->hb[i] = sinf(0.5f * 3.14159265f * x) / (3.14159265f * x) * win;
        sum += 2.0f * m->hb[i];
    }
    for (int i = 0; i < 6; i++) m->hb[i] *= 0.5f / (sum - 0.5f);

    for (int i = 0; i <= BM_MOSAIC_LUT + 1; i++) {
        const float s = i >= BM_MOSAIC_LUT ? 0.0f : sinf(3.14159265f * (float)i / BM_MOSAIC_LUT);
        m->window[i] = s * s;
    }
    bm_mosaic_set_bpm(m, 120.0f);
}

void bm_mosaic_destroy(bm_mosaic_t *m) {
    for (int k = 0; k < BM_MOSAIC_LEVELS; k++) {
        if (m->ring[k] != NULL) free_psram(m->ring[k]);
        m->ring[k] = NULL;
    }
    m->frames = 0;
}

void bm_mosaic_set_bpm(bm_mosaic_t *m, float bpm) {
    m->beats_per_frame = (double)bm_clampf(bpm, 20.0f, 300.0f) / (60.0 * (double)BM_FS);
}

void bm_mosaic_sync(bm_mosaic_t *m, double beat, bool snap) {
    const double err = beat - m->beat;
    if (snap || err > 0.5 || err < -0.5) {
        m->beat = beat;
        m->slot_beats = 0.0f;        // re-aligned in the next block
    } else {
        m->beat += 0.15 * err;
    }
}

static inline int16_t to_i16(float x) {
    const int32_t v = (int32_t)(x < 0.0f ? x - 0.5f : x + 0.5f);
    return (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
}

// Half-band decimation of `n` new frames in hist[BM_MOSAIC_HIST ..] -> n / 2 frames at `out`.
static void decimate(const float *hb, float h[2][BM_MOSAIC_HIST + 64], int n, float *l, float *r) {
    float *out[2] = {l, r};
    for (int c = 0; c < 2; c++) {
        for (int j = 0; j < n / 2; j++) {
            // Newest input of output j is 2j: its centre lies 11 frames back.
            const float *x = h[c] + BM_MOSAIC_HIST + 2 * j - 11;
            float y = 0.5f * x[0];
            for (int i = 0; i < 6; i++) {
                const int o = 2 * i + 1;
                y += hb[i] * (x[-o] + x[o]);
            }
            out[c][j] = y;
        }
        memmove(h[c], h[c] + n, sizeof(float) * BM_MOSAIC_HIST);
    }
}

static void record(bm_mosaic_t *m, const int16_t *in_l, const int16_t *in_r) {
    const uint32_t mask = m->frames - 1;
    float l[64], r[64];
    // The fade: 4 blocks (5.8 ms) in or out around a lock.
    const float to = m->locked ? 0.0f : 1.0f;
    float g = m->rec_gain;
    float g_end = g + bm_clampf(to - g, -0.25f, 0.25f);
    const float dg = (g_end - g) / (float)BM_BLOCK;
    for (int i = 0; i < BM_BLOCK; i++) {
        l[i] = (float)in_l[i] * g;
        r[i] = (float)in_r[i] * g;
        g += dg;
    }
    m->rec_gain = g_end;

    int n = BM_BLOCK;
    for (int k = 0; k < BM_MOSAIC_LEVELS; k++) {
        int16_t *p = m->ring[k] + 2 * (((uint32_t)m->w & mask) >> k);   // blocks never wrap
        for (int i = 0; i < n; i++) {
            p[2 * i] = to_i16(l[i]);
            p[2 * i + 1] = to_i16(r[i]);
        }
        if (k + 1 < BM_MOSAIC_LEVELS) {
            memcpy(m->hist[k][0] + BM_MOSAIC_HIST, l, sizeof(float) * (size_t)n);
            memcpy(m->hist[k][1] + BM_MOSAIC_HIST, r, sizeof(float) * (size_t)n);
            decimate(m->hb, m->hist[k], n, l, r);
            n /= 2;
        }
    }
    m->w += BM_BLOCK;
}

// `now`: the input frame index at the grain's first frame, `period`: frames between grains.
static void spawn_one(bm_mosaic_t *m, int64_t now, int delay, float period, float speed, float st,
                      float pan, float gain, bool reverse) {
    bm_grain_t *g = NULL;
    for (int i = 0; i < BM_MOSAIC_GRAINS && g == NULL; i++) {
        if (!m->grain[i].on) g = &m->grain[i];
    }
    if (g == NULL || m->active >= m->max_grains) {
        m->dropped++;
        return;
    }
    const float tex = m->tex;
    const float ring = (float)m->frames;
    const float beat_frames = (float)(1.0 / m->beats_per_frame);
    const float detune = 0.06f * tex * bm_rand11(&m->rng);
    const float ratio = exp2f(bm_clampf(st + detune, -36.0f, 24.0f) / 12.0f);

    float len = bm_clampf(m->overlap * period, MIN_LEN, MAX_LEN);
    // Room in the buffer for this grain's read span.
    const float room = m->locked ? 0.8f * m->lock_len : 0.4f * ring;
    if (len * ratio > room) len = room / ratio;
    if (len > 0.4f * ring) len = 0.4f * ring;

    // Scatter: up to 1.5 beats back; pitched grains always get a few ms against comb tones.
    float back = 1.5f * tex * tex * beat_frames * bm_rand01(&m->rng);
    if (st != 0.0f || tex > 0.02f) back += 0.012f * BM_FS * bm_rand01(&m->rng);
    // Warp: a slow drift of the playhead.
    back += 0.25f * tex * beat_frames * (1.0f + 0.6f * sinf(m->drift[0]) + 0.4f * sinf(m->drift[1]));

    int64_t start;
    const float span = len * ratio;
    if (m->locked) {
        double at = m->lock_beats / (double)m->lock_span;
        float x = (float)(at - floor(at)) * m->lock_len - back;
        while (x < 0.0f) x += m->lock_len;
        if (reverse) {
            if (x < span) x = span;
        } else if (x > m->lock_len - span) {
            x = m->lock_len - span;
        }
        start = m->lock_end - (int64_t)m->lock_len + (int64_t)x - MARGIN;
    } else {
        // Stretch: slower than the input, back to the present on every bar.
        const double bar = m->beat / BAR_BEATS;
        float lag = (1.0f - speed) * (float)(bar - floor(bar)) * (float)BAR_BEATS * beat_frames + back;
        const float oldest = ring - 1024.0f - (reverse ? len + span : (ratio < 1.0f ? len - span : 0.0f));
        const float newest = !reverse && ratio > 1.0f ? span - len : 0.0f;
        if (lag > oldest) lag = oldest;
        if (lag < newest) lag = newest;
        start = now - MARGIN - (int64_t)lag;
    }

    int level = 0;
    while (level + 1 < BM_MOSAIC_LEVELS && ratio > (float)(1 << level) * 1.01f) level++;
    const uint32_t index = (uint32_t)(start + LEVEL_DELAY[level]) & (m->frames - 1);
    const double step = (double)ratio / (double)(1 << level) * Q32;
    g->level = (uint8_t)level;
    g->pos = ((uint64_t)index << 32) >> level;
    g->step = (int64_t)(reverse ? -step : step);
    g->len = (int32_t)len;
    g->inv_len = 1.0f / len;
    // Contour: short separate grains get a fast attack, overlapping ones the symmetric window.
    g->peak = 0.12f + 0.38f * smoothstep(0.7f, 1.8f, m->overlap);
    g->age = 0;
    g->delay = delay;
    // Equal power, unity at the centre.
    g->gl = gain * sqrtf(1.0f - pan);
    g->gr = gain * sqrtf(1.0f + pan);
    g->on = true;
    m->active++;
    m->spawned++;
}

static void spawn(bm_mosaic_t *m, int offset, float period, float speed) {
    const float tex = m->tex;
    const float width = sqrtf(tex);
    const bool twins = tex > 0.02f;
    const float base_st = m->pitch_st;
    const float amount = 100.0f * 0.75f * smoothstep(0.4f, 1.1f, tex);

    // Level: grains reading the same place add up in amplitude, scattered ones in power.
    const float n = m->overlap * (twins ? 2.0f : 1.0f);
    const float same = base_st == 0.0f ? bm_clampf(1.0f - 5.0f * tex, 0.0f, 1.0f) : 0.0f;
    const float coherent = 1.0f / fmaxf(1.0f, 0.5f * n);
    const float scattered = 1.0f / sqrtf(fmaxf(1.0f, 0.375f * n));
    const float gain = scattered + same * (coherent - scattered);

    for (int v = 0; v < (twins ? 2 : 1); v++) {
        const int p = (int)(m->pattern++ % PATTERN_LEN);
        float st = base_st;
        float g = gain;
        if ((float)PATTERN_T[p] < amount) {
            st += (float)PATTERN_ST[p];
            if (PATTERN_ST[p] > 0) g *= 0.6f;
            if (st > 24.0f) st -= 12.0f;
        }
        const bool reverse = tex > 0.7f && bm_rand01(&m->rng) < 0.8f * (tex - 0.7f);
        const float loose = 0.6f * smoothstep(0.1f, 0.8f, tex) * bm_rand01(&m->rng);
        const int delay = offset + (int)(loose * period);
        const float pan = twins ? (v ? 1.0f : -1.0f) * width * (0.6f + 0.39f * bm_rand01(&m->rng)) : 0.0f;
        // m->w is already one block past the frame at offset 0.
        spawn_one(m, m->w - BM_BLOCK + delay, delay, period, speed, st, pan, g, reverse);
    }
}

static inline float window_at(const bm_mosaic_t *m, const bm_grain_t *g, int age) {
    float x = (float)age * g->inv_len;
    if (x >= 1.0f) return 0.0f;
    x = x < g->peak ? 0.5f * x / g->peak : 0.5f + 0.5f * (x - g->peak) / (1.0f - g->peak);
    x *= (float)BM_MOSAIC_LUT;
    const int i = (int)x;
    return m->window[i] + (x - (float)i) * (m->window[i + 1] - m->window[i]);
}

static void render(bm_mosaic_t *m, bm_grain_t *g, float *out_l, float *out_r) {
    int at = 0;
    if (g->delay > 0) {
        if (g->delay >= BM_BLOCK) {
            g->delay -= BM_BLOCK;
            return;
        }
        at = g->delay;
        g->delay = 0;
    }
    const uint32_t size = m->frames >> g->level;
    const int16_t *ring = m->ring[g->level];
    const int32_t inc = (int32_t)(g->step >> 16);           // Q16, |inc| <= ~1.01
    float w0 = window_at(m, g, g->age);
    while (at < BM_BLOCK) {
        int n = BM_BLOCK - at < BM_CHUNK ? BM_BLOCK - at : BM_CHUNK;
        if (n > g->len - g->age) n = g->len - g->age;
        const float w1 = window_at(m, g, g->age + n);
        const float dw = (w1 - w0) / (float)n;
        float gl = w0 * g->gl, gr = w0 * g->gr;
        const float dl = dw * g->gl, dr = dw * g->gr;

        // The frames this chunk reads: first .. first + 23.
        const int32_t frac = (int32_t)((uint32_t)g->pos >> 16);
        const int32_t reach = inc < 0 ? (frac + inc * (n - 1)) >> 16 : 0;
        const uint32_t first = ((uint32_t)(g->pos >> 32) + (uint32_t)(reach - 1)) & (size - 1);
        const int16_t *src = ring + 2 * first;
        int16_t tmp[2 * 24];
        if (first + 24 > size) {
            const uint32_t head = size - first;
            memcpy(tmp, src, head * 2 * sizeof(int16_t));
            memcpy(tmp + 2 * head, ring, (24 - head) * 2 * sizeof(int16_t));
            src = tmp;
        }
        int32_t ph = frac - reach * 65536;
        float *ol = out_l + at, *or_ = out_r + at;
        for (int i = 0; i < n; i++) {
            const int16_t *x = src + 2 * (ph >> 16);
            const float f = (float)(ph & 0xFFFF) * (1.0f / 65536.0f);
            ph += inc;
            // 4-point Hermite.
            const float la = x[0], lb = x[2], lc = x[4], ld = x[6];
            const float ra = x[1], rb = x[3], rc = x[5], rd = x[7];
            const float l1 = 0.5f * (lc - la), r1 = 0.5f * (rc - ra);
            const float l3 = 0.5f * (ld - la) + 1.5f * (lb - lc), r3 = 0.5f * (rd - ra) + 1.5f * (rb - rc);
            const float l2 = lc - lb - l1 - l3, r2 = rc - rb - r1 - r3;
            ol[i] += gl * (((l3 * f + l2) * f + l1) * f + lb);
            or_[i] += gr * (((r3 * f + r2) * f + r1) * f + rb);
            gl += dl;
            gr += dr;
        }
        g->pos += (uint64_t)(g->step * n);
        g->age += n;
        at += n;
        w0 = w1;
        if (g->age >= g->len) {
            g->on = false;
            m->active--;
            return;
        }
    }
}

static void update_lock(bm_mosaic_t *m) {
    if (m->lock == m->locked) return;
    m->locked = m->lock;
    if (m->locked) {
        m->lock_end = m->w;
        m->lock_beats = 0.0;
        const float beat = 1.0f / (float)m->beats_per_frame;
        float span = LOCK_BEATS;
        // Slow tempos (under 81 BPM): 2 bars, 1 bar.
        while (span * beat > (float)m->frames - LOCK_SPARE) span *= 0.5f;
        // Soon after power-up: no longer than what was recorded.
        while (span > 1.0f && span * beat > (float)m->w) span *= 0.5f;
        m->lock_span = span;
        m->lock_len = span * beat;
    }
}

void bm_mosaic_process(bm_mosaic_t *m, const int16_t *in_l, const int16_t *in_r, float *out_l, float *out_r) {
    memset(out_l, 0, sizeof(float) * BM_BLOCK);
    memset(out_r, 0, sizeof(float) * BM_BLOCK);
    if (m->frames == 0) return;

    update_lock(m);
    if (!m->locked || m->rec_gain > 0.0f) record(m, in_l, in_r);

    m->tex += 0.05f * (m->texture - m->tex);
    if (m->tex < 1e-4f) m->tex = 0.0f;
    const float speed = 1.0f - 0.75f * smoothstep(0.08f, 0.9f, m->tex);
    for (int i = 0; i < 2; i++) {
        m->drift[i] += 6.2831853f * (i ? 0.131f : 0.073f) * (float)BM_BLOCK / BM_FS;
        if (m->drift[i] > 6.2831853f) m->drift[i] -= 6.2831853f;
    }

    const double end = m->beat + m->beats_per_frame * BM_BLOCK;
    const float rate = m->rate_beats;
    if (rate != m->slot_beats) {
        m->slot_beats = rate;
        m->slot = (int64_t)ceil(m->beat / (double)rate) - 1;   // a grid point right here still plays
    }
    const float period = (float)((double)rate / m->beats_per_frame);
    const int64_t slot = (int64_t)floor(end / (double)rate);
    if (slot > m->slot) {
        int offset = (int)(((double)slot * (double)rate - m->beat) / m->beats_per_frame);
        offset = offset < 0 ? 0 : (offset > BM_BLOCK - 1 ? BM_BLOCK - 1 : offset);
        spawn(m, offset, period, speed);
        m->slot = slot;
    } else if (slot < m->slot - 1) {
        m->slot = slot;
    }
    m->beat = end;
    if (m->locked) m->lock_beats += m->beats_per_frame * BM_BLOCK * (double)speed;

    for (int i = 0; i < BM_MOSAIC_GRAINS; i++) {
        if (m->grain[i].on) render(m, &m->grain[i], out_l, out_r);
    }
    for (int i = 0; i < BM_BLOCK; i++) {
        out_l[i] *= 1.0f / 32768.0f;
        out_r[i] *= 1.0f / 32768.0f;
    }
}
