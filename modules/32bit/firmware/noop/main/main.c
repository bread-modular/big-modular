// 32bit noop (S4 board, CS4272): the ESP32-S3 mixes IN1 + IN2 to both outputs, nothing else.
//
// For finding where the noise at the outputs comes from. noop 0.1.0 (codec on, DAC fed zeros, the
// MCU idle) was silent (user, 2026-12-07), master is not. This version runs master's audio path
// without master's work: the codec starts as under master (master's driver: clock master on its own
// 24.576 MHz oscillator, 48 kHz, 0 dB) and the ESP32-S3 runs I2S exactly as master does (slave, 32-bit
// slots, 16-frame blocks = 3 kHz, 3 DMA buffers, a task on core 1 at the top priority, 240 MHz,
// 1000 Hz tick), but the task only sums the two inputs of each frame and sends the sum to both
// outputs (0.3.0, user 2026-12-07: "input 1 and 2 together and send the result [to] both outs"):
// unity gain per input, clipped at full scale, no other processing, no pot reads, no LED PWM, no
// settings protocol, no radio.
//
// MODE button: switches between the two ways through the module, both with the same input:
//   MCU pass   (LED on):  IN1 + IN2 -> ADC -> I2S -> ESP32-S3 (sum) -> I2S -> DAC -> OUT1 and OUT2
//                          (the boot mode)
//   codec loop (LED off): IN -> ADC -> DAC -> OUT inside the CS4272 (its LOOP bit), stereo (IN1 to
//                          OUT1, IN2 to OUT2: the loop does no mixing); the ESP32-S3 stops its I2S
//                          and idles.
// Noise only in MCU pass is the MCU's I2S / DMA activity; noise in both comes in on the inputs or from
// the analog side. Each switch can click once (the two paths differ by ~2 ms).
//
// LED blinking (1 Hz): the codec did not answer on I2C; MODE tries again.

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "bm_cs4272.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "noop"

// S4 pins (docs/firmware-pins.md).
#define PIN_SDA GPIO_NUM_9
#define PIN_SCL GPIO_NUM_8
#define PIN_RST GPIO_NUM_12   // codec RST, low = reset (R17 holds it low until driven)
#define PIN_DAC GPIO_NUM_13   // codec SDIN: DAC data from the ESP32-S3
#define PIN_ADC GPIO_NUM_16   // codec SDOUT: ADC data
#define PIN_LRCK GPIO_NUM_17  // the codec drives LRCK and SCLK
#define PIN_SCLK GPIO_NUM_18
#define PIN_MODE GPIO_NUM_38  // to GND, internal pull-up
#define PIN_LED GPIO_NUM_39   // 1k to the LED

// As master (bm_audio.h): 16-frame blocks, 3 DMA buffers, 48 kHz.
#define FRAMES 16
#define DMA_DESC_NUM 3
#define SAMPLE_RATE 48000

#define POLL_MS 20
#define DEBOUNCE_POLLS 2  // 40 ms
#define SETTLE_MS 20      // MCU pass running before the codec leaves its loopback

typedef enum { MODE_PASS, MODE_LOOP, MODE_FAILED } path_t;  // the way through the module

static bm_cs4272_t codec;
static i2s_chan_handle_t tx_chan, rx_chan;
static TaskHandle_t audio_task_handle;
static volatile bool want_pass = true;  // the audio task runs I2S only while this is set
static volatile uint32_t blocks, rx_ovf, tx_ovf;  // blocks passed by the MCU

static bool IRAM_ATTR on_rx_ovf(i2s_chan_handle_t h, i2s_event_data_t *e, void *ctx) {
    rx_ovf++;
    return false;
}

static bool IRAM_ATTR on_tx_ovf(i2s_chan_handle_t h, i2s_event_data_t *e, void *ctx) {
    tx_ovf++;
    return false;
}

static void i2s_start(void) {
    // Silence in the TX ring first, so no old block from before a codec loop plays again.
    static const int32_t zeros[2 * FRAMES * DMA_DESC_NUM];
    size_t loaded = 0;
    ESP_ERROR_CHECK(i2s_channel_preload_data(tx_chan, zeros, sizeof(zeros), &loaded));
    ESP_ERROR_CHECK(i2s_channel_enable(tx_chan));
    ESP_ERROR_CHECK(i2s_channel_enable(rx_chan));
}

// The whole of the MCU's audio work: one block in, IN1 + IN2 of each frame to both outputs.
// The I2S buffer is interleaved L, R (IN1, IN2 / OUT1, OUT2), 24-bit samples left-justified in 32 bits.
static inline void mix_to_both(int32_t *buf, size_t frames) {
    for (size_t i = 0; i < frames; i++) {
        int64_t sum = (int64_t)buf[2 * i] + buf[2 * i + 1];
        if (sum > INT32_MAX) sum = INT32_MAX;
        if (sum < INT32_MIN) sum = INT32_MIN;
        buf[2 * i] = buf[2 * i + 1] = (int32_t)sum;
    }
}

static void audio_task(void *arg) {
    static int32_t buf[2 * FRAMES];
    bool running = false;
    for (;;) {
        if (!want_pass) {
            if (running) {
                ESP_ERROR_CHECK(i2s_channel_disable(rx_chan));
                ESP_ERROR_CHECK(i2s_channel_disable(tx_chan));
                running = false;
            }
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        if (!running) {
            i2s_start();
            running = true;
        }
        size_t n = 0, written = 0;
        ESP_ERROR_CHECK(i2s_channel_read(rx_chan, buf, sizeof(buf), &n, portMAX_DELAY));
        mix_to_both(buf, n / (2 * sizeof(int32_t)));
        ESP_ERROR_CHECK(i2s_channel_write(tx_chan, buf, n, &written, portMAX_DELAY));
        blocks++;
    }
}

// Master's I2S setup (bm_audio.c, S4 branch), started by the audio task.
static void audio_setup(void) {
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
    chan_cfg.dma_desc_num = DMA_DESC_NUM;
    chan_cfg.dma_frame_num = FRAMES;
    chan_cfg.auto_clear = true;  // a late block plays as silence
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_chan, &rx_chan));
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = PIN_SCLK, .ws = PIN_LRCK, .dout = PIN_DAC, .din = PIN_ADC},
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_chan, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_chan, &std_cfg));
    const i2s_event_callbacks_t rx_cbs = {.on_recv_q_ovf = on_rx_ovf};
    const i2s_event_callbacks_t tx_cbs = {.on_send_q_ovf = on_tx_ovf};
    ESP_ERROR_CHECK(i2s_channel_register_event_callback(rx_chan, &rx_cbs, NULL));
    ESP_ERROR_CHECK(i2s_channel_register_event_callback(tx_chan, &tx_cbs, NULL));
    xTaskCreatePinnedToCore(audio_task, "audio_task", 4096, NULL, configMAX_PRIORITIES - 1, &audio_task_handle,
                            APP_CPU_NUM);
}

// Drops the I2C bus that bm_cs4272_init made (after a failed init), so it can run again.
static void codec_release_bus(void) {
    if (codec.dev) i2c_master_bus_rm_device(codec.dev);
    if (codec.bus) i2c_del_master_bus(codec.bus);
    codec.dev = NULL;
    codec.bus = NULL;
}

static path_t codec_start(void) {
    codec_release_bus();
    if (bm_cs4272_init(&codec, I2C_NUM_0, PIN_SDA, PIN_SCL, PIN_RST) != ESP_OK) {
        gpio_set_level(PIN_RST, 0);
        ESP_LOGE(TAG, "codec did not start: no audio (LED blinks, MODE tries again)");
        return MODE_FAILED;
    }
    if (!audio_task_handle) audio_setup();
    ESP_LOGI(TAG, "MCU pass: IN1 + IN2 -> I2S -> ESP32-S3 (sum) -> I2S -> OUT1 and OUT2 (LED on)");
    return MODE_PASS;
}

static void log_stats(void) {
    ESP_LOGI(TAG, "%" PRIu32 " blocks passed so far (3000 / s), I2S queue overflows: rx %" PRIu32 ", tx %" PRIu32,
             blocks, rx_ovf, tx_ovf);
}

static path_t to_loop(void) {
    // The codec takes over first (its DAC now plays its ADC), then the MCU stops its I2S.
    if (bm_cs4272_write_reg(&codec, CS4272_MODE2, CS4272_MODE2_CPEN | CS4272_MODE2_LOOP) != ESP_OK) {
        ESP_LOGE(TAG, "codec loop: I2C write failed, staying in MCU pass");
        return MODE_PASS;
    }
    want_pass = false;
    log_stats();
    ESP_LOGI(TAG, "codec loop: IN -> ADC -> DAC -> OUT inside the CS4272, stereo, the ESP32-S3 I2S stopped (LED off)");
    return MODE_LOOP;
}

static path_t to_pass(void) {
    // The MCU's I2S runs first, then the codec leaves its loopback and plays SDIN again.
    want_pass = true;
    xTaskNotifyGive(audio_task_handle);
    vTaskDelay(pdMS_TO_TICKS(SETTLE_MS));
    if (bm_cs4272_write_reg(&codec, CS4272_MODE2, CS4272_MODE2_CPEN) != ESP_OK) {
        ESP_LOGE(TAG, "MCU pass: I2C write failed, the codec stays in its loopback");
        return MODE_LOOP;
    }
    ESP_LOGI(TAG, "MCU pass: IN1 + IN2 -> I2S -> ESP32-S3 (sum) -> I2S -> OUT1 and OUT2 (LED on)");
    return MODE_PASS;
}

void app_main(void) {
    ESP_LOGI(TAG, "Starting %s_%s (S4, CS4272): IN1 + IN2 -> both outputs, no other processing", FIRMWARE_NAME,
             FIRMWARE_VERSION);

    // DAC data low until the I2S takes the pin (an open SDIN would be read as samples).
    gpio_config_t dac = {.pin_bit_mask = 1ULL << PIN_DAC, .mode = GPIO_MODE_OUTPUT};
    ESP_ERROR_CHECK(gpio_config(&dac));
    gpio_set_level(PIN_DAC, 0);
    // LED as a plain output (no PWM), MODE with its pull-up.
    gpio_config_t led = {.pin_bit_mask = 1ULL << PIN_LED, .mode = GPIO_MODE_OUTPUT};
    ESP_ERROR_CHECK(gpio_config(&led));
    gpio_config_t mode_pin = {.pin_bit_mask = 1ULL << PIN_MODE, .mode = GPIO_MODE_INPUT,
                              .pull_up_en = GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&mode_pin));

    path_t mode = codec_start();
    gpio_set_level(PIN_LED, mode == MODE_PASS);
    if (mode == MODE_PASS) {
        vTaskDelay(pdMS_TO_TICKS(1000));  // one check that the blocks flow, then no more logging
        log_stats();
    }

    // Only the MODE button from here on (and the LED blink if the codec failed).
    int pressed_polls = 0, blink = 0;
    bool held = false;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        bool down = gpio_get_level(PIN_MODE) == 0;
        pressed_polls = down ? pressed_polls + 1 : 0;
        if (!down) held = false;
        if (!held && pressed_polls >= DEBOUNCE_POLLS) {
            held = true;
            mode = mode == MODE_PASS ? to_loop() : mode == MODE_LOOP ? to_pass() : codec_start();
            gpio_set_level(PIN_LED, mode == MODE_PASS);
        }
        if (mode == MODE_FAILED) gpio_set_level(PIN_LED, (++blink / 25) & 1);  // 1 Hz
    }
}
