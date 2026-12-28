#!/usr/bin/env python3
"""Rewrites of the story text by another writer (Neon in Google's AI Studio), without touching anything but words.

  python3 tools/story/neon.py ask <batch> <out.md>     the brief plus the numbered old lines, to paste into AI Studio
  python3 tools/story/neon.py take <batch> <answer>    checks the answer and puts the lines into data/defs
  python3 tools/story/neon.py list                     the batches

An answer is one line per entry, `number text`. A slot such as {place} that wasn't in the old line, one that got lost, or a word the
brief forbids stops the lot; nothing is written until every line passes. Numbers go by the text as it was in BASE, so `ask` and
`take` agree after some of it has changed. Tamsin's lines ({persona:ShipPersona}: ...) are never handed out for rewriting.
"""
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
BASE = "0535b73cf5e01bc6162fbe410e74f71845e119b7"  # the text as it was before the first rewrite (2026-12-26)
S, L, Q = "Quests/Story.json", "StoryLogs/StoryLogs.json", "QuestTexts/QuestTexts.json"
STORY_KEYS = r"/(text|doneText|raidText|awayText)$"
# batch: [(file, what of it by path, note for the writer)]
BATCHES = {
    "stranger": [(S, r"^Story_Stranger" + STORY_KEYS), (L, r"^Call_Stranger_[123]/text$"), ("Scenes/TheRadio.json", r"narrator"),
                 ("Scenes/TheChip.json", r"stranger|narrator|persona"), ("QuestItems/QuestItems.json", r"/text$")],
    "ship": [(S, r"^(?!Story_Stranger).*" + STORY_KEYS), (L, r"^(?!Call_).*/text$")],
    "places": [("SiteTales/SiteTales.json", r"/clues/")],
    "jobs1": [(Q, r"/jobs/Errand_(Rescue|Salvage|Hunt|Escort|Investigate)/")],
    "jobs2": [(Q, r"^QuestTexts/(again|failed|claim)/|/jobs/Errand_(Raid|BreakTown|Barter|Deliver|Defend)/")],
    "twists": [(Q, r"/twists/"), ("Quests/Quests.json", r"/text$"), ("Quests/Errands.json", r"/text$"),
               ("Quests/Travellers.json", r"/(text|died|alone|accepted|taskDone|caravan|late|foesCome)$")],
    "peoples": [("Customs/Customs.json", r"/(creed|habits/\d+|say|text)$")],
}
NOT_SAID = re.compile(r"\u2014|;(?= )|\b(echo(es)?|whispers?|void|tapestry|testament|ozone)\b", re.I)


def walk(node, path, out):
    """(path, text, shot line) of every string; list entries go by defName, and a scene's line by who says it."""
    if isinstance(node, dict):
        for key, value in node.items():
            walk(value, path + [str(node["who"])] if key == "text" and "who" in node else path + [key], out)
    elif isinstance(node, list):
        for i, value in enumerate(node):
            walk(value, path + [value["defName"] if isinstance(value, dict) and "defName" in value else str(i)], out)
    elif isinstance(node, str):
        out.append(("/".join(path), node))


def old_text(name):
    return subprocess.run(["git", "show", f"{BASE}:data/defs/{name}"], cwd=ROOT, capture_output=True, check=True).stdout.decode()


def entries(batch):
    """[(file, path, piece number or None, old piece, locked)]: a radio call is one piece for each thing said."""
    out = []
    for name, wanted in BATCHES[batch]:
        found = []
        walk(json.loads(old_text(name)), [], found)
        for path, text in found:
            if not re.search(wanted, path) or "/note" in path or "speakers" in path or not text.strip():
                continue
            if path.startswith("Call_"):
                for i, said in enumerate(text.split("\n\n")):
                    out.append((name, path, i, said, said.startswith("{persona:")))
            else:
                out.append((name, path, None, text, path.endswith("/persona")))
    return out


def ask(batch):
    lines, n = [(ROOT / "tools/story/neon/brief.md").read_text(encoding="utf-8")], 0
    extra = ROOT / f"tools/story/neon/{batch}.md"
    if extra.exists():
        lines.append(extra.read_text(encoding="utf-8"))
    lines.append("# THE TEXT\n")
    for _, path, _, text, locked in entries(batch):
        n += not locked
        shown = text.replace("\n", "\\n")
        lines.append(f"LOCKED [{path}] {shown}" if locked else f"{n} [{path}] {shown}")
    return "\n".join(lines) + "\n"


def take(batch, answer):
    mine = [e for e in entries(batch) if not e[4]]
    new = {}
    for line in answer.splitlines():
        m = re.match(r"\s*(\d+)[.:)]?\s+(.*\S)", line)
        if m:
            new[int(m.group(1))] = re.sub(r"^\[[^\]]*/[^\]]*\]\s*", "", m.group(2)).replace("\\n", "\n")
    wrong = [f"{n}: missing" for n in range(1, len(mine) + 1) if n not in new]
    slots = lambda t: set(re.findall(r"\{[^}]*\}", t))
    for n, (_, path, piece, old, _) in enumerate(mine, 1):
        text = new.get(n, old)
        loose = {"{who}", "{he}", "{him}", "{his}", "{giver}"}
        if slots(text) - slots(old) or (slots(old) - slots(text)) - loose:
            wrong.append(f"{n} {path}: slots {sorted(slots(old))} became {sorted(slots(text))}")
        if NOT_SAID.search(text) and not NOT_SAID.search(old):
            wrong.append(f"{n} {path}: {NOT_SAID.search(text).group(0)!r}")
        if len(text) > max(70, len(old) * 1.5):
            wrong.append(f"{n} {path}: {len(old)} characters became {len(text)}")
        if piece is not None and not text.startswith(old.split(":")[0] + ": "):
            wrong.append(f"{n} {path}: nobody says it")
    if wrong:
        print("\n".join(wrong))
        return 1
    files, calls = {}, {}
    for n, (name, path, piece, old, _) in enumerate(mine, 1):
        if piece is None:
            files.setdefault(name, []).append((path, old, new[n]))
        else:
            calls.setdefault((name, path), {})[piece] = new[n]
    for (name, path), said in calls.items():
        found = []
        walk(json.loads(old_text(name)), [], found)
        was = dict(found)[path]
        files.setdefault(name, []).append((path, was, "\n\n".join(said.get(i, p) for i, p in enumerate(was.split("\n\n")))))
    for name, changes in files.items():
        write(name, changes)
    if batch == "stranger":
        scene_in_the_log()
    return 0


def write(name, changes):
    file = ROOT / "data/defs" / name
    raw = file.read_bytes().decode("utf-8")
    quote = lambda t: json.dumps(t, ensure_ascii=False)
    now = []
    walk(json.loads(raw), [], now)
    by_path = {}
    for path, text in now:
        by_path.setdefault(path, []).append(text)
    # Same path twice (two lines of one speaker in a shot can't be: their line numbers differ), same words twice: all alike.
    done = {}
    for path, old, text in changes:
        current = by_path[path][0]
        if current == text:
            continue
        if quote(current) not in raw:
            if done.get(current) == text:  # the same words elsewhere in the file, already changed the same way
                continue
            raise SystemExit(f"{name} {path}: not found as it is written")
        done[current] = text
        if raw.count(quote(current)) > 1:
            print(f"{name} {path}: the same words stand {raw.count(quote(current))} times, all changed")
        raw = raw.replace(quote(current), quote(text))
    json.loads(raw)
    file.write_bytes(raw.encode("utf-8"))


def scene_in_the_log():
    """The log book keeps what was said in the scene TheChip: the same words, without the narrator's."""
    scene = json.loads((ROOT / "data/defs/Scenes/TheChip.json").read_text(encoding="utf-8"))[0]
    names = {"stranger": "Unknown station", "persona": "{persona:ShipPersona}"}
    said = [f"{names[line['who']]}: {line['text']}" for shot in scene["shots"] for line in shot["lines"] if line["who"] in names]
    write(L, [("Call_Stranger_4/text", "", "\n\n".join(said))])


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "list"
    if what == "ask":
        pathlib.Path(sys.argv[3]).write_text(ask(sys.argv[2]), encoding="utf-8")
    elif what == "take":
        sys.exit(take(sys.argv[2], pathlib.Path(sys.argv[3]).read_text(encoding="utf-8")))
    else:
        for name in BATCHES:
            print(name, sum(not e[4] for e in entries(name)), "entries,", sum(len(e[3]) for e in entries(name) if not e[4]), "characters")
