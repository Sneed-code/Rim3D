"""Compare against the original regression survey rather than the illustration framing."""

import json, pathlib, collections

P = pathlib.Path
seen = collections.Counter()
for f in sorted(P("tiles").glob("??.json")):
    old = json.load(open(P("../TC_R/out") / f))
    new = json.load(open(f))
    assert old["plots"].keys() == new["plots"].keys()
    assert old["seams"] == new["seams"]
    for k, p in old["plots"].items():
        for field in ("footprint", "x", "y", "z", "yaw", "w", "d", "walk", "storeys", "variant", "type"):
            assert p[field] == new["plots"][k][field], (k, field)
        seen["plots"] += 1
    for k, p in new["routes"].items():
        if k in ("Ring Expressway", "North Bridge"):
            seen[k] += sum(r[0] == "TC_Vine" for r in p["fixtures"])
        assert [r for r in p["fixtures"] if r[0] != "TC_Vine"] == old["routes"][k]["fixtures"]
    for r in new["streets"].values():
        for v in r["fixtures"]:
            if v[0] in ("TC_Tree", "UR_Trunk"):
                seen[v[0]] += 1
    assert new["structures"] == old["structures"]
for k, n in seen.items():
    print(k, n)
assert min(seen[k] for k in ("Ring Expressway", "North Bridge", "TC_Tree", "UR_Trunk")) > 60
