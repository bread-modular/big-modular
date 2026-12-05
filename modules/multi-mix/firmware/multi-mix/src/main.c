// MULTI-MIX firmware ("Bread Modular Multi-Mix"): CH32V307 USB 2.0 High-Speed
// device for the PCM3168A carrier (TDM, 48 kHz): the mixer (SEND A / SEND B /
// OUT from IN 1-4 and the returns, 15 knobs through the mux); UAC2 6 in (IN 1-4,
// RTN A/B) / 4 out (USB 1/2 jacks, RTN A/B feeds), 24-bit; USB-MIDI (knobs as
// CCs, MIDI IN jack); CDC console. The codec is the clock master; the host follows it through the
// explicit feedback endpoint. The DFU bootloader (../bootloader) takes updates
// over the same USB-C without the BOOT / RESET buttons. modules/usb-audio-max
// 1.1.0's USB / TDM / codec code with the MULTI-MIX MCU board's pins.
#include "audio.h"
#include "board.h"
#include "console.h"
#include "knobs.h"
#include "midi.h"
#include "settings.h"
#include "tusb.h"

int main(void) {
  board_init();
  settings_init();   // before USB: the product name is a setting
  audio_init();
  knobs_init();
  midi_init();

  tusb_rhport_init_t const dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_HIGH};
  tusb_init(0, &dev_init);

  // Self-powered: hold the D+ pull-up off while no host drives VBUS (PC11),
  // debounced: a single low read used to drop the link (the host saw an unplug).
  bool vbus = board_vbus_task();
  if (!vbus) tud_disconnect();

  while (1) {
    tud_task();
    audio_task();
    knobs_task();
    midi_task();
    console_task();
    board_boot_task(tud_mounted());

    bool const now = board_vbus_task();
    if (now != vbus) {
      vbus = now;
      if (vbus) {
        tud_connect();
      } else {
        tud_disconnect();
      }
    }
  }
}
