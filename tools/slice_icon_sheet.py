#!/usr/bin/env python3
"""Cuts a ChatGPT icon sheet (a strict N x N grid of icons on a transparent background) into one PNG per icon.

    python3 tools/slice_icon_sheet.py sheet.png order_cancel order_deconstruct ... [--grid 3] [--size 256]
    python3 tools/slice_icon_sheet.py --all <folder>    # every sheet in sheets.json, from <folder>/rim3d_icons_<sheet>.png

Each cell's icon is found by its alpha, cropped to a square with a little margin, scaled to --size pixels and written to
assets/ui/icons/<name>.png. Names go left to right, top to bottom; "-" skips a cell. See assets/ui/icons/sheets.json for
the prompts and the names of every sheet, and docs/design/ui-layout.md ("Icons").
"""
import argparse
import json
import os
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("sheet", nargs="?")
    parser.add_argument("names", nargs="*")
    parser.add_argument("--all", metavar="FOLDER")
    parser.add_argument("--grid", type=int, default=3)
    parser.add_argument("--size", type=int, default=256)
    parser.add_argument("--out", default=os.path.join(ROOT, "assets", "ui", "icons"))
    args = parser.parse_args()
    if args.all:
        with open(os.path.join(ROOT, "assets", "ui", "icons", "sheets.json"), encoding="utf-8") as f:
            sheets = json.load(f)["sheets"]
        for entry in sheets:
            path = os.path.join(args.all, f"rim3d_icons_{entry['sheet']}.png")
            if not os.path.exists(path):
                print(f"sheet {entry['sheet']}: {path} missing", file=sys.stderr)
                continue
            slice_sheet(path, entry["names"], entry.get("grid", args.grid), args.size, args.out)
    elif args.sheet and args.names:
        slice_sheet(args.sheet, args.names, args.grid, args.size, args.out)
    else:
        parser.error("give a sheet and its names, or --all FOLDER")


def clean_cell(cell):
    """Drops stray bits in a cell: a sliver of a neighbouring icon along the cell's edge, or a lone speck. Blobs are found
    on the alpha at half size; a blob touching the edge that is under half the biggest, or any blob under 0.3% of
    it, is cleared. The icon's own detached parts (sparks, steam) stay."""
    w, h = cell.size
    small = cell.getchannel("A").resize((max(1, w // 2), max(1, h // 2)), Image.NEAREST)
    sw, sh = small.size
    solid = [a > 6 for a in small.tobytes()]
    label = [0] * (sw * sh)
    blobs = []  # (size, touches_edge)
    for start in range(sw * sh):
        if not solid[start] or label[start]:
            continue
        blob_id = len(blobs) + 1
        stack = [start]
        label[start] = blob_id
        size, edge = 0, False
        while stack:
            i = stack.pop()
            size += 1
            x, y = i % sw, i // sw
            if x == 0 or y == 0 or x == sw - 1 or y == sh - 1:
                edge = True
            for j in (i - 1 if x > 0 else -1, i + 1 if x < sw - 1 else -1, i - sw if y > 0 else -1, i + sw if y < sh - 1 else -1):
                if j >= 0 and solid[j] and not label[j]:
                    label[j] = blob_id
                    stack.append(j)
        blobs.append((size, edge))
    if not blobs:
        return cell
    biggest = max(size for size, _ in blobs)
    drop = {i + 1 for i, (size, edge) in enumerate(blobs) if (edge and size < biggest * 0.5) or size < biggest * 0.003}
    if not drop:
        return cell
    mask = Image.new("L", (sw, sh))
    mask.putdata([0 if label[i] in drop else 255 for i in range(sw * sh)])
    mask = mask.resize((w, h), Image.NEAREST)
    out = cell.copy()
    out.putalpha(Image.composite(cell.getchannel("A"), Image.new("L", (w, h), 0), mask))
    return out


def slice_sheet(path, names, n, size, out):
    sheet = Image.open(path).convert("RGBA")
    width, height = sheet.size
    if len(names) != n * n:
        sys.exit(f"need {n * n} names, got {len(names)}")
    alpha = sheet.getchannel("A").point(lambda a: 255 if a > 24 else 0)
    os.makedirs(out, exist_ok=True)
    for index, name in enumerate(names):
        if name == "-":
            continue
        row, col = divmod(index, n)
        cell = (round(col * width / n), round(row * height / n), round((col + 1) * width / n), round((row + 1) * height / n))
        cell_image = clean_cell(sheet.crop(cell))
        box = cell_image.getchannel("A").point(lambda a: 255 if a > 24 else 0).getbbox()
        if not box:
            print(f"{name}: empty cell", file=sys.stderr)
            continue
        left, top, right, bottom = box[0] + cell[0], box[1] + cell[1], box[2] + cell[0], box[3] + cell[1]
        if left <= cell[0] + 1 or top <= cell[1] + 1 or right >= cell[2] - 1 or bottom >= cell[3] - 1:
            print(f"{name}: icon touches its cell edge, check it", file=sys.stderr)
        side = max(right - left, bottom - top) * 1.06
        cx, cy = (left + right) / 2, (top + bottom) / 2
        square = (round(cx - side / 2), round(cy - side / 2), round(cx + side / 2), round(cy + side / 2))
        icon = Image.new("RGBA", (square[2] - square[0], square[3] - square[1]), (0, 0, 0, 0))
        # Only this cell's pixels: a neighbour's edge that pokes into the margin is left out.
        clip = (max(square[0], cell[0]), max(square[1], cell[1]), min(square[2], cell[2]), min(square[3], cell[3]))
        icon.paste(cell_image.crop((clip[0] - cell[0], clip[1] - cell[1], clip[2] - cell[0], clip[3] - cell[1])), (clip[0] - square[0], clip[1] - square[1]))
        icon = icon.convert("RGBa").resize((size, size), Image.LANCZOS).convert("RGBA")  # premultiplied: no dark rims
        icon.save(os.path.join(out, name + ".png"), optimize=True)
        print(f"{name}: {right - left}x{bottom - top} px in the sheet")


if __name__ == "__main__":
    main()
