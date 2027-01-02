# Keeps the result of every shape the body, clothes and stump steps build, so that only what a change touches is built again
# (sneed 2027-01-02: "if we do just breasts only it only touches breasts, not the whole body"; docs/setup/shape-store.md).
#
# creator-bodies, garments-fit and stumps-fit make one Blender run per body shape (a slider, a race, a build). Each run
# answers one question, where every point lies with this one shape on, and shares nothing with the others. Its answer is kept
# here with a record of everything it was made from, as the run itself saw it (fit_trace.py): the settings it asked for, the
# files it read, the files it looked for, the functions that ran. An answer is used again only while every one of those is
# the same today; anything new, changed, missing or unclear and the shape is built again.
#
# The store lies beside the art cache (Rim3D-artcache/_shapes), one for all copies of the game on this PC: a record names
# things by what they are, not where the copy lies, so a shape one copy has built serves the others.
#   RIM3D_SHAPES=<folder> puts it elsewhere, RIM3D_SHAPES=off turns it off.
import ast
import hashlib
import json
import os
import re
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))

VERSION = 1              # raise it to forget everything kept so far
PLACES = ("out", "garments_out", "dump_vertices", "work")      # settings that only say where a run writes
RECORDS_KEPT = 6         # answers kept for one shape (branches differ; the newest used stay)
DAYS_KEPT = 45           # an answer nobody has used this long goes
SPARSE = 0.6             # a mesh is kept as its differences from the plain one when they are smaller than this share


# ------------------------------------------------------------------ names and fingerprints

_sha_memo, _sha_lock = {}, threading.Lock()


def file_sha(path):
    """A file's content (remembered while its size and time stay the same); "missing" when it can't be read."""
    try:
        st = os.stat(path)
        key = (os.path.abspath(path), st.st_size, st.st_mtime_ns)
        with _sha_lock:
            if key in _sha_memo:
                return _sha_memo[key]
        h = hashlib.sha256()
        with open(path, "rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                h.update(chunk)
    except OSError:
        return "missing"
    with _sha_lock:
        _sha_memo[key] = h.hexdigest()
    return h.hexdigest()


def list_sha(path):
    """What a folder holds, by name."""
    try:
        return _sha("\n".join(sorted(n for n in os.listdir(path) if n != "__pycache__")))
    except OSError:
        return "missing"


def _sha(text):
    return hashlib.sha256(text.encode("utf-8", "surrogatepass")).hexdigest()


class Names:
    """Paths by names that hold on every copy of the repo: {work} the run's work folder, {repo}, else the path itself."""

    def __init__(self, work, _settings=None):
        self.work = os.path.abspath(work)

    def of(self, path):
        for name, folder in (("{work}", self.work), ("{repo}", REPO)):
            if path == folder or path.startswith(folder + os.sep):
                return name + path[len(folder):].replace("\\", "/")
        return path.replace("\\", "/")

    def path(self, name):
        for word, folder in (("{work}", self.work), ("{repo}", REPO)):
            if name.startswith(word):
                return folder + name[len(word):].replace("/", os.sep)
        return name.replace("/", os.sep)

    def plain(self, value):
        """A setting with the folders in it named the same way."""
        if isinstance(value, dict):
            return {k: self.plain(v) for k, v in value.items()}
        if isinstance(value, (list, tuple)):
            return [self.plain(v) for v in value]
        if isinstance(value, str) and os.path.isabs(value):
            return self.of(os.path.abspath(value))
        return value

    def sha(self, value):
        # (Not sorted: shapes are laid on in the order they are written, and the order shows in the last digit.)
        return _sha(json.dumps(self.plain(value), default=str))


def mpfb_code():
    """MakeHuman's addon in Blender's own folder, for each Blender on this PC."""
    found = []
    if os.environ.get("APPDATA"):
        root = os.path.join(os.environ["APPDATA"], "Blender Foundation", "Blender")
    else:
        root = os.path.expanduser("~/.config/blender")
    if os.path.isdir(root):
        for version in sorted(os.listdir(root)):
            p = os.path.join(root, version, "extensions", "user_default", "mpfb")
            if os.path.isdir(p):
                found.append(p)
    return found


def program_key(blender):
    """Blender and MakeHuman's addon as they are on this PC: another version of either builds everything again."""
    h = hashlib.sha256(f"store {VERSION}\n".encode())
    try:
        import shutil
        st = os.stat(shutil.which(blender) or blender)
        h.update(f"blender {st.st_size} {st.st_mtime_ns}\n".encode())
    except OSError:
        h.update(b"blender ?\n")
    for folder in mpfb_code():
        for at, dirs, files in os.walk(folder):
            dirs[:] = sorted(d for d in dirs if d != "__pycache__")
            for f in sorted(files):
                p = os.path.join(at, f)
                st = os.stat(p)
                what = file_sha(p) if f.endswith((".py", ".toml")) else f"{st.st_size} {st.st_mtime_ns}"
                h.update(f"{os.path.relpath(p, os.path.dirname(folder))} {what}\n".encode())
    return h.hexdigest()


# ------------------------------------------------------------------ the Python a run really ran

class _Strip(ast.NodeTransformer):
    """A file without what the run never used: functions that didn't run keep only their name, where running code says that
    name, and nothing at all otherwise; comments and descriptions go too."""

    def __init__(self, ran, named=None):
        self.ran, self.named, self.at = ran, named, []

    def _function(self, node):
        name = ".".join(self.at + [node.name])
        if name in self.ran:
            self.at += [node.name, "<locals>"]
            node.body = self._body([self.visit(n) for n in node.body])
            self.at = self.at[:-2]
            return node
        if (self.named is not None and node.name in self.named) or (node.name.startswith("__") and node.name.endswith("__")):
            return ast.Expr(ast.Constant("not run: " + node.name))
        return None

    visit_FunctionDef = visit_AsyncFunctionDef = _function

    def visit_ClassDef(self, node):
        self.at.append(node.name)
        node.body = self._body([self.visit(n) for n in node.body])
        self.at.pop()
        return node

    def visit_Lambda(self, node):
        return node     # part of the line it stands in

    @staticmethod
    def _body(nodes):
        kept = [n for n in nodes if n is not None and not (isinstance(n, ast.Expr) and isinstance(n.value, ast.Constant)
                                                          and not str(n.value.value).startswith("not run: "))]
        return kept or [ast.Pass()]

    def generic_visit(self, node):
        super().generic_visit(node)
        for field in ("body", "orelse", "finalbody"):
            nodes = getattr(node, field, None)
            if isinstance(nodes, list) and field == "body" and isinstance(node, ast.stmt) and not nodes:
                node.body = [ast.Pass()]
        return node


def _plain_value(node):
    """A table or number written out: making it does nothing else."""
    return all(isinstance(n, (ast.Constant, ast.Tuple, ast.List, ast.Dict, ast.Set, ast.UnaryOp, ast.USub, ast.UAdd, ast.BinOp,
                              ast.operator, ast.Load)) for n in ast.walk(node))


def _table(node):
    return (isinstance(node, ast.Assign) and all(isinstance(t, ast.Name) for t in node.targets) and _plain_value(node.value)
            and [t.id for t in node.targets] or None)


def _statements(tree):
    """The file's own top lines, and those in a try that wraps them."""
    yield tree.body
    for node in tree.body:
        if isinstance(node, ast.Try):
            yield node.body


def _cut(tree, mark):
    """Leaves out what comes after the line the run stopped at. False when that line is not there any more."""
    if not mark:
        return True
    for body in _statements(tree):
        for i, node in enumerate(body):
            if _sha(ast.dump(node)) == mark:
                del body[i + 1:]
                outer = tree.body
                if body is not outer:
                    at = next(k for k, n in enumerate(outer) if isinstance(n, ast.Try) and n.body is body)
                    del outer[at + 1:]
                return True
    return False


def stop_mark(path, line):
    """The top-level statement a run ended in (sys.exit), by what it says; None when it isn't one."""
    tree = ast.parse(_parsed(path))
    for body in reversed(list(_statements(tree))):
        for node in body:
            if node.lineno <= line <= (node.end_lineno or node.lineno) and not isinstance(node, ast.Try):
                return _sha(ast.dump(node))
    return None


class _Every:
    def __contains__(self, name):
        return True

    def add(self, name):
        pass


_trees, _tree_lock = {}, threading.Lock()


def _parsed(path):
    with _tree_lock:
        sha = file_sha(path)
        if (path, sha) not in _trees:
            with open(path, encoding="utf-8") as f:
                _trees[(path, sha)] = f.read()
        return _trees[(path, sha)]


def code_keys(ran, stops, root=REPO):
    """{file: fingerprint of the part of it that runs} for the functions that ran (fit_trace.py); a file that is gone,
    can't be read or no longer stops where it did has the fingerprint None."""
    trees, out = {}, {}
    for rel, functions in ran.items():
        try:
            tree = ast.parse(_parsed(os.path.join(root, rel)))
        except (OSError, SyntaxError, ValueError):
            out[rel] = None
            continue
        if not _cut(tree, stops.get(rel)):
            out[rel] = None
            continue
        trees[rel] = tree
    # First what running code says: every name, attribute and word in it.
    said, by_word = set(), False
    import copy
    for rel, tree in trees.items():
        bare = _Strip(set(ran[rel])).visit(copy.deepcopy(tree))
        for node in bare.body:
            if _table(node):
                continue
            for n in ast.walk(node):
                if isinstance(n, ast.Name):
                    said.add(n.id)
                elif isinstance(n, ast.Attribute):
                    said.add(n.attr)
                elif isinstance(n, ast.Constant) and isinstance(n.value, str) and n.value.isidentifier():
                    said.add(n.value)
                elif isinstance(n, ast.keyword) and n.arg:
                    said.add(n.arg)
                if isinstance(n, ast.Call) and isinstance(n.func, ast.Name):
                    # Something looked up by a name that is put together while running: any name could be meant.
                    if n.func.id in ("globals", "vars", "dir", "eval", "exec") or (
                            n.func.id in ("getattr", "hasattr") and len(n.args) > 1 and not isinstance(n.args[1], ast.Constant)):
                        by_word = True
    if by_word:
        said = _Every()
    # Tables a used table is made of count as used.
    tables = {}
    for tree in trees.values():
        for node in tree.body:
            for name in _table(node) or ():
                tables.setdefault(name, set()).update(n.value for n in ast.walk(node.value)
                                                      if isinstance(n, ast.Constant) and isinstance(n.value, str) and n.value.isidentifier())
    todo = [n for n in tables if n in said]
    while todo and not by_word:
        for word in tables[todo.pop()]:
            if word not in said:
                said.add(word)
                if word in tables:
                    todo.append(word)
    for rel, tree in trees.items():
        tree = _Strip(set(ran[rel]), said).visit(tree)
        kept = []
        for node in tree.body:
            names = _table(node)
            if names and not any(n in said for n in names) and not any(n.startswith("__") for n in names):
                continue
            if isinstance(node, ast.Expr) and isinstance(node.value, ast.Constant) and not str(node.value.value).startswith("not run: "):
                continue
            kept.append(node)
        for node in kept:
            for n in ast.walk(node):
                if isinstance(n, ast.ImportFrom):
                    n.names = [a for a in n.names if a.name == "*" or (a.asname or a.name) in said] or [ast.alias("nothing used")]
        out[rel] = _sha("\n".join(ast.dump(n) for n in kept))
    return out


class Watch:
    """Which functions of this repo's Python run while it is on: with watch("Bob"): ... Each part sees every function it uses,
    also one an earlier part used before it."""
    TOOL = 4

    def __init__(self):
        self.ran, self.on = {}, None

    def __call__(self, part):
        self.next = part
        return self

    def _saw(self, code, _):
        import sys
        path = os.path.abspath(code.co_filename) if not code.co_filename.startswith("<") else ""
        if path.startswith(REPO + os.sep) and path != os.path.abspath(__file__):
            rel = os.path.relpath(path, REPO).replace("\\", "/")
            self.ran[self.on].setdefault(rel, {"<module>"}).add(code.co_qualname)
        return sys.monitoring.DISABLE

    def __enter__(self):
        import sys
        self.on = self.next
        self.ran.setdefault(self.on, {})
        m = sys.monitoring
        m.use_tool_id(self.TOOL, "rim3d watch")
        m.register_callback(self.TOOL, m.events.PY_START, self._saw)
        m.set_events(self.TOOL, m.events.PY_START)
        m.restart_events()

    def __exit__(self, *_):
        import sys
        sys.monitoring.set_events(self.TOOL, 0)
        sys.monitoring.register_callback(self.TOOL, sys.monitoring.events.PY_START, None)
        sys.monitoring.free_tool_id(self.TOOL)
        self.on = None

    def of(self, *parts):
        """{file: functions} of these parts together."""
        out = {}
        for part in parts:
            for rel, functions in self.ran.get(part, {}).items():
                out.setdefault(rel, set()).update(functions)
        return {rel: sorted(f) for rel, f in sorted(out.items())}


_ENV = re.compile(r"""environ(?:\.get\(|\[)\s*["'](\w+)["']""")


def env_keys(ran, names, root=REPO):
    """Every environment variable those files ask for, as it is now."""
    asked = {"MPFB_DATA", "APPDATA", "LOCALAPPDATA", "HOME", "USERPROFILE"}
    for rel in ran:
        try:
            asked.update(_ENV.findall(_parsed(os.path.join(root, rel))))
        except OSError:
            pass
    return {v: names.plain(os.environ[v]) if v in os.environ else None for v in sorted(asked)}


def reads_pictures(ran, root=REPO):
    """True when a function that ran looks into a picture's pixels: then the pictures count too."""
    for rel, functions in ran.items():
        tree = _Strip(set(functions)).visit(ast.parse(_parsed(os.path.join(root, rel))))
        if any(isinstance(n, ast.Attribute) and n.attr == "pixels" for n in ast.walk(tree)):
            return True
    return False


_code_memo = {}


def differs(record, settings, work):
    """Why this record's answer can't be used for these settings today; None when everything it was made from is the same."""
    names = Names(work)
    if record.get("cfg") is None:
        if record.get("whole") != names.sha({k: v for k, v in settings.items() if k not in PLACES}):
            return "settings"
    else:
        for key, sha in record["cfg"].items():
            if (names.sha(settings[key]) if key in settings else None) != sha:
                return "setting " + key
    for name, sha in record["files"].items():
        if file_sha(names.path(name)) != sha:
            return "file " + name
    for question, answer in record["there"].items():
        ask, name = question.split(" ", 1)
        if bool(getattr(os.path, ask)(names.path(name))) != answer:
            return "found or gone: " + name
    for name, sha in record["lists"].items():
        if list_sha(names.path(name)) != sha:
            return "folder " + name
    memo = _sha(json.dumps([record["ran"], record["stops"], [file_sha(os.path.join(REPO, r)) for r in record["ran"]]], sort_keys=True))
    if memo not in _code_memo:
        _code_memo[memo] = (code_keys(record["ran"], record["stops"]), env_keys(record["ran"], names),
                            all(os.path.isfile(os.path.join(REPO, r)) for r in record["ran"]) and reads_pictures(record["ran"]))
    code, env, pictures = _code_memo[memo]
    for rel, sha in record["made"].items():
        if sha is None or code.get(rel) != sha:
            return "code " + rel
    if env != record["env"]:
        return "environment"
    if pictures:
        for name, sha in record["images"].items():
            if file_sha(names.path(name)) != sha:
                return "picture " + name
    return None


# ------------------------------------------------------------------ the store

def store_folder():
    """Where the shapes are kept; None when the store is off."""
    said = os.environ.get("RIM3D_SHAPES")
    if said:
        return None if said.lower() == "off" else said
    cache = os.environ.get("RIM3D_ARTCACHE")
    if cache and cache.lower() == "off":
        return None
    return os.path.join(cache or os.path.join(os.path.dirname(REPO), "Rim3D-artcache"), "_shapes")


def _write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(path), suffix=".tmp")
    with os.fdopen(fd, "wb") as f:
        f.write(data)
    os.replace(tmp, path)


class Store:
    """kind: "bodies", "garments" or "stumps". take() puts a kept answer where the run would have written it; keep() saves a
    run's answer with its record."""

    def __init__(self, kind, base, blender, folder=None, log=print):
        self.root = folder or store_folder()
        self.kind, self.base, self.log = kind, base, log
        self.program = program_key(blender) if self.root else None
        self.taken, self.built, self.why = 0, 0, {}
        self.lock, self._often = threading.Lock(), {}

    def _shape(self, label):
        return os.path.join(self.root, "shapes", self.kind, self.base, label)

    def _blob(self, sha):
        return os.path.join(self.root, "points", sha[:2], sha + ".npy")

    def _load(self, sha, often=False):
        import numpy as np
        with self.lock:
            if sha in self._often:
                return self._often[sha]
        a = np.load(self._blob(sha))
        if hashlib.sha256(a.tobytes()).hexdigest() != sha:
            raise ValueError("damaged: " + sha)
        if often:
            with self.lock:
                self._often[sha] = a
        return a

    def _put(self, a):
        import io
        import numpy as np
        sha = hashlib.sha256(a.tobytes()).hexdigest()
        path = self._blob(sha)
        if os.path.exists(path):
            os.utime(path)
        else:
            buf = io.BytesIO()
            np.save(buf, a)
            _write(path, buf.getvalue())
        return sha

    def _plain_points(self):
        """{mesh: (fingerprint, points)} of the first answer kept for this base: the others are kept as differences from it."""
        import numpy as np
        path = os.path.join(self._shape("_first"), "points.json")
        with self.lock:
            if not hasattr(self, "_ref"):
                try:
                    with open(path, encoding="utf-8") as f:
                        said = json.load(f)
                    self._ref = {m: (s, np.load(self._blob(s))) for m, s in said.items()}
                except (OSError, ValueError):
                    self._ref = {}
            return self._ref

    def take(self, label, settings, work, dump, extra=None):
        """True when a kept answer fits today's inputs; it then lies at `dump`, and the files the run read for fit_keys.py at
        <work>/<label>.read.json. extra: a second file the run makes."""
        if not self.root:
            return False
        import numpy as np
        folder = self._shape(label)
        why = "new"
        try:
            kept = sorted((os.path.join(folder, f) for f in os.listdir(folder) if f.endswith(".json")), key=os.path.getmtime, reverse=True)
        except OSError:
            kept = []
        for path in kept:
            try:
                with open(path, encoding="utf-8") as f:
                    entry = json.load(f)
                if entry["program"] != self.program:
                    why = "another Blender, MakeHuman addon or store"
                    continue
                reason = differs(entry["record"], settings, work)
                if reason:
                    why = reason if why == "new" else why
                    continue
                points = {}
                for mesh, e in entry["points"].items():
                    if "same" in e:
                        points[mesh] = self._load(e["same"])
                    else:
                        a = self._load(e["from"], often=True).copy()
                        a.view(np.uint8).reshape(len(a), -1)[self._load(e["at"])] = self._load(e["to"]).view(np.uint8).reshape(-1, a.itemsize)
                        points[mesh] = a
                    if hashlib.sha256(points[mesh].tobytes()).hexdigest() != e["sha"]:
                        raise ValueError("damaged: " + mesh)
                beside = points.pop("file:", None)
                if extra and beside is None:
                    continue
                if extra:
                    _write(extra, beside.tobytes())
                os.makedirs(os.path.dirname(dump), exist_ok=True)
                np.savez(dump, **points)
                _write(os.path.join(work, label + ".read.json"), json.dumps(entry["read"]).encode())
                now = time.time()
                for p in [path] + [self._blob(e[k]) for e in entry["points"].values() for k in ("same", "from", "at", "to") if k in e]:
                    os.utime(p, (now, now))
                with self.lock:
                    self.taken += 1
                return True
            except Exception as e:      # whatever is wrong with it: built again
                why = f"kept answer can't be read ({e})"
        with self.lock:
            self.why[label] = why
        return False

    def keep(self, label, work, dump, extra=None):
        """Saves what a run wrote to `dump` with its record. Anything that goes wrong only means it isn't kept."""
        with self.lock:
            self.built += 1
        if not self.root:
            return
        import numpy as np
        try:
            with open(os.path.join(work, label + ".rec.json"), encoding="utf-8") as f:
                record = json.load(f)
            with open(os.path.join(work, label + ".read.json"), encoding="utf-8") as f:
                read = json.load(f)
            if any(v is None for v in record["made"].values()) or not record["made"]:
                raise ValueError("its code can't be named")
            with np.load(dump) as z:
                data = {m: z[m] for m in z.files}
            if extra:
                data["file:"] = np.fromfile(extra, dtype=np.uint8)
            ref = self._plain_points()
            if not ref:
                ref = {m: (self._put(a), a) for m, a in data.items()}
                _write(os.path.join(self._shape("_first"), "points.json"), json.dumps({m: s for m, (s, _) in ref.items()}).encode())
                with self.lock:
                    self._ref = ref
            points = {}
            for mesh, a in data.items():
                sha = hashlib.sha256(a.tobytes()).hexdigest()
                e = {"sha": sha}
                base_sha, base = ref.get(mesh, (None, None))
                if base is not None and base.shape == a.shape and base.dtype == a.dtype and a.ndim == 1:
                    at = np.flatnonzero((base.view(np.uint8) != a.view(np.uint8)).reshape(len(a), -1).any(axis=1)).astype(np.uint32)
                    if sha == base_sha:
                        e["same"] = sha
                    elif at.nbytes + len(at) * a.itemsize < SPARSE * a.nbytes:
                        e.update({"from": base_sha, "at": self._put(at), "to": self._put(a[at])})
                if "same" not in e and "from" not in e:
                    e["same"] = self._put(a)
                points[mesh] = e
            entry = {"program": self.program, "record": record, "read": read, "points": points}
            text = json.dumps(entry, indent=1)
            _write(os.path.join(self._shape(label), _sha(text)[:24] + ".json"), text.encode("utf-8"))
        except (OSError, ValueError, KeyError) as e:
            self.log(f"  {label}: not kept for the next time ({e})")

    def tidy(self, now=None):
        """Old answers go: more than RECORDS_KEPT of one shape, or unused for DAYS_KEPT; then the points nobody names."""
        if not self.root or not os.path.isdir(os.path.join(self.root, "shapes")):
            return
        now = now or time.time()
        for at, _, files in os.walk(os.path.join(self.root, "sums")):       # (mh_work.py)
            for f in files:
                try:
                    if now - os.path.getmtime(os.path.join(at, f)) > DAYS_KEPT * 86400:
                        os.remove(os.path.join(at, f))
                except OSError:
                    pass
        named = set()
        for at, _, files in os.walk(os.path.join(self.root, "shapes")):
            mine = sorted((os.path.join(at, f) for f in files if f.endswith(".json")), key=os.path.getmtime, reverse=True)
            for i, path in enumerate(mine):
                try:
                    if os.path.basename(at) != "_first" and (i >= RECORDS_KEPT or now - os.path.getmtime(path) > DAYS_KEPT * 86400):
                        os.remove(path)
                        continue
                    with open(path, encoding="utf-8") as f:
                        entry = json.load(f)
                    if os.path.basename(at) == "_first":
                        named.update(entry.values())
                    else:
                        named.update(e[k] for e in entry["points"].values() for k in ("same", "from", "at", "to") if k in e)
                except (OSError, ValueError, KeyError, AttributeError):
                    pass
        for at, _, files in os.walk(os.path.join(self.root, "points")):
            for f in files:
                path = os.path.join(at, f)
                try:    # (an hour: another copy may just be writing its record)
                    if os.path.splitext(f)[0] not in named and now - os.path.getmtime(path) > 3600:
                        os.remove(path)
                except OSError:
                    pass

    def said(self):
        """One line for the log: how many shapes were used again, and why the others weren't."""
        reasons = {}
        for label, why in self.why.items():
            reasons.setdefault(why, []).append(label)
        rest = "; ".join(f"{len(l)} for {w} ({', '.join(l[:4])}{' ...' if len(l) > 4 else ''})" for w, l in
                         sorted(reasons.items(), key=lambda r: -len(r[1]))[:8])
        return f"shapes of {self.base}: {self.taken} used again, {self.built} built" + (": " + rest if rest else "")


def build(store, items, run, run_many, extra=None):
    """items as run_many takes them: (settings with "dump_vertices", work folder, label, ...). What the store has is taken from
    it, the rest is run side by side and kept."""
    todo = [it for it in items if not store.take(it[2], it[0], it[1], it[0]["dump_vertices"], extra)]

    def run_and_keep(*it):
        run(*it)
        store.keep(it[2], it[1], it[0]["dump_vertices"], extra)
    if todo:
        run_many(todo, run_and_keep)
    return todo
