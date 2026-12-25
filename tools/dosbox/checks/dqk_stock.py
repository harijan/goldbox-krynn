#!/usr/bin/env python3
"""The Dark Queen of Krynn's shop in the original and in eclplay (DARK-QUEEN.md's step 4, part 40a:
dqk-40a-shop; docs/checks.md, "Checks against the original": dqk_stock). Flows (--flows, default
all of them):

A test block (tools/dqkecl.py) replaces block 1 of a copy of DISK3\\ECL.GLB, and the original runs
it from a saved game (dqk_fight's enter: plta, Begin Adventuring, the copy protection answered),
with the seed set after the block's entry PRESS KEY:

    PRESS KEY; LOAD FILES 2 1; [TREASURE ITEMS 500 1 1 2 : 1 80]; PICTURE 130; [PICTURE 255];
    PRINTCLEAR "'LET ME SHOW YOU MY WARES.'"; [SAVE 1 -> var 0x14 (the temple: COMBAT's menu after
    the shop)];
    SAVE price -> var 0x28; STOCK n; [COMBAT]; PRINTCLEAR "GOOD DAY."; PRESS KEY; EXIT

The shop (771f:06f4) opens at STOCK. Each flow types its keys one step at a time for the original
and in full for eclplay's run that ends at each step (dqk_treasure's port: --load of a copy of the
saved game, --play, the same keys typed). Each step is compared: the screen whole (the mouse's
cursor too: a list shows it), the block's 1 KB of variables, the party's records (pointers masked),
the pool's coins 4-6, the pool's items and each record's items, and RandSeed; the frame advance
must still be frozen.

- `buy` (stock 1, price factor 16, the fixture "buy": 0 ROLAND no items and 1000 steel, 2 gems, 2
  jewelry; 1 TIMASALIN sixteen items; 2 CINDER 60000 steel; 3 BALTHIR 5 steel): the shop's session,
  its rows one after another: Buy for 20 Bolts then 40 (ROLAND), OverLoaded by the sixteenth item
  (TIMASALIN), funds -5536 and OverLoaded by weight (CINDER), not enough for 15 and the Trident for
  2 (BALTHIR), Pool and the pool's purchase, Take's 5 steel and a purchase of 15 with them (10 from
  the pool), then Exit's question with both answers. PICTURE 255 after the picture: the view, and no
  picture in the shop.
- `wide` (stock 9, factor 32, TREASURE ITEMS first, saved game A as it is): the shop's member keys
  (End, Home, Up, Down: members 1, 0, 5, 0), Pool, Take's coins, Share, Buy of 10 Arrows for 20,
  View (its Items with Sell and Id, its Trade's picker with the picture beside it), and Escape.
  The treasure's items and coins are gone at STOCK (75cc:151b).
- `scrolls` (stock 7, factor 16, the temple's variable 0x14 set, COMBAT after the shop, saved game A
  as it is): Buy's 3000 scrolls ("not enough"), View's Items in the shop (no Sell, no Id),
  the shop's Exit, the temple's View and Heal and the picture back after each (mode 1's picture,
  177e:1b08).

- `appraise` (part 41a, the "appr" save, stock 2, factor 8): the shop's Appraise: gems and jewelry
  kept and sold (the pool's share, the pool's money left for Exit), Sell alone with 16 items, Escape
  at the piece sells, the jewel kept and lost by WALKER (no items), No Gems or Jewelry, Exit's
  question with No.
- `sell` (part 41a, the "sale" save): the shop's View's Items with Sell: the price, No and Yes, the
  readied sword's "Must be unreadied", the marked scroll's question, the potion, the arrow
  "is worthless", the overload (7500 and 125 with the room of CINDER's weight).
- `identify` (part 41a, the "sale" save): Id's money (15 steel: Not Enough Money), the unknown bits
  cleared and nothing new, BALTHIR's 3 steel refused, the pool's money paying.

    python3 tools/dosbox/checks/dqk_stock.py [--workdir DIR] [--flows buy,wide,scrolls,appraise,sell,identify] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import shutil
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: hlib, dqkecl
import checklib  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_fight  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_modify  # noqa: E402
import dqk_shops  # noqa: E402
import dqk_treasure as T  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402
from dqkecl import Block, imm, text, var  # noqa: E402

cokbox = checklib.cokbox
JUMP = dqk_ecl.JUMP
SEED = dqk_ecl.SEED
VARIABLES = dqk_ecl.VARIABLES
ROLAND, TIMASALIN, CINDER, BALTHIR = 0, 1, 2, 3  # saved game "buy"'s members (fixtures below)
SELL_ROARK, SELL_WALKER = 4, 5  # the "appr" and "sale" saves' other two members (part 41a)
SCROLLS_TEMPLE = 0x14   # the variable COMBAT reads for the temple (5f07:0861)
TEMPLE = 0x14           # the same variable, 1-based as the comparison counts


# The fixtures: saved game A with the members' items and coins replaced ("buy"). The ITEM.DAT
# entries are 1-based ids; a patch is +offset: value for the entry's 17 bytes (x33 is the in-memory
# +0x33, the entry's byte 11).
DAT = (dqk_lib.ASSETS / "DISK1" / "ITEM.DAT").read_bytes()
RAW = (dqk_lib.ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes()


def entry(n, **patches):
    e = bytearray(DAT[(n - 1) * 17:n * 17])
    for k, v in patches.items():
        e[int(k[1:], 16) - 0x28] = v  # x33=0x06: the in-memory offset
    return bytes(e)


def coins(steel, gems=0, jewels=0):
    return {0x4c + i: b for i, b in enumerate(struct.pack("<3H", steel, gems, jewels))}


def rebuild(items=None, changes=None):
    data, size = bytearray(RAW), len(RAW)
    for m in sorted(items or {}, reverse=True):
        at = dqk_modify.record_at(data, m)
        n = data[at + 8] | data[at + 9] << 8
        new = b"".join(items[m])
        data[at + 0x19e:at + 0x19e + 17 * n] = new
        data[at + 8:at + 10] = struct.pack("<H", len(items[m]))
        data[at + 0xC9] = len(items[m])
    for m, f in (changes or {}).items():
        at = dqk_modify.record_at(data, m)
        for o, v in f.items():
            data[at + o] = v
    return bytes((data + bytes(size))[:size])


FIXTURES = {
    # ROLAND: no items, rich, gems and jewelry; TIMASALIN: sixteen items (the 0x0a entry); CINDER:
    # steel 60000; BALTHIR: 5 steel
    "buy": ({ROLAND: [], TIMASALIN: [entry(0x0A)] * 16},
            {ROLAND: coins(1000, 2, 2), TIMASALIN: coins(1000, 1, 1), CINDER: coins(60000),
             BALTHIR: coins(5)}),
    # part 41a, Appraise: 0 no items, 1000 steel, 2 gems and 2 jewelry; 1 sixteen items, 1 and 1;
    # 3 (BALTHIR) 40000 gems (shown as -25536); 4 (ROARK) one gem, 100 steel; 5 (WALKER) no items,
    # one jewel
    "appr": ({ROLAND: [], TIMASALIN: [entry(0x0A)] * 16, SELL_WALKER: []},
             {ROLAND: coins(1000, 2, 2), TIMASALIN: coins(1000, 1, 1), BALTHIR: coins(5, 40000),
              SELL_ROARK: coins(100, 1), SELL_WALKER: coins(100, 0, 1)}),
    # part 41a, Sell and Id: the items of "sale" (TIMASALIN's marked scroll and one arrow, CINDER
    # near the word's end, BALTHIR 3 steel); ROLAND's are 100 steel
    "sale": ({ROLAND: [entry(0x1C), entry(0x3D), entry(0x01), entry(0x08), entry(0x50), entry(0xF0),
                       entry(0x1C, x32=1)],
              TIMASALIN: [entry(0xF3), entry(0xFB, x33=0x10, x36=0x85), entry(0x01, x35=1)],
              CINDER: [entry(0xF0), entry(0xF3)], BALTHIR: [entry(0xF3), entry(0x1C)]},
             {ROLAND: coins(100), TIMASALIN: coins(15), CINDER: coins(63000), BALTHIR: coins(3)}),
}


def fixture(name):
    return rebuild(*FIXTURES[name])


def block(o):
    """Block 1 of a flow: o's TREASURE (the first item), TEMPLE (var 0x14), COMBAT, VIEWED (PICTURE
    255: the view, which frees the picture, 8a8b:0862), the stock and the factor."""
    b = Block()
    b.op("PRESS_KEY")
    b.op("LOAD_FILES", imm(2), imm(1))
    if o.get("treasure"):
        b.op("TREASURE_ITEMS", dqkecl.word(500), imm(1), imm(1), imm(2), imm(1), imm(0x50))
    b.op("PICTURE", imm(130))
    if o.get("viewed"):
        b.op("PICTURE", imm(255))
    b.op("PRINTCLEAR", text("'LET ME SHOW YOU MY WARES.'"))
    if o.get("temple"):
        b.op("SAVE", imm(1), var(SCROLLS_TEMPLE))
    b.op("SAVE", imm(o["price"]), var(0x28))
    b.op("STOCK", imm(o["stock"]))
    if o.get("combat"):
        b.op("COMBAT")
    b.op("PRINTCLEAR", text("GOOD DAY."))
    b.op("PRESS_KEY")
    b.op("EXIT")
    return b


# The steps: (what, the keys typed at it). The keys are typed after the entry PRESS KEY; the
# keys of each step are typed before its wait is read.
BUY_STEPS = [
    ("the shop's menu", ""),
    ("ROLAND: Buy's list", "b"),
    ("ROLAND: Down 11, Return twice: 20 Bolts, then 40", "\\v" * 11 + "\\r\\r"),
    ("ROLAND: the list left", "\\e"),
    ("TIMASALIN: Down to her, Buy, Return: OverLoaded", "\\vb\\r"),
    ("TIMASALIN: the list left", "\\e"),
    ("CINDER: Down, Buy, Return: funds -5536, OverLoaded by weight", "\\vb\\r"),
    ("CINDER: the list left", "\\e"),
    ("BALTHIR: Down, Buy, Down, Return: not enough for 15", "\\vb\\v\\r"),
    ("BALTHIR: Up, Return: the Trident for 2", "\\^\\r"),
    ("BALTHIR: the list left", "\\e"),
    ("Pool, then Buy, Down, Return: from the pool", "pb\\v\\r"),
    ("the pool's list left", "\\e"),
    ("BALTHIR: Take: the coins' list", "t"),
    ("BALTHIR: Down twice, 5 steel", "\\v\\v\\r5\\r"),
    ("BALTHIR: Take left", "\\e"),
    ("BALTHIR: Buy, Down, Return: 5 of the member's steel, 10 of the pool's", "b\\v\\r"),
    ("BALTHIR: the shared purchase's list left", "\\e"),
    ("Exit's question", "e"),
    ("Yes: back to the menu", "y"),
    ("Exit's question again", "e"),
    ("No: the shop leaves, GOOD DAY.", "n"),
]
WIDE_STEPS = [
    ("the shop's menu", ""),
    ("End, Home, Up, Down: members 1, 0, 5, 0", "\\#4f\\#47\\^\\v"),
    ("Pool: 1200", "p"),
    ("Take: the coins' list", "t"),
    ("Return, 100: the amount taken", "\\r100\\r"),
    ("Escape: the shop's menu", "\\e"),
    ("Share: 284 184 183 183 183 183", "s"),
    ("Buy: the list", "b"),
    ("Down three times, Return: 10 Arrows for 20", "\\#51\\#51\\#51\\r"),
    ("the list left", "\\e"),
    ("View: the sheet", "v"),
    ("Items: Sell and Id", "i"),
    ("Items left: the sheet", "\\e"),
    ("Trade: the picker, the picture beside it", "t"),
    ("Trade left: the sheet", "\\e"),
    ("the sheet left", "\\e"),
    ("Escape: the shop leaves", "\\e"),
]
SCROLLS_STEPS = [
    ("the shop's menu", ""),
    ("Buy: the list", "b"),
    ("Return: 3000 not enough", "\\r"),
    ("the list left", "\\e"),
    ("View: the sheet", "v"),
    ("Items: no Sell or Id", "i"),
    ("Items left: the sheet", "\\e"),
    ("the sheet left", "\\e"),
    ("Exit: the temple's menu", "e"),
    ("the temple's View: the sheet", "v"),
    ("the sheet left: the picture", "\\e"),
    ("Heal: the cures", "h"),
    ("Heal left: the picture", "\\e"),
    ("the temple's Exit", "e"),
]
# Part 41a (dqk-41a-sell): the shop's Appraise (the "appr" save; stock 2, factor 8). Each key group
# is a step; the members are ROLAND (0), TIMASALIN (1), CINDER (2), BALTHIR (3), ROARK (4),
# WALKER (5), Down picks the next (\v).
SELL_APPRAISE_STEPS = [
    ("the shop's menu", ""),
    ("ROLAND: Appraise, a gem of 25: Sell or Keep", "ag"),
    ("ROLAND: the gem kept", "k"),
    ("ROLAND: jewelry 2433 sold: 1996 fit, 437 to the pool", "js"),
    ("ROLAND: jewelry 151 kept, the gem still there", "jk"),
    ("ROLAND: gem 50 sold, 1 fits", "gs"),
    ("TIMASALIN: jewelry, 'Sell' alone", "\\vaj"),
    ("TIMASALIN: the jewelry sold: 4767, the pool 3915", "s"),
    ("TIMASALIN: Appraise's Exit", "\\e"),
    ("CINDER: No Gems or Jewelry", "\\va"),
    ("BALTHIR: 40000 gems, a signed word", "\\va"),
    ("BALTHIR: Appraise's Exit", "\\e"),
    ("ROARK: gem 250, Escape sells", "\\vag\\e"),
    ("WALKER: jewel 688 kept and lost", "\\vajk"),
    ("Exit's question", "e"),
    ("No: the shop leaves", "n"),
]
# Part 41a: Sell in the shop's Items (the "sale" save; stock 2, factor 8).
SELL_SALE_STEPS = [
    ("the shop's menu", ""),
    ("ROLAND: View's Items: Sell: 3 for the Long Sword", "vis"),
    ("ROLAND: No", "n"),
    ("ROLAND: Sell, Yes: the Long Sword for 3", "sy"),
    ("ROLAND: 10 Arrows are worthless", "\\vs"),
    ("ROLAND: Yes", "y"),
    ("ROLAND: 7500 for 10 Arrows +2, unknown", "\\vs"),
    ("ROLAND: Yes: 2716 and 4783 to the pool", "y"),
    ("ROLAND: the readied sword: Must be unreadied", "\\vs\\e\\e"),
    ("TIMASALIN: the marked scroll, No", "\\vvi\\vsn"),
    ("TIMASALIN: Yes and Yes: 1250", "syy"),
    ("TIMASALIN: the potion for 125", "\\vsy"),
    ("TIMASALIN: the one arrow is worthless", "s"),
    ("TIMASALIN: No", "n\\e\\e"),
    ("CINDER: no room: 7500 to the pool", "\\vvisy"),
    ("CINDER: 125 to the pool, the last item gone, the sheet", "sy"),
    ("CINDER: Drop's coins, the steel a signed word", "d"),
    ("the sheet left", "\\e\\e"),
    ("Exit's question", "e"),
    ("No: the shop leaves", "n"),
]
# Part 41a: Id in the shop's Items (the "sale" save; stock 2, factor 8).
SELL_IDENTIFY_STEPS = [
    ("the shop's menu", ""),
    ("TIMASALIN, 15 steel: Id: Is It a Deal?", "\\vvii"),
    ("TIMASALIN: No", "n"),
    ("TIMASALIN: Id, Yes: Not Enough Money", "iy"),
    ("the sheet left: the shop's menu", "\\e\\e"),
    ("CINDER: a potion of Speed, identified", "\\vvi\\viy"),
    ("CINDER: again, nothing new, 20 more", "iy"),
    ("the sheet left: the shop's menu", "\\e\\e"),
    ("BALTHIR: Id, Yes: refused", "\\vvi" + "iy"),
    ("the sheet left: the shop's menu", "\\e\\e"),
    ("Pool, then View's Items: Id, Yes: from the pool", "pviiy"),
    ("again: Yes", "iy"),
    ("the next item: Id, Yes", "\\viy"),
    ("the sheet left: the shop's menu", "\\e\\e"),
    ("Exit's question", "e"),
    ("No: the shop leaves", "n"),
]
# Part 43a (dqk-43a-vault): View's Drop of coins in the shop puts them in the pool (the "buy" save;
# stock 2, factor 8): the pool's 300 with Take and Share on the bar, the question, No.
DROP_STEPS = [
    ("the shop's menu", ""),
    ("View's Drop 300: the pool 300, Take and Share on the bar", "vd\\r300\\r\\e\\e"),
    ("Exit's question", "e"),
    ("No: the shop leaves", "n"),
]
FLOWS = {
    "buy": dict(opts=dict(stock=1, price=16, viewed=True), qsv=lambda: fixture("buy"),
                steps=BUY_STEPS),
    "appraise": dict(opts=dict(stock=2, price=8), qsv=lambda: fixture("appr"),
                     steps=SELL_APPRAISE_STEPS),
    "sell": dict(opts=dict(stock=2, price=8), qsv=lambda: fixture("sale"), steps=SELL_SALE_STEPS),
    "identify": dict(opts=dict(stock=2, price=8), qsv=lambda: fixture("sale"),
                     steps=SELL_IDENTIFY_STEPS),
    "drop": dict(opts=dict(stock=2, price=8), qsv=lambda: fixture("buy"), steps=DROP_STEPS),
    "wide": dict(opts=dict(stock=9, price=32, treasure=True), qsv=lambda: None, steps=WIDE_STEPS),
    "scrolls": dict(opts=dict(stock=7, price=16, temple=True, combat=True), qsv=lambda: None,
                    steps=SCROLLS_STEPS, temple_from=8),
}


def typed_after(steps):
    """The keys typed up to each step, in full (eclplay's run that ends at the step)."""
    return ["".join(k for _, k in steps[:i + 1]) for i in range(len(steps))]


def original(work, name, patched, qsv, steps):
    """The original's state at each step (dqk_treasure.step_state: the screen, the variables, the
    records, the pool, its items, RandSeed, the frame advance)."""
    saves = []
    if qsv is not None:
        folder = work / f"saves-{name}"
        if folder.exists():
            shutil.rmtree(folder)
        folder.mkdir(parents=True)
        (folder / "SAVGAMA.QSV").write_bytes(qsv)
        saves = [folder]
    out = []
    with cokbox.Box(workdir=work / f"box-{name}", game="dark-queen", timeout=900,
                    files=L.files(patched), saves=saves) as box:
        dqk_fight.enter(box)
        T.freeze_frame(box)
        box.set_seed(SEED)
        box.keys("\\r")  # the entry PRESS KEY: LOAD FILES, PICTURE, the shop
        for i, (what, keys) in enumerate(steps):
            if i > 0:
                box.keys(keys)
            out.append(T.step_state(box, what, items=True))
    return out


def check_steps(v, work, patched, name, steps, qsv, found, temple_from=None):
    """Each step eclplay's run typed up to it: its last screen (the mouse's cursor too), the
    variables, the records, the pool's coins and items, the party's items and RandSeed agree
    with the original's there. The frame advance is frozen throughout.
    The temple's variable 0x14 reads 1 in the original while its menu waits, but 0 in eclplay's
    run, which ends by the menu's return (the port clears it after the call, 5f07:0861-0871):
    so it is not compared from temple_from to the last step (the last step is after the temple)."""
    for i, ((what, _), o) in enumerate(zip(steps, found)):
        typed = "".join(keys for _, keys in steps[:i + 1])
        variables, ported, lines, transcript, shot = T.port(
            work, f"{name}-{i}", patched, qsv, typed=typed, shots=True, mouse=True)
        v.check(o["waiting"], f"the original waits for a key at {what} ({name})")
        v.check(len(variables) == VARIABLES and "error:" not in transcript,
                f"eclplay runs to {what} with no error ({name})", transcript.strip()[-200:])
        if shot is not None:
            v.screen(f"the screen at {what} ({name})", o["shot"], shot, masks=[], work=work)
        else:
            v.check(False, f"eclplay saves the screen at {what} ({name})")
        ignore = {TEMPLE} if temple_from is not None and temple_from <= i < len(steps) - 1 else set()
        differing = [a for a in range(1, VARIABLES + 1)
                     if a not in ignore and o["vars"][a - 1] != variables[a - 1]]
        v.check(not differing, f"the variables at {what} agree ({name})",
                ", ".join(f"{a:x}: original {o['vars'][a - 1]:02x}, port {variables[a - 1]:02x}"
                          for a in differing[:8]))
        want = [dqk_shops.masked(raw) for raw in o["records"]]
        have = [dqk_shops.masked(raw) for raw in ported]
        v.check(len(want) == len(have) and want == have,
                f"the party's records at {what} agree (pointers masked, {name})",
                f"{len(have)} records, the original {len(want)}")
        port_pool = tuple(int(x) for x in lines.get("pool", "").split())
        v.check(port_pool == o["pool"], f"the pool's coins 4-6 at {what} agree ({name})",
                f"original {o['pool']}, port {port_pool}")
        v.check(lines.get("seed") == o["seed"], f"RandSeed at {what} agrees ({name})",
                f"original {o['seed']}, port {lines.get('seed')}")
        T.check_items(v, what, o, lines, name)
        v.check(o["frozen"], f"the frame advance is still frozen at {what} ({name})")


def run_flow(v, work, patched, name):
    spec = FLOWS[name]
    steps = spec["steps"]
    qsv = spec["qsv"]()
    found = original(work, name, patched, qsv, steps)
    check_steps(v, work, patched, name, steps, qsv, found, spec.get("temple_from"))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--workdir")
    parser.add_argument("--flows", default="buy,wide,scrolls,appraise,sell,identify,drop",
                        help="which flows: buy, wide, scrolls, appraise, sell, identify, drop (comma-separated)")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_stock")
    v = checklib.Verdict()
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    for flow in opts.flows.split(","):
        if flow not in FLOWS:
            parser.error(f"flow {flow}: one of {', '.join(FLOWS)}")
        patched = hlib.replace(glb, JUMP, dqkecl.assemble(block(FLOWS[flow]["opts"])))
        run_flow(v, work, patched, flow)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
