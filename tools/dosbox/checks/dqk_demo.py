#!/usr/bin/env python3
"""The Dark Queen of Krynn's demonstration in DOSBox-X against the original (DARK-QUEEN.md's step 4, part 51f:
dqk-51f-demo; docs/checks.md, "Checks against the original": dqk_demo).

RandSeed is set at main's menu (0x3039, but `won`'s own), then `d`: block 7's start, its texts, three companions and its battle
(29 records, 3 and 26, 10 of them GORGONs not active) fought by the computer. No saved game is read or written.
The run is the same each time in the original (measured twice: the same draws at every turn), so every flow
compares exact seeds. Five flows (--flows, default all of them):

- whole: no key. The battle is lost in its fourth round, the script goes on, then the title and main's menu.
- won: no key, from WON_SEED: the enemies fall in the fifth round (one in nine demonstrations is won; the port
  found the seed), no "Continue Battle?" is asked, the script goes on as after a lost one.
- fire: no key, from FIRE_SEED, a battle in which a FIRESHADOW immolates with more than eight beside it. The original
  copies them into a frame of eight words (78e4:2f61): the ninth goes over its saved BP, is burnt all the same, and the
  game hangs as the routine returns. So this flow's original is a copy of DQK.EXE with that frame made longer
  (longer_frame, five bytes), which does all else as it did: it plays the battle to its end, and the port with it.
- escape: Escape typed in the battle's second round, in turn ESCAPE_TURN or a turn just after it.
- begin: Escape typed as COMBAT runs, before the first turn: dropped by its setup (2093:0136 at 59c7:1985, 1e47,
  1e50, 1e59), which ends the demonstration all the same: the first round has no turn (5045:065b goes to the test
  at 0734).

The original is watched as it plays: (mode, round, turn, RandSeed), read over and over from its data segment. In
`whole` each of these is held against the port's RandSeed at that turn (eclplay's --battle-polls), and the
battlefield and the combatants' places at the first turn against eclplay's --combat-map.

The two programs do not see the Escape at the same poll, nor need they: a key read anywhere in a turn (the
computer's 5bb8:1066 or the turn's end 5045:06df) sets DS:a890 and draws nothing, and the battle ends after that
turn. The turn it ended after is read from the original (DS:bd2d and ae4c stay as the battle left them), and
eclplay's Escape is typed in that turn (--escape-at). At main's menu the RandSeed (the title makes 20 draws: none
after a key), the 1 KB of variables, the mode, the party (none) and the screen must agree.

    python3 tools/dosbox/checks/dqk_demo.py [--flows whole,won,escape,begin] [--workdir DIR] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import checklib  # noqa: E402
import cokbox  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_fight  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_levels  # noqa: E402
import dqk_lib  # noqa: E402

FLOWS = ["whole", "won", "fire", "escape", "begin"]
SEED = dqk_ecl.SEED             # RandSeed at main's menu
WON_SEED = 0x4FE65F2F           # ... in `won`
FIRE_SEED = 1423                # ... in `fire`: the original as shipped hangs in round 5's turn 3 (measured)
ESCAPE = 0x011B                 # the BIOS's word: scan code 1, 0x1b
DS_DEMO = 0xAE59
MENU_TIME = 0x4B0               # DS:c5ce at main's menu after a demonstration (5ebd:041a)
SECONDS = 150                   # the demonstration to main's menu: about 45 s
# Escape in `escape`: the round (DS:ae4c, from 0) and the first turn (DS:bd2d) it is typed in.
ESCAPE_ROUND, ESCAPE_TURN = 1, 7
# Measured in the original, twice: RandSeed as the battle begins (COMBAT, 5045:05a8) and at main's menu after it,
# and the two sides (DS:b7f2, b7f3) as the battle left them.
MEASURED = {"whole": (0x3FA12640, 0xBCEC6959, [0, 7]), "won": (0x2CEE593E, 0x9C5226C8, [1, 0]),
            "fire": (0xF84E141E, 0x66BAA468, [0, 11])}
COMBAT_OP = 0x24                # COMBAT, block 7's at 8500: its keys are tested once it is over (5f07:0f7d)
# 78e4:3006, the immolation's second loop up to its side test: once in DQK.EXE.
IMMOLATE_LOOP = bytes.fromhex("8a46efb4008bd84bd1e38d46f003d8368b1fd1e3d1e3c49ff8b22680bf8b0100746dc706bdbe0100ff7608ff7606")
DRAWS = 20000                   # more than a demonstration makes (3936)


def draw_table(seed):
    """Each RandSeed after SEED, main's menu's: its number of draws. The original writes it a word at a time, the
    high one first, so a draw half written (the next one's high word, this one's low) counts as this one."""
    out, x = {}, seed
    for n in range(DRAWS):
        out[x] = n
        last, x = x, (x * 0x6D25 + 1) & 0xFFFFFFFF
        out.setdefault((x & 0xFFFF0000) | (last & 0xFFFF), n)
    return out


def before_title(seed):
    """eclplay's --seed for RandSeed SEED at main's menu: the title's draws back (dqk_levels.MENU_DRAWS)."""
    for _ in range(dqk_levels.MENU_DRAWS):
        seed = (seed - 1) * pow(0x6D25, -1, 1 << 32) % (1 << 32)
    return seed


def port(work, name, seed, *args):
    """eclplay's demonstration from the title (Escape) and main's menu (Demo) to main's menu again."""
    folder = work / f"port-{name}"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir()
    result = subprocess.run(
        [str(cokbox.ECLPLAY), "--game", "dark-queen", "--start-menu", "--seed", str(before_title(seed)),
         "--mouse", "--saves", str(folder), "--vars", str(folder / "vars"), "--state", str(folder / "state"),
         "--records", str(folder / "rec"), "--shots", str(folder / "shots"), "--combat-map", str(folder / "map"),
         "--battle-polls", str(folder / "polls"), *args, "--keys", "\\k\\eD", str(dqk_lib.ASSETS)],
        capture_output=True, text=True, cwd=cokbox.ROOT, timeout=120)
    log = result.stdout + result.stderr
    (work / f"port-{name}.txt").write_text(log)
    shots = sorted((folder / "shots").glob("*.bmp"), key=lambda p: int(p.stem))
    polls = [line.split() for line in (folder / "polls").read_text().splitlines()]
    return dict(log=log, state=dict(line.split(" ", 1) for line in (folder / "state").read_text().splitlines()),
                vars=(folder / "vars").read_bytes(), records=len((folder / "rec").read_bytes()) // L.RECORD,
                polls=[(int(r), int(t), int(s, 16)) for r, t, s in polls], map=(folder / "map").read_text(),
                shot=cokbox.RGBScreen.load(shots[-1]) if shots else None)


def sample(box):
    """(mode, round, turn, RandSeed), None where the round or the turn moved meanwhile."""
    before = box.ds_word(L.DS_MODE), box.ds_byte(L.DS_ROUND), box.ds_byte(L.DS_TURN)
    seed = box.ds_dword(L.DS_SEED)
    after = box.ds_word(L.DS_MODE), box.ds_byte(L.DS_ROUND), box.ds_byte(L.DS_TURN)
    return (*before, seed) if before == after else None


def longer_frame():
    """DQK.EXE's bytes with the FIRESHADOW's immolation (78e4:2f61) given a frame of 23 words for the combatants it copies,
    not 8: sub sp,12h becomes 40h, and the four lea of the frame, [bp-10h], [bp-40h]."""
    exe = bytearray((dqk_lib.ASSETS / "DQK.EXE").read_bytes())
    at = exe.find(IMMOLATE_LOOP) - 0xA5     # the loop's body, 78e4:3006
    leas = [k for k in range(at, at + 0x148) if exe[k:k + 3] in (b"\x8d\x46\xf0", b"\x8d\x56\xf0")]
    if exe.count(IMMOLATE_LOOP) != 1 or exe[at:at + 6] != b"\x55\x8b\xec\x83\xec\x12" or \
            [k - at + 0x2F61 for k in leas] != [0x2FEB, 0x3010, 0x3045, 0x3079]:
        raise cokbox.BoxError("78e4:2f61 is not where it was expected in DQK.EXE")
    exe[at + 5] = 0x40
    for k in leas:
        exe[k + 2] = 0xC0
    return bytes(exe)


def original(work, name, seed, typed, exe=None):
    """The original's demonstration: its samples, the battlefield at the first turn, and main's menu after it.
    TYPED(box, mode, round, turn) says when the Escape goes into the BIOS's buffer (None: never). EXE: DQK.EXE's bytes in
    place of the user's (longer_frame)."""
    files = {k: v for k, v in L.files(b"").items() if k == L.DQK_CFG}
    if exe is not None:
        files["DQK.EXE"] = exe
    out = dict(samples=[], field=None, typed=None)
    with cokbox.Box(workdir=work / f"box-{name}", game="dark-queen", timeout=900, files=files) as box:
        dqk_ecl.wait_screen(box)
        dqk_lib.escape_title(box)
        L.freeze_purges(box)
        box.set_seed(seed)
        box.keys("d")
        end = time.monotonic() + SECONDS
        while box.ds_word(dqk_lib.DS_MAIN_TIMEOUT) != MENU_TIME or box.ds_byte(DS_DEMO) == 0:
            if time.monotonic() > end:
                raise cokbox.BoxError(f"main's menu did not come back in {SECONDS} s")
            s = sample(box)
            if s is None:
                continue
            if not out["samples"] or out["samples"][-1] != s:
                out["samples"].append(s)
            if s[0] == 5 and s[1:3] == (0, 1) and out["field"] is None:
                field = L.battlefield(box)
                places = L.combatants(box)[:box.ds_byte(L.DS_COMBATANT_COUNT) - 1]
                out["records"] = len(L.records(box))
                out["sides"] = [box.ds_byte(L.DS_SIDE_PARTY), box.ds_byte(L.DS_SIDE_ENEMY)]
                out["field"] = field["cells"], [(c["x"], c["y"], c["size"]) for c in places]
            if typed is not None and out["typed"] is None and typed(box, *s[:3]):
                if not box.push_key(ESCAPE):
                    raise cokbox.BoxError("the BIOS's buffer is full")
                out["typed"] = s[:3]
        out["shot"] = box.settled(quiet=1.0, tolerance=0)
        out["shot"].save_png(work / f"orig-{name}.png")
        out.update(round=box.ds_byte(L.DS_ROUND), turn=box.ds_byte(L.DS_TURN), seed=box.ds_dword(L.DS_SEED),
                   mode=box.ds_word(L.DS_MODE), left=[box.ds_byte(L.DS_SIDE_PARTY), box.ds_byte(L.DS_SIDE_ENEMY)],
                   vars=dqk_fight.block_vars(box), party=len(L.records(box)))
    return out


def outside(samples, polls, last, number):
    """The original's SAMPLES in the battle whose RandSeed is not one the port has at that round and turn. POLLS
    are the port's (the turn's end among them, DS:bd2d counted on after it), LAST its RandSeed's number as the
    battle ends. A sample of turn T lies from the first poll of turn T - 1 to the last of T; between two rounds the
    turn is still the old one's, and the round is counted on before its last draws. A poll before a round's first turn
    (turn 0) must be one of the port's own."""
    turns, rounds, zero = {}, {}, set()
    for r, t, seed in polls:
        n = number[seed]
        if not t:
            zero.add((r, n))
        if t:
            turns.setdefault((r, t), []).append(n)
            rounds.setdefault(r, []).append(n)
    start = number[polls[0][2]]
    wrong = []
    for mode, r, t, seed in samples:
        if mode != 5:
            continue
        n = number.get(seed, -1)
        low = turns[(r, t - 1)][0] if (r, t - 1) in turns else rounds[r - 1][-1] if r - 1 in rounds else start
        spans = [(low, turns[(r, t)][-1])] if (r, t) in turns else []
        for a in (r - 1, r):  # after round a's last turn, up to the next round's first
            if a in rounds:
                spans.append((rounds[a][-1], rounds[a + 1][0] if a + 1 in rounds else last))
        if r == 0 and t <= 1:
            spans.append((start, rounds[0][0]))
        if not any(a <= n <= b for a, b in spans) and not (t == 0 and (r, n) in zero):
            wrong.append((r, t, n))
    return wrong


def port_places(text):
    """--combat-map's cells (hex) and the combatants' (x, y, size)."""
    lines = text.splitlines()
    cells = "".join(line for line in lines if re.fullmatch(r"[0-9a-f]{100}", line))
    return cells, [tuple(map(int, m.groups())) for m in re.finditer(r": at (-?\d+),(-?\d+) size (\d+) ", text)]


def at_menu(v, work, name, o, p):
    """Main's menu after the demonstration, both programs."""
    last = p["log"].strip().splitlines()[-1:] or [""]
    v.check(last[0].startswith("(out of keys") and "not yet ported" not in p["log"] and
            p["log"].count("menu: Play Demo Quit") == 2,
            f"{name}: eclplay is back at main's menu with nothing unported", last[0])
    v.value(f"{name}: RandSeed at main's menu", f"{o['seed']:08x}", p["state"]["seed"])
    v.value(f"{name}: the mode there", o["mode"], int(p["state"]["mode"]))
    v.value(f"{name}: no party there", o["party"], p["records"])
    n = min(len(o["vars"]), len(p["vars"]))
    differing = [f"{k + 1:x}: original {o['vars'][k]:02x}, port {p['vars'][k]:02x}"
                 for k in range(n) if o["vars"][k] != p["vars"][k]]
    v.check(n >= 0x3FF and not differing, f"{name}: the variables there", ", ".join(differing[:8]))
    v.screen(f"{name}: main's menu", o["shot"], p["shot"], work=work)


def battle_end(v, name, o, p, number):
    """The battle's end: eclplay's `combat: seed` (after the last round) between the original's last sample in the
    battle and its first after it."""
    said = re.findall(r"^combat: seed (\d+)$", p["log"], re.M)
    ours = number.get(int(said[0]), -1) if len(said) == 1 else -1
    fight = [k for k, s in enumerate(o["samples"]) if s[0] == 5]
    before = number.get(o["samples"][fight[-1]][3], -1)
    after = number.get(o["samples"][fight[-1] + 1][3], -1)
    v.check(before <= ours <= after, f"{name}: the battle ends at the same draw",
            f"the port's {ours}, the original's from {before} to {after}")
    v.value(f"{name}: the battle's rounds", o["round"], len(re.findall(r"^round: \d+: ", p["log"], re.M)))
    return ours


def whole(v, work, name, seed, exe=None):
    number = draw_table(seed)
    battle, menu, left = MEASURED[name]
    o, p = original(work, name, seed, None, exe), port(work, name, seed)
    seeds = [s[3] for s in o["samples"] if s[0] == 5]
    v.check(seeds and number.get(seeds[0], 0) >= number.get(battle, DRAWS) and
            any(s[3] == battle for s in o["samples"]) and o["seed"] == menu and o["left"] == left,
            f"{name}: the original's RandSeed as the battle begins and at main's menu, and the sides left, are as "
            "measured", f"{o['seed']:08x}, sides {o['left']}")
    v.value(f"{name}: RandSeed as the battle begins", f"{battle:08x}", f"{p['polls'][0][2]:08x}")
    v.check(o["field"] is not None, f"{name}: the original's first turn is seen")
    if o["field"] is not None:
        v.value(f"{name}: the records and the sides at the first turn", (29, [3, 16]), (o["records"], o["sides"]))
        cells, places = port_places(p["map"])
        v.check(o["field"][0] == cells, f"{name}: the battlefield's cells at the first turn")
        v.value(f"{name}: the combatants' places and sizes at the first turn", o["field"][1], places)
    last = battle_end(v, name, o, p, number)
    wrong = outside(o["samples"], p["polls"], last, number)
    v.check(len(seeds) > 100 and not wrong, f"{name}: RandSeed at each round and turn of the battle",
            f"{len(seeds)} read" + (f"; outside the port's (round, turn, draw): {wrong[:6]}" if wrong else ""))
    v.value(f"{name}: the turn the battle ends in", o["turn"] - 1, p["polls"][-1][1])
    v.check("Continue" not in p["log"], f"{name}: no question at the battle's end")
    v.check("'WE WILL GATHER ARMIES" in p["log"], f"{name}: eclplay's script goes on after the battle")
    at_menu(v, work, name, o, p)


def broken(v, work, name, typed, setup):
    """The demonstration broken off by Escape: the turn it ended after read from the original."""
    number = draw_table(SEED)
    o = original(work, name, SEED, typed)
    ended = o["round"] - 1, o["turn"] - 1
    v.check(o["typed"] is not None, f"{name}: the Escape is typed in the original's battle",
            f"(mode, round, turn) {o['typed']}; the battle ends after round {ended[0]}'s turn {ended[1]}")
    if setup:
        v.value(f"{name}: the original's first round has no turn", ended, (0, 0))
    else:
        # DS:bd2d is counted on (5045:0679) before the turn's end tests the key (06d6): typed as it becomes T, the
        # Escape may be read at the end of turn T - 1; typed as turn T ends, in turn T + 1.
        _, r, t = o["typed"] or (0, 0, 0)
        v.check(ended[0] == r and t - 1 <= ended[1] <= t + 1, f"{name}: the battle ends after that turn",
                f"typed in {t}, ended after {ended[1]}")
    at = (0, 0) if setup else ended
    p = port(work, name, SEED, "--escape-at", f"{at[0]},{at[1]}")
    v.check("was not read" not in p["log"], f"{name}: eclplay reads the Escape", f"round {at[0]}, turn {at[1]}")
    v.value(f"{name}: the last turn", ended, p["polls"][-1][:2] if not setup else
            (0, len(re.findall(r"^turn: ", p["log"], re.M))))
    battle_end(v, name, o, p, number)
    v.check("'WE WILL GATHER ARMIES" not in p["log"], f"{name}: eclplay's script does not go on")
    at_menu(v, work, name, o, p)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) + " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_demo")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name == "whole":
            whole(v, work, name, SEED)
        elif name == "won":
            whole(v, work, name, WON_SEED)
        elif name == "fire":
            whole(v, work, name, FIRE_SEED, longer_frame())
        elif name == "escape":
            broken(v, work, name, lambda box, m, r, t: m == 5 and (r, t) >= (ESCAPE_ROUND, ESCAPE_TURN) and
                   t < 0x1E, False)
        elif name == "begin":
            broken(v, work, name, lambda box, m, r, t: box.ds_byte(dqk_lib.DS_OPCODE) == COMBAT_OP, True)
        else:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
