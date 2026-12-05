"""Clock Center LCD user interface mock-ups.

P6 (user 2026-11-29: "add some nice modern UI for the screen. Show the BPM and clock logo and internal next to it. And
the transport play state. The play state should need to see better"). P7 (user 2026-11-29: "BPM should be an int. No
floats here. This looks like a childish design. Not professional ... add some realistic fonts and get design
inspirations from Torso S-4"): monochrome, instrument-like: black screen, warm white / greys only, a technical mono for
every label, one large light-weight tempo; the playing state is the one inverted (white) block, so it reads from a
distance without colour.

  python3 -B tools/render_ui.py            # docs/ui/*.png + research/render/ui/*.png (Blender textures)

The screen is the user's 1.54" 240 x 240 ST7789 module (docs/spec.md section 6), RGB565. Every state is drawn at 4x
and filtered down to 240 x 240 (what an anti-aliased glyph / shape renderer on the RP2350 gives), then quantised to
RGB565, so the PNGs show the real colour depth. The layout is the firmware's screen contract (docs/spec.md section 7.6):

  y   8..32   source: icon (the clock center dial mark for INTERNAL, USB, DIN) + name; sync state on the right
  y  38       hairline
  y  46..56   label line: TEMPO (left) / BPM (right), or a hint (pending source, holding the last tempo)
  y  62..146  tempo: three digit slots, integer BPM (20..300), Inter Display Light 116 px, tabular figures,
              right-aligned; unused leading slots drawn as dim zeros, so the digits never move
  y 158..168  one bar as 16 steps (sixteenths): played steps grey, the current step white, downbeats taller
  y 182..228  transport block, full width: PLAYING = solid white block, black text; PAUSED = white outline;
              STOPPED = dim outline, grey text; position bar.beat on the right

Fonts (both SIL Open Font License 1.1, embedded in the firmware as 4-bit anti-aliased glyph atlases at the sizes used
here): Inter Display Light for the tempo digits, JetBrains Mono (Medium / SemiBold / Bold) for every label. This host
has JetBrains Mono as the Nerd Font build (same Latin glyphs, OFL); the firmware atlas is cut from upstream JetBrains
Mono.
"""
import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

DEV = Path(__file__).resolve().parents[1]
DOCS = DEV / 'docs/ui'
TEX = DEV / 'research/render/ui'
INTER = '/usr/share/fonts/inter/Inter.ttc'
INTER_FACE = {'display_light': 24, 'display_regular': 20, 'medium': 10, 'semibold': 12}   # Inter.ttc indexes
MONO = '/usr/share/fonts/TTF/JetBrainsMonoNLNerdFont-{}.ttf'
S = 4                       # supersampling
N = 240                     # panel pixels

C = {
    'bg': (7, 7, 8), 'text': (238, 237, 232), 'mid': (150, 150, 146), 'dim': (98, 98, 95), 'faint': (40, 40, 40),
    'line': (34, 34, 35), 'zero': (30, 30, 31), 'ink': (8, 8, 9),
}
SOURCES = {'INT': ('INTERNAL', 'int'), 'USB': ('USB MIDI', 'usb'), 'DIN': ('DIN MIDI', 'din')}


def inter(face, px):
    return ImageFont.truetype(INTER, int(round(px * S)), index=INTER_FACE[face])


def mono(weight, px):
    return ImageFont.truetype(MONO.format(weight), int(round(px * S)))


class Screen:
    def __init__(self):
        self.im = Image.new('RGB', (N * S, N * S), C['bg'])
        self.d = ImageDraw.Draw(self.im)

    # all coordinates in 240-pixel units
    def rect(self, x0, y0, x1, y1, r=0.0, fill=None, outline=None, width=0.0):
        self.d.rounded_rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], radius=r * S, fill=fill, outline=outline,
                                 width=int(round(width * S)))

    def circle(self, cx, cy, r, fill=None, outline=None, width=0.0):
        self.d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], fill=fill, outline=outline,
                       width=int(round(width * S)))

    def line(self, pts, fill, width):
        self.d.line([(x * S, y * S) for x, y in pts], fill=fill, width=int(round(width * S)))

    def poly(self, pts, fill=None, outline=None, width=0.0):
        self.d.polygon([(x * S, y * S) for x, y in pts], fill=fill, outline=outline, width=int(round(width * S)))

    def text_w(self, s, f, track=0.0):
        return sum(self.d.textlength(ch, font=f) / S for ch in s) + track * (len(s) - 1)

    def text(self, x, y, s, f, fill, anchor='l', track=0.0, tnum=False):
        """x, y = baseline point in 240 units; anchor l / m / r on the baseline."""
        if tnum and not track:
            w = self.d.textlength(s, font=f, features=['tnum']) / S
            x0 = x - {'l': 0, 'm': w / 2, 'r': w}[anchor]
            self.d.text((x0 * S, y * S), s, font=f, fill=fill, anchor='ls', features=['tnum'])
            return w
        w = self.text_w(s, f, track)
        x0 = x - {'l': 0, 'm': w / 2, 'r': w}[anchor]
        for ch in s:
            self.d.text((x0 * S, y * S), ch, font=f, fill=fill, anchor='ls')
            x0 += self.d.textlength(ch, font=f) / S + track
        return w

    def save(self, name):
        small = self.im.resize((N, N), Image.LANCZOS)
        px = small.load()
        for j in range(N):                               # RGB565: what the ST7789 shows
            for i in range(N):
                r, g, b = px[i, j]
                px[i, j] = ((r >> 3) * 255 // 31, (g >> 2) * 255 // 63, (b >> 3) * 255 // 31)
        DOCS.mkdir(parents=True, exist_ok=True)
        TEX.mkdir(parents=True, exist_ok=True)
        small.save(TEX / f'{name}.png')                 # native 240 x 240 (Blender texture)
        small.resize((N * 4, N * 4), Image.NEAREST).save(TEX / f'{name}@4x.png')
        return small


# ------------------------------------------------------------------ icons (centre cx, cy; ~20 px), thin line style
def icon_dial(s, cx, cy, col, r=9.5):
    """The clock center mark (the lid logo): 16 ticks = the 16 outputs, the one at twelve longer, one hand, a hub."""
    for k in range(16):
        a = 2 * math.pi * k / 16
        r0 = r - (4.2 if k == 0 else 2.6)
        s.line([(cx + math.sin(a) * r0, cy - math.cos(a) * r0), (cx + math.sin(a) * r, cy - math.cos(a) * r)], col,
               1.35 if k == 0 else 1.0)
    s.line([(cx, cy), (cx, cy - r + 5.6)], col, 1.4)
    s.circle(cx, cy, 1.5, fill=col)


def icon_usb(s, cx, cy, col):
    w = 1.3
    s.line([(cx, cy + 8), (cx, cy - 7)], col, w)
    s.poly([(cx, cy - 10.5), (cx - 3.0, cy - 6.0), (cx + 3.0, cy - 6.0)], fill=col)
    s.circle(cx, cy + 8.5, 2.2, outline=col, width=w)
    s.line([(cx, cy + 4), (cx - 5.5, cy), (cx - 5.5, cy - 2.5)], col, w)
    s.circle(cx - 5.5, cy - 3.8, 1.6, outline=col, width=w)
    s.line([(cx, cy + 1.5), (cx + 5.5, cy - 2), (cx + 5.5, cy - 3.6)], col, w)
    s.rect(cx + 3.9, cy - 6.9, cx + 7.1, cy - 3.6, 0, outline=col, width=w)


def icon_din(s, cx, cy, col, r=9.5):
    s.circle(cx, cy, r, outline=col, width=1.3)
    for k in range(5):                                    # five pins on a 180 deg arc (DIN 5 / 180)
        a = math.radians(-90 + k * 45)
        s.circle(cx + math.cos(a) * 5.4, cy - math.sin(a) * 5.4 + 1.4, 1.1, fill=col)
    s.rect(cx - 1.4, cy + r - 2.6, cx + 1.4, cy + r + 0.4, 0, fill=col)


def icon_play(s, cx, cy, col, h=15.0):
    w = h * 0.86
    s.poly([(cx - w / 2, cy - h / 2), (cx + w / 2, cy), (cx - w / 2, cy + h / 2)], fill=col)


def icon_stop(s, cx, cy, col, h=12.5):
    s.rect(cx - h / 2, cy - h / 2, cx + h / 2, cy + h / 2, 0, fill=col)


def icon_pause(s, cx, cy, col, h=14.0):
    s.rect(cx - 5.5, cy - h / 2, cx - 1.6, cy + h / 2, 0, fill=col)
    s.rect(cx + 1.6, cy - h / 2, cx + 5.5, cy + h / 2, 0, fill=col)


ICON = {'int': icon_dial, 'usb': icon_usb, 'din': icon_din}


# ------------------------------------------------------------------ screen
def screen(name, source='INT', bpm=120, transport='PLAYING', bar=17, beat=3, step=None, sync=None, hint=None,
           pending=None):
    """bpm: integer. sync: None (INT: 'MASTER'), 'LOCKED', 'SEARCHING', 'LOST'. pending: a source offered by SOURCE.
    step: sixteenth in the bar (1..16), default the first sixteenth of `beat`."""
    assert isinstance(bpm, int) and 20 <= bpm <= 300, bpm
    s = Screen()
    shown = pending or source
    label, kind = SOURCES[shown]
    # --- header: icon + source name, sync state right
    f_src = mono('SemiBold', 14.5)
    ICON[kind](s, 21.5, 20.5, C['text'])
    w_src = s.text(39, 26, label, f_src, C['text'], track=0.9)
    if pending:                                           # offered, not applied: a thin box around the name
        s.rect(34, 9, 39 + w_src + 6, 32, 0, outline=C['text'], width=1.0)
    f_st = mono('Medium', 11)
    st = 'SELECT' if pending else (sync or 'MASTER')
    if st == 'LOST':                                      # the one alarm: inverted chip
        w = s.text_w(st, mono('Bold', 11), 1.2)
        s.rect(228 - w - 10, 12, 228, 30, 0, fill=C['text'])
        s.text(228 - 5, 25.5, st, mono('Bold', 11), C['ink'], anchor='r', track=1.2)
    else:
        col = C['text'] if st == 'LOCKED' else C['mid']
        w = s.text(228, 25.5, st, f_st, col, anchor='r', track=1.2)
        if st == 'LOCKED':
            s.circle(228 - w - 8, 21.6, 2.6, fill=col)
        if st == 'SEARCHING':
            s.circle(228 - w - 8, 21.6, 2.6, outline=col, width=1.0)
    s.line([(12, 38.5), (228, 38.5)], C['line'], 1.0)
    # --- label line
    f_lab = mono('Medium', 10.5)
    if hint:
        s.text(12, 55, hint, f_lab, C['text'], track=1.0)
    else:
        s.text(12, 55, 'TEMPO', f_lab, C['dim'], track=1.4)
        s.text(228, 55, 'BPM', f_lab, C['dim'], anchor='r', track=1.4)
    # --- tempo: three tabular slots, right-aligned, unused leading slots as dim zeros
    f_big = inter('display_light', 116)
    digits = f'{bpm:03d}'
    lead = len(digits) - len(str(bpm))
    adv = s.d.textlength('0', font=f_big, features=['tnum']) / S
    x = 230 - 3 * adv
    for i, ch in enumerate(digits):
        s.text(x + i * adv + adv / 2, 146, ch, f_big, C['zero'] if i < lead else C['text'], anchor='m', tnum=True)
    # --- one bar as 16 sixteenths
    cur = step or (beat - 1) * 4 + 1
    cw, g = 11.0, (216 - 16 * 11.0) / 15
    for k in range(16):
        x0 = 12 + k * (cw + g)
        down = k % 4 == 0
        y0 = 158 if down else 161
        if transport == 'STOPPED':
            col = C['faint']
        elif k + 1 == cur:
            col = C['text']
        elif k + 1 < cur:
            col = C['dim']
        else:
            col = C['faint']
        s.rect(x0, y0, x0 + cw, 168, 0, fill=col)
    # --- transport block
    f_tr = mono('Bold', 19)
    f_pos = mono('Medium', 19)
    pos = f'{bar:03d}.{beat}'
    y0, y1, yb, yi = 182, 228, 212, 205
    if transport == 'PLAYING':
        s.rect(12, y0, 228, y1, 2, fill=C['text'])
        icon_play(s, 30, yi, C['ink'])
        s.text(46, yb, 'PLAYING', f_tr, C['ink'], track=0.6)
        s.text(220, yb, pos, f_pos, C['ink'], anchor='r')
    elif transport == 'PAUSED':
        s.rect(12, y0, 228, y1, 2, outline=C['text'], width=1.6)
        icon_pause(s, 30, yi, C['text'])
        s.text(46, yb, 'PAUSED', f_tr, C['text'], track=0.6)
        s.text(220, yb, pos, f_pos, C['text'], anchor='r')
    else:
        s.rect(12, y0, 228, y1, 2, outline=C['dim'], width=1.0)
        icon_stop(s, 30, yi, C['mid'])
        s.text(46, yb, 'STOPPED', f_tr, C['mid'], track=0.6)
        s.text(220, yb, pos, f_pos, C['dim'], anchor='r')
    return s.save(name)


STATES = [
    ('int-playing', dict(source='INT', bpm=120, transport='PLAYING', bar=17, beat=3, step=10),
     'Internal clock, playing: the transport block is the one solid white element, the sixteenths walk through the bar'),
    ('int-stopped', dict(source='INT', bpm=120, transport='STOPPED', bar=1, beat=1),
     'Stopped at the top (001.1): dim outline, grey text'),
    ('int-paused', dict(source='INT', bpm=98, transport='PAUSED', bar=33, beat=2),
     'Stopped mid-song (STOP once): white outline, PLAY sends Continue; 98 keeps its slot (dim leading zero)'),
    ('usb-locked', dict(source='USB', bpm=128, transport='PLAYING', bar=5, beat=1, step=2, sync='LOCKED'),
     'Following the computer over USB, locked: tempo shown as the nearest integer'),
    ('din-lost', dict(source='DIN', bpm=124, transport='PLAYING', bar=64, beat=4, step=15, sync='LOST',
                      hint='HOLDING LAST TEMPO'),
     'DIN clock gone without a Stop: the flywheel keeps the last tempo, nothing stops; LOST is the one inverted chip'),
    ('select-usb', dict(source='INT', pending='USB', bpm=120, transport='STOPPED', bar=1, beat=1,
                        hint='HOLD SOURCE TO SWITCH'),
     'SOURCE pressed: the next source is offered (boxed), hold SOURCE 1 s to switch'),
]


def sheet(images):
    """Contact sheet for docs: every state at 2x with its caption."""
    cols, cell, pad, cap = 3, 480, 28, 64
    rows = math.ceil(len(images) / cols)
    W, H = cols * cell + (cols + 1) * pad, rows * (cell + cap) + (rows + 1) * pad
    im = Image.new('RGB', (W, H), (226, 226, 222))
    d = ImageDraw.Draw(im)
    f1 = ImageFont.truetype(MONO.format('SemiBold'), 18)
    f2 = ImageFont.truetype(INTER, 15, index=INTER_FACE['medium'])
    for k, (name, img, caption) in enumerate(images):
        cx, cy = pad + (k % cols) * (cell + pad), pad + (k // cols) * (cell + cap + pad)
        d.rectangle([cx - 10, cy - 10, cx + cell + 9, cy + cell + 9], fill=(14, 14, 15))
        im.paste(img.resize((cell, cell), Image.NEAREST), (cx, cy))
        d.text((cx, cy + cell + 18), name, font=f1, fill=(20, 20, 22))
        words, line, y = caption.split(), '', cy + cell + 44
        for w_ in words:                                  # wrap the caption to the cell width
            if d.textlength(line + ' ' + w_, font=f2) > cell:
                d.text((cx, y), line, font=f2, fill=(80, 80, 84))
                line, y = w_, y + 19
            else:
                line = (line + ' ' + w_).strip()
        d.text((cx, y), line, font=f2, fill=(80, 80, 84))
    return im


if __name__ == '__main__':
    done = []
    for name, kw, caption in STATES:
        img = screen(name, **kw)
        img.resize((N * 3, N * 3), Image.NEAREST).save(DOCS / f'{name}.png', optimize=True)
        done.append((name, img, caption))
        print('wrote', DOCS / f'{name}.png')
    sheet(done).save(DOCS / 'ui-states.png', optimize=True)
    print('wrote', DOCS / 'ui-states.png')
