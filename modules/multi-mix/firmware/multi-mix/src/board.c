#include "board.h"

#include <stdio.h>
#include <string.h>

#include "boot.h"
#include "tdm.h"
#include "tusb.h"

static volatile uint32_t ticks_ms;

__attribute__((interrupt)) void SysTick_Handler(void) {
  SysTick->SR = 0;
  ticks_ms++;
}

// Audio worker, pended by the USBHS capture (dcd_ch32_usbhs.c) and the TDM DMA
// handlers: USB transfer processing (re-arms the iso endpoints) and the TDM
// halves, one at a time with the USB work in between (as modules/usb-audio).
__attribute__((interrupt)) void SW_Handler(void) {
  do {
    tud_int_handler(0);
  } while (tdm_service());
}

__attribute__((interrupt)) void HardFault_Handler(void) {
  NVIC_SystemReset();
}

static uint32_t reset_flags;

const char *board_reset_cause(void) {
  // RCC RSTSCKR flags of the last reset (the bootloader leaves them alone).
  if (reset_flags & RCC_IWDGRSTF) return "independent watchdog";
  if (reset_flags & RCC_WWDGRSTF) return "window watchdog";
  if (reset_flags & RCC_LPWRRSTF) return "low power";
  if (reset_flags & RCC_SFTRSTF) return "software (reboot, DFU, flash, HardFault)";
  if (reset_flags & RCC_PORRSTF) return "power on";
  if (reset_flags & RCC_PINRSTF) return "RESET pin";
  return "unknown";
}

uint32_t board_millis(void) {
  return ticks_ms;
}

void board_delay_ms(uint32_t ms) {
  uint32_t start = ticks_ms;
  while ((uint32_t) (ticks_ms - start) < ms) {
  }
}

// SysTick counts HCLK and reloads every millisecond.
void board_delay_us(uint32_t us) {
  uint32_t const per_us = SystemCoreClock / 1000000u;
  uint32_t const period = (uint32_t) SysTick->CMP + 1u;
  uint32_t last = (uint32_t) SysTick->CNT;
  uint32_t elapsed = 0, target = us * per_us;
  while (elapsed < target) {
    uint32_t now = (uint32_t) SysTick->CNT;
    elapsed += (now >= last) ? (now - last) : (now + period - last);
    last = now;
  }
}

bool board_vbus_present(void) {
  return GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_11) == Bit_SET;
}

volatile uint32_t board_vbus_dips, board_vbus_offs;

bool board_vbus_task(void) {
  static bool started, state, low;
  static uint32_t low_since;
  bool const raw = board_vbus_present();
  uint32_t const now = ticks_ms;
  if (!started) {
    started = true;
    state = raw;
  }
  if (raw) {
    if (low && state) board_vbus_dips++;
    low = false;
    state = true;
  } else {
    if (!low) {
      low = true;
      low_since = now;
    }
    if (state && now - low_since >= BOARD_VBUS_OFF_MS) {
      state = false;
      board_vbus_offs++;
    }
  }
  return state;
}

void board_codec_reset(bool asserted) {
  GPIO_WriteBit(GPIOC, GPIO_Pin_0, asserted ? Bit_RESET : Bit_SET);
}

void board_serial(char *out, size_t len) {
  // 64-bit unique ID (ESIG UNIID1..2; UNIID3 reads E339E339 on this chip),
  // so units on one host (clock link) are told apart.
  uint32_t const *uid = (uint32_t const *) 0x1FFFF7E8;
  snprintf(out, len, "%08lX%08lX", (unsigned long) uid[0], (unsigned long) uid[1]);
}

void board_reset(void) {
  NVIC_SystemReset();
}

void board_reset_to_dfu(void) {
  RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
  PWR->CTLR |= PWR_CTLR_DBP;
  BKP->DATAR1 = BOOT_DFU_MAGIC;
  tud_disconnect();
  board_delay_ms(20);
  NVIC_SystemReset();
}

// Rewrites the DFU bootloader (flash 0x0000 up to BOOT_APP_BASE) and reads it
// back, so a bootloader fix needs no BOOT / RESET either. The application keeps
// running from its own sectors; a reset before this returns true would leave no
// bootloader (recovery: BOOT + RESET, ../flash.sh --full). Flash erase, program
// and read-back need a flash clock <= 60 MHz, so HCLK is halved meanwhile (WCH
// FLASH example, note b). The flash controller takes the 0x08000000 alias.
bool board_write_bootloader(uint8_t const *img, uint32_t len) {
  static uint32_t page[64];
  if (len < 8 || len > BOOT_APP_BASE) return false;
  uint32_t const span = (len + 255u) & ~255u;
  RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | RCC_HPRE_DIV2;
  bool ok = FLASH_ROM_ERASE(FLASH_BASE, BOOT_APP_BASE) == FLASH_COMPLETE;
  for (uint32_t off = 0; ok && off < span; off += 256u) {
    uint32_t const n = len - off < 256u ? len - off : 256u;
    for (uint32_t i = 0; i < 64; i++) page[i] = 0xE339E339u;   // erased value
    memcpy(page, img + off, n);
    ok = FLASH_ROM_WRITE(FLASH_BASE + off, page, 256u) == FLASH_COMPLETE &&
         memcmp((void const *) (FLASH_BASE + off), page, 256u) == 0;
    IWDG->CTLR = 0xAAAA;
  }
  RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | RCC_HPRE_DIV1;
  return ok;
}

#define SETTINGS_ADDR (FLASH_BASE + BOOT_APP_END - BOARD_SETTINGS_BYTES)

void const *board_settings(void) {
  return (void const *) SETTINGS_ADDR;
}

uint32_t board_settings_write_us;

// SysTick position in HCLK cycles: millisecond count x period + counter,
// read again if the millisecond moved meanwhile.
static uint64_t systick_cycles(void) {
  uint32_t ms, cnt;
  do {
    ms = ticks_ms;
    cnt = (uint32_t) SysTick->CNT;
  } while (ms != ticks_ms);
  return (uint64_t) ms * ((uint32_t) SysTick->CMP + 1u) + cnt;
}

bool board_settings_write(void const *data, uint32_t len) {
  static uint32_t page[BOARD_SETTINGS_BYTES / 4];
  if (len > BOARD_SETTINGS_BYTES) return false;
  for (uint32_t i = 0; i < BOARD_SETTINGS_BYTES / 4; i++) page[i] = 0xE339E339u;   // erased value
  if (len) memcpy(page, data, len);
  RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | RCC_HPRE_DIV2;
  // Timed at HCLK / 2: SysTick counts HCLK, so the cycles are at half the clock.
  uint64_t const t0 = systick_cycles();
  bool ok = FLASH_ROM_ERASE(SETTINGS_ADDR, BOARD_SETTINGS_BYTES) == FLASH_COMPLETE;
  if (ok && len) ok = FLASH_ROM_WRITE(SETTINGS_ADDR, page, BOARD_SETTINGS_BYTES) == FLASH_COMPLETE;
  ok = ok && memcmp((void const *) SETTINGS_ADDR, page, BOARD_SETTINGS_BYTES) == 0;
  uint64_t const t1 = systick_cycles();
  IWDG->CTLR = 0xAAAA;
  RCC->CFGR0 = (RCC->CFGR0 & ~RCC_HPRE) | RCC_HPRE_DIV1;
  board_settings_write_us = (uint32_t) ((t1 - t0) / (SystemCoreClock / 2000000u));
  return ok;
}

uint32_t board_crc32(void const *data, uint32_t len) {
  uint8_t const *p = data;
  uint32_t c = 0xFFFFFFFFu;
  while (len--) {
    c ^= *p++;
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}

// A new image (BKP DATAR2 = BOOT_TRIAL_TAG | attempts) is confirmed after 3 s
// configured by the host. Without that within BOOT_TRIAL_MS of VBUS it resets,
// so the bootloader counts a failed start; crashes and watchdog resets count too.
void board_boot_task(bool configured) {
  static bool checked, trial;
  static uint32_t vbus_since, configured_since;
  IWDG->CTLR = 0xAAAA;
  uint32_t const now = ticks_ms;
  if (!checked) {
    checked = true;
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
    trial = (BKP->DATAR2 & BOOT_TRIAL_MASK) == BOOT_TRIAL_TAG;
    vbus_since = configured_since = now;
  }
  if (!trial) return;
  if (!configured) configured_since = now;
  if (!board_vbus_present()) vbus_since = now;
  if (now - configured_since >= 3000u) {
    PWR->CTLR |= PWR_CTLR_DBP;
    BKP->DATAR2 = 0;
    PWR->CTLR &= ~PWR_CTLR_DBP;
    trial = false;
  } else if (now - vbus_since >= BOOT_TRIAL_MS) {
    NVIC_SystemReset();
  }
}

void board_init(void) {
  __disable_irq();
  SystemCoreClockUpdate();

  // The startup enables 4-level nesting (preemption bits [7:6]). The USBHS
  // interrupt only captures transfer status (dcd_ch32_usbhs.c) and preempts
  // everything; all other handlers share the level below it (nesting two deep).
  reset_flags = RCC->RSTSCKR;
  RCC->RSTSCKR |= RCC_RMVF;
  NVIC_SetPriority(USBHS_IRQn, 0x00);
  NVIC_SetPriority(Software_IRQn, 0x40);
  NVIC_SetPriority(DMA1_Channel5_IRQn, 0x40);   // SPI2_TX = I2S2 TX (codec DIN1)
  NVIC_SetPriority(DMA2_Channel1_IRQn, 0x40);   // SPI3_RX = I2S3 RX (codec DOUT1)
  NVIC_SetPriority(SysTicK_IRQn, 0x40);
  NVIC_EnableIRQ(SysTicK_IRQn);
  SysTick->CTLR = 0;
  SysTick->SR = 0;
  SysTick->CNT = 0;
  SysTick->CMP = SystemCoreClock / 1000 - 1;
  SysTick->CTLR = 0xF;   // enable, interrupt, HCLK, auto-reload

  // USBHS PHY PLL from the 8 MHz HSE (as the WCH EVT / TinyUSB BSP)
  RCC_USBCLK48MConfig(RCC_USBCLK48MCLKSource_USBPHY);
  RCC_USBHSPLLCLKConfig(RCC_HSBHSPLLCLKSource_HSE);
  RCC_USBHSConfig(RCC_USBPLL_Div2);
  RCC_USBHSPLLCKREFCLKConfig(RCC_USBHSPLLCKREFCLK_4M);
  RCC_USBHSPHYPLLALIVEcmd(ENABLE);
  RCC_AHBPeriphClockCmd(RCC_AHBPeriph_USBHS, ENABLE);

  // APB2 = HCLK / 2 (72 MHz), so the ADC clock (APB2 / 6 = 12 MHz) stays under
  // its 14 MHz limit. APB2 clocks only GPIO, AFIO, ADC1 and USART1 here (I2S2 /
  // I2S3 are slaves on APB1, USBHS is on AHB).
  RCC->CFGR0 = (RCC->CFGR0 & ~RCC_PPRE2) | RCC_PPRE2_DIV2;
  RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB | RCC_APB2Periph_GPIOC | RCC_APB2Periph_AFIO, ENABLE);

  GPIO_InitTypeDef gpio = {0};
  // Codec RST (PC0, R17 10k pull-down on the carrier): low until the codec driver releases it.
  GPIO_ResetBits(GPIOC, GPIO_Pin_0);
  gpio.GPIO_Pin = GPIO_Pin_0;
  gpio.GPIO_Mode = GPIO_Mode_Out_PP;
  gpio.GPIO_Speed = GPIO_Speed_2MHz;
  GPIO_Init(GPIOC, &gpio);
  // Pot mux selects MUX_S0-S3 (PC2, PC3, PA0, PA1) low = RV101 CH1 VOL; NORM_PROBE (PA8) low.
  GPIO_ResetBits(GPIOC, GPIO_Pin_2 | GPIO_Pin_3);
  gpio.GPIO_Pin = GPIO_Pin_2 | GPIO_Pin_3;
  GPIO_Init(GPIOC, &gpio);
  GPIO_ResetBits(GPIOA, GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_8);
  gpio.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_8;
  GPIO_Init(GPIOA, &gpio);

  // Inputs: VBUS_DET (PC11, 10k/20k divider), LINK_N (PA2, low = CLK IN connected),
  // MIDI_RX (PA10), POT_ADC (PC1) and PB14 (tied to PB15 = I2S2 SD TX: must never drive).
  gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
  gpio.GPIO_Pin = GPIO_Pin_11;
  GPIO_Init(GPIOC, &gpio);
  gpio.GPIO_Pin = GPIO_Pin_2 | GPIO_Pin_10;
  GPIO_Init(GPIOA, &gpio);
  gpio.GPIO_Pin = GPIO_Pin_14;
  GPIO_Init(GPIOB, &gpio);
  gpio.GPIO_Mode = GPIO_Mode_AIN;
  gpio.GPIO_Pin = GPIO_Pin_1;
  GPIO_Init(GPIOC, &gpio);

  __enable_irq();
}
