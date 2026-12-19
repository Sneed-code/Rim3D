#!/usr/bin/env python3
"""CI test runner: ci_shard.py <build dir> <unit-1..unit-4 | rest>.

unit-N runs one quarter of the doctest unit tests, split by test source file (balanced by file size, so
a new test file lands in a shard on its own). rest runs every other ctest test (the simrun checks and
replay/save chains, which depend on each other). Every unit shard also checks that the four shards
together cover every test case, so a split can never silently drop tests.
"""
import re, subprocess, sys, pathlib

SHARDS = 4
root = pathlib.Path(__file__).resolve().parent.parent
build, shard = pathlib.Path(sys.argv[1]).resolve(), sys.argv[2]
if shard == "rest":
    sys.exit(subprocess.call(["ctest", "--test-dir", str(build), "-C", "Release", "--output-on-failure", "-E", "^unit$"]))

exe = str(build / "colonysim_tests")
if not pathlib.Path(exe).exists() and pathlib.Path(exe + ".exe").exists():
    exe += ".exe"
files = sorted((root / "game/Plugins/ColonySim/Tests").glob("*.cpp"), key=lambda p: (-p.stat().st_size, p.name))
bins = [[] for _ in range(SHARDS)]
load = [0] * SHARDS
for f in files:  # biggest first, onto the lightest shard
    i = load.index(min(load))
    bins[i].append(f.name)
    load[i] += f.stat().st_size
filters = ["--source-file=" + ",".join("*" + n for n in sorted(b)) for b in bins]


def count(flt):
    out = subprocess.run([exe, "--count", flt], capture_output=True, text=True, cwd=build).stdout
    return int(re.search(r"passing the current filters:\s*(\d+)", out).group(1))


total = int(re.search(r"passing the current filters:\s*(\d+)", subprocess.run(
    [exe, "--count"], capture_output=True, text=True, cwd=build).stdout).group(1))
counts = [count(f) for f in filters]
n = int(shard.split("-")[1]) - 1
print(f"unit shard {n + 1}/{SHARDS}: {counts[n]} of {total} test cases in {len(bins[n])} files", flush=True)
if sum(counts) < total:
    print(f"ERROR: the shards cover only {sum(counts)} of {total} test cases")
    sys.exit(1)
sys.exit(subprocess.call([exe, filters[n]], cwd=build))
