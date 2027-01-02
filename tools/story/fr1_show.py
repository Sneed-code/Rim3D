#!/usr/bin/env python3
"""Old words and FR1 words side by side, for sneed to read: python3 tools/story/fr1_show.py <folder>. Reads tools/story/fr1/*.json, main quest first."""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
HERE = ROOT / "tools/story/fr1"
SKIP = re.compile(r"/(id|on|quest|needs(/\d+)?)$")
WORDS = {"text": "Text", "doneText": "When it is done", "raidText": "If they come to you", "awayText": "If you go to them", "notYet": "Not yet",
         "advice": "Advice", "found": "Found", "ask": "You ask", "about": "About", "title": "Title", "scene": "They arrive", "said": "They say",
         "accepted": "You say yes", "declined": "You say no", "creed": "Creed", "habits": "Habit", "tastes": "On a gift", "minds": "On your base",
         "dead": "Their dead", "holidays": "Holiday", "notice": "Notice", "offer": "Offer", "freed": "Freed", "label": "Button", "told": "What happens",
         "late": "Too late", "lost": "Lost", "description": "", "clues": "", "narrator": "Narrator", "stranger": "The stranger", "persona": "Tamsin",
         "ship": "The ship", "thing": "", "target": "", "one": "One raider", "more": "Two raiders", "says": "", "died": "Died", "alone": "Alone",
         "caravan": "With a caravan", "taskDone": "Task done", "foesCome": "The hunters come", "foesGone": "The hunters leave", "ask_": "Question"}


def defs(name):
    return {d["defName"]: d for d in json.loads((ROOT / f"data/defs/{name}").read_text(encoding="utf-8"))}


def nice(word):
    return re.sub(r"(?<=[a-z])(?=[A-Z0-9])", " ", word.replace("_", " ")).strip()


LABEL = {}
for path in [*(ROOT / "data/defs/Factions").glob("*.json"), *(ROOT / "data/defs").glob("Quest*/*.json")]:
    for d in json.loads(path.read_text(encoding="utf-8")):
        if isinstance(d, dict) and isinstance(d.get("label"), str):
            LABEL.setdefault(d.get("defName"), d["label"])
for name in ["StoryLogs/StoryLogs.json", "NewcomerTales/NewcomerTales.json", "Incidents/Incidents.json", "Gatherings/Gatherings.json",
             "Backstories/Backstories.json", "PlaceKinds/PlaceKinds.json", "SiteKinds/SiteKinds.json"]:
    for key, d in defs(name).items():
        label = d.get("label") or d.get("title") or nice(key)
        LABEL[key] = label.get("m", nice(key)) if isinstance(label, dict) else label


class Kept:
    def __init__(self):
        self.rows = []  # file, path, old, new
        for batch in sorted(HERE.glob("*.json")):
            for name, lines in json.loads(batch.read_text(encoding="utf-8")).items():
                self.rows += [(name, path, *pair) for path, pair in lines.items() if not SKIP.search(path) and not (pair[0] == pair[1] and " " not in pair[0])]
        self.seen = set()

    def take(self, name, pattern):
        out = [r for r in self.rows if r[0] == name and re.search(pattern, r[1]) and r[:2] not in self.seen]
        self.seen.update(r[:2] for r in out)
        return out


def cell(text, label):
    text = text.replace("{persona:ShipPersona}", "Tamsin").replace("|", "\\|").replace("\n", "<br>")
    return f"**{label}:** {text}" if label else text


def table(title, rows, label=None):
    if not rows:
        return ""
    out = [f"### {title}", "", "| OLD: in the game now | NEW: with FR1 |", "|---|---|"]
    for _, path, old, new in rows:
        parts = [p for p in path.split("/") if not p.isdigit()]
        name = label(path) if label else WORDS.get(parts[-1], WORDS.get(parts[1] if len(parts) > 1 else "", ""))
        if parts[-1] in ("say", "text") and len(parts) > 2 and parts[1] in ("tastes", "minds", "dead", "holidays"):
            name = WORDS[parts[1]]
        out.append(f"| {cell(old, name)} | {cell(new, name)} |")
    return "\n".join(out) + "\n"


def by_head(kept, name, pattern, label=None, depth=1):
    """One table for each def (or, with more depth, for each part of one)."""
    groups = {}
    for row in kept.take(name, pattern):
        groups.setdefault("/".join(row[1].split("/")[:depth]), []).append(row)
    return "\n".join(table(heading(key), rows, label) for key, rows in groups.items())


def heading(key):
    last = key.split("/")[-1]
    text = LABEL.get(last) or nice(last)
    return text[:1].upper() + text[1:]


def main_quest(kept):
    story, logs = "Quests/Story.json", "StoryLogs/StoryLogs.json"
    guide = lambda quest: kept.take("Personas/Personas.json", rf"/guide/{quest}/")
    out = []
    step = lambda path: f"Tamsin, step {int(path.split('/')[-1]) + 1}"
    for chapter, quest in enumerate(["PlaceToStand", "LongMercy", "ShipCore", "Stranger", "ColdDeck", "OpenEye"], 1):
        title = LABEL[f"Story_{quest}"]
        out += [f"## Chapter {chapter}: {title}\n", table("The quest", kept.take(story, f"^Story_{quest}/"))]
        if quest == "LongMercy":
            out.append(table("The Vigil's scouts", kept.take(story, "^Story_VigilScouts/")))
        if quest == "ShipCore":
            out.append(table("Scene: the voice in the wreck", kept.take("Scenes/ShipCore.json", ".")))
        if quest == "Stranger":
            out += [table("Tamsin tells you what to do", guide(0), step), table("Scene: on all channels", kept.take("Scenes/TheRadio.json", ".")),
                    table("The stranger's calls", kept.take(logs, "^Call_"), lambda p: LABEL[p.split("/")[0]]),
                    table("Scene: the chip", kept.take("Scenes/TheChip.json", ".")),
                    table("Quest items", kept.take("QuestItems/QuestItems.json", "Longnoon"), lambda p: nice(p.split("/")[0]))]
        if quest == "ColdDeck":
            out.append(table("Tamsin tells you what to do", guide(1), step))
        if quest == "OpenEye":
            out += [table("Tamsin tells you what to do", guide(2), step), table("Rooms of the temple", kept.take("PlaceKinds/PlaceKinds.json", "^Temple"), lambda p: heading(p.split("/")[0])),
                    table("Written in the temple", kept.take(logs, "^Temple_"), lambda p: LABEL[p.split("/")[0]])]
    return out


def write(folder, name, title, intro, parts):
    text = "\n".join([f"# {title}\n", intro + "\n", *[p for p in parts if p]])
    (folder / name).write_text(text, encoding="utf-8")
    print(name, len(text), text.count("\n| "))


def main():
    folder = pathlib.Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    kept = Kept()
    notes = json.loads((HERE / "notes.txt").read_text(encoding="utf-8"))
    persona, logs, texts, customs = "Personas/Personas.json", "StoryLogs/StoryLogs.json", "QuestTexts/QuestTexts.json", "Customs/Customs.json"
    write(folder, "1-main-quest.md", "Main quest, chapters one to six: old and FR1", notes["main"], main_quest(kept))
    topic = lambda p: {"ask": "You ask", "text": "Tamsin"}.get(p.split("/")[-1], "")
    write(folder, "2-tamsin-and-papers.md", "Tamsin, the ship's papers and the ruins: old and FR1", notes["tamsin"], [
        table("Tamsin's page", kept.take(persona, r"/(title|about)$|/idle/")), table("What you can ask her", kept.take(persona, "/topics/"), topic),
        table("What she says by herself", kept.take(persona, "/comments/"), lambda p: ""), table("Her steps for the laboratory job", kept.take(persona, "."), lambda p: f"Step {int(p.split('/')[-1]) + 1}"),
        by_head(kept, logs, ".", lambda p: ""), table("What the ruins look like", kept.take("SiteKinds/SiteKinds.json", "."), lambda p: heading(p.split("/")[0])),
        "## Diaries and notes in the ruins\n", by_head(kept, "SiteTales/SiteTales.json", ".", lambda p: f"Note {int(p.split('/')[-1]) + 1}")])
    write(folder, "3-side-quests.md", "Side quests, radio jobs and surprises: old and FR1", notes["side"], [
        by_head(kept, "Quests/Story.json", "."), table("Quest item", kept.take("QuestItems/QuestItems.json", "."), lambda p: nice(p.split("/")[0])),
        "## Travellers\n", by_head(kept, "Quests/Travellers.json", "."), "## Radio jobs\n", by_head(kept, texts, "/jobs/", None, 3),
        "## Surprises on the way\n", by_head(kept, texts, "/twists/", None, 3), "## Short lines\n", by_head(kept, texts, ".", lambda p: "", 2),
        table("Quests by letter", kept.take("Quests/Quests.json", "."), lambda p: heading(p.split("/")[0])),
        table("Jobs, one line each", kept.take("Quests/Errands.json", "."), lambda p: heading(p.split("/")[0]))])
    write(folder, "4-newcomers.md", "People who ask to join: old and FR1", notes["newcomers"], [
        by_head(kept, "NewcomerTales/NewcomerTales.json", "."), by_head(kept, "Quests/Newcomers.json", ".")])
    write(folder, "5-events-and-monsters.md", "Events, monsters and letters: old and FR1", notes["events"], [
        table("Monsters and raids", kept.take("Incidents/Incidents.json", "."), lambda p: heading(p.split("/")[0])),
        table("Letters", kept.take("Letters/Letters.json", "."), lambda p: heading(p.split("/")[0]))])
    write(folder, "6-peoples-feasts-backstories.md", "Peoples, feasts and backstories: old and FR1", notes["life"], [
        "## Peoples\n", by_head(kept, customs, "."), "## Feasts\n", by_head(kept, "Gatherings/Gatherings.json", "."),
        table("Backstories", kept.take("Backstories/Backstories.json", "."), lambda p: heading(p.split("/")[0]))])
    left = [r[:2] for r in kept.rows if r[:2] not in kept.seen]
    print("not shown:", left)


if __name__ == "__main__":
    main()
