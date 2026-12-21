"""Reads a MetaHuman DNA file (format 2.1, or 2.5 as the engine ships them; Epic's MetaHuman-DNA-Calibration repo, data/dna_files/*.dna) and evaluates its
face rig (RigLogic) for a set of raw controls, without Maya or Unreal. Used by mh_faceshapes.py.

The file is Epic's "terse" binary archive: big endian, every array prefixed by a uint32 count. Only the parts the face
shape transfer needs are kept; the rest is skipped by reading it.

Rig evaluation (what RigLogic does, LOD 0):
  raw controls -> conditional table (clamp/slope/cut) gives the "outputs" of controls, PSD rows multiply control
  outputs together (corrective expressions); joints: each joint group is a dense block mapping inputs (controls+PSDs) to
  joint attribute deltas (tx ty tz rx ry rz sx sy sz per joint, rotations in degrees); blend shapes: input i drives
  channel j one to one; animated maps (wrinkle masks): a conditional table on the inputs.
Meshes are skinned by linear blend skinning over the joint hierarchy (Maya convention: rotation XYZ order, translation
in the parent's space, neutral joint rotations as Euler XYZ in degrees).
"""
import struct
import numpy as np


class _R:
    def __init__(self, data):
        self.d = data
        self.p = 0

    def u16(self):
        v = struct.unpack_from(">H", self.d, self.p)[0]
        self.p += 2
        return v

    def u32(self):
        v = struct.unpack_from(">I", self.d, self.p)[0]
        self.p += 4
        return v

    def arr(self, dt):
        n = self.u32()
        size = np.dtype(dt).itemsize
        a = np.frombuffer(self.d, dtype=dt, count=n, offset=self.p).astype(dt[1:] if dt[0] == ">" else dt)
        self.p += n * size
        return a

    def u16s(self):
        return self.arr(">u2")

    def u32s(self):
        return self.arr(">u4")

    def f32s(self):
        return self.arr(">f4")

    def s(self):
        n = self.u32()
        v = self.d[self.p:self.p + n].decode("utf-8", "replace")
        self.p += n
        return v

    def strs(self):
        return [self.s() for _ in range(self.u32())]

    def vec3(self):
        return np.stack([self.f32s(), self.f32s(), self.f32s()], axis=1)

    def lodmap(self):
        lods = self.u16s()
        idx = [self.u16s() for _ in range(self.u32())]
        return lods, idx

    def cond(self):
        return dict(inp=self.u16s(), out=self.u16s(), frm=self.f32s(), to=self.f32s(), slope=self.f32s(), cut=self.f32s())


class Dna:
    def __init__(self, path, meshes=None):
        """meshes: names (or name prefixes) of meshes whose geometry to keep; None keeps all."""
        with open(path, "rb") as f:
            r = _R(f.read())
        assert r.d[:3] == b"DNA", "not a DNA file"
        r.p = 3
        gen, ver = r.u16(), r.u16()
        if (gen, ver) == (2, 5):
            # The engine's own files (e.g. the MetaHuman Creator's body types): a table of tagged sections (tag, version,
            # offset, size) with the same descriptor, definition, behavior and geometry as 2.1 among them, and newer
            # rig parts (RBF, twist and swing, ...) this reader leaves out.
            sections = {}
            for _ in range(r.u32()):
                tag = bytes(r.d[r.p:r.p + 4])
                r.p += 4
                r.u32()
                off, size = r.u32(), r.u32()
                sections[tag] = (off, size)
            parts = [r.d[sections[t][0]:sections[t][0] + sections[t][1]] for t in (b"desc", b"defn", b"bhvr", b"geom")]
            r = _R(b"".join(parts) + b"AND")
            r.p = 0
        else:
            assert (gen, ver) == (2, 1), f"DNA format {gen}.{ver}, expected 2.1 or 2.5"
            for _ in range(8):
                r.u32()
        # descriptor
        self.name = r.s()
        r.u16(), r.u16(), r.u16()
        for _ in range(r.u32()):
            r.s(), r.s()
        self.translation_unit, self.rotation_unit = r.u16(), r.u16()
        r.u16(), r.u16(), r.u16()
        self.lod_count, _maxlod = r.u16(), r.u16()
        r.s(), r.s()
        # definition
        self.lod_joints = r.lodmap()
        self.lod_bs = r.lodmap()
        self.lod_am = r.lodmap()
        self.lod_mesh = r.lodmap()
        self.gui_names = r.strs()
        self.raw_names = r.strs()
        self.joint_names = r.strs()
        self.bs_names = r.strs()
        self.am_names = r.strs()
        self.mesh_names = r.strs()
        self.mesh_bs_from = r.u16s()
        self.mesh_bs_to = r.u16s()
        self.parent = r.u16s()
        self.neutral_t = r.vec3()
        self.neutral_r = r.vec3()
        # behavior: controls
        self.psd_count = r.u16()
        self.gui_to_raw = r.cond()
        self.psd_rows = r.u16s()
        self.psd_cols = r.u16s()
        self.psd_vals = r.f32s()
        # joints
        self.joint_rows, self.joint_cols = r.u16(), r.u16()
        self.joint_groups = []
        for _ in range(r.u32()):
            lods = r.u16s()
            inp = r.u16s()
            out = r.u16s()
            vals = r.f32s()
            jidx = r.u16s()
            self.joint_groups.append(dict(lods=lods, inp=inp, out=out, vals=vals, joints=jidx))
        # blend shape channels
        self.bs_lods = r.u16s()
        self.bs_in = r.u16s()
        self.bs_out = r.u16s()
        # animated maps
        self.am_lods = r.u16s()
        self.am_cond = r.cond()
        # geometry
        self.meshes = {}
        for mi in range(r.u32()):
            r.u32()  # offset
            name = self.mesh_names[mi]
            keep = meshes is None or any(name.startswith(k) for k in meshes)
            pos = r.vec3()
            us, vs = r.f32s(), r.f32s()  # texture coordinates
            r.vec3()  # normals
            lay_pos = r.u32s()
            lay_uv = r.u32s()
            r.u32s()
            faces = [r.u32s() for _ in range(r.u32())]
            r.u16()  # max influences
            n = r.u32()
            skin = []
            for _ in range(n):
                w = r.f32s()
                j = r.u16s()
                skin.append((w, j))
            bst = []
            for _ in range(r.u32()):
                dl = r.vec3()
                vi = r.u32s()
                ch = r.u16()
                if keep:
                    bst.append((ch, vi, dl))
            if keep:
                tris, tris_uv = [], []
                for fc in faces:
                    pv, tv = lay_pos[fc], lay_uv[fc]
                    for k in range(1, len(pv) - 1):
                        tris.append((pv[0], pv[k], pv[k + 1]))
                        tris_uv.append((tv[0], tv[k], tv[k + 1]))
                # uv: every texture coordinate; tris_uv: each triangle's corners in it (a point can have several).
                # polys: the faces as they are (quads mostly), each a run of polys_index starting at polys_start.
                polys_start = np.cumsum([0] + [len(fc) for fc in faces])[:-1]
                polys_index = np.concatenate([lay_pos[fc] for fc in faces]) if faces else np.zeros(0, np.int64)
                self.meshes[name] = dict(pos=pos, tris=np.array(tris, dtype=np.int64), skin=skin, bst=bst,
                                         uv=np.stack([us, vs], axis=1), tris_uv=np.array(tris_uv, dtype=np.int64),
                                         polys_start=np.asarray(polys_start, np.int64), polys_index=np.asarray(polys_index, np.int64))
        assert r.d[r.p:r.p + 3] == b"AND", "DNA parse lost its place"
        self._w0inv = None
        self._skin = {}

    # --- rig evaluation ---------------------------------------------------------------------------------------------
    def raw_index(self):
        return {n: i for i, n in enumerate(self.raw_names)}

    def inputs(self, raw):
        """raw: array (raw control count) -> input vector (raw controls then PSDs), as RigLogic's controls stage."""
        nraw = len(self.raw_names)
        x = np.zeros(nraw + self.psd_count)
        x[:nraw] = np.clip(raw, 0.0, 1.0)
        psd = np.ones(self.psd_count)
        touched = np.zeros(self.psd_count, dtype=bool)
        for row, col, v in zip(self.psd_rows, self.psd_cols, self.psd_vals):
            k = row - nraw
            psd[k] *= x[col] * v
            touched[k] = True
        psd[~touched] = 0.0
        x[nraw:] = np.clip(psd, 0.0, 1.0)
        return x

    def joint_deltas(self, x):
        """Joint attribute deltas (joint count x 9: t, r degrees, s) at LOD 0."""
        out = np.zeros(self.joint_rows)
        for g in self.joint_groups:
            nrow = int(g["lods"][0]) if len(g["lods"]) else len(g["out"])
            ncol = len(g["inp"])
            if nrow == 0 or ncol == 0:
                continue
            M = g["vals"].reshape(len(g["out"]), ncol)[:nrow]
            out[g["out"][:nrow]] += M @ x[g["inp"]]
        return out.reshape(-1, 9)

    def blend_weights(self, x):
        w = np.zeros(len(self.bs_names))
        n = int(self.bs_lods[0]) if len(self.bs_lods) else len(self.bs_in)
        w[self.bs_out[:n]] = x[self.bs_in[:n]]
        return w

    def anim_maps(self, x):
        c = self.am_cond
        out = np.zeros(len(self.am_names))
        n = int(self.am_lods[0]) if len(self.am_lods) else len(c["inp"])
        for i in range(n):
            v = x[c["inp"][i]]
            if c["frm"][i] <= v <= c["to"][i]:
                out[c["out"][i]] += c["slope"][i] * v + c["cut"][i]
        return np.clip(out, 0.0, 1.0)

    def world(self, deltas=None):
        """World 4x4 matrices of every joint (neutral, or with attribute deltas)."""
        nj = len(self.joint_names)
        t = self.neutral_t.copy()
        rdeg = self.neutral_r.copy()
        s = np.ones((nj, 3))
        if deltas is not None:
            t += deltas[:, 0:3]
            rdeg += deltas[:, 3:6]
            s += deltas[:, 6:9]
        W = np.zeros((nj, 4, 4))
        for j in range(nj):
            L = np.eye(4)
            L[:3, :3] = _euler_xyz(np.radians(rdeg[j])) * s[j][None, :]
            L[:3, 3] = t[j]
            p = self.parent[j]
            W[j] = L if p == j else W[p] @ L
        return W

    def pose_mesh_fast(self, name, raw):
        """pose_mesh, vectorised over the vertices (the same result, many times quicker on a 24k-point head)."""
        m = self.meshes[name]
        if "_skin_flat" not in m:
            vs, js, ws = [], [], []
            for v, (w, j) in enumerate(m["skin"]):
                vs.append(np.full(len(j), v))
                js.append(np.asarray(j, np.int64))
                ws.append(np.asarray(w, np.float64))
            m["_skin_flat"] = (np.concatenate(vs), np.concatenate(js), np.concatenate(ws))
        x = self.inputs(raw)
        pos = m["pos"].astype(np.float64).copy()
        bw = self.blend_weights(x)
        for ch, vi, dl in m["bst"]:
            w = bw[ch]
            if w != 0.0:
                pos[vi] += w * dl
        W0 = self.world()
        W1 = self.world(self.joint_deltas(x))
        S = np.einsum("jab,jbc->jac", W1, np.linalg.inv(W0))
        v, j, w = m["_skin_flat"]
        moved = np.einsum("nab,nb->na", S[j][:, :3, :3], pos[v]) + S[j][:, :3, 3]
        out = np.zeros_like(pos)
        np.add.at(out, v, moved * w[:, None])
        total = np.zeros(len(pos))
        np.add.at(total, v, w)
        unskinned = total < 1e-9
        out[unskinned] = pos[unskinned]
        return out

    def pose_mesh(self, name, raw):
        """Positions of a mesh posed by raw controls (array over raw_names)."""
        return self.pose_mesh_x(name, self.inputs(raw))

    def pose_mesh_x(self, name, x):
        """Positions of a mesh posed by RigLogic's input vector x (raw controls then PSDs, as inputs() gives it). Every
        output (joint moves, blend shape weights) is linear in x, so one input alone at 1 gives that input's own share
        of the face: a raw control's, or a corrective expression's (PSD) on top of the controls that make it."""
        m = self.meshes[name]
        pos = m["pos"].copy()
        bw = self.blend_weights(x)
        for ch, vi, dl in m["bst"]:
            w = bw[ch]
            if w != 0.0:
                pos[vi] += w * dl
        if self._w0inv is None:
            self._w0inv = np.linalg.inv(self.world())
        W1 = self.world(self.joint_deltas(x))
        S = np.einsum("jab,jbc->jac", W1, self._w0inv)
        J, Wt = self._skin_arrays(name)
        M = np.einsum("vk,vkab->vab", Wt, S[J])
        h = np.concatenate([pos, np.ones((len(pos), 1))], axis=1)
        out = np.einsum("vab,vb->va", M, h)[:, :3]
        free = Wt.sum(1) == 0.0
        out[free] = pos[free]
        return out

    def _skin_arrays(self, name):
        """Skin weights padded to the most influences: joint index and weight per vertex (V x K)."""
        if name not in self._skin:
            skin = self.meshes[name]["skin"]
            k = max(1, max(len(j) for _w, j in skin))
            J = np.zeros((len(skin), k), dtype=np.int64)
            Wt = np.zeros((len(skin), k))
            for v, (w, j) in enumerate(skin):
                J[v, :len(j)] = j
                Wt[v, :len(w)] = w
            self._skin[name] = (J, Wt)
        return self._skin[name]


def _euler_xyz(r):
    """Maya rotate order xyz: R = Rz @ Ry @ Rx applied to column vectors (x first)."""
    cx, cy, cz = np.cos(r)
    sx, sy, sz = np.sin(r)
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return Rz @ Ry @ Rx
