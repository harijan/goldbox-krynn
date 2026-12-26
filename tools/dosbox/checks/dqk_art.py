#!/usr/bin/env python3
"""The art converter against the original's (part 55a3): INSTALL.EXE's own
converter, run in DOSBox-X on a copy of DQKAssets (tools/dosbox/dqkart.py),
converts the 19 VGA libraries of DQKAssets/DISK1..3 for EGA and for the
Tandy, in two boxes side by side. The port's converter (build/test_ega
--convert, src/ega.c) gives each library's EGA bytes, which must be the
original's record by record, the nested libraries walked and the id maps
compared whole. The bytes the original never sets are left out on both
sides: a 0xd2 record's last 8 bytes, the pad byte of a 0x03 record whose
size (12 + R + 4 * D) is odd. Nothing else is. The port's pictures
(build/test_vga --pictures) of those EGA bytes must be the lines of the
Tandy file's pictures: the same 2,002 pictures and palettes in all; the
records are 2,017 (id maps included). A library that the original does not
convert (no CONV.OK in 60 seconds, or an error) is a difference. Each box
runs on a copy of its own: DQKAssets is only read.

    python3 tools/dosbox/checks/dqk_art.py [--workdir DIR] [--verbose]
        [--test-ega PATH] [--test-vga PATH]

--test-ega and --test-vga name other builds of the port's test programs (a
mutant's, for a check that it can fail); the default is build/test_ega and
build/test_vga (make build/test_ega build/test_vga). About 6 seconds.

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what
differs."""
import argparse
import concurrent.futures
import pathlib
import shutil
import struct
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import checklib  # noqa: E402
import dqkart  # noqa: E402

cokbox = checklib.cokbox
ASSETS = cokbox.ROOT / "DQKAssets"
LIBRARIES = 19
RECORDS = 2017      # the 19 libraries' records, id maps included
PICTURES = 2002     # their pictures and palettes (the Tandy file's, --pictures)


def walk(data, path=()):
    """Every record of a library, nested libraries walked: (path, kind, bytes), kind
    "map" for an id map (the first record of a library whose flags have bit 8 set:
    compared whole) and "rec" for a record."""
    if data[:4] != b"HLIB":
        raise ValueError("not a library")
    _size, count, flags = struct.unpack_from("<IHH", data, 4)
    offsets = struct.unpack_from(f"<{count + 1}I", data, 16)
    for i in range(count):
        record = data[offsets[i]:offsets[i + 1]]
        if i == 0 and flags >> 8:
            yield path + (i,), "map", record
        elif record[:4] == b"HLIB":
            yield from walk(record, path + (i,))
        else:
            yield path + (i,), "rec", record


def unset(record, kind):
    """The offsets of a record that the original never sets (formats.md): an EGA
    0xd2 record's last 8 bytes, and the pad byte of a 0x03 record whose size
    12 + R + 4 * D is odd (the pad is the record's last byte, when there is one).
    An id map (kind "map") has no such bytes."""
    n = len(record)
    if kind != "rec":
        return set()
    if n >= 8 and record[7] == 0xD2:
        return set(range(n - 8, n))
    if n >= 12 and record[7] == 0x03:
        r, d = struct.unpack_from("<HH", record, 8)
        size = 12 + r + 4 * d
        if size % 2 == 1 and n == size + 1:
            return {n - 1}
    return set()


def first_difference(box, port, kind):
    """The first byte at which the box's record and the port's differ, the bytes
    unset() leaves out on both sides not counted; None if none differs."""
    if len(box) != len(port):
        return min(len(box), len(port))
    skip = unset(box, kind)
    for i, (x, y) in enumerate(zip(box, port)):
        if i not in skip and x != y:
            return i
    return None


def timed_convert(kind, out, results):
    started = time.monotonic()
    try:
        dqkart.convert(kind, out)
    finally:
        results[kind] = round(time.monotonic() - started, 1)


def compare_library(verdict, name, work, test_ega, test_vga, box_files, library):
    """One library: the port's EGA bytes against the box's, record by record, and the
    port's pictures against the box's Tandy file's. Returns (records, pictures)."""
    mine = work / "mine" / name
    mine.parent.mkdir(parents=True, exist_ok=True)
    made = subprocess.run([str(test_ega), "--convert", str(library), str(mine)],
                          capture_output=True, text=True)
    if made.returncode:
        verdict.differ(f"{name}: the port's converter refuses it", made.stderr.strip())
        return 0, 0
    ega = box_files["ega"] / name
    tandy = box_files["tandy"] / name
    ours, theirs = mine.read_bytes(), ega.read_bytes()
    if len(ours) != len(theirs):
        verdict.differ(f"{name}: size", f"{len(ours)} bytes, the original's EGA file {len(theirs)}")
        return 0, 0
    records = 0
    a, b = list(walk(theirs)), list(walk(ours))
    if [p for p, _, _ in a] != [p for p, _, _ in b]:
        verdict.differ(f"{name}: the records' paths", f"{len(b)} records, the original's {len(a)}")
        return 0, 0
    for (path, kind, box_rec), (_, _, port_rec) in zip(a, b):
        records += 1
        where = "/".join(str(i) for i in path)
        fmt = f"format {box_rec[7]:#04x}" if kind == "rec" and len(box_rec) > 7 else kind
        at = first_difference(box_rec, port_rec, kind)
        if at is not None:
            verdict.differ(f"{name} record {where} {fmt} differs first at byte {at}")
    pictures = 0
    lines = subprocess.run([str(test_vga), "--pictures", str(mine)], capture_output=True, text=True)
    original = subprocess.run([str(test_vga), "--pictures", str(tandy)], capture_output=True, text=True)
    if lines.returncode or original.returncode:
        verdict.differ(f"{name}: --pictures", (lines.stderr + original.stderr).strip())
        return records, 0
    ours_lines = lines.stdout.splitlines()
    theirs_lines = original.stdout.splitlines()
    pictures = len(theirs_lines)
    if ours_lines != theirs_lines:
        first = next((i for i, (x, y) in enumerate(zip(ours_lines, theirs_lines)) if x != y),
                     min(len(ours_lines), len(theirs_lines)))
        verdict.differ(f"{name}: pictures differ from the Tandy file's first at line {first}",
                       f"port {ours_lines[first:first + 1]}, the Tandy file {theirs_lines[first:first + 1]}")
    return records, pictures


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    parser.add_argument("--test-ega", default=str(cokbox.ROOT / "build/test_ega"))
    parser.add_argument("--test-vga", default=str(cokbox.ROOT / "build/test_vga"))
    opts = parser.parse_args()
    if not (ASSETS / "INSTALL.EXE").exists():
        raise cokbox.BoxError("needs The Dark Queen of Krynn in DQKAssets/")
    work = checklib.workdir(opts.workdir, "dqk_art")
    verdict = checklib.Verdict()
    libraries = sorted(ASSETS.glob("DISK[123]/*.TLB"))
    verdict.check(len(libraries) == LIBRARIES, "the libraries of DQKAssets/DISK1..3",
                  f"{len(libraries)} of {LIBRARIES}")
    # The two conversions side by side, each in a box of its own.
    out = {kind: work / "original" / kind for kind in dqkart.MODES}
    for folder in out.values():
        shutil.rmtree(folder, ignore_errors=True)
    times = {}
    started = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        jobs = {kind: pool.submit(timed_convert, kind, out[kind], times) for kind in dqkart.MODES}
        box_files = {}
        for kind, job in jobs.items():
            try:
                job.result()
                box_files[kind] = out[kind]
            except dqkart.ConvertError as e:
                verdict.differ(f"INSTALL.EXE's converter for {kind}", str(e))
    print(f"the boxes: EGA {times.get('ega', '-')} s, Tandy {times.get('tandy', '-')} s "
          f"(both in {time.monotonic() - started:.1f} s)", flush=True)
    records = pictures = 0
    if len(box_files) == len(dqkart.MODES):
        test_ega, test_vga = pathlib.Path(opts.test_ega), pathlib.Path(opts.test_vga)
        for library in libraries:
            name = library.relative_to(ASSETS).as_posix()
            r, p = compare_library(verdict, name, work, test_ega, test_vga, box_files, library)
            records += r
            pictures += p
    verdict.check(records == RECORDS, "records compared, id maps included",
                  f"{records} of {RECORDS}")
    verdict.check(pictures == PICTURES, "pictures and palettes compared",
                  f"{pictures} of {PICTURES}")
    print(f"{records} records, {pictures} pictures and palettes", flush=True)
    return verdict.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
