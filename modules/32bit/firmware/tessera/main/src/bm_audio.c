#include "bm_audio.h"
#include "bm_es8388.h"
#include "freertos/FreeRTOS.h"
#include "freertos/projdefs.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "soc/gpio_reg.h"
#include <stdio.h>
#include <string.h>

#define LOG_TAG "bm_audio"
#define BUFF_LEN 128
#define BM_AUDIO_DMA_DESC_NUM 3

static i2s_chan_handle_t tx_chan = NULL;
static i2s_chan_handle_t rx_chan = NULL;
static bm_es8388_t es_dev = {0};

static int32_t rxbuf32[BUFF_LEN];
static int32_t txbuf32[BUFF_LEN];
static int16_t rxbuf16[BUFF_LEN];
static int16_t txbuf16[BUFF_LEN];

static bm_audio_loop_t audio_loop = NULL;
static volatile uint32_t rx_ovf_count = 0;
static volatile uint32_t tx_ovf_count = 0;

static bool IRAM_ATTR on_rx_ovf(i2s_chan_handle_t handle, i2s_event_data_t *event, void *ctx) {
    (void)handle; (void)event; (void)ctx;
    rx_ovf_count++;
    return false;
}

static bool IRAM_ATTR on_tx_ovf(i2s_chan_handle_t handle, i2s_event_data_t *event, void *ctx) {
    (void)handle; (void)event; (void)ctx;
    tx_ovf_count++;
    return false;
}

void bm_audio_get_stats(bm_audio_stats_t *st) {
    st->rx_ovf = rx_ovf_count;
    st->tx_ovf = tx_ovf_count;
}

int bm_audio_write_es_reg(uint8_t reg, uint8_t val) {
    if (!es_dev.dev) return -1;
    return (int)bm_es8388_write_reg(&es_dev, reg, val);
}

void bm_audio_diag(void) {
    uint32_t bclk_edges = 0, ws_edges = 0, din_edges = 0;
    uint32_t prev = REG_READ(GPIO_IN_REG);
    int64_t t0 = esp_timer_get_time();
    while (esp_timer_get_time() - t0 < 5000) {
        uint32_t cur = REG_READ(GPIO_IN_REG);
        uint32_t diff = cur ^ prev;
        if (diff & (1u << 14)) bclk_edges++;
        if (diff & (1u << 12)) ws_edges++;
        if (diff & (1u << 11)) din_edges++;
        prev = cur;
    }
    printf("AUDIO_DIAG master=%d bclk14_edges_5ms=%lu ws12_edges_5ms=%lu din11_edges_5ms=%lu levels(14,12,11)=(%lu,%lu,%lu)\n",
           CODEC_CLOCK_MASTER, (unsigned long)bclk_edges, (unsigned long)ws_edges, (unsigned long)din_edges,
           (unsigned long)((prev >> 14) & 1u), (unsigned long)((prev >> 12) & 1u), (unsigned long)((prev >> 11) & 1u));
    if (es_dev.dev) {
        static const uint8_t regs[] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x08, 0x09, 0x0A, 0x0C, 0x0D, 0x17, 0x18, 0x2B, 0x2E, 0x2F};
        printf("ES8388_REGS");
        for (size_t i = 0; i < sizeof(regs); i++) {
            uint8_t v = 0;
            esp_err_t e = bm_es8388_read_reg(&es_dev, regs[i], &v);
            if (e == ESP_OK) printf(" %02x=%02x", regs[i], v);
            else printf(" %02x=ERR(%d)", regs[i], (int)e);
        }
        printf("\n");
    }
    fflush(stdout);
}

static void default_audio_loop(size_t n_samples, const int16_t *input, int16_t *output) {
    memcpy(output, input, n_samples * sizeof(int16_t));
}

static void IRAM_ATTR audio_task(void *arg) {
    size_t n = 0;

    for (;;) {
        ESP_ERROR_CHECK(i2s_channel_read(rx_chan, rxbuf32, sizeof(rxbuf32), &n, portMAX_DELAY));

        size_t n_samples = n / sizeof(int32_t);
        for (size_t i = 0; i < n_samples; i++) {
            rxbuf16[i] = (int16_t)(rxbuf32[i] >> 16);
        }

        audio_loop(n_samples, rxbuf16, txbuf16);

        for (size_t i = 0; i < n_samples; i++) {
            txbuf32[i] = ((int32_t)txbuf16[i]) << 16;
        }

        size_t written = 0;
        ESP_ERROR_CHECK(i2s_channel_write(tx_chan, txbuf32, n, &written, portMAX_DELAY));
    }
}

#if CODEC_CLOCK_MASTER
static bool bclk_is_running(void) {
    uint32_t edges = 0;
    uint32_t prev = REG_READ(GPIO_IN_REG);
    int64_t t0 = esp_timer_get_time();
    while (esp_timer_get_time() - t0 < 2000) {
        uint32_t cur = REG_READ(GPIO_IN_REG);
        if ((cur ^ prev) & (1u << 14)) {
            if (++edges >= 16) return true;
        }
        prev = cur;
    }
    return false;
}
#endif

void bm_setup_audio(bm_audio_config_t config) {
    if (config.audio_loop == NULL) {
        ESP_LOGW(LOG_TAG, "No audio_loop provided. assigning default io pipe.");
        audio_loop = default_audio_loop;
    } else {
        audio_loop = config.audio_loop;
    }

    // 1) Allocate & initialize full-duplex I2S0 BEFORE starting the codec clocks so
    //    GPIO14 (BCLK), GPIO12 (LRCK) and GPIO11 (DIN) are already slave inputs on ES1.
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,
        CODEC_CLOCK_MASTER ? I2S_ROLE_SLAVE : I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num  = BM_AUDIO_DMA_DESC_NUM;
    chan_cfg.dma_frame_num = config.buffer_size;
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx_chan, &rx_chan));

    // Configure std (Philips) mode for BOTH channels: 32-bit slots (64 fs BCLK).
    i2s_std_config_t std_cfg = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(bm_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                        I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = CODEC_CLOCK_MASTER ? I2S_GPIO_UNUSED : GPIO_NUM_21,  // ES1: GPIO21 open
            .bclk = GPIO_NUM_14,
            .ws   = GPIO_NUM_12,
            .dout = GPIO_NUM_13,
            .din  = GPIO_NUM_11,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };

    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx_chan, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx_chan, &std_cfg));
    const i2s_event_callbacks_t rx_cbs = {.on_recv_q_ovf = on_rx_ovf};
    const i2s_event_callbacks_t tx_cbs = {.on_send_q_ovf = on_tx_ovf};
    ESP_ERROR_CHECK(i2s_channel_register_event_callback(rx_chan, &rx_cbs, NULL));
    ESP_ERROR_CHECK(i2s_channel_register_event_callback(tx_chan, &tx_cbs, NULL));

    // 2) Setup ES8388 (24-bit I2S words in 32-bit slots / 64 fs BCLK, matching master)
    // 32bit R1: SDA IO39, SCL IO38 (BM 32bit-5v: IO48 / IO47), docs/firmware-pins.md
    ESP_ERROR_CHECK(bm_es8388_init_new_bus(&es_dev, I2C_NUM_0, GPIO_NUM_39, GPIO_NUM_38, 400000));
    ESP_ERROR_CHECK(bm_es8388_init_sequence(&es_dev));
    // 24-bit I2S words on both converters (ADCCONTROL4 bits 4:2 and DACCONTROL1 bits 5:3 = 000).
    ESP_ERROR_CHECK(bm_es8388_write_reg(&es_dev, ES8388_ADCCONTROL4, 0x00));
    ESP_ERROR_CHECK(bm_es8388_write_reg(&es_dev, ES8388_DACCONTROL1, 0x00));

    bm_es8388_output_select(&es_dev, OUT1);
    // 32bit R1: audio inputs on LIN2/RIN2 (BM: LIN1/RIN1)
    bm_es8388_input_select(&es_dev, IN2);
    // Volume 30 is 0 dB. Max is 33 (+4.5 dB), but ~0.9 Vrms full scale on
    // 3.3 V has only ~2 dB to the rail: keep 0 dB, the level is made digitally.
    bm_es8388_set_output_volume(&es_dev, 30);
    bm_es8388_set_input_gain(&es_dev, 0);
    bm_es8388_set_alc_mode(&es_dev, DISABLE);
    bm_es8388_mixer_source_select(&es_dev, MIXADC, MIXADC);
    bm_es8388_mixer_source_control_combined(&es_dev, DACOUT);
#if CODEC_CLOCK_MASTER
    // 32bit ES1 board: Y2 (11.2896 MHz = 256 x 44.1 kHz) clocks the codec, so the ES8388 is the I2S
    // master and the ESP32-S3 a slave (docs/research.md section 10). Register 8: MSC = 1, BCLK = MCLK / 4
    // (64 fs, datasheet table 2); ADCFsRatio / DACFsRatio stay 256 fs from the init sequence.
    // Set MASTERMODE=0x84 BEFORE pulsing CHIPPOWER 0xF3 -> 0x00 (stops & restarts STM, DEM and DLL
    // while already in master mode), then wait until SCLK on GPIO14 actually starts toggling.
    bool sclk_ok = false;
    for (int attempt = 0; attempt < 3 && !sclk_ok; attempt++) {
        ESP_ERROR_CHECK(bm_es8388_write_reg(&es_dev, ES8388_MASTERMODE, 0x84));
        ESP_ERROR_CHECK(bm_es8388_write_reg(&es_dev, ES8388_CHIPPOWER, 0xF3));
        vTaskDelay(pdMS_TO_TICKS(10));
        ESP_ERROR_CHECK(bm_es8388_write_reg(&es_dev, ES8388_CHIPPOWER, 0x00));
        int64_t t_rel = esp_timer_get_time();
        while (esp_timer_get_time() - t_rel < 200000) {
            if (bclk_is_running()) {
                ESP_LOGI(LOG_TAG, "ES8388 SCLK ready in %lld ms (attempt %d)",
                         (long long)((esp_timer_get_time() - t_rel) / 1000), attempt + 1);
                sclk_ok = true;
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(5));
        }
        if (!sclk_ok) {
            ESP_LOGW(LOG_TAG, "ES8388 SCLK timeout after attempt %d, retrying", attempt + 1);
        }
    }
#endif

    // 3) Enable both channels
    ESP_ERROR_CHECK(i2s_channel_enable(tx_chan));
    ESP_ERROR_CHECK(i2s_channel_enable(rx_chan));

    // 4) Run audio loop in core 1 at the highest priority to avoid underruns
    const UBaseType_t audio_task_priority = configMAX_PRIORITIES - 1;
    xTaskCreatePinnedToCore(audio_task, "audio_task", 8192, NULL,
                            audio_task_priority, NULL, APP_CPU_NUM);
}
