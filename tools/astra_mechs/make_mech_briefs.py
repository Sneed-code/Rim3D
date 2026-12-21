"""Write the per-machine brief parts of the Astra mech remake: <out>/<Model>.md = the machine (mechs.py) + its game
contract (tools/codex_assets/rerig/make_briefs.py from assets/animal_art.json).
  python tools/astra_mechs/make_mech_briefs.py <out folder>"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mechs import MECHS, DISRUPTOR_CONTRACT  # noqa: E402

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
tmp = tempfile.mkdtemp()
old = [m for m in MECHS if m != "Mech_Disruptor"]
subprocess.check_call([sys.executable, os.path.join(HERE, "..", "codex_assets", "rerig", "make_briefs.py"), tmp] + old,
                      stdout=subprocess.DEVNULL)
for name, m in MECHS.items():
    lines = ["# This machine: %s (%s; game def %s)" % (name, m["label"], m["defs"]), "",
             "- Size: %s. Mass %d kg (real, used by the game's physics; wreck limb masses sum to it)." % (m["size"], m["mass"]),
             "- Triangles LOD0 %s. Texture size %d." % (m["tris"], m["tex"]), "",
             "## Look", m["look"], "", "## Movement character", m["moves"], "",
             "## Attacks, specials and extra clips", m["attacks"], "", "## Special", m["special"], "",
             "## Machine-specific sound cues (on top of the common list)", m["sounds"], ""]
    if name == "Mech_Disruptor":
        contract = DISRUPTOR_CONTRACT
    else:
        contract = open(os.path.join(tmp, name + ".md"), encoding="utf-8").read()
        contract = contract.replace("# This machine: %s" % name, "## Game contract (from the old model in src/)", 1)
        contract += ("\nThe old model's clips listed here keep their names, lengths and strike fractions; their content "
                     "is redone to the new standard. Bones the old model had that the contract does not list may change.\n")
    with open(os.path.join(out, name + ".md"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n" + contract)
    print("wrote", name)
