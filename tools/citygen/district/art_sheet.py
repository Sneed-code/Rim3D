"""The pictures on Thalassa's walls: eight old paintings and prints, all in the public domain, on one sheet of four by two cells.

    python3 art_sheet.py --from DIR --out DIR      DIR/church.jpg ... (from Wikimedia Commons, see SOURCES); writes RM_Art_col, _orm, _nor.jpg

Each picture is stretched to fill its cell; ASPECT says how wide it really is. home_kit.hung() lays them on canvas or paper.
"""
import argparse
import os

SOURCES = (  # name, file on commons.wikimedia.org, width over height without its frame
    ("church", "Church Heart of the Andes.jpg", 1.83), ("bierstadt", "Albert Bierstadt - Among the Sierra Nevada, California.jpg", 1.67),
    ("monet", "Monet - Impression, Sunrise.jpg", 1.29), ("ruysch", "Rachel Ruysch - Still-Life with Flowers - Google Art Project.jpg", .78),
    ("vermeer", "1665 Girl with a Pearl Earring.jpg", .85), ("rembrandt", "Rembrandt van Rijn - Self-Portrait - Google Art Project.jpg", .77),
    ("hokusai", "Great Wave off Kanagawa2.jpg", 1.46), ("bruegel", "Pieter Bruegel the Elder - Hunters in the Snow (Winter) - Google Art Project.jpg", 1.4))
CELL = 1024
PAPER = ("hokusai",)  # printed, no brush


def main():
    import numpy as np
    from PIL import Image, ImageFilter
    p = argparse.ArgumentParser()
    p.add_argument("--from", dest="src", required=True)
    p.add_argument("--out", required=True)
    a = p.parse_args()
    col = Image.new("RGB", (4 * CELL, 2 * CELL))
    orm, nor = Image.new("RGB", col.size), Image.new("RGB", col.size)
    weave = np.add.outer(np.sin(np.arange(CELL) * 2 * np.pi / 4), np.sin(np.arange(CELL) * 2 * np.pi / 4)) * .5
    for k, (name, _, _) in enumerate(SOURCES):
        at = (k % 4 * CELL, k // 4 * CELL)
        im = Image.open(os.path.join(a.src, name + ".jpg")).convert("RGB")
        w, h = im.size
        im = im.crop((int(w * .012), int(h * .012), int(w * .988), int(h * .988))).resize((CELL, CELL), Image.LANCZOS)
        col.paste(im, at)
        grey = np.asarray(im.convert("L"), float) / 255
        brush = grey - np.asarray(im.convert("L").filter(ImageFilter.GaussianBlur(6)), float) / 255
        flat = name in PAPER
        high = (0 if flat else 1.6) * brush + (.05 if flat else .11) * weave
        dy, dx = np.gradient(high)
        n = np.dstack((-dx * 2.2, dy * 2.2, np.ones_like(dx)))
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        nor.paste(Image.fromarray(((n * .5 + .5) * 255).astype("uint8")), at)
        rough = np.clip((.8 if flat else .52) + .5 * np.abs(brush) + .04 * weave - (0 if flat else .1) * (1 - grey), .2, .95)
        orm.paste(Image.fromarray((np.dstack((np.ones_like(rough), rough, np.zeros_like(rough))) * 255).astype("uint8")), at)
    for what, im, q in (("col", col, 90), ("orm", orm, 82), ("nor", nor, 85)):
        im.save(os.path.join(a.out, "RM_Art_%s.jpg" % what), quality=q)


if __name__ == "__main__":
    main()
