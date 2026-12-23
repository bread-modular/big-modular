// 32bit tessera: clocked stereo granular processor (S-4 style) for the S3 / ES1 boards.
// Controls and signal path: src/apps/bm_app_tessera.c. Audio runs on core 1, the rest on core 0.
//
// USB serial console (bench): status | cc <n> <v> | cv <0|1> <0..1> | note <n> <vel> |
// hold <0|1> (ignore the panel and MIDI controls, keep the clock) | bypass <0|1>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/bm_app_tessera.h"
#include "bm_app.h"
#include "bm_audio.h"
#include "bm_button.h"
#include "bm_cv.h"
#include "bm_led.h"
#include "bm_midi.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_freertos_hooks.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "tessera"
#define BUFF_FRAMES 64

static bm_app_t app;
static volatile int64_t block_us_max, block_us_sum;
static volatile uint32_t block_count;
static volatile bool bypass, hold;

// Idle cores spin (as master 0.6.0): the supply current does not step at the block rate.
static bool idle_spin_hook(void) {
    return false;
}

static void audio_loop(size_t n_samples, const int16_t *input, int16_t *output) {
    const int64_t start = esp_timer_get_time();
    if (bypass) memcpy(output, input, n_samples * sizeof(int16_t));
    else app.process_audio(n_samples, input, output);
    const int64_t used = esp_timer_get_time() - start;
    if (used > block_us_max) block_us_max = used;
    block_us_sum += used;
    block_count++;
}

static void on_note_on(uint8_t channel, uint8_t note, uint8_t velocity) {
    if (!hold) app.on_midi_note_on(channel, note, velocity);
}
static void on_note_off(uint8_t channel, uint8_t note, uint8_t velocity) {
    if (!hold) app.on_midi_note_off(channel, note, velocity);
}
static void on_cc(uint8_t channel, uint8_t cc, uint8_t value) {
    if (!hold) app.on_midi_cc(channel, cc, value);
}
static void on_cv(uint8_t index, float value) {
    if (!hold) app.on_cv_change(index, value);
}
static void on_button(void) {
    if (!hold) app.on_button_event(bm_is_button_pressed());
}

static void print_status(void) {
    static const char *const RESONANCE[] = {"off", "peak", "sing"};
    static const char *const RECORDER[] = {"live", "rec", "play"};
    bm_tessera_diag_t d;
    bm_audio_stats_t st;
    bm_app_tessera_diag(&d);
    bm_audio_get_stats(&st);
    const uint32_t n = block_count;
    const float avg = n ? (float)block_us_sum / (float)n : 0.0f;
    const int64_t max = block_us_max;
    block_us_max = block_us_sum = 0;
    block_count = 0;
    printf("STATUS tessera_%s avg=%.0fus max=%lldus/1451us rx_ovf=%lu tx_ovf=%lu bpm=%.1f clock=%d "
           "rate=%s size=%.2fx texture=%.2f pitch=%+.0fst note=%d cutoff=%.0fHz res=%s space=%.2f "
           "lock=%d motion=%s grains=%d/%d spawned=%lu dropped=%lu in=%.3f%s out=%.3f psram=%d hold=%d\n",
           FIRMWARE_VERSION, avg, max, (unsigned long)st.rx_ovf, (unsigned long)st.tx_ovf, d.bpm, d.clocked,
           bm_tessera_rate_name(d.rate), d.overlap, d.texture, d.pitch, d.note, d.cutoff_hz,
           RESONANCE[d.resonance], d.space, d.locked, RECORDER[d.recorder], d.grains, d.max_grains,
           (unsigned long)d.spawned, (unsigned long)d.dropped, d.in_peak, d.stereo_in ? " (stereo)" : " (L)",
           d.out_peak, d.psram, hold);
    fflush(stdout);
}

static void handle_line(const char *line) {
    int a = 0, b = 0;
    float v = 0.0f;
    if (strcmp(line, "status") == 0) {
        print_status();
    } else if (sscanf(line, "cc %d %d", &a, &b) == 2) {
        app.on_midi_cc(0, (uint8_t)(a & 127), (uint8_t)(b & 127));
        printf("OK cc %d %d\n", a & 127, b & 127);
    } else if (sscanf(line, "cv %d %f", &a, &v) == 2 && (a == 0 || a == 1)) {
        app.on_cv_change((uint8_t)a, v);
        printf("OK cv %d %.3f\n", a, v);
    } else if (sscanf(line, "note %d %d", &a, &b) == 2) {
        app.on_midi_note_on(0, (uint8_t)(a & 127), (uint8_t)(b & 127));
        printf("OK note %d %d\n", a & 127, b & 127);
    } else if (sscanf(line, "hold %d", &a) == 1) {
        hold = a != 0;
        if (!hold) {
            for (uint8_t i = 0; i < 2; i++) app.on_cv_change(i, bm_cv_get_norm(i));
        }
        printf("OK hold %d\n", hold);
    } else if (sscanf(line, "bypass %d", &a) == 1) {
        bypass = a != 0;
        printf("OK bypass %d\n", bypass);
    } else {
        printf("? status | cc n v | cv 0|1 x | note n vel | hold 0|1 | bypass 0|1\n");
    }
    fflush(stdout);
}

void app_main(void) {
    usb_serial_jtag_driver_config_t usb_cfg = {.tx_buffer_size = 4096, .rx_buffer_size = 512};
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb_cfg));
    usb_serial_jtag_vfs_use_driver();

    app = bm_load_app_tessera();
    ESP_LOGI(TAG, "Starting %s_%s", FIRMWARE_NAME, FIRMWARE_VERSION);

    bm_setup_led();
    app.init((bm_app_host_t){.sample_rate = bm_SAMPLE_RATE});
    ESP_LOGI(TAG, "free internal=%u psram=%u", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    bm_setup_button((bm_button_config_t){.trigger_mode = BM_BUTTON_TRIGGER_ON_ANY, .callback = on_button});
    bm_setup_cv((bm_cv_config_t){.on_change = on_cv});
    bm_setup_midi((bm_midi_config_t){
        .on_note_on = on_note_on,
        .on_note_off = on_note_off,
        .on_cc_change = on_cc,
        .on_realtime = bm_app_tessera_on_midi_realtime,
    });
    bm_setup_audio((bm_audio_config_t){.buffer_size = BUFF_FRAMES, .audio_loop = audio_loop});

    ESP_ERROR_CHECK(esp_register_freertos_idle_hook_for_cpu(idle_spin_hook, PRO_CPU_NUM));
    ESP_ERROR_CHECK(esp_register_freertos_idle_hook_for_cpu(idle_spin_hook, APP_CPU_NUM));

    static char line[64];
    size_t len = 0;
    int64_t next_log = esp_timer_get_time() + 5000000;
    while (1) {
        uint8_t rx[64];
        const int n = usb_serial_jtag_read_bytes(rx, sizeof(rx), pdMS_TO_TICKS(10));
        for (int i = 0; i < n; i++) {
            if (rx[i] == '\n' || rx[i] == '\r') {
                line[len] = '\0';
                if (len > 0) handle_line(line);
                len = 0;
            } else if (len < sizeof(line) - 1) {
                line[len++] = (char)rx[i];
            }
        }
        const int64_t now = esp_timer_get_time();
        bm_app_tessera_update((uint32_t)(now / 1000));
        if (now >= next_log) {
            next_log = now + 5000000;
            print_status();
        }
    }
}
