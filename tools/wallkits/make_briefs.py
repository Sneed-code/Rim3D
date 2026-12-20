"""Joins the wall kit briefs into one full brief per kit (tools/wallkits/README.md). Writes out/<Name>.md."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
STONE = ["WallKit_Sandstone", "WallKit_Granite", "WallKit_Limestone", "WallKit_Marble", "WallKit_Slate"]
MODELS = STONE + ["WallKit_WoodPlank", "WallKit_WoodLog", "WallKit_Steel"]


def read(name):
    with open(os.path.join(HERE, name), encoding="utf-8") as f:
        return f.read().strip() + "\n"


def main(out):
    os.makedirs(out, exist_ok=True)
    for name in MODELS:
        parts = [read("_wallkit.md")]
        if name in STONE:
            parts.append(read("_masonry.md"))
        parts.append(read(name + ".md"))
        with open(os.path.join(out, name + ".md"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n---\n\n".join(parts))
    with open(os.path.join(out, "WallSounds_Steel.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write(read("WallSounds_Steel.md"))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "out"))
