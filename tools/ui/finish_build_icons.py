"""Finish rendered Build menu icons like the painted ones: a little more contrast and colour, a dark outline, 256 x 256.

    python3 tools/ui/finish_build_icons.py <rendered folder> <assets/ui/icons>
"""
import sys
from pathlib import Path

from PIL import Image, ImageEnhance, ImageFilter

SIZE, SHARP, OUTLINE = 256, 2, 4


def finish(path, out):
    image = Image.open(path).convert("RGBA").resize((SIZE * SHARP - 24, SIZE * SHARP - 24), Image.LANCZOS)
    canvas = Image.new("RGBA", (SIZE * SHARP, SIZE * SHARP))
    canvas.paste(image, (12, 12))
    alpha = canvas.getchannel("A")
    colour = ImageEnhance.Contrast(ImageEnhance.Color(canvas.convert("RGB")).enhance(1.2)).enhance(1.12)
    line = alpha.filter(ImageFilter.MaxFilter(OUTLINE * 2 + 1)).filter(ImageFilter.GaussianBlur(1.2))
    done = Image.new("RGBA", canvas.size, (24, 19, 16, 0))
    done.putalpha(line)
    colour.putalpha(alpha)
    done = Image.alpha_composite(done, colour).resize((SIZE, SIZE), Image.LANCZOS)
    done.filter(ImageFilter.UnsharpMask(1.2, 70, 2)).save(out / path.name)


for file in sorted(Path(sys.argv[1]).glob("*.png")):
    finish(file, Path(sys.argv[2]))
