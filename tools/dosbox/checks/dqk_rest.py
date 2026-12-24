#!/usr/bin/env python3
"""The Dark Queen of Krynn's rest in the adventure's camp (Rest, the camp's menu's "Rest": 7070:0aac
and 1396:06dc, 0d7d, 07f6, 041c, 04de, 05e7; the rest's interruption's vectors, 5f07:0b3b) in the
original and in eclplay (DARK-QUEEN.md's step 4, part 45a: dqk-45a-rest; docs/checks.md, "Checks
against the original": dqk_rest). Both sides start as dqk_camp's walk does (saved game A, or a
fixture of dqk_modify.modified), then Encamp (e) and the flow's keys, step by step.

Each step compares the screen (RGB; the mouse's pointer masked, the camping picture masked where it
animates: DS:c2ef above 0, as dqk_camp does), the variables 0x0001-0x0400, the RandSeed, the mode
(DS:ae57, eclplay's "mode"), the party's records (eclplay --records, bytes 0x44 on: the pointer fields
0-0x43 are masked, the port holds none) and the effect chains (eclplay --effects, dqk_fight's
chains_agree). A step marked `tick` has a key that lands in a rest at a tick that may differ between the
original and eclplay: the clock and the rest time line are masked on its screen, and the variables the
clock and the moons change (TICK_VARS) are not compared. The RandSeed is copied before Encamp and must
agree at every step: the memory cache's purges, whose random(3) (27fa:0f2c) comes when the original's
heap is short and so varies from run to run, draw nothing in the box (dqk_fight_lib.freeze_purges).

The flows (--flows, one or more of them):
  plain   saved game A: Rest (r), Add (a), Rest (r): a five-minute rest (the clock, one tick, no draw).
  day     ROLAND's hit points 100 and TIMASALIN's 30; Rest, Days (d), Add (a), Rest: a day's rest, 288
          ticks: the healing each day, the moons, and the interruption's roll every 16th tick (the
          vector's 0x2b 16, 0x2c 1: DS:0x2b and 0x2c are left as the vector set them).
  broken  saved game A, eclplay's --seed 3 (the first roll at the 16th tick is 1: the rest is
          interrupted at once): Rest, Hours (h), Add twice (a, a), Rest: two hours, "Your repose is
          suddenly interrupted!", the vectors 3 and 4 (5f07:0b3b), then the adventure's screen.
  stop    saved game A: Rest, Days, Add, Rest; a key during the rest (x), No (n), another key (x),
          Yes (y): "Stop Resting?" redraws the time, No goes on, Yes ends the rest and drops the time left.
  timers  (part 45c) the fixture of probes/mk45.py's timers: Rest, Add three times, Rest: 15 minutes; the timers
          0x3e, 0x2b and 0x16 run out in the rest (the mending's heal, the drain's "is weakened").
  timers2 the fixture timers2: Rest, Add, Rest; Rest, Add twice, Rest: 5 then 10 minutes; 0x2c and 0x16. TIMASALIN goes
          from 10 hit points to 9 and 8: the member's row drawn again (5e22:0065) leaves the 1 of the 10.
  deaths  the fixture deaths, eclplay's --seed 21: Up (WALKER selected: 0xc4's row draws the name in grey), Rest,
          Add twice, Rest: 10 minutes; the rot's death and the green fire's 1d8 of 1 (WALKER to 1 hit point, "is turning to green fire!").
  deaths2 the same with --seed 1: the green fire's 1d8 is 2 or more (WALKER goes down: "Goes Down", "is engulfed").
  study   TIMASALIN's marks (Bless twice, 0xce and 0xcf, and the special Detect Magic, 0xd0, 0xbc) on saved
          game A: Rest, Mins, Subtract, Rest (r, m, s, r): a rest a tick short of the 57 the three need, so
          the third (tick 57; the others at 51 and 54, "has memorized", one draw each) stays marked: a spell
          learned at the wrong tick shows. Then Rest, Rest (r, r): four hours again, the third at tick 51.
          The vector's 0x2b 16 rolls at every 16th tick, and eclplay's --seed STUDY_SEED lets none interrupt.
  fix     (part 47a) the fixture fix: Fix (f), then Fix again (nothing to do): the first pass's rest, the cures and
          the healing (ROLAND raised, CINDER's flesh, ROARK's mind and blindness, WALKER detoxified), the second rest.
  fixlevels (part 47a) the fixture fixlevels: TIMASALIN selected (\\v), Fix (f): ROLAND resurrected and healed, a
          Restoration of TIMASALIN's cleric 9 to 12 from one slot a day.
  fixbroken (part 47a) the fixture fix and eclplay's --seed 3: Fix (f) is interrupted at the 16th tick (the rest
          is the first's): nothing cured or healed, the green fire added again, then the 3D view.
  fixlate (part 47a) the fixture fix and eclplay's --seed 16: Fix (f) is interrupted in the second rest: the first
          pass's cures and healing stay, then the 3D view.

    python3 tools/dosbox/checks/dqk_rest.py [--workdir DIR] [--flows plain,day] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import dataclasses
import pathlib
import shutil
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import checklib  # noqa: E402
import dqk_camp  # noqa: E402
import dqk_fight  # noqa: E402
import dqk_fight_lib  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_modify  # noqa: E402

cokbox = checklib.cokbox
ROOT = cokbox.ROOT
GAME = ("--game", "dark-queen")
VARIABLES = 0x400
RECORD = 0x19E
DS_MODE = 0xAE57
DS_RESTING = 0xAF40          # DS:af40: rest_active (1 while the rest runs; 1396:0d7d sets and clears it)
DS_SEED = dqk_lib.DS_SEED    # DS:ca0e
C2EF = dqk_camp.C2EF
POINTER = dqk_camp.POINTER
PICTURE = dqk_camp.PICTURE
# The rest time line (row 0x11, "REST TIME: 00:00:00") and the clock and day at the status line:
# drawn at the tick a key lands, so masked where a key lands in a rest (tick).
ROW_TIME = (0, 136, 320, 8, "the rest time line (drawn at the tick the key lands)")
CLOCK = (128, 96, 72, 32, "the clock and the day (drawn at the tick the key lands)")
# The variables the clock and the moons change as ticks pass (5-11: the clock; 0x1fa-0x1ff: the moons).
TICK_VARS = frozenset(list(range(5, 12)) + list(range(0x1FA, 0x200)))
# eclplay's --seed that makes the first roll at the 16th tick 1: the state's mode is 4 (the adventure's
# screen, not the camp's 2) after `broken`'s keys. Found by N = 1, 2, ...: N = 3 is the first; 128, 185,
# 310 and 367 follow.
BROKEN_SEED = 3
WALK_DAY = {0: {0x198: 100}, 1: {0x198: 30}}  # ROLAND's and TIMASALIN's hit points (the `day` fixture)
# TIMASALIN's memorised bytes marked to learn (+0xce.. at bit 7): Bless twice and the special Detect Magic.
WALK_STUDY = {1: {0xCE: 0x81, 0xCF: 0x81, 0xD0: 0xBC}}
# eclplay's --seed for `study` (None: its default, which lets none of the rolls at the vector's 0x2b 16
# (ticks 16, 32, 48 and on) interrupt the rest; seed 3 is the interrupted one, as in `broken`).
STUDY_SEED = None
# part 47a (dqk-47a-fix): a member made dead for Fix's flows (ROLAND and WALKER), and the fixtures of the four
# flows: `fix` (the first pass's cures and the second pass's) and `fixlevels` (Restoration and Resurrection).
FIX_DEAD = {0x64: 6, 0x18b: 0, 0x198: 0}
FIX_FIXTURES = {
    "fix": {"changes": {0: FIX_DEAD, 1: {0x198: 30, 0x16C: 1, 0x15B: 0x5B, 0x17E: 1, 0x165: 1, 0xCE: 0x81},
                        2: {0x64: 7, 0x18B: 0}, 5: FIX_DEAD},
            "rewrites": {1: {0: (0xC4, 12, 0xFF, 1)}, 3: {0: (0x21, 5000, 8, 1)},
                         4: {0: (0x44, 5000, 8, 1), 1: (0x21, 5000, 8, 1), 2: (0x24, 5000, 8, 1)},
                         5: {0: (0x37, 0, 0xFF, 0), 1: (0x24, 5000, 8, 1)}}},
    "fixlevels": {"changes": {0: FIX_DEAD, 1: {0x198: 30, 0x17E: 1, 0x165: 1, 0x9E: 13, 0xA3: 8, 0xBE: 90},
                              2: {0x64: 7, 0x18B: 0}, 3: {0x16C: 1, 0x16D: 1, 0x164: 1}, 4: FIX_DEAD,
                              5: {0x64: 7, 0x18B: 0}},
                  "rewrites": {1: {0: (0x21, 5000, 8, 1)}, 3: {0: (0x21, 5000, 8, 1)}}},
}
# eclplay's --seed for fixbroken (the first roll at the 16th tick is 1: the rest is interrupted at once, as `broken`'s
# seed 3 does) and for fixlate (the interruption in the second rest). Found in eclplay: 3 and 16.
FIX_BROKEN_SEED = 3
FIX_LATE_SEED = 16


@dataclasses.dataclass(frozen=True)
class Step:
    label: str
    keys: str            # typed after the previous step's keys (the camp's menu is E)
    wait: str            # "menu": a key is waited for; "rest": the rest ends (or is interrupted) first;
                         # "question": a key in the rest is waiting for an answer (Stop Resting?)
    tick: bool = False   # a key lands at a tick that differs between the original and eclplay: the key
                         # typed ahead (\[...\]) after a rest's Rest lands at the rest's first poll


@dataclasses.dataclass(frozen=True)
class Flow:
    name: str
    steps: tuple
    fixture: object = None   # bytes for SAVGAMA.QSV, None for saved game A
    seed: object = None      # eclplay's --seed, None for its default


# eclplay's --seed for the deaths: WALKER's green fire's 1d8 is what the flow reads. 21 gives 1 (WALKER to 1 hit point,
# "is turning to green fire!": the measured case); 1 gives 2 or more (WALKER to 0: the unmeasured case of the burn's step 3).
# Found by N = 1, 2, ... in eclplay (the seeds of 1 to 40 at the deaths fixture; 21, 22 and 23 give 1).
DEATHS_SEED = 21
DEATHS2_SEED = 1

FLOWS = {
    "plain": Flow("plain", (
        Step("the rest menu after r", "r", "menu"),
        Step("the rest menu after a", "a", "menu"),
        Step("the camp's menu after a five-minute rest", "r", "rest"),
    )),
    "day": Flow("day", (
        Step("the rest menu after r", "r", "menu"),
        Step("the rest menu after d", "d", "menu"),
        Step("the rest menu after a day is added", "a", "menu"),
        Step("the camp's menu after a day's rest", "r", "rest"),
    ), fixture="day"),
    "broken": Flow("broken", (
        Step("the rest menu after r", "r", "menu"),
        Step("the rest menu after h", "h", "menu"),
        Step("the rest menu after an hour is added", "a", "menu"),
        Step("the rest menu after two hours are added", "a", "menu"),
        Step("the adventure after the interrupted rest and its vectors", "r", "rest"),
    ), seed=BROKEN_SEED),
    "stop": Flow("stop", (
        Step("the rest menu after r", "r", "menu"),
        Step("the rest menu after d", "d", "menu"),
        Step("the rest menu after a day is added", "a", "menu"),
        Step("Stop Resting? after a key during the rest", "r\\[x\\]", "question", tick=True),
        Step("Stop Resting? again after No and another key", "n\\[x\\]", "question", tick=True),
        Step("the camp's menu after Yes (the time left dropped)", "y", "rest", tick=True),
    )),
    "study": Flow("study", (
        Step("the rest menu after r", "r", "menu"),
        Step("the rest menu after five minutes are taken off", "ms", "menu"),
        Step("the camp's menu after 56 ticks (two of the three learned)", "r", "rest"),
        Step("the rest menu for the third", "r", "menu"),
        Step("the camp's menu after the third is learned", "r", "rest"),
    ), fixture="study", seed=STUDY_SEED),
    # part 45c (dqk-45c-tails): the timers running out in a rest (0x3e, 0x2b, 0x16; 0x2c, 0x16) and the deaths in it (0xb9,
    # 0xac, 0xc4). The ORIGINAL_WALK's minutes are the fixture's less what the walk takes.
    "timers": Flow("timers", (
        Step("the rest menu after r", "r", "menu"),
        Step("the rest menu after a", "a", "menu"),
        Step("the rest menu after a second", "a", "menu"),
        Step("the rest menu after a third", "a", "menu"),
        Step("the camp's menu after a 15-minute rest", "r", "rest"),
    ), fixture="timers"),
    "timers2": Flow("timers2", (
        Step("the rest menu after r", "r", "menu"),
        Step("the rest menu after a", "a", "menu"),
        Step("the camp's menu after a five-minute rest", "r", "rest"),
        Step("the rest menu after r again", "r", "menu"),
        Step("the rest menu after a second", "a", "menu"),
        Step("the rest menu after a third", "a", "menu"),
        Step("the camp's menu after a 10-minute rest", "r", "rest"),
    ), fixture="timers2"),
    "deaths": Flow("deaths", (
        Step("the camp's menu with WALKER selected", "\\^", "menu"),
        Step("the rest menu after r", "r", "menu"),
        Step("the rest menu after a", "a", "menu"),
        Step("the rest menu after a second", "a", "menu"),
        Step("the camp's menu after a 10-minute rest", "r", "rest"),
    ), fixture="deaths", seed=DEATHS_SEED),
    "deaths2": Flow("deaths2", (
        Step("the rest menu after r", "r", "menu"),
        Step("the rest menu after a", "a", "menu"),
        Step("the rest menu after a second", "a", "menu"),
        Step("the camp's menu after a 10-minute rest", "r", "rest"),
    ), fixture="deaths2", seed=DEATHS2_SEED),
    # part 47a (dqk-47a-fix): the camp's Fix (f) on the fixtures above; "menu" after a Fix that has nothing to do
    "fix": Flow("fix", (
        Step("the camp's menu after Fix", "f", "rest"),
        Step("the camp's menu after a second Fix (nothing to do)", "f", "menu"),
    ), fixture="fix"),
    "fixlevels": Flow("fixlevels", (
        Step("the camp's menu with TIMASALIN selected", "\\v", "menu"),
        Step("the camp's menu after Fix", "f", "rest"),
    ), fixture="fixlevels"),
    "fixbroken": Flow("fixbroken", (
        Step("the 3D view after the interrupted Fix", "f", "rest"),
    ), fixture="fix", seed=FIX_BROKEN_SEED),
    "fixlate": Flow("fixlate", (
        Step("the 3D view after Fix's second rest is interrupted", "f", "rest"),
    ), fixture="fix", seed=FIX_LATE_SEED),
}


@dataclasses.dataclass
class Port:
    shot: object
    log: str
    vars: bytes
    mode: int
    seed: int
    records: list
    effects: pathlib.Path


# part 45c (dqk-45c-tails): the fixtures of the timers and the deaths, as probes/mk45.py makes them but for
# timers2's hit points (the rewrites are the nodes (id, minutes, value, flag) of a member's chain; the changes its record bytes).
TIMERS_FIXTURES = {
    "timers": {"rewrites": {1: {0: (0x3e, 7, 8, 1)}, 3: {0: (0x2b, 12, 8, 1)},
                            4: {0: (0x37, 0, 0xff, 0), 1: (0x16, 22, 8, 1)}},
               "changes": {1: {0x198: 30}}},
    "timers2": {"rewrites": {1: {0: (0x2c, 7, 8, 1)}, 4: {0: (0x37, 0, 0xff, 0), 1: (0x16, 12, 8, 1)}},
                "changes": {1: {0x198: 10}}},
    "deaths": {"rewrites": {3: {0: (0xb9, 900, 0xff, 1)}, 4: {0: (0xac, 7, 0x3f, 1)}, 5: {0: (0xc4, 12, 0xff, 1)}},
               "changes": {0: {0x198: 50}, 1: {0xce: 0x24, 0xcf: 0x24}, 5: {0x198: 2}}},
}
TIMERS_FIXTURES["deaths2"] = TIMERS_FIXTURES["deaths"]


def fixture_bytes(name):
    if name == "day":
        return dqk_modify.modified(changes=WALK_DAY)
    if name in TIMERS_FIXTURES:
        return dqk_modify.modified(**TIMERS_FIXTURES[name])
    if name == "study":
        return dqk_modify.modified(changes=WALK_STUDY)
    if name in FIX_FIXTURES:
        return dqk_modify.modified(**FIX_FIXTURES[name])
    return None


def port_run(work, name, keys, fixture=None, seed=None):
    """eclplay from the start menu's Load (dqk_camp.START) and KEYS: its last shot, log, the
    variables, mode, RandSeed (its --state), the party's records (the raw records) and effects."""
    saves = work / f"saves-{name}"
    if saves.exists():
        shutil.rmtree(saves)
    shutil.copytree(dqk_lib.ASSETS / "SAVE", saves)
    if fixture is not None:
        (saves / "SAVGAMA.QSV").write_bytes(fixture)
    shots = work / f"shots-{name}"
    if shots.exists():
        shutil.rmtree(shots)
    paths = {k: work / f"{k}-{name}.{ext}" for k, ext in
             (("vars", "bin"), ("state", "txt"), ("records", "bin"), ("effects", "txt"))}
    args = [str(cokbox.ECLPLAY), *GAME, "--mouse", "--start-menu", "--saves", str(saves),
            "--shots", str(shots), "--keys", keys, "--vars", str(paths["vars"]),
            "--state", str(paths["state"]), "--records", str(paths["records"]),
            "--effects", str(paths["effects"])]
    if seed is not None:
        args += ["--seed", str(seed)]
    result = subprocess.run([*args, str(dqk_lib.ASSETS)], capture_output=True, text=True,
                            cwd=ROOT, timeout=300)
    log = result.stdout + result.stderr
    (work / f"port-{name}.txt").write_text(log)
    files = sorted(shots.glob("*.bmp"), key=lambda p: int(p.stem))
    if not files:
        raise cokbox.BoxError(f"eclplay wrote no screen for {name}: {log[-300:]}")
    shot = cokbox.RGBScreen.load(files[-1])
    state = dict(line.split(maxsplit=1) for line in paths["state"].read_text().splitlines()
                 if line.split(maxsplit=1)[0] in ("mode", "seed"))
    raw = paths["records"].read_bytes()
    members = (len(raw) - 3) // RECORD
    records = [raw[i * RECORD:(i + 1) * RECORD] for i in range(members)]
    return Port(shot, log, paths["vars"].read_bytes(), int(state["mode"]),
                int(state["seed"], 16), records, paths["effects"])


# A record's pointer fields, bytes 0-0x43: the next record (0), the effect chain (4), the items (8),
# the 13 readied slots (0x0c-0x3f) and the combat record (0x40). The port's record holds none of them
# (dqk_fight.POINTER_BYTES: "the port has none"), so they are masked on both sides; the effect chains
# are compared by eclplay's --effects above.
POINTER_BYTES = range(0, 0x44)


def record_differences(original, port):
    """The party's records, per member, byte for byte from 0x44 on (the pointer fields masked)."""
    if len(original) != len(port):
        return {"members": (len(original), len(port))}
    diffs = {}
    for member, (o, p) in enumerate(zip(original, port)):
        for k in range(POINTER_BYTES.stop, RECORD):
            if o[k] != p[k]:
                diffs[f"member {member + 1} +{k:#x}"] = (o[k], p[k])
    return diffs


def still_text(box, seconds=1.6):
    """Wait until the text window and RandSeed have been still for SECONDS: a timed message ends
    and the game's wait for a key is the next one (wait_key alone returns inside a message)."""
    last, last_seed, since = None, None, time.monotonic()
    while time.monotonic() - since < seconds:
        now = (box.ds_dword(DS_SEED), box.screenshot().region(0, 130, 320, 70))
        if now != (last_seed, last):
            last_seed, last, since = now[0], now[1], time.monotonic()
        time.sleep(0.1)


def type_step(box, step):
    """The step's keys in the original. A key typed ahead after a key (`r\\[x\\]`: Rest, then x) goes in
    as soon as the first key is taken: a rest runs a tick in about a millisecond, so the box's usual
    wait for the key (Box.key, polling every 10 ms) would let the rest run to its 16th tick before x
    lands, and the roll would draw. Here the first key is typed, then x as the next buffer read
    returns empty."""
    if "\\[" not in step.keys:
        box.keys(step.keys)
        return
    head, group = step.keys.split("\\[")
    for ch in head:
        box.wait_input()
        box.push_key(cokbox.key_word(ch))
        while box.buffer():
            pass
    for ch in group.rstrip("\\]"):
        box.push_key(cokbox.key_word(ch))


def settle(box, wait):
    """The original's state after a step's keys: a rest's end (or interruption) and its text, a
    question's wait, or a menu's key wait."""
    if wait == "rest":
        time.sleep(1)                 # the rest starts after its key is taken
        while box.ds_byte(DS_RESTING):
            time.sleep(0.1)
        still_text(box)
    elif wait == "question":
        time.sleep(1)                 # the rest's key is read, then the question is drawn
    return dqk_camp.wait_key(box)


def masks_for(box, tick):
    masks = [POINTER]
    if box.read(box.ds * 16 + C2EF, 1) != b"\0":
        masks.append(PICTURE)
    if tick:
        masks.extend([ROW_TIME, CLOCK])
    return masks


def compare(verdict, flow, box, label, shot, port, masks, tick, work):
    verdict.screen(f"{flow}: {label}", shot, port.shot, masks=masks, work=work)
    original = dqk_fight.block_vars(box)
    addresses = [a for a in range(1, VARIABLES + 1) if not (tick and a in TICK_VARS)]
    verdict.value(f"{flow}: the variables 0x0001-0x0400 at {label}"
                  + (" (the clock and the moons not compared: the tick)" if tick else ""),
                  dqk_camp.differing(original, port.vars, addresses), {})
    verdict.value(f"{flow}: RandSeed at {label}", box.ds_dword(DS_SEED), port.seed)
    verdict.value(f"{flow}: the mode at {label}", box.ds_word(DS_MODE), port.mode)
    original_records = [raw for _, raw in dqk_fight_lib.records(box)]
    verdict.value(f"{flow}: the party's records at {label} (far pointers masked)",
                  record_differences(original_records, port.records), {})
    dqk_fight.chains_agree(verdict, dqk_fight_lib.effect_chains(box), port.effects,
                           f" at {label} ({flow})")


def run_flow(verdict, flow, work, verbose):
    fixture = fixture_bytes(flow.fixture) if flow.fixture else None
    seed = flow.seed
    ported = [port_run(work, f"{flow.name}-0", dqk_camp.START + "E", fixture, seed)]
    typed = ""
    for n, step in enumerate(flow.steps, 1):
        typed += step.keys
        ported.append(port_run(work, f"{flow.name}-{n}", dqk_camp.START + "E" + typed,
                               fixture, seed))
    for port in ported:
        if "not yet ported" in port.log:
            verdict.check(False, f"{flow.name}: the port runs its keys (no stop)",
                          port.log.strip().splitlines()[-1])
    files = {"SAVE/SAVGAMA.QSV": fixture} if fixture is not None else None
    box_dir = work / f"box-{flow.name}"
    with cokbox.Box(workdir=box_dir, game="dark-queen", verbose=verbose, timeout=900,
                    files=files) as box:
        for _ in range(600):
            shot = box.screenshot()
            if (shot.width, shot.height) == (320, 200) and len(shot.colours()) >= 8:
                break
            box.settle(0.1)
        dqk_lib.escape_title(box)
        freeze = (box.ds - 0x422E + 0x261B) * 16 + 0x05BE   # dqk_menus' freeze_cycles
        if box.read(freeze, 1) != b"\x55":
            raise cokbox.BoxError("261b:05be is not where it was expected")
        box.write(freeze, b"\xcb")
        dqk_lib.load_saved_game(box)
        box.keys("b")
        box.settled(tolerance=64)
        _, _, answer = dqk_lib.protection(box)
        box.keys(answer + "\\r")
        box.settled(tolerance=64)
        box.keys(dqk_camp.ORIGINAL_WALK)
        box.settled(tolerance=64)

        # The RandSeed is eclplay's at the camp's menu (its --state), which is its seed before Encamp too:
        # the entry draws nothing but the memory cache's purges, frozen here.
        dqk_fight_lib.freeze_purges(box)
        box.set_seed(ported[0].seed)
        box.keys("e")
        shot = dqk_camp.wait_key(box)
        compare(verdict, flow.name, box, "the camp's menu", shot, ported[0], masks_for(box, False),
                False, work)
        for n, step in enumerate(flow.steps, 1):
            type_step(box, step)
            shot = settle(box, step.wait)
            compare(verdict, flow.name, box, step.label, shot, ported[n],
                    masks_for(box, step.tick), step.tick, work)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--workdir")
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS))
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_rest")
    verdict = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in FLOWS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        run_flow(verdict, FLOWS[name], work, opts.verbose)
    return verdict.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
