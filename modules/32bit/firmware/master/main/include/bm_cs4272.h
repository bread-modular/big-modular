#pragma once

// CS4272 (S4 carrier U3) over I2C, control-port mode, address 0x10 (AD0 = GND).
// The codec runs from its own 24.576 MHz oscillator (Y1) as the I2S clock master:
// single speed, MCLK / LRCK = 512 -> 48 kHz, SCLK = 64 fs, I2S format, 24-bit
// data on both converters. The ESP32-S3 I2S port is its slave.
//
// Power-up (datasheet "Recommended power-up sequence", schematic note): RST low
// (R17 holds it there until the MCU drives it), RST high, write CPEN + PDN to
// Mode Control 2 within 10 ms, set registers 1..6, clear PDN.

#include <stdint.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CS4272_ADDR 0x10

#define CS4272_MODE1 0x01   // Mode Control 1: speed, MCLK ratio, M/S, DAC format
#define CS4272_DACCTL 0x02  // DAC Control: auto-mute, filter, de-emphasis, ramp, invert
#define CS4272_DACMIX 0x03  // DAC Volume & Mixing: B=A, soft / zero cross, ATAPI
#define CS4272_VOLA 0x04    // DAC channel A volume (bit 7 mute, 6:0 attenuation in dB)
#define CS4272_VOLB 0x05    // DAC channel B volume
#define CS4272_ADCCTL 0x06  // ADC Control: dither, format, mute, high-pass
#define CS4272_MODE2 0x07   // Mode Control 2: loopback, mute A=B, freeze, CPEN, PDN
#define CS4272_CHIPID 0x08  // Chip ID: part 7:4 (0000), revision 3:0

#define CS4272_MODE1_SINGLE_SPEED 0x00
#define CS4272_MODE1_RATIO_512 0x20  // single speed: MCLK / LRCK = 512 (MCLK / 2 inside)
#define CS4272_MODE1_MASTER 0x08
#define CS4272_MODE1_DAC_I2S 0x01
#define CS4272_ADCCTL_ADC_I2S 0x10
#define CS4272_MODE2_LOOP 0x10  // internal digital loopback: ADC -> DAC, SDIN ignored (datasheet 5.2.4)
#define CS4272_MODE2_CPEN 0x02
#define CS4272_MODE2_PDN 0x01

typedef struct {
    i2c_master_bus_handle_t bus;
    i2c_master_dev_handle_t dev;
    uint8_t chip_id;
} bm_cs4272_t;

// Releases RST, takes the control port and starts the codec as the clock master.
// Fails (codec held in reset or powered down) if it does not answer on I2C.
esp_err_t bm_cs4272_init(bm_cs4272_t *cs, i2c_port_t port, gpio_num_t sda, gpio_num_t scl, gpio_num_t rst);
esp_err_t bm_cs4272_write_reg(bm_cs4272_t *cs, uint8_t reg, uint8_t val);
esp_err_t bm_cs4272_read_reg(bm_cs4272_t *cs, uint8_t reg, uint8_t *val);

#ifdef __cplusplus
}
#endif
