#!/usr/bin/env python3
"""Does the live fire ever jump? Draws every frame of a burst worked out by tools/spellfx/live.cpp with the game's own look, once with the
eye still, and compares each with the one before: a step far bigger than those on both sides of it is a jump.

  python3 tools/spellfx/steady.py <look program> <folder of .liv> [reach] [wind x] [wind y]     exit 1 and the moment, if it jumps
  (STEADY_ALL=1 prints every step)

sneed saw one 0.8 s into a burst (12-24): the box had grown, and patterns, edges and light that hung on its size changed at once.
"""
import glob
import os
import statistics
import struct
import subprocess
import sys
import tempfile

import numpy as np

WIDE, HIGH = 320, 180
MOST = 1.6  # times the middle one of its neighbours; it was 3.9 and 4.3 when sneed saw it jump, and is under 1.45 now


def soot(t):  # USpellGasSubsystem::TickLive
    return float(np.interp(t, [0, 0.12, 0.45, 1.2], [0, 0.12, 0.6, 1.0]))


def frame(look, file, reach, wind, folder):
    with open(file, 'rb') as f:
        t = struct.unpack('<5f', f.read(28)[8:])[4]
    view, out = os.path.join(folder, 'v.txt'), os.path.join(folder, 'o.rgba')
    k = reach / 4.5
    with open(view, 'w') as f:
        f.write(f'{WIDE} {HIGH} 0 {-16 * k} {2.2 * k} 0 0 {2.6 * k} 24 {soot(t)} 3.2 -0.6 0.5 0.35 .42 .33 .27 .15 .18 .25 {reach} {wind[0]} {wind[1]}')
    subprocess.run([look, view, file, out], check=True)
    a = np.fromfile(out, np.float32).reshape(HIGH, WIDE, 4)
    return t, np.clip(a[..., :3] + (1 - a[..., 3:]) * 0.35, 0, 1.5) ** (1 / 2.2)


def main():
    look, files = os.path.abspath(sys.argv[1]), sorted(glob.glob(sys.argv[2] + '/*.liv'))
    reach = float(sys.argv[3]) if len(sys.argv) > 3 else 4.5
    wind = [float(x) for x in sys.argv[4:6]] or [0.0, 0.0]
    with tempfile.TemporaryDirectory() as folder:
        seen = [frame(look, f, reach, wind, folder) for f in files]
    steps = [(b[0], float(np.abs(b[1] - a[1]).mean()) / max(b[0] - a[0], 1e-4)) for a, b in zip(seen, seen[1:])]
    bad = 0
    for i, (t, much) in enumerate(steps):
        near = [m for _, m in steps[max(0, i - 3):i] + steps[i + 1:i + 4]]
        times = much / max(statistics.median(near), 1e-6)
        jump = t > 0.2 and times > MOST
        bad += jump
        if jump or os.environ.get('STEADY_ALL'):
            print(f'{t:.3f} s: {times:.2f} times the change of its neighbours{"  JUMP" if jump else ""}')
    print(f'{len(steps)} steps, {bad} jumps')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
