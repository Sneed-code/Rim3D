"""Floor plan pictures of the preset layouts (layout.py --png): one PNG per building, all levels side by side."""
import os

from PIL import Image, ImageDraw, ImageFont

from kit import KIT

CELL = 26
COL = {
    "wall": (70, 72, 70), "glass": (120, 170, 200), "mesh": (150, 175, 150), "rail": (110, 140, 100),
    "door": (190, 120, 50), "fence": (140, 150, 120),
    "FT_F_Concrete": (205, 203, 196), "FT_F_Tile": (235, 238, 240), "FT_F_Epoxy": (196, 206, 214),
    "FT_F_Timber": (196, 160, 115), "FT_F_Barn": (180, 172, 150), "FT_F_Straw": (220, 200, 120),
    "FT_F_Stage": (120, 85, 60), "FT_F_Deck": (170, 130, 90), "FT_F_Dock": (185, 185, 180),
    "FT_F_Yard": (160, 160, 150), "FT_F_BeaconPad": (230, 200, 60),
    "FT_U_Floor": (200, 175, 135), "FT_U_Gallery": (150, 155, 160), "ground": (120, 150, 90),
    "access": (240, 210, 60), "prop": (110, 140, 175), "storage": (90, 170, 120), "auto": (250, 240, 170),
}
WALL_KIND = {"FT_H_WindowBase": "glass", "FT_H_Window": "glass", "FT_H_WindowFin": "glass", "FT_H_InnerGlass": "glass", "FT_A_TopLight": "glass", "FT_A_PartitionGlass": "glass",
             "FT_W_Glass": "glass", "FT_W_GlassInner": "glass", "FT_W_Mesh": "mesh", "FT_W_Cage": "mesh",
             "FT_W_Rail": "rail", "FT_W_Lattice": "rail", "FT_W_CabinWall": "rail"}


def font(size):
    for f in ("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(f, size)
        except OSError:
            pass
    return ImageFont.load_default()


def draw(doc):
    W, D = doc["cellsX"], doc["cellsY"]
    levels = sorted(int(k) for k in doc["rows"])
    pad, head = 14, 46
    pw, ph = W * CELL + 2 * pad, D * CELL + 2 * pad + head
    img = Image.new("RGB", (pw * len(levels), ph + 150), (250, 250, 247))
    d = ImageDraw.Draw(img)
    f9, f11, f15 = font(9), font(11), font(15)
    for n, lv in enumerate(levels):
        ox, oy = n * pw + pad, pad + head
        d.text((ox, pad), f"{doc['name']}  level {lv}" + (("  (ground)" if doc.get("own") else "  (ground, plinth +0.5 m)") if lv == 0 else f"  (+{3 * lv} m)"),
               fill=(20, 20, 20), font=f15)

        def box(i, j, sx=1, sy=1, fill=(0, 0, 0), outline=None, inset=0):
            x0, y0 = ox + i * CELL + inset, oy + (D - j - sy) * CELL + inset
            d.rectangle([x0, y0, x0 + sx * CELL - 1 - 2 * inset, y0 + sy * CELL - 1 - 2 * inset], fill=fill,
                        outline=outline)
        for i in range(W):
            for j in range(D):
                box(i, j, fill=COL["ground"] if lv == 0 else (235, 235, 235))
        if lv == 0:
            for t in doc["terrain"]:
                box(t["i"], t["j"], fill=COL.get(t["floor"], (205, 203, 196)))
        for e in doc["instances"]:
            if e["level"] != lv:
                continue
            k = e["kind"]
            sx, sy = e["size"]
            if e["face"] in ("E", "W"):
                sx, sy = sy, sx
            if k == "upper" and e["piece"] in COL:
                box(e["i"], e["j"], fill=COL[e["piece"]])
            elif k == "upper":
                box(e["i"], e["j"], fill=(225, 228, 230))
        for e in doc["instances"]:
            if e["level"] != lv or e["kind"] == "upper":
                continue
            k = e["kind"]
            sx, sy = e["size"]
            if e["face"] in ("E", "W"):
                sx, sy = sy, sx
            if k in ("wall", "fence"):
                box(e["i"], e["j"], fill=COL[WALL_KIND.get(e["piece"], "fence" if k == "fence" else "wall")])
            elif k == "door":
                box(e["i"], e["j"], fill=COL["door"])
            elif k == "access":
                box(e["i"], e["j"], sx, sy, fill=COL["access"], outline=(120, 100, 0))
                a = {"N": "^", "S": "v", "E": ">", "W": "<"}[e["face"]]
                d.text((ox + e["i"] * CELL + 8, oy + (D - e["j"] - 1) * CELL + 6), a, fill=(0, 0, 0), font=f11)
            else:
                auto = e.get("auto")
                c = COL["auto"] if auto else COL["storage"] if KIT[e["piece"]].get("storage") else COL["prop"]
                box(e["i"], e["j"], sx, sy, fill=c, outline=(30, 30, 30), inset=2 if not auto else 8)
                if not auto:
                    lab = KIT[e["piece"]]["label"]
                    words = lab.split()
                    txt = "\n".join(words[:3]) if sx * sy > 1 else words[0][:5]
                    d.multiline_text((ox + e["i"] * CELL + 3, oy + (D - e["j"] - sy) * CELL + 3), txt, fill=(0, 0, 0),
                                     font=f9, spacing=0)
        for name, r in doc["rooms"].items():
            if r["level"] == lv:
                i, j = r["cell"]
                d.text((ox + i * CELL, oy + (D - j - 1) * CELL - 12), name, fill=(150, 20, 20), font=f11)
        for i in range(0, W, 5):
            d.text((ox + i * CELL + 2, oy + D * CELL + 2), str(i), fill=(90, 90, 90), font=f9)
        for j in range(0, D, 5):
            d.text((ox - 12, oy + (D - j - 1) * CELL + 8), str(j), fill=(90, 90, 90), font=f9)
    y = ph + 4
    d.text((pad, y), f"{doc['size']}.  {doc['why']}", fill=(20, 20, 20), font=f11)
    keys = [("wall", "wall/pier"), ("glass", "glass"), ("mesh", "screen/cage"), ("rail", "rail"), ("door", "door/gate"),
            ("access", "steps/ramp/stair (arrow: down/up way)"), ("prop", "furniture"),
            ("storage", "storage (shows stored items)"), ("auto", "light/fan (auto)")]
    x = pad
    for k, t in keys:
        d.rectangle([x, y + 22, x + 14, y + 36], fill=COL[k], outline=(30, 30, 30))
        d.text((x + 18, y + 22), t, fill=(20, 20, 20), font=f11)
        x += 30 + int(d.textlength(t, font=f11))
        if x > img.width - 200:
            x, y = pad, y + 20
    d.text((pad, y + 46), "1 square = 1 m.  North up, front (entrance) at the bottom.  Roofs, ceilings and roof fittings "
           "are listed in the layout JSON.", fill=(60, 60, 60), font=f11)
    return img


def draw_all(docs, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    thumbs = []
    for doc in docs:
        img = draw(doc)
        img.save(os.path.join(out_dir, doc["id"] + ".png"))
        thumbs.append(img)
    cols, tw = 3, 900
    rows = [thumbs[k:k + cols] for k in range(0, len(thumbs), cols)]
    scaled = [[t.resize((tw, int(t.height * tw / t.width))) for t in r] for r in rows]
    hs = [max(t.height for t in r) for r in scaled]
    sheet = Image.new("RGB", (tw * cols, sum(hs)), (255, 255, 255))
    y = 0
    for r, h in zip(scaled, hs):
        for n, t in enumerate(r):
            sheet.paste(t, (n * tw, y))
        y += h
    sheet.save(os.path.join(out_dir, "contact_sheet.jpg"), quality=85)
