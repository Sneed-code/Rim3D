# Robotics facility

sneed 2026-12-22: a building that makes the guard robots and drones, in the style of the town's preset buildings, RimWorld
feel in realistic form, no safety colours. Designed and modelled by Claude in Blender (a test of that beside Astra).
The machines it makes: `robots.md`.

## The building

- 23 x 18 cells. The hall is 23 x 12 m: painted block walls between sage steel frames, louvres, a 20 degree corrugated
  roof with a raised ridge vent, rain tanks. In front an 8 x 6 m launch deck, open to the sky.
- Inside: the assembly cell (two arms, a turntable, a half-built hull), drone racks, a drone test cage, a milling machine,
  a metal printer, parts racks, a service bay with a turret on a hoist, assembly bench, a bridge crane and ceiling fans; behind glass the control and
  electronics room with servers and battery cabinets. Every place a colonist works at can be walked to (layout.py checks).
- 86 defs (`data/defs/Things/RoboticsFacility.json`, build menu "Robotics", research RoboticsBasic), blueprint
  "Robotics facility". Each metre of wall and roof, each door and each machine has its own health and breaks alone.

## How it works in the game

- `RoboticsFacility` (5 x 3) takes the bills in `data/defs/Recipes/Robotics.json`. Its
  `"roboticsFacility": {"output": [forward, left], "outputRadius"}` (metres from its middle) is where a finished machine is
  put: the middle of the launch deck. The sim side is in the robots branch (StarPorts).
- The bay doors tilt up and in (`visual.doorLeaf.motion` "tilt", `hingeZ`), so the 6 m opening has no posts and nothing
  goes through the roof. Clear height 2.5 m.
- Moving parts (`visual.moving`): arms and turntable while someone works, mill, printer, test drone and air unit while
  powered, crane, fans and roof vent always.
- Sounds: three of our own (`tools/robotics/make_sounds.py`), the rest the star port's cues, the test drone the robots'.
- Solids come from the hulls written beside each model (`p.hull(...)`), not from the PC's measuring step.

## Making it (all scripted, all in the cloud; `tools/robotics/`)

    python3 fetch_scans.py <src>            CC0 scans (Poly Haven, ambientCG), plants and sky for the previews
    python3 make_textures.py <src> <tex>    18 shared material sets; then  python3 atlas.py <tex>  screens and labels
    python3 layout.py                       layout.json, with overlap and walking checks
    python3 -I export.py <tex> <Rim3D_Codex>   one GLB a piece, RF_Textures, facts (needs bpy)
    python3 make_preset.py --facts <Rim3D_Codex>/RF_facts_0.json    defs, blueprint, solids, research, codex_art
    python3 -I scene.py <tex> <src> build x.blend ; ... shot x.blend <out> 1440 32 front hall ...   previews

rflib.py is the modelling library, shell.py the walls, doors and roof, props.py the machines. The GLBs carry material names
only; `tools/codex_prep.py` takes the maps from `<Rim3D_Codex>/RF_Textures`. `animSubframes` in a prep entry samples fast
spins finely enough that propellers don't wobble.

## Only the game can prove

- The new door motion and codex_prep's shared textures through the Unreal import (both only checked in the cloud).
- Look under the game's own light; frame rate with the whole building on screen (about 1 million triangles as placed, Nanite).
- Breaking (the `breakables` step cuts every model by itself), roof pieces drawn over the camera, sound levels.
- Colonists walking the hall and working at the cell, a finished gunship standing on the deck.
