# Runs one Blender script of the body, clothes or stump steps (mh_export.py, mh_stumps_blender.py) and writes down what it
# read: <read.json>, the files of this repo (fit_keys.py keys the next run on them), and beside it <...>.rec.json, everything
# the result was made from, for shape_store.py: a shape's saved result is used again only while all of that is the same.
#   blender.exe -b -noaudio --python tools/makehuman/fit_trace.py -- <config.json> <script.py> <read.json> [skip folder]
# The script sees the same command line as when run directly (-- <config.json>). Files under the skip folder (the step's
# own output) are left out, so reading its last output never makes the next run look changed.
#
# In the record (docs/setup/shape-store.md):
#   cfg     the settings the script looked at (not the ones it never asked for)
#   files   every file Python opened to read, in the repo or outside (MakeHuman's targets and clothes)
#   there   every path it asked about ("is there such a file?") and the answer
#   lists   every folder it listed
#   ran     the functions of this repo's Python that ran, per file, and where the script stopped
#   images  the pictures and libraries Blender itself loaded
import copy
import json
import os
import runpy
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))

_dash = sys.argv.index("--")
_cfg, _script, _out = sys.argv[_dash + 1:_dash + 4]
_skip = os.path.abspath(sys.argv[_dash + 4]) if len(sys.argv) > _dash + 4 else None
_cfg = os.path.abspath(_cfg)
_read, _wrote, _there, _lists, _ran = set(), set(), {}, set(), {}
_asked = {"keys": set(), "all": False, "seen": False}


def _fit_trace_hook(event, args):
    if _asked.get("done"):
        return
    if event == "open":
        if not args or not isinstance(args[0], (str, bytes, os.PathLike)):
            return
        mode = args[1] if len(args) > 1 and isinstance(args[1], str) else None
        flags = args[2] if len(args) > 2 and isinstance(args[2], int) else 0
        try:
            path = os.path.abspath(os.fsdecode(args[0]))
        except (TypeError, ValueError):
            return
        writes = any(c in mode for c in "wax+") if mode is not None else bool(flags & (os.O_WRONLY | os.O_RDWR))
        if writes:
            if path not in _read:
                _wrote.add(path)
        else:
            _read.add(path)
    elif event in ("os.listdir", "os.scandir"):
        frame = sys._getframe(1)
        if frame is not None and "importlib" in frame.f_code.co_filename:
            return      # Python looking for a module: the modules themselves are in the record
        try:
            _lists.add(os.path.abspath(os.fsdecode(args[0] if args and args[0] is not None else ".")))
        except (TypeError, ValueError):
            pass


_plain = {name: getattr(os.path, name) for name in ("exists", "isfile", "isdir", "lexists")}


def _fit_trace_asks(name):
    plain = _plain[name]

    def ask(path):
        answer = plain(path)
        try:
            _there.setdefault((name, os.path.abspath(os.fsdecode(path))), bool(answer))
        except (TypeError, ValueError):
            pass
        return answer
    return ask


class _Settings(dict):
    """The script's settings, writing down which it looked at. What the script sets itself is its own afterwards."""

    def __init__(self, data):
        super().__init__(data)
        self._own = set()

    def _look(self, key):
        if key not in self._own:
            _asked["keys"].add(key)

    def _whole(self):
        _asked["all"] = True

    def __getitem__(self, key):
        self._look(key)
        return super().__getitem__(key)

    def get(self, key, default=None):
        self._look(key)
        return super().get(key, default)

    def __contains__(self, key):
        self._look(key)
        return super().__contains__(key)

    def __setitem__(self, key, value):
        self._own.add(key)
        super().__setitem__(key, value)

    def setdefault(self, key, default=None):
        self._look(key)
        return super().setdefault(key, default)

    def pop(self, key, *default):
        self._look(key)
        self._own.add(key)
        return super().pop(key, *default)

    def update(self, *a, **k):
        for key in dict(*a, **k):
            self._own.add(key)
        super().update(*a, **k)

    def __iter__(self):
        self._whole()
        return super().__iter__()

    def keys(self):
        self._whole()
        return super().keys()

    def values(self):
        self._whole()
        return super().values()

    def items(self):
        self._whole()
        return super().items()

    def copy(self):
        self._whole()
        return dict(super().items())

    def __copy__(self):
        return self.copy()

    def __deepcopy__(self, memo):
        self._whole()
        return copy.deepcopy(dict(super().items()), memo)

    def __eq__(self, other):
        self._whole()
        return dict(super().items()) == other

    def __or__(self, other):
        self._whole()
        return dict(super().items()) | other

    def __len__(self):
        self._whole()
        return super().__len__()

    def __bool__(self):
        return True

    __hash__ = None


_json_load = json.load


def _fit_trace_json_load(fp, *a, **k):
    data = _json_load(fp, *a, **k)
    if isinstance(data, dict) and isinstance(getattr(fp, "name", None), str) and os.path.abspath(fp.name) == _cfg:
        _asked["seen"] = True
        return _Settings(data)
    return data


def _fit_trace_ran(code, offset):
    path = code.co_filename
    if path and not path.startswith("<"):
        _ran.setdefault(path, set()).add(code.co_qualname)
    return sys.monitoring.DISABLE


def _fit_trace_rel(path):
    """Repo-relative with / when the file is in the repo (and not in the skip folder or Git's own folder); else None."""
    if not path.startswith(REPO + os.sep) or (_skip and (path == _skip or path.startswith(_skip + os.sep))):
        return None
    rel = os.path.relpath(path, REPO).replace("\\", "/")
    return None if rel.startswith(".git/") or "/__pycache__/" in rel or not os.path.isfile(path) else rel


def _fit_trace_record(stops, images):
    """Everything above as plain data with names that hold on another copy of the repo (shape_store.Names)."""
    import shape_store
    with open(_cfg, encoding="utf-8") as f:
        settings = _json_load(f)
    names = shape_store.Names(os.path.dirname(_cfg), settings)
    own = os.path.dirname(os.path.abspath(settings["out"])) if settings.get("out") else None
    program = [os.path.abspath(p) for p in {sys.prefix, sys.base_prefix, os.path.dirname(os.__file__)}]
    import bpy
    program += [os.path.abspath(p) for p in (bpy.utils.resource_path("LOCAL"), bpy.utils.resource_path("SYSTEM")) if p]
    program += [os.path.abspath(p) for p in shape_store.mpfb_code() + [os.path.join(bpy.utils.user_resource("EXTENSIONS"), "user_default", "mpfb")]]
    temp = [os.path.abspath(p) for p in {tempfile.gettempdir(), bpy.app.tempdir} if p]

    def under(path, folder):
        return bool(folder) and (path == folder or path.startswith(folder.rstrip("/\\") + os.sep))

    program = [p for p in program if not under(REPO, p) and not under(_cfg, p)]     # (never a folder the work lies in)

    def counts(path):
        """Not the run's own files, not the program's (its version is in the key), nothing it wrote itself."""
        if path in _wrote or path == _cfg or under(path, own) or under(path, _skip) or "__pycache__" in path:
            return False
        if "[bl_ext" in path or "/extensions/.cache/" in path.replace("\\", "/") or os.path.basename(path) == "log_levels.json":
            return False        # Blender's and the addon's own book-keeping
        if path.endswith((".py", ".pyc")) or any(under(path, p) for p in program if p):
            return False
        if under(path, os.path.dirname(_cfg)):
            return True
        return not any(under(path, t) for t in temp if not under(REPO, t))

    # Blender reads some files itself, unseen from here (the shape of a garment beside its .mhclo): a file that was asked
    # for counts as read, and so does every shape beside a garment that was opened.
    read = {p for p in _read if counts(p) and not os.path.isdir(p)} | {p for (k, p), a in _there.items() if a and counts(p) and os.path.isfile(p)}
    for p in [p for p in read if p.lower().endswith(".mhclo")]:
        beside = os.path.dirname(p)
        read |= {os.path.join(beside, n) for n in os.listdir(beside) if n.lower().endswith(".obj")}

    record = {
        "cfg": None if _asked["all"] or not _asked["seen"] else {k: names.sha(settings[k]) if k in settings else None
                                                                 for k in sorted(_asked["keys"]) if k not in shape_store.PLACES},
        "whole": names.sha({k: v for k, v in settings.items() if k not in shape_store.PLACES}),
        "files": {names.of(p): shape_store.file_sha(p) for p in sorted(read)},
        "there": {k + " " + names.of(p): a for (k, p), a in sorted(_there.items()) if counts(p)},
        "lists": {names.of(p): shape_store.list_sha(p) for p in sorted(_lists) if counts(p) and os.path.isdir(p)},
        "ran": {}, "stops": {}, "images": {}}
    for path, functions in _ran.items():
        path = os.path.abspath(path)
        rel = _fit_trace_rel(path)
        if rel and path != os.path.abspath(__file__) and os.path.basename(path) != "shape_store.py":
            record["ran"][rel] = sorted(functions)
    for path, line in stops:
        rel = _fit_trace_rel(os.path.abspath(path))
        if rel in record["ran"]:
            record["stops"][rel] = shape_store.stop_mark(os.path.join(REPO, rel), line)
    record["images"] = {names.of(p): shape_store.file_sha(p) for p in sorted(images) if counts(p)}
    record["made"] = shape_store.code_keys(record["ran"], record["stops"])
    record["env"] = shape_store.env_keys(record["ran"], names)
    return record


sys.path.insert(0, HERE)
sys.addaudithook(_fit_trace_hook)
json.load = _fit_trace_json_load
for _name in _plain:
    setattr(os.path, _name, _fit_trace_asks(_name))
_tool = 3
sys.monitoring.use_tool_id(_tool, "rim3d fit_trace")
sys.monitoring.register_callback(_tool, sys.monitoring.events.PY_START, _fit_trace_ran)
sys.monitoring.set_events(_tool, sys.monitoring.events.PY_START)
sys.argv = sys.argv[:_dash + 1] + [_cfg]
_read.update({os.path.abspath(_script), os.path.abspath(__file__)})
_code, _stops = 0, []
try:
    runpy.run_path(_script, run_name="__main__")
except SystemExit as e:
    _code = e.code if isinstance(e.code, int) else (0 if e.code is None else 1)
    _tb = e.__traceback__
    while _tb is not None:
        if _tb.tb_frame.f_code.co_name == "<module>":
            _stops.append((_tb.tb_frame.f_code.co_filename, _tb.tb_lineno))
        _tb = _tb.tb_next
sys.monitoring.set_events(_tool, 0)
for _name, _f in _plain.items():      # (what follows is this file's own)
    setattr(os.path, _name, _f)
_asked["done"] = True
for _m in list(sys.modules.values()):
    _f = getattr(_m, "__file__", None)
    if _f:
        _read.add(os.path.abspath(_f))
if _code == 0:
    _mine = {os.path.abspath(_script), os.path.abspath(__file__)}
    _listed = sorted({r for r in map(_fit_trace_rel, _read) if r})
    try:
        import bpy
        _pictures = {os.path.abspath(bpy.path.abspath(i.filepath)) for i in bpy.data.images if i.filepath and i.source != "GENERATED"}
        _pictures |= {os.path.abspath(bpy.path.abspath(l.filepath)) for l in bpy.data.libraries if l.filepath}
        _rec = _fit_trace_record([s for s in _stops if s[0] != os.path.abspath(__file__)], {p for p in _pictures if os.path.isfile(p)})
        with open(_out[:-len(".read.json")] + ".rec.json" if _out.endswith(".read.json") else _out + ".rec.json", "w", encoding="utf-8") as _f:
            json.dump(_rec, _f, indent=1, sort_keys=True)
    except Exception as _e:     # no record: the run's result counts, it just isn't kept for the next time
        import traceback
        traceback.print_exc()
        print("[mh_export] no record of this run:", _e, flush=True)
    with open(_out, "w", encoding="utf-8") as _f:
        json.dump(_listed, _f, indent=1)
sys.exit(_code)
