"""Compact view layer from the runtime recipes. Preserve full records for interaction via CLI."""

import glob, json, subprocess, collections
from pathlib import Path

catalog = json.load(open("data/cities/modules.json"))
observed = collections.Counter()
for f in sorted(glob.glob("tiles/??.json")):
    tile = json.load(open(f))
    extra = {}
    for group in ("streets", "routes"):
        for run in tile[group].values():
            observed.update(r[0] for r in run["fixtures"])
    extra = json.loads(subprocess.check_output(["build/city", "drawing", Path(f).stem]))
    for items in extra.values():
        observed.update(row[0] for row in items)
    target = Path(f.replace(".json", ".layers.json"))
    encoded = json.dumps(extra, separators=(",", ":"))
    if not target.exists() or target.read_text() != encoded:
        target.write_text(encoded)
print("Resolved", len(set(catalog) & observed.keys()), "of", len(catalog))
for n in sorted(catalog):
    print(n, observed[n])
assert all(observed[n] for n in catalog)
