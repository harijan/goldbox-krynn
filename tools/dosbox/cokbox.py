#!/usr/bin/env python3
"""Run the original Champions of Krynn in DOSBox-X, unattended (stdlib only).

The game (COKAssets/: START.EXE, GAME.OVR, the DAX files) is copied into a
scratch C: drive as C:\\COK, with a KRYNN.CFG written for the run and,
optionally, saved games in C:\\COK\\SAVE, and run in DOSBox-X under its own
Xvfb server. The host then:

- reads and writes the guest's memory through /proc/PID/mem (the guest's
  RAM is one block of DOSBox-X's heap, found by the interrupt table and the
  BIOS data area);
- knows when the game waits for a key: HOOK.COM (hook.asm), loaded before
  the game, counts INT 16h's reads and polls in a block the host finds by
  its signature;
- types keys by putting them in the BIOS's keyboard buffer (0040:001E) as
  the game waits, or, for keys the BIOS must see (Ctrl-Break), presses them
  with xdotool;
- takes screenshots with DOSBox-X's own (F12+P, pressed with xdotool),
  read back as 320x200 colour indices (0-15) for comparison with the
  port's `eclplay --shots` BMPs;
- finds the game's data segment by the first bytes of START.EXE's (DS is
  the PSP + 0x0bd6, START_FULL.EXE's 1bc6).

Death Knights of Krynn and The Dark Queen of Krynn run too (Box's game;
GAMES): Dark Queen's screens are RGBScreens (256 colours), its keys typed
once its screen has settled (it polls the keyboard all the time).

Use it as a library (see `Box`) or from the command line (`cokbox.py run`,
`cokbox.py selftest`); docs/dosbox.md's "DOSBox-X harness" says how.
"""
import argparse
import atexit
import copy
import os
import pathlib
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time
import zlib

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
# The port the checks compare with: build/eclplay and build/krynn, built from
# src/ (COKBOX_ECLPLAY, COKBOX_KRYNN and COKBOX_SRC point elsewhere, e.g. at a
# mutant's build, for a mutation check of the checks).
ECLPLAY = pathlib.Path(os.environ.get("COKBOX_ECLPLAY") or ROOT / "build/eclplay")
KRYNN = pathlib.Path(os.environ.get("COKBOX_KRYNN") or ROOT / "build/krynn")
PORT_SRC = pathlib.Path(os.environ.get("COKBOX_SRC") or ROOT / "src")
# The checks compare with the originals as shipped: the port they run keeps the
# bugs it mends (docs/fixes.md).
os.environ["COK_ORIGINAL_BUGS"] = "1"
sys.path.insert(0, str(HERE.parent))
import ovrmerge  # noqa: E402  (tools/ovrmerge.py: EXEPACK unpacking)
import telemetry  # noqa: E402  (COKBOX_TRACE: where a check's time goes)
from telemetry import span  # noqa: E402

# HOOK.COM, assembled from hook.asm with `nasm -f bin`.
HOOK_COM = bytes.fromhex(
    "e9ce0000000000000000000000000000434f4b484f4f4b31000000000000000000000000"
    "000000000000000000000000000000000000000080fc00741480fc10740f80fc01744c80"
    "fc1174472eff2e24012e8c1e1e012e8c162a012e89262c012e892e2e015589e5ff76022e"
    "8f062001ff76042e8f0622015d2ec706180101009c2eff1e24012ec706180100002eff06"
    "1a01cf2e8c1e1e012eff0628019c2eff1e240175282eff061c015589e5ff76082e8f0630"
    "01ff760a2e8f063201ff76002e8f0636012e8c1634015d39c0fbca020031dbbe8100ac3c"
    "2074fb3c3072213c39760e0c203c6172173c6677132c57eb022c30d1e3d1e3d1e3d1e308"
    "c3acebdb53b81635cd21891e24018c062601ba3801b81625cd21ba2602b409cd215a83c2"
    "1eb80031cd21434f4b484f4f4b20696e7374616c6c65640d0a24")
HOOK_SIGNATURE = b"COKHOOK1"
# Offsets in the hook's block, from its signature (hook.asm).
HOOK_FIELDS = dict(waiting=8, reads=10, polls=12, lastds=14, retip=16, retcs=18,
                   calls=24, ss=26, sp=28, bp=30, pollip=32, pollcs=34, pollss=36, pollbp=38)

DS_GHIDRA = 0x1BC6          # START_FULL.EXE's DS at load segment 0x1000
DS_FROM_PSP = 0x0BD6        # DS = PSP + 0x0bd6
RANDSEED = 0x43AE           # Turbo Pascal's RandSeed, DS:43ae (src/ecl.h)

# The 16 colours of the Tandy and EGA modes (src/image.c), CGA's being four of them.
PALETTE = [
    (0, 0, 0), (0, 0, 170), (0, 170, 0), (0, 170, 170),
    (170, 0, 0), (170, 0, 170), (170, 85, 0), (170, 170, 170),
    (85, 85, 85), (85, 85, 255), (85, 255, 85), (85, 255, 255),
    (255, 85, 85), (255, 85, 255), (255, 255, 85), (255, 255, 255)]

# KRYNN.CFG's first line for each machine (Startup and the setup).
MACHINES = {"tandy": ("tandy", "T"), "ega": ("ega", "E"), "vga": ("svga_s3", "E"),
            "cga": ("cga", "C")}


class BoxError(Exception):
    pass


# ---------------------------------------------------------------- keys

# US keyboard: a character's scan code (shifted or not).
_ROWS = [
    (0x02, "1234567890-=", "!@#$%^&*()_+"),
    (0x10, "qwertyuiop[]", "QWERTYUIOP{}"),
    (0x1E, "asdfghjkl;'`", 'ASDFGHJKL:"~'),
    (0x2B, "\\zxcvbnm,./", "|ZXCVBNM<>?"),
]
SCAN = {" ": 0x39, "\r": 0x1C, "\x1b": 0x01, "\b": 0x0E, "\t": 0x0F}
for _start, _plain, _shifted in _ROWS:
    for _i, (_p, _s) in enumerate(zip(_plain, _shifted)):
        SCAN[_p] = _start + _i
        SCAN[_s] = _start + _i
# Extended keys: name -> scan code, read as 0 then the code.
EXTENDED = {"up": 0x48, "down": 0x50, "left": 0x4B, "right": 0x4D, "home": 0x47,
            "end": 0x4F, "pgup": 0x49, "pgdn": 0x51, "ins": 0x52, "del": 0x53}
for _n in range(1, 11):
    EXTENDED[f"f{_n}"] = 0x3A + _n
KEYPAD = {"7": 0x47, "8": 0x48, "9": 0x49, "4": 0x4B, "5": 0x4C, "6": 0x4D,
          "1": 0x4F, "2": 0x50, "3": 0x51, "0": 0x52, ".": 0x53}


def parse_keys(text):
    """Turn eclplay's key escapes into a list of BIOS key words and commands.

    Each item is ("key", word) with word = scan << 8 | ascii, or a command:
    ("ahead", [words]) for `\\[...\\]` (typed ahead at once), ("pause",
    hundredths) for `\\pN.`, ("shot", name) for `\\sNAME.` (a screenshot);
    ("poll",) for `\\k`, which changes nothing (every key goes in at a poll
    of KeyPressed as at a read), and ("timeout",) for `\\t`, which Box.keys
    refuses (a timed menu runs out with a pause). eclplay's `\\wN.`,
    `\\n`, `\\aN.`, `\\m` and `\\j` are not taken.
    Escapes: \\r Enter, \\e Escape, \\b Backspace, \\^ \\v \\< \\> arrows,
    \\@X Alt and X, \\cX Ctrl and X, \\#HH extended key HH, \\dC keypad key C
    (NumLock on), \\\\ a backslash.
    """
    out = []
    i = 0
    while i < len(text):
        c = text[i]
        if c != "\\":
            out.append(("key", key_word(c)))
            i += 1
            continue
        e = text[i + 1]
        i += 2
        if e in "rebt":
            if e == "t":
                out.append(("timeout",))
            else:
                out.append(("key", key_word({"r": "\r", "e": "\x1b", "b": "\b"}[e])))
        elif e in "^v<>":
            out.append(("key", EXTENDED[{"^": "up", "v": "down", "<": "left", ">": "right"}[e]] << 8))
        elif e == "@":
            out.append(("key", SCAN[text[i].lower()] << 8))
            i += 1
        elif e == "c":
            letter = text[i].upper()
            i += 1
            out.append(("key", SCAN[letter.lower()] << 8 | (ord(letter) - 0x40)))
        elif e == "#":
            out.append(("key", int(text[i:i + 2], 16) << 8))
            i += 2
        elif e == "d":
            ch = text[i]
            i += 1
            out.append(("key", KEYPAD[ch] << 8 | ord(ch)))
        elif e == "k":
            out.append(("poll",))
        elif e in "ps":
            end = text.index(".", i)
            arg = text[i:end]
            i = end + 1
            out.append(("pause", int(arg)) if e == "p" else ("shot", arg))
        elif e == "[":
            end = text.index("\\]", i)
            group = [w for kind, *rest in parse_keys(text[i:end]) if kind == "key" for w in rest]
            out.append(("ahead", group))
            i = end + 2
        elif e == "\\":
            out.append(("key", key_word("\\")))
        else:
            raise BoxError(f"unknown key escape \\{e}")
    return out


def key_word(ch):
    """The BIOS's word for a typed character: scan code << 8 | ASCII."""
    if ch not in SCAN:
        raise BoxError(f"no key types {ch!r}")
    return SCAN[ch] << 8 | ord(ch)


# ---------------------------------------------------------------- images

def _unfilter(filt, line, prev, bpp):
    """A PNG row's filter undone in LINE, PREV being the row above: 1 Sub, 2 Up, 3 Average, 4 Paeth (a loop each: a
    screenshot has some 200,000 bytes, and a check takes hundreds)."""
    stride = len(line)
    if filt == 1:
        for x in range(bpp, stride):
            line[x] = (line[x] + line[x - bpp]) & 255
    elif filt == 2:
        line[:] = bytes([(v + b) & 255 for v, b in zip(line, prev)])
    elif filt == 3:
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            line[x] = (line[x] + (a + prev[x]) // 2) & 255
    elif filt == 4:
        for x in range(bpp):  # nothing at the left: the row above's byte
            line[x] = (line[x] + prev[x]) & 255
        for k in range(bpp):
            a, c = line[k], prev[k]
            for x in range(k + bpp, stride, bpp):
                b = prev[x]
                if b == c:      # pa is 0: the left one
                    pred = a
                elif a == c:    # pb is 0 and pa is not
                    pred = b
                else:
                    pa, pb, pc = b - c, a - c, a + b - 2 * c
                    pa, pb, pc = pa if pa > 0 else -pa, pb if pb > 0 else -pb, pc if pc > 0 else -pc
                    pred = a if pa <= pb and pa <= pc else b if pb <= pc else c
                a = line[x] = (line[x] + pred) & 255
                c = b


def read_png(path):
    """Return (width, height, rows of (r, g, b) tuples) for an 8-bit PNG."""
    data = pathlib.Path(path).read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise BoxError(f"{path}: not a PNG")
    pos = 8
    idat = b""
    palette = None
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or interlace or ctype not in (2, 3, 6):
                raise BoxError(f"{path}: unsupported PNG (depth {depth}, type {ctype})")
        elif kind == b"PLTE":
            palette = [tuple(body[j:j + 3]) for j in range(0, len(body), 3)]
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    bpp = {2: 3, 3: 1, 6: 4}[ctype]
    stride = width * bpp
    rows = []
    prev = bytearray(stride)
    p = 0
    for _ in range(height):
        filt = raw[p]
        line = bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        if filt == 2 and rows and not any(line):  # a row the same as the one above
            rows.append(rows[-1])
            continue
        if filt:
            _unfilter(filt, line, prev, bpp)
        prev = line
        if ctype == 3:
            rows.append([palette[v] for v in line])
        else:
            rows.append([tuple(line[x:x + 3]) for x in range(0, stride, bpp)])
    return width, height, rows


def read_bmp(path):
    """Return (width, height, rows of (r, g, b)) for a 24-bit BMP (eclplay's)."""
    data = pathlib.Path(path).read_bytes()
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    bits, = struct.unpack_from("<H", data, 28)
    if bits != 24:
        raise BoxError(f"{path}: not a 24-bit BMP")
    stride = (width * 3 + 3) & ~3
    rows = []
    for y in range(abs(height)):
        src = (abs(height) - 1 - y) if height > 0 else y
        line = data[offset + src * stride:offset + src * stride + width * 3]
        rows.append([(line[x + 2], line[x + 1], line[x]) for x in range(0, width * 3, 3)])
    return width, abs(height), rows


def nearest(rgb):
    """The index of the palette colour nearest RGB."""
    return min(range(16), key=lambda i: sum((a - b) ** 2 for a, b in zip(PALETTE[i], rgb)))


class Screen:
    """A screen as colour indices: width, height, and bytes, one per pixel."""

    def __init__(self, width, height, pixels):
        self.width, self.height, self.pixels = width, height, bytes(pixels)

    @classmethod
    def from_rows(cls, width, height, rows, size=None):
        """From RGB rows, scaled down by whole factors to SIZE (default 320x200
        for graphics, 640x200 for an 80-column text screen)."""
        if size is None:
            size = (640, 200) if width in (640, 720) and height in (200, 400) and \
                _looks_textual(rows) else (320, 200)
        fx, fy = width // size[0], height // size[1]
        if fx < 1 or fy < 1 or width % size[0] or height % size[1]:
            size = (width, height)
            fx = fy = 1
        cache = {}
        pixels = bytearray()
        for y in range(size[1]):
            row = rows[y * fy]
            for x in range(size[0]):
                rgb = row[x * fx]
                if rgb not in cache:
                    cache[rgb] = nearest(rgb)
                pixels.append(cache[rgb])
        return cls(size[0], size[1], pixels)

    @classmethod
    def load(cls, path, size=None):
        path = pathlib.Path(path)
        width, height, rows = (read_png if path.suffix.lower() == ".png" else read_bmp)(path)
        return cls.from_rows(width, height, rows, size)

    def at(self, x, y):
        return self.pixels[y * self.width + x]

    def region(self, x, y, w, h):
        return b"".join(self.pixels[(y + j) * self.width + x:(y + j) * self.width + x + w]
                        for j in range(h))

    def diff(self, other):
        """Pixels that differ: (count, (x0, y0, x1, y1) bounding box or None)."""
        if isinstance(other, RGBScreen):
            raise BoxError("an RGBScreen compares with another RGBScreen only")
        if (self.width, self.height) != (other.width, other.height):
            raise BoxError(f"sizes differ: {self.width}x{self.height} and {other.width}x{other.height}")
        count = 0
        box = None
        for i, (a, b) in enumerate(zip(self.pixels, other.pixels)):
            if a != b:
                count += 1
                x, y = i % self.width, i // self.width
                box = (x, y, x, y) if box is None else (min(box[0], x), min(box[1], y),
                                                       max(box[2], x), max(box[3], y))
        return count, box

    def save_bmp(self, path, highlight=None):
        """Write a 24-bit BMP; HIGHLIGHT (another Screen) marks differing pixels
        in the other's colour on a grey copy of this one."""
        stride = (self.width * 3 + 3) & ~3
        body = bytearray()
        for y in range(self.height - 1, -1, -1):
            line = bytearray()
            for x in range(self.width):
                v = self.at(x, y)
                if highlight is not None:
                    w = highlight.at(x, y)
                    rgb = PALETTE[w] if w != v else tuple(c // 3 for c in PALETTE[v])
                else:
                    rgb = PALETTE[v]
                line += bytes((rgb[2], rgb[1], rgb[0]))
            body += line + bytes(stride - len(line))
        header = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54) + struct.pack(
            "<IiiHHIIiiII", 40, self.width, self.height, 1, 24, 0, len(body), 0, 0, 0, 0)
        pathlib.Path(path).write_bytes(header + body)

    def save_png(self, path, highlight=None):
        """Write an 8-bit palette PNG; HIGHLIGHT as for save_bmp."""
        colours = list(PALETTE) + [tuple(c // 3 for c in rgb) for rgb in PALETTE]
        raw = bytearray()
        for y in range(self.height):
            raw.append(0)
            for x in range(self.width):
                v = self.at(x, y)
                if highlight is not None:
                    w = highlight.at(x, y)
                    v = w if w != v else v + 16
                raw.append(v)

        def chunk(kind, body):
            return struct.pack(">I", len(body)) + kind + body + struct.pack(
                ">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
        png = (b"\x89PNG\r\n\x1a\n" +
               chunk(b"IHDR", struct.pack(">IIBBBBB", self.width, self.height, 8, 3, 0, 0, 0)) +
               chunk(b"PLTE", b"".join(bytes(c) for c in colours)) +
               chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))
        pathlib.Path(path).write_bytes(png)


class RGBScreen(Screen):
    """A screen as colours, for a 256-colour game whose palette changes
    (The Dark Queen of Krynn's): pixels are three bytes, R, G and B; at()
    gives a pixel's (r, g, b), diff and region compare colours as
    Screen's compare indices, and save_png writes the colours (with
    HIGHLIGHT, the other's on a darkened copy where they differ)."""

    @classmethod
    def from_rows(cls, width, height, rows, size=None):
        """From RGB rows, scaled down by whole factors to SIZE (320x200)."""
        size = size or (320, 200)
        fx, fy = width // size[0], height // size[1]
        if fx < 1 or fy < 1 or width % size[0] or height % size[1]:
            size = (width, height)
            fx = fy = 1
        pixels = bytearray()
        for y in range(size[1]):
            row = rows[y * fy]
            for x in range(size[0]):
                pixels += bytes(row[x * fx])
        return cls(size[0], size[1], pixels)

    def at(self, x, y):
        i = 3 * (y * self.width + x)
        return tuple(self.pixels[i:i + 3])

    def region(self, x, y, w, h):
        return b"".join(self.pixels[3 * ((y + j) * self.width + x):
                                    3 * ((y + j) * self.width + x + w)] for j in range(h))

    def colours(self):
        """The distinct colours shown."""
        return {self.pixels[i:i + 3] for i in range(0, len(self.pixels), 3)}

    def diff(self, other):
        if (self.width, self.height) != (other.width, other.height):
            raise BoxError(f"sizes differ: {self.width}x{self.height} and {other.width}x{other.height}")
        if not isinstance(other, RGBScreen):
            raise BoxError("an RGBScreen compares with another RGBScreen only")
        if self.pixels == other.pixels:
            return 0, None
        count = 0
        box = None
        a, b = self.pixels, other.pixels
        for i in range(0, len(a), 3):
            if a[i:i + 3] != b[i:i + 3]:
                count += 1
                x, y = (i // 3) % self.width, (i // 3) // self.width
                box = (x, y, x, y) if box is None else (min(box[0], x), min(box[1], y),
                                                       max(box[2], x), max(box[3], y))
        return count, box

    def save_bmp(self, path, highlight=None):
        raise BoxError("RGBScreen: save_png only")

    def save_png(self, path, highlight=None):
        """Write a 24-bit PNG; HIGHLIGHT (another RGBScreen) as Screen's."""
        raw = bytearray()
        for y in range(self.height):
            raw.append(0)
            for x in range(self.width):
                v = self.at(x, y)
                if highlight is not None:
                    w = highlight.at(x, y)
                    v = w if w != v else tuple(c // 3 for c in v)
                raw += bytes(v)
        _write_png(path, self.width, self.height, 2, bytes(raw))


def _write_png(path, width, height, ctype, raw, palette=None):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(
            ">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
    png = (b"\x89PNG\r\n\x1a\n" +
           chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, ctype, 0, 0, 0)) +
           (chunk(b"PLTE", palette) if palette else b"") +
           chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    pathlib.Path(path).write_bytes(png)


_HIGH = bytes(b >> 4 for b in range(256))
_LOW = bytes(b & 15 for b in range(256))


def tandy_screen(data):
    """Box.vram's 32K as a Screen: four banks of 8K, row y in bank y % 4 at
    160 bytes a row, two pixels a byte, the left one in the high nibble."""
    out = bytearray(64000)
    for y in range(200):
        row = data[(y & 3) * 0x2000 + (y >> 2) * 160:][:160]
        out[y * 320:(y + 1) * 320:2] = row.translate(_HIGH)
        out[y * 320 + 1:(y + 1) * 320:2] = row.translate(_LOW)
    return Screen(320, 200, out)


def _looks_textual(rows):
    """True for a 640-wide screen drawn at 640 (no doubled pixels: text mode)."""
    width = len(rows[0])
    for row in rows[::7]:
        for x in range(0, width - 1, 2):
            if row[x] != row[x + 1]:
                return True
    return False


# ---------------------------------------------------------------- the box

def krynn_cfg(display, sound="S", input="N"):
    """A KRYNN.CFG: the display's, sound's and input's letters, the save path
    C:\\COK\\SAVE\\, F and 14 zeros, CR LF lines (as COKAssets/KRYNN.CFG)."""
    lines = [display, sound, input, "C:\\COK\\SAVE\\", "F"] + ["0"] * 14
    return "".join(line + "\r\n" for line in lines)


def dkk_cfg(display, sound="S", input="N"):
    """A DKK.CFG (Death Knights of Krynn's): as KRYNN.CFG with its own save
    path, C:\\DKK\\SAVE\\, and a fifth line, the path of Champions' saved
    games (as DKKAssets/DKK.CFG)."""
    lines = [display, sound, input, "C:\\DKK\\SAVE\\", "C:\\COK\\SAVE\\", "F"] + ["0"] * 14
    return "".join(line + "\r\n" for line in lines)


# The games the Box runs (--game): their files, the directory C: holds them
# in, their devices' file, their data segment as START_FULL.EXE's (Ghidra's
# segment, the PSP + 0x10 less 0x1000 in the guest) and their merged image;
# turbo: its boxes' default (see REAL_TIME): Champions' checks were run
# with every box turbo (2026-10-21), Death Knights' too (2026-10-23). A check may put a function under "started" here:
# called with the box once it is up (dqk_display: the original's display mode, the Tandy's message).
GAMES = {
    "champions": dict(assets="COKAssets", dir="COK", cfg="KRYNN.CFG", cfg_text=krynn_cfg,
                      ds=DS_GHIDRA, merged="build/START_FULL.EXE", randseed=RANDSEED,
                      turbo=True),
    # Its RandSeed: DS:84ac, which System's Random reads (dkk 1a07:163b).
    "death-knights": dict(assets="DKKAssets", dir="DKK", cfg="DKK.CFG", cfg_text=dkk_cfg,
                          ds=0x1BCE, merged="build/death-START_FULL.EXE", randseed=0x84AC,
                          turbo=True),
    # The Dark Queen of Krynn's (Borland C++, its overlays inside DQK.EXE):
    # run as START.BAT runs it, `DQK SB220 SI7 RB330`, from a copy of
    # DQKAssets/ with DISK1-3\ and SAVE\ (the shipped DISK1\DQK.CFG: VGA,
    # the Sound Blaster), on an svga_s3 with a Sound Blaster 16 at 220h IRQ
    # 7 and no MPU-401. Its data segment is overlay 12, loaded at start at
    # the load segment + 0x322e (DQK_FULL.EXE's 422e; tools/dqkmerge.py),
    # found by bytes of it no relocation touches (its first are zeros and
    # segment numbers). Its random numbers' seed, a long at DS:ca0e (dqk
    # 2102:0234: seed * 0x6d25 + 1, the draw (seed & 0x3fffffff) mod n;
    # set from the clock at 2102:0226). Screens are compared in
    # RGB (256 colours, each picture's palette). Its keys go through dqk
    # 10d7:005c, a far routine with a frame (INT 16h, 0 or 1), so the
    # hook's frames start at its BP (c_frames). It polls the keyboard all
    # the time (polls_always): a key goes in once the screen has settled,
    # 64 pixels allowed to change (settle_tolerance: an input's blinking
    # 8x8 cursor, the protection's).
    "dark-queen": dict(assets="DQKAssets", dir="DQK", cfg="DISK1/DQK.CFG", cfg_text=None,
                       program="DQK.EXE", program_args="SB220 SI7 RB330", tree=True,
                       skip=(".c", ".h"), ds=0x422E, ds_signature="dqk",
                       merged="build/DQK_FULL.EXE", randseed=0xCA0E, turbo=True, rgb=True,
                       machine="vga", root_paras=0x1F4E, not_waits=(), not_wait_callers=(),
                       c_frames=True, polls_always=True, settle_tolerance=64,
                       conf={"sblaster.sbtype": "sb16", "sblaster.sbbase": "220",
                             "sblaster.irq": "7", "midi.mpu401": "none"}),
}

# A check that judges what the original shows as it comes (screens read in
# a burst or watched, a sound recorded, a key typed into a turn as it
# runs) sets this: its boxes then run at their cycles unless one asks for
# turbo. Turbo boxes are the rest's default (GAMES' turbo): their games'
# delays pass at the host's speed, and the screens at the key reads are
# the same; a burst caught a third to a fifth of its screens with turbo.
REAL_TIME = False


def _game_ds_signature(assets, ds=DS_GHIDRA, kind=None):
    """(offset, 64 bytes) of the game's data segment as loaded: START.EXE's
    first 64 bytes; or (kind "dqk") the first 64 at a paragraph of DQK.EXE's
    resident overlay at DS that no relocation touches and that hold 24
    different values or more."""
    if kind != "dqk":
        image = ovrmerge.unexepack((pathlib.Path(assets) / "START.EXE").read_bytes())[0]
        start = (ds - 0x1000) * 16
        return 0, bytes(image[start:start + 64])
    import dqkmerge  # tools/dqkmerge.py
    exe = (pathlib.Path(assets) / "DQK.EXE").read_bytes()
    image, (cs, _, _, _), _, _ = ovrmerge.load(exe)
    table, count = dqkmerge.find_table(image, cs)
    for entry in dqkmerge.read_entries(image, cs, table, count, exe):
        if entry["flags"] & 1 and entry["load"] == ds - 0x1000:
            code = entry["code"]
            touched = {off + k for off, _ in entry["relocs"] for k in (0, 1)}
            for start in range(0, len(code) - 64, 16):
                window = code[start:start + 64]
                if len(set(window)) >= 24 and not touched & set(range(start, start + 64)):
                    return start, bytes(window)
    raise BoxError(f"no resident overlay at {ds:04x} in DQK.EXE")


class Box:
    """One run of the original game in DOSBox-X.

    machine: tandy, ega, vga (svga_s3) or cga; KRYNN.CFG's first line follows
    it unless display gives the letter. sound: KRYNN.CFG's second line (S
    silent by default; T the Tandy's, P the speaker); input its third (N).
    cfg: KRYNN.CFG's whole text instead (None writes one from the above;
    False writes none, for the setup). saves: files or directories copied
    into C:\\COK\\SAVE. args: START.EXE's arguments (e.g. "Woof").
    cycles: DOSBox-X's (a fixed count by default: with `max` Turbo Pascal's
    Delay calibration may overflow). turbo: run as fast as the host can
    (emulated time keeps pace with the CPU, so delays shrink too); None:
    COKBOX_TURBO's 1 or 0, else the game's default unless REAL_TIME.
    hook_pad: paragraphs HOOK.COM keeps besides its own, to move the game's
    PSP; want_psp: the game's PSP wanted (at or above where it loads with no
    pad), found by starting again once with the pad it needs. seed: Turbo
    Pascal's RandSeed, set as the game first waits for a key (the title's
    first picture), after startup's Randomize. wav: a path to record the
    sound to (F12+W), from start to close.
    timeout: seconds before the run is killed, whatever it is doing (DOSBox-X's
    -time-limit: the game's seconds, which turbo runs several times faster).
    pre_commands: DOS commands the autoexec runs in C:\\COK before START.EXE
    (e.g. "ATTRIB +H KRYNN.CFG"); files: {name: bytes} written into C:\\COK.
    mapper: a mapper file's text (e.g. `jaxis_0_0- "key 4"` binds the A key's
    SDL scancode to stick 0 left), used instead of the default mappings.
    display_number: the X display for Xvfb (default: the first free one of
    COKBOX_DISPLAYS, a range such as "180-189", for runs side by side that
    keep to their own; without it any free one Xvfb picks).
    workdir: where the C: drive, captures and logs go (default: a temporary
    directory, removed on close unless keep).
    game: champions, or death-knights (GAMES): its assets by default, its
    directory on C: (C:\\DKK), its devices' file (DKK.CFG, written by
    dkk_cfg) and its data segment; or dark-queen: DQKAssets/ with its
    folders as C:\\DQK, DQK.EXE run with START.BAT's arguments (args, if
    given, instead), its DISK1\\DQK.CFG as shipped (cfg: bytes to write
    there instead), machine vga by default, and RGBScreen screenshots.
    """

    def __init__(self, workdir=None, assets=None, machine=None, display=None, sound="S",
                 input="N", cfg=None, saves=(), args="", cycles="fixed 20000", turbo=None,
                 hook_pad=0, memsize=None, wav=None, timeout=600, extra_conf=None,
                 exit_after=True, seed=None, want_psp=None, keep=False, verbose=False,
                 pre_commands=(), files=None, mapper=None, display_number=None,
                 game="champions"):
        if game not in GAMES:
            raise BoxError(f"game {game}: one of {', '.join(GAMES)}")
        self.profile = GAMES[game]
        self.assets = pathlib.Path(assets or ROOT / self.profile["assets"])
        self.ds_from_psp = self.profile["ds"] - 0x1000 + 0x10
        machine = machine or self.profile.get("machine", "tandy")
        if machine not in MACHINES:
            raise BoxError(f"machine {machine}: one of {', '.join(MACHINES)}")
        self.machine = machine
        self.display = display or MACHINES[machine][1]
        self.sound, self.input, self.cfg = sound, input, cfg
        if turbo is None:  # COKBOX_TURBO=1 or 0: every box that does not say
            forced = os.environ.get("COKBOX_TURBO")
            turbo = forced == "1" if forced in ("0", "1") else \
                self.profile["turbo"] and not REAL_TIME
        self.saves, self.args, self.cycles, self.turbo = list(saves), args, cycles, turbo
        self.hook_pad, self.memsize, self.wav = hook_pad, memsize, wav
        self.timeout, self.extra_conf, self.exit_after = timeout, extra_conf or {}, exit_after
        self.verbose, self.seed, self.want_psp = verbose, seed, want_psp
        self.pre_commands = list(pre_commands)
        self.files = dict(files or {})
        self.mapper = mapper
        self.display_number = display_number
        self._own_workdir = workdir is None and not keep
        self.workdir = pathlib.Path(workdir).resolve() if workdir else None
        self.xvfb = self.dosbox = None
        self.display_name = None
        self.window = None
        self._mem = None
        self.base = None
        self.hook_addr = None
        self._ds = None
        self._deadline = None
        self._shots = 0
        self._read = None  # the last screenshot's file, its size and Screen
        self._ds_sig_at, self._ds_sig = _game_ds_signature(
            self.assets, self.profile["ds"], self.profile.get("ds_signature"))
        self._last_polls = 0
        self._streak = 0
        self._quiet = None  # (the hook's reads, when) at the last settled()

    # -------------------------------------------------- setup

    def log(self, *what):
        if self.verbose:
            print("cokbox:", *what, file=sys.stderr, flush=True)

    def krynn_cfg(self):
        return self.cfg if self.cfg is not None else self.profile["cfg_text"](
            self.display, self.sound, self.input)

    def prepare(self):
        """Fill the C: drive and write dosbox.conf."""
        if self.workdir is None:
            self.workdir = pathlib.Path(tempfile.mkdtemp(prefix="cokbox-"))
        self.workdir.mkdir(parents=True, exist_ok=True)
        self.cdrive = self.workdir / "c"
        self.game = self.cdrive / self.profile["dir"]
        self.captures = self.workdir / "capture"
        if self.game.exists():
            shutil.rmtree(self.game)
        (self.game / "SAVE").mkdir(parents=True)
        self.captures.mkdir(exist_ok=True)
        for old in self.captures.glob("*.png"):  # DOSBox-X numbers them up to 999 only
            old.unlink()
        for f in self.assets.iterdir():
            if f.suffix.lower() in self.profile.get("skip", ()):
                continue  # Ghidra's output beside Dark Queen's files
            if f.is_file() and f.name.upper() != self.profile["cfg"]:
                shutil.copyfile(f, self.game / f.name.upper())
            elif f.is_dir() and self.profile.get("tree"):
                shutil.copytree(f, self.game / f.name.upper(), dirs_exist_ok=True)
        if self.cfg is not False and (self.cfg is not None or self.profile["cfg_text"]):
            data = self.krynn_cfg()
            (self.game / self.profile["cfg"]).write_bytes(
                data.encode("latin-1") if isinstance(data, str) else data)
        for s in self.saves:
            s = pathlib.Path(s)
            for f in ([s] if s.is_file() else sorted(s.iterdir())):
                if f.is_file():
                    shutil.copyfile(f, self.game / "SAVE" / f.name.upper())
        (self.cdrive / "HOOK.COM").write_bytes(HOOK_COM)
        for name, data in self.files.items():
            (self.game / name).write_bytes(data)
        conf = {
            "sdl": {"output": "surface", "autolock": "false", "showmenu": "false",
                    "mapperfile": str(self.workdir / "mapper.map")},
            "dosbox": {"machine": MACHINES[self.machine][0], "captures": str(self.captures),
                       "quit warning": "false", "fastbioslogo": "true",
                       "startbanner": "false"},
            "render": {"frameskip": "0"},
            # DOSBox-X ends turbo at a key by default, and the F12 hotkeys
            # (screenshot(), write_paused(), record_sound()) are keys: turbo
            # then lasted until a check's first screenshot.
            "cpu": {"core": "normal", "cputype": "auto", "cycles": self.cycles,
                    "turbo": "true" if self.turbo else "false", "stop turbo on key": "false"},
            "mixer": {"nosound": "false" if self.wav else "true"},
            "dos": {"ems": "false", "xms": "false", "umb": "false"},
        }
        for key, value in self.profile.get("conf", {}).items():
            section, prop = key.split(".", 1)
            conf.setdefault(section, {})[prop] = value
        if self.memsize:
            conf["dosbox"]["memsize"] = str(self.memsize)
        for key, value in self.extra_conf.items():
            section, prop = key.split(".", 1)
            conf.setdefault(section, {})[prop] = value
        text = "".join(f"[{s}]\n" + "".join(f"{k}={v}\n" for k, v in props.items())
                       for s, props in conf.items())
        pad = f" {self.hook_pad:x}" if self.hook_pad else ""
        text += ("[autoexec]\n" + f"mount c \"{self.cdrive}\"\n" + "c:\n" +
                 f"HOOK.COM{pad}\n" + f"cd \\{self.profile['dir']}\n" +
                 "".join(c + "\n" for c in self.pre_commands) +
                 f"{self.profile.get('program', 'START.EXE')} "
                 f"{self.args or self.profile.get('program_args', '')}".rstrip() + "\n" +
                 ("exit\n" if self.exit_after else ""))
        (self.workdir / "dosbox.conf").write_text(text)
        if self.mapper is not None:
            (self.workdir / "mapper.map").write_text(self.mapper)

    def start(self):
        """Start Xvfb and DOSBox-X, and wait for the hook (and, with want_psp,
        for the game's PSP); set the seed and start recording as asked. On
        any failure both are stopped before the error goes on."""
        try:
            return self._start()
        except BaseException:
            self.close()
            raise

    def _start(self):
        for attempt in range(3):
            try:
                self._start_once()
                break
            except BoxError as e:
                # Under a heavy load DOSBox-X's SDL now and then falls back to
                # its offscreen driver: no window shows. Start again.
                if "window" not in str(e) or attempt == 2:
                    raise
                self.log(f"{e}: starting again")
                self.close()
        if self.want_psp is not None and self.psp != self.want_psp:
            pad = self.hook_pad + self.want_psp - self.psp
            if pad < 0:
                raise BoxError(f"the game loads at {self.psp:04x}, above {self.want_psp:04x}")
            self.log(f"PSP {self.psp:04x}: starting again with HOOK.COM {pad:x}")
            self.close()
            self.hook_pad, self._ds = pad, None
            self._start_once()
            if self.psp != self.want_psp:
                raise BoxError(f"the game loads at {self.psp:04x}, not {self.want_psp:04x}")
        if self.seed is not None:
            # At the game's first wait for a key (the title's, or the setup's):
            # after startup's Randomize (3e99:0080), with the game idle.
            self.wait_input()
            self.set_seed(self.seed)
        if self.wav:
            self.record_sound()
        return self

    def _start_once(self):
        with span("boot", "prepare"):
            self.prepare()
        self._born = time.monotonic()
        self._deadline = time.monotonic() + self.timeout
        with span("boot", "Xvfb"):
            self.display_name = self._start_xvfb()
        env = dict(os.environ, DISPLAY=self.display_name, SDL_AUDIODRIVER="dummy")
        env.pop("WAYLAND_DISPLAY", None)
        self._log_file = open(self.workdir / "dosbox.log", "wb")
        self.dosbox = subprocess.Popen(
            ["dosbox-x", *([] if self.mapper is not None else ["-defaultmapper"]),
             "-nopromptfolder", "-fastlaunch", "-nomenu",
             "-conf", str(self.workdir / "dosbox.conf"), "-time-limit", str(int(self.timeout))],
            cwd=self.workdir, env=env, stdin=subprocess.DEVNULL, stdout=self._log_file,
            stderr=subprocess.STDOUT, start_new_session=True)
        _RUNNING.append(self)
        _record_pids(self.dosbox)
        telemetry.box_started(self.dosbox.pid)
        with span("boot", "DOSBox-X to HOOK.COM"):
            self.window = self._until(self._find_window, 90, "DOSBox-X's window")
            self._xdo("windowfocus", "--sync", self.window)
            self.base = self._until(self._find_ram, 90, "the guest's memory")
            self.hook_addr = self._until(self._find_hook, 90, "HOOK.COM")
        self.log(f"display {self.display_name}, ram at {self.base:#x}, hook at {self.hook_addr:#x}")
        if self.want_psp is not None:
            self.ds  # noqa: B018 (finds it)
        if "started" in self.profile:
            self.profile["started"](self)

    def _start_xvfb(self):
        """Start Xvfb; return its display name. On display_number, or the first
        free number of COKBOX_DISPLAYS ("LO-HI"): one is skipped while its lock
        file is there (a killed Xvfb may leave its socket, which the next one
        replaces), a lock whose server is gone is removed first, and a number
        is ours only once the lock names our own Xvfb (two runs may start on
        one together; the loser ends or is killed, and the next is tried).
        Without either Xvfb picks one (-displayfd)."""
        args = ["-screen", "0", "1024x768x24", "-nolisten", "tcp"]
        wanted = os.environ.get("COKBOX_DISPLAYS")
        if self.display_number is not None:
            numbers = [int(self.display_number)]
        elif wanted:
            lo, _, hi = wanted.partition("-")
            numbers = range(int(lo), int(hi or lo) + 1)
        else:
            numbers = None
        if numbers is not None:
            for n in numbers:
                lock = pathlib.Path(f"/tmp/.X{n}-lock")
                _remove_stale_lock(n)
                if lock.exists():
                    continue
                self.xvfb = subprocess.Popen(
                    ["Xvfb", f":{n}", *args], stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL, start_new_session=True)
                _record_pids(self.xvfb)
                end = time.monotonic() + 20
                while self.xvfb.poll() is None and time.monotonic() < end:
                    try:
                        owner = int(lock.read_text().strip())
                    except (OSError, ValueError):
                        owner = None
                    if owner == self.xvfb.pid and os.path.exists(f"/tmp/.X11-unix/X{n}"):
                        return f":{n}"
                    time.sleep(0.05)
                if self.xvfb.poll() is None:
                    os.killpg(self.xvfb.pid, signal.SIGKILL)
                self.xvfb.wait()
            raise BoxError(f"no free X display in {wanted or self.display_number}")
        rfd, wfd = os.pipe()
        self.xvfb = subprocess.Popen(
            ["Xvfb", "-displayfd", str(wfd), *args],
            pass_fds=(wfd,), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            start_new_session=True)
        _record_pids(self.xvfb)
        os.close(wfd)
        number = b""
        with os.fdopen(rfd, "rb") as r:
            while not number.endswith(b"\n"):
                chunk = r.read(1)
                if not chunk:
                    raise BoxError("Xvfb did not start")
                number += chunk
        return ":" + number.decode().strip()

    def __enter__(self):
        return self.start()

    def __exit__(self, *exc):
        self.close()

    def close(self):
        """Stop DOSBox-X and Xvfb (the WAV recording is ended first)."""
        with span("box", "close"):
            self._close()

    def _close(self):
        if self.dosbox and getattr(self, "_born", None) is not None:
            telemetry.box_closed(self.dosbox.pid, f"{self.machine} {self.cycles}"
                                 + (" turbo" if self.turbo else ""), time.monotonic() - self._born)
            self._born = None
        if self.wav and self.dosbox and self.dosbox.poll() is None:
            try:
                self.record_sound()
                time.sleep(0.5)
            except BoxError:
                pass
        for proc in (self.dosbox, self.xvfb):
            if proc and proc.poll() is None:
                try:
                    os.killpg(proc.pid, signal.SIGTERM)
                    proc.wait(5)
                except (ProcessLookupError, subprocess.TimeoutExpired):
                    try:
                        os.killpg(proc.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    proc.wait()
        if self._mem:
            self._mem.close()
            self._mem = None
        if getattr(self, "_log_file", None):
            self._log_file.close()
            self._log_file = None
        if self.wav:
            waves = sorted(self.captures.glob("*.wav"))
            if waves:
                shutil.copyfile(waves[-1], self.wav)
        if self in _RUNNING:
            _RUNNING.remove(self)
        if self._own_workdir and self.workdir is not None and self.workdir.exists():
            shutil.rmtree(self.workdir, ignore_errors=True)

    @property
    def running(self):
        return self.dosbox is not None and self.dosbox.poll() is None

    def _until(self, probe, seconds, what, interval=0.05):
        with span("wait", what):
            return self._until_span(probe, seconds, what, interval)

    def _until_span(self, probe, seconds, what, interval):
        end = min(time.monotonic() + seconds, self._deadline or float("inf"))
        while True:
            if self.dosbox is not None and self.dosbox.poll() is not None:
                raise BoxError(f"DOSBox-X ended (status {self.dosbox.returncode}) waiting for {what}")
            value = probe()
            if value is not None and value is not False:
                return value
            if time.monotonic() > end:
                raise BoxError(f"timed out waiting for {what}")
            time.sleep(interval)

    def _xdo(self, *args):
        env = dict(os.environ, DISPLAY=self.display_name)
        return subprocess.run(["xdotool", *map(str, args)], env=env, capture_output=True,
                              text=True, timeout=20).stdout

    def _find_window(self):
        out = self._xdo("search", "--name", "^DOSBox-X").split()
        return out[0] if out else None

    def _find_ram(self):
        pid = self.dosbox.pid
        try:
            maps = pathlib.Path(f"/proc/{pid}/maps").read_text().splitlines()
            mem = open(f"/proc/{pid}/mem", "r+b", buffering=0)
        except OSError:
            return None
        for line in maps:
            fields = line.split()
            lo, hi = (int(v, 16) for v in fields[0].split("-"))
            if not fields[1].startswith("rw") or not 0x100000 <= hi - lo <= 1 << 30 or \
                    len(fields) > 5 and fields[5].startswith("/"):
                continue
            try:
                mem.seek(lo)
                data = mem.read(hi - lo)
            except OSError:
                continue
            # The keyboard buffer's start and end, 0040:0080 and 0082, and the
            # interrupt table's vectors in the BIOS's segment.
            for m in re.finditer(b"\x1e\x00\x3e\x00", data):
                off = m.start() - 0x480
                if off < 0 or (lo + off) % 16:
                    continue
                segs = struct.unpack_from("<32H", data, off)[1::2]
                if sum(1 for s in segs if s == 0xF000) >= 8:
                    self._mem = mem
                    return lo + off
        mem.close()
        return None

    def _find_hook(self):
        data = self.read(0, 0xA0000)
        for m in re.finditer(re.escape(HOOK_SIGNATURE), data):
            if m.start() % 16 == 0:
                return m.start()
        return None

    # -------------------------------------------------- memory

    def read(self, addr, size):
        """SIZE bytes of the guest's memory from linear address ADDR. BoxError (_gone) once DOSBox-X has ended."""
        try:
            self._mem.seek(self.base + addr)
            data = self._mem.read(size)
        except OSError as e:
            raise self._gone(e) from e
        if len(data) != size:
            raise self._gone(f"{len(data)} bytes read of {size}")
        return data

    def _gone(self, why):
        """The error for a read of the guest's memory after DOSBox-X ended (the read fails with EIO or comes back short):
        DOSBox-X's status, and the time limit the box was given. -time-limit counts the game's seconds (PIC ticks), not the
        host's: a turbo box reaches TIMEOUT several times faster (60 game seconds in about 8 host seconds, measured 2026-12-07),
        so a flow left waiting for a trap the game never reaches ends there, status 0, with no quit to DOS."""
        status = self.dosbox.poll() if self.dosbox is not None else None
        if status is None and self.dosbox is not None:
            try:
                status = self.dosbox.wait(2)
            except subprocess.TimeoutExpired:
                status = None
        state = "still running" if status is None else f"ended, status {status}"
        return BoxError(f"the guest's memory cannot be read ({why}); DOSBox-X {state}; its -time-limit is {int(self.timeout)} "
                        f"s of the game's time{', turbo' if self.turbo else ''} (a wait for a trap the game never reaches "
                        f"ends there)")

    def write(self, addr, data):
        self._mem.seek(self.base + addr)
        self._mem.write(bytes(data))

    def byte(self, addr):
        return self.read(addr, 1)[0]

    def word(self, addr):
        return struct.unpack("<H", self.read(addr, 2))[0]

    def dword(self, addr):
        return struct.unpack("<I", self.read(addr, 4))[0]

    def hook(self, field):
        return self.word(self.hook_addr + HOOK_FIELDS[field])

    def hook_state(self):
        return {name: self.hook(name) for name in HOOK_FIELDS}

    def find_ds(self):
        """The game's data segment, by the signature of its first bytes."""
        data = self.read(0, 0xA0000)
        for m in re.finditer(re.escape(self._ds_sig[:16]), data):
            start = m.start() - self._ds_sig_at
            if start % 16 == 0 and data[m.start():m.start() + 64] == self._ds_sig:
                seg = start // 16
                psp = seg - self.ds_from_psp
                if self.read(psp * 16, 2) == b"\xcd\x20":
                    return seg
        return None

    @property
    def ds(self):
        if self._ds is None:
            self._ds = self._until(self.find_ds, 60, "the game's data segment")
            self.log(f"DS {self._ds:04x}, PSP {self._ds - self.ds_from_psp:04x}")
        return self._ds

    @property
    def psp(self):
        return self.ds - self.ds_from_psp

    def ds_read(self, off, size):
        return self.read(self.ds * 16 + off, size)

    def ds_write(self, off, data):
        self.write(self.ds * 16 + off, data)

    def ds_byte(self, off):
        return self.ds_read(off, 1)[0]

    def ds_word(self, off):
        return struct.unpack("<H", self.ds_read(off, 2))[0]

    def ds_dword(self, off):
        return struct.unpack("<I", self.ds_read(off, 4))[0]

    def far(self, ptr_addr):
        """The linear address a far pointer at linear PTR_ADDR holds (None if nil)."""
        off, seg = struct.unpack("<HH", self.read(ptr_addr, 4))
        return None if off == seg == 0 else seg * 16 + off

    def find_text(self, hint, row=0, col=0):
        """The host address of the 80-column text screen, found by HINT (a
        string shown at ROW, COL; the attribute bytes between its characters
        may be anything): DOSBox-X keeps video memory outside the guest's RAM
        block, so B800:0000 is not readable through read(). None if not found.
        A CGA's or Tandy's memory holds character and attribute in turn;
        DOSBox-X keeps an svga_s3's spread out, character and attribute then six
        bytes more (planes), which text_rows then reads (self.text_stride, 2, 4
        or 8)."""
        pid = self.dosbox.pid
        for stride in (2, 4, 8):
            pattern = b"".join(re.escape(bytes([ord(c)])) + b"." * (stride - 1) for c in hint)
            for line in pathlib.Path(f"/proc/{pid}/maps").read_text().splitlines():
                fields = line.split()
                lo, hi = (int(v, 16) for v in fields[0].split("-"))
                if not fields[1].startswith("rw") or hi - lo > 1 << 30 or \
                        len(fields) > 5 and fields[5].startswith("/"):
                    continue
                try:
                    self._mem.seek(lo)
                    data = self._mem.read(hi - lo)
                except OSError:
                    continue
                for m in re.finditer(pattern, data, re.DOTALL):
                    start = lo + m.start() - (row * 80 + col) * stride
                    if start >= lo and (start - self.base) % 2 == 0:
                        self.text_stride = stride
                        return start
        return None

    text_stride = 2

    def text_rows(self, address):
        """The 25 rows of the 80-column text screen at host ADDRESS (from
        find_text): (characters, attributes) each."""
        k = self.text_stride
        self._mem.seek(address)
        raw = self._mem.read(2000 * k)
        return [(raw[r * 80 * k:(r + 1) * 80 * k:k].decode("cp437"),
                 raw[r * 80 * k + 1:(r + 1) * 80 * k:k]) for r in range(25)]

    def vram(self):
        """The Tandy's 320x200 16-colour screen (BIOS mode 9, 0040:0049) as
        its 32K of video memory, read from the guest's RAM, where DOSBox-X
        keeps a Tandy's: 0x80000 and 16K a page, the CRT's page in the BIOS's
        copy of the page register (0040:008a, bits 0-2; a 32K mode's two from
        the even one), 0x98000 for the game's. Microseconds, where a
        screenshot takes 50 ms or more (much more on a loaded host); the same
        pixels (tandy_screen) as long as the palette registers are as the
        BIOS set them, as the game leaves them. None in another machine or
        mode, whose video memory DOSBox-X keeps outside the guest's RAM."""
        if self.machine != "tandy" or self.byte(0x449) != 9:
            return None
        return self.read(0x80000 + (self.byte(0x48A) & 6) * 0x4000, 0x8000)

    def set_seed(self, seed):
        """Set Turbo Pascal's RandSeed (DS:43ae; the game's, GAMES)."""
        self.ds_write(self.profile["randseed"], struct.pack("<I", seed & 0xFFFFFFFF))

    def to_ghidra(self, seg, off):
        """A real CS:IP in the game's root image as START_FULL.EXE's (load segment
        0x1000), or None when it lies outside (an overlay's buffer, DOS, the BIOS)."""
        load = self.psp + 0x10
        # The root image below the overlays (ovrmerge; dqkmerge's map).
        if load <= seg < load + self.profile.get("root_paras", 0x0F48):
            return seg - load + 0x1000, off
        return None

    def locate(self, seg, off, exe=None):
        """Where real code SEG:OFF is in START_FULL.EXE (`make merged`), as a
        Ghidra (seg, off), found by the bytes from there on (an overlay's
        code moves with its buffer); None if not found or not unique."""
        exe = pathlib.Path(exe or ROOT / self.profile["merged"])
        if not hasattr(self, "_exe"):
            self._exe = exe.read_bytes()
        data = self._exe
        hdr = struct.unpack_from("<H", data, 8)[0] * 16
        for start, size in ((0, 12), (0, 20), (-8, 24)):
            if off + start < 0:
                continue
            probe = self.read(seg * 16 + off + start, size)
            hits = [m.start() - start for m in re.finditer(re.escape(probe), data)
                    if (m.start() - start - hdr - off) % 16 == 0]
            if len(hits) == 1:
                return 0x1000 + (hits[0] - hdr - off) // 16, off
        return None

    def where(self):
        """Where the game waits for a key, as Ghidra addresses: the return
        addresses of a ReadKey waiting (Crt's, then its callers' frames), or
        the call site of the last KeyPressed that found no key, and its
        callers'; "?SEG:OFF" for a real address not found. The frames are
        read as the game runs: a hint, now and then from another call."""
        if self.hook("waiting"):
            sites = self.caller_chain()[1:]
        elif self.profile.get("c_frames"):
            sites = self.frames(self.hook("pollss"), self.hook("pollbp"), 4)
        else:
            sites = [(self.hook("pollcs"), self.hook("pollip"))] + self.frames(
                self.hook("pollss"), self.hook("pollbp"), 3)
        out = []
        for real in sites:
            at = self.to_ghidra(*real) or self.locate(*real)
            out.append("%04x:%04x" % at if at else "?%04x:%04x" % real)
            if at and at[0] == 0x1000:  # main's loop: the outermost
                break
        return out

    def frames(self, ss, bp, depth=6):
        """Return addresses up the BP chain from SS:BP (far calls assumed)."""
        chain = []
        for _ in range(depth):
            if bp == 0:
                break
            up, ip, cs = struct.unpack("<HHH", self.read(ss * 16 + bp, 6))
            chain.append((cs, ip))
            if up <= bp:  # the outermost frame (main's BP is 0, or garbage)
                break
            bp = up
        return chain

    def caller_chain(self, depth=6):
        """The return addresses of the game's last key read: Crt's ReadKey's,
        its caller's, then the BP frames', as real (seg, off) pairs."""
        st = self.hook_state()
        sp = st["ss"] * 16 + st["sp"]
        if self.profile.get("c_frames"):  # the key routine's own frame
            return [(st["retcs"], st["retip"])] + self.frames(st["ss"], st["bp"], depth)
        return ([(st["retcs"], st["retip"])] +
                [struct.unpack("<HH", self.read(sp + 6, 4))[::-1]] +
                self.frames(st["ss"], st["bp"], depth))

    # -------------------------------------------------- keys

    def buffer(self):
        """The keys waiting in the BIOS's buffer, as words."""
        head, tail = self.word(0x41A), self.word(0x41C)
        start, end = self.word(0x480), self.word(0x482)
        keys = []
        while head != tail:
            keys.append(self.word(0x400 + head))
            head = head + 2 if head + 2 < end else start
        return keys

    def push_key(self, word):
        """Put one key in the BIOS's buffer (False if it is full)."""
        tail = self.word(0x41C)
        start, end = self.word(0x480), self.word(0x482)
        nxt = tail + 2 if tail + 2 < end else start
        if nxt == self.word(0x41A):
            return False
        self.write(0x400 + tail, struct.pack("<H", word))
        self.write(0x41C, struct.pack("<H", nxt))
        return True

    # Polls of KeyPressed that are not a wait: the flush (1614:045c) and the
    # key read's look before its ReadKey (1614:025b); their return addresses.
    NOT_WAITS = ((0x1614, 0x0467), (0x1614, 0x026C))
    # KeyPressed's callers that poll once and go on, never waiting: the
    # computer's turn's look for Space (3afb:1200, the call at 120a), by
    # their return addresses (an overlay's offset is kept wherever it lies).
    NOT_WAIT_CALLERS = ((0x3AFB, 0x120F),)

    def from_ghidra(self, seg, off):
        """START_FULL.EXE's SEG:OFF in the game's root image as a real one."""
        return seg - 0x1000 + self.psp + 0x10, off

    def waiting(self, reads_only=False):
        """True when the game waits for a key with none in the buffer: in
        ReadKey, or (unless READS_ONLY) polling KeyPressed (1614:03c2's
        "key pending", a menu's or the title's wait) in three samples
        running, not a flush. Not two: a burst of polls that is no wait (7 ms
        of them before a battle's first turn, measured) is passed by one
        sample in it and the next after it (d_altq, one run in four)."""
        if self.buffer():
            return False
        if self.hook("waiting"):
            return True
        if reads_only:
            return False
        polls = self.hook("polls")
        site = (self.hook("pollcs"), self.hook("pollip"))
        flushes = [self.from_ghidra(*a) for a in self.profile.get("not_waits", self.NOT_WAITS)]
        advancing = polls != self._last_polls and site not in flushes and \
            not self._polled_by_non_waiter()
        self._last_polls = polls
        self._streak = self._streak + 1 if advancing else 0
        return self._streak >= 3

    def _polled_by_non_waiter(self):
        """True when the last poll's caller is one of NOT_WAIT_CALLERS."""
        frames = self.frames(self.hook("pollss"), self.hook("pollbp"), 1)
        if not frames:
            return False
        cs, ip = frames[0]
        for seg, off in self.profile.get("not_wait_callers", self.NOT_WAIT_CALLERS):
            if ip == off and self.read(cs * 16 + ip, 8) == self._exe_bytes(seg, off, 8):
                return True
        return False

    def _exe_bytes(self, seg, off, size):
        """SIZE bytes of START_FULL.EXE (`make merged`) at Ghidra SEG:OFF."""
        if not hasattr(self, "_exe"):
            self._exe = (ROOT / self.profile["merged"]).read_bytes()
        hdr = struct.unpack_from("<H", self._exe, 8)[0] * 16
        start = hdr + (seg - 0x1000) * 16 + off
        return self._exe[start:start + size]

    def wait_input(self, reads_only=False, seconds=120, settle=0.0):
        """Wait until the game waits for a key (see waiting); then up to
        SETTLE seconds more, for the screen to be drawn (see settle). A game
        that polls the keyboard all the time (GAMES' polls_always, Dark
        Queen's: its logo, title and menus loop on INT 16h function 1 as
        they animate) waits once its screen has settled (settled)."""
        if self.profile.get("polls_always"):
            # Settled less than a second ago, with no key read since: still.
            if self._quiet is None or self._quiet[0] != self.hook("reads") or \
                    time.monotonic() - self._quiet[1] > 1.0:
                self.settled(tolerance=self.profile.get("settle_tolerance", 0),
                             seconds=seconds)
            return
        self._last_polls = self.hook("polls")
        self._streak = 0
        self._until(lambda: self.waiting(reads_only), seconds, "the game to wait for a key", 0.03)
        if settle:
            self.settle(settle)

    def settled(self, quiet=0.5, tolerance=0, seconds=120):
        """The screen once it has settled: two screenshots QUIET seconds of
        the game's time apart (settle) differing in TOLERANCE pixels or
        fewer. Returns the last screenshot; BoxError after SECONDS."""
        end = time.monotonic() + seconds
        last = self.screenshot()
        while True:
            self.settle(quiet)
            shot = self.screenshot()
            if (shot.width, shot.height) == (last.width, last.height) and \
                    shot.diff(last)[0] <= tolerance:
                self._quiet = (self.hook("reads"), time.monotonic())
                return shot
            if time.monotonic() > end:
                raise BoxError(f"the screen did not settle in {seconds} s")
            last = shot

    def ticks(self):
        """The BIOS's clock (0040:006c), 18.2 a second of the game's time."""
        return self.dword(0x46C)

    def settle(self, seconds):
        """Wait SECONDS of the game's time (by the BIOS's clock), for the
        screen to be drawn: at a box's cycles about as long by the host's,
        longer when a loaded host makes it late (twice at most), with turbo
        a fraction. The checks' settles were sleeps of SECONDS until
        2026-10-21, the game's time then the host's at the cycles: the same
        wait, now short in turbo. Not "until the screen is still": in a
        battle the game shows a text for its delay, polling the keyboard
        and drawing nothing for more than half a second (d_altq read its
        records before the hit with that). COKBOX_SETTLE=fixed sleeps
        SECONDS by the host's clock, as before, for comparing."""
        if os.environ.get("COKBOX_SETTLE") == "fixed":
            with span("sleep", "settle"):
                time.sleep(seconds)
            return
        need = seconds * 18.2065
        end = time.monotonic() + 2 * seconds
        with span("sleep", "settle (game time)"):
            since = self.ticks()
            while time.monotonic() < end:
                now = self.ticks()
                if now < since:  # midnight's wrap
                    since = now
                if now - since >= need:
                    return
                time.sleep(0.01)

    def key(self, word, reads_only=False, seconds=120):
        """Type one key (a BIOS word or a character) as the game next waits
        for one, and wait for it to be taken from the buffer."""
        if isinstance(word, str):
            word = key_word(word)
        self.wait_input(reads_only, seconds)
        self.push_key(word)
        try:
            self._until(lambda: not self.buffer(), seconds, "the game to take the key", 0.01)
        except (OSError, BoxError):
            # A key that quits to DOS: DOSBox-X may be gone (its memory with
            # it) before the buffer is seen empty.
            if self.dosbox is not None and (self.dosbox.poll() is not None or
                                            self._exiting()):
                return
            raise

    def _exiting(self):
        """DOSBox-X ends within a few seconds (after the game quit to DOS)."""
        try:
            self.dosbox.wait(5)
            return True
        except subprocess.TimeoutExpired:
            return False

    def keys(self, text, seconds=120, shots=None):
        """Type eclplay-style KEYS (see parse_keys) one at a time as the game
        waits for them, in ReadKey or polling KeyPressed (so a key ends the
        title's waits too, as `\\k` does in eclplay). Screenshots (\\sNAME.)
        are saved in SHOTS (a directory)."""
        for item in parse_keys(text):
            kind = item[0]
            if kind == "key":
                self.key(item[1], seconds=seconds)
            elif kind == "poll":
                pass
            elif kind == "ahead":
                for w in item[1]:
                    self.push_key(w)
            elif kind == "pause":
                with span("sleep", "\\p pause"):
                    time.sleep(item[1] / 100)
            elif kind == "timeout":
                raise BoxError("\\t: let a timed menu run out with a pause, \\pN.")
            elif kind == "shot":
                self.wait_input(seconds=seconds, settle=0.5)
                self.screenshot(pathlib.Path(shots or self.workdir) / f"{item[1]}.png")

    def press(self, *keys):
        """Press keys through X (xdotool key names, e.g. 'ctrl+Pause'), for
        what only the BIOS's keyboard handler sees."""
        with span("x", "press"):
            self._xdo("windowfocus", "--sync", self.window)
            self._xdo("key", "--delay", "80", *keys)

    def click(self, x, y, wait=0.6):
        """Click the left button at the 320x200 screen's pixel x, y (the
        window shows it doubled): the box must have started with
        extra_conf={"sdl.mouse_emulation": "always"}, so that DOSBox-X's
        mouse follows the host's without a capture."""
        with span("x", "click"):
            self._xdo("windowfocus", "--sync", self.window)
            self._xdo("mousemove", "--window", self.window, 2 * x, 2 * y)
            time.sleep(wait)
            self._xdo("click", "1")
            time.sleep(wait)

    def hold(self, x, y, to_x, to_y, seconds, wait=0.6):
        """Press the left button at x, y as click does, move to to_x, to_y with
        it down, keep it there for SECONDS and let it go."""
        with span("x", "hold"):
            self._xdo("windowfocus", "--sync", self.window)
            self._xdo("mousemove", "--window", self.window, 2 * x, 2 * y)
            time.sleep(wait)
            self._xdo("mousedown", "1")
            if (to_x, to_y) != (x, y):
                time.sleep(wait)
                self._xdo("mousemove", "--window", self.window, 2 * to_x, 2 * to_y)
            time.sleep(seconds)
            self._xdo("mouseup", "1")
            time.sleep(wait)

    # -------------------------------------------------- screen and sound

    def _hotkey(self, key):
        self._xdo("windowfocus", "--sync", self.window)
        self._xdo("keydown", "F12", "key", key, "keyup", "F12")

    def write_paused(self, writes):
        """WRITES [(linear address, bytes)] made with the emulation paused
        (F12+Pause, until the window's title says PAUSED, then again): its CPU
        then stands between two instructions. Code it is running is safe to
        change only so: written while it runs, an instruction of two bytes
        may be fetched half old, half new (the old EB FE spin's EB with the
        routine's second byte, a jump into another routine)."""
        with span("pause", "write paused"):
            self._write_paused(writes)

    def _write_paused(self, writes):
        def title():
            return str(self._xdo("getwindowname", self.window))

        self._hotkey("Pause")
        self._until(lambda: "PAUSED" in title(), 30, "the emulation to pause", 0.02)
        try:
            for addr, data in writes:
                self.write(addr, data)
        finally:
            self._hotkey("Pause")
            self._until(lambda: "PAUSED" not in title(), 30, "the emulation to go on", 0.02)

    def screenshot(self, path=None, size=None):
        """Take DOSBox-X's screenshot and return it as a Screen; with PATH, keep
        the PNG there too."""
        with span("screenshot"):
            return self._screenshot(path, size)

    def _screenshot(self, path, size):
        before = set(self.captures.glob("*.png"))
        self._hotkey("p")
        new = self._until(lambda: (set(self.captures.glob("*.png")) - before) or None, 10,
                          "the screenshot")
        png = sorted(new)[-1]
        self._until(lambda: _complete_png(png), 30, "the screenshot to be written")
        self._shots += 1
        if path:
            pathlib.Path(path).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(png, path)
        # The same file as the last one's (a still screen, as settled waits for): read once.
        data = png.read_bytes()
        if self._read is None or self._read[:2] != (data, size):
            self._read = data, size, (RGBScreen if self.profile.get("rgb") else Screen).load(png, size)
        screen = copy.copy(self._read[2])
        png.unlink()  # DOSBox-X stops at start_999.png: keep the directory empty
        return screen

    def record_sound(self):
        """Start or stop DOSBox-X's WAV recording (F12+W)."""
        self._hotkey("w")

    def wait_exit(self, seconds=60):
        """Wait for DOSBox-X to end (the game quit to DOS and `exit` ran)."""
        end = time.monotonic() + seconds
        with span("wait", "DOSBox-X to end"):
            while self.running and time.monotonic() < end:
                time.sleep(0.1)
        return not self.running


def _remove_stale_lock(n):
    """Remove X display N's lock file (and socket) when the server it names is
    gone (killed hard, its lock left behind)."""
    lock = pathlib.Path(f"/tmp/.X{n}-lock")
    try:
        pid = int(lock.read_text().strip())
    except (OSError, ValueError):
        return
    if not pathlib.Path(f"/proc/{pid}").exists():
        try:
            lock.unlink()
            pathlib.Path(f"/tmp/.X11-unix/X{n}").unlink(missing_ok=True)
        except OSError:
            pass


def _complete_png(path):
    try:
        return path.read_bytes().endswith(b"IEND\xaeB`\x82")
    except OSError:
        return False


_RUNNING = []


def _cleanup(*_):
    for box in list(_RUNNING):
        box.close()


# The port's runs and builds that a check makes (and waits for) run niced
# below the boxes, whose games run in real time beside them, so that a burst
# of them (frames_at's four eclplays, a patched build's compiles, in each of
# the checks side by side) does not make a box late: a box starved of the
# CPU misses screens and waits (on a loaded host a check then differed, a
# different one each run). A command's prefix.
BELOW_BOXES = ["nice", "-n", "19"]


def _record_pids(*procs):
    """Append the processes' pids to COKBOX_PIDFILE (run_all's), so that a
    check killed for its time can have them killed too (they run in their
    own sessions)."""
    path = os.environ.get("COKBOX_PIDFILE")
    if path:
        with open(path, "a") as f:
            f.write("".join(f"{p.pid}\n" for p in procs if p is not None))


atexit.register(_cleanup)
# Ended by a signal: the boxes closed, and an exit status that is not 0 or 1
# (which the checks keep for agrees and differs).
for _sig in (signal.SIGTERM, signal.SIGHUP):
    signal.signal(_sig, lambda n, f: (_cleanup(), sys.exit(128 + n)))


# ---------------------------------------------------------------- command line

def eclplay(keys, out, assets=None, machine="tandy", saves=(), args=(), shots=True,
            start_menu=True, block=None, binary=None):
    """Run eclplay with KEYS, as the Box would run the game: --start-menu
    (unless START_MENU is false: ARGS then say where to start, and BLOCK the
    ECL block, after the assets), a KRYNN.CFG for MACHINE, SAVES copied into
    OUT/saves (its --saves); BINARY another eclplay than ECLPLAY. Returns
    (stdout, saves directory, the shots' paths in order)."""
    out = pathlib.Path(out)
    out.mkdir(parents=True, exist_ok=True)
    shot_dir, save_dir = out / "shots", out / "saves"
    for d in (shot_dir, save_dir):
        if d.exists():
            shutil.rmtree(d)
        d.mkdir()
    for s in saves:
        s = pathlib.Path(s)
        for f in ([s] if s.is_file() else sorted(s.iterdir())):
            if f.is_file():
                shutil.copyfile(f, save_dir / f.name.upper())
    assets = pathlib.Path(assets or ROOT / "COKAssets")
    cfg = out / "krynn.cfg"
    cfg.write_bytes(krynn_cfg(MACHINES[machine][1]).encode())
    with span("port", "eclplay"):
        result = subprocess.run(
            [*BELOW_BOXES, str(binary or ECLPLAY), *(["--start-menu"] if start_menu else []),
             "--config", str(cfg), "--saves",
             str(save_dir), *(["--shots", str(shot_dir)] if shots else []), *map(str, args),
             "--keys", keys, str(assets), *([str(block)] if block is not None else [])],
            check=False, capture_output=True, text=True, timeout=600)
    # By number: eclplay names them %03u, so 1000.bmp follows 999.bmp.
    return result.stdout, save_dir, sorted(shot_dir.glob("*.bmp"), key=lambda p: int(p.stem))


def eclplay_shots(assets, machine, keys, out):
    """eclplay --start-menu's shots for KEYS in MACHINE's display mode."""
    return eclplay(keys, out, assets=assets, machine=machine)[2]


def selftest(args):
    """Boot the game to the title's menu; compare the SSI picture the title
    shows first, and the menu, with eclplay's frames."""
    work = pathlib.Path(args.workdir or tempfile.mkdtemp(prefix="cokbox-selftest-"))
    work.mkdir(parents=True, exist_ok=True)
    assets = pathlib.Path(args.assets or ROOT / "COKAssets")
    if not (ROOT / "build/eclplay").exists():
        raise BoxError("build/eclplay is missing: run make first")
    # eclplay's shots at its key reads: the title's flush reading the key that
    # ended its first wait (the SSI picture), then the menu.
    ssi, menu = eclplay_shots(assets, args.machine, "\\w2.\\k\\r", work / "eclplay")[:2]
    expected = {"ssi": ssi, "menu": menu}
    shown = {}
    with Box(workdir=work / "box", assets=assets, machine=args.machine,
             verbose=args.verbose, timeout=args.timeout) as box:
        box.wait_input(settle=0.5)
        shown["ssi"] = box.screenshot(work / "dosbox-ssi.png")
        vram = {"ssi": box.vram()}
        box.key(" ")
        box.wait_input(settle=1.0)
        shown["menu"] = box.screenshot(work / "dosbox-menu.png")
        vram["menu"] = box.vram()
        print(f"DS {box.ds:04x}, PSP {box.psp:04x}; the menu waits at {box.where()}")
    status = 0
    # The Tandy's screens read from its video memory (Box.vram, for
    # d_lib.burst) as the screenshots show them.
    for name, data in vram.items() if args.machine == "tandy" else ():
        count, area = tandy_screen(data).diff(shown[name]) if data else (None, None)
        if count != 0:
            status = 1
        print(f"{name}: video memory, {count} pixels differ from the screenshot" +
              (f" in {area}" if area else ""))
    for name, path in expected.items():
        want = Screen.load(path)
        count, area = shown[name].diff(want)
        if count:
            shown[name].save_png(work / f"diff-{name}.png", highlight=want)
            status = 1
        print(f"{name} ({args.machine}): {count} pixels differ from eclplay's "
              f"{path.parent.name}/{path.name}" + (f" in {area}" if area else ""))
    nasm = shutil.which("nasm")
    if nasm:  # HOOK_COM is hook.asm's
        built = work / "HOOK.COM"
        subprocess.run([nasm, "-f", "bin", "-o", str(built), str(HERE / "hook.asm")], check=True)
        if built.read_bytes() != HOOK_COM:
            print("HOOK_COM is not hook.asm assembled: update it")
            status = 1
    if args.workdir is None and status == 0:
        shutil.rmtree(work, ignore_errors=True)
    else:
        print(f"files in {work}")
    return status


def run(args):
    box = Box(workdir=args.workdir, assets=args.assets, machine=args.machine,
              display=args.display, sound=args.sound, saves=args.saves or (), args=args.args,
              cycles=args.cycles, turbo=args.turbo, timeout=args.timeout, verbose=args.verbose,
              wav=args.wav, game=args.game)
    with box:
        if args.seed is not None:
            box.wait_input()
            box.set_seed(args.seed)
        box.keys(args.keys or "", shots=args.shots)
        if args.shots:
            box.wait_input(settle=0.5)
            box.screenshot(pathlib.Path(args.shots) / "final.png")
        for spec in args.dump or ():
            off, size = (int(v, 16) for v in spec.split(","))
            print(f"DS:{off:04x}", box.ds_read(off, size).hex(" "))
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = parser.add_subparsers(dest="command", required=True)
    for name in ("run", "selftest"):
        p = sub.add_parser(name)
        p.add_argument("--assets")
        p.add_argument("--workdir")
        p.add_argument("--machine", default="tandy" if name == "selftest" else None,
                       choices=sorted(MACHINES), help="default: tandy (the game's: vga for dark-queen)")
        p.add_argument("--timeout", type=float, default=600)
        p.add_argument("--verbose", "-v", action="store_true")
        if name == "run":
            p.add_argument("--game", default="champions", choices=sorted(GAMES),
                           help="the game to run (default champions)")
            p.add_argument("--display", help="KRYNN.CFG's first line (default: the machine's)")
            p.add_argument("--sound", default="S")
            p.add_argument("--saves", action="append", help="saved games to copy into C:\\COK\\SAVE")
            p.add_argument("--args", default="", help="START.EXE's arguments")
            p.add_argument("--cycles", default="fixed 20000")
            p.add_argument("--turbo", action="store_true")
            p.add_argument("--seed", type=int)
            p.add_argument("--keys", help="eclplay's key escapes, plus \\sNAME. for a screenshot")
            p.add_argument("--shots", help="directory for screenshots")
            p.add_argument("--wav")
            p.add_argument("--dump", action="append", help="OFF,SIZE (hex) of DS to print at the end")
    args = parser.parse_args(argv)
    try:
        return {"run": run, "selftest": selftest}[args.command](args)
    except BoxError as e:
        print(f"cokbox: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
