"""Clock Center main board S6: circuit table, drawing and sourcing (imported by tools/build_schematic.py).

Circuit intent, values and the reasons behind them: docs/spec.md. In short:

- Power (S1.2): the replaceable USB board (tools/circuit_usb.py: USB-C power only, 5.1k Rd, 0.75 A PTC,
  SMAJ5.0A) brings +5V in on J6 (Preci-Dip 1x5) -> 22u + 100u. +5V feeds the four 74HCT125 MIDI buffers,
  the 16 MIDI current loops, the H11L1 and U1 AMS1117-3.3 -> +3V3 (RP2350B, flash, panel, LCD). The PC
  port never powers the board: a PC reboot or unplug cannot reset it.
- PC (S1.2): the USB board's second USB-C (5.1k Rd, USBLC6-2SC6 at the connector) comes in on J7 (Preci-Dip
  1x5) -> 27R -> RP2350B USB (class-compliant USB-MIDI). Its VBUS only feeds a 22k / 33k sense divider
  (PC_VBUS_DET) here.
- MCU: RP2350B (QFN-80, 48 GPIO) on the RP2350 minimal design (as modules/16bit): internal core
  regulator with L1 3.3u, 12 MHz crystal, W25Q128JVSIQ QSPI flash, RUN (reset) and BOOTSEL buttons,
  SWD + debug UART header J3.
- MIDI OUT 1..16 (S2, user 2026-11-29: no per-port control needed, "the RP2350 does the clocking once"): one
  stream on GPIO12 (S6; one PIO state machine, or UART0 TX on the same pin) -> R27 220R -> MIDI_TX, which feeds all 16
  gate inputs of 4 x 74HCT125 at 5 V (4 ports per chip): a hardware fan-out, every port its own buffered driver.
  All OE pins on MIDI_OE_N (GPIO13, 4.7k pull-up): every output is high-Z (= idle line, no current) from power-up
  until the firmware drives the line idle-high and enables them, and again on any reset.
- S3 (user 2026-11-29: "for DIN sockets we don't need PCB", wires soldered to the socket lugs, a 6-pin (2x3) IDC per
  socket): the 17 HOOYA DIN-512H panel-mount sockets are wired, no wall / IN boards. Each socket has its own 6-way
  ribbon harness to its own shrouded 2x3 IDC header here: J10 MIDI IN, J11..J26 OUT 1..16. The MIDI 1.0 5 V current
  loop is on this board again: per port 220R from +5V to header pin 1 (DIN 4, source) and 220R from the gate to
  header pin 3 (DIN 5); pins 2 / 4 = GND (DIN 2 shield and the shell tab), pins 5 / 6 not connected. Every harness
  is the same (wire 1 DIN 4, 2 DIN 2, 3 DIN 5, 4 shell tab, 5 / 6 cut back), so any socket fits any header.
- MIDI IN: J10 2x3 (pin 1 = DIN 4, pin 3 = DIN 5; pins 2 / 4 / 5 / 6 not connected, so DIN 2 and the shell stay open
  as the MIDI spec asks) -> 220R -> H11L1 LED, 1N4148W reverse clamp; open-collector output with 1k to +3V3 -> GPIO45
  (UART0 RX).
- Panel: J4 2x5 IDC (LCD: SPI0 with 33R source terminations, backlight switched by Q1 AO3401A with R28 1k pull-down,
  C45 10u LCD supply bulk) and J5 2x8 IDC (6 buttons: 1k series, 10k pull-up, 10n; 3 spares: 1k + 10k).
- S3.1 (user 2026-11-29): every hand-soldered connector (J3..J7, J10..J26) is DNP for JLCPCB; the user fits them.
- S4 FINAL (user 2026-11-29: "finalize the schematics"): pin-by-pin review (RP2350B pins checked by name against the
  KiCad symbol, 74HCT125 / H11L1 / AMS1117 / AO3401A / W25Q128 / crystal pin-outs against their data sheets), the two
  Extended-part consolidations of O5 (R9 / R10 27R 0402 C25100 -> 0603 C25190 Preferred Extended; SW1 / SW2
  K2-1808SN C92589 -> XUNPU TS-1088-AR02016 C720477 Basic), and MPN / Manufacturer / Alt fields on every hand-fitted
  connector (docs/buy-list.md). Nets unchanged.
- S5 (user 2026-11-29: "NO LEDs needed. Panel is enough"): the three panel LEDs and their 470R (R48..R50) are gone;
  J5 pins 9..11 are not connected (no-connect flags on both ends of the ribbon). Nothing else changed.
- S6 (user 2026-12-02: "review the schematics and update as needed, then do the routing; see if you can do a 2 layer
  board"): review for the 2-layer board. No part added or removed. (1) The GPIO map is re-assigned so every signal
  leaves the QFN-80 on the side that faces its connector and the fan-out needs no crossing on F (panel on the right
  side GPIO28..42, V5_SENSE on ADC6 (GPIO46), MIDI_RX on GPIO45 = UART0 RX, MIDI stream on GPIO12 = PIO lane or UART0 TX,
  MIDI_OE_N GPIO13, PC_VBUS_DET GPIO4, debug UART1 on GPIO20 / 21). (2) R27 33R 0402 ->
  220R 0603 (the BOM row of the loop resistors): a ~20 ns edge on the long MIDI_TX trace round the 2-layer board
  instead of a ~2 ns one (bits are 32 us). (3) Each 74HCT125 gate drives the port that its pin faces (OUT 4k+1 gate 3,
  4k+2 gate 4, 4k+3 gate 1, 4k+4 gate 2). (4) J3 pin order GND, SWDIO, SWCLK, DBG_RX, DBG_TX (the order the lines
  arrive in). (5) C20 (VREG_VIN) 4.7u 0402 -> 0603 C19666 (Basic): it bridges the VREG_AVDD track from the +3V3 feed
  at pins 59 / 60 to VREG_PGND, the only spot on one layer that keeps the regulator input loop short. Docs:
  docs/spec.md sections 4.3, 4.4, 5.
"""

RAIL_SYMBOL = {'GND': 'GND', '+1V1': '+1V1', '+3V3': '+3V3', '+5V': '+5V'}
MIRROR_X = {'Q1', 'J3'}
NOT_ASSEMBLED = {f'H{i}' for i in range(1, 9)}  # mounting holes: no BOM / placement line (as their footprint)
# S3.1 (user 2026-11-29: "I will hand solder them with my sourcing. Keep them as DNP. Also do the same for Preci-Dip"):
# every hand-soldered connector is DNP (native KiCad DNP, out of the position files), so the JLCPCB order carries only
# the SMD parts: the 17 2x3 socket headers, the two Preci-Dip sockets, and the LCD / panel IDC headers and the debug
# header, which were hand-soldered already.
HAND_FITTED = {'J3', 'J4', 'J5', 'J6', 'J7'} | {f'J{n}' for n in range(10, 27)}

MCU = (292.1, 205.74)
OUT_X = (431.8, 520.7)       # MIDI OUT cell columns (ports 1-8, 9-16): gate, 220R pair, 2x3 header
OUT_Y0, OUT_PITCH = 63.5, 30.48
WALL_OF = ('rear', 'left', 'front', 'right')   # OUT 1-4 / 5-8 / 9-12 / 13-16

# RP2350B GPIO number -> package pin (QFN-80, KiCad 10 MCU_RaspberryPi:RP2350B)
GPIO_PIN = {0: '77', 1: '78', 2: '79', 3: '80', 4: '1', 5: '2', 6: '3', 7: '4', 8: '6', 9: '7', 10: '8',
            11: '9', 12: '11', 13: '12', 14: '13', 15: '14', 16: '16', 17: '17', 18: '18', 19: '19',
            20: '20', 21: '21', 22: '22', 23: '23', 24: '25', 25: '26', 26: '27', 27: '28', 28: '36',
            29: '37', 30: '38', 31: '39', 32: '40', 33: '42', 34: '43', 35: '44', 36: '45', 37: '46',
            38: '47', 39: '48', 40: '49', 41: '52', 42: '53', 43: '54', 44: '55', 45: '56', 46: '57',
            47: '58'}

# GPIO map (docs/spec.md section 5). None = not connected (no-connect flag).
# S6: re-assigned for the 2-layer board, by package side (pin numbers in brackets), so the fan-out is planar on F:
#   left side (1, 11, 12, 20) + pin 21   PC_VBUS_DET (north, then east to J7), the MIDI stream and its enable (north to
#                                        the buffers), debug UART1 (north-west to J3)
#   right side, upper (52..57)           V5_SENSE, MIDI_RX (north-east to the regulator / opto), LCD RST, CS
#   right side, lower + corner (36..49)  LCD DC, SPI0, backlight (all LCD lines north of J5 to J4, in the order of
#                                        the J4 pins), the six buttons and the three spares (south of J5, in the
#                                        order of the J5 pins)
GPIO = {**{n: None for n in range(0, 48)},
        4: 'PC_VBUS_DET',                                       # PC USB attached (22k / 33k divider)
        12: 'MIDI_TX_M',                                        # the one MIDI stream: PIO lane, or UART0 TX
        13: 'MIDI_OE_N',                                        # 74HCT125 enables (low = outputs on)
        20: 'DBG_TX', 21: 'DBG_RX',                             # UART1 debug console
        28: 'SPARE3_M', 29: 'SPARE2_M', 30: 'SPARE1_M',
        31: 'BTN_SOURCE_M', 32: 'BTN_TAP_M', 33: 'BTN_TEMPO_UP_M', 34: 'BTN_TEMPO_DN_M',
        35: 'BTN_STOP_M', 36: 'BTN_PLAY_M',
        37: 'LCD_BL_N',                                          # PWM10B, low = backlight on
        38: 'LCD_SCK_M', 39: 'LCD_MOSI_M',                      # SPI0 SCK / TX
        40: 'LCD_DC_M', 41: 'LCD_CS_M', 42: 'LCD_RST_M',        # plain outputs
        45: 'MIDI_RX',                                          # UART0 RX
        46: 'V5_SENSE'}                                         # ADC6
assert sorted(GPIO) == list(range(48))

MCU_POWER = {'5': '+3V3', '15': '+3V3', '24': '+3V3', '29': '+3V3', '41': '+3V3', '50': '+3V3',
             '60': '+3V3', '76': '+3V3',                          # IOVDD x 8
             '10': '+1V1', '32': '+1V1', '51': '+1V1',           # DVDD x 3
             '59': '+3V3', '68': '+3V3', '69': '+3V3',           # ADC_AVDD, USB_OTP_VDD, QSPI_IOVDD
             '64': '+3V3', '61': 'VREG_AVDD', '62': 'GND', '63': 'VREG_LX', '65': '+1V1',
             '81': 'GND',
             '30': 'XIN', '31': 'XOUT', '33': 'SWCLK', '34': 'SWDIO', '35': 'RUN',
             '66': 'USB_DM', '67': 'USB_DP',
             '70': 'QSPI_SD3', '71': 'QSPI_SCLK', '72': 'QSPI_SD0', '73': 'QSPI_SD2', '74': 'QSPI_SD1',
             '75': 'QSPI_SS'}

# 74HCT125 gate unit -> (OE, A, Y) pins
GATE = {1: ('1', '2', '3'), 2: ('4', '5', '6'), 3: ('10', '9', '8'), 4: ('13', '12', '11')}
# S6: gate of port n. Each chip sits between its second and third port (seen from inside the box the port numbers
# rise to the left); pins 1..7 face the higher two ports and pins 8..14 the lower two, the pin nearer the wall
# drives the nearer port: OUT 4k+1 gate 3, 4k+2 gate 4, 4k+3 gate 1, 4k+4 gate 2.
GATE_OF = {0: 3, 1: 4, 2: 1, 3: 2}

# Panel inputs on J5: (header net, MCU net) in GPIO order; spares last
BUTTONS = ['PLAY', 'STOP', 'TEMPO_DN', 'TEMPO_UP', 'TAP', 'SOURCE']


def part(ref, sym, value, fp, at, rot, pins, unit=1, **fields):
    return dict(ref=ref, sym=sym, value=value, fp=fp, at=at, rot=rot, pins=pins, unit=unit, fields=fields)


def two(ref, sym, value, fp, at, a, b, rot=90, **fields):
    """Two-pin part: pin 1 = a, pin 2 = b. R/C/L/F: rot 90 = horizontal, pin 1 left; rot 0 = vertical,
    pin 1 on top. Diodes / LEDs: rot 0 = pin 1 (K) left; rot 270 = K on top; rot 90 = K at the bottom."""
    return part(ref, sym, value, fp, at, rot, {'1': a, '2': b}, **fields)


def circuit():
    c = []
    # ---------------------------------------------------------------- power + PC USB from the USB board (S1.2)
    # S1.2 (user 2026-11-29): both USB-C receptacles, their CC resistors, F1 / D1 and the USBLC6 moved to the
    # replaceable USB board (tools/circuit_usb.py), plugged in on two Preci-Dip 1x5 links (J6 power, J7 PC) and
    # held by two M3 x 8 standoffs (H7 / H8). Refs J1, J2, R1, R2, R6, R7, F1, D1, U2, C7, C8 are retired here.
    c.append(part('J6', 'Conn_01x05', 'USB POWER LINK', 'S1x5', (66.04, 73.66), 0,
                  {'1': '+5V', '2': '+5V', '3': 'GND', '4': 'GND', '5': 'GND'},
                  MPN='310-87-105-41-001101', Manufacturer='Preci-Dip',
                  Note='From the USB board J3 (USB-C POWER -> PTC -> TVS -> +5V). Machined 1x5 socket, 4.2 mm, '
                       'gold clips; mates with Preci-Dip 350-10-105-00-006101 pins (7.7 mm stack on M3 x 8 '
                       'standoffs). Hand-soldered'))
    c.append(two('C1', 'C', '22u', 'C0805', (134.62, 69.85), '+5V', 'GND', rot=0, Voltage='25V',
                 Note='+5V input at J6'))
    c.append(two('C2', 'C', '100u', 'C1206', (144.78, 69.85), '+5V', 'GND', rot=0, Voltage='6.3V',
                 Note='+5V reservoir for the 16 MIDI loops switching together'))
    c.append(part('U1', 'AMS1117-3.3', 'AMS1117-3.3', 'SOT223', (172.72, 58.42), 0,
                  {'1': 'GND', '2': '+3V3', '3': '+5V'},
                  Note='+3V3 for the RP2350B, flash, panel and LCD (<= 160 mA, ~0.27 W)'))
    c.append(two('C3', 'C', '10u', 'C0805', (160.02, 72.39), '+5V', 'GND', rot=0, Voltage='25V', Note='U1 input'))
    c.append(two('C4', 'C', '22u', 'C0805', (187.96, 72.39), '+3V3', 'GND', rot=0, Voltage='25V', Note='U1 output'))
    c.append(two('C5', 'C', '100n', 'C0603', (198.12, 72.39), '+3V3', 'GND', rot=0, Voltage='50V', Note='U1 output HF'))
    c.append(two('R3', 'R', '1k', 'R0603', (215.9, 66.04), '+3V3', '_PWR_LED', rot=0, Note='Power LED, ~1.3 mA'))
    c.append(two('D2', 'LED', 'RED', 'LED0603', (215.9, 77.47), 'GND', '_PWR_LED', rot=90,
                 Note='Power LED (+3V3 present), on the main board'))
    c.append(two('R4', 'R', '10k', 'R0603', (233.68, 66.04), '+5V', 'V5_SENSE', rot=0,
                 Note='+5V monitor: 10k / 10k -> 2.5 V at ADC6 (GPIO46); the LCD warns below 4.5 V'))
    c.append(two('R5', 'R', '10k', 'R0603', (233.68, 80.01), 'V5_SENSE', 'GND', rot=0, Note='+5V monitor divider'))
    c.append(two('C6', 'C', '100n', 'C0603', (243.84, 80.01), 'V5_SENSE', 'GND', rot=0, Voltage='50V',
                 Note='ADC input filter'))

    c.append(part('J7', 'Conn_01x05', 'USB PC LINK', 'S1x5', (50.8, 175.26), 180,
                  {'1': 'VBUS_PC', '2': 'GND', '3': 'USB_C_DP', '4': 'USB_C_DM', '5': 'GND'},
                  MPN='310-87-105-41-001101', Manufacturer='Preci-Dip',
                  Note='From the USB board J4 (USB-C PC after its USBLC6): VBUS sense, D+ / D- between grounds. '
                       'Machined 1x5 socket. Hand-soldered'))
    c.append(two('R9', 'R', '27', 'R0603', (134.62, 175.26), 'USB_C_DP', 'USB_DP',
                 Note='RP2350 USB series (27R). S4: 0603 Preferred Extended part (the 0402 one was Extended)'))
    c.append(two('R10', 'R', '27', 'R0603', (134.62, 167.64), 'USB_C_DM', 'USB_DM',
                 Note='RP2350 USB series (27R). S4: 0603 Preferred Extended part'))
    c.append(two('R11', 'R', '22k', 'R0603', (124.46, 205.74), 'VBUS_PC', 'PC_VBUS_DET', rot=0,
                 Note='PC VBUS sense: 5 V -> 3.0 V at GPIO4 (USB attach detect)'))
    c.append(two('R12', 'R', '33k', 'R0603', (124.46, 218.44), 'PC_VBUS_DET', 'GND', rot=0, Note='PC VBUS sense'))

    # ---------------------------------------------------------------- RP2350B core
    pins = dict(MCU_POWER)
    pins.update({GPIO_PIN[n]: net for n, net in GPIO.items()})
    assert len(pins) == 81
    c.append(part('U3', 'RP2350B', 'RP2350B', 'QFN80', MCU, 0, pins,
                  Note='RP2350B (QFN-80, 48 GPIO). Core 1 runs only the clock engine from SRAM; core 0 USB, '
                       'LCD, buttons. 12 MHz crystal, internal core regulator (RP2350 minimal design)'))
    dec = [('C9', '100n'), ('C10', '100n'), ('C11', '100n'), ('C12', '100n'), ('C13', '100n'), ('C14', '100n'),
           ('C15', '100n'), ('C16', '100n'), ('C17', '100n'), ('C18', '100n'), ('C19', '100n'),
           ('C20', '4.7u'), ('C27', '10u')]
    notes = ['IOVDD decoupling (one per IOVDD pin, 8 pins)'] * 8 + \
            ['QSPI_IOVDD decoupling', 'USB_OTP_VDD decoupling', 'ADC_AVDD decoupling',
             'VREG_VIN (core regulator input)', '+3V3 bulk at the MCU']
    for i, ((ref, val), note) in enumerate(zip(dec, notes)):
        # S6: C20 (regulator input) is a 0603 that straddles the VREG_AVDD track between the +3V3 feed and VREG_PGND
        fp = {'C20': 'C0603'}.get(ref, {'100n': 'C0402', '4.7u': 'C0402S', '10u': 'C0805'}[val])
        volt = {'100n': '16V', '4.7u': '16V' if ref == 'C20' else '10V', '10u': '25V'}[val]
        c.append(two(ref, 'C', val, fp, (266.7 + 10.16 * i, 96.52), '+3V3', 'GND', rot=0, Voltage=volt, Note=note))
    c.append(two('R13', 'R', '33', 'R0402', (269.24, 121.92), '+3V3', 'VREG_AVDD',
                 Note='VREG_AVDD filter (RP2350 minimal design)'))
    c.append(two('C21', 'C', '4.7u', 'C0402', (287.02, 125.73), 'VREG_AVDD', 'GND', rot=0, Voltage='10V',
                 Note='VREG_AVDD filter'))
    c.append(two('L1', 'L', '3.3u', 'L2016', (325.12, 121.92), 'VREG_LX', '+1V1',
                 Note='Core regulator inductor (as modules/16bit L1: cjiang FTC201610S3R3MBCA meets the '
                      'reference L/DCR/Isat/shielding; no polarity mark, check the core regulator at bring-up)'))
    for i, (ref, val, fp, note) in enumerate((('C22', '4.7u', 'C0402S', 'Core regulator output'),
                                              ('C23', '4.7u', 'C0402', 'DVDD bulk'),
                                              ('C24', '100n', 'C0402', 'DVDD decoupling'),
                                              ('C25', '100n', 'C0402', 'DVDD decoupling'),
                                              ('C26', '100n', 'C0402', 'DVDD decoupling'))):
        c.append(two(ref, 'C', val, fp, (342.9 + 10.16 * i, 125.73), '+1V1', 'GND', rot=0,
                     Voltage='10V' if val == '4.7u' else '16V', Note=note))
    # 12 MHz crystal (modules/16bit Y1 / R5 / C18 / C20)
    c.append(part('Y1', 'Crystal_GND24', '12MHz', 'XTAL3225', (220.98, 220.98), 0,
                  {'1': 'XIN', '2': 'GND', '3': '_XTAL_R', '4': 'GND'}, MPN='ABM8-272-T3',
                  Note='12 MHz, 10 pF, +/-20 ppm: the tempo reference (20 ppm = 0.0024 BPM at 120 BPM)'))
    c.append(two('R14', 'R', '1k', 'R0402', (241.3, 220.98), '_XTAL_R', 'XOUT', Note='XOUT series (RP2350 reference)'))
    c.append(two('C28', 'C', '15p', 'C0402', (210.82, 224.79), 'XIN', 'GND', rot=0, Voltage='50V', Note='Crystal load'))
    c.append(two('C29', 'C', '15p', 'C0402', (231.14, 224.79), '_XTAL_R', 'GND', rot=0, Voltage='50V',
                 Note='Crystal load'))
    # Flash
    c.append(part('U4', 'W25Q128JVS', 'W25Q128JVS', 'SOIC8W', (238.76, 195.58), 0,
                  {'1': 'QSPI_SS', '2': 'QSPI_SD1', '3': 'QSPI_SD2', '4': 'GND', '5': 'QSPI_SD0',
                   '6': 'QSPI_SCLK', '7': 'QSPI_SD3', '8': '+3V3'},
                  Note='16 MB QSPI program flash (as modules/16bit). Settings sector written only while stopped'))
    c.append(two('C31', 'C', '100n', 'C0402', (205.74, 175.26), '+3V3', 'GND', rot=0, Voltage='16V', Note='U4 decoupling'))
    # RUN (reset) and BOOTSEL (modules/16bit SW3 / SW2), RUN pull-up + filter
    c.append(two('R16', 'R', '1k', 'R0402', (200.66, 157.48), 'GND', '_RST_R', Note='RESET button series'))
    c.append(part('SW1', 'SW_Push', 'RESET', 'TS1088', (215.9, 157.48), 0, {'1': '_RST_R', '2': 'RUN'},
                  Note='RESET (RUN low), on the main board. S4: XUNPU TS-1088 4 x 3 mm, a JLCPCB Basic part'))
    c.append(two('R17', 'R', '1k', 'R0402', (200.66, 144.78), 'QSPI_SS', '_BOOT_R', Note='BOOTSEL series'))
    c.append(part('SW2', 'SW_Push', 'BOOT', 'TS1088', (215.9, 144.78), 0, {'1': '_BOOT_R', '2': 'GND'},
                  Note='BOOTSEL: hold while pressing RESET for the UF2 bootloader on the PC USB-C (S4: TS-1088, Basic)'))
    c.append(two('R15', 'R', '10k', 'R0402', (233.68, 151.13), '+3V3', 'RUN', rot=0,
                 Note='RUN pull-up: a long ribbon or ESD event cannot glitch a reset'))
    c.append(two('C30', 'C', '100n', 'C0402', (243.84, 151.13), 'RUN', 'GND', rot=0, Voltage='16V',
                 Note='RUN filter (1 ms with R15); the RP2350 POR / BOR still own the reset'))
    c.append(part('J3', 'Conn_01x05', 'DEBUG', 'H1x5', (226.06, 248.92), 0,
                  {'1': 'GND', '2': 'SWDIO', '3': 'SWCLK', '4': 'DBG_RX', '5': 'DBG_TX'},
                  MPN='PRPC005SAAN-RC', Manufacturer='Sullins', Alt='LCSC C32713271 (any 1x5 2.54 mm pin header)',
                  Note='SWD + UART1 debug console (Raspberry Pi Debug Probe, flying leads). S6 pin order: GND, SWDIO, '
                       'SWCLK, DBG_RX (GPIO21, into the MCU), DBG_TX (GPIO20, out of the MCU). Hand-soldered, optional'))

    # ---------------------------------------------------------------- MIDI OUT 1..16 (S2: one stream, fan-out)
    c.append(two('R27', 'R', '220', 'R0603', (406.4, 50.8), 'MIDI_TX_M', 'MIDI_TX',
                 Note='The one MIDI stream (GPIO12: PIO lane or UART0 TX) into all 16 buffer inputs. S6: 220R (was '
                      '33R 0402) with the ~90 pF of the 16 inputs and the trace gives a ~20 ns edge: no ringing on '
                      'the long 2-layer trace that visits the four 74HCT125, far inside their input-slope limit'))
    for n in range(1, 17):
        x, y = OUT_X[(n - 1) // 8], OUT_Y0 + OUT_PITCH * ((n - 1) % 8)
        u, g = f'U{11 + (n - 1) // 4}', GATE_OF[(n - 1) % 4]
        oe, a, yo = GATE[g]
        c.append(part(u, '74AHCT125', '74HCT125', 'SOIC14', (x, y), 0,
                      {oe: 'MIDI_OE_N', a: 'MIDI_TX', yo: f'MIDI_OUT{n}'}, unit=g,
                      Note='MIDI OUT buffer at 5 V, four ports per chip (<= 21 mA per chip with four receivers); '
                           'every gate drives its own port, so a shorted cable only loads its own gate'))
    # S3: one 2x3 IDC header per socket (J11..J26 = OUT 1..16) with the port's 220R pair beside it
    for n in range(1, 17):
        x, y = OUT_X[(n - 1) // 8], OUT_Y0 + OUT_PITCH * ((n - 1) % 8)
        wall = WALL_OF[(n - 1) // 4]
        c.append(two(f'R{99 + 2 * n}', 'R', '220', 'R0603', (x + 25.4, y - 7.62), '+5V', f'DIN{n}_4',
                     Note=f'OUT {n}: DIN pin 4 (source) 220R to +5V (MIDI 1.0, 5 V current loop)'))
        c.append(two(f'R{100 + 2 * n}', 'R', '220', 'R0603', (x + 25.4, y), f'MIDI_OUT{n}', f'DIN{n}_5',
                     Note=f'OUT {n}: DIN pin 5 (data) 220R from its 74HCT125 gate; a shorted cable loads its gate '
                          'through 440R'))
        c.append(part(f'J{10 + n}', 'Conn_02x03_Odd_Even', f'OUT {n}', 'IDC2x3', (x + 50.8, y), 0,
                      {'1': f'DIN{n}_4', '2': 'GND', '3': f'DIN{n}_5', '4': 'GND', '5': None, '6': None},
                      MPN='61200621621', Manufacturer='Wurth Elektronik', Alt='LCSC C11214 (BOOMELE 2.54-2*3P box header)',
                      Note=f'MIDI OUT {n} ({wall} wall): shrouded 2x3 IDC box header, 6-way ribbon harness (pin 1 to '
                           'wire 1) to its HOOYA DIN-512H: 1 = DIN 4, 2 = DIN 2 (shield), 3 = DIN 5, 4 = shell tab, '
                           '5 / 6 not connected (wires cut back at the socket). Hand-soldered'))
    for k in range(4):
        u, x = f'U{11 + k}', 431.8 + 25.4 * k
        c.append(part(u, '74AHCT125', '74HCT125', 'SOIC14', (x, 317.5), 0, {'7': 'GND', '14': '+5V'}, unit=5))
        c.append(two(f'C{40 + k}', 'C', '100n', 'C0603', (x + 10.16, 308.61), '+5V', 'GND', rot=0, Voltage='50V',
                     Note=f'{u} decoupling'))
    c.append(two('C44', 'C', '10u', 'C0805', (533.4, 308.61), '+5V', 'GND', rot=0, Voltage='25V',
                 Note='+5V bulk at the MIDI OUT buffers'))
    c.append(two('R18', 'R', '4.7k', 'R0603', (548.64, 308.61), '+3V3', 'MIDI_OE_N', rot=0,
                 Note='Outputs disabled (high-Z = idle line) until the firmware pulls MIDI_OE_N low; '
                      'beats the RP2350 reset pull-down (~3.0 V)'))

    # ---------------------------------------------------------------- MIDI IN (opto)
    c.append(part('J10', 'Conn_02x03_Odd_Even', 'MIDI IN', 'IDC2x3', (50.8, 297.18), 0,
                  {'1': 'MIDI_IN_4', '2': None, '3': 'MIDI_IN_5', '4': None, '5': None, '6': None},
                  MPN='61200621621', Manufacturer='Wurth Elektronik', Alt='LCSC C11214 (BOOMELE 2.54-2*3P box header)',
                  Note='MIDI IN: shrouded 2x3 IDC box header, the same 6-way harness as the outputs to the HOOYA '
                       'DIN-512H on the rear wall. Pin 1 = DIN 4, pin 3 = DIN 5; pins 2 / 4 (DIN 2, shell) and 5 / 6 '
                       'not connected (MIDI spec: no ground link to the sender), so any harness fits and a harness '
                       'swapped with an OUT header harms nothing. Hand-soldered'))
    c.append(two('R19', 'R', '220', 'R0603', (78.74, 284.48), 'MIDI_IN_4', 'OPTO_A', Note='MIDI IN loop 220R'))
    c.append(two('D3', '1N4148W', '1N4148W', 'SOD123', (78.74, 304.8), 'OPTO_A', 'MIDI_IN_5', rot=270,
                 Note='Reverse-polarity clamp across the opto LED'))
    c.append(part('U9', 'H11L1', 'H11L1SM', 'SMDIP6', (121.92, 297.18), 0,
                  {'1': 'OPTO_A', '2': 'MIDI_IN_5', '3': None, '4': 'MIDI_RX', '5': 'GND', '6': '+5V'},
                  Note='Schmitt-trigger opto (MIDI spec isolation), fixed ~1-4 us delay, open-collector output'))
    c.append(two('R20', 'R', '1k', 'R0603', (149.86, 292.1), '+3V3', 'MIDI_RX', rot=0,
                 Note='H11L1 output pull-up to +3V3 (UART0 RX idles high)'))
    c.append(two('C37', 'C', '100n', 'C0603', (160.02, 292.1), '+5V', 'GND', rot=0, Voltage='50V',
                 Note='U9 decoupling'))

    # ---------------------------------------------------------------- front panel: LCD (2x5 IDC)
    c.append(part('J4', 'Conn_02x05_Odd_Even', 'LCD', 'IDC2x5', (50.8, 396.24), 0,
                  {'1': '+3V3', '2': 'GND', '3': 'LCD_SCK', '4': 'GND', '5': 'LCD_MOSI', '6': 'GND',
                   '7': 'LCD_CS', '8': 'LCD_DC', '9': 'LCD_RST', '10': 'LCD_BL'},
                  MPN='61201021621', Manufacturer='Wurth Elektronik', Alt='LCSC C5665 (BOOMELE 2.54-2*5P box header)',
                  Note='Shrouded 2x5 IDC box header to the panel board J1 (straight 10-way ribbon, pin 1 to pin 1). '
                       'SCK and MOSI each run between ground wires. Hand-soldered'))
    for i, sig in enumerate(('SCK', 'MOSI', 'CS', 'DC', 'RST')):
        c.append(two(f'R{21 + i}', 'R', '33', 'R0402', (106.68, 386.08 + 7.62 * i), f'LCD_{sig}_M', f'LCD_{sig}',
                     Note='Source termination into the ribbon (SPI at <= 20 MHz)'))
    c.append(part('Q1', 'AO3401A', 'AO3401A', 'SOT23', (162.56, 398.78), 0,
                  {'1': 'LCD_BL_N', '2': '+3V3', '3': 'LCD_BL'},
                  Note='LCD backlight high-side switch (works with modules that switch BL themselves or not)'))
    c.append(two('R26', 'R', '4.7k', 'R0603', (134.62, 386.08), '+3V3', 'LCD_BL_N', rot=0,
                 Note='Backlight off until the firmware drives GPIO37 low (PWM dims it)'))
    # S3.1 (user's LCD: 1.54" 240 x 240 ST7789 module, BL pin): many of these modules pull BL up and switch the LEDs
    # with their own transistor, so a floating BL would keep the backlight on; R28 pulls it low while Q1 is off
    c.append(two('R28', 'R', '1k', 'R0603', (187.96, 398.78), 'LCD_BL', 'GND', rot=0,
                 Note='LCD_BL pull-down: backlight really off (and PWM-dimmable) also on modules that pull BL up '
                      'internally; 3.3 mA while on'))
    c.append(two('C45', 'C', '10u', 'C0805', (198.12, 398.78), '+3V3', 'GND', rot=0, Voltage='25V',
                 Note='LCD supply bulk at J4 (S3.1: moved here from the panel board, which is a bare PCB now; '
                      'the LCD module has its own decoupling)'))

    # ---------------------------------------------------------------- front panel: controls (2x8 IDC)
    hdr = {'1': '+3V3', '2': 'GND', '3': 'BTN_PLAY', '4': 'BTN_STOP', '5': 'BTN_TEMPO_DN', '6': 'BTN_TEMPO_UP',
           '7': 'BTN_TAP', '8': 'BTN_SOURCE', '9': None, '10': None, '11': None, '12': 'GND',   # S5: 9..11 were the LEDs
           '13': 'SPARE1', '14': 'SPARE2', '15': 'SPARE3', '16': 'GND'}
    c.append(part('J5', 'Conn_02x08_Odd_Even', 'PANEL', 'IDC2x8', (50.8, 464.82), 0, hdr,
                  MPN='61201621621', Manufacturer='Wurth Elektronik', Alt='LCSC C3406 (BOOMELE 2.54-2*8P box header)',
                  Note='Shrouded 2x8 IDC box header to the panel board J2 (straight 16-way ribbon, pin 1 to pin 1). '
                       'Hand-soldered'))
    inputs = [f'BTN_{b}' for b in BUTTONS] + ['SPARE1', 'SPARE2', 'SPARE3']
    for i, net in enumerate(inputs):
        c.append(two(f'R{30 + i}', 'R', '1k', 'R0603', (106.68, 444.5 + 7.62 * i), net, f'{net}_M',
                     Note='Series protection: ESD / mis-wired ribbon current into the GPIO <= 3 mA'))
        c.append(two(f'R{39 + i}', 'R', '10k', 'R0603', (157.48 + 10.16 * i, 449.58), '+3V3', f'{net}_M', rot=0,
                     Note='Pull-up (internal pull-downs off: RP2350 erratum E9 safe)'))
    for i, b in enumerate(BUTTONS):
        c.append(two(f'C{50 + i}', 'C', '10n', 'C0603', (157.48 + 10.16 * i, 500.38), f'BTN_{b}_M', 'GND', rot=0,
                     Voltage='50V', Note='Debounce / ESD: 100 us with the 10k, firmware debounces too'))

    # ---------------------------------------------------------------- mechanics, flags
    for i in range(8):  # S1.2 P2: H1..H6 to the floor bosses, H7 / H8 = the USB board standoffs
        c.append(part(f'H{i + 1}', 'MountingHole', 'M3', 'M3', (762 + 12.7 * (i % 4), 525.78 + 12.7 * (i // 4)), 0, {},
                      Note=('M3 x 8 hex standoff carrying the USB board (docs/geometry.json usb_pcb)' if i >= 6 else
                            'M3 mounting hole to a floor boss of the enclosure (docs/geometry.json)')))
    # PWR_FLAGs sit on pin ends of their nets: J6 pin 5 (GND), J6 pin 1 (+5V), L1 output, R13 output (VREG_AVDD)
    for ref, net, at, rot in (('#FLG01', 'GND', (60.96, 78.74), 180), ('#FLG02', '+5V', (60.96, 68.58), 0),
                              ('#FLG03', '+1V1', (328.93, 121.92), 0), ('#FLG04', 'VREG_AVDD', (273.05, 121.92), 0)):
        c.append(part(ref, 'PWR_FLAG', 'PWR_FLAG', None, at, rot, {'1': net}))
    for p in c:
        p['fields'].update(SOURCING.get((p['sym'], p['value'], p['fp']), {}))
    return c


def drawing():
    W, P, L = [], [], []
    # VREG_AVDD filter (R13 -> C21, flagged), labelled for the MCU pin
    W += [['R13.2', 'C21.1'], ['C21.1', (292.1, 121.92)]]
    L += [('VREG_AVDD', (292.1, 121.92), 'R')]
    # IDC ground pins tied on a bus right of the signal labels
    # IDC +3V3 pins: up and away from the pin-3 labels
    W += [['J4.1', (40.64, 391.16), (40.64, 386.08)], ['J5.1', (40.64, 457.2), (40.64, 452.12)]]
    P += [('+3V3', (40.64, 386.08), 0), ('+3V3', (40.64, 452.12), 0)]
    W += [['J4.2', (78.74, 391.16), (78.74, 403.86)], ['J4.4', (78.74, 393.7)], ['J4.6', (78.74, 396.24)],
          ['J5.2', (78.74, 457.2), (78.74, 477.52)], ['J5.12', (78.74, 469.9)], ['J5.16', (78.74, 474.98)]]
    P += [('GND', (78.74, 403.86), 0), ('GND', (78.74, 477.52), 0)]
    # MIDI OUT cells (S3): gate -> 220R -> J pin 3 (DIN 5); +5V -> 220R -> J pin 1 (DIN 4)
    for n in range(1, 17):
        x, y = OUT_X[(n - 1) // 8], OUT_Y0 + OUT_PITCH * ((n - 1) % 8)
        u, yo = f'U{11 + (n - 1) // 4}', GATE[GATE_OF[(n - 1) % 4]][2]
        src, snk, j = f'R{99 + 2 * n}', f'R{100 + 2 * n}', f'J{10 + n}'
        W += [[f'{u}.{yo}', f'{snk}.1'], [f'{snk}.2', f'{j}.3'],
              [f'{src}.2', (x + 40.64, y - 7.62), (x + 40.64, y - 2.54), f'{j}.1']]
        L += [(f'MIDI_OUT{n}', (x + 8.89, y), 'R'), (f'DIN{n}_5', (x + 30.48, y), 'R'),
              (f'DIN{n}_4', (x + 30.48, y - 7.62), 'R')]
    # J6 (USB board power link): pins 1-2 up to +5V, pins 3-5 down to GND
    W += [['J6.2', (55.88, 71.12), (55.88, 63.5)], ['J6.1', (55.88, 68.58)],
          ['J6.3', (55.88, 73.66), (55.88, 83.82)], ['J6.4', (55.88, 76.2)], ['J6.5', (55.88, 78.74)]]
    P += [('+5V', (55.88, 63.5), 0), ('GND', (55.88, 83.82), 0)]
    # power LED and +5V monitor chains
    W += [['R3.2', 'D2.2'], ['R4.2', 'R5.1'], [(233.68, 73.66), (243.84, 73.66), 'C6.1']]
    L += [('V5_SENSE', (243.84, 73.66), 'R')]
    # PC VBUS sense divider
    W += [['R11.2', 'R12.1'], [(124.46, 212.09), (129.54, 212.09)]]
    L += [('PC_VBUS_DET', (129.54, 212.09), 'R')]
    # crystal
    W += [['Y1.3', 'R14.1'], ['Y1.1', (207.01, 220.98)]]
    L += [('XIN', (207.01, 220.98), 'L')]
    # RESET / BOOT
    W += [['R16.2', 'SW1.1'], ['R17.2', 'SW2.1']]
    return W, P, L


# JLCPCB parts, live-checked 2026-11-28 (research/catalog/lookups.json: free stock >= need, minimum
# purchase 1, no pre-order; the S3 220R pairs reuse C22962, re-checked 2026-11-29). Hand-soldered THT parts (IDC headers, debug header) carry no
# LCSC code.
SOURCING = {
    ('R', '1k', 'R0603'): dict(LCSC='C21190', MPN='0603WAF1001T5E', Manufacturer='UNI-ROYAL'),
    ('R', '10k', 'R0603'): dict(LCSC='C25804', MPN='0603WAF1002T5E', Manufacturer='UNI-ROYAL'),
    ('R', '4.7k', 'R0603'): dict(LCSC='C23162', MPN='0603WAF4701T5E', Manufacturer='UNI-ROYAL'),
    ('R', '220', 'R0603'): dict(LCSC='C22962', MPN='0603WAF2200T5E', Manufacturer='UNI-ROYAL'),
    ('R', '22k', 'R0603'): dict(LCSC='C31850', MPN='0603WAF2202T5E', Manufacturer='UNI-ROYAL'),
    ('R', '33k', 'R0603'): dict(LCSC='C4216', MPN='0603WAF3302T5E', Manufacturer='UNI-ROYAL'),
    ('R', '33', 'R0402'): dict(LCSC='C25105', MPN='0402WGF330JTCE', Manufacturer='UNI-ROYAL'),
    ('R', '27', 'R0603'): dict(LCSC='C25190', MPN='0603WAF270JT5E', Manufacturer='UNI-ROYAL'),   # S4: Preferred Extended
    ('R', '1k', 'R0402'): dict(LCSC='C11702', MPN='0402WGF1001TCE', Manufacturer='UNI-ROYAL'),
    ('R', '10k', 'R0402'): dict(LCSC='C25744', MPN='0402WGF1002TCE', Manufacturer='UNI-ROYAL'),
    ('C', '100n', 'C0402'): dict(LCSC='C1525', MPN='CL05B104KO5NNNC', Manufacturer='Samsung'),
    ('C', '4.7u', 'C0402'): dict(LCSC='C23733', MPN='CL05A475MP5NRNC', Manufacturer='Samsung'),
    ('C', '4.7u', 'C0402S'): dict(LCSC='C23733', MPN='CL05A475MP5NRNC', Manufacturer='Samsung'),
    ('C', '4.7u', 'C0603'): dict(LCSC='C19666', MPN='CL10A475KO8NNNC', Manufacturer='Samsung'),      # S6: C20, Basic
    ('C', '15p', 'C0402'): dict(LCSC='C1548', MPN='0402CG150J500NT', Manufacturer='FH (Guangdong Fenghua)'),
    ('C', '100n', 'C0603'): dict(LCSC='C14663', MPN='CC0603KRX7R9BB104', Manufacturer='YAGEO'),
    ('C', '10n', 'C0603'): dict(LCSC='C57112', MPN='0603B103K500NT', Manufacturer='FH (Guangdong Fenghua)'),
    ('C', '10u', 'C0805'): dict(LCSC='C15850', MPN='CL21A106KAYNNNE', Manufacturer='Samsung'),
    ('C', '22u', 'C0805'): dict(LCSC='C45783', MPN='CL21A226MAQNNNE', Manufacturer='Samsung'),
    ('C', '100u', 'C1206'): dict(LCSC='C15008', MPN='CL31A107MQHNNNE', Manufacturer='Samsung'),
    ('LED', 'RED', 'LED0603'): dict(LCSC='C2286', MPN='KT-0603R', Manufacturer='Hubei KENTO Elec'),
    ('1N4148W', '1N4148W', 'SOD123'): dict(LCSC='C81598', MPN='1N4148W', Manufacturer='ST(Semtech)'),
    ('AMS1117-3.3', 'AMS1117-3.3', 'SOT223'): dict(LCSC='C6186', MPN='AMS1117-3.3', Manufacturer='AMS'),
    ('RP2350B', 'RP2350B', 'QFN80'): dict(LCSC='C42415655', MPN='RP2350B', Manufacturer='Raspberry Pi'),
    ('W25Q128JVS', 'W25Q128JVS', 'SOIC8W'): dict(LCSC='C97521', MPN='W25Q128JVSIQ', Manufacturer='Winbond'),
    ('Crystal_GND24', '12MHz', 'XTAL3225'): dict(LCSC='C20625731', MPN='ABM8-272-T3', Manufacturer='Abracon'),
    ('L', '3.3u', 'L2016'): dict(LCSC='C5832345', MPN='FTC201610S3R3MBCA', Manufacturer='cjiang (Changjiang Micro)'),
    ('SW_Push', 'RESET', 'TS1088'): dict(LCSC='C720477', MPN='TS-1088-AR02016', Manufacturer='XUNPU'),   # S4: Basic
    ('SW_Push', 'BOOT', 'TS1088'): dict(LCSC='C720477', MPN='TS-1088-AR02016', Manufacturer='XUNPU'),
    ('H11L1', 'H11L1SM', 'SMDIP6'): dict(LCSC='C899473', MPN='H11L1SM', Manufacturer='onsemi'),
    ('74AHCT125', '74HCT125', 'SOIC14'): dict(LCSC='C5962', MPN='74HCT125D,653', Manufacturer='Nexperia'),
    ('AO3401A', 'AO3401A', 'SOT23'): dict(LCSC='C15127', MPN='AO3401A', Manufacturer='Alpha & Omega Semicon'),
}

TEXTS = [
    ((20.32, 20.32), 'BIG MODULAR CLOCK CENTER - main board, S6 (USB on its own board, 17 wired DIN-512H panel sockets on 2x3 IDC harnesses). '
                     'RP2350B MIDI clock / transport hub: 16 x DIN MIDI OUT, DIN MIDI IN, USB-MIDI to the PC, USB-C power. '
                     'Spec: docs/spec.md', 2.5),
    ((20.32, 33.02), 'Stability first: core 1 runs only the clock engine (from SRAM, hardware timer); one stream, copied to '
                     'all 16 outputs by hardware buffers (zero skew); outputs carry real-time messages only; the PC port '
                     'never powers the board.', 1.4),
    ((20.32, 40.64), 'DNP (S3.1) = hand-soldered with the user\'s own parts, not assembled by JLCPCB: J3 debug, J4 / J5 panel '
                     'IDC, J6 / J7 Preci-Dip, J10..J26 2x3 socket headers.', 1.27),
    ((20.32, 45.72), 'POWER IN from the USB board (J6): its USB-C (power only) -> PTC -> TVS -> +5V -> U1 AMS1117-3.3 -> +3V3', 1.4),
    ((20.32, 144.78), 'PC USB from the USB board (J7, USBLC6 there): USB-MIDI (class compliant) + UF2 updates. VBUS sensed (GPIO4).', 1.4),
    ((20.32, 271.78), 'MIDI IN (DIN-512H on the rear wall, J10 6-way harness): H11L1 opto -> GPIO45 UART0 RX. Its clock '
                      'and transport can drive the box.', 1.4),
    ((20.32, 368.3), 'FRONT PANEL over two IDC ribbons. J4 = LCD (SPI0, 33R terminations, Q1 backlight switch + R28 pull-down). '
                     'J5 = 6 buttons, 3 spares.', 1.4),
    ((132.08, 431.8), 'Buttons / spares: header -> 1k -> GPIO with 10k pull-up and 10n (buttons). '
                      'GPIO36..31 PLAY STOP TEMPO- TEMPO+ TAP SOURCE, GPIO30..28 SPARE1..3', 1.1),
    ((132.08, 520.7), 'S5: no panel LEDs (the LCD shows the state): J5 pins 9..11 not connected', 1.1),
    ((190.5, 132.08), 'RP2350B minimal design (as modules/16bit):\n12 MHz crystal, internal core regulator (L1),\n'
                      'W25Q128JVSIQ QSPI flash, RESET + BOOTSEL,\nSWD / UART1 debug header J3', 1.1),
    ((403.86, 33.02), 'MIDI OUT 1..16 (S3): one stream on GPIO12 (PIO lane or UART0 TX) -> R27 220R -> all 16 gates of 4 x '
                      '74HCT125 (5 V, 4 ports per chip) -> 220R pair -> J11..J26 2x3 IDC -> 6-way harness -> DIN-512H', 1.4),
    ((403.86, 38.1), 'Harness (all 17 the same): wire 1 DIN 4, wire 2 DIN 2, wire 3 DIN 5, wire 4 shell tab, wires 5 / 6 '
                     'cut back. U11 rear OUT 1-4, U12 left 5-8, U13 front 9-12, U14 right 13-16.', 1.1),
    ((403.86, 345.44), 'MIDI_OE_N (GPIO13, R18 pull-up): outputs high-Z (= idle, no loop current) from power-up and on '
                       'every reset until the firmware enables them.', 1.1),
]

TEXT_LEFT = {'R4', 'R5', 'R11', 'R12'}
TEXT_POS = {'U3': ((0, -66.04), (0, 71.12)), 'U1': ((0, -8.89), (0, -6.35)),
            'U4': ((8.89, -10.16), (0, 15.24)), 'J6': ((-1.27, -8.89), (-1.27, 8.89)), 'J7': ((1.27, -8.89), (1.27, 8.89)),
            'Y1': ((0, -6.35), (0, 6.35)),
            'U9': ((-6.35, -8.89), (8.89, 8.89)), 'J4': ((1.27, -10.16), (1.27, 10.16)),
            'J10': ((1.27, -6.35), (1.27, 6.35)),
            'J5': ((1.27, -12.7), (1.27, 12.7)), 'J3': ((-1.27, -8.89), (-1.27, 8.89)),
            'Q1': ((5.08, -1.27), (5.08, 1.27), 'left'),
            **{f'J{10 + n}': ((1.27, -6.35), (1.27, 6.35)) for n in range(1, 17)}}
MULTI_UNIT = {f'U{11 + k}': {1, 2, 3, 4, 5} for k in range(4)}
