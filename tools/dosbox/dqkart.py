#!/usr/bin/env python3
"""INSTALL.EXE's art converter run in DOSBox-X (stdlib only), for checks of the
port's converter (tests/test_ega.c, src/ega.c; dqk_art.py).

INSTALL.EXE turns the VGA .TLB libraries of DQKAssets/DISK1..3 into EGA or
Tandy ones when the game is installed. converter() makes a copy of the
installer whose main only calls its converter (0899:1616) on C:\\DQK's three
folders, and whose progress bar answers 0 (go on). convert() runs that copy
in a box of its own: the game's folder is copied into the box's work folder,
so DQKAssets itself is never written, and the box's C:\\DQK, converted in
place, is copied to OUT. The box goes on to the game afterwards: it is closed.

    from dqkart import convert
    convert("ega", OUT, display_number)     # OUT/DISK1/ALWAYS.TLB, ... as the installer writes them

Traps (measured): DOSBox-X makes CONV.BAD before it looks at the condition,
so its size tells (0 bytes is good); a broken library does not fail, the
installer never returns, so no CONV.OK within 60 seconds is the failure;
Box.start() returns before the converter is done.
"""
import pathlib
import shutil
import struct
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import cokbox  # noqa: E402

ROOT = cokbox.ROOT
ASSETS = ROOT / "DQKAssets"
# INSTALL.EXE's addresses as SEG:OFF in its image: main (01f2:000c) calls the
# converter; the progress bar (0223:0b77) is answered 0; the converter (0899:1616)
# takes (mode, the three patterns' far pointers, an error buffer, its length).
MAIN = (0x01F2, 0x000C)
BAR = (0x0223, 0x0B77)
CONVERTER = (0x0899, 0x1616)
MAIN_CODE = bytes.fromhex("558bec83ec02")   # push bp; mov bp,sp; sub sp,2
BAR_CODE = bytes.fromhex("558bec83ec0a")
PATTERNS = [f"C:\\DQK\\DISK{n}\\*.TLB" for n in (1, 2, 3)]
MODES = {"ega": 0x00, "tandy": 0xFF}
WAIT = 60  # seconds for the converter to finish (CONV.OK)


class ConvertError(cokbox.BoxError):
    """The converter did not convert: it answered an error, or never returned."""


def converter(exe, mode):
    """INSTALL.EXE's bytes (EXE) as a program that only converts: mode 0 EGA,
    0xff the Tandy's (through EGA, as a fresh Tandy install does)."""
    assert mode in (0x00, 0xFF), f"mode {mode:#x}: 0 (EGA) or 0xff (Tandy)"
    d = bytearray(exe)
    count, = struct.unpack_from("<H", d, 6)
    reloc_table, = struct.unpack_from("<H", d, 0x18)
    header, = struct.unpack_from("<H", d, 8)
    header *= 16
    main = header + MAIN[0] * 16 + MAIN[1]
    bar = header + BAR[0] * 16 + BAR[1]
    # Another version of the installer: report it, do not search for the routine.
    assert d[main:main + 6] == MAIN_CODE, "INSTALL.EXE's main is not where 55a3 finds it: another version"
    assert d[bar:bar + 6] == BAR_CODE, "INSTALL.EXE's progress bar is not where 55a3 finds it: another version"
    names = [p.encode("latin-1") + b"\0" for p in PATTERNS]

    def stub(at):
        """The code at offset AT of main's segment, and its length: the names' far
        pointers pushed, the 80-byte error buffer, the call, then exit with its answer."""
        code = b""
        offsets = []
        for s in names:
            offsets.append(at)
            at += len(s)
        for x in reversed(offsets):           # push cs; push the name's offset
            code += b"\x0e\xb8" + struct.pack("<H", x) + b"\x50"
        code += bytes.fromhex("8bf4")          # mov si,sp: the list of pointers
        code += bytes.fromhex("83ec50")        # sub sp,80: the error buffer
        code += bytes.fromhex("8bfc")          # mov di,sp
        code += bytes.fromhex("c60500")        # mov byte [di],0
        code += b"\xb8" + struct.pack("<H", 100) + b"\x50"             # push 100
        code += b"\x16\x57\x16\x56"            # push ss:di; push ss:si
        code += b"\xb8\x03\x00\x50"            # push 3 (the patterns)
        code += b"\xb8" + struct.pack("<H", mode) + b"\x50"             # push mode
        code += b"\x9a" + struct.pack("<H", CONVERTER[1])              # call far 0899:1616
        seg = len(code)                        # where the call's segment word is
        code += struct.pack("<H", CONVERTER[0])
        code += bytes.fromhex("b44c") + b"\xcd\x21"  # mov ah,4ch; int 21h: exit with AL
        return code, seg

    size = len(stub(0)[0])
    code, seg = stub(MAIN[1] + size)
    body = code + b"".join(names)
    assert MAIN[1] + len(body) <= 0x10000
    d[main:main + len(body)] = body
    d[bar:bar + 3] = b"\x32\xc0\xcb"            # xor al,al; retf: go on
    # Relocations inside the overwritten code are dropped; one is added for the call's
    # segment word (a word at main's segment, offset MAIN[1] + seg).
    keep = []
    for i in range(count):
        entry = bytes(exe[reloc_table + 4 * i:reloc_table + 4 * i + 4])
        off, seg_ = struct.unpack("<HH", entry)
        at = header + seg_ * 16 + off  # the relocated word's place in the image
        if main - 1 <= at < main + len(body) or bar - 1 <= at < bar + 3:
            continue
        keep.append(entry)
    keep.append(struct.pack("<HH", MAIN[1] + seg, MAIN[0]))
    assert len(keep) <= count
    d[reloc_table:reloc_table + 4 * len(keep)] = b"".join(keep)
    struct.pack_into("<H", d, 6, len(keep))
    return bytes(d)


def install_exe():
    return (ASSETS / "INSTALL.EXE").read_bytes()


def convert(kind, out, display_number=None):
    """The installer's converter run in a box for KIND ("ega" or "tandy"): the
    converted C:\\DQK copied to OUT (which must not exist), returned. Raises
    ConvertError when the converter answers an error or does not finish in
    WAIT seconds (no CONV.OK: a broken library never returns, the installer
    hangs), and cokbox.BoxError for anything else (the box, DOSBox-X)."""
    if kind not in MODES:
        raise cokbox.BoxError(f"kind {kind!r}: one of {', '.join(MODES)}")
    out = pathlib.Path(out)
    if out.exists():
        raise cokbox.BoxError(f"{out} exists: the converted folder is made new")
    exe = converter(install_exe(), MODES[kind])
    box = cokbox.Box(game="dark-queen", machine="vga", turbo=True, cycles="fixed 200000",
                     exit_after=False, display_number=display_number,
                     files={"CONV.EXE": exe},
                     pre_commands=["CONV.EXE", "IF ERRORLEVEL 1 ECHO X > CONV.BAD",
                                   "ECHO DONE > CONV.OK"])
    box.start()
    try:
        return _wait_and_copy(box, out)
    finally:
        box.close()


def _wait_and_copy(box, out):
    done, bad = box.game / "CONV.OK", box.game / "CONV.BAD"
    started = time.monotonic()
    while not (done.exists() and done.stat().st_size):
        if time.monotonic() - started > WAIT:
            raise ConvertError(f"no CONV.OK in {WAIT} seconds: the converter did not finish "
                               "(a broken library never returns: the installer hangs)")
        if box.dosbox.poll() is not None:
            raise ConvertError("DOSBox-X ended before the converter did")
        time.sleep(0.2)
    # CONV.BAD always exists (DOSBox-X makes it before the condition): 0 bytes is good.
    if not bad.exists():
        raise cokbox.BoxError("no CONV.BAD: the box's batch did not reach its ERRORLEVEL test")
    if bad.stat().st_size:
        raise ConvertError("INSTALL.EXE's converter answered an error (ERRORLEVEL 1)")
    shutil.copytree(box.game, out)
    for name in ("CONV.EXE", "CONV.OK", "CONV.BAD"):  # the converter's own files: not the game's
        (out / name).unlink()
    return out
