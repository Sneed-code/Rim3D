"""Joins the city street kit briefs (docs/design/roads.md "Art") into briefs/<Run>.md for the Astra runner."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = ["RD_Kit", "RD_Street", "RD_Furniture"]
SOUNDS = ["RD_Sounds"]


def read(name):
    with open(os.path.join(HERE, name), encoding="utf-8") as f:
        return f.read().strip() + "\n"


def main(out):
    os.makedirs(out, exist_ok=True)
    for name in MODELS + SOUNDS:
        parts = ([read("_shared.md")] if name in MODELS else []) + [read(name + ".md")]
        with open(os.path.join(out, name + ".md"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n---\n\n".join(parts))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "briefs"))
