#!/usr/bin/env python3
"""Makes the talk scenes of a chapter out of its logs, so that a line is written once (docs/design/scenes.md "Talks").

python3 tools/story/talks.py     reads data/defs/StoryLogs/Thalassa.json and tools/story/thalassa_moods.json, writes data/defs/Scenes/ThalassaTalks.json.

A log reads "Speaker: words", an empty line between one and the next. The moods file gives, for each log, who stands there, the scene's name if it isn't the
log's, and a letter for the mood of each line that isn't the persona's, and
(`answers`, if wanted) one for how the listener takes it. Change the words in the log and run this again.
"""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
LOGS = ROOT / "data/defs/StoryLogs/Thalassa.json"
MOODS = ROOT / "tools/story/thalassa_moods.json"
OUT = ROOT / "data/defs/Scenes/ThalassaTalks.json"
COLORS = [[0.8, 0.9, 1.0], [1.0, 0.78, 0.82], [0.85, 1.0, 0.82]]
PERSONA = "{persona:ShipPersona}"
LETTERS = {"p": "plain", "w": "warm", "h": "happy", "c": "curious", "u": "urgent", "s": "serious", "y": "uneasy", "f": "afraid", "d": "sad", "l": "cold",
           "a": "angry", "g": "disgusted", "r": "surprised"}
ANSWERS = {"a": "serious", "d": "sad", "r": "curious", "u": "curious", "c": "curious", "f": "uneasy", "l": "serious"}


def talk(log, plan):
    """One scene; raises when the moods don't fit the lines."""
    here = plan.get("them", {})
    here = here if isinstance(here, dict) else {here: "them"}     # several people: {name: key}, in the order of the step's `with`
    moods = list(plan["moods"])
    answers = list(plan.get("answers", "-" * len(moods)))      # how the listener takes each line; - = what goes with the mood
    if len(answers) != len(moods):
        raise SystemExit(f"{log['defName']}: {len(moods)} moods, {len(answers)} answers")
    speakers = {"you": {"name": "You", "color": [1.0, 0.95, 0.84]}}
    for (name, key), color in zip(here.items(), COLORS):
        speakers[key] = {"name": name, "color": color}
    lines = []
    for said in log["text"].split("\n\n"):
        name, text = said.split(": ", 1)
        line = {"who": "persona" if name == PERSONA else here.get(name, "voice"), "text": text}
        if line["who"] == "persona":
            speakers["persona"] = {"name": PERSONA, "color": [1.0, 0.82, 0.55], "machine": True}
        else:
            if line["who"] == "voice":
                speakers["voice"] = {"name": name, "color": [0.72, 0.86, 0.95], "machine": True}
            letter, taken = moods.pop(0), answers.pop(0)
            line["mood"] = LETTERS[letter]
            if taken != "-":
                line["answer"] = LETTERS[taken]
            elif letter in ANSWERS:
                line["answer"] = ANSWERS[letter]
        lines.append(line)
    if moods:
        raise SystemExit(f"{log['defName']}: {len(moods)} mood(s) too many")
    return {"defName": plan.get("scene", log["defName"]), "source": "ours", "label": log["label"], "loose": True,
            "note": f"Made by tools/story/talks.py from the log {log['defName']}: change the words there.",
            "speakers": speakers, "talk": {"people": ["you", *here.values()], "enter": plan.get("enter", False), **({"enemiesM": plan["enemiesM"]} if "enemiesM" in plan else {}), "lines": lines}}


def main():
    logs = {log["defName"]: log for log in json.loads(LOGS.read_text(encoding="utf-8"))}
    plans = json.loads(MOODS.read_text(encoding="utf-8"))
    made = [talk(logs[name], plan) for name, plan in plans.items()]
    OUT.write_text("[\n" + ",\n".join("  " + json.dumps(scene, ensure_ascii=False) for scene in made) + "\n]\n", encoding="utf-8", newline="\n")
    print(f"{len(made)} talks")
    return 0


if __name__ == "__main__":
    sys.exit(main())
