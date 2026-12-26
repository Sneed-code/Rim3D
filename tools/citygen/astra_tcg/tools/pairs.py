from PIL import Image, ImageOps, ImageDraw, ImageFont
import sys

ref = "reference/concepts/A1_aerial.png"


def panel(paths, out, w, ratio=9 / 16, captions=None):
    h = round(w * ratio)
    band = round(w * 0.046) if captions else 0
    sheet = Image.new("RGB", (len(paths[0]) * (w + 4) - 4, len(paths) * (h + band + 4) - 4), "#17252c")
    if captions:
        drawer = ImageDraw.Draw(sheet)
        font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", round(w * 0.021))
    for i, row in enumerate(paths):
        for j, path in enumerate(row):
            frame = Image.open(path).convert("RGB")
            x, y = j * (w + 4), i * (h + band + 4)
            if captions:
                drawer.text(
                    (x + round(0.014 * w), y + band // 2),
                    captions[i][j],
                    fill="#e6eee5",
                    font=font,
                    anchor="lm",
                )
            sheet.paste(ImageOps.fit(frame, (w, h), method=Image.Resampling.LANCZOS), (x, y + band))
    sheet.save(out, quality=96, subsampling=0)


if __name__ == "__main__":
    phase = sys.argv[1]
    if phase == "start":
        panel([[ref, "build/layout.png"], ["build/crownA.png", "build/greenA.png"]], "passes/garden_A.png", 830)
        panel([[ref, "build/layout.png"], ["build/crownB.png", "build/greenB.png"]], "passes/garden_B.png", 830)
    if phase in ("A", "B", "C", "D", "E"):
        file = {
            "A": "build/cityA.png",
            "B": "build/cityB.png",
            "C": "previews/city.png",
            "D": "previews/city.png",
            "E": "previews/city.png",
        }[phase]
        works = {
            "A": "build/worksA.png",
            "B": "build/worksB.png",
            "C": "previews/works.png",
            "D": "previews/works.png",
            "E": "previews/works.png",
        }[phase]
        if phase in ("A", "B"):
            docs = [[ref, file], ["build/" + ("greenA" if phase == "A" else "greenB") + ".png", works]]
        else:
            docs = [
                [ref, file],
                ["previews/green.png", works],
                ["previews/crown.png", "inspection/cell_dusk.png"],
            ]
        if phase == "D":
            docs = [
                [ref, file],
                ["passes/C/intake_day.png", "inspection/intake_day.png"],
                ["passes/C/flora.png", "inspection/flora.png"],
                ["passes/C/tray.png", "inspection/tray.png"],
            ]
        panel(docs, "compare_" + phase + ".png", 900 if phase in ("A", "B") else 1088)
    if phase == "final":
        P = "previews/"
        city = P + "city.png"
        panel([[ref, city]], P + "concept_vs_render.jpg", 1600)
        panel(
            [["../TC_R/out/previews/city.png", P + "survey.png"], [ref, city]],
            P + "before_after.jpg",
            1280,
            captions=[
                ["TC_R   /   Original survey", "TC_G   /   Same survey camera"],
                ["A1   /   Concept", "TC_G   /   Lagoon illustration"],
            ],
        )
        panel(
            [
                ["build/cityA.png", "build/cityB.png"],
                ["build/worksA.png", "build/worksB.png"],
                ["build/greenA.png", "build/greenB.png"],
            ],
            "passes/pass1_vs_pass2.jpg",
            900,
            captions=[
                [name + "   /   " + step for step in ("A   Form", "B   Surface")]
                for name in ("Lagoon", "Sunhouse", "Arcology")
            ],
        )
        panel(
            [[P + tile + "_day.png", P + tile + "_night.png"] for tile in ("B3", "C3", "C4")],
            P + "tiles_side_by_side.jpg",
            1088,
            captions=[[tile + "   /   " + light for light in ("Day", "Night")] for tile in ("B3", "C3", "C4")],
        )
        panel(
            [
                ["inspection/" + v + "_" + k + ".png" for k in ("day", "soft", "dusk")]
                for v in ("green", "crown", "cell", "works")
            ],
            "inspection/lights.jpg",
            720,
            captions=[
                [name + "   /   " + light for light in ("Noon", "Overcast", "Dusk")]
                for name in ("Arcology", "Lantern", "Cooling cell", "Sunhouse")
            ],
        )
        panel([[city]], P + "A1_city.jpg", 1600)
        panel(
            [
                [city, P + "survey.png"],
                [P + "green.png", P + "crown.png"],
                [P + "works.png", P + "works_night.png"],
                ["inspection/flora.png", "inspection/rack.png"],
                ["inspection/intake_day.png", "inspection/lip_dusk.png"],
            ],
            P + "contact_sheet.jpg",
            970,
            captions=[
                ["Lagoon   /   Illustration", "City   /   Survey"],
                ["Arcology   /   Nursery terraces", "Lantern   /   Crown"],
                ["Sunhouse   /   Dusk", "Sunhouse   /   Night"],
                ["Arcology   /   Orchard", "Sunhouse   /   Header"],
                ["Cooling cell   /   Intake", "Cooling cell   /   Upper rim"],
            ],
        )
