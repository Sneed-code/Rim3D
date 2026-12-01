# MakeHuman's ARKit face units (docs/design/faces-mocap.md "The face shapes"): the free "faceunits01" asset pack (CC0,
# by Mika Suominen, https://static.makehumancommunity.org/assets/assetpacks/faceunits01.html), 52 targets on the MakeHuman
# base mesh following Apple ARKit's blendshape standard, the curves our facial capture is recorded in. mh_creator.py
# fetches it once into game/Saved/MakeHuman/_packs/faceunits01 (not in Git) and builds a creator morph Face_AK_<name> from
# each (creator.json); mh_export.py finds a unit's file here.
#   python tools/makehuman/faceunits.py        fetch the pack if missing and check all 52 are there
import io
import os
import sys
import urllib.request
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
FOLDER = os.path.join(REPO, "game", "Saved", "MakeHuman", "_packs", "faceunits01")
URLS = ["https://files.makehumancommunity.org/functional/faceunits01.zip",
        "https://files2.makehumancommunity.org/functional/faceunits01.zip"]

# Apple ARKit's 52 blendshapes, in ARKit's own order (the names MPFB's FaceService and our capture use).
UNITS = [
    "eyeBlinkLeft", "eyeLookDownLeft", "eyeLookInLeft", "eyeLookOutLeft", "eyeLookUpLeft", "eyeSquintLeft", "eyeWideLeft",
    "eyeBlinkRight", "eyeLookDownRight", "eyeLookInRight", "eyeLookOutRight", "eyeLookUpRight", "eyeSquintRight", "eyeWideRight",
    "jawForward", "jawLeft", "jawRight", "jawOpen",
    "mouthClose", "mouthFunnel", "mouthPucker", "mouthLeft", "mouthRight", "mouthSmileLeft", "mouthSmileRight",
    "mouthFrownLeft", "mouthFrownRight", "mouthDimpleLeft", "mouthDimpleRight", "mouthStretchLeft", "mouthStretchRight",
    "mouthRollLower", "mouthRollUpper", "mouthShrugLower", "mouthShrugUpper", "mouthPressLeft", "mouthPressRight",
    "mouthLowerDownLeft", "mouthLowerDownRight", "mouthUpperUpLeft", "mouthUpperUpRight",
    "browDownLeft", "browDownRight", "browInnerUp", "browOuterUpLeft", "browOuterUpRight",
    "cheekPuff", "cheekSquintLeft", "cheekSquintRight", "noseSneerLeft", "noseSneerRight", "tongueOut",
]
PREFIX = "Face_AK_"


def _stem(filename):
    low = filename.lower()
    for ext in (".target.gz", ".target"):
        if low.endswith(ext):
            return filename[:-len(ext)]
    return None


def index(folder=FOLDER):
    """Every target file under the folder by its name, lower case: {"jawopen": path}. A name with a prefix ("arkit-jawOpen",
    "faceunits01_jawOpen") is filed under the unit name it ends with too."""
    found = {}
    for root, _dirs, files in os.walk(folder):
        for f in files:
            stem = _stem(f)
            if stem is None:
                continue
            path = os.path.join(root, f)
            found.setdefault(stem.lower(), path)
            for unit in UNITS:
                if stem.lower().endswith(unit.lower()) and stem.lower()[-len(unit) - 1:-len(unit)] in ("-", "_", "/", " ", "."):
                    found.setdefault(unit.lower(), path)
    return found


def find(folder, unit):
    """The target file of one unit (by its ARKit name), or None."""
    return index(folder).get(unit.lower())


def missing(folder=FOLDER):
    have = index(folder)
    return [u for u in UNITS if u.lower() not in have]


def ensure(folder=FOLDER, log=print):
    """Fetches the pack into the folder unless all 52 units are already there; returns the folder. Exits on failure (a
    creator build without them would carry empty face morphs)."""
    if not missing(folder):
        return folder
    last = None
    for url in URLS:
        try:
            log("faceunits: fetching", url)
            req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (asset fetch)"})
            data = urllib.request.urlopen(req, timeout=120).read()
            os.makedirs(folder, exist_ok=True)
            with zipfile.ZipFile(io.BytesIO(data)) as z:
                for member in z.namelist():
                    target = os.path.abspath(os.path.join(folder, member))
                    if not target.startswith(os.path.abspath(folder) + os.sep):
                        continue  # no paths out of the folder
                    if member.endswith("/"):
                        os.makedirs(target, exist_ok=True)
                        continue
                    os.makedirs(os.path.dirname(target), exist_ok=True)
                    with open(target, "wb") as out:
                        out.write(z.read(member))
            break
        except Exception as e:  # noqa: BLE001 - try the mirror
            last = e
            log("faceunits:", url, "failed:", e)
    gone = missing(folder)
    if gone:
        raise SystemExit(f"faceunits: {len(gone)} of 52 ARKit face units missing in {folder} ({', '.join(gone[:8])}); "
                         f"last error: {last}")
    log("faceunits: all 52 ARKit face units in", folder)
    return folder


if __name__ == "__main__":
    ensure(sys.argv[1] if len(sys.argv) > 1 else FOLDER)
