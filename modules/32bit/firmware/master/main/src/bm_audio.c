#include "bm_audio.h"

#include <string.h>

#include "bm_cs4272.h"
#include "bm_es8388.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/projdefs.h"
#include "freertos/task.h"

// The fxrack / polysynth bm_audio.c with 24-bit samples (codec word length 24,
// 32-bit I2S slots) and 16-frame blocks.

#define LOG_TAG "bm_audio"
#define BUFF_LEN (2 * BM_AUDIO_FRAMES)

static i2s_chan_handle_t tx_chan = NULL;
static i2s_chan_handle_t rx_chan = NULL;

static int32_t rxbuf[BUFF_LEN];
static int32_t txbuf[BUFF_LEN];

static bm_audio_loop_t audio_loop = NULL;
static bool codec_ok;
static uint8_t codec_chip_id;

bool bm_audio_codec_ok(void) { return codec_ok; }
uint8_t bm_audio_codec_id(void) { return codec_chip_id; }

static volatile uint32_t rx_ovf_count, tx_ovf_count, tx_late_count;

// A sent TX buffer is cleared and marked in the low byte of its first word (below
// the codec's 24 bits). If it is sent again with the mark still there, the audio
// task did not refill it in time: that block played as silence.
#define TX_STALE_MARK 0x5A

static bool IRAM_ATTR on_tx_sent(i2s_chan_handle_t handle, i2s_event_data_t *event, void *ctx) {
    int32_t *buf = (int32_t *)event->dma_buf;
    if ((buf[0] & 0xFF) == TX_STALE_MARK) tx_late_count++;
    memset(buf, 0, event->size);
    buf[0] = TX_STALE_MARK;
    return false;
}

static bool IRAM_ATTR on_rx_ovf(i2s_chan_handle_t handle, i2s_event_data_t *event, void *ctx) {
    rx_ovf_count++;
    return false;
}

static bool IRAM_ATTR on_tx_ovf(i2s_chan_handle_t handle, i2s_event_data_t *event, void *ctx) {
    tx_ovf_count++;
    return false;
}

void bm_audio_get_stats(bm_audio_stats_t *st) {
    st->rx_ovf = rx_ovf_count;
    st->tx_ovf = tx_ovf_count;
    st->tx_late = tx_late_count;
}

static void default_audio_loop(size_t n_frames, const int32_t *input, int32_t *output) {
    memcpy(output, input, 2 * n_frames * sizeof(int32_t));
}

static void IRAM_ATTR audio_task(void *arg) {
    size_t n = 0;

    // Small delay so clocks settle after enable
    vTaskDelay(pdMS_TO_TICKS(10));

    for (;;) {
        ESP_ERROR_CHECK(i2s_channel_read(rx_chan, rxbuf, sizeof(rxbuf), &n, portMAX_DELAY));

        audio_loop(n / (2 * sizeof(int32_t)), rxbuf, txbuf);

        size_t written = 0;
        ESP_ERROR_CHECK(i2s_channel_write(tx_chan, txbuf, n, &written, portMAX_DELAY));
    }
}

void bm_setup_audio(bm_audio_config_t config) {
    if (config.audio_loop == NULL) {
        ESP_LOGW(LOG_TAG, "No audio_loop provided. assigning default io pipe.");
        audio_loop = default_audio_loop;
    } else {
        audio_loop = config.audio_loop;
    }

#if CODEC_CS4272
    // 1) S4: CS4272 on I2C SDA GPIO9 / SCL GPIO8, RST GPIO12 (docs/firmware-pins.md). It is the clock
    //    master; if it does not come up there are no I2S clocks and the audio task waits (no output).
    static bm_cs4272_t cs;
    esp_err_t codec_err = bm_cs4272_init(&cs, I2C_NUM_0, GPIO_NUM_9, GPIO_NUM_8, GPIO_NUM_12);
    if (codec_err != ESP_OK) ESP_LOGE(LOG_TAG, "CS4272 setup failed (%s): no audio", esp_err_to_name(codec_err));
    codec_ok = codec_err == ESP_OK;
    codec_chip_id = cs.chip_id;
#else
    // 1) setup es8388
    bm_es8388_t es = {0};
    // 32bit R1: SDA IO39, SCL IO38 (BM 32bit-5v: IO48 / IO47), docs/firmware-pins.md
    ESP_ERROR_CHECK(bm_es8388_init_new_bus(&es, I2C_NUM_0, GPIO_NUM_39, GPIO_NUM_38, 400000));
    ESP_ERROR_CHECK(bm_es8388_init_sequence(&es));
    // 24-bit I2S words on both converters (the init sequence sets 16: 0x0C / 0x18).
    // ADCCONTROL4 bits 4:2 and DACCONTROL1 bits 5:3 = 000, format bits = I2S.
    ESP_ERROR_CHECK(bm_es8388_write_reg(&es, ES8388_ADCCONTROL4, 0x00));
    ESP_ERROR_CHECK(bm_es8388_write_reg(&es, ES8388_DACCONTROL1, 0x00));

    bm_es8388_output_select(&es, OUT1);
    // 32bit R1: audio inputs on LIN2/RIN2 (BM: LIN1/RIN1)
    bm_es8388_input_select(&es, IN2);
    // Volume 30 is 0 dB. Max is 33 (+4.5 dB), but ~0.9 Vrms full scale on 3.3 V
    // has only ~2 dB to the rail: keep 0 dB, the level is made digitally.
    bm_es8388_set_output_volume(&es, 30);
    bm_es8388_set_input_gain(&es, 0);
    bm_es8388_set_alc_mode(&es, DISABLE);
    bm_es8388_mixer_source_select(&es, MIXADC, MIXADC);
    bm_es8388_mixer_source_control_combined(&es, DACOUT);
#if CODEC_CLOCK_MASTER
    // 32bit ES1 board: Y2 (11.2896 MHz = 256 x 44.1 kHz) clocks the codec, so the ES8388 is the I2S
    // master and the ESP32-S3 a slave (docs/research.md section 10). Register 8: MSC = 1, BCLK = MCLK / 4
    // (64 fs, datasheet table 2); ADCFsRatio / DACFsRatio stay 256 fs from the init sequence.
    ESP_ERROR_CHECK(bm_es8388_write_reg(&es, ES8388_MASTERMODE, 0x84));
#endif
    codec_ok = true;
#endif

    // 2) Allocate a full-duplex pair on I2S0 as master
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,
        CODEC_CLOCK_MASTER ? I2S_ROLE_SLAVE : I2S_ROLE_MASTER);
    // Latency: a block is read when its last frame has arrived and is played
    // dma_desc_num - 1 buffers after it is written: 3 x 16 frames = 1.1 ms at
    // 44.1 kHz (fxrack / polysynth: 3 x 64 = 4.4 ms).
    chan_cfg.dma_desc_num = BM_AUDIO_DMA_DESC_NUM;
    chan_cfg.dma_frame_num = BM_AUDIO_FRAMES;
    // A late block plays as silence, not as the old buffer again: on_tx_sent
    // clears each sent buffer (and counts the late ones).
    chan_cfg.auto_clear = false;
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_chan, &rx_chan));

    // 3) Configure std (Philips) mode for BOTH channels: 32-bit slots, the codec
    //    takes / fills the upper 24 bits. BCLK = 64 fs, MCLK = 256 fs as before.
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(bm_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
#if CODEC_CS4272
            // S4: SCLK GPIO18, LRCK GPIO17 (both from the codec), ADC data GPIO16, DAC data GPIO13.
            .mclk = I2S_GPIO_UNUSED,
            .bclk = GPIO_NUM_18,
            .ws = GPIO_NUM_17,
            .dout = GPIO_NUM_13,
            .din = GPIO_NUM_16,
#else
            .mclk = CODEC_CLOCK_MASTER ? I2S_GPIO_UNUSED : GPIO_NUM_21,  // ES1: GPIO21 open
            .bclk = GPIO_NUM_14,
            .ws = GPIO_NUM_12,
            .dout = GPIO_NUM_13,
            .din = GPIO_NUM_11,
#endif
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_chan, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_chan, &std_cfg));
    const i2s_event_callbacks_t rx_cbs = {.on_recv_q_ovf = on_rx_ovf};
    const i2s_event_callbacks_t tx_cbs = {.on_sent = on_tx_sent, .on_send_q_ovf = on_tx_ovf};
    ESP_ERROR_CHECK(i2s_channel_register_event_callback(rx_chan, &rx_cbs, NULL));
    ESP_ERROR_CHECK(i2s_channel_register_event_callback(tx_chan, &tx_cbs, NULL));

    // 4) Enable both channels (starts the clocks)
    ESP_ERROR_CHECK(i2s_channel_enable(tx_chan));
    ESP_ERROR_CHECK(i2s_channel_enable(rx_chan));

    // 5) Run audio loop in core 1 at the highest priority to avoid underruns
    const UBaseType_t audio_task_priority = configMAX_PRIORITIES - 1;
    xTaskCreatePinnedToCore(audio_task, "audio_task", 12288, NULL, audio_task_priority, NULL, APP_CPU_NUM);
}
