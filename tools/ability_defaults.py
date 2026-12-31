"""Makes settings from the game's master menu of spells, moves and talents the game's own numbers ("locking them in").

  python3 tools/ability_defaults.py settings.txt           (the text the menu's Copy button gives, or Saved/AbilityTuning.txt)
  python3 tools/ability_defaults.py settings.txt --check   (only says what would change)

Each line is "Kind/DefName/path = number" (docs/design/ability-tuning.md). The number is put in the def file where the old one
stands and nothing else in the file is touched. A weapon's number is written so that data/tuning.json's multiplier still gives
what the menu said; its swingSpeed, reach, spreadFactor and the like are added when it had none of its own. This is a number tweak: it can take the fast lane (docs/setup/fastlane.md).
"""

import json
import pathlib
import re
import sys

DEFS = pathlib.Path(__file__).resolve().parent.parent / "data/defs"
SPACE = re.compile(r"\s*")
NUMBER = re.compile(r"-?\d+(\.\d+)?([eE][-+]?\d+)?")
STRING = re.compile(r'"(?:[^"\\]|\\.)*"')


def spans(text):
    """Where every number and string of a JSON text stands: {path as a tuple: (from, to)}."""
    out = {}

    def value(at, path):
        at = SPACE.match(text, at).end()
        if text[at] in "[{":
            close = "]" if text[at] == "[" else "}"
            listed = text[at] == "["
            at = SPACE.match(text, at + 1).end()
            count = 0
            while text[at] != close:
                key = str(count)
                if not listed:
                    name = STRING.match(text, at)
                    key = json.loads(name.group())
                    at = SPACE.match(text, name.end()).end() + 1  # the colon
                at = SPACE.match(text, value(at, path + (key,))).end()
                if text[at] == ",":
                    at = SPACE.match(text, at + 1).end()
                count += 1
            return at + 1
        found = STRING.match(text, at) or NUMBER.match(text, at) or re.compile(r"true|false|null").match(text, at)
        out[path] = (at, found.end())
        return found.end()

    value(0, ())
    return out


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
            sys.exit(f"line {number} is not one of these settings: {line}")
        if not equals or key.count("/") != 2:
            sys.exit(f"line {number} is not one of these settings: {line}")
    return out


def written(value):
    return f"{value:.6g}"


def multiplier(tuning, kind, name, path):
    """What data/tuning.json multiplies this number by when the game reads it."""
    bare = ".".join(part for part in path.split(".") if not part.isdigit())
    return tuning.get(kind, {}).get(bare, 1.0) * tuning.get(f"{kind}/{name}", {}).get(bare, 1.0)


def lock_in(wanted, defs=DEFS, check=False):
    """Puts the numbers into the files. Gives [(key, old, new)] and the keys it found nowhere."""
    done, left = [], dict(wanted)
    tuning_file = defs.parent / "tuning.json"
    tuning = json.loads(tuning_file.read_text(encoding="utf-8")).get("defs", {}) if tuning_file.exists() else {}
    menu_file = defs / "Rules/WeaponTuning.json"
    menu = json.loads(menu_file.read_text(encoding="utf-8"))[0]["numbers"] if menu_file.exists() else []
    addable = {one["path"] for one in menu if "missing" in one}
    for kind in sorted({key.split("/")[0] for key in wanted}):
        for file in sorted((defs / kind).glob("*.json")):
            raw = file.read_bytes().decode("utf-8")
            where = spans(raw)
            names = {json.loads(raw[a:b]): path[0] for path, (a, b) in where.items() if len(path) == 2 and path[1] == "defName"}
            edits = []
            for key in list(left):
                its_kind, name, path = key.split("/")
                place = where.get((names.get(name), *path.split("."))) if its_kind == kind else None
                if place is None and its_kind == kind == "Abilities" and path == "cooldown" and name in names:
                    # It had the wait of the rule for all: from now on one of its own, which check_defs.py wants its source to say.
                    source = where[(names[name], "source")]
                    paid = where.get((names[name], "mana")) or where[(names[name], "focus")]
                    value = left.pop(key)
                    done.append((key, "the rule for all", written(value)))
                    edits.append(((source[1] - 1, source[1] - 1), " Its cooldown was set in the master menu."))
                    edits.append(((paid[1], paid[1]), f', "cooldown": {written(value)}'))
                    continue
                if place is None and its_kind == kind == "Things" and path in addable and name in names:
                    value, mark = left.pop(key), where[(names[name], "defName")]
                    done.append((key, "the usual", written(value)))
                    edits.append(((mark[1], mark[1]), f', "{path}": {written(value)}'))
                    continue
                if place is None:
                    continue
                value, old = left.pop(key), raw[place[0]:place[1]]
                new = ("true" if value > .5 else "false") if old in ("true", "false") else written(value / multiplier(tuning, kind, name, path))
                done.append((key, old, new))
                edits.append((place, new))
            for (a, b), value in sorted(edits, reverse=True):
                raw = raw[:a] + value + raw[b:]
            if edits and not check:
                json.loads(raw)
                file.write_bytes(raw.encode("utf-8"))
    return done, sorted(left)


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    if len(args) != 1:
        sys.exit(__doc__)
    done, left = lock_in(read(pathlib.Path(args[0]).read_text(encoding="utf-8-sig")), check="--check" in sys.argv)
    for key, old, new in done:
        print(f"{key}: {old} -> {new}")
    for key in left:
        print(f"NOT FOUND: {key}")
    print(f"{len(done)} numbers are now the game's own" if "--check" not in sys.argv else f"{len(done)} numbers would change")
    return 1 if left else 0


if __name__ == "__main__":
    sys.exit(main())
