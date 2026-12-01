#ifndef USB_DESCRIPTORS_H_
#define USB_DESCRIPTORS_H_

enum {
  ITF_NUM_AUDIO_CONTROL = 0,
  ITF_NUM_AUDIO_STREAMING_OUT,   // host -> USB 1 / USB 2 jacks, RTN A / RTN B feeds
  ITF_NUM_AUDIO_STREAMING_IN,    // IN 1-4, RTN A / RTN B -> host
  ITF_NUM_MIDI,                  // USB-MIDI: audio control + MIDI streaming interface
  ITF_NUM_MIDI_STREAMING,
  ITF_NUM_CDC,
  ITF_NUM_CDC_DATA,
  ITF_NUM_TOTAL
};

// UAC2 entity IDs
#define UAC2_ENTITY_CLOCK          0x04
#define UAC2_ENTITY_OUT_USB_IT     0x01   // USB streaming -> codec DAC
#define UAC2_ENTITY_OUT_LINE_OT    0x03
#define UAC2_ENTITY_IN_LINE_IT     0x11   // codec ADC -> USB streaming
#define UAC2_ENTITY_IN_USB_OT      0x13

// Endpoints
#define EPNUM_AUDIO_OUT   0x01
#define EPNUM_AUDIO_IN    0x81
#define EPNUM_AUDIO_FB    0x82
#define EPNUM_CDC_NOTIF   0x83
#define EPNUM_CDC_OUT     0x04
#define EPNUM_CDC_IN      0x84
#define EPNUM_MIDI_OUT    0x05
#define EPNUM_MIDI_IN     0x85

// USB-MIDI cables (virtual ports), 0-based as in the event packets
#define MIDI_CABLE_KNOBS  0   // the mixer's knobs as CCs
#define MIDI_CABLE_JACK   1   // the MIDI IN jack, forwarded as received

#endif
