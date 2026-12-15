#!/usr/bin/env python3
"""Starts the gun remake Astra jobs (docs/plans/gun-remake.md) straight away on sneed's PC, beside the PC queue.

    python guns_launch.py            (run detached from the _backlog folder; logs to guns_launch.log)

Up to three jobs at once, each through run_astra.py (gpt-6.3-astra medium, ledger, DONE.txt). A job starts only with
8 GB of RAM free, and none after 22:50 local (bedtime); jobs still waiting then are handed to the PC queue's side lane
(tag v2ruqw), which runs them after its quiet hours. A job whose DONE.txt exists is skipped. Python standard library.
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
LAST_START = (22, 50)
MODEL_WANT = ["manifest.json", "contact_sheet.jpg", "anim_sheet.jpg", "REPORT.md"]
SOUND_WANT = ["cues.json", "sources.json", "REPORT.md"]
JOBS = [
    ("Guns_Pistols", ["Gun_Autopistol", "Gun_MachinePistol", "Gun_Revolver"]),
    ("Guns_Rifles", ["Gun_AssaultRifle", "Gun_HeavySMG", "Gun_HellcatRifle", "Gun_BoltActionRifle", "Gun_SniperRifle"]),
    ("Guns_Sounds_Shared", None),
    ("Guns_Shotguns", ["Gun_PumpShotgun", "Gun_ChainShotgun", "Gun_TechShotgun"]),
    ("Guns_Sounds_A", None),
    ("Guns_Heavies", ["Gun_LMG", "Gun_Minigun", "Gun_Incinerator"]),
    ("Guns_Energy", ["Gun_ChargeRifle", "Gun_ChargeLance", "Gun_PulseLaser", "Gun_NeedleGun", "Gun_HeavyChargeBlaster"]),
    ("Guns_Launchers", ["Gun_GrenadeLauncher", "Gun_IncendiaryLauncher", "Gun_SmokeLauncher", "Gun_EMPLauncher",
                        "Gun_ToxbombLauncher", "Gun_TripleRocketLauncher", "Gun_DoomsdayLauncher"]),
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
    say(f"start: {len(waiting)} jobs, {WORKERS} at a time")
    while waiting or running:
        for name, p in list(running.items()):
            if p.poll() is not None:
                say(f"{name}: ended (exit {p.returncode})")
                del running[name]
        now = datetime.now()
        late = (now.hour, now.minute) >= LAST_START or now.hour < 9
        if late and waiting:
            for n, (name, guns) in enumerate(waiting):
                toQueue(name, guns, n)
            waiting = []
        while waiting and len(running) < WORKERS and freeGb() >= MIN_FREE_GB:
            name, guns = waiting.pop(0)
            log = open(ROOT / name / "launch.log", "a", encoding="utf-8")
            running[name] = subprocess.Popen(cmd(name, guns), cwd=str(ROOT), stdout=log, stderr=subprocess.STDOUT,
                                             creationflags=0x00004000 | 0x08000000)
            say(f"{name}: started (pid {running[name].pid}, {freeGb():.1f} GB free)")
            time.sleep(60)
        if waiting or running:
            say(f"running {sorted(running)}, waiting {[w[0] for w in waiting]}, {freeGb():.1f} GB free")
        time.sleep(300)
    say("all done")


if __name__ == "__main__":
    main()
