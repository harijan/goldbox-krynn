#!/usr/bin/env python3
"""The Dark Queen of Krynn's View's Lay on hands and Cure (menu items 5 and 6 of the sheet, 86b8:3200 and
3319), a former paladin's (177e:21bd), and the temple's View, which ends on a filtered key (7825:0bb5's DS:c2f5)
in the original and in eclplay (DARK-QUEEN.md's step 4, part 51c: dqk-51c-lay; docs/checks.md, "Checks against
the original": dqk_lay). Flows (--flows, default all of them):

- `lay` (saved game LAY: ROLAND a paladin of 11 at 61 hit points, TIMASALIN at 30, CINDER at 20 with 0xb9,
  ROARK dead, WALKER a human thief and former paladin of 9 with +0x88 1), from the camp's menu (dqk_camp's walk,
  Encamp): View of ROLAND, Lay with the picker on CINDER (two Downs): 20 to 42, 0xb9 gone, 0x8c on ROLAND; View's
  Exit; Up to WALKER; Lay with the picker on the first member at the most ("feels better", nothing gained); Cure
  with TIMASALIN picked: "cure anyway" Yes: +0x88 1 to 0 and 0x6e on WALKER; Cure gone from the bar; Escape.
- `lay2` (the same saved game): Lay with the picker on TIMASALIN (one Down): 30 to 52; View's Exit; two Downs to
  CINDER, whose sheet has no Lay and no Cure in its bar; Exit.
- `temple` (saved game A's temple fixture, as dqk_shops's cures): the temple's View ends on a key: Items' Escape
  (the temple's menu again), View and Items' Exit (View's menu again), View's Exit (the temple), Trade's picker
  Escape, Lay's picker Escape, Drop's coins' Escape (each back to the temple), a readied item's Trade in Items
  (its message; Items still), Escape, and the block's Exit (mode 4).

Each step is compared with what dqk_rest and dqk_shops compare (the screen in RGB, the block's variables, the
party's records with pointers masked, RandSeed, the mode, the effect chains at the last step). The camp flows
are dqk_rest's (the camp's menu first: its seed is eclplay's, set in the box before Encamp). A step's pause
(seconds before the keys) is the message's time the original needs before its key is read (the probes' `*N`).

    python3 tools/dosbox/checks/dqk_lay.py [--workdir DIR] [--flows lay,lay2,temple] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import dataclasses
import pathlib
import shutil
import struct
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: hlib, dqkecl
import checklib  # noqa: E402
import dqk_camp  # noqa: E402
import dqk_fight  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_modify  # noqa: E402
import dqk_rest  # noqa: E402
import dqk_shops  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_ecl_text  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402

cokbox = checklib.cokbox
VARIABLES = dqk_ecl.VARIABLES
HP = 0x198  # hit points (+0x198)
PALADIN = {0x5a: 3, 0xa6: 0, 0xa8: 11, 0x88: 2, 0x9b: 0}  # class 3, +0xa8 11, two cures, not an NPC


@dataclasses.dataclass(frozen=True)
class Step:
    label: str
    keys: str        # typed after the previous step's keys (the camp's menu is E)
    pause: float = 0  # seconds the original waits before the keys (a message's time, the probes' *N)


# The lay saved game (probes/fixtures51.py's 'lay', as dqk_shops' cure fixtures are made): the variables, each
# member's record bytes and its effect chain's nodes.
LAY_VARIABLES = {0x12: 4}
LAY_MEMBERS = {0: PALADIN, 1: {HP: 30}, 2: {HP: 20}, 4: {0x64: 6, HP: 0, 0x18b: 0},
               5: {0x58: 6, 0x5a: 6, 0xa5: 0, 0xaf: 9, 0x88: 1}}
LAY_EFFECTS = {2: [(0x5f, 0, 255, 0), (0xb9, 10, 255, 0)]}  # CINDER: a node per effect (id, minutes, value, flag)


def saved_game(variables, members, effects):
    """Saved game A with the variables, the members' bytes and the effect chains set (dqk_shops.cure_saved_game's
    shape: a chain's nodes are written over its old ones, the last one's next pointer nil)."""
    data = bytearray((dqk_lib.ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
    for a, v in variables.items():
        data[a - 1] = v
    for i, changes in members.items():
        at = dqk_shops._chars(bytes(data))[i][0]
        for off, v in changes.items():
            v = v if isinstance(v, bytes) else bytes([v])
            data[at + off:at + off + len(v)] = v
    for i, nodes in effects.items():
        at, size = dqk_shops._chars(bytes(data))[i]
        e = at + 0x19E + 17 * struct.unpack_from("<H", data, at + 8)[0]
        data[e:at + size] = dqk_shops._nodes(nodes)
        data[at + 4:at + 8] = b"\1\0\0\x50" if nodes else bytes(4)
    return bytes(data)


LAY_SAVED = saved_game(LAY_VARIABLES, LAY_MEMBERS, LAY_EFFECTS)

# The camp flows' steps (the keys after the camp's menu's E). The original's pauses are the probes' *N waits.
LAY_STEPS = [
    Step("View's sheet of ROLAND: Items Trade Drop Lay Cure Exit", "v"),
    Step("Lay: the picker on ROLAND", "l", 1),
    Step("Down: TIMASALIN", "\\v"),
    Step("Down: CINDER", "\\v"),
    Step("Select CINDER: 20 to 42, 0xb9 gone, 0x8c on ROLAND", "s", 7),
    Step("View's Exit: the camp's menu", "e"),
    Step("Up: WALKER", "\\^"),
    Step("View of WALKER", "v"),
    Step("Lay: the picker on ROLAND, the first member", "l"),
    Step("Select ROLAND: feels better at the most", "s", 7),
    Step("Cure: the picker", "c"),
    Step("Down: TIMASALIN", "\\v"),
    Step("Select TIMASALIN: cure anyway?", "s", 2),
    Step("Yes: WALKER's +0x88 1 to 0, 0x6e", "y", 7),
    Step("Cure gone from the bar", "c"),
    Step("Escape: the camp's menu", "\\e"),
]
LAY2_STEPS = [
    Step("View's sheet of ROLAND", "v"),
    Step("Lay: the picker on ROLAND", "l", 1),
    Step("Down: TIMASALIN", "\\v"),
    Step("Select TIMASALIN: 30 to 52", "s", 7),
    Step("View's Exit: the camp's menu", "e"),
    Step("Down: TIMASALIN", "\\v"),
    Step("Down: CINDER", "\\v"),
    Step("View of CINDER: no Lay, no Cure", "v"),
    Step("View's Exit: the camp's menu", "e"),
]

# The temple's steps (dqk_shops' shape: the entry's PRESS KEY is typed by the block, then each step's keys).
TEMPLE_STEPS = [
    ("the temple's menu (the entry)", ""),
    ("View's sheet and its menu", "v"),
    ("Items' list", "i"),
    ("Escape: the temple's menu again (View ends)", "\\e"),
    ("View again, Items' list", "vi"),
    ("Items' Exit: View's menu again", "e"),
    ("View's Exit: the temple's menu", "e"),
    ("View: Trade's picker", "vt"),
    ("Trade's picker's Escape: the temple's menu", "\\e"),
    ("View: Lay's picker", "vl"),
    ("Lay's picker's Escape: the temple's menu", "\\e"),
    ("View: Drop's coins", "vd"),
    ("Drop's coins' Escape: the temple's menu", "\\e"),
    ("View: Items", "vi"),
    ("a readied item's Trade in Items: its message, Items still", "t"),
    ("Escape ends Items and View: the temple's menu", "\\e"),
    ("Exit: the adventure, mode 4", "e"),
]


def camp_run(v, work, flow, fixture, steps, verbose):
    """dqk_rest.run_flow's shape with the fixture's bytes: eclplay from the start menu's Load and E (the camp's menu),
    then each step's keys, and the original from the same saved game; each step compared as dqk_rest compares."""
    ported = [dqk_rest.port_run(work, f"{flow}-0", dqk_camp.START + "E", fixture)]
    typed = ""
    for n, step in enumerate(steps, 1):
        typed += step.keys
        ported.append(dqk_rest.port_run(work, f"{flow}-{n}", dqk_camp.START + "E" + typed, fixture))
    for port in ported:
        v.check("not yet ported" not in port.log, f"{flow}: the port runs its keys (no stop)",
                port.log.strip().splitlines()[-1] if port.log.strip() else "")
    box_dir = work / f"box-{flow}"
    with cokbox.Box(workdir=box_dir, game="dark-queen", verbose=verbose, timeout=900,
                    files={"SAVE/SAVGAMA.QSV": fixture}) as box:
        for _ in range(600):
            shot = box.screenshot()
            if (shot.width, shot.height) == (320, 200) and len(shot.colours()) >= 8:
                break
            box.settle(0.1)
        dqk_lib.escape_title(box)
        freeze = (box.ds - 0x422E + 0x261B) * 16 + 0x05BE  # dqk_menus' freeze_cycles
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
        L.freeze_purges(box)  # the memory cache's purges draw nothing (dqk_fight_lib)
        box.set_seed(ported[0].seed)  # eclplay's RandSeed at the camp's menu, before Encamp
        box.keys("e")
        shot = dqk_camp.wait_key(box)
        dqk_rest.compare(v, flow, box, "the camp's menu", shot, ported[0], dqk_rest.masks_for(box, False),
                         False, work)
        for n, step in enumerate(steps, 1):
            if step.pause:
                time.sleep(step.pause)
            dqk_rest.type_step(box, dqk_rest.Step(step.label, step.keys, "menu", False))
            shot = dqk_camp.wait_key(box)
            dqk_rest.compare(v, flow, box, step.label, shot, ported[n], dqk_rest.masks_for(box, False),
                             False, work)


def temple_run(v, work, flow, qsv, verbose):
    """dqk_shops' block flow: the temple block from the saved game QSV, each step's keys typed in full for eclplay
    and the original's state at each step compared (screen, variables, records, RandSeed, and the effect chains
    at the last step)."""
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    patched = hlib.replace(glb, dqk_shops.JUMP, dqkecl.assemble(dqk_shops.temple_block()))
    steps = TEMPLE_STEPS
    orig = dqk_shops.original(work, flow, steps, patched, qsv, verbose)
    (work / f"original-{flow}").mkdir(exist_ok=True)
    for o in orig:
        o["screen"].save_png(work / f"original-{flow}" / f"{checklib.slug(o['what'] or 'entry')}.png")
    entry = dqk_shops.entry_file(work, flow, qsv)
    last = len(steps) - 1
    for i, ((what, _), typed) in enumerate(zip(steps, dqk_shops.typed_after(steps))):
        o = orig[i]
        label = what or f"step {i}"
        v.check(o["waiting"], f"the original waits for a key at {label} ({flow})")
        name = f"{flow}-{i}"
        variables, shot, ported, transcript, _ = dqk_shops.port(work, name, patched, entry, typed)
        v.check(len(variables) == VARIABLES and "error:" not in transcript,
                f"eclplay runs the temple to {label} ({flow}) with no error", transcript.strip()[-200:])
        if shot is not None:
            masks = [dqk_ecl_text.POINTER_WIDE] if i == last else dqk_shops.MASKS
            v.screen(f"the screen at {label} ({flow})", o["screen"], shot, masks=masks, work=work)
        else:
            v.check(False, f"eclplay saves the screen at {label} ({flow})")
        ignore = {dqk_shops.TEMPLE - 1} if i < last else set()
        differing = [a + 1 for a in range(VARIABLES)
                     if a not in ignore and o["vars"][a] != variables[a]]
        v.check(not differing, f"the variables at {label} agree (1 KB, {flow})",
                ", ".join(f"{a:x}: original {o['vars'][a - 1]:02x}, port {variables[a - 1]:02x}"
                          for a in differing[:8]))
        want = [dqk_shops.masked(raw) for raw in o["records"]]
        have = [dqk_shops.masked(raw) for raw in ported]
        v.check(len(want) == len(have) and want == have,
                f"the party's records at {label} agree (pointers masked, {flow})",
                f"{len(have)} records, the original {len(want)}")
        got = dqk_shops.port_seed(work, name)
        v.check(got == o["seed"], f"RandSeed at {label} agrees ({flow})",
                f"eclplay {'none' if got is None else f'{got:08x}'}, the original {o['seed']:08x}")
    dqk_fight.chains_agree(v, orig[last]["chains"], work / f"port-{flow}-{last}.effects",
                           f" at the end ({flow})")


FLOWS = ("lay", "lay2", "temple")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--workdir")
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: lay, lay2, temple (comma-separated)")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_lay")
    v = checklib.Verdict()
    for flow in opts.flows.split(","):
        if flow == "lay":
            camp_run(v, work, "lay", LAY_SAVED, LAY_STEPS, opts.verbose)
        elif flow == "lay2":
            camp_run(v, work, "lay2", LAY_SAVED, LAY2_STEPS, opts.verbose)
        elif flow == "temple":
            temple_run(v, work, "temple", dqk_shops.cure_saved_game("temple"), opts.verbose)
        else:
            parser.error(f"flow {flow}: one of {', '.join(FLOWS)}")
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
