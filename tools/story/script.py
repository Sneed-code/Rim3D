#!/usr/bin/env python3
"""The ship persona's scene and talk as one text to read: python3 tools/story/script.py <out.txt> (docs/design/persona.md)"""
import json
import re
import sys
import textwrap
from pathlib import Path

DEFS = Path(__file__).resolve().parents[2] / "data" / "defs"
WHAT = ["High corner of the dark room. The player walks up to a round steel well in front of a records cabinet. Two lamps flicker on.",
        "An old jointed arm with a lens on the end wakes up, looks at the wrong wall, then finds the player.",
        "Over the arm's shoulder. It looks the player up and down.",
        "Close on the lens. It glances at the shelves behind it. A third of the memory blades are gone.",
        "From the side, both of them. The player puts a hand on the casing, as told, and takes it off again.",
        "The player's face, close.",
        "The two shutters of the well swing open, dust, and the core comes up on its lift. It is the size of a loaf, with a handle and a small lens.",
        "The lights die, the arm drops. The player stands with the core in both arms. The room behind is finished.",
        "Close on the two of them. Fade to black."]
WHEN = {"start": "Just after you pick her up", "event:raid": "First raid", "event:death": "First death", "event:remnant": "First war machines", "event:trader": "First traders",
        "event:research": "First research done", "event:slave": "If you take a slave", "event:executed": "If you execute a prisoner", "event:keel": "When you start your own ship",
        "chapter:Story_ColdDeck": "The next chapter begins", "step:Story_ColdDeck:0": "At the other half of the ship", "done:Story_ColdDeck": "After reading the sealed deck's records",
        "step:Side_DataPack:0": "At the old laboratory", "done:Side_DataPack": "Data pack found", "chapter:Story_Stranger": "The next chapter begins", "step:Story_Stranger:5": "When Longnoon is dead", "done:Story_Stranger": "After the call about the chip", "done:Story_VigilScouts": "After the first scouts", "days:3": "Day 3", "days:10": "Day 10"}


def load(path):
    return json.loads(re.sub(r"\{persona:ShipPersona\}", NAME, (DEFS / path).read_text(encoding="utf-8")))


def para(text):
    out = []
    for p in text.split("\n"):
        out += textwrap.wrap(p, 76, initial_indent="    ", subsequent_indent="    ") or [""]
    return out + [""]


def head(text):
    return ["=" * 70, text, "=" * 70, ""]


NAME = ""
NAME = load("Personas/Personas.json")[0]["label"]
persona, scene = load("Personas/Personas.json")[0], load("Scenes/ShipCore.json")[0]
logs = {x["defName"]: x for x in load("StoryLogs/StoryLogs.json")}
total = round(sum(s["seconds"] for s in scene["shots"]))
o = [f"{NAME.upper()}, THE SHIP'S PERSONA: scene and talk", "",
     f"The scene is {total // 60}:{total % 60:02d}. Hold Space to skip it. The player's character says nothing; a woman narrator says what the player",
     f"thinks. {NAME} has a woman's voice of her own (recorded later).", ""] + head("THE SCENE")
at = 0
for shot, what in zip(scene["shots"], WHAT, strict=True):
    o.append(f"{shot['name'].upper()}   ({int(at) // 60}:{int(at) % 60:02d}, {shot['seconds']} s)")
    o += textwrap.wrap(f"[{what}]", 76, initial_indent="  ", subsequent_indent="   ")
    o += [f"    {(scene['speakers'][ln['who']]['name'] or 'Narrator').upper()}: {ln['text']}" for ln in shot["lines"]] + [""]
    at += shot["seconds"]
for name, title in (("TheRadio", "THE SCENE AT THE RADIO"), ("TheChip", "THE SCENE WITH THE HEAD")):   # chapter 4, somebody who knows the ship
    film, at = load(f"Scenes/{name}.json")[0], 0
    o += head(title)
    for shot in film["shots"]:
        o.append(f"{shot['name'].upper()}   ({int(at) // 60}:{int(at) % 60:02d}, {shot['seconds']} s)")
        o += [f"    {(film['speakers'][ln['who']]['name'] or 'Narrator').upper()}: {ln['text']}" for ln in shot["lines"]] + [""]
        at += shot["seconds"]
o += head("THE STRANGER'S CALLS")
for name in ("Call_Stranger_1", "Call_Stranger_2", "Call_Stranger_3"):
    o += [logs[name]["label"].upper()] + para(logs[name]["text"])
o += head("AFTERWARDS: HER PAGE") + ["You ask, she answers, and the page keeps all of it.", ""]
for t in persona["topics"]:
    o += [t["ask"].upper() + ("   (after something else was found or asked)" if t.get("needs") else "")] + para(t["text"])
o += head("WHAT SHE SAYS BY HERSELF, each once")
for t in persona["comments"]:
    o += [WHEN.get(t["on"], t["on"]).upper()] + para(t["text"])
o += ["WHAT NEXT, with nothing on the list"] + para(persona["idle"][0]) + head("FOUND IN THE WRECK")
for name in ("Log_ShipCore", "Pad_LongMercy_Fault", "Pad_LongMercy_Key", "Pad_OrdoHistoria_1", "Pad_OrdoHistoria_2", "Pad_OrdoHistoria_3"):
    o += [logs[name]["label"].upper()] + para(logs[name]["text"])
Path(sys.argv[1]).write_text("\n".join(o), encoding="utf-8")
