#!/usr/bin/env python3
"""Starts the gun remake Astra jobs (docs/plans/gun-remake.md) straight away on sneed's PC, beside the PC queue.

    python guns_launch.py            (run detached from the _backlog folder; logs to guns_launch.log)

Up to three jobs at once, each through run_astra.py (gpt-6.3-astra medium, ledger, DONE.txt). The first job starts with
4 GB of RAM free (sneed 2026-12-15), the 2nd and 3rd only with 8 GB. If free RAM stays under 1.5 GB for 10 minutes the
newest job is stopped and put back to wait (once; a second starve hands it to the queue), and none between 22:50 and 10:00 local (bedtime to PC hours): it waits and carries on in the
morning. A job whose DONE.txt exists is skipped. Python standard library.
"""
import ctypes
import json
import os
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent
QUEUE = Path(r"C:\Dev\Rim3D\game\Saved\PcQueue")
WORKERS = 3
MIN_FREE_GB = 8
FIRST_FREE_GB = 4
STARVE_GB = 1.5
STARVE_MIN = 10
LAST_START = (22, 50)
MODEL_WANT = ["manifest.json", "contact_sheet.jpg", "anim_sheet.jpg", "REPORT.md"]
SOUND_WANT = ["cues.json", "sources.json", "REPORT.md"]
# Round 2 (sneed 2026-12-15: round 1 lacked detail): one gun per job, final quality only; then the sound reruns.
JOBS = [
    ("Gun_Autopistol", ["Gun_Autopistol"]),
    ("Gun_AssaultRifle", ["Gun_AssaultRifle"]),
    ("Gun_PumpShotgun", ["Gun_PumpShotgun"]),
    ("Gun_LMG", ["Gun_LMG"]),
    ("Gun_ChargeRifle", ["Gun_ChargeRifle"]),
    ("Gun_GrenadeLauncher", ["Gun_GrenadeLauncher"]),
    ("Gun_MachinePistol", ["Gun_MachinePistol"]),
    ("Gun_HeavySMG", ["Gun_HeavySMG"]),
    ("Gun_ChainShotgun", ["Gun_ChainShotgun"]),
    ("Gun_Minigun", ["Gun_Minigun"]),
    ("Gun_ChargeLance", ["Gun_ChargeLance"]),
    ("Gun_IncendiaryLauncher", ["Gun_IncendiaryLauncher"]),
    ("Gun_Revolver", ["Gun_Revolver"]),
    ("Gun_HellcatRifle", ["Gun_HellcatRifle"]),
    ("Gun_TechShotgun", ["Gun_TechShotgun"]),
    ("Gun_Incinerator", ["Gun_Incinerator"]),
    ("Gun_PulseLaser", ["Gun_PulseLaser"]),
    ("Gun_SmokeLauncher", ["Gun_SmokeLauncher"]),
    ("Gun_BoltActionRifle", ["Gun_BoltActionRifle"]),
    ("Gun_NeedleGun", ["Gun_NeedleGun"]),
    ("Gun_EMPLauncher", ["Gun_EMPLauncher"]),
    ("Gun_SniperRifle", ["Gun_SniperRifle"]),
    ("Gun_HeavyChargeBlaster", ["Gun_HeavyChargeBlaster"]),
    ("Gun_ToxbombLauncher", ["Gun_ToxbombLauncher"]),
    ("Gun_TripleRocketLauncher", ["Gun_TripleRocketLauncher"]),
    ("Gun_DoomsdayLauncher", ["Gun_DoomsdayLauncher"]),
    ("Guns_Sounds_Shared", None),
    ("Guns_Sounds_A", None),
    ("Guns_Sounds_B", None),
]


def say(text):
    line = f"{datetime.now():%Y-%m-%d %H:%M:%S} {text}"
    print(line, flush=True)
    with open(ROOT / "guns_launch.log", "a", encoding="utf-8") as f:
        f.write(line + "\n")


def freeGb():
    class Mem(ctypes.Structure):
        _fields_ = [("len", ctypes.c_ulong), ("load", ctypes.c_ulong), ("total", ctypes.c_ulonglong),
                    ("avail", ctypes.c_ulonglong), ("tp", ctypes.c_ulonglong), ("ap", ctypes.c_ulonglong),
                    ("tv", ctypes.c_ulonglong), ("av", ctypes.c_ulonglong), ("ext", ctypes.c_ulonglong)]
    m = Mem()
    m.len = ctypes.sizeof(Mem)
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m))
    return m.avail / 2**30


def want(guns):
    return MODEL_WANT + [f"{g}/{g}.glb" for g in guns] if guns else SOUND_WANT


def cmd(name, guns):
    return [sys.executable, str(ROOT / "run_astra.py"), name, "--want"] + want(guns)


def toQueue(name, guns, n):
    jid = f"{datetime.now():%Y%m%d-%H%M}{n:02d}-v2ruqw-astra-{name.lower()}"
    job = {"id": jid, "name": f"v2ruqw-astra-{name}", "cmd": ["python", str(ROOT / "run_astra.py"), name, "--want"]
           + want(guns), "cwd": str(ROOT), "added": f"{datetime.now():%Y-%m-%d %H:%M:%S}", "timeoutMin": 480,
           "lane": "side", "tag": "v2ruqw", "parallel": True, "thread": "Write the Astra gun remake brief (v2ruqw)"}
    tmp = QUEUE / "pending" / (jid + ".tmp")
    tmp.write_text(json.dumps(job, indent=1), encoding="utf-8")
    os.replace(tmp, QUEUE / "pending" / (jid + ".json"))
    say(f"{name}: handed to the PC queue side lane as {jid}")


def main():
    waiting = [j for j in JOBS if not (ROOT / j[0] / "DONE.txt").exists()]
    running = {}
    started = []
    retried = set()
    starveSince = None
    say(f"start: {len(waiting)} jobs, {WORKERS} at a time")
    while waiting or running:
        for name, p in list(running.items()):
            if p.poll() is not None:
                say(f"{name}: ended (exit {p.returncode})")
                del running[name]
        now = datetime.now()
        late = (now.hour, now.minute) >= LAST_START or now.hour < 10
        if late:  # bedtime to PC hours: start nothing, running jobs finish
            say(f"quiet hours: {len(waiting)} waiting, {sorted(running)} running")
            time.sleep(600)
            continue
        if running and freeGb() < STARVE_GB:
            starveSince = starveSince or time.time()
            if time.time() - starveSince >= STARVE_MIN * 60:
                name = [n for n in started if n in running][-1]
                subprocess.run(["taskkill", "/T", "/F", "/PID", str(running[name].pid)], capture_output=True)
                running[name].wait()
                del running[name]
                guns = dict(JOBS)[name]
                if name in retried:
                    say(f"{name}: starved of RAM twice, dropped")
                else:
                    retried.add(name)
                    waiting.insert(0, (name, guns))
                    say(f"{name}: stopped, RAM under {STARVE_GB} GB for {STARVE_MIN} min; will retry")
                starveSince = None
        else:
            starveSince = None
        while waiting and len(running) < WORKERS and freeGb() >= (MIN_FREE_GB if running else FIRST_FREE_GB):
            name, guns = waiting.pop(0)
            log = open(ROOT / name / "launch.log", "a", encoding="utf-8")
            running[name] = subprocess.Popen(cmd(name, guns), cwd=str(ROOT), stdout=log, stderr=subprocess.STDOUT,
                                             creationflags=0x00004000 | 0x08000000)
            started.append(name)
            say(f"{name}: started (pid {running[name].pid}, {freeGb():.1f} GB free)")
            time.sleep(60)
        if waiting or running:
            say(f"running {sorted(running)}, waiting {[w[0] for w in waiting]}, {freeGb():.1f} GB free")
        time.sleep(300)
    say("all done")


if __name__ == "__main__":
    main()
