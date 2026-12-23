"""Face cover per phase for each hair_slot.ps1 switch set: python hair_slot_table.py <HairSlot folder> <variant>..."""
import json
import sys
from pathlib import Path


def phases(node, out):
    if isinstance(node, dict):
        name = node.get("name") or node.get("phase")
        metrics = node.get("metrics") if isinstance(node.get("metrics"), dict) else node
        if name and isinstance(metrics, dict) and "faceHeld" in metrics:
            out[name] = metrics
        for v in node.values():
            phases(v, out)
    elif isinstance(node, list):
        for v in node:
            phases(v, out)
    return out


def main():
    root, variants = Path(sys.argv[1]), sys.argv[2:]
    data = {}
    for v in variants:
        f = root / v / "hair.json"
        data[v] = phases(json.loads(f.read_text(encoding="utf-8-sig")), {}) if f.exists() else {}
    names = sorted({n for d in data.values() for n in d})
    print("faceHeld (limit 0.05) / uprightFrames / resets")
    print("phase".ljust(28) + "".join(v.ljust(18) for v in variants))
    for n in names:
        row = n.ljust(28)
        for v in variants:
            m = data[v].get(n)
            row += (f"{float(m.get('faceHeld', 0)):.3f}/{int(m.get('uprightFrames', 0))}/{int(m.get('resets', 0))}" if m else "-").ljust(18)
        print(row)


if __name__ == "__main__":
    main()
