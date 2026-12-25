#!/usr/bin/env python3
"""Aim's Manual with the mouse, in the original (dqk 52db:40a7, 40d6 and 1bdb:1862's five map areas;
the port's manual_walk and queen_manual_menu, src/queen_aim.c and src/dark_queen.c) against eclplay
--mouse. The fight block of dqk_fight (its first turn, TIMASALIN's command menu, from saved game A with
the mouse on) is entered and three Returns given, then the flow's steps: keys (a, m, c, n, Right, Escape)
and clicks (@x,y: the pointer moved there and the button pressed; eclplay types \\mX,Y,1.).

After each step, the original's cursor (DS:a943, a945) is read and checked against the cell the walk
should leave (the brief's values), and the original's screen, view's corner (the far pointer at DS:bedb:
+2, +4) and RandSeed (DS:ca0e) are compared with the port's: the screen with the pointer and the cursor
drawn in it (the port's cursor position is not dumped; the screen is its only record), the view and the
seed from eclplay's --field dump, one run per prefix of the flow's keys. The port's log is read for the
menu its step shows (its last "menu" line). Flows:

- walk: a; m (28, 13); a click on the map (40, 60) (25, 12); the left strip (4, 90) (23, 12); the top strip
  (90, 4) (23, 9); the right strip (184, 90) (28, 9); the bottom button Exit (90, 190): Aim's menu.
- strips: a; m; the bottom strip (90, 180) (28, 18); c, centred; the map (40, 40) (26, 16); the bottom
  strip (172, 180) (26, 23); Right (27, 23); the map (20, 20) (25, 18); Escape: Aim's menu.
- own: a; m; the cursor's own cell (116, 92), Target not in the bar: Aim's menu; n; Escape: the command menu.

The walk's cursor values are the brief's; a difference from them is reported, not corrected. The three flows
take about five minutes together.

    python3 tools/dosbox/checks/dqk_pointer.py [--workdir DIR] [--flows walk,strips,own] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import re
import shutil
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: hlib, dqkecl
import checklib  # noqa: E402
import dqk_fight as F  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_lib  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402

cokbox = checklib.cokbox
CURSOR_X, CURSOR_Y = 0xA943, 0xA945   # the walk's cursor (DS words; queen_aim.c's manual x, y)
VIEW_FAR = 0xBEDB                     # DS:bedb, the far pointer to the combat record (+2 x, +4 y)
SEED = 0xCA0E                         # DS:ca0e, RandSeed
MENUS = re.compile(r"^menu: (.*)$", re.M)

# A step: ("keys", the keys typed, the cursor the brief gives after it or None, the menu it shows)
# or ("click", (x, y), the cursor the brief gives after it or None, the menu it shows). The menu is the
# text the port logs as its last "menu" line (queen_aim.c's manual logs Next Prev Manual Center Exit's
# items, the Manual's own bar; the command menu logs as "Aim Guard ...").
FLOWS = {
    "walk": [
        ("keys", "a", None, "Next Prev Manual Center Exit"),
        ("keys", "m", (28, 13), "Center Exit"),
        ("click", (40, 60), (25, 12), "Center Exit"),
        ("click", (4, 90), (23, 12), "Center Exit"),
        ("click", (90, 4), (23, 9), "Center Exit"),
        ("click", (184, 90), (28, 9), "Center Exit"),
        ("click", (90, 190), None, "Next Prev Manual Center Exit"),
    ],
    "strips": [
        ("keys", "a", None, "Next Prev Manual Center Exit"),
        ("keys", "m", (28, 13), "Center Exit"),
        ("click", (90, 180), (28, 18), "Center Exit"),
        ("keys", "c", (28, 18), "Center Exit"),
        ("click", (40, 40), (26, 16), "Center Exit"),
        ("click", (172, 180), (26, 23), "Center Exit"),
        ("keys", "\\>", (27, 23), "Center Exit"),
        ("click", (20, 20), (25, 18), "Center Exit"),
        ("keys", "\\e", None, "Next Prev Manual Center Exit"),
    ],
    "own": [
        ("keys", "a", None, "Next Prev Manual Center Exit"),
        ("keys", "m", (28, 13), "Center Exit"),
        ("click", (116, 92), (28, 13), "Next Prev Manual Center Exit"),
        ("keys", "n", (28, 13), "Next Prev Manual Center Exit"),
        ("keys", "\\e", (28, 13), None),
    ],
}


def s16(raw):
    return int.from_bytes(raw, "little", signed=True)


def cursor(box):
    """The walk's cursor, as the original keeps it (DS:a943, a945)."""
    return (s16(box.ds_read(CURSOR_X, 2)), s16(box.ds_read(CURSOR_Y, 2)))


def view(box):
    """The combat record's view corner (+2, +4 of the far pointer at DS:bedb)."""
    record = box.far(box.ds * 16 + VIEW_FAR)
    return (s16(box.read(record + 2, 2)), s16(box.read(record + 4, 2)))


def seed(box):
    return box.ds_dword(SEED)


def keys_text(steps):
    """The port's keys for the steps: Return twice (the original's three Returns less the block's own
    PRESS KEY, which eclplay's entry gives), then each step as eclplay types it."""
    out = "\\r\\r"
    for kind, what, _, _ in steps:
        out += f"\\m{what[0]},{what[1]},1." if kind == "click" else what
    return out


def port_run(work, name, patched, steps):
    """eclplay's run of the block with the mouse on, the steps' keys typed: its last shot (where the keys
    ran out), its --field dump (the view, the seed) and its last "menu" line."""
    shots = work / f"shots-{name}"
    if shots.exists():
        shutil.rmtree(shots)
    field = work / f"field-{name}.txt"
    _, last = F.port(work, patched, name=name, typed=keys_text(steps), mouse=True, field=field,
                     shots=shots)
    last_shot = sorted(shots.glob("*.bmp"))[-1] if shots.exists() and any(shots.glob("*.bmp")) else None
    log = (work / f"port-{name}.txt").read_text()
    menus = MENUS.findall(log)
    fields = {}
    if field.exists():
        for line in field.read_text().splitlines():
            parts = line.split()
            if parts and parts[0] == "seed":
                fields["seed"] = int(parts[1], 16)
            elif parts and parts[0] == "view":
                fields["view"] = (int(parts[1]), int(parts[2]))
    return cokbox.RGBScreen.load(last_shot) if last_shot else None, fields, menus[-1] if menus else None, last


def original_run(work, flow, patched, steps, verdict, out):
    """The original at TIMASALIN's command menu with the mouse on, then each step; the checks against
    the port's runs of the same prefix. Returns nothing; the verdicts are written."""
    with F.MouseBox(workdir=work / f"box-{flow}", game="dark-queen", timeout=900,
                    files=L.files(patched), extra_conf=F.MOUSE_CONF) as box:
        F.enter(box)
        box.set_seed(F.SEED)
        for _ in range(3):
            box.keys("\\r")
            box.settled(tolerance=64)
        for n in range(len(steps) + 1):
            if n > 0:
                kind, what, _, _ = steps[n - 1]
                if kind == "click":
                    box.click(*what)
                else:
                    box.keys(what)
            shot = box.settled(tolerance=64)
            shot.save_png(out / f"{flow}-{n:02d}.png")
            name = f"{flow}-{n:02d}"
            port_shot, port_fields, port_menu, port_last = port_run(work, name, patched, steps[:n])
            label = "the start" if n == 0 else f"step {n} ({steps[n - 1][0]} {steps[n - 1][1]})"
            verdict.screen(f"the screen at {flow} {label}", shot, port_shot, work=work)
            verdict.value(f"the seed at {flow} {label} (DS:ca0e)", seed(box), port_fields.get("seed"))
            verdict.value(f"the view's corner at {flow} {label} (DS:bedb)", view(box),
                          port_fields.get("view"))
            if n > 0:
                want = steps[n - 1][2]
                got = cursor(box)
                if want is not None:
                    verdict.value(f"the cursor at {flow} {label}, against the brief's cell", got, want)
                else:
                    verdict.check(True, f"the cursor at {flow} {label} (no value in the brief)",
                                  repr(got))
                if steps[n - 1][3] is not None:
                    verdict.value(f"the menu at {flow} {label} (the port's last menu line)",
                                  steps[n - 1][3], port_menu)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--workdir")
    parser.add_argument("--flows", default=",".join(FLOWS), help="which flows: " + ", ".join(FLOWS))
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_pointer")
    out = work / "original"
    out.mkdir(exist_ok=True)
    verdict = checklib.Verdict()
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    patched = hlib.replace(glb, F.JUMP, dqkecl.assemble(F.fight_block()))
    for flow in opts.flows.split(","):
        if flow not in FLOWS:
            parser.error(f"flow {flow}: one of {', '.join(FLOWS)}")
        original_run(work, flow, patched, FLOWS[flow], verdict, out)
    return verdict.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
