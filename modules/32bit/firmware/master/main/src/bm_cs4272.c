#include "bm_cs4272.h"

#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "cs4272"
#define I2C_TIMEOUT_MS 20
#define I2C_HZ 100000  // CS4272 control port: I2C up to 100 kHz

esp_err_t bm_cs4272_write_reg(bm_cs4272_t *cs, uint8_t reg, uint8_t val) {
    uint8_t buf[2] = {reg, val};  // MAP (INCR = 0), data
    return i2c_master_transmit(cs->dev, buf, 2, I2C_TIMEOUT_MS);
}

// MAP write, STOP, then the read (the datasheet's read sequence; no repeated start).
esp_err_t bm_cs4272_read_reg(bm_cs4272_t *cs, uint8_t reg, uint8_t *val) {
    ESP_RETURN_ON_ERROR(i2c_master_transmit(cs->dev, &reg, 1, I2C_TIMEOUT_MS), TAG, "MAP 0x%02x", reg);
    return i2c_master_receive(cs->dev, val, 1, I2C_TIMEOUT_MS);
}

esp_err_t bm_cs4272_init(bm_cs4272_t *cs, i2c_port_t port, gpio_num_t sda, gpio_num_t scl, gpio_num_t rst) {
    memset(cs, 0, sizeof(*cs));

    // RST low (as R17 holds it), then high: the codec waits in power-down for the control port.
    gpio_config_t rst_cfg = {.pin_bit_mask = 1ULL << rst, .mode = GPIO_MODE_OUTPUT};
    ESP_RETURN_ON_ERROR(gpio_config(&rst_cfg), TAG, "RST pin");
    gpio_set_level(rst, 0);
    vTaskDelay(pdMS_TO_TICKS(2));

    // R106 / R107 2.2k pull-ups on the MCU board; the internal ones only add to them.
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = port,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags = {.enable_internal_pullup = true},
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &cs->bus), TAG, "bus");
    i2c_device_config_t dev_cfg = {.device_address = CS4272_ADDR, .scl_speed_hz = I2C_HZ};
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(cs->bus, &dev_cfg, &cs->dev), TAG, "device");

    gpio_set_level(rst, 1);
    esp_rom_delay_us(500);

    // Within 10 ms of RST high: control port on, still powered down.
    esp_err_t err = ESP_FAIL;
    for (int i = 0; i < 5 && err != ESP_OK; i++) {
        err = bm_cs4272_write_reg(cs, CS4272_MODE2, CS4272_MODE2_CPEN | CS4272_MODE2_PDN);
        if (err != ESP_OK) esp_rom_delay_us(500);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "no I2C answer at 0x%02x (codec unpowered, not soldered or SDA / SCL open): %s", CS4272_ADDR,
                 esp_err_to_name(err));
        return err;
    }

    // Single speed, MCLK / LRCK = 512 (24.576 MHz -> 48 kHz), master (SCLK = 64 fs), DAC I2S 24-bit.
    ESP_RETURN_ON_ERROR(bm_cs4272_write_reg(cs, CS4272_MODE1,
                                            CS4272_MODE1_SINGLE_SPEED | CS4272_MODE1_RATIO_512 |
                                                CS4272_MODE1_MASTER | CS4272_MODE1_DAC_I2S),
                        TAG, "mode 1");
    // No auto-mute (it would mute after 8192 zero samples), fast roll-off, no de-emphasis, no ramp.
    ESP_RETURN_ON_ERROR(bm_cs4272_write_reg(cs, CS4272_DACCTL, 0x00), TAG, "dac ctl");
    // A and B volume separate, soft ramp, ATAPI 1001 = L to A, R to B (the default).
    ESP_RETURN_ON_ERROR(bm_cs4272_write_reg(cs, CS4272_DACMIX, 0x29), TAG, "dac mix");
    ESP_RETURN_ON_ERROR(bm_cs4272_write_reg(cs, CS4272_VOLA, 0x00), TAG, "vol A");  // 0 dB, not muted
    ESP_RETURN_ON_ERROR(bm_cs4272_write_reg(cs, CS4272_VOLB, 0x00), TAG, "vol B");
    // ADC I2S 24-bit, no dither, not muted, high-pass on (removes the converter's DC offset).
    ESP_RETURN_ON_ERROR(bm_cs4272_write_reg(cs, CS4272_ADCCTL, CS4272_ADCCTL_ADC_I2S), TAG, "adc ctl");

    // Read back what was written: a wrong value means a bad control port link.
    static const uint8_t check[][2] = {
        {CS4272_MODE1, CS4272_MODE1_RATIO_512 | CS4272_MODE1_MASTER | CS4272_MODE1_DAC_I2S},
        {CS4272_DACMIX, 0x29},
        {CS4272_ADCCTL, CS4272_ADCCTL_ADC_I2S},
    };
    for (size_t i = 0; i < sizeof(check) / sizeof(check[0]); i++) {
        uint8_t v = 0;
        err = bm_cs4272_read_reg(cs, check[i][0], &v);
        if (err != ESP_OK || v != check[i][1]) {
            ESP_LOGE(TAG, "register 0x%02x reads 0x%02x (%s), wrote 0x%02x", check[i][0], v, esp_err_to_name(err),
                     check[i][1]);
            return err != ESP_OK ? err : ESP_ERR_INVALID_RESPONSE;
        }
    }
    bm_cs4272_read_reg(cs, CS4272_CHIPID, &cs->chip_id);

    // Power up: the codec starts SCLK / LRCK.
    ESP_RETURN_ON_ERROR(bm_cs4272_write_reg(cs, CS4272_MODE2, CS4272_MODE2_CPEN), TAG, "power up");
    ESP_LOGI(TAG, "CS4272 up: chip id 0x%02x (part %u, revision %u), master 48 kHz, I2S 24-bit", cs->chip_id,
             cs->chip_id >> 4, cs->chip_id & 0x0F);
    return ESP_OK;
}
