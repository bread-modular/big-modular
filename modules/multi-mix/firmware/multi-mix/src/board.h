// MCU board: clocks, SysTick, pins that are not I2S/I2C, USBHS interrupt.
//
// Pin map (modules/multi-mix docs/research.md section 5, MCU board S4):
//   PB6/PB7  USBHS D-/D+          PC11  VBUS_DET (10k/20k divider)
//   PB13/PB12/PB15  I2S2 CK/WS/SD (slave TX -> R110 33R -> codec DIN1, TDM)
//   PB3/PA15/PB5    I2S3 CK/WS/SD (slave RX <- codec DOUT1, TDM); PB3 / PA15 are
//                   tied to PB13 / PB12 on the MCU board
//   PB14     SPI2_MISO, tied to PB15 (SPI-slave fallback): always an input
//   PB10/PB11 I2C2 SCL/SDA        PC0   CODEC_RST (10k pull-down on the carrier)
//   PC2/PC3/PA0/PA1 MUX_S0-S3 (74HC4067), PC1 POT_ADC (ADC_IN11)
//   PA8      NORM_PROBE           PA2   LINK_N (low = CLK IN connected)
//   PA10     USART1_RX = MIDI_RX (31250 baud, not inverted)
#ifndef BOARD_H_
#define BOARD_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ch32v30x.h"

void board_init(void);
// APB2 clock (USART1, ADC1): HCLK / 2 (board_init).
static inline uint32_t board_pclk2_hz(void) { return SystemCoreClock / 2u; }
uint32_t board_millis(void);
void board_delay_ms(uint32_t ms);
void board_delay_us(uint32_t us);
bool board_vbus_present(void);
// Main loop: VBUS sense debounced (a low has to last BOARD_VBUS_OFF_MS before
// it counts as unplugged); returns the debounced state. Shorter lows while
// plugged are counted in board_vbus_dips, unplugs in board_vbus_offs.
#define BOARD_VBUS_OFF_MS 50u
bool board_vbus_task(void);
extern volatile uint32_t board_vbus_dips, board_vbus_offs;
void board_codec_reset(bool asserted);
// LINK_N (PA2) low = CLK IN connected: this unit is a clock slave.
static inline bool board_link_n_low(void) { return (GPIOA->INDR & GPIO_Pin_2) == 0; }
void board_serial(char *out, size_t len);
void board_reset(void);
// Cause of the last MCU reset (RCC reset flags read at start-up).
const char *board_reset_cause(void);
// Reset into the DFU bootloader (../bootloader) for ../flash.sh.
void board_reset_to_dfu(void);
// Rewrite + verify the DFU bootloader from RAM (console `blwrite`). Stop TDM first.
bool board_write_bootloader(uint8_t const *img, uint32_t len);
// Settings page: the last 256 bytes of the application area (0x0003FF00..
// 0x0003FFFF, read through the 0x0803FF00 alias), which the linker script
// leaves free (Makefile: the image ends below 0x0003FC00). The DFU bootloader
// erases only the pages it writes, so the page survives firmware updates;
// ../flash.sh --full erases it. Used by src/settings.c.
#define BOARD_SETTINGS_BYTES 256u
void const *board_settings(void);
// Erase the page and write `len` bytes (0: erase only), verified. Stop TDM first.
bool board_settings_write(void const *data, uint32_t len);
// Erase + program + verify time of the last board_settings_write, us (SysTick).
extern uint32_t board_settings_write_us;
uint32_t board_crc32(void const *data, uint32_t len);
// Main loop: feeds the bootloader's watchdog and confirms a newly downloaded
// image once the host has kept it configured (../bootloader/src/boot.h).
void board_boot_task(bool configured);

// Critical section against the TDM DMA handlers that keeps the USBHS interrupt
// (priority 0, board_init) running: masks the priorities >= 0x40 through the
// PFIC threshold.
static inline uint32_t board_irq_mask(void) {
  uint32_t const prev = PFIC->ITHRESDR;
  PFIC->ITHRESDR = 0x40;
  (void) PFIC->ITHRESDR;
  return prev;
}

static inline void board_irq_restore(uint32_t prev) {
  PFIC->ITHRESDR = prev;
}

#endif
