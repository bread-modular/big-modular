#include <Arduino.h>
#include <EEPROM.h>
#include <avr/io.h>
#include "SimpleMIDI.h"

// MCC firmware for the 32bit tessera app (modules/32bit/firmware/tessera), MIDI channel 1:
//
//   Knob 1 + CV 1 -> CC 20  RATE
//   Knob 2 + CV 2 -> CC 21  SIZE
//   Knob 3 + CV 3 -> CC 22  TEXTURE
//   Knob 4 + CV 4 -> CC 23  CUTOFF (0 = open, as on CPX4)
//   BANK button: tap  -> CC 24  RESONANCE Off / Peak / Sing (0 / 64 / 127, as on CPX4)
//                hold -> CC 25  LOCK on / off (127 / 0): the grains keep the last 4 bars
//
// LEDs A / B / C: the lit one is the resonance step. Locked: that one bright, the others dim.
// The resonance step survives a power cycle; LOCK starts off. Everything is sent on a change
// and repeated every second. Incoming MIDI (clock included) passes through to MIDI OUT.

#ifndef MIDI_RX_INVERT
#error "MIDI_RX_INVERT must be set: build with ../compile.sh p|d tessera"
#endif

#define AI_PIN PIN_PA4      // knobs 1-4 on PA4-PA7

// Big Modular MCC: CV 1-4 in (-5.5..+5.5 V -> 0..1023, 0 V ~ 509), added to the knobs.
const uint8_t CV_PINS[4] = {PIN_PB0, PIN_PB1, PIN_PA2, PIN_PA3};
constexpr int16_t CV_IN_ZERO = 509;
constexpr int16_t CV_IN_DEADBAND = 3;

#define BUTTON_PIN PIN_PC0
#define LED_PORT_MASK (PIN1_bm | PIN2_bm | PIN3_bm)

#define CC_KNOBS 20
#define CC_RESONANCE 24
#define CC_LOCK 25
const uint8_t STEP_CC[3] = {0, 64, 127};

#define DEBOUNCE_MS 20
#define HOLD_MS 450

// Software PWM on PC1-PC3: TCB0 at 50 kHz, 250 steps = 200 Hz (these LEDs are very bright).
#define PWM_STEPS 250
#define DUTY_NORMAL 3
#define DUTY_LOCK_ON 12
#define DUTY_LOCK_REST 1
constexpr uint16_t LED_TCB_COMPARE = (F_CPU / 2) / 50000 - 1;
volatile uint8_t ledDuty[3] = {0, 0, 0};

SimpleMIDI midi;
static uint8_t ccVal[4];
static uint8_t step = 0;
static bool locked = false;

static uint8_t readCc(uint8_t n) {
  int16_t offset = (int16_t)analogRead(CV_PINS[n]) - CV_IN_ZERO;
  if (offset >= -CV_IN_DEADBAND && offset <= CV_IN_DEADBAND) offset = 0;
  int16_t v = (int16_t)analogRead(AI_PIN + n) + offset;
  return (uint8_t)(constrain(v, 0, 1023) / 8);
}

void noteOnCallback(uint8_t channel, uint8_t note, uint8_t velocity) {
  midi.sendNoteOn(channel, note, velocity);
}
void noteOffCallback(uint8_t channel, uint8_t note, uint8_t velocity) {
  midi.sendNoteOff(channel, note, velocity);
}
void controlChangeCallback(uint8_t channel, uint8_t controller, uint8_t value) {
  midi.sendControlChange(channel, controller, value);
}
void realtimeCallback(uint8_t realtimeType) {
  midi.sendRealtime(realtimeType);
}

ISR(TCB0_INT_vect) {
  static uint8_t pwm = 0;
  if (++pwm >= PWM_STEPS) pwm = 0;
  uint8_t on = 0;
  if (pwm < ledDuty[0]) on |= PIN1_bm;
  if (pwm < ledDuty[1]) on |= PIN2_bm;
  if (pwm < ledDuty[2]) on |= PIN3_bm;
  PORTC.OUTSET = on;
  PORTC.OUTCLR = LED_PORT_MASK & ~on;
  TCB0.INTFLAGS = TCB_CAPT_bm;
}

static void showState() {
  for (uint8_t i = 0; i < 3; i++) {
    ledDuty[i] = i == step ? (locked ? DUTY_LOCK_ON : DUTY_NORMAL) : (locked ? DUTY_LOCK_REST : 0);
  }
}

static void sendState() {
  midi.sendControlChange(1, CC_RESONANCE, STEP_CC[step]);
  midi.sendControlChange(1, CC_LOCK, locked ? 127 : 0);
}

// Tap = on release, hold = as soon as HOLD_MS have passed.
static void pollButton(unsigned long now) {
  static bool raw = false, down = false, held = false;
  static unsigned long edgeMs = 0, downMs = 0;
  const bool pressed = digitalRead(BUTTON_PIN) == LOW;
  if (pressed != raw) {
    raw = pressed;
    edgeMs = now;
  }
  if (raw != down && now - edgeMs >= DEBOUNCE_MS) {
    down = raw;
    if (down) {
      downMs = now;
      held = false;
    } else if (!held) {
      step = (step + 1) % 3;
      EEPROM.update(0, step);
      showState();
      sendState();
    }
  }
  if (down && !held && now - downMs >= HOLD_MS) {
    held = true;
    locked = !locked;
    showState();
    sendState();
  }
}

void setup() {
  PORTC.OUTCLR = LED_PORT_MASK;
  PORTC.DIRSET = LED_PORT_MASK;
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  for (uint8_t i = 0; i < 4; i++) {
    pinMode(AI_PIN + i, INPUT);
    pinMode(CV_PINS[i], INPUT);
  }
  analogReference(VDD);

  step = EEPROM.read(0);
  if (step > 2) step = 0;      // blank EEPROM
  showState();
  TCB0.CTRLA = TCB_CLKSEL_CLKDIV2_gc;  // 10 MHz
  TCB0.CTRLB = TCB_CNTMODE_INT_gc;
  TCB0.CCMP = LED_TCB_COMPARE;
  TCB0.INTCTRL = TCB_CAPT_bm;
  TCB0.CTRLA |= TCB_ENABLE_bm;

  midi.begin();
#if MIDI_RX_INVERT
  // JP1 = P: the NPN input stage inverts the MIDI data, so invert PB3 (RX) before the USART.
  PORTB.PIN3CTRL |= PORT_INVEN_bm;
#endif
  midi.setNoteOnCallback(noteOnCallback);
  midi.setNoteOffCallback(noteOffCallback);
  midi.setControlChangeCallback(controlChangeCallback);
  midi.setRealtimeCallback(realtimeCallback);
}

void loop() {
  static unsigned long lastCheck = 0, lastAll = 0;
  midi.update();
  const unsigned long now = millis();
  pollButton(now);

  const bool all = now - lastAll >= 1000;
  if (!all && now - lastCheck < 10) return;
  lastCheck = now;
  if (all) lastAll = now;
  for (uint8_t i = 0; i < 4; i++) {
    const uint8_t v = readCc(i);
    if (all || v != ccVal[i]) {
      ccVal[i] = v;
      midi.sendControlChange(1, CC_KNOBS + i, v);
    }
  }
  if (all) sendState();
}
