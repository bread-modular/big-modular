#include "codec.h"

#include "board.h"

#define CODEC_ADDR      (0x48 << 1)
#define I2C_TIMEOUT_US  2000

// Mode control (03h): FM[5:4] speed (master), MCLK_FREQ[3:1] divider, POPG = 0.
// MCLK is the 24.576 MHz oscillator; every rate uses MCLK / 2 (datasheet table 7):
//   192 kHz quad speed MCLK/LRCK 128, 96 kHz double 256, 48 kHz single 512.
#define MODE_1X         0x00
#define MODE_2X         0x10
#define MODE_4X         0x20
#define MODE_DIV2       0x04

#define PWR_PDN         0x01
#define FMT_FRZ_A       0x80
#define FMT_FRZ_B       0x40
#define FMT_DAC_I2S     0x08
#define FMT_ADC_I2S     0x01
#define TRANS_INV_ADC_B 0x10
#define TRANS_INV_ADC_A 0x08

static codec_state_t state = CODEC_OFF;
static uint8_t chip_id;

const char *codec_state_name(codec_state_t s) {
  switch (s) {
    case CODEC_OFF: return "off";
    case CODEC_NO_ACK: return "no I2C answer at 0x48";
    case CODEC_BAD_ID: return "wrong chip ID";
    case CODEC_READY: return "configured, not started";
    case CODEC_RUNNING: return "running";
  }
  return "?";
}

codec_state_t codec_state(void) {
  return state;
}

uint8_t codec_chip_id(void) {
  return chip_id;
}

// ---- I2C2 (PB10 SCL, PB11 SDA, 2.2k pull-ups on the carrier), 100 kHz, polled
//
// Master only, one data byte per read, ACK never enabled. Two rules of this
// (STM32F1-style) controller, both from the bench of modules/multi-mix (its
// firmware/README.md, 0.4.3; the same code up to 1.1.0 here):
// - CTLR1 is not written while a STOP is pending. The hardware clears the STOP
//   bit when the STOP has gone out; a read-modify-write of CTLR1 that straddles
//   that moment (an interrupt between its read and its write) puts the bit
//   back. That second request waits on the idle bus and ends the next transfer
//   right after its address byte. Up to 1.1.0 the ACK bit was set again after
//   each read, so a read under USB load could leave a STOP behind: every
//   transfer after it failed until the peripheral was reset (the next codec
//   start: 2 s late, `regs` until then).
// - STAR2 is read only to clear ADDR: read after STAR1 it clears an ADDR that
//   was set after the STAR1 read (I2C_CheckEvent() reads both, so an interrupt
//   between the two can lose the flag).

codec_i2c_t codec_i2c;

enum { STEP_IDLE = 1, STEP_START, STEP_ADDR_W, STEP_REG, STEP_VAL, STEP_IDLE_R, STEP_START_R, STEP_ADDR_R, STEP_DATA };

// A STAR1 flag, or false on a NACK / after I2C_TIMEOUT_US.
static bool wait_star1(uint16_t flag) {
  for (uint32_t t = 0; t < I2C_TIMEOUT_US; t++) {
    uint16_t const s = I2C2->STAR1;
    if (s & flag) return true;
    if (s & I2C_STAR1_AF) break;   // NACK
    board_delay_us(1);
  }
  return false;
}

// Bus free and no STOP pending: CTLR1 may be written (START).
static bool wait_idle(void) {
  for (uint32_t t = 0; t < I2C_TIMEOUT_US; t++) {
    if (!(I2C2->CTLR1 & I2C_CTLR1_STOP) && !(I2C2->STAR2 & I2C_STAR2_BUSY)) return true;
    board_delay_us(1);
  }
  return false;
}

// Clock out a slave that holds SDA low (e.g. after a reset mid-transfer).
static void i2c_bus_clear(void) {
  GPIO_InitTypeDef gpio = {0};
  gpio.GPIO_Pin = GPIO_Pin_10 | GPIO_Pin_11;
  gpio.GPIO_Mode = GPIO_Mode_Out_OD;
  gpio.GPIO_Speed = GPIO_Speed_2MHz;
  GPIO_SetBits(GPIOB, GPIO_Pin_10 | GPIO_Pin_11);
  GPIO_Init(GPIOB, &gpio);
  for (int i = 0; i < 9 && GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_11) == Bit_RESET; i++) {
    GPIO_ResetBits(GPIOB, GPIO_Pin_10);
    board_delay_us(5);
    GPIO_SetBits(GPIOB, GPIO_Pin_10);
    board_delay_us(5);
  }
  // STOP: SDA low -> high while SCL high
  GPIO_ResetBits(GPIOB, GPIO_Pin_11);
  board_delay_us(5);
  GPIO_SetBits(GPIOB, GPIO_Pin_11);
  board_delay_us(5);
}

static void i2c_init(void) {
  RCC_APB1PeriphClockCmd(RCC_APB1Periph_I2C2, ENABLE);
  i2c_bus_clear();

  GPIO_InitTypeDef gpio = {0};
  gpio.GPIO_Pin = GPIO_Pin_10 | GPIO_Pin_11;
  gpio.GPIO_Mode = GPIO_Mode_AF_OD;
  gpio.GPIO_Speed = GPIO_Speed_50MHz;
  GPIO_Init(GPIOB, &gpio);

  I2C_DeInit(I2C2);   // peripheral reset: also drops a pending START / STOP
  I2C_InitTypeDef i2c = {0};
  i2c.I2C_ClockSpeed = 100000;
  i2c.I2C_Mode = I2C_Mode_I2C;
  i2c.I2C_DutyCycle = I2C_DutyCycle_2;
  i2c.I2C_OwnAddress1 = 0x02;
  i2c.I2C_Ack = I2C_Ack_Disable;   // master, single-byte reads: never needed (rule 1)
  i2c.I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit;
  I2C_Init(I2C2, &i2c);
  I2C_Cmd(I2C2, ENABLE);
}

// A failed transfer: kept for `status`, then the bus is cleared and the
// peripheral reset, so the next transfer starts clean whatever state this one
// left (a STOP request on a bus this is not the master of would stay pending).
static bool i2c_fail(uint8_t step) {
  codec_i2c.fails++;
  codec_i2c.step = step;
  codec_i2c.star1 = I2C2->STAR1;
  codec_i2c.star2 = I2C2->STAR2;
  codec_i2c.ctlr1 = I2C2->CTLR1;
  codec_i2c.ms = board_millis();
  i2c_init();
  return false;
}

// START + address + register address (MAP byte); 0 or the step that failed.
static uint8_t i2c_start_write(uint8_t reg) {
  if (!wait_idle()) return STEP_IDLE;
  I2C_GenerateSTART(I2C2, ENABLE);
  if (!wait_star1(I2C_STAR1_SB)) return STEP_START;
  I2C_Send7bitAddress(I2C2, CODEC_ADDR, I2C_Direction_Transmitter);
  if (!wait_star1(I2C_STAR1_ADDR)) return STEP_ADDR_W;
  (void) I2C2->STAR1;
  (void) I2C2->STAR2;   // clears ADDR
  I2C_SendData(I2C2, reg);
  // BTF: the byte and its ACK are through; SCL is held low until the next step.
  if (!wait_star1(I2C_STAR1_BTF)) return STEP_REG;
  return 0;
}

bool codec_write(uint8_t reg, uint8_t val) {
  uint8_t const step = i2c_start_write(reg);
  if (step) return i2c_fail(step);
  I2C_SendData(I2C2, val);
  if (!wait_star1(I2C_STAR1_BTF)) return i2c_fail(STEP_VAL);
  I2C_GenerateSTOP(I2C2, ENABLE);   // the next transfer waits for it (wait_idle)
  return true;
}

// Read: a write of the MAP byte (aborted write, datasheet 6.1.2), then a one-byte read.
bool codec_read(uint8_t reg, uint8_t *val) {
  uint8_t const step = i2c_start_write(reg);
  if (step) return i2c_fail(step);
  I2C_GenerateSTOP(I2C2, ENABLE);
  if (!wait_idle()) return i2c_fail(STEP_IDLE_R);   // that STOP is out
  I2C_GenerateSTART(I2C2, ENABLE);
  if (!wait_star1(I2C_STAR1_SB)) return i2c_fail(STEP_START_R);
  I2C_Send7bitAddress(I2C2, CODEC_ADDR, I2C_Direction_Receiver);
  if (!wait_star1(I2C_STAR1_ADDR)) return i2c_fail(STEP_ADDR_R);

  // Single byte, ACK off: STOP right after ADDR is cleared, before the byte
  // (90 us) is in. No interrupt handler may run in between, or the peripheral
  // takes a second byte and the bus hangs.
  uint32_t const irq = board_irq_mask();
  (void) I2C2->STAR1;
  (void) I2C2->STAR2;   // clears ADDR: the byte is clocked in
  I2C_GenerateSTOP(I2C2, ENABLE);
  board_irq_restore(irq);
  if (!wait_star1(I2C_STAR1_RXNE)) return i2c_fail(STEP_DATA);
  *val = I2C_ReceiveData(I2C2);
  // The STOP is still going out here: CTLR1 stays untouched (rule 1).
  return true;
}

static uint8_t mode_for_rate(uint32_t rate) {
  switch (rate) {
    case 48000: return MODE_1X | MODE_DIV2;
    case 96000: return MODE_2X | MODE_DIV2;
    default: return MODE_4X | MODE_DIV2;   // 192000
  }
}

codec_state_t codec_prepare(uint32_t rate) {
  static bool i2c_ready;
  if (!i2c_ready) {
    i2c_init();
    i2c_ready = true;
  }

  // Reset with MCLK (Y1, free running) and the supplies stable, then enter
  // control-port mode by setting PDN within 1045 LRCK periods of releasing RST.
  board_codec_reset(true);
  board_delay_ms(2);
  board_codec_reset(false);
  board_delay_us(500);

  if (!codec_write(CS4270_PWRCTL, PWR_PDN)) {
    // Retry once after an I2C bus reset.
    i2c_ready = false;
    i2c_init();
    i2c_ready = true;
    if (!codec_write(CS4270_PWRCTL, PWR_PDN)) {
      board_codec_reset(true);
      return state = CODEC_NO_ACK;
    }
  }

  if (!codec_read(CS4270_CHIPID, &chip_id) || (chip_id & 0xF0) != 0xC0) {
    board_codec_reset(true);
    return state = CODEC_BAD_ID;
  }

  bool ok = codec_write(CS4270_MODE, mode_for_rate(rate)) &&
            // ADC high-pass frozen from the start: its offset stays at zero, so
            // DC passes and the input offset is calibrated in audio.c instead
            // (a codec reset would lose a frozen HPF value).
            codec_write(CS4270_FORMAT, FMT_FRZ_A | FMT_FRZ_B | FMT_DAC_I2S | FMT_ADC_I2S) &&
            // The input drivers invert (U6A/B): ADC_INV restores the polarity.
            // Soft ramp / zero cross off: no volume changes are used.
            codec_write(CS4270_TRANS, TRANS_INV_ADC_A | TRANS_INV_ADC_B) &&
            // Auto-mute off: a DC-coupled output must hold a static code.
            codec_write(CS4270_MUTE, 0x00) &&
            codec_write(CS4270_VOLA, 0x00) &&
            codec_write(CS4270_VOLB, 0x00);
  if (!ok) {
    board_codec_reset(true);
    return state = CODEC_NO_ACK;
  }
  return state = CODEC_READY;
}

bool codec_run(void) {
  if (state == CODEC_READY && codec_write(CS4270_PWRCTL, 0x00)) {
    state = CODEC_RUNNING;
    return true;
  }
  board_codec_reset(true);
  state = CODEC_OFF;
  return false;
}

void codec_stop(void) {
  if (state == CODEC_RUNNING || state == CODEC_READY) codec_write(CS4270_PWRCTL, PWR_PDN);
  board_codec_reset(true);
  state = CODEC_OFF;
}
