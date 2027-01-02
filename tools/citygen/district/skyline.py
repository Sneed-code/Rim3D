"""What the districts next door see of a district with towers: a box for every tall building and its big names and screens, out of the finished
district (docs/design/city-layers.md). Run again whenever the district's plan or rules change.

    python3 skyline.py DISTRICT_TOOL SCENE        writes data/city/skylines/SCENE.json"""
import json
import os
import subprocess
import sys
import tempfile

DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../data/city")
TALL = 30.0                                   # metres: what stands lower is hidden behind the houses of the edge
SHOWN = ("NC_SignGiant_", "NC_Screen_Giant", "NC_Screen_Tall", "NC_Screen_Wide", "NC_Screen_Blade")


def main():
    tool, scene = sys.argv[1:3]
    with tempfile.NamedTemporaryFile(suffix=".json") as f:
        subprocess.run([tool, "--scene", os.path.join(DATA, "scenes", scene + ".json"), "--districts", os.path.join(DATA, "districts.json"), "--detail", "ultra", "--reach", "800", "--out", f.name],
                       check=True, stdout=subprocess.DEVNULL)
        o = json.load(open(f.name))
    fx, fy = o["focus"]
    towers = []
    for b in o["blocks"]:
        turned = round(b["yaw"] / 90) % 2
        w, d = (b["d"], b["w"]) if turned else (b["w"], b["d"])
        if min(w, d) < 20:
            continue
        z = [i[2] for n, rows in o["pieces"].items() if n.startswith("NC_") and "Sign" not in n and "Screen" not in n for i in rows
             if abs(i[0] - b["x"]) < w / 2 + 1 and abs(i[1] - b["y"]) < d / 2 + 1]
        if z and max(z) > TALL:
            towers.append([round(b["x"] - fx, 1), round(b["y"] - fy, 1), w, d, round(max(z) + 3, 1)])
    plan = json.load(open(os.path.join(DATA, "scenes", scene + ".json")))
    for v in plan.get("venues", []):              # a pre-made building with a tower above it stands on no block
        over = v.get("over")
        if over:
            z = [i[2] for n, rows in o["pieces"].items() if n.startswith("NC_") and "Sign" not in n and "Screen" not in n for i in rows
                 if abs(i[0] - v["x"]) < over["wide"] / 2 + 1 and abs(i[1] - v["y"]) < over["deep"] / 2 + 6]
            if z and max(z) > TALL:
                towers.append([round(v["x"] - fx, 1), round(v["y"] - fy, 1), over["wide"], over["deep"], round(max(z) + 3, 1)])
    pieces = {}
    for n, rows in sorted(o["pieces"].items()):
        if n.startswith(SHOWN):
            seen = [[round(i[0] - fx, 2), round(i[1] - fy, 2), round(i[2], 2), round(i[3] % 360, 1), round(i[9], 3), i[10]] for i in rows if i[2] > TALL * .6]
            if seen:
                pieces[n] = seen
    out = os.path.join(DATA, "skylines", scene + ".json")
    with open(out, "w") as f:
        f.write('{"about": "Made by tools/citygen/district/skyline.py. towers: x, y, width, depth, height; pieces: x, y, z, yaw, seed, style; from the district\'s middle.",\n"towers": ' +
                json.dumps(towers) + ',\n"pieces": {\n' + ",\n".join('"%s": %s' % (k, json.dumps(v)) for k, v in pieces.items()) + "}}\n")
    print(len(towers), "towers,", sum(map(len, pieces.values())), "names and screens")


if __name__ == "__main__":
    main()
