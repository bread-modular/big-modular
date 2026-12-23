#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define bm_SAMPLE_RATE 44100

/**
 * @brief The main audio_loop callback
 * @note  This is the main audio loop where it's runs on the core 1
 *        Samples contains both left & right data. If the n_samples=4, it looks like this:
 *          t1_left, t1_tight, t2_left, t2_right
 *
 * @param[in]   n_samples       Number of samples including the left & right values
 * @param[in]   input           Input samples as a pointer
 * @param[in]   output          Output samples as a pointer
 */
typedef void (*bm_audio_loop_t)(size_t n_samples, const int16_t* input, int16_t* output);

typedef struct {
    bm_audio_loop_t audio_loop;
    size_t buffer_size;     // frames per I2S DMA buffer (keep it = 64, one audio_loop block)
} bm_audio_config_t;

#define bmMS_TO_SAMPLES(ms) ((size_t)(((ms) * bm_SAMPLE_RATE) / 1000.0f))

typedef struct {
    uint32_t rx_ovf;
    uint32_t tx_ovf;
} bm_audio_stats_t;

void bm_setup_audio(bm_audio_config_t config);
void bm_audio_get_stats(bm_audio_stats_t *st);
void bm_audio_diag(void);
int bm_audio_write_es_reg(uint8_t reg, uint8_t val);

#ifdef __cplusplus
}
#endif
