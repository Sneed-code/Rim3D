"""End-to-end delivery checks. Run from out after the final contact sheets."""

from pathlib import Path
from PIL import Image, ImageStat
from tempfile import TemporaryDirectory
import hashlib
import json
import re
import shutil
import subprocess
import sys


def load(path):
    return json.loads(Path(path).read_text())


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def plate(path, full=False):
    with Image.open(path) as im:
        im.load()
        if full:
            assert im.size == (1600, 900), path
        assert max(ImageStat.Stat(im.convert("RGB")).stddev) > 8, path
        return im.size


def run():
    subprocess.run(["build/tests"], check=True)
    city = Path("build/city").resolve()
    sites = load("data/cities/thalassa.json")["plots"]
    expected = {p.name: digest(p) for p in sorted(Path("tiles").glob("??.json"))}
    assert len(expected) == 25
    with TemporaryDirectory(dir="build") as d:
        root = Path(d)
        (root / "tiles").mkdir()
        shutil.copytree("data", root / "data")

        def call(*args, ok=True):
            result = subprocess.run([city, *args], cwd=root, capture_output=True, text=True)
            assert (result.returncode == 0) == ok, (args, result.stderr)
            return result.stdout

        for index in range(2):
            call("all")
            assert all(digest(root / "tiles" / n) == e for n, e in expected.items())
        print("All 25 exports match two independent runs")
        for bad in ["XX", "Z3", "B33"]:
            call("tile", bad, ok=False)
            call("drawing", bad, ok=False)
        edits = root / "data/cities/thalassa_edits.json"
        pristine = digest(edits)
        for op in [
            {"op": "set", "id": "C3.CC.stale", "type": "Garrison"},
            {"op": "set", "id": "A3.PA.L01.p0", "tint": "998811"},
            {"op": "add", "id": "Fault", "district": "CC", "points": [[50, 0], None]},
        ]:
            (root / "op.json").write_text(json.dumps(op))
            call("apply", "op.json", ok=False)
            assert digest(edits) == pristine
        assert "Commons Hall" in call("near", "1850", "2350", "35")
        for tile, uid in [("B3", "B3.CC.L08.p0"), ("C3", "C3.CC.L09.p0"), ("C4", "C4.HA.L15.p0")]:
            plot = sites[uid]
            arr = json.loads(call("pieces", tile, plot["block"]))[uid]
            for i, piece in enumerate(arr):
                assert -1 <= piece[6] < i
                assert piece[5] == piece[7] and piece[5] > 0
                assert not piece[0].startswith(("UR_Bin", "UR_Skip", "SR_Bin", "SR_BagPile"))
            print(uid, len(arr), "pieces")
        call("hit", "C4", "C4.HA.L15.p0", "0", "10000")
        assert json.loads(call("pieces", "C4", "C4.HA.L15"))["C4.HA.L15.p0"][0][5] == 0
    done = set()
    names = []
    for job in load("jobs/jobs.json"):
        name = job["job"]
        assert name not in done and set(job["needs"]) <= done
        done.add(name)
        batch = re.findall(r"^\| `(TC_\w+)`", Path("jobs", name + ".md").read_text(), re.M)
        assert 5 <= len(batch) <= 8, (name, batch)
        names.extend(batch)
    assert len(set(names)) == len(names)
    print(len(names), "unique mesh commissions in", len(done), "ordered batches")
    parts = re.findall(
        r'"((?:UR|TC)_\w+)"',
        "".join(p.read_text() for p in Path("code").glob("*.cpp")) + Path("data/cities/rules.json").read_text(),
    )
    for part in set(parts):
        assert part in names or part == "TC_Cooling" or Path("reference/kit_UR", part + ".glb").exists(), part
    kits = load("data/cities/modules.json")
    shipped = set(load("../TC_R/out/data/cities/modules.json"))
    shipped.update(p.stem for p in Path("../TC_11/pieces").glob("*.glb"))
    shipped.update(p.stem for p in Path("pieces").glob("*.glb"))
    assert len(shipped) == 87
    assert set(kits) == shipped
    for name, desc in kits.items():
        source = Path(desc["source"])
        assert source.exists() and name == source.stem
    print(len(kits), "catalogued modules")
    subprocess.run([sys.executable, "tools/validate_cell.py"], check=True)
    subprocess.run([sys.executable, "tools/validate_layout.py"], check=True)
    if "--data-only" in sys.argv:
        return
    for view in ["cell", "crown", "green", "works"]:
        for key in ["day", "soft", "dusk"]:
            plate("inspection/" + view + "_" + key + ".png")
    for view in ["flora", "rib", "tray", "intake_day", "lip_dusk", "rack"]:
        plate("inspection/" + view + ".png", True)
    for key in "ABCD":
        plate("compare_" + key + ".png")
    plate("inspection/lights.jpg")
    plate("passes/pass1_vs_pass2.jpg")
    seen = set()
    for tile in Path("tiles").glob("??.json"):
        citytile = load(tile)
        for group in ["streets", "routes"]:
            for run in citytile[group].values():
                seen.update(r[0] for r in run["fixtures"])
        for uid, arr in load(tile.with_suffix(".layers.json")).items():
            assert uid in citytile["plots"]
            seen.update(r[0] for r in arr)
    assert shipped <= seen, shipped - seen
    verified = {
        r.split()[1]
        for r in Path("build/verify_cache.log").read_text().splitlines()
        if r.startswith("Verified ")
    }
    assert shipped == verified
    print("All supplied modules resolved and re-imported")
    elapsed = []
    resident = []
    for view in ["city", "survey", "green", "crown", "works", "works_night"] + [
        n + "_" + k for n in ["B3", "C3", "C4"] for k in ["day", "night"]
    ]:
        path = Path("previews", view + ".png")
        plate(path, True)
        log = Path("build/renderlogs", view + ".log").read_text()
        peaks = re.findall(r"Peak KiB (\d+)", log)
        assert peaks and max(map(int, peaks)) < 6000000000 / 1024, view
        assert "Saved:" in log and "Traceback" not in log and "Missing {" not in log, view
        resident.append((max(map(int, peaks)) * 1024, view))
        minutes, seconds = re.findall(r"^(\d+):([\d.]+).*Saved:", log, re.M)[-1]
        elapsed.append(int(minutes) * 60 + float(seconds))
    print(
        "Combined render processes %.1f s, peak %.3f GB in %s"
        % (sum(elapsed), max(resident)[0] / 1e9, max(resident)[1])
    )
    for name in ["tiles_side_by_side", "concept_vs_render", "before_after", "A1_city", "contact_sheet"]:
        print(name, plate("previews/" + name + ".jpg"))
    assert len(Path("REPORT.md").read_text().splitlines()) <= 30
    print("Delivery validation passed.")


if __name__ == "__main__":
    run()
