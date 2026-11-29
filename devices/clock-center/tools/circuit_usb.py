"""Clock Center USB board S1.2: circuit table, drawing and sourcing (imported by tools/build_schematic.py).

User 2026-11-29: "make the USBs an external board screwed to the PCB with Preci-Dip 5-pin connectors on both
sides, and two M3 hex spacers and bolts, so a broken USB socket is easy to replace". Both USB-C receptacles and
everything that belongs at the connector moved here from the S1.1 main board, unchanged in value:

- POWER: J1 USB-C (power only, 5.1k Rd on CC) -> F1 0.75 A PTC -> D1 SMAJ5.0A TVS -> +5V (C1 10u) -> J3 1x5
  (pins 1, 2 = +5V; 3, 4, 5 = GND) -> main board J6.
- PC: J2 USB-C (data, 5.1k Rd) -> U1 USBLC6-2SC6 ESD at the connector -> J4 1x5 (1 VBUS_PC, 2 GND, 3 D+, 4 D-,
  5 GND: the pair side by side between grounds) -> main board J7, where the 27R series resistors and the
  VBUS sense divider stay next to the RP2350B. The PC VBUS still powers nothing: it only feeds the USBLC6
  reference here and the sense divider on the main board. Shell to GND through 10n (AC only).

J3 / J4 are Preci-Dip 350-10-105-00-006101 machined-pin headers (3.5 mm insulator, 0.47 mm gold pins) on B, plugged
into Preci-Dip 310-87-105-41-001101 sockets (4.2 mm) on the main board: 7.7 mm mated, held at 8.0 mm by two
M3 x 8 hex standoffs through H1 / H2 (docs/spec.md section 4.1). Hand-soldered; the SMD parts are assembled on F.
S1.3 (user 2026-11-29: "keep the USB as is", Preci-Dip as DNP): J3 / J4 are DNP (the user fits them), nothing else changed.
"""

RAIL_SYMBOL = {'GND': 'GND', '+5V': '+5V'}
MIRROR_X = set()
NOT_ASSEMBLED = {'H1', 'H2'}  # M3 standoff holes: no BOM / placement line (as their footprint)
HAND_FITTED = {'J3', 'J4'}  # S1.3 (user 2026-11-29): Preci-Dip headers DNP, hand-soldered with the user's own parts


def part(ref, sym, value, fp, at, rot, pins, unit=1, **fields):
    return dict(ref=ref, sym=sym, value=value, fp=fp, at=at, rot=rot, pins=pins, unit=unit, fields=fields)


def two(ref, sym, value, fp, at, a, b, rot=90, **fields):
    return part(ref, sym, value, fp, at, rot, {'1': a, '2': b}, **fields)


def circuit():
    c = []
    # ---------------------------------------------------------------- power USB-C (power only)
    c.append(part('J1', 'USB_C_Receptacle_USB2.0_14P', 'USB-C POWER', 'USBC', (40.64, 73.66), 0,
                  {'A1': 'GND', 'A12': 'GND', 'B1': 'GND', 'B12': 'GND',
                   'A4': 'VBUS_PWR', 'A9': 'VBUS_PWR', 'B4': 'VBUS_PWR', 'B9': 'VBUS_PWR',
                   'A5': 'PWR_CC1', 'B5': 'PWR_CC2', 'A6': None, 'B6': None, 'A7': None, 'B7': None,
                   'SH': 'GND'},
                  MPN='TYPE-C-31-M-12', Manufacturer='Korean Hroparts Elec',
                  Note='Power input only (any USB-C 5 V supply, >= 500 mA). D+/D- unused. Shell legs to GND'))
    c.append(two('R1', 'R', '5.1k', 'R0603', (78.74, 69.85), 'PWR_CC1', 'GND', rot=0, Note='Sink Rd: 5 V default'))
    c.append(two('R2', 'R', '5.1k', 'R0603', (88.9, 69.85), 'PWR_CC2', 'GND', rot=0, Note='Sink Rd'))
    c.append(two('F1', 'Polyfuse', 'nSMD075', 'F1206', (109.22, 58.42), 'VBUS_PWR', '+5V',
                 Note='0.75 A hold / 1.5 A trip PTC: a shorted MIDI cable or a board fault cannot load the supply'))
    c.append(two('D1', 'SMAJ5.0A', 'SMAJ5.0A', 'SMA', (124.46, 69.85), '+5V', 'GND', rot=270,
                 Note='400 W TVS on +5V after F1 (supply surges, hot-plug ringing). Pin 1 = cathode'))
    c.append(two('C1', 'C', '10u', 'C0805', (134.62, 69.85), '+5V', 'GND', rot=0, Voltage='25V',
                 Note='+5V at the connector (main board: 22u + 100u at J6)'))
    c.append(part('J3', 'Conn_01x05', 'POWER LINK', 'H1x5', (160.02, 71.12), 0,
                  {'1': '+5V', '2': '+5V', '3': 'GND', '4': 'GND', '5': 'GND'},
                  MPN='350-10-105-00-006101', Manufacturer='Preci-Dip',
                  Note='To main board J6 (Preci-Dip 310-87-105-41-001101 socket). Machined 0.47 mm gold pins, '
                       '3.5 mm insulator, on B. Hand-soldered'))

    # ---------------------------------------------------------------- PC USB-C (USB-MIDI, data only)
    c.append(part('J2', 'USB_C_Receptacle_USB2.0_14P', 'USB-C PC', 'USBC', (40.64, 175.26), 0,
                  {'A1': 'GND', 'A12': 'GND', 'B1': 'GND', 'B12': 'GND',
                   'A4': 'VBUS_PC', 'A9': 'VBUS_PC', 'B4': 'VBUS_PC', 'B9': 'VBUS_PC',
                   'A5': 'PC_CC1', 'B5': 'PC_CC2', 'A6': 'USB_C_DP', 'B6': 'USB_C_DP',
                   'A7': 'USB_C_DM', 'B7': 'USB_C_DM', 'SH': 'USB_SHIELD'},
                  MPN='TYPE-C-31-M-12', Manufacturer='Korean Hroparts Elec',
                  Note='USB-MIDI to the computer (also UF2 firmware updates). VBUS is sensed only, never used as power'))
    c.append(part('U1', 'USBLC6-2SC6', 'USBLC6-2SC6', 'SOT23-6', (88.9, 177.8), 0,
                  {'1': 'USB_C_DM', '6': 'USB_C_DM', '3': 'USB_C_DP', '4': 'USB_C_DP', '5': 'VBUS_PC', '2': 'GND'},
                  Note='USB ESD at the connector (pins 1/6 and 3/4 are one line each: flow-through)'))
    c.append(two('R3', 'R', '5.1k', 'R0603', (101.6, 210.82), 'PC_CC1', 'GND', rot=0, Note='UFP Rd'))
    c.append(two('R4', 'R', '5.1k', 'R0603', (111.76, 210.82), 'PC_CC2', 'GND', rot=0, Note='UFP Rd'))
    c.append(two('C2', 'C', '100n', 'C0603', (144.78, 210.82), 'VBUS_PC', 'GND', rot=0, Voltage='50V',
                 Note='USBLC6 VBUS reference decoupling (ST application)'))
    c.append(two('C3', 'C', '10n', 'C0402', (154.94, 210.82), 'USB_SHIELD', 'GND', rot=0, Voltage='50V',
                 Note='PC USB shell to GND, AC only'))
    c.append(part('J4', 'Conn_01x05', 'PC LINK', 'H1x5', (160.02, 172.72), 0,
                  {'1': 'VBUS_PC', '2': 'GND', '3': 'USB_C_DP', '4': 'USB_C_DM', '5': 'GND'},
                  MPN='350-10-105-00-006101', Manufacturer='Preci-Dip',
                  Note='To main board J7 (Preci-Dip 310-87-105-41-001101 socket): VBUS sense, D+ / D- side by side '
                       'between grounds (full speed, 12 Mbit/s). On B. Hand-soldered'))

    # ---------------------------------------------------------------- mechanics, flags
    for i in range(2):
        c.append(part(f'H{i + 1}', 'MountingHole', 'M3', 'M3', (215.9 + 12.7 * i, 101.6), 0, {},
                      Note='M3 x 8 hex standoff to the main board (H7 / H8 there): the board lifts off after two '
                           'screws (docs/geometry.json usb_pcb)'))
    for ref, net, at, rot in (('#FLG01', 'GND', (40.64, 96.52), 0), ('#FLG02', '+5V', (113.03, 58.42), 0)):
        c.append(part(ref, 'PWR_FLAG', 'PWR_FLAG', None, at, rot, {'1': net}))
    for p in c:
        p['fields'].update(SOURCING.get((p['sym'], p['value'], p['fp']), {}))
    return c


def drawing():
    W, P, L = [], [], []
    return W, P, L


SOURCING = {
    ('R', '5.1k', 'R0603'): dict(LCSC='C23186', MPN='0603WAF5101T5E', Manufacturer='UNI-ROYAL'),
    ('C', '10u', 'C0805'): dict(LCSC='C15850', MPN='CL21A106KAYNNNE', Manufacturer='Samsung'),
    ('C', '100n', 'C0603'): dict(LCSC='C14663', MPN='CC0603KRX7R9BB104', Manufacturer='YAGEO'),
    ('C', '10n', 'C0402'): dict(LCSC='C15195', MPN='CL05B103KB5NNNC', Manufacturer='Samsung'),
    ('Polyfuse', 'nSMD075', 'F1206'): dict(LCSC='C70078', MPN='nSMD075', Manufacturer='TECHFUSE'),
    ('SMAJ5.0A', 'SMAJ5.0A', 'SMA'): dict(LCSC='C83329', MPN='SMAJ5.0A', Manufacturer='Littelfuse'),
    ('USBLC6-2SC6', 'USBLC6-2SC6', 'SOT23-6'): dict(LCSC='C7519', MPN='USBLC6-2SC6', Manufacturer='STMicroelectronics'),
    ('USB_C_Receptacle_USB2.0_14P', 'USB-C POWER', 'USBC'): dict(LCSC='C165948', MPN='TYPE-C-31-M-12',
                                                                Manufacturer='Korean Hroparts Elec'),
    ('USB_C_Receptacle_USB2.0_14P', 'USB-C PC', 'USBC'): dict(LCSC='C165948', MPN='TYPE-C-31-M-12',
                                                             Manufacturer='Korean Hroparts Elec'),
}

TEXTS = [
    ((20.32, 20.32), 'BIG MODULAR CLOCK CENTER - USB board, S4 FINAL. Both USB-C on a small board that plugs into the main board '
                     '(2 x Preci-Dip 1x5) and is held by two M3 x 8 standoffs: replaceable. Spec: docs/spec.md', 2.0),
    ((20.32, 27.94), 'DNP (S1.3) = J3 / J4 Preci-Dip headers, hand-soldered with the user\'s own parts; JLCPCB assembles the SMD parts only.', 1.27),
    ((20.32, 33.02), 'POWER (J1, power only): VBUS -> F1 PTC -> D1 TVS -> +5V -> J3 -> main J6', 1.4),
    ((20.32, 144.78), 'PC (J2): USB-MIDI + UF2 updates. USBLC6 at the connector -> J4 -> main J7 (27R + VBUS sense there). '
                      'VBUS never powers the box.', 1.4),
]

TEXT_LEFT = set()
TEXT_POS = {'U1': ((-7.62, -6.35), (0, 11.43), 'right'), 'J1': ((0, -27.94), (0, 27.94)),
            'J2': ((0, -27.94), (0, 27.94)), 'J3': ((-1.27, -8.89), (-1.27, 8.89)),
            'J4': ((-1.27, -8.89), (-1.27, 8.89))}
MULTI_UNIT = {}
