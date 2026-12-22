# Runs one Blender script of the garments-fit or stumps-fit art step (mh_export.py, mh_stumps_blender.py) and writes
# which files of this repo it read: its own Python modules and its data (fit_keys.py keys the next run on them).
#   blender.exe -b -noaudio --python tools/makehuman/fit_trace.py -- <config.json> <script.py> <read.json> [skip folder]
# The script sees the same command line as when run directly (-- <config.json>). Files under the skip folder (the step's
# own output) are left out, so reading its last output never makes the next run look changed.
import json
import os
import runpy
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))

_dash = sys.argv.index("--")
_cfg, _script, _out = sys.argv[_dash + 1:_dash + 4]
_skip = os.path.abspath(sys.argv[_dash + 4]) if len(sys.argv) > _dash + 4 else None
_read = set()


def _fit_trace_hook(event, args):
    if event != "open" or not args or not isinstance(args[0], (str, bytes, os.PathLike)):
        return
    mode = args[1] if len(args) > 1 and isinstance(args[1], str) else "r"
    if any(c in mode for c in "wax+"):
        return
    try:
        path = os.path.abspath(os.fsdecode(args[0]))
    except (TypeError, ValueError):
        return
    _read.add(path)


def _fit_trace_rel(path):
    """Repo-relative with / when the file is in the repo (and not in the skip folder or Git's own folder); else None."""
    if not path.startswith(REPO + os.sep) or (_skip and (path == _skip or path.startswith(_skip + os.sep))):
        return None
    rel = os.path.relpath(path, REPO).replace("\\", "/")
    return None if rel.startswith(".git/") or "/__pycache__/" in rel or not os.path.isfile(path) else rel


sys.addaudithook(_fit_trace_hook)
sys.argv = sys.argv[:_dash + 1] + [_cfg]
_read.update({os.path.abspath(_script), os.path.abspath(__file__)})
_code = 0
try:
    runpy.run_path(_script, run_name="__main__")
except SystemExit as e:
    _code = e.code if isinstance(e.code, int) else (0 if e.code is None else 1)
for _m in list(sys.modules.values()):
    _f = getattr(_m, "__file__", None)
    if _f:
        _read.add(os.path.abspath(_f))
if _code == 0:
    with open(_out, "w", encoding="utf-8") as _f:
        json.dump(sorted({r for r in map(_fit_trace_rel, _read) if r}), _f, indent=1)
sys.exit(_code)
