"""Makes the shield belts' models: python3 make.py <out dir> <scans dir> [names]. Each is painted by tools/robots/paint.py.

<out>/<Name>/<Name>.glb and T_<Name>_BaseColor, _Normal, _ORM, _Emissive.png. Scans: tools/robots/fetch_scans.sh.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WHAT = {"ShieldBeltGenLight": ("light", 2048), "ShieldBeltGen": ("ordinary", 2048), "ShieldBeltGenHeavy": ("heavy", 2048), "ShieldBeltPod": ("pod", 1024),
        "Apparel_ShieldBeltLight": ("ground_light", 2048), "Apparel_ShieldBeltHeavy": ("ground_heavy", 2048)}

if __name__ == "__main__":
    out, scans = [os.path.abspath(p) for p in sys.argv[1:3]]
    mods = os.path.join(out, "_modules")
    os.makedirs(mods, exist_ok=True)
    for name in sys.argv[3:] or WHAT:
        fn, size = WHAT[name]
        with open(os.path.join(mods, f"mod_{fn}.py"), "w") as f:
            f.write(f"import sys\nsys.path.insert(0, {HERE!r})\nimport belt\nbuild = belt.build_{fn}\n")
        with open(os.path.join(mods, "path.py"), "w") as f:
            f.write(f"import sys\nsys.path.insert(0, {mods!r})\n")
        subprocess.run(["blender", "-b", "--factory-startup", "--python-exit-code", "1", "-P", os.path.join(mods, "path.py"), "-P", os.path.join(HERE, "..", "robots", "paint.py"), "--", f"mod_{fn}",
                        os.path.join(out, name), scans, str(size)], check=True)
