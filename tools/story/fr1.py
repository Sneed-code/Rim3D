#!/usr/bin/env python3
"""The whole story text once more, written by Neon with the saved system instruction FR1 (sneed 2027-01-02), kept BESIDE the old text until
sneed has picked. Nothing here touches data/defs until `apply`.

  python3 tools/story/fr1.py ask <batch> <out.md>     the prompt to paste into AI Studio (system instruction FR1, Neon, thinking High)
  python3 tools/story/fr1.py take <batch> <answer>    checks the answer and keeps it as tools/story/fr1/<batch>.json
  python3 tools/story/fr1.py apply [batch ...]        puts the kept words into data/defs (all batches, or only those named)
  python3 tools/story/fr1.py list

A batch file is {file: {path: [old words, new words]}}. `apply` only changes a line that still has the old words.
"""
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
HERE = ROOT / "tools/story/fr1"
BASE = "a5e8601ff"  # chapter seven already in FR1, all the rest as it was before
S, L, Q, P, N = "Quests/Story.json", "StoryLogs/StoryLogs.json", "QuestTexts/QuestTexts.json", "Personas/Personas.json", "NewcomerTales/NewcomerTales.json"
SCENE = r"/(ship|stranger|narrator|persona)$"
# batch: (note, [(file, what of it by path)], part, parts)
BATCHES = {
    "chapters": ("temple", [(S, r"^(?!Story_Signature).*/(text|doneText|raidText|awayText|notYet|advice)$"), ("QuestItems/QuestItems.json", r"/text$"),
                            ("PlaceKinds/PlaceKinds.json", r"^Temple.*/found$"), ("SiteKinds/SiteKinds.json", r"/found$"), (L, r"^Temple_.*/text$")]),
    "stranger": ("stranger", [(L, r"^Call_Stranger_[1-4]/text$"), ("Scenes/TheRadio.json", SCENE), ("Scenes/TheChip.json", SCENE)]),
    "ship": ("ship", [(L, r"^(?!Call_|Temple_).*/text$")]),
    "tamsin1": ("tamsin", [("Scenes/ShipCore.json", SCENE), (P, r"/(title|about)$|/guide/(0|1|2|4)/|/idle/|/comments/")]),
    "tamsin2": ("tamsin", [(P, r"/topics/")]),
    "places": ("places", [("SiteTales/SiteTales.json", r"/clues/")]),
    "jobs1": ("jobs1", [(Q, r"/jobs/Errand_(Rescue|Salvage|Hunt|Escort|Investigate)/")]),
    "jobs2": ("jobs2", [(Q, r"^QuestTexts/(again|failed|claim)/|/jobs/Errand_(Raid|BreakTown|Barter|Deliver|Defend)/")]),
    "twists": ("twists", [(Q, r"/twists/"), ("Quests/Quests.json", r"/text$"), ("Quests/Errands.json", r"/text$"),
                          ("Quests/Travellers.json", r"/(text|died|alone|accepted|taskDone|caravan|late|foesCome)$"), ("Quests/Newcomers.json", r"/foes(Come|Gone)$")]),
    "peoples1": ("peoples", [("Customs/Customs.json", r"/(creed|habits/\d+|say|text)$")], 0, 2),
    "peoples2": ("peoples", [("Customs/Customs.json", r"/(creed|habits/\d+|say|text)$")], 1, 2),
    "newcomers1": ("newcomers", [(N, r"/(scene|said|accepted|declined)$")], 0, 4),
    "newcomers2": ("newcomers", [(N, r"/(scene|said|accepted|declined)$")], 1, 4),
    "newcomers3": ("newcomers", [(N, r"/(scene|said|accepted|declined)$")], 2, 4),
    "newcomers4": ("newcomers", [(N, r"/(scene|said|accepted|declined)$")], 3, 4),
    "events": ("events", [("Incidents/Incidents.json", r"/(text|one|more)$"), ("Letters/Letters.json", r"/(text|thing|target)$")]),
    "life": ("life", [("Gatherings/Gatherings.json", r"/(says(/\d+)?|notice(/\d+)?|about)$"), ("Backstories/Backstories.json", r"/description$")]),
}
LETTERS = {}  # a scene's line: the most letters that can be read in its time (kFilmLettersPerSecond in Film.cpp)
CLOCK = {}  # a scene's line by file and path: the most words that can be said in its time (about three a second)


def clock(name):
    if name not in CLOCK:
        out = {}
        raw = subprocess.run(["git", "show", f"{BASE}:data/defs/{name}"], cwd=ROOT, capture_output=True, check=True).stdout.decode()
        for scene in json.loads(raw):
            for i, shot in enumerate(scene.get("shots", [])):
                for j, line in enumerate(shot.get("lines", [])):
                    room = (shot["lines"][j + 1]["at"] if j + 1 < len(shot["lines"]) else shot["seconds"]) - line["at"]
                    LETTERS[line["text"]] = int(line.get("for", room) * 19)
                    out[line["text"]] = max(len(line["text"].split()), int(room * 2.9))
        CLOCK[name] = out
    return CLOCK[name]


NOT_SAID = re.compile(r"\u2014|\b(echo(es)?|whispers?|the void|tapestry|testament|ozone)\b", re.I)
SEXUAL = re.compile(r"\b(sexy?|sexual|naked|nude|lust|desire[sd]?|arous\w*|kiss\w*|breasts?|tits?|thighs?|cock|erotic|flirt\w*|moan\w*|seduc\w*|gorgeous|beautiful)\b", re.I)


def walk(node, path, out):
    if isinstance(node, dict):
        for key, value in node.items():
            walk(value, path + [str(node["who"])] if key == "text" and "who" in node else path + [key], out)
    elif isinstance(node, list):
        for i, value in enumerate(node):
            walk(value, path + [value["defName"] if isinstance(value, dict) and "defName" in value else str(i)], out)
    elif isinstance(node, str):
        out.append(("/".join(path), node))


def strings(name):
    out = []
    raw = subprocess.run(["git", "show", f"{BASE}:data/defs/{name}"], cwd=ROOT, capture_output=True, check=True).stdout.decode()
    walk(json.loads(raw), [], out)
    return out


def entries(batch):
    """[(file, path, piece number or None, old piece)]: a radio call is one piece for each thing said."""
    _, wanted, *part = BATCHES[batch]
    out = []
    for name, rule in wanted:
        for path, text in strings(name):
            if not re.search(rule, path) or "/note" in path or "/speakers" in path or not text.strip():
                continue
            if path.startswith("Call_"):
                out += [(name, path, i, said) for i, said in enumerate(text.split("\n\n"))]
            else:
                out.append((name, path, None, text))
    if part:
        people = list(dict.fromkeys(e[1].split("/")[0] for e in out))  # never cut a person or a people in two
        n, parts = part
        mine = set(people[len(people) * n // parts:len(people) * (n + 1) // parts])
        out = [e for e in out if e[1].split("/")[0] in mine]
    return out


def ask(batch):
    lines = [(HERE / "brief.md").read_text(encoding="utf-8"), (HERE / f"{BATCHES[batch][0]}.md").read_text(encoding="utf-8"), "# THE TEXT\n"]
    for n, (name, path, _, text) in enumerate(entries(batch), 1):
        most = f", at most {clock(name)[text]} words" if name.startswith("Scenes/") else ""
        lines.append(f"{n} [{path}{most}] " + text.replace("\n", "\\n"))
    return "\n".join(lines) + "\n"


def take(batch, answer):
    mine, new = entries(batch), {}
    for line in answer.splitlines():
        m = re.match(r"\s*(\d+)[.:)]?\s+(.*\S)", line)
        if m:
            new[int(m.group(1))] = re.sub(r"^\[[^\]]*/[^\]]*\]\s*", "", m.group(2)).replace("\\n", "\n")
    slots = lambda t: set(re.findall(r"\{[^}]*\}", t))
    loose = {"{who}", "{he}", "{him}", "{his}", "{He}", "{His}", "{giver}"}
    wrong, pieces = [], {}
    for n, (name, path, piece, old) in enumerate(mine, 1):
        if n not in new:
            wrong.append(f"{n} {path}: missing")
            continue
        text = new[n] if " " in old.strip() else old  # a quest's or topic's own name, not words
        if slots(text) - slots(old) - loose or slots(old) - slots(text) - loose:
            wrong.append(f"{n} {path}: slots {sorted(slots(old))} became {sorted(slots(text))}")
        for rule in (NOT_SAID, SEXUAL):
            if rule.search(text) and not rule.search(old):
                wrong.append(f"{n} {path}: {rule.search(text).group(0)!r}")
        if len(text) > max(70, len(old) * 1.8):
            wrong.append(f"{n} {path}: {len(old)} characters became {len(text)}")
        if name.startswith("Scenes/") and len(text.split()) > clock(name)[old]:
            wrong.append(f"{n} {path}: {len(text.split())} words, room for {clock(name)[old]}")
        if name.startswith("Scenes/") and len(text) > LETTERS[old]:
            wrong.append(f"{n} {path}: {len(text)} letters, room for {LETTERS[old]}")
        if piece is not None and not text.startswith(old.split(": ")[0] + ": "):
            wrong.append(f"{n} {path}: nobody says it")
        pieces.setdefault((name, path), []).append((old, text))
    print("\n".join(wrong) or "all lines pass")
    kept = {}
    for (name, path), said in pieces.items():
        kept.setdefault(name, {})[path] = ["\n\n".join(s[i] for s in said) for i in (0, 1)]
    (HERE / f"{batch}.json").write_text(json.dumps(kept, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    return 1 if wrong else 0


def apply(batches):
    for batch in batches:
        for name, lines in json.loads((HERE / f"{batch}.json").read_text(encoding="utf-8")).items():
            file = ROOT / "data/defs" / name
            raw = file.read_bytes().decode("utf-8")
            quote = lambda t: json.dumps(t, ensure_ascii=False)
            now = []
            walk(json.loads(raw), [], now)
            by_old = {}  # the same old words can stand in several places, each with its own new ones
            for path, (old, new) in lines.items():
                if old != new:
                    by_old.setdefault(old, {})[path] = new
            for old, news in by_old.items():
                places = [path for path, text in now if text == old]
                pieces = raw.split(quote(old))
                if len(pieces) != len(places) + 1 or not set(news) <= set(places):
                    if any((path, new) not in now for path, new in news.items()):
                        print(f"{name} {', '.join(news)}: no longer has the old words, left alone")
                    continue
                raw = pieces[0] + "".join(quote(news.get(path, old)) + piece for path, piece in zip(places, pieces[1:]))
            json.loads(raw)
            file.write_bytes(raw.encode("utf-8"))


if __name__ == "__main__":
    what, *rest = sys.argv[1:] or ["list"]
    if what == "ask":
        pathlib.Path(rest[1]).write_text(ask(rest[0]), encoding="utf-8")
    elif what == "take":
        sys.exit(take(rest[0], pathlib.Path(rest[1]).read_text(encoding="utf-8")))
    elif what == "apply":
        apply(rest or [b for b in BATCHES if (HERE / f"{b}.json").exists()])
    else:
        for b in BATCHES:
            e = entries(b)
            print(f"{b:12} {len(e):4} entries, {sum(len(x[3]) for x in e):6} characters", "done" if (HERE / f"{b}.json").exists() else "")
