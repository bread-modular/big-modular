#include "midi.h"

#include <string.h>

#include "board.h"
#include "console.h"
#include "device/usbd_pvt.h"   // usbd_edpt_busy()
#include "knobs.h"
#include "midi_stream.h"
#include "tusb.h"
#include "usb_descriptors.h"

// The host counts as not reading the MIDI IN endpoint when one transfer has
// waited this long (Linux only polls it while a program has a port open). Jack
// messages are then dropped instead of queued, so a program opening the port
// later does not get a burst of old notes.
#define HOST_IDLE_MS 100u
// While nothing else goes out, a zero-length transfer is queued on the MIDI IN
// endpoint this long after the last one was taken: it carries no MIDI (the
// host's driver gets 0 bytes), but it waits while no program reads the port
// and is taken as soon as one opens it. That change (not reading -> reading)
// sends every knob's CC, so a DAW opening the port learns where the knobs are.
#define PROBE_MS 20u

// Jack bytes, USART1 RX interrupt -> main loop (single producer / consumer)
#define RING_SIZE 256u   // power of two: 82 ms of back-to-back MIDI
static volatile uint8_t ring[RING_SIZE];
static volatile uint32_t ring_wr, ring_rd;
static volatile uint32_t rx_bytes, rx_overruns, rx_framing, rx_ring_full;
static volatile uint8_t last[16];
static volatile uint32_t last_pos;

// Counters (main loop)
static uint32_t jack_packets, jack_dropped, jack_unread, host_packets, host_dumps, host_opens, probes;
// MIDI IN endpoint: had a transfer waiting when last looked at; last time a
// waiting transfer was seen taken (since the mount: ep_taken)
static bool ep_was_busy, ep_taken, host_was_reading;
static uint32_t ep_taken_ms;
static midi_sysex_t host_sysex;

static midi_stream_t jack_stream;   // parser state (main loop)

// USART1: 8N1 at 31250 baud, RX only. Priority 0x00 (as USBHS): the 1-byte
// receive register has to be read within 320 us, and the audio worker (0x40)
// runs longer than that; the handler only stores the byte.
__attribute__((interrupt)) void USART1_IRQHandler(void) {
  uint16_t const s = USART1->STATR;
  if (s & USART_STATR_ORE) rx_overruns++;
  if (s & USART_STATR_FE) rx_framing++;
  if (s & (USART_STATR_RXNE | USART_STATR_ORE | USART_STATR_FE | USART_STATR_NE)) {
    uint8_t const b = (uint8_t) USART1->DATAR;   // reading STATR then DATAR clears the flags
    if ((s & USART_STATR_RXNE) && !(s & USART_STATR_FE)) {
      rx_bytes++;
      last[last_pos++ & 15u] = b;
      if (ring_wr - ring_rd < RING_SIZE) {
        ring[ring_wr & (RING_SIZE - 1u)] = b;
        ring_wr++;
      } else {
        rx_ring_full++;
      }
    }
  }
}

void midi_init(void) {
  RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);
  // PA10 is a floating input (board.c); USART1 is not remapped.
  USART1->CTLR1 = 0;
  USART1->BRR = (uint16_t) ((board_pclk2_hz() + 15625u) / 31250u);
  USART1->CTLR2 = 0;
  USART1->CTLR3 = 0;
  USART1->CTLR1 = USART_CTLR1_UE | USART_CTLR1_RE | USART_CTLR1_RXNEIE;
  NVIC_SetPriority(USART1_IRQn, 0x00);
  NVIC_EnableIRQ(USART1_IRQn);
}

static bool ep_busy(void) {
  return usbd_edpt_busy(0, EPNUM_MIDI_IN);
}

// Called before every use of the endpoint state: a transfer seen waiting and
// then gone was taken by the host. (Transfers chained in the USB callback are
// not seen one by one; the endpoint is free again once the FIFO is empty.)
static void ep_poll(void) {
  if (!tud_mounted()) {
    ep_was_busy = ep_taken = false;
    return;
  }
  bool const busy = ep_busy();
  if (ep_was_busy && !busy) {
    ep_taken = true;
    ep_taken_ms = board_millis();
  }
  ep_was_busy = busy;
}

bool midi_host_reading(void) {
  return tud_mounted() && ep_taken && board_millis() - ep_taken_ms < HOST_IDLE_MS;
}

static void send_jack(uint8_t cin, uint8_t b0, uint8_t b1, uint8_t b2) {
  uint8_t const p[4] = {(uint8_t) ((MIDI_CABLE_JACK << 4) | cin), b0, b1, b2};
  if (!midi_host_reading()) {
    jack_unread++;
  } else if (tud_midi_n_packet_write(0, p)) {
    jack_packets++;
  } else {
    jack_dropped++;
  }
}

bool midi_knobs_ready(void) {
  ep_poll();
  return tud_mounted() && !ep_busy();
}

uint32_t midi_knobs_write(const uint8_t packets[][4], uint32_t n) {
  if (!midi_knobs_ready() || n == 0) return 0;
  return tud_midi_n_packet_write_n(0, &packets[0][0], n);
}

// The zero-length probe (PROBE_MS), when the endpoint has nothing waiting.
static void probe(void) {
  static uint8_t none[4] __attribute__((aligned(4)));   // DMA address only, 0 bytes sent
  if (!tud_mounted() || ep_busy()) return;
  if (ep_taken && board_millis() - ep_taken_ms < PROBE_MS) return;
  if (!usbd_edpt_claim(0, EPNUM_MIDI_IN)) return;
  if (usbd_edpt_xfer(0, EPNUM_MIDI_IN, none, 0, false)) {
    probes++;
    ep_was_busy = true;
  } else {
    usbd_edpt_release(0, EPNUM_MIDI_IN);
  }
}

void midi_task(void) {
  ep_poll();
  // A program opened the port: every knob's CC (knobs.c sends it once the
  // endpoint is free).
  bool const reading = midi_host_reading();
  if (reading && !host_was_reading) {
    host_opens++;
    knobs_request_dump();
  }
  host_was_reading = reading;
  while (ring_rd != ring_wr) {
    midi_stream_byte(&jack_stream, ring[ring_rd & (RING_SIZE - 1u)], send_jack);
    ring_rd++;
  }
  // From the host: only the knob dump request (MIDI_SYSEX_KNOB_DUMP on the
  // Knobs port) is used, the rest is counted and dropped.
  static const uint8_t dump_req[] = MIDI_SYSEX_KNOB_DUMP;
  uint8_t p[4];
  while (tud_midi_n_packet_read(0, p)) {
    host_packets++;
    if ((p[0] >> 4) != MIDI_CABLE_KNOBS) continue;
    uint32_t const n = midi_sysex_packet(&host_sysex, p);
    if (n == sizeof(dump_req) && !memcmp(host_sysex.buf, dump_req, n)) {
      host_dumps++;
      knobs_request_dump();
    }
  }
  probe();
}

void midi_print_status(void) {
  console_printf("MIDI:  jack %lu bytes (USART overruns %lu, framing errors %lu, ring full %lu) -> %lu USB packets"
                 " (%lu dropped: FIFO full; %lu while the host was not reading)\r\n",
                 (unsigned long) rx_bytes, (unsigned long) rx_overruns, (unsigned long) rx_framing,
                 (unsigned long) rx_ring_full, (unsigned long) jack_packets, (unsigned long) jack_dropped,
                 (unsigned long) jack_unread);
  console_printf("       host reading the MIDI IN endpoint: %s (port opened %lu times: every knob sent; %lu empty probes);"
                 " from the host %lu packets, knob dump requests %lu\r\n",
                 midi_host_reading() ? "yes" : "no", (unsigned long) host_opens, (unsigned long) probes,
                 (unsigned long) host_packets, (unsigned long) host_dumps);
}

void midi_print_last(void) {
  uint32_t const pos = last_pos;
  uint32_t const n = pos < 16 ? pos : 16;
  console_printf("MIDI IN last %lu bytes:", (unsigned long) n);
  for (uint32_t i = 0; i < n; i++) console_printf(" %02X", last[(pos - n + i) & 15u]);
  console_printf("\r\n");
}
