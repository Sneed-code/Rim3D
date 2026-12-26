"""Natural draft cell on a 22 m service pad. Metres, positive Z. Write a standalone Y-up GLB."""

from math import *
from pathlib import Path
import numpy as np
import json, struct
from PIL import Image

name = "TC_Cooling"
J = dict(
    asset=dict(version="2.0", generator="Thalassa natural draft cell"),
    scene=0,
    scenes=[dict(nodes=[0])],
    nodes=[dict(name=name, mesh=0)],
    meshes=[dict(name=name, primitives=[])],
    images=[],
    textures=[],
    materials=[],
    accessors=[],
    bufferViews=[],
)
buf = bytearray()


def view(data):
    i = len(J["bufferViews"])
    J["bufferViews"].append(dict(buffer=0, byteOffset=len(buf), byteLength=len(data)))
    buf.extend(data)
    buf.extend(bytes(-len(buf) % 4))
    return i


def accessor(a, dims):
    a = np.ascontiguousarray(a, dtype="<f4" if dims > 1 else "<u4")
    spec = dict(
        bufferView=view(a.tobytes()),
        count=len(a),
        componentType=5126 if dims > 1 else 5125,
        type="VEC" + str(dims) if dims > 1 else "SCALAR",
    )
    if dims == 3:
        spec.update(min=a.min(0).tolist(), max=a.max(0).tolist())
    J["accessors"].append(spec)
    return len(J["accessors"]) - 1


def image(title, data, mime):
    i = len(J["images"])
    J["images"].append(dict(name=title, mimeType=mime, bufferView=view(data)))
    J["textures"].append(dict(source=i))
    return dict(index=i)


for label, source in [("Lift", "concrete_wall_005"), ("Steel", "green_metal_rust")]:

    def tex(key):
        path = Path("/work/scans/polyhaven", source, source + "_" + key + "_2k.jpg")
        return image("T_Cooling_" + label + "_" + key, path.read_bytes(), "image/jpeg")

    bc = tex("diff")
    arm = tex("arm")
    norm = tex("nor_gl")
    J["materials"].append(
        dict(
            name="Cooling_" + label,
            pbrMetallicRoughness=dict(baseColorTexture=bc, metallicRoughnessTexture=arm),
            occlusionTexture=arm,
            normalTexture=dict(**norm, scale=0.54),
            extras=dict(exposure="COLOR_1.b", wet="T_Cooling_WetMask.png"),
        )
    )
# Exposure is stored at corners so the same scan wraps both faces of the shell.
# Tiled wet film stores fine capillary variation. The exposure stream blocks
# the complete inner face, hidden bearings and the underside of the sill.
disp = np.asarray(
    Image.open("/work/scans/polyhaven/concrete_wall_005/concrete_wall_005_disp_2k.jpg").convert("L")
)
Image.fromarray((255 - disp // 5).astype(np.uint8)).save("textures/T_Cooling_WetMask.png")
V = [[], []]
F = [[], []]
parts = []


def surface(title, rings, mat=0, n=160, origin=(0, 0, 0), axis=(0, 0, 1), repeat=None):
    # (radius, height, tint, rain) profile in counter-clockwise section order
    axis = np.array(axis, float)
    axis /= np.linalg.norm(axis)
    e = np.cross([0, 1, 0] if abs(axis[1]) < 0.92 else [0, 0, 1], axis)
    e /= np.linalg.norm(e)
    g = np.cross(axis, e)
    first = len(F[mat])
    ts = np.arange(n + 1) * tau / n
    R = np.cos(ts)[:, None] * e + np.sin(ts)[:, None] * g
    v = 0
    for (r, z, c, wet), (r1, z1, c1, w1) in zip(rings, rings[1:]):
        ds = hypot(r1 - r, z1 - z)
        N = (R * (z1 - z) - axis * (r1 - r)) / ds
        start = len(V[mat])
        shift = (
            (floor((z + z1 - 8) / 2.8) * 0.381966) % 1
            if title == "Slipformed shell"
            else (len(parts) * 0.381966) % 1
        )
        for rad, h, col, w in [(r, z, c, wet), (r1, z1, c1, w1)]:
            P = origin + rad * R + axis * h
            if title == "Raker":
                # Cut the diagonal tube on the horizontal shoe plane. The fillet
                # remains concentric and the contact face is horizontal.
                if h < 0.08:
                    P += ((1.259 - P[:, 2] + h * axis[2]) / axis[2])[:, None] * axis
                    if z == z1:
                        N = np.tile([0.0, 0.0, -1.0], (n + 1, 1))
            tint = np.ones(n + 1) * col
            if n > 50:
                runoff = (0.5 + 0.5 * np.sin(ts * 31 + np.sin(ts * 13) * 2)) ** 9
                tint *= (
                    0.925
                    + 0.04 * np.sin(ts * 17 + h * 0.085)
                    + 0.035 * np.sin(ts * 61)
                    - 0.22 * runoff * exp(-abs(h - 32) / 6)
                    - 0.13 * runoff * exp(-abs(h - 4) / 4)
                )
            uv = np.stack(
                (shift + ts / tau * (repeat or ceil(pi * max(rad, 0.08))), np.full(n + 1, v / 1.96)), axis=1
            )
            V[mat].extend(np.column_stack((P, N, uv, np.clip(tint, 0, 1), np.full(n + 1, w))))
            if h == z and rad == r:
                v += ds
        for i in range(n):
            a = start + i
            b = a + n + 1
            F[mat].extend(((a, a + 1, b + 1), (a, b + 1, b)))
    parts.append(dict(name=title, primitive=mat, first=first, count=len(F[mat]) - first))


def hoop(title, r, z, width, h, b, metal=0, c=0.92):
    # rolled edges on the upper and lower bearing surfaces
    a = r - width
    path = [
        (r - b, z),
        (r, z + b),
        (r, z + h - b),
        (r - b, z + h),
        (a + b, z + h),
        (a, z + h - b),
        (a, z + b),
        (a + b, z),
        (r - b, z),
    ]
    surface(
        title,
        [(u, v, c if i < 5 else c * 0.51, float(0 < i < 5)) for i, (u, v) in enumerate(path)],
        metal,
        repeat=ceil(pi * r),
    )


def rod(title, p, q, r, metal=1, n=12):
    axis = np.subtract(q, p)
    h = np.linalg.norm(axis)
    b = min(0.018, r * 0.16)
    section = [
        (0, 0, 0.37, 0),
        (r - b, 0, 0.51, 0),
        (r, b, 0.76, 1),
        (r, h - b, 1, 1),
        (r - b, h, 1, 1),
        (0, h, 0.87, 1),
    ]
    surface(title, section, metal, n, p, axis, 1)


def pt(i, r, z):
    return (r * cos(tau * i / 32), r * sin(tau * i / 32), z)


def shell(z):
    return 5.76 * sqrt(1 + ((z - 24) / 15.6) ** 2)


profile = []
for j in range(20):
    z = 4 + j * 1.4
    for u, offset, t in [
        (0, -0.013, 0.56),
        (0.032, 0, 0.84),
        (0.69, 0, 0.96),
        (1.33, 0, 0.92),
        (1.372, -0.002, 0.83),
    ]:
        h = z + u
        profile.append((shell(h) + offset, h, t * (1 - 0.35 * exp(-(h - 4) / 2)), 1))
profile.append((shell(32) - 0.013, 32, 0.69, 1))
for j in range(40, -1, -1):
    h = 4 + j * 0.7
    profile.append((shell(h) - 0.23, h, 0.48, 0))
surface("Slipformed shell", profile + [profile[0]], n=256, repeat=32)
hoop("Basin wall", 10.79, 0, 0.51, 1.21, 0.042, 0, 0.61)
hoop("Water seal", 10.34, 0.35, 10.32, 0.25, 0.021, 1, 0.28)
hoop("Sill beam", 9.58, 3.58, 0.84, 0.51, 0.049)
hoop("Top beam", 6.72, 31.86, 0.67, 0.47, 0.032)
hoop("Drip edge", 6.78, 32.27, 0.78, 0.11, 0.022, 1)
hoop("Walkway", 7.17, 31.55, 1.04, 0.17, 0.026, 1)
for j in range(2):
    hoop("Guard", 7.09, 32.23 + 0.54 * j, 0.059, 0.061, 0.012, 1)
for i in range(32):
    for s in [-1, 1]:
        rod("Raker", pt(i + s * 0.098, 10.49, 1.245), pt(i + s * 0.395, 9.18, 3.76), 0.146, 0, 32)
    rod("Stanchion", pt(i, 7.06, 31.71), pt(i, 7.06, 32.82), 0.043)
    rod("Knee", pt(i, 6.23, 30.89), pt(i, 7.0, 31.58), 0.059)
    rod("Inlet tie", pt(i, 10.34, 1.21), pt(i, 10.28, 1.57), 0.12)
    for j in range(4):
        rod("Screen", pt(i + j * 0.25, 10.27, 1.1), pt(i + j * 0.25, 8.88, 3.62), 0.024)
for j in range(6):
    h = 1.52 + j * 0.335
    r = 10.33 - 0.55 * (h - 1.1)
    hoop("Intake slat", r, h, 0.16, 0.088, 0.009, 1, 0.74)
for i in range(32):
    for title, r, z, w in [("Foot", 10.48, 1.21, 0.423), ("Post", 7.06, 31.72, 0.105)]:
        if title == "Foot":
            for side in (-1, 1):
                a = i + side * 0.098
                rod(title + " flange", pt(a, r, z), pt(a, r, z + 0.049), 0.195, 1, 24)
                for sign in (-1, 1):
                    at = pt(a, r + sign * 0.159, z + 0.048)
                    rod(title + " anchor", at, (*at[:2], z + 0.085), 0.021, 1, 6)
            continue
        rod(title + " flange", pt(i, r, z), pt(i, r, z + 0.049), w, 1, 24)
        for j in range(4):
            a = tau * (i / 32 + j / 4 + 0.125)
            x, y, _ = pt(i, r, z)
            x += 0.76 * w * cos(a)
            y += 0.76 * w * sin(a)
            rod(title + " anchor", (x, y, z + 0.048), (x, y, z + 0.081), 0.019, 1, 6)
    # Radial plates and paired studs under each knee.
    rod("Pad", pt(i, 6.20, 30.9), pt(i, 6.35, 30.9), 0.19, 1, 24)
    for sign in (-1, 1):
        rod("Stud", pt(i, 6.33, 30.9 + sign * 0.12), pt(i, 6.39, 30.9 + sign * 0.12), 0.028, 1, 6)

tris = 0
bounds = []
for k in range(2):
    a = np.array(V[k])
    f = np.array(F[k])
    p = a[:, :3]
    mask = np.linalg.norm(np.cross(p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]]), axis=1) > 1e-10
    ix = np.cumsum(np.r_[0, mask])
    for part in parts:
        if part["primitive"] == k:
            l = part["first"]
            part.update(first=int(ix[l]), count=int(ix[l + part["count"]] - ix[l]))
    f = f[mask]
    tris += len(f)
    bounds.extend([p.min(0), p.max(0)])

    def yup(x):
        return x[:, [0, 2, 1]] * [1, 1, -1]

    tint = np.repeat(a[:, 8:9], 3, axis=1)
    tint[:, 0] *= 0.91
    tint[:, 2] *= 1.03
    tint = np.minimum(1, tint)
    attrs = dict(
        POSITION=accessor(yup(p), 3),
        NORMAL=accessor(yup(a[:, 3:6]), 3),
        TEXCOORD_0=accessor(a[:, 6:8], 2),
        COLOR_0=accessor(tint, 3),
        COLOR_1=accessor(np.column_stack((np.zeros((len(a), 2)), a[:, 9])), 3),
    )
    J["meshes"][0]["primitives"].append(dict(attributes=attrs, indices=accessor(f.ravel(), 1), material=k))
wm = image("T_Cooling_WetMask", Path("textures/T_Cooling_WetMask.png").read_bytes(), "image/png")
for m in J["materials"]:
    m["extras"]["wet"] = wm["index"]
J["buffers"] = [dict(byteLength=len(buf))]
js = json.dumps(J, separators=(",", ":")).encode()
js += b" " * (-len(js) % 4)
Path("pieces/TC_Cooling.glb").write_bytes(
    struct.pack("<4sIIII", b"glTF", 2, 28 + len(js) + len(buf), len(js), 0x4E4F534A)
    + js
    + struct.pack("<II", len(buf), 0x004E4942)
    + buf
)
Path("pieces.json").write_text(
    json.dumps(
        [
            dict(
                name=name,
                size=[21.58, 21.58, 32.831],
                bounds=[np.min(bounds, 0).tolist(), np.max(bounds, 0).tolist()],
                tris=tris,
                parts=parts,
                sockets=[dict(name="Mist", at=[0, 0, 32.38], axis=[0, 0, 1], radius=5.9)],
                wet="textures/T_Cooling_WetMask.png × COLOR_1.b",
                pivot=[0, 0, 0],
            )
        ],
        indent=2,
    )
    + "\n"
)
print(name, tris, len(parts))
