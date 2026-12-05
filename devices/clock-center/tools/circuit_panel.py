"""Clock Center front panel board S1.3: circuit table and drawing (imported by tools/build_schematic.py).

A passive board under the lid (docs/spec.md section 6): the LCD module is soldered into J3, the six
MX key switches are soldered here, and two straight ribbons run to the main board
(J1 2x5 = main J4 LCD, J2 2x8 = main J5 controls; pin 1 to pin 1). Every pull-up, series resistor
and the backlight switch sit on the main board, so this board has no active parts and any
mis-wired ribbon is current-limited there.

S1.3 (user 2026-11-29: "NO LEDs needed. Panel is enough"): the three 3 mm LEDs D1..D3 are gone; J2 pins 9..11 are not
connected (as main J5).

S1.2 (user 2026-11-29: "In the LCD PCB make sure there are no assembly. It needs to be pure PCB"): a bare PCB order.
The two SMD LCD supply caps (C1 10u, C2 100n) are gone (the bulk cap is main C45 at J4 now; the module has its own
decoupling), and every part is DNP: the user hand-solders all of them with their own parts.

Keys (S1.1, user 2026-11-29: keyboard switches): Cherry MX2A PCB-mount key switches with 1u MX keycaps
instead of 12 mm tacts; electrically the same SPST to GND.

LCD (S1.2, the user's module): 1.54" 240 x 240 IPS TFT, ST7789, SPI with CS, 32 x 43.7 mm board, 4 x Ø2 holes on
27 x 38.7 mm, 8-pin 2.54 mm header 1.5 mm from the top edge in the order GND, VCC, SCL, SDA, RST, DC, CS, BL = J3
pin for pin (VCC 3.3 V from the main board; BL = backlight, fed from the main board's Q1 high-side switch with R28
1k pull-down).
"""

RAIL_SYMBOL = {'GND': 'GND', '+3V3': '+3V3'}
MIRROR_X = set()
NOT_ASSEMBLED = {f'H{i}' for i in range(1, 5)}  # mounting holes: no BOM / placement line (as their footprint)
# S1.2: bare PCB, every part hand-soldered by the user (DNP for JLCPCB)
HAND_FITTED = {'J1', 'J2', 'J3', 'J4', 'SW1', 'SW2', 'SW3', 'SW4', 'SW5', 'SW6'}

BUTTONS = [('SW1', 'PLAY', 'BTN_PLAY'), ('SW2', 'STOP', 'BTN_STOP'), ('SW3', 'TEMPO-', 'BTN_TEMPO_DN'),
           ('SW4', 'TEMPO+', 'BTN_TEMPO_UP'), ('SW5', 'TAP', 'BTN_TAP'), ('SW6', 'SOURCE', 'BTN_SOURCE')]


def part(ref, sym, value, fp, at, rot, pins, unit=1, **fields):
    return dict(ref=ref, sym=sym, value=value, fp=fp, at=at, rot=rot, pins=pins, unit=unit, fields=fields)


def two(ref, sym, value, fp, at, a, b, rot=90, **fields):
    return part(ref, sym, value, fp, at, rot, {'1': a, '2': b}, **fields)


def circuit():
    c = []
    c.append(part('J1', 'Conn_02x05_Odd_Even', 'LCD', 'IDC2x5', (50.8, 76.2), 0,
                  {'1': '+3V3', '2': 'GND', '3': 'LCD_SCK', '4': 'GND', '5': 'LCD_MOSI', '6': 'GND',
                   '7': 'LCD_CS', '8': 'LCD_DC', '9': 'LCD_RST', '10': 'LCD_BL'},
                  MPN='61201021621', Manufacturer='Wurth Elektronik', Alt='LCSC C5665 (BOOMELE 2.54-2*5P box header)',
                  Note='Shrouded 2x5 IDC box header, ribbon to the main board J4 (pin 1 to pin 1). Hand-soldered'))
    c.append(part('J2', 'Conn_02x08_Odd_Even', 'PANEL', 'IDC2x8', (50.8, 152.4), 0,
                  {'1': '+3V3', '2': 'GND', '3': 'BTN_PLAY', '4': 'BTN_STOP', '5': 'BTN_TEMPO_DN',
                   '6': 'BTN_TEMPO_UP', '7': 'BTN_TAP', '8': 'BTN_SOURCE', '9': None, '10': None,
                   '11': None, '12': 'GND', '13': 'SPARE1', '14': 'SPARE2', '15': 'SPARE3', '16': 'GND'},   # S1.3: 9..11 NC
                  MPN='61201621621', Manufacturer='Wurth Elektronik', Alt='LCSC C3406 (BOOMELE 2.54-2*8P box header)',
                  Note='Shrouded 2x8 IDC box header, ribbon to the main board J5 (pin 1 to pin 1). Hand-soldered'))
    c.append(part('J3', 'Conn_01x08', 'LCD_MODULE', 'S1x8', (215.9, 78.74), 0,
                  {'1': 'GND', '2': '+3V3', '3': 'LCD_SCK', '4': 'LCD_MOSI', '5': 'LCD_RST', '6': 'LCD_DC',
                   '7': 'LCD_CS', '8': 'LCD_BL'},
                  Note='8 x 2.54 mm holes for the 1.54" ST7789 module header (GND VCC SCL SDA RST DC CS BL): the '
                       'module\'s own header is soldered straight in, the module sits on four M2 x 3 mm spacers (stack in '
                       'docs/geometry.json). Hand-soldered'))
    for i, (ref, val, net) in enumerate(BUTTONS):
        c.append(part(ref, 'SW_Push', val, 'MX', (162.56, 132.08 + 10.16 * i), 0, {'1': net, '2': 'GND'},
                      MPN='MX2A-G1NW', Manufacturer='Cherry', Alt='Cherry MX2A-11NW (Black) / Kailh BOX V2 Brown 5-pin',
                      Note=f'{val} key: Cherry MX2A Brown, PCB mount (5 pins), > 100 million presses, gold contacts, '
                           'bounce < 1 ms; clipped into the lid switch plate; blank DSA 1u keycap (legends printed on '
                           'the lid). Pulled up, filtered and debounced on the main board. Hand-soldered'))
    c.append(part('J4', 'Conn_01x05', 'SPARE', 'H1x5', (233.68, 154.94), 0,
                  {'1': '+3V3', '2': 'SPARE1', '3': 'SPARE2', '4': 'SPARE3', '5': 'GND'},
                  Note='Spare inputs (GPIO30..28 on the main board, 1k series + 10k pull-up there): e.g. a later '
                       'encoder or footswitch. Not fitted'))
    for i in range(4):
        c.append(part(f'H{i + 1}', 'MountingHole', 'M3', 'M3', (330.2 + 12.7 * i, 254.0), 0, {},
                      Note='M3 mounting hole: the board hangs under the lid on M3 standoffs (docs/geometry.json)'))
    for ref, net, at, rot in (('#FLG01', 'GND', (58.42, 71.12), 0), ('#FLG02', '+3V3', (200.66, 73.66), 0)):
        c.append(part(ref, 'PWR_FLAG', 'PWR_FLAG', None, at, rot, {'1': net}))
    for p in c:
        p['fields'].update(SOURCING.get((p['sym'], p['value'], p['fp']), {}))
    return c


def drawing():
    W, P, L = [], [], []
    W += [['J1.2', (78.74, 71.12), (78.74, 83.82)], ['J1.4', (78.74, 73.66)], ['J1.6', (78.74, 76.2)],
          ['J2.2', (78.74, 144.78), (78.74, 165.1)], ['J2.12', (78.74, 157.48)], ['J2.16', (78.74, 162.56)]]
    P += [('GND', (78.74, 83.82), 0), ('GND', (78.74, 165.1), 0)]
    # supply pins routed clear of the neighbouring signal labels
    W += [['J1.1', (40.64, 71.12), (40.64, 66.04)], ['J2.1', (40.64, 144.78), (40.64, 139.7)],
          ['J3.2', (200.66, 73.66), (200.66, 66.04)], ['J3.1', (205.74, 71.12), (205.74, 66.04)],
          ['J4.1', (223.52, 149.86), (223.52, 144.78)], ['J4.5', (223.52, 160.02), (223.52, 165.1)]]
    P += [('+3V3', (40.64, 66.04), 0), ('+3V3', (40.64, 139.7), 0), ('+3V3', (200.66, 66.04), 0),
          ('GND', (205.74, 66.04), 180), ('+3V3', (223.52, 144.78), 0), ('GND', (223.52, 165.1), 0)]
    return W, P, L


SOURCING = {}  # S1.2: bare PCB, nothing assembled (every part DNP, hand-soldered by the user)

TEXTS = [
    ((20.32, 20.32), 'BIG MODULAR CLOCK CENTER - front panel board, S5 (bare PCB, MX keys, 1.54" LCD, no LEDs). Spec: docs/spec.md section 6', 2.5),
    ((20.32, 33.02), 'Passive bare PCB, nothing assembled: every part is DNP and hand-soldered by the user. LCD module (soldered in '
                     'J3), 6 x Cherry MX2A keys, IDC headers.\nEvery pull-up, series resistor, the '
                     'backlight switch and the LCD supply bulk cap are on the main board.', 1.4),
    ((20.32, 50.8), 'J1 (2x5) <-> main J4: LCD on SPI. J2 (2x8) <-> main J5: buttons, spares (pins 9..11 not connected).\n'
                    'Straight ribbons, pin 1 to pin 1, 30 cm max.', 1.27),
    ((190.5, 50.8), 'LCD module: 1.54" 240 x 240 IPS, ST7789, SPI with CS, 3.3 V; 32 x 43.7 mm, 4 x M2.\n'
                    'Header order GND VCC SCL SDA RST DC CS BL = J3 pin for pin.', 1.27),
    ((137.16, 116.84), 'BUTTONS (to GND, active low)', 1.4),
]

TEXT_LEFT = set()
TEXT_POS = {'J1': ((1.27, -10.16), (1.27, 10.16)), 'J2': ((1.27, -12.7), (1.27, 12.7)),
            'J3': ((-1.27, -10.16), (-1.27, 13.97)), 'J4': ((-1.27, -8.89), (-1.27, 8.89))}
MULTI_UNIT = {}
