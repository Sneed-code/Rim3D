"""Subpixel leaf clusters. Each instance inherits its socket and height from the live recipe."""


def canopy_lod(name, seed):
    from random import Random

    rand = Random(seed).random
    v = []
    f = []
    indices = []

    def mass(x, y, z, w, d, h, index):
        n = len(v)
        v.extend([(x, y, z - h), (x, y, z + h)])
        for j in [-1, 1]:
            for i in range(6):
                a = (i + j * 0.22) * pi / 3
                v.append(
                    (
                        x + w * (0.63 + 0.35 * rand()) * cos(a),
                        y + d * (0.75 + 0.27 * rand()) * sin(a),
                        z + h * j * (0.13 + 0.48 * rand()),
                    )
                )
        for i in range(6):
            a = n + 2 + i
            b = n + 2 + (i + 1) % 6
            f.extend([(n, b, a), (a, b, b + 6, a + 6), (n + 1, a + 6, b + 6)])
            indices.extend([0, index, index if rand() < 0.56 else 3])

    if name == "TC_Tree":
        mass(0, 0, 1.65, 0.18, 0.18, 1.65, 4)
        for i in range(10):
            a = i * 2.4
            r = 0.35 + rand() * 0.72
            mass(
                r * cos(a), r * sin(a), 2.65 + 2 * rand(), 1.08, 0.93, 0.97 + 0.5 * rand(), 1 + int(2 * rand())
            )
        for i in range(5):
            mass(i * 0.58 - 1.16, 0.25 * rand(), 0.48, 0.7, 0.87, 0.6 + rand() * 0.43, 1 + int(rand() * 2))
    else:
        for i in range(7):
            x = (i - 3) * 0.265
            y = 0.32 - rand() * 0.35
            length = 6.84 if i == 3 else 1.3 + 5 * rand()
            for j in range(6):
                w = 0.235 * (1 - j * 0.138)
                mass(
                    x + 0.08 * sin(j * 2 + i),
                    y,
                    -(j + 0.5) * length / 6,
                    w,
                    w,
                    length * 0.12,
                    1 + int(rand() * 2),
                )
    me = D.meshes.new(name + " foliage")
    me.from_pydata(v, [], f)
    for m in foliage + [earth]:
        me.materials.append(mats[m])
    me.polygons.foreach_set("material_index", np.array(indices, np.int32))
    me.update()
    return me


foliage = []
for col in ("244521", "3f6823", "7a942c", "92a63a"):
    slot = mat("Leaf cloud", col, 0.57, 0, 0.065 if night else 0.14)
    scan(slot, "leafy_grass", 2, 0.32)
    foliage.append(slot)
