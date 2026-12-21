"""External mip levels for the Blender preview. Leave embedded sources and masks intact."""

from pathlib import Path
from PIL import Image

for path in [
    *Path("reference/kit_SR/srkit/textures").glob("*.png"),
    *Path("build/modules/textures").glob("*.png"),
    *Path("build/modules/textures").glob("*.jpg"),
    *Path("reference/kit_UR/textures").glob("*.png"),
]:
    if "Mask" in path.name or "Macro" in path.name:
        continue
    for res in [256, 1024, 2048]:
        dest = Path("build/mips") / str(res) / path.name
        if (
            (res > 1024 and "_SR_" in path.name)
            or dest.exists()
            or (
                res > 256
                and not any(
                    t in path.name
                    for t in ("_Cooling_", "_11_", "_UR_", "_TC_Catch", "_28_", "_Enamel", "Marble", "_SR_")
                )
            )
        ):
            continue
        dest.parent.mkdir(parents=True, exist_ok=True)
        with Image.open(path) as im:
            im.thumbnail((res, res), Image.Resampling.LANCZOS)
            im.save(dest, compress_level=1)
