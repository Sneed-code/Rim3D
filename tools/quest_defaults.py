"""Makes side quest settings exported from the game's tuning menu the game's own defaults.

  python3 tools/quest_defaults.py settings.txt     (the text the menu's Copy button gives, or Saved/QuestTuning.txt)
  python3 tools/quest_defaults.py --clear          (back to the numbers in the defs)

Writes `shipped` in data/defs/Rules/QuestTuning.json (docs/design/world-quests.md "The tuning menu"). New settings go on top of
those shipped before. Knobs that are gone from the game are ignored by the sim, so a typo is only told by the tests' knob list.
"""

import json
import pathlib
import re
import sys

DEF = pathlib.Path(__file__).resolve().parent.parent / "data/defs/Rules/QuestTuning.json"


def read(text):
    out = {}
    for number, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        key, equals, value = (part.strip() for part in line.partition("="))
        try:
            out[key] = float(value)
        except ValueError:
            sys.exit(f"line {number} is not a quest setting: {line}")
        if not equals or not key:
            sys.exit(f"line {number} is not a quest setting: {line}")
    return out


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    text = DEF.read_text(encoding="utf-8")
    shipped = {}
    if sys.argv[1] != "--clear":
        shipped = {row["key"]: row["value"] for row in json.loads(text)[0]["shipped"]}
        shipped.update(read(pathlib.Path(sys.argv[1]).read_text(encoding="utf-8-sig")))
    rows = json.dumps([{"key": key, "value": round(value, 4)} for key, value in shipped.items()])
    text, found = re.subn(r'"shipped": \[.*?\]', lambda _: '"shipped": ' + rows, text, flags=re.S)
    if found != 1:
        sys.exit(f"{DEF} has no list 'shipped'")
    json.loads(text)
    DEF.write_text(text, encoding="utf-8", newline="\n")
    print(f"{len(shipped)} settings are now the game's own")


if __name__ == "__main__":
    main()
