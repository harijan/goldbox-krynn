#!/usr/bin/env python3
"""The title's song of The Dark Queen of Krynn in the original against the port (part 54b3; docs/sound.md,
"Dark Queen's music"): ADDQ1.XMI, played once by the AdLib's driver, with no key pressed, in one box in real time (about
100 seconds).

DOSBox-X's raw OPL capture (DX-CAPTURE /O: every change of the chip's registers, with its time in ms) is judged against
the port's writes of the same song (build/test_ail ADDQ1: the steps P and T, 54b1's listing), and the sound against
eclplay --wav:

1. The registers: the same registers and values in the same order, from the first key-on (a register 0xb0-0xb8 with bit 5)
   to the end. The writes that change nothing are dropped from the port's list, as the capture drops them.
2. The time: for each write the capture's ms against the port's tick * 9943 / 1193.182 ms, both from the first key-on.
   The offset may fall back by 20 ms at most from its highest point, and grow by under 600 ms over the song. Printed
   every 5 s.
3. The sound: the envelopes of both WAVs (f_wav), the best lag of each 2-second window of the first 60 seconds both have,
   round the lag of the whole song. 28 of the 30 windows correlate above 0.85. The level's ratio is printed, not judged:
   DOSBox-X's mixer is louder.

Not f_sound.compare_music's pitch test: it takes the strongest peak, and this song doubles its melody on two voices.

    python3 tools/dosbox/checks/dqk_music.py [--workdir DIR] [--listing FILE] [--verbose]

--listing FILE reads the port's writes from a saved build/test_ail ADDQ1 (instead of running it): a slip put into it by
hand must fail part 1. Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) naming what differs; no capture file
(an older DOSBox-X) is DIFFERS new (no capture)."""
import argparse
import pathlib
import statistics
import struct
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import checklib  # noqa: E402
import dqk_lib  # noqa: E402
import f_wav  # noqa: E402

if __name__ == "__main__":
    checklib.cokbox.REAL_TIME = True

cokbox = checklib.cokbox
ROOT = cokbox.ROOT

SONG = "ADDQ1"                       # DQKAssets/DISK1/ADDQ1.XMI: the title's song
TICK_MS = 9943 / 1193.182            # a service: the PIT's 9,943 counts at 1,193,182 Hz (8.333 ms, 120 a second)
CAPTURE_CMD = "DX-CAPTURE /-V /-A /-M /O DQK.EXE SB220 SI7 RB330"
CONF = {"sblaster.sbtype": "sb16", "sblaster.oplmode": "opl2"}
CAPTURE_GAME = 68.0                   # s of the game's time from the file's first bytes: the song is 62.9 s from its key-on
CAPTURE_MAX = 200.0                   # s of the host's: a box this far behind is given up
CAPTURE_WAIT = 150.0                  # s of the host's: no capture file at all by then
MAX_FALL, MAX_GROWTH = 20.0, 600.0    # ms
HOP = 0.005                           # s: f_wav's envelope steps
WINDOW = 400                          # steps: 2 seconds
WINDOWS = 30                          # the first 60 seconds, judged
LAG = 100                             # steps: the search, +- 0.5 s round the song's lag
FAR = 600                             # steps: the song's lag's own search, +- 3 s
COARSE, TUNE = 4, (400, 4400)         # steps: that search's step, and the part of the song it takes (2 to 22 s)
MIN_R, NEED = 0.85, 28                # good runs have 29 or 30; a song 3% fast 24 or 25


# ------------------------------------------------------------ the port's writes

def port_writes(listing=None):
    """The port's writes of the song from the open on: (op, tick, register, value) by build/test_ail ADDQ1's
    listing (`STEP OP TICK PORT VALUE`, hex port and value), or LISTING's copy of it."""
    if listing is None:
        exe = ROOT / "build" / "test_ail"
        if not exe.exists():
            raise cokbox.BoxError("needs build/test_ail: make build/test_ail")
        res = subprocess.run([str(exe), SONG], capture_output=True, text=True, cwd=ROOT, timeout=300)
        if res.returncode != 0:
            raise cokbox.BoxError(f"build/test_ail {SONG} failed: {res.stderr.strip()}")
        text = res.stdout
    else:
        text = pathlib.Path(listing).read_text()
    out, reg = [], None
    for line in text.splitlines():
        _, op, tick, port, value = line.split()
        port, value = int(port, 16), int(value, 16)
        if port == 0x388:
            reg = value
        elif port == 0x389:
            if reg is None:
                raise cokbox.BoxError("the listing writes data before any register")
            out.append((op, int(tick), reg, value))
        else:
            raise cokbox.BoxError(f"the listing writes port {port:x}, not the OPL's 388/389")
    if not out:
        raise cokbox.BoxError("the listing has no writes")
    return out


def key_on(reg, value):
    return 0xB0 <= reg <= 0xB8 and value & 0x20


def port_song(writes):
    """The port's song from its first key-on: (tick, register, value) of each write, the ones that change nothing
    dropped. The chip's state before the key-on is every write before it (the open's included)."""
    first = next(i for i, (op, _, r, v) in enumerate(writes) if op in "PT" and key_on(r, v))
    state = {}
    for _, _, r, v in writes[:first]:
        state[r] = v
    seq = []
    for op, tick, r, v in writes[first:]:
        if op not in "PT":
            continue  # the open's and the close's writes: the capture has none of them here
        if state.get(r) != v:
            seq.append((tick, r, v))
            state[r] = v
    return seq


# ------------------------------------------------------------ the capture

def capture_writes(path):
    """DOSBox-X's raw OPL capture (DBRAWOPL, version 2; docs/sound.md): (ms, register, value) of each write, its delays
    summed. The header gives the short and long delay codes and the code map (the register of each code); 26 bytes of
    header, the map, then the pairs (code, value)."""
    d = path.read_bytes()
    if d[:8] != b"DBRAWOPL":
        raise cokbox.BoxError(f"{path.name}: not a DRO capture")
    maj, _, pairs, _, _, fmt, comp, short, long_, n = struct.unpack_from("<HHIIBBBBBB", d, 8)
    if (maj, fmt, comp) != (2, 0, 0):
        raise cokbox.BoxError(f"{path.name}: DRO version {maj}, format {fmt}, compression {comp}: not read")
    code_map = d[26:26 + n]
    p, t, out = 26 + n, 0, []
    for _ in range(min(pairs, (len(d) - p) // 2)):
        code, value = d[p], d[p + 1]
        p += 2
        if code == short:
            t += value + 1
        elif code == long_:
            t += (value + 1) * 256
        elif code < n:
            out.append((t, code_map[code], value))
        else:
            raise cokbox.BoxError(f"{path.name}: code {code} is not in its map")
    return out


def wait_capture(box):
    """Until CAPTURE_GAME seconds of the game's time (the BIOS's clock) after the capture's file has its first bytes. Not
    the host's seconds, which cut the song's end off when a loaded machine runs the box behind them, nor until the file
    stops growing: it grows by 4 KB at a time, 7 to 11 s apart."""
    start = time.monotonic()
    born = since = None
    while True:
        now = time.monotonic()
        if born is None:
            if any(f.stat().st_size for f in box.captures.glob("*.dro")):
                born, since = now, box.ticks()
            elif now - start >= CAPTURE_WAIT:
                return
        elif (box.ticks() - since) / 18.2065 >= CAPTURE_GAME or now - born >= CAPTURE_MAX:
            return
        time.sleep(0.5)


def record(work, verbose):
    """The title's song in one box, in real time, with no key: the capture's writes (None without a capture file) and
    the box's WAV."""
    wav = work / "dosbox.wav"
    with cokbox.Box(game="dark-queen", machine="vga", workdir=work / "box", wav=wav, extra_conf=CONF,
                    pre_commands=[CAPTURE_CMD], verbose=verbose, timeout=300) as box:
        wait_capture(box)
    files = sorted(box.captures.glob("*.dro"))  # the header is written when the capture ends
    return (capture_writes(files[-1]) if files else None), wav


# ------------------------------------------------------------ the judgements

def judge_registers(v, got, seq):
    """The capture's writes from its first key-on against the port's: the same registers and values in the same order to
    the end. Returns the capture's writes from the key-on, or None."""
    head = next((i for i, (_, r, val) in enumerate(got) if key_on(r, val)), None)
    if head is None:
        v.differ("registers", "the capture has no key-on")
        return None
    g = got[head:]
    n = min(len(g), len(seq))
    bad = next((k for k in range(n) if g[k][1:] != seq[k][1:]), None)
    if bad is None and len(g) == len(seq):
        v.ok("registers", f"the same {len(seq)} writes in order")
        return g
    if bad is None:
        detail = (f"DOSBox-X wrote {len(g)} changes from its key-on, the port {len(seq)}; the first {n} agree; "
                  f"next {'DOSBox-X' if len(g) > n else 'the port'} "
                  f"{g[n][1:] if len(g) > n else seq[n][1:]}")
    else:
        tick, r, val = seq[bad]
        dt, dr, dv = g[bad]
        detail = (f"write {bad} (counted from 0 at the first key-on): the port wrote {r:02x}={val:02x} at tick "
                  f"{tick}, DOSBox-X {dr:02x}={dv:02x} at {dt} ms")
    v.differ("registers", detail)
    return g


def judge_time(v, g, seq):
    """Each write's capture ms against the port's tick * 9943 / 1193.182 ms, both from the first key-on."""
    n = min(len(g), len(seq))
    c0, p0 = g[0][0], seq[0][0]
    offset = [(g[k][0] - c0) - (seq[k][0] - p0) * TICK_MS for k in range(n)]
    mark = 0
    for k in range(n):
        if (seq[k][0] - p0) * TICK_MS >= mark:
            print(f"  time: at {mark / 1000:3.0f} s of the port's song (write {k}) DOSBox-X is {offset[k]:7.1f} ms "
                  "behind", flush=True)
            mark += 5000
    top, fall = offset[0], 0.0
    for x in offset:
        top = max(top, x)
        fall = max(fall, top - x)
    growth = offset[-1] - offset[0]
    v.check(fall <= MAX_FALL, "time: the offset falls back by 20 ms at most",
            f"largest fall {fall:.1f} ms over {n} writes")
    v.check(growth < MAX_GROWTH, "time: its growth over the song below 600 ms",
            f"{growth:.1f} ms over {(seq[n - 1][0] - p0) * TICK_MS / 1000:.1f} s")


def eclplay_wav(out):
    """eclplay --start-menu --sound blaster --wav, the title's keys: a pause of 61 s (the song to its end, 67.7 s of
    WAV)."""
    out.mkdir(parents=True, exist_ok=True)
    saves = out / "saves"
    saves.mkdir(exist_ok=True)
    wav = out / "eclplay.wav"
    res = subprocess.run([*cokbox.BELOW_BOXES, str(cokbox.ECLPLAY), "--game", "dark-queen", "--start-menu",
                          "--sound", "blaster", "--wav", str(wav), "--saves", str(saves), "--keys", r"\p6100.",
                          str(dqk_lib.ASSETS)],
                         capture_output=True, text=True, cwd=ROOT, timeout=600)
    (out / "eclplay.txt").write_text(res.stdout + res.stderr)
    if not wav.exists():
        raise cokbox.BoxError(f"eclplay wrote no WAV (status {res.returncode})")
    return wav


def song_lag(env_e, env_b):
    """The lag of the box's song behind eclplay's, in steps, by 20 seconds of it in steps of 20 ms. Not by the first sound
    in each: the box's WAV starts up to 0.4 s and more after the song does, in the middle of a note, so that its first
    sound is no onset; the windows' lags then lay at the edge of their search, and past it now and then."""
    e, b = ([sum(env[i:i + COARSE]) for i in range(0, len(env) - COARSE + 1, COARSE)] for env in (env_e, env_b))
    lag, r = f_wav.best_lag(e, b, -FAR // COARSE, FAR // COARSE, TUNE[0] // COARSE, (TUNE[1] - TUNE[0]) // COARSE)
    return (None, r) if lag is None else (lag * COARSE, r)


def judge_sound(v, ewav, bwav):
    """The envelopes of both WAVs, the best lag of each 2-second window from the music's onset in eclplay's, or from where
    the box's has begun (within 0.5 s of the song's lag); 28 of 30 windows above 0.85. The level's ratio is printed only."""
    re_, e = f_wav.read(ewav)
    rb, b = f_wav.read(bwav)
    env_e, env_b = f_wav.envelope(re_, e, HOP), f_wav.envelope(rb, b, HOP)
    on_e, on_b = f_wav.onset(env_e, 0.003), f_wav.onset(env_b, 0.003)
    if not v.check(on_e is not None and on_b is not None, "sound: the music in both",
                   f"onsets eclplay {on_e}, DOSBox-X {on_b}"):
        return
    lag0, r = song_lag(env_e, env_b)
    if not v.check(lag0 is not None, "sound: the song's lag", "the box's WAV is too short"):
        return
    print(f"  sound: DOSBox-X's song {lag0 * HOP * 1000:.0f} ms behind eclplay's in the WAVs (correlation {r:.3f})", flush=True)
    rows = []
    first = max(on_e, LAG - lag0)  # where the box's WAV has begun, for every lag searched
    for i in range(WINDOWS):
        start = first + i * WINDOW
        if start + WINDOW > len(env_e):
            break
        lag, r = f_wav.best_lag(env_e, env_b, lag0 - LAG, lag0 + LAG, start, WINDOW)
        if lag is None:
            continue
        j = start + lag
        me = sum(env_e[start:start + WINDOW]) / WINDOW
        mb = sum(env_b[j:j + WINDOW]) / WINDOW
        rows.append((i * 2, lag, r, mb / me if me > 0 else None))
        print(f"  sound: window {i * 2:2d} s: lag {lag * HOP * 1000:6.0f} ms, correlation {r:.3f}", flush=True)
    above = sum(1 for _, _, r, _ in rows if r > MIN_R)
    ratios = [x for *_, x in rows if x is not None]
    if ratios:
        print(f"  sound: DOSBox-X's level over eclplay's, the median of the windows (not judged): "
              f"{statistics.median(ratios):.2f}", flush=True)
    v.check(len(rows) == WINDOWS and above >= NEED,
            f"sound: {NEED} of {WINDOWS} two-second windows correlate above {MIN_R}",
            f"{above} of {len(rows)}; lowest {min(r for _, _, r, _ in rows):.3f}" if rows else "no windows")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--workdir", type=pathlib.Path, default=ROOT / "build" / "dqk_music")
    ap.add_argument("--listing", type=pathlib.Path,
                    help="the port's writes saved from build/test_ail ADDQ1, instead of running it")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()
    dqk_lib.need_assets()
    work = args.workdir
    work.mkdir(parents=True, exist_ok=True)
    v = checklib.Verdict()
    seq = port_song(port_writes(args.listing))
    ewav = eclplay_wav(work / "eclplay")
    got, bwav = record(work, args.verbose)
    if got is None:
        v.differ("no capture", "DOSBox-X wrote no raw OPL capture (DX-CAPTURE /O)")
    else:
        g = judge_registers(v, got, seq)
        if g is not None:
            judge_time(v, g, seq)
    if bwav.exists():
        judge_sound(v, ewav, bwav)
    else:
        v.differ("sound: the box's WAV", "DOSBox-X wrote no WAV")
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
