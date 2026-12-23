#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

int16_t bm_audio_clamp(int32_t);
float bm_audio_norm(int16_t);
int16_t bm_audio_denorm(float);
void* allocate_psram(size_t len);
void* allocate_fast(size_t len);
// PSRAM, or (psram_only = false) internal SRAM if there is no PSRAM.
void* allocate_fast_or_psram(size_t len, bool psram_only);
void free_psram(void *ptr);
float bm_utils_map_range(float value, float in_min, float in_max, float out_min, float out_max);

#ifdef __cplusplus
}
#endif
