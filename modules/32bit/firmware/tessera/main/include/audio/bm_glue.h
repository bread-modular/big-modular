#pragma once

// Output colour: gentle asymmetric tape-style saturation, a slow stereo-linked glue
// compressor and a soft ceiling (the DAC never hard-clips).

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float env;           // detector, linear peak
    float gain;
    float dc_x[2], dc_y[2];
} bm_glue_t;

void bm_glue_init(bm_glue_t *g);
void bm_glue_drive(bm_glue_t *g, float *l, float *r, int frames);     // before the space
void bm_glue_finish(bm_glue_t *g, float *l, float *r, int frames);    // compressor + ceiling

#ifdef __cplusplus
}
#endif
