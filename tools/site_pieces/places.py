"""Where each thing is on the two texture sheets (atlas.py draws them, build.py uses them)."""

# Places on the stains sheet: column, row, and which half for the strips. build.py reads this too.
STAINS = {"EdgeDirt_A": (0, 0, "top"), "EdgeDirt_B": (0, 0, "bottom"), "EdgeDirt_C": (1, 0, "top"), "EdgeDirt_D": (1, 0, "bottom"),
          "CornerDirt_A": (2, 0, ""), "CornerDirt_B": (3, 0, ""), "Puddle_A": (0, 1, ""), "Puddle_B": (1, 1, ""), "Puddle_C": (2, 1, ""),
          "Stain_A": (3, 1, ""), "Stain_B": (0, 2, ""), "Stain_C": (1, 2, ""), "Stain_D": (2, 2, ""), "Crack_A": (3, 2, ""), "Crack_B": (0, 3, ""),
          "Leak_A": (1, 3, ""), "Leak_B": (2, 3, ""), "Leak_C": (3, 3, "")}
# Places on the litter sheet, 4 x 4.
LITTER = {"tile": (0, 0), "tile2": (1, 0), "tileback": (2, 0), "plaster": (3, 0), "concrete": (0, 1), "paint": (1, 1), "form": (2, 1), "chart": (3, 1),
          "notes": (0, 2), "list": (1, 2), "leaf": (2, 2), "leaf2": (3, 2), "leaf3": (0, 3), "cable": (1, 3), "steel": (2, 3), "glass": (3, 3)}
# The tiling sheets of the building parts ST_* (structure_sheets.py): metres one covers, pixels.
SHEETS = {"ST_Concrete": (1.5, 1024), "ST_Green": (1.3, 1024), "ST_Blue": (1.3, 1024), "ST_Rust": (1.0, 1024), "ST_Plate": (1.3, 1024), "ST_Stone": (1.6, 1024),
          "ST_Tile": (2.0, 2048), "ST_Hull": (2.0, 2048)}
