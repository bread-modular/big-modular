#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if CODEC_CS4272
// S4: the CS4272 runs from its 24.576 MHz oscillator, MCLK / 512.
#define bm_SAMPLE_RATE 48000
#else
#define bm_SAMPLE_RATE 44100
#endif

// Small blocks for a short way through the module: the output lags the input
// by BM_AUDIO_DMA_DESC_NUM (+ up to 1) blocks of BM_AUDIO_FRAMES frames, plus
// the codec's own converter filters.
#define BM_AUDIO_FRAMES 16
#define BM_AUDIO_DMA_DESC_NUM 3

/**
 * @brief The main audio_loop callback, on core 1
 * @note  24-bit samples, left-justified in 32 bits, left and right interleaved:
 *          t1_left, t1_right, t2_left, t2_right
 *
 * @param[in]   n_frames        Number of stereo frames (BM_AUDIO_FRAMES)
 * @param[in]   input           Input samples (IN L, IN R)
 * @param[out]  output          Output samples (OUT L, OUT R)
 */
typedef void (*bm_audio_loop_t)(size_t n_frames, const int32_t *input, int32_t *output);

typedef struct {
    bm_audio_loop_t audio_loop;
} bm_audio_config_t;

void bm_setup_audio(bm_audio_config_t config);

// Since power-up: I2S queue overflows (the audio task fell a whole ring of DMA
// buffers behind: input lost (rx), output buffers not taken (tx)), and output
// blocks that played as silence because the task had not refilled them in time.
typedef struct {
    uint32_t rx_ovf, tx_ovf, tx_late;
} bm_audio_stats_t;

void bm_audio_get_stats(bm_audio_stats_t *st);

// The codec answered and took its settings (CS4272: the chip ID register; ES8388: 0).
bool bm_audio_codec_ok(void);
uint8_t bm_audio_codec_id(void);

#ifdef __cplusplus
}
#endif
