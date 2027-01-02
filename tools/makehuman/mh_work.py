# Keeps the slow sums of putting the clothes together (lifting cloth off the big bodies in every pose, off the rounder skin in
# every shape, and giving skin back where cloth hangs open), one file per garment, so that a garment a change doesn't touch
# isn't worked out again (docs/setup/shape-store.md "Finished sums").
#
# Unlike shape_store.py this needs no record of what was read: each of these sums gets all it uses handed to it, so its
# name is the content of exactly those numbers, plus the Python files that do the sum, numpy and Blender. One digit
# different anywhere and it is a new sum. A file that is damaged or missing only means working it out again.
#
# Off unless the step says which body it is working on (begin), and with RIM3D_SHAPES=off.
import hashlib
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
VERSION = 1
RUNS_KEPT = 4           # a sum that this many newer runs didn't use goes
_on = {"folder": None, "stamps": {}, "used": 0, "made": 0}


def begin(base):
    """The sums from here on are for this body (a folder name, such as CreatorFemale_garments)."""
    import shape_store
    folder = shape_store.store_folder()
    _on.update(folder=os.path.join(folder, "sums", base) if folder else None, used=0, made=0)


def said():
    return "%d slow sums taken as they were, %d worked out" % (_on["used"], _on["made"])


def _stamp(files):
    """The code that does the sum, and the programs under it."""
    key = tuple(files)
    if key not in _on["stamps"]:
        h = hashlib.sha256(("%d numpy %s %s" % (VERSION, np.__version__, sys.version)).encode())
        try:
            import bpy
            h.update(b"blender " + bpy.app.version_string.encode() + bpy.app.build_hash)
        except (ImportError, AttributeError):
            pass
        for f in files:
            with open(os.path.join(HERE, f), "rb") as code:
                h.update(hashlib.sha256(code.read().replace(b"\r\n", b"\n")).digest())
        _on["stamps"][key] = h.digest()
    return _on["stamps"][key]


def _feed(h, part):
    """One thing the sum uses, unmistakably: an array by kind, shape and bytes, anything else as text."""
    if isinstance(part, np.ndarray):
        h.update(("array %s %s;" % (part.dtype.str, part.shape)).encode())
        h.update(np.ascontiguousarray(part).tobytes())
    elif isinstance(part, (list, tuple)):
        h.update(b"(%d;" % len(part))
        for p in part:
            _feed(h, p)
    elif isinstance(part, bytes):
        h.update(b"bytes %d;" % len(part) + part)
    else:
        text = json.dumps(part, default=lambda v: v.item())       # (numpy's own numbers and yes/no)
        h.update(("text %d;%s" % (len(text), text)).encode())


def key(files, *parts):
    h = hashlib.sha256(_stamp(files))
    for p in parts:
        _feed(h, p)
    return h.hexdigest()


class Box:
    """The kept sums of one garment: {key: {name: array}}. `with Box("poses", "SunDress") as box: box.get(key, make)`."""

    def __init__(self, kind, label):
        self.path = None
        if _on["folder"]:
            self.path = os.path.join(_on["folder"], kind, "".join(c if c.isalnum() or c in "-_." else "_" for c in label) + ".npz")
        self.old, self.new, self.used, self.file = {}, {}, set(), None

    def __enter__(self):
        if self.path:
            try:
                self.file = np.load(self.path, allow_pickle=False)
                self.old = json.loads(self.file["index"].tobytes().decode())
            except Exception:       # (none yet, or damaged: everything is worked out)
                self.old, self.file = {}, None
        return self

    def _read(self, k):
        """Kept as the rows that aren't all zero; anything odd counts as not kept."""
        out = {}
        for name, (shape, kind, at) in self.old[k]["parts"].items():
            rows, values = self.file[at + "r"], self.file[at + "v"]
            a = np.zeros(shape, dtype=kind)
            a[rows] = values
            out[name] = a
        return out

    def find(self, k):
        """The kept answer, or None."""
        if k in self.new:
            return self.new[k]
        if self.file is None or k not in self.old:
            return None
        try:
            out = self._read(k)
        except Exception:
            del self.old[k]
            return None
        self.used.add(k)
        _on["used"] += 1
        return out

    def put(self, k, answer, made=True):
        """Keeps an answer under this key (made=False: one that is counted already)."""
        _on["made"] += made
        if self.path:
            self.new[k] = {name: np.asarray(a) for name, a in answer.items()}
        return answer

    def get(self, k, make):
        out = self.find(k)
        return self.put(k, make()) if out is None else out

    def __exit__(self, kind, *_):
        try:
            if self.new and kind is None:
                self._write()
            elif self.used:
                os.utime(self.path)     # (shape_store.tidy takes away what nobody has used for long)
        except Exception as e:      # (a full disk: nothing is kept, the clothes are fine)
            print("[mh_export] sums not kept:", e, flush=True)
        finally:
            if self.file is not None:
                self.file.close()
        return False

    def _write(self):
        index, out = {}, {}

        def add(k, age, answer):
            parts = {}
            for name, a in answer.items():
                at = "a%d_" % len(out)
                rows = np.arange(len(a))
                if a.dtype.kind == "f" and a.size:      # (-0.0 isn't 0.0: to the last digit)
                    flat = a.reshape(len(a), -1)
                    rows = np.flatnonzero(((flat != 0) | np.signbit(flat)).any(1))
                out[at + "r"], out[at + "v"] = rows.astype(np.int32), a[rows]
                parts[name] = [list(a.shape), a.dtype.str, at]
            index[k] = {"age": age, "parts": parts}
        for k, answer in self.new.items():
            add(k, 0, answer)
        for k, v in self.old.items():
            age = 0 if k in self.used else v["age"] + 1
            if k not in self.new and age < RUNS_KEPT:
                try:
                    add(k, age, self._read(k))
                except Exception:
                    pass
        os.makedirs(os.path.dirname(self.path), exist_ok=True)
        mine = "%s.%d.tmp.npz" % (self.path, os.getpid())
        np.savez_compressed(mine, index=np.frombuffer(json.dumps(index).encode(), dtype=np.uint8), **out)
        if self.file is not None:       # (Windows doesn't replace an open file)
            self.file.close()
            self.file = None
        os.replace(mine, self.path)
