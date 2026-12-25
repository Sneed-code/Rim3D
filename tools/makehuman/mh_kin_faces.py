"""What tells two people of one animal kin apart (docs/design/kin.md, "Faces of their own"): brows, eyes, muzzle, nose, cheeks and jaw as
sliders, one set for every kin.

Each slider is a smooth warp of the space round the finished animal head, found from that head's own landmarks (eyes, nose, corner of the
mouth, chin), not from its points: skin, eyeballs, teeth, tongue and the inside of the mouth all take the same warp, so what lay inside the
lips or under a lid still does, and a new kin has all of them without any work. A shape is made for +1 and used from -1 to +1.

Keep the names in step with KinFaces in game/Source/Rim3D/KinArt.h (morph Kin<Kin>Look<name>). Only numpy: runs in Blender too."""
import numpy as np

# At +1. cm, parts of the size (scale) or degrees; a kin's own share of it after that.
SLIDERS = {
    "EyeSize": 0.16,        # smaller .. larger, lids and all
    "EyeSpacing": 0.42,     # closer .. wider set
    "EyeTilt": 9.0,         # outer corners down .. up
    "Brow": 0.50,           # low .. high
    "BrowRidge": 0.70,      # smooth .. heavy
    "MuzzleLength": 0.30,
    "MuzzleWidth": 0.24,
    "MuzzleDepth": 0.20,    # slim .. deep
    "Bridge": 0.60,         # dished .. arched
    "Nose": 0.28,           # small .. large
    "Cheeks": 1.10,         # hollow .. full
    "Jaw": 0.95,            # narrow .. broad at the hinge
    "Chin": 0.65,           # weak .. strong
    "MouthCorners": 0.45,   # down .. up
}
# Where a head would stop being that animal, or has little to move.
SHARE = {
    # Nearly a person's face, and read as one: a little goes a long way.
    "skink": {"EyeSize": 0.6, "EyeSpacing": 0.7, "EyeTilt": 0.8, "Brow": 0.9, "BrowRidge": 0.8, "MuzzleLength": 0.8, "MuzzleWidth": 0.8,
              "MuzzleDepth": 0.5, "Bridge": 0.9, "Nose": 0.75, "Cheeks": 0.7, "Jaw": 0.85, "Chin": 0.9, "MouthCorners": 0.8},
    # The roof of the snake's eye is thin.
    "snake": {"MuzzleLength": 0.9, "Nose": 0.8, "Chin": 0.8, "Brow": 0.4, "BrowRidge": 0.6},
    "lizard": {"EyeSize": 0.7, "MuzzleLength": 0.8, "Nose": 0.8, "Brow": 0.7, "BrowRidge": 0.7},
    "fox": {"MuzzleLength": 0.8},
}

# How far the eyes look out to the side, degrees from straight ahead: lids, spacing and brow go by it.
LOOK = {"lizard": 60.0, "snake": 60.0}


def ease(a, b, x):
    t = np.clip((np.asarray(x, dtype=np.float64) - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


class Face:
    """The landmarks of one kin's head on one body, in centimetres from between the eyes (the face looks along -y)."""

    def __init__(self, name, kin):
        self.name = name
        self.c = np.asarray(kin["c"], dtype=np.float64)
        skin = np.asarray(kin["body"], dtype=np.float64).copy()
        skin[kin["KinHead_i"]] += kin["KinHead_d"]
        q = self.to(skin)[np.asarray(kin["KinHead_i"], dtype=int)]
        eyes = self.to(np.asarray(kin["eyes"], dtype=np.float64) + kin["eyes_d"])
        eyes = eyes[eyes[:, 0] > 0]
        low, high = eyes.min(0), eyes.max(0)
        self.eye = (low + high) / 2
        self.ball = float(high[2] - low[2]) / 2
        turn = np.radians(LOOK.get(name, 20.0))
        self.look = np.array([np.sin(turn), -np.cos(turn), 0.0])
        self.away = np.array([-self.look[1], self.look[0], 0.0])        # level along the face, from the nose to the ear
        corner = np.asarray(kin["corner"], dtype=np.float64)
        self.corner = np.abs(corner) * [1, 0, 0] + corner * [0, 1, 1]
        self.nose = np.array([0.0, float(kin["ny"]), float(kin["nz"])])
        teeth, lower = self.to(np.asarray(kin["teeth"], dtype=np.float64)), np.asarray(kin["teeth_low"], dtype=bool)
        front = teeth[:, 1] < teeth[:, 1].min() + 0.9
        middle = front & (np.abs(teeth[:, 0]) < 0.7)
        up, down = teeth[middle & ~lower, 2], teeth[middle & lower, 2]
        self.lip = float((up.min() + down.max()) / 2) if len(up) and len(down) else self.corner[2]
        line = q[np.abs(q[:, 0]) < 0.45]            # the middle of the face from the side
        brow = line[np.abs(line[:, 2] - (self.eye[2] + 1.6)) < 0.8]
        self.stop = brow[brow[:, 1].argmin()] * [0, 1, 1]
        way = self.nose - self.stop
        long = np.linalg.norm(way)
        way = way / long
        out = np.array([0.0, way[2], -way[1]])      # up and forward from the bridge
        t = (line - self.stop) @ way / long
        some = line[(t > 0.35) & (t < 0.65)]
        self.bridge = some[(some @ out).argmax()] * [0, 1, 1]
        self.out, self.along, self.long = out, way, long
        chin = line[(line[:, 2] < self.lip - 0.7) & (line[:, 2] > self.lip - 4.5)]
        self.chin = chin[(chin @ np.array([0, -0.75, -0.65])).argmax()] * [0, 1, 1]

        def side(y, z, near=1.3):
            some_ = q[(np.abs(q[:, 1] - y) < near) & (np.abs(q[:, 2] - z) < near)]
            return np.array([np.abs(some_[:, 0]).max(), y, z])
        self.cheek = side(max(self.corner[1], self.eye[1] - 2.0) + 3.0, 0.45 * self.eye[2] + 0.55 * self.corner[2])
        self.hinge = side(max(self.corner[1], self.eye[1] - 2.5) + 5.5, self.corner[2] - 0.2)
        self.root = self.eye[1] - 1.05 * self.ball      # the muzzle starts here, clear of the eyeball

    def to(self, metres):
        return (np.asarray(metres, dtype=np.float64) - self.c) * 100.0

    def move(self, slider, metres):
        """How far points (metres, on the kin's own head) go at +1. Metres."""
        p = self.to(metres)
        x, y, z = p.T
        side = np.where(x < 0, -1.0, 1.0)
        a = np.abs(x)
        h = np.c_[a, y, z]
        much = SLIDERS[slider] * SHARE.get(self.name, {}).get(slider, 1.0)
        middle = ease(0.0, 1.0, a)      # nothing moves sideways on the middle line
        from_eye = h - self.eye
        far = np.linalg.norm(from_eye * [1.0, 0.8, 1.0], axis=1) / self.ball
        lids = 1.0 - ease(1.40, 2.25, far)      # 1 over eyeball and lids: those move as one piece
        d = np.zeros_like(p)

        def round_(at, wide):
            return np.exp(-(((h - at) / np.asarray(wide, dtype=np.float64)) ** 2).sum(1))

        reach = min(3.6, 0.75 * (self.root - self.nose[1]))     # comes in over most of the muzzle: a short ramp shows as a crease beside the nose
        muzzle = ease(self.root, self.root - reach, y) * (1.0 - ease(self.eye[2] - 0.8, self.eye[2] + 1.6, z)) * ease(self.lip - 6.0, self.lip - 4.0, z)
        if slider == "EyeSize":
            d = from_eye * (much * lids)[:, None]
            d[:, 0] *= middle
        elif slider == "EyeSpacing":
            d = self.away * (much * lids)[:, None]
            d[:, 0] *= middle
        elif slider == "EyeTilt":
            t = np.radians(much) * lids
            d = self.away * (-from_eye[:, 2] * t)[:, None]
            d[:, 0] *= middle
            d[:, 2] = (from_eye @ self.away) * t
        elif slider in ("Brow", "BrowRidge"):
            level, out = from_eye @ self.away, from_eye @ self.look - 0.6 * self.ball
            band = np.exp(-((level + 0.15) / 2.3) ** 4 - ((from_eye[:, 2] - 1.30 * self.ball) / (0.62 * self.ball)) ** 2) * ease(-5.0, -1.8, out)
            band *= ease(0.98, 1.30, far)
            if slider == "Brow":
                d[:, 2] = much * band
                d -= self.look * (0.15 * much * band)[:, None]
            else:
                d = (self.look + 0.25 * self.away) * (much * band)[:, None]
                d[:, 0] *= middle
                d[:, 2] = -0.30 * much * band
        elif slider == "MuzzleLength":
            d[:, 1] = much * (y - self.root) * muzzle
        elif slider == "MuzzleWidth":
            d[:, 0] = much * a * muzzle
        elif slider == "MuzzleDepth":
            tall = self.nose[2] - self.lip          # the bridge goes up with the nose, not further: it has to meet the brow
            d[:, 2] = much * 1.6 * tall * np.tanh((z - self.lip) / (1.6 * tall)) * muzzle
        elif slider == "Bridge":
            t = (h - self.bridge) @ self.along
            up = (h - self.bridge) @ self.out
            g = np.exp(-(t / (0.36 * self.long)) ** 2 - (a / 1.25) ** 2) * ease(-1.6, -0.2, up)
            g *= ease(1.05, 1.5, far)
            d += self.out * (much * g)[:, None]
        elif slider == "Nose":
            at = self.nose + [0, 0.7, 0]
            d = (h - at) * (much * (1.0 - ease(1.0, 2.5, np.linalg.norm(h - at, axis=1))))[:, None]
            d[:, 2] *= ease(self.lip, self.lip + 0.8, z)
        elif slider == "Cheeks":
            g = much * round_(self.cheek, (3.4, 2.4, 1.9)) * ease(1.0, 1.5, far)
            d[:, 0], d[:, 1] = g * middle, -0.35 * g
        elif slider == "Jaw":
            d[:, 0] = much * round_(self.hinge, (3.6, 2.8, 2.0)) * middle
        elif slider == "Chin":
            g = much * round_(self.chin, (1.5, 1.7, 1.5)) * (1.0 - ease(self.lip - 1.1, self.lip - 0.25, z))
            d[:, 1], d[:, 2] = -0.7 * g, -0.8 * g
        elif slider == "MouthCorners":
            d[:, 2] = much * round_(self.corner, (1.2, 1.5, 1.4))
        else:
            raise KeyError(slider)
        d[:, 0] *= side
        return d / 100.0


def names(kin):
    """The morphs of one kin, slider by slider."""
    return {s: "Kin" + kin.capitalize() + "Look" + s for s in SLIDERS}
