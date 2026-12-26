#!/usr/bin/env python3
"""The Dark Queen of Krynn's port played beside the original in DOSBox-X over long stretches, as a player would (part 53c,
the last gate of DARK-QUEEN.md's step 4; docs/checks.md, "Checks against the original": dqk_play).

Each flow (--flows, default all of them; FLOWS says what each plays) is one row of keys typed from main's menu, in the
original and in one run of the port, RandSeed set once there and never again, with each one's own copies of the saved
games. Nothing is entered in the middle or set by hand.

    python3 tools/dosbox/checks/dqk_play.py [--flows newgame,fight] [--workdir DIR]

At every wait for a key (eclplay's --reads writes the port's state there, --shots its screen; the original is read until
it stands still) all of this is compared: the whole screen, the mouse's cursor with it, the 1 KB of variables, the
party's records and a battle's monsters' (pointers masked), their effects and items, the treasure pool, RandSeed, the
mode, the square, the facing and the selected member; in a battle also the round and the turn, the view, the
battlefield's cells and who stands on them, and the members' combat blocks (their unset bytes masked, as dqk_fight's). The first wait that differs ends its flow,
with what differs, and leaves orig-FLOW.png and port-FLOW.png in the work folder.

The original's copy protection asks its word when a game begins (\\P in a flow's keys: the answer and Enter), the port
does not: that one question is not compared. The original is patched as in the other flows, in what its clock alone
steers: the colours' cycles (261b:05be), a picture's next frame and the cache's purges, which draw from RandSeed.

--keys, --seed and --saves try keys that are no flow's yet: a game's start from main's menu.

Every sound call of the original is logged too, in one order: the numbers of 2023:0006, the beep (2102:0193) and the
toggles of Alt-S and Alt-T (2023:0247, 0272); where the states agreed they are compared with the port's (eclplay
--sound-calls). The toggles flow (`toggles`) has both toggles in each kind of menu.

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import checklib  # noqa: E402
import dqk_camp  # noqa: E402
import dqk_demo  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_fight  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_levels  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_road  # noqa: E402
import dqk_treasure as T  # noqa: E402

cokbox = checklib.cokbox
SEED = dqk_ecl.SEED
VARIABLES = dqk_ecl.VARIABLES
RECORD = L.RECORD
DS_SQUARE = 0xC9F0      # the party's square (x, y) and facing
DS_SELECTED = 0xAD67    # the selected member's record
PROTECT = "\\P"         # in a flow's keys: the copy protection's word and Enter (the port asks for none)
HEALTHY = {k: {0x89: 255, 0x198: 255} for k in range(6)}  # the members with 255 hit points each
TITLE_SONG = 32         # the title's song, 0x20: the port's first music line, before the logger is in


# ---- the keys ----

def pieces(keys):
    """The keys one by one, as cokbox.parse_keys reads them; PROTECT and the \\k of the title apart."""
    out = []
    for k, part in enumerate(keys.split(PROTECT)):
        if k:
            out.append(("protect", None))
        out.extend(p for p in cokbox.parse_keys(part) if p[0] != "poll")
    return out


# ---- the original's sound calls ----

SOUND_SEG, BEEP_SEG = 0x2023, 0x2102   # the code segments of the sounds and of the beep (resident)
SOUND_ENTRY = 0x0006    # the game's one sound call: the number is at [bp+6]
SOUND_START = 0x016F    # the start-up routine (run once, dead by then), to 0x240: the logger is written over it
SOUND_RING = 0x01C0     # the ring of the calls, 128 bytes, to 0x23f
SOUND_COUNT = SOUND_START + 2   # the logger's counter: the operand of its mov bx
BEEP_ENTRY, SOUNDS_ENTRY, MUSIC_ENTRY = 0x0193, 0x0247, 0x0272   # the beep; Alt-S's toggle; Alt-T's
PROLOGUE = bytes.fromhex("558bec83ec04")
MARKS = {0xF0: "beep", 0xF1: "Alt-S", 0xF2: "Alt-T"}   # what the ring holds for the calls without a number
PORT_MARKS = {"beep": "beep", "toggle": "Alt-S", "music toggle": "Alt-T"}   # the port's call: lines
# The flags of the sounds and of the music (DS:cdc1, DS:24af, DS:a847, DS:24b0): each pair is equal at every wait.
FLAGS = (0xCDC1, 0x24AF, 0xA847, 0x24B0)
# The numbers sent to 2023:0006 in each flow with the states agreed: measured with part 54a1 (the title's 0x20 aside,
# which is before the logger), and the toggles' one (0xff) with this part. saves' and views' are not pinned.
SOUND_COUNTS = {"newgame": 81, "fight": 436, "overland": 290, "ending": 134, "walks-sea": 11, "walks-journey": 3,
                "walks-garden": 36, "walks-hands": 1, "walks-door": 2, "walks-otyughs": 1, "toggles": 1}


def word(n):
    return struct.pack("<H", n & 0xFFFF)


def jump(at, to, op=b"\xe9"):
    """A near jump (or OP e8: call) at SOUND_SEG's offset AT to the offset TO."""
    return op + word(to - (at + 3))


def logger(box):
    """The logger over the start-up routine and the jumps to it, as write_paused takes them: a store of al in the ring
    (mod 128), and a stub for each of the four entries that sets al, calls it, does the bytes the entry's jump replaced
    and goes on after them."""
    def at(seg, off):
        return L.code(box, seg, off)

    toggle, music = box.read(at(SOUND_SEG, SOUNDS_ENTRY), 5), box.read(at(SOUND_SEG, MUSIC_ENTRY), 3)
    for seg, off in ((SOUND_SEG, SOUND_ENTRY), (SOUND_SEG, SOUND_START), (BEEP_SEG, BEEP_ENTRY)):
        if box.read(at(seg, off), 6) != PROLOGUE:
            raise cokbox.BoxError(f"{seg:04x}:{off:04x} does not start with push bp; mov bp, sp; sub sp, 4")
    if toggle[0] != 0x9A or music != b"\xa0\x47\xa8":   # call far 25ff:01c7; mov al, [a847]
        raise cokbox.BoxError("2023:0247 or 2023:0272 is not as expected")
    code = (b"\x53\xbb" + word(0)                              # push bx; mov bx, COUNT (the operand counts)
            + b"\x2e\x88\x87" + word(SOUND_RING)               # mov cs:[bx+ring], al
            + b"\x43\x80\xe3\x7f"                              # inc bx; and bl, 7fh
            + b"\x2e\x89\x1e" + word(SOUND_COUNT)              # mov cs:[COUNT], bx
            + b"\x5b\xc3")                                     # pop bx; ret
    stubs = {}
    beep_to = b"\xea" + word(BEEP_ENTRY + 6) + word(at(BEEP_SEG, 0) >> 4)
    for name, before, after, to in (
            ("number", b"\x55\x8b\xec\x50\x8a\x46\x06", b"\x58", SOUND_ENTRY + 3),   # al = [bp+6]; sub sp, 4 is next
            ("beep", b"\x55\x8b\xec\x50\xb0\xf0", b"\x58\x83\xec\x04", beep_to),
            ("Alt-S", b"\x50\xb0\xf1", b"\x58" + toggle, SOUNDS_ENTRY + 5),
            ("Alt-T", b"\x50\xb0\xf2", b"\x58" + music, MUSIC_ENTRY + 3)):
        stubs[name] = here = SOUND_START + len(code)
        code += before + jump(here + len(before), SOUND_START, b"\xe8") + after
        code += to if isinstance(to, bytes) else jump(SOUND_START + len(code), to)
    assert SOUND_START + len(code) <= SOUND_RING, "the logger reaches the ring"
    return [(at(SOUND_SEG, SOUND_RING), bytes(128)), (at(SOUND_SEG, SOUND_START), code),
            (at(SOUND_SEG, SOUND_ENTRY), jump(SOUND_ENTRY, stubs["number"])),
            (at(SOUND_SEG, SOUNDS_ENTRY), jump(SOUNDS_ENTRY, stubs["Alt-S"])),
            (at(SOUND_SEG, MUSIC_ENTRY), jump(MUSIC_ENTRY, stubs["Alt-T"])),
            (at(BEEP_SEG, BEEP_ENTRY), b"\xea" + word(stubs["beep"]) + word(at(SOUND_SEG, 0) >> 4))]


class SoundLog:
    """The original's sound calls in order: a number of 2023:0006, or a word of MARKS, each with the key it came after
    (KEY, set by play). Installed on a paused box in one write. drain() reads the ring; it must run at least once for
    every 127 calls, so look() calls it at every poll."""

    def __init__(self, box):
        self.box = box
        self.next = 0
        self.key = 0
        self.calls = []
        box.write_paused(logger(box))

    def drain(self):
        """The calls stored since the last drain. The counter is read first: every place below it is written."""
        n = self.box.read(L.code(self.box, SOUND_SEG, SOUND_COUNT), 1)[0]
        ring = self.box.read(L.code(self.box, SOUND_SEG, SOUND_RING), 128)
        while self.next != n:
            self.calls.append((self.key, MARKS.get(ring[self.next], ring[self.next])))
            self.next = (self.next + 1) & 127


class Flips:
    """The Alt-S and Alt-T flips of the flags at each wait: S for DS:cdc1, T for DS:a847, in order; and each wait
    where a flag's copy (DS:24af, DS:24b0) differs from it."""

    def __init__(self):
        self.marks = []
        self.copies = []
        self.last = None

    def look(self, box, key):
        cdc1, copy, music, music_copy = (box.ds_byte(off) for off in FLAGS)
        if self.last is not None:
            if cdc1 != self.last[0]:
                self.marks.append("S")
            if music != self.last[2]:
                self.marks.append("T")
        if cdc1 != copy or music != music_copy:
            self.copies.append((key, cdc1, copy, music, music_copy))
        self.last = (cdc1, copy, music)


# ---- the port: one run, its state at each key read ----

def port_run(work, name, keys, files, seed):
    """eclplay's run with KEYS from the title's end (main's menu, RandSeed SEED there): its folder, its log and its
    key reads from main's menu on. FILES are the save folder's own copies ({name: bytes}). Its log has
    the sound's calls (--sound-calls: the call: lines)."""
    folder = work / f"port-{name}"
    shutil.rmtree(folder, ignore_errors=True)
    for sub in ("save", "reads"):
        (folder / sub).mkdir(parents=True)
    for file, data in files.items():
        (folder / "save" / file).write_bytes(data)
    args = [str(cokbox.ECLPLAY), "--sound-calls", "--game", "dark-queen", "--seed", str(dqk_demo.before_title(seed)), "--mouse",
            "--start-menu", "--still", "--saves", str(folder / "save"), "--reads", str(folder / "reads"), "--shots", str(folder / "shots"),
            "--keys", "\\k\\e" + keys.replace(PROTECT, ""), str(dqk_lib.ASSETS)]
    result = subprocess.run(args, capture_output=True, text=True, errors="replace", cwd=cokbox.ROOT, timeout=300)
    log = result.stdout + result.stderr
    (work / f"port-{name}.txt").write_text(log)
    reads = [line.split() for line in (folder / "reads/reads.txt").read_text().splitlines()]
    return folder, log, reads[1:]


def port_state(folder, line):
    """The port's state at one of its key reads (a line of reads.txt), as the original's `state` has it."""
    n, shot, _, _, facing, x, y, rnd, turn = line
    at = folder / "reads" / n
    raw = at.with_suffix(".records").read_bytes()
    said = dict(row.split(" ", 1) for row in at.with_suffix(".state").read_text().splitlines())
    items = [row.split()[1:] for row in at.with_suffix(".items").read_text().splitlines()]
    out = dict(
        variables=at.with_suffix(".vars").read_bytes(), seed=said["seed"], mode=int(said["mode"]),
        square=(int(x), int(y)), facing=int(facing), selected=int(said["selected"]),
        records=[dqk_fight.masked(raw[k:k + RECORD].hex()) for k in range(0, len(raw) - 3, RECORD)],
        effects=dqk_fight.chains_file(at.with_suffix(".effects")),
        items=items[1:], pool=[int(c) for c in said["pool"].split()], pool_items=items[0])
    if at.with_suffix(".field").exists():
        blocks = at.with_suffix(".blocks").read_bytes()
        _, view, _, cells, occupants, combatants = dqk_fight.parse_field(at.with_suffix(".field"))
        size = dqk_fight.COMBAT_BLOCK
        out.update(round=int(rnd), turn=int(turn), view=view, cells=cells, occupants=occupants, combatants=combatants,
                   blocks=[blocks[k:k + size].hex() for k in range(0, len(blocks), size)])
    return dict(state=out, shot=cokbox.RGBScreen.load(folder / "shots" / f"{int(shot):03d}.bmp"))


# ---- the original ----

def state(box, battle):
    """The original's state as it stands: what port_state has, but the screen."""
    records = L.records(box)
    at = dqk_lib.far(box, DS_SELECTED)
    x, y, facing = struct.unpack("<bbB", box.ds_read(DS_SQUARE, 3))
    out = dict(
        variables=dqk_fight.block_vars(box), seed=f"{box.ds_dword(L.DS_SEED):08x}", mode=box.ds_word(L.DS_MODE),
        square=(x, y), facing=facing, selected=next((k for k, (p, _) in enumerate(records) if p == at), -1),
        records=[dqk_fight.masked(raw.hex()) for _, raw in records], effects=L.effect_chains(box),
        items=T.member_items(box), pool=list(T.pool_of(box)), pool_items=T.pool_items(box))
    if battle:
        field = L.battlefield(box)
        count = box.ds_byte(L.DS_COMBATANT_COUNT) - 1
        out.update(round=box.ds_byte(L.DS_ROUND), turn=box.ds_byte(L.DS_TURN), view=field["view"],
                   cells=field["cells"], occupants=field["occupants"],
                   combatants=[(c["n"], c["x"], c["y"], c["size"]) for c in L.combatants(box)[:count]],
                   blocks=dqk_fight.combat_blocks(box, records))
    return out


def differing(o, p):
    """What differs between the original's state and the port's: {what: detail}."""
    out = {}
    for what, a in o.items():
        b = p[what]
        if a == b:
            continue
        if what == "variables":
            detail = ", ".join(f"{k + 1:x}: {a[k]:02x} {b[k]:02x}" for k in range(VARIABLES) if a[k] != b[k])
        elif what == "records" and len(a) == len(b):
            detail = ", ".join(f"{i}+{k:x}: {x[k]:02x} {y[k]:02x}" for i, (x, y) in enumerate(zip(a, b))
                               for k in range(RECORD) if x[k] != y[k])
        elif what in ("effects", "items", "blocks") and len(a) == len(b):
            detail = ", ".join(f"{i}: {x} {y}" for i, (x, y) in enumerate(zip(a, b)) if x != y)
        elif what in ("cells", "occupants"):
            detail = ", ".join(f"{k // 2 % 50},{k // 100}: {a[k:k + 2]} {b[k:k + 2]}" for k in range(0, len(a), 2)
                               if a[k:k + 2] != b[k:k + 2])
        elif what == "records":
            detail = f"{len(a)} against {len(b)}"
        else:
            detail = f"{a} against {b}"
        out[what] = detail[:300]
    return out


def look(box, want, sound, seconds=600, still=3.0):
    """The original at a wait where the port has the state WANT: read until everything is as the port's, and still is
    after a spell of the game's time, so that no key is typed into what the game still draws. Where it stays another
    way, screen and all, for STILL seconds of the game's time twice (or never comes to rest), what differs. The sound
    log (SOUND) is drained at every poll: a battle sends more numbers than its ring holds between two keys. Returns
    (differences, the screen)."""
    end = time.monotonic() + seconds
    battle, held, last, since, seen = "cells" in want["state"], 0, None, box.ticks(), None
    while True:
        sound.drain()
        now = state(box, battle)
        if now == want["state"] and not box.buffer():
            shot = box.screenshot()
            if shot.pixels == want["shot"].pixels:
                held += 1
                if held == 2:
                    return {}, shot
                box.settle(0.2)
                continue
        held = 0
        late = time.monotonic() > end
        if now != last:
            last, since, seen = now, box.ticks(), None
        elif late or box.ticks() - since > still * 18.2:
            shot = box.screenshot()
            if late or (seen is not None and seen.pixels == shot.pixels):
                diff = differing(now, want["state"])
                count, area = checklib.masked_diff(shot, want["shot"])
                if count:
                    diff["screen"] = f"{count} pixels in {area}"
                return diff, shot
            seen, since = shot, box.ticks()
        time.sleep(0.005)


def play(v, work, name, keys, files, seed=SEED, port_files=None, flips=None):
    """One flow: KEYS typed one by one from main's menu, in the original (its own copies of FILES in SAVE), and in one
    run of the port; the states compared at every key's wait. The first wait that differs ends the flow. PORT_FILES
    are the port's saved games where they are not the original's. FLIPS (a Flips) takes the Alt-S
    and Alt-T flips at each wait. Where the states agreed throughout, the original's sound calls are compared with the
    port's. Returns whether they agreed throughout, the port's folder and the original's SAVE afterwards
    ({name: bytes})."""
    typed = pieces(keys)
    folder, log, reads = port_run(work, name, keys, files if port_files is None else port_files, seed)
    count = sum(1 for kind, _ in typed if kind == "key")
    last = log.strip().splitlines()[-1:] or [""]
    v.check(len(reads) == count + 1 and last[0].startswith("(out of keys"),
            f"{name}: eclplay reads the {count} keys and waits for one more", f"{len(reads)} reads; {last[0]}")
    cfg = {k: d for k, d in L.files(b"").items() if k == L.DQK_CFG}
    t0 = time.monotonic()
    with cokbox.Box(workdir=work / f"box-{name}", game="dark-queen", timeout=3000,
                    files={**cfg, **{f"SAVE/{k}": d for k, d in files.items()}}) as box:
        dqk_ecl.wait_screen(box)
        dqk_lib.escape_title(box)
        box.write(L.code(box, 0x261B, 0x05BE), b"\xcb")
        L.freeze_purges(box)
        T.freeze_frame(box)
        sound = SoundLog(box)
        v.check(box.ds_word(0x1F1F) == 0xFC19, f"{name}: DS:1f1f at main's menu is -999 (DQK.CFG's sound 6)",
                f"{box.ds_word(0x1F1F):#06x}")
        box.set_seed(seed)
        if flips is not None:
            flips.look(box, 0)
        print(f"  ({name}: main's menu after {time.monotonic() - t0:.0f} s)", flush=True)
        k, done = 0, ""
        diff, shot = look(box, port_state(folder, reads[0]), sound)
        for i, (kind, word) in enumerate(typed):
            if diff or k + 1 >= len(reads):
                break
            if kind == "protect":
                sound.drain()
                box.settled(tolerance=64)
                box.keys(dqk_lib.protection(box)[2] + "\\r")
                diff, shot = look(box, port_state(folder, reads[k]), sound)
                if flips is not None:
                    flips.look(box, k)
                continue
            sound.drain()
            while not box.push_key(cokbox.key_word(word) if isinstance(word, str) else word):
                time.sleep(0.01)
            while box.buffer():
                time.sleep(0.001)
            k += 1
            sound.key = k
            if i + 1 < len(typed) and typed[i + 1][0] == "protect":
                continue  # the question of the journal's word, which the port passes over
            diff, shot = look(box, port_state(folder, reads[k]), sound)
            if flips is not None:
                flips.look(box, k)
        sound.drain()
        shot.save_png(work / f"orig-{name}.png")
        saved = {f.name.upper(): f.read_bytes() for f in (box.game / "SAVE").iterdir()}
    if diff:
        cokbox.RGBScreen.load(folder / "shots" / f"{int(reads[k][1]):03d}.bmp").save_png(work / f"port-{name}.png")
    for what, detail in diff.items():
        v.differ(f"{name}: {what} after key {k} of {count}", detail)
    if not diff:
        v.ok(f"{name}: everything at each of {k + 1} waits",
             f"{sum(draws(folder, reads))} draws, {time.monotonic() - t0:.0f} s")
        sound_calls(v, name, sound, log)
    return not diff, folder, saved


def sound_calls(v, name, sound, log):
    """The original's sound calls (SOUND) against the port's in LOG, in order: its sound: and music: lines (the numbers
    as they are asked for; 2023:0030 changes some) and its call: lines for the beep and the toggles. The title's music
    32 is the port's first: it is before the logger, so it is left out. The counts of SOUND_COUNTS are checked too: a
    logger that logs nothing would agree with nothing."""
    theirs = [n for _, n in sound.calls]
    ours = [int(number) if number else PORT_MARKS[mark] for number, mark in
            re.findall(r"^(?:(?:sound|music): (\d+)|call: (beep|toggle|music toggle))$", log, re.M)]
    v.check(ours[:1] == [TITLE_SONG], f"{name}: the port's first sound is the title's {TITLE_SONG}", str(ours[:1]))
    ours = ours[1:]
    if name in SOUND_COUNTS:
        count = sum(1 for n in theirs if isinstance(n, int))
        v.check(count == SOUND_COUNTS[name], f"{name}: {SOUND_COUNTS[name]} calls of 2023:0006 in the original",
                f"{count}")
    v.value(f"{name}: the sound calls ({len(theirs)}: 2023:0006's numbers, beeps, toggles)", theirs, ours)
    if theirs != ours:
        i = next((k for k, (a, b) in enumerate(zip(theirs, ours)) if a != b), min(len(theirs), len(ours)))
        key = sound.calls[i][0] if i < len(sound.calls) else "none"
        print(f"  {name}: the first place they differ is {i}, after key {key}: original "
              f"{theirs[i:i + 1]}, port {ours[i:i + 1]}", flush=True)


def draws(folder, reads):
    """RandSeed's draws from each of the port's key reads to the next."""
    seeds = [int(port_state(folder, r)["state"]["seed"], 16) for r in reads]
    return [L.draws(a, b, 100000) for a, b in zip(seeds, seeds[1:])]


# ---- the flows ----

def shipped():
    """The game's own saved characters and game, copied for a flow."""
    return {f.name: f.read_bytes() for f in (dqk_lib.ASSETS / "SAVE").iterdir()}


# A new party of the six saved characters (Play, Add, Tdqk), one viewed, and Begin; the first three texts, to
# Palanthas's menu.
PARTY = r"PAT\r\v\r\v\r\v\r\v\r\v\rVE\^B\P\r\r\r"
# The palace's story and the way out of Palanthas.
PALACE = r"P\r\r\r\r\rL\r\r"
# Caergoth, from the road by the ruins (journal entry 65 at 11,8) to the square where the three dragons fly over and,
# four steps on, come down (block 4, the first battle of the story).
CAERGOTH = r"\^\^\^\^\^\^\^\^\^\^\>\^\^\^\>\^\^\<\^\^\^\^\>\^\>\^\r" r"\>\>\^\>\^\>\^\r"


def up(n):
    return r"\^" * n


# Memorize in the camp's Magic, spells picked by moving up the list: CINDER's Ice Storm twice, Fireball three times and
# Magic Missile five; TIMASALIN's Flame Strike, Ice Storm twice and Fireball three times; WALKER's Flame Strike twice.
CINDER = r"M\^\r\r" + up(12) + r"\r\r\r" + up(25) + r"\r\r\r\r\r\eK"
TIMASALIN = r"M\^\^\r\r" + up(4) + r"\r\r" + up(11) + r"\r\r\r\eK"
WALKER = r"M\^\^\r\r\eK"

NEWGAME = (
    PARTY +
    # the bar (a drink, two talks), the inn's camp: a sheet and its items (one readied, one not), the memorized spells
    # shown, an hour's rest
    r"BDTTLI\rVI\v\r\eEMD\eERHHAREE"
    # the temple, the shop (a helm bought and looked at), the training hall
    r"T\vVE\^H\v\v\rN\eEYSB\v\v\v\v\v\r\eVI\v\v\v\eEE" r"H\v\vVEB" +
    PALACE + CAERGOTH +
    # the battle by hand: a sheet, Use's list, a dragon aimed at and attacked, moves and Done, Guard, a move, Bandage,
    # Speed, End; then all on Quick. The party is lost: main's camp, its saved game loaded and looked at
    r"V\eU\eANT\v\v\vDANE\eGANE\e\^\^\>BSFE\@q\rLTAVE\^")

FIGHT = (
    # as newgame, but the night at the inn spent memorizing
    PARTY + r"I\rM" + TIMASALIN + r"\v" + WALKER + r"\v" + CINDER + "RREE" + PALACE + CAERGOTH +
    # the battle with everyone on Quick and their magic on: won in four rounds, two members standing. No treasure (the
    # dragons carry none); the widow helped, the camp's Fix
    r"\@m\@qN\r" r"A\r\rEFE"
    # to the harbour, the sailors asked who they are, their ship, the wreck and its cave (block 10), CAPTAIN DAENOR in
    # the party
    r"\>\>\^\^\^\^\>\^\<\^\^" r"E\r\r\rY\r\r\rY\r\r\r\r\r\r"
    # the cave's tripline and its battle with twelve draconians, on Quick: the party is lost, and a saved game loaded
    r"\^\>\^\<\^\^\r\<\^\^\>\^\^\r\r\r\r\r" r"V\e\@q\rLTAVE\^")

OVERLAND = (
    # the saved game on the overland; a step north, and TROLLS ATTACK: a sheet, then all on Quick with magic: won
    r"PLTAB\P\^\rV\e\@m\@qN\r"
    # their treasure: a sheet, 15 of the steel taken, the rest shared. Encamp: a sheet, the spells shown, eight hours' rest
    r"VETS15\r\eSEEVEMD\eERHAAAAAAAARE"
    # on to TRILLOMAN: the pub (a drink, a talk), the temple (Walker healed), the shop, the inn's camp and an hour's rest
    r"\^\>\>\vY" r"PDTTL" r"T\v\v\v\v\vH\v\v\vHY\eE" r"SB\v\v\v\v\vB\e\eE" r"I\rRHHARE" "L"
    # and on by the coast, until ETTINS ATTACK: Quick again, won, and three steps more
    r"\^\^\^\>\<\>\>\<\^\<\r\@m\@qN\r" r"\r\>\v\v")


def road():
    """The saved game moved to the overland (dqk_road's fixture)."""
    return {**shipped(), "SAVGAMA.QSV": dqk_levels.rebuild(dqk_road.FIXTURE, {})}


def one(keys, seed, files):
    """A flow that is one play."""
    return lambda v, work, name: play(v, work, name, keys, files(), seed)


# Where a game is saved as B, and how it goes on once loaded: {name: (keys, files, the keys after Load)}.
SAVES = {
    # Palanthas's inn (Bless and Protection From Evil memorized), Caergoth's road; both cast, saved in the camp there,
    # and four keys more
    "3d": (r"PLTAB\P\r\r\r\r" r"I\rM\vM\v\r\v\v\v\r\eKRREE" + PALACE + r"\^\^\^\>\^" r"EMC\r\r\r\rSESBNE\^VE\<\^",
           shipped,
           # a sheet, walking, the camp's Display (the spells' effects), an hour's rest, saved as D and that loaded
           # from the camp, and on
           r"VE\^\<\^EMD\eERHAREESDNLTDB\^VE"),
    # on the overland: three steps, a rest and the save, two steps more
    "road": (r"PLTAB\P\^\<\vERHHAREESBNE\^\>", road, r"\<\vEVE\v\v\e\>\>"),
}


def written(folder):
    """The port's saved games after a play."""
    return {f.name.upper(): f.read_bytes() for f in (folder / "save").iterdir()}


def same_files(v, label, letter, theirs, ours):
    """The two files of the game saved as LETTER, the original's and the port's."""
    game, vault = f"SAVGAM{letter}.QSV", f"VAULT{letter}.DAT"
    v.value(f"{label}: {game} as the original writes it ({len(theirs[game])} bytes)", {},
            dqk_camp.saved_differences(theirs[game], ours[game]))
    v.check(theirs[vault] == ours[vault], f"{label}: {vault} as the original writes it, byte for byte")


def saves(v, work, name):
    """Save in each program, in 3D and on the overland, and each one's file loaded in the other: the saved games'
    bytes (dqk_camp.saved_differences: but the heap's addresses and the pad's) and the vaults', and play going on the
    same from each other's."""
    for where, (keys, files, on) in SAVES.items():
        label = f"{name}-{where}"
        agreed, folder, theirs = play(v, work, label, keys, files())
        if not agreed:
            continue
        ours = written(folder)
        same_files(v, label, "B", theirs, ours)
        agreed, folder, again = play(v, work, f"{label}-swapped", r"PLTBB\P" + on, ours, port_files=theirs)
        if agreed and "SAVGAMD.QSV" in again:
            same_files(v, f"{label}-swapped", "D", again, written(folder))


# The blocks whose first view is looked at, by the map and the wall set of their LOAD FILES, where the party stands
# (x, y, facing), and the keys: a step, a turn, a step, a turn back and a step, and the map of Area.
WALK = r"\^\>\^\<\^AA"
VIEWS = {
    "sea": (14, 14, 3, (4, 25, 2), WALK),       # DARGONESTI, under the sea
    "ruins": (42, 42, 1, (1, 1, 0), WALK),      # by night, to a door
    "jungle": (54, 54, 4, (10, 5, 0), WALK),
    "flame": (62, 62, 6, (5, 5, 0), r"\r\>\^\r\<\^\rAA"),  # the realm of flame, its lava underfoot
    "abyss": (66, 66, 5, (5, 5, 0), WALK),
}


def view_save(block, geo, walls, square, members=None):
    """The saved game moved into a block in 3D, as the block's own save would have it."""
    data = bytearray(dqk_levels.rebuild({0x16: block, 0x13: geo, 0xC6: geo, 0x22: 1, 0x24: 1, 0x15: block},
                                         members or {}))
    data[0x400:0x40D] = bytes([*square, 0, 0, 4, 0, 4, 0, walls, 0, walls, 0])
    return bytes(data)


def views(v, work, name):
    """The first views of five blocks from saved games made for them, and a few steps from each."""
    for where, (block, geo, walls, square, keys) in VIEWS.items():
        play(v, work, f"{name}-{where}", r"PLTAB\P" + keys,
             {**shipped(), "SAVGAMA.QSV": view_save(block, geo, walls, square)})


# The story's last part from the Abyss on (blocks 66, 67 and 65): into the throne's chamber, round TAKHISIS to the
# portal, its fog, the stone thrown at her bell (it hits), the run to the portal, no fireball, the ghouls, the jump;
# the Tower of Flame, its tripod climbed and the egg touched.
ENDING = (
    r"PLTAB\P\^\r\r\r\r\r" r"CL\r\r\rCW\r\r\r\r\r\r\r" r"TS\r\r\r\r\r\rR" r"\r\r\r\r\r\r\r\r\r\r\r\r\rN"
    r"W\r\r\r\r\r\r\r\r\r\r\rJ\r\r\r\r\r\r\r\r" r"\rY\rYS\r\rY\r\r\r\r\r\r\r\r"
    # the five heads and their dragon: a sheet, then all on Quick with magic. The party holds for 16 rounds and is lost;
    # a saved game loaded, begun and a sheet looked at
    r"V\e\@m\@q\rLTAVE")


def ending(v, work, name):
    """ENDING, from a saved game before the chamber's door, the members with 255 hit points each so that the last
    battle has more than two rounds."""
    play(v, work, name, ENDING, {**shipped(), "SAVGAMA.QSV": view_save(66, 66, 5, (27, 5, 0), HEALTHY)})


# Keys drawn at random from a square of a block, the members with 255 hit points: the three of some 60 such walks that
# found something, and three shortened from what the review's walks found. {name: (block, GEO's map, the walls,
# (x, y, facing), RandSeed, keys[, the members' other fields])}
RICH = {0: {0x4C: 0x60, 0x4D: 0xEA}}  # ROLAND's steel: 60000
WALKS = {
    # under the sea: Up in a script's menu (6c70:0ec2) and in WHO's list picks a member
    "sea": (14, 14, 3, (13, 6, 2), 12346,
            r"PLTAB\P\r\r\^\^\<\>L\^\r\^\<\^\r\^\<\^L\<\<\r\<A\^Y\<\rSG\^\r\^\^\^\^\^Y\^\r\>\^\^\^\r\^\rAY\^\<\<\^\^G\^\^\r\^\^\rE"),
    # the DARGONESTI's city and the journey to Hizden: a moving picture over the view's frame (20b2:022c)
    "journey": (15, 14, 1, (23, 6, 0), 12348,
                r"PLTAB\P\r\^\^\r\^\r\>\^\r\^\^TY\^\r\<\^Y\r\e\^\e\<\^Y\^EN\^\^S\<\^\rV\^S\>\>\>\rNT\r\e\e\^\^\<\^G"
                r"\r\r\^\^A\r\r\r\<\r\r\^\^\r\^\^\r\r\<E\^N\^\^AL\^\^E"),
    # the garden's hunger (LOAD CHARACTER, CLEAR BOX): Alt-Q in the adventure's menu draws the list again (6fea:05f2)
    "garden": (26, 26, 1, (17, 18, 0), 12371,
               r"PLTAB\P\rY\>\^S\<\^\^\^\<LC\^A\^\^\r\r\<\<\^\>\^\<\v\rC\^\r\>"
               r"\^\^\^\^\<\r\^\^\r\^\^\r\r\>\^\^\^\r\r\^\r\r\^\<\^\rY\r\^\@q\r\^\^\^\^\r"
               r"\e\^Y\^\r\^\^\^\^\^\^\r\<\^\r\^\^\^TE\^CY\r\^\rY\r\r\^YA\^\r"),
    # the game's own first block to Palanthas (a NEWECL in a loaded game's block: 6c70:1dc1), the temple's View: Trade
    # left at once (86b8:2bb8), after an amount, and with more than TIMASALIN carries ("Overloaded" and its pause,
    # 86b8:285e), Items' Drop asked twice (86b8:15d7), the plate readied again; the shop
    "hands": (1, 2, 1, (4, 24, 2), 12346,
              r"PLTAB\PS\r\r\r" r"TVT\vSE" r"T\vS\r5\rEE" r"T\vS\r60000\rEE" r"I\v\v\v\rDNDN\rEEE" r"SVE\e", RICH),
    # the camp's Home and End (7368:00e6) and Remove's "New file name:" (604b:24ed); then the melted door: FIND NPC's
    # store is as wide as its name's type (6c70:329a), so variable 0xc0 goes to 0
    "door": (58, 58, 1, (1, 0, 0), 12457, r"PLTA\#4F\#4F\#47RNAB\eB\P\^VE"),
    # a door left of the view, drawn from the view's edge (269b:0906-0971)
    "otyughs": (10, 10, 1, (6, 2, 0), 12350, r"PLTAB\P\>\>\>\>\r\r"),
}


def walks(v, work, name):
    """WALKS, each from a saved game made in its block."""
    for place, (block, geo, walls, square, seed, keys, *more) in WALKS.items():
        members = {k: {**fields, **(more[0].get(k, {}) if more else {})} for k, fields in HEALTHY.items()}
        play(v, work, f"{name}-{place}", keys,
             {**shipped(), "SAVGAMA.QSV": view_save(block, geo, walls, square, members)}, seed)


# Alt-S and Alt-T with the bar menus, the camp's menu, a timed wait, the amount's prompt and the edited name: saved game
# A in block 1, RandSeed 12346.
TOGGLES = (r"\@s\@tPLT\@tAM\>\>\v\@s\ek\@tB\PS\r\r\r\@tT\@sVT\@s\v\@tS\@s\@t\@t\@s5\@t\@s\rEEI\@t\v\@s\eEE\^")
TOGGLED = "S T T S T T S S T T S"   # the flips: S for the sounds (Alt-S), T for the music (Alt-T)
# The same keys in a list (the items': each toggles twice and beeps), in the camp's menu with a member selected and
# none, and in the rest's menu, which they leave (1396:06dc): the shipped saved game T.
TOGGLES_LIST = r"PLTAVI\@s\@t\ee\ee"
TOGGLES_CAMP = r"PLTAXzT\r\e\@sz\@t"
TOGGLES_REST = r"PLTAB\P\r\r\rP\r\r\r\r\rL\rER\@sR\@t"


def toggles(v, work, name):
    """TOGGLES: the flags of the sounds and of the music at each wait (each copy equal to its flag), and the flips in
    the original, which must be TOGGLED; then the other menus. play compares the calls themselves."""
    flips = Flips()
    play(v, work, name, TOGGLES, {**shipped(), "SAVGAMA.QSV": view_save(1, 2, 1, (4, 24, 2), HEALTHY)}, 12346,
         flips=flips)
    v.check(not flips.copies, f"{name}: DS:cdc1 = DS:24af and DS:a847 = DS:24b0 at every wait",
            str(flips.copies[:3]))
    v.value(f"{name}: the flips of Alt-S (S) and Alt-T (T) in the original", " ".join(flips.marks), TOGGLED)
    for more, keys in (("list", TOGGLES_LIST), ("camp", TOGGLES_CAMP), ("rest", TOGGLES_REST)):
        play(v, work, f"{name}-{more}", keys, shipped(), 12346)


# {name: the flow}
FLOWS = {
    "newgame": one(NEWGAME, SEED, shipped),
    "fight": one(FIGHT, 164, shipped),
    "overland": one(OVERLAND, 121, road),
    "saves": saves,
    "views": views,
    "ending": ending,
    "walks": walks,
    "toggles": toggles,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) + " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--keys", help="play these keys instead of a flow's")
    parser.add_argument("--seed", type=lambda s: int(s, 0), default=SEED, help="RandSeed at main's menu, with --keys")
    parser.add_argument("--saves", help="the saved games' folder, with --keys (default the game's own; copied)")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_play")
    v = checklib.Verdict()
    if opts.keys is not None:
        files = {f.name: f.read_bytes() for f in pathlib.Path(opts.saves).iterdir()} if opts.saves else shipped()
        play(v, work, "try", opts.keys, files, opts.seed)
        return v.finish()
    for name in opts.flows.split(","):
        if name not in FLOWS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        FLOWS[name](v, work, name)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
