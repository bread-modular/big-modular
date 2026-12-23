#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "bm_app.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BM_TESSERA_CC_RATE 20
#define BM_TESSERA_CC_SIZE 21
#define BM_TESSERA_CC_TEXTURE 22
#define BM_TESSERA_CC_CUTOFF 23      // inverted as on CPX4: 0 = open, 127 = 55 Hz
#define BM_TESSERA_CC_RESONANCE 24   // 0..42 Off, 43..85 Peak, 86..127 Sing (once a CC 25 came)
#define BM_TESSERA_CC_LOCK 25        // >= 64: buffer locked

#define BM_TESSERA_RATES 10

bm_app_t bm_load_app_tessera(void);

void bm_app_tessera_on_midi_realtime(uint8_t message);
void bm_app_tessera_update(uint32_t now_ms);

// Pure control maps (host tests).
int bm_tessera_rate_index(uint8_t cc, int current);     // with one-step hysteresis
float bm_tessera_rate_beats(int index);
const char *bm_tessera_rate_name(int index);
float bm_tessera_overlap(uint8_t cc);
float bm_tessera_pitch(float cv, float current);        // octaves and fifths, -24..+24 st

typedef struct {
    float bpm;
    bool clocked;
    int rate;
    float overlap, texture, pitch, cutoff_hz, space;
    int resonance, note;
    bool locked, stereo_in, psram;
    int grains, max_grains;
    uint32_t spawned, dropped;
    int recorder;
    float in_peak, out_peak;         // since the last call
} bm_tessera_diag_t;

void bm_app_tessera_diag(bm_tessera_diag_t *out);

#ifdef __cplusplus
}
#endif
