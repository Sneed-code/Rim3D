# Pack "wilds" (branch claude/project-thread-mks6fz-wilds, on mks6fz-people)

The last pack in the line: finished branches go in here. Never compiled in Unreal.

Holds:
- a35xyd 636ad0315: call your own horse, raptor or motorcycle (docs/status/a35xyd.md)
- 3x4vzo d258fb4c: the volcano (docs/status/3x4vzo.md)
- nki6e7 d15f9877: wild fire, a plugin of its own (docs/status/nki6e7.md); `Fire.Wild 0` is the old fire

Waiting: lgi1a3 (armoury, mech hall, boathouse; needs pieces and models from the PC).

PC files: none.
Art steps: `terrain-materials` (all ground is made again), then `lava-art`; `wild-fire-art`; the usual sound step for `Player_Whistle`.
Smokes that come by themselves: `fire`, `volcano`, `riding`.
Smokes to add by hand: `volcano devevents load joinedwalk riding hud saves aircraft buildings`.
Measure: frame time of `fire_big_edge`, `fire_tree`, `fire_pawn` with Fire.Wild 1 and 0.
Look at: `fire_*` pictures, `volcano_*` pictures, ordinary grass, sand and rock, how a called horse comes and brakes.

Joined by hand: the ground's close detail (eae9vc) stays off the volcano's own rock (TerrainMaterialsCommandlet.cpp, `closeUp`).

**Added 12-27:** a35xyd 400c7f57a (any tame mount or motorcycle, Mounts tab, colonists, guests, traders and raiders ride long ways; saves of the earlier half don't open;
a scene that wants fighting from the saddle sets Rider::stay; smokes `riding hud`) and the shoulders of the longsword stance (docs/status/0xse71-shoulders.md, a patch from
the executions thread, no executions in it; smokes `melee carry`, look at the shoulders in melee's pictures; `Pawns.ShouldersHang 0` switches it off).

**Added 12-27: 1vqpra fec5a7267** (many aircraft at once, a landing zone for every craft and for goods from orbit, rolling into hangars; save section aircraft 7;
smokes `aircraft starport shuttle`). Belongs with 8xpyfd (hangar stands, roof pad), which is still being built.

**Added 12-27: 8xpyfd c74326fc7** (big hospital with a roof pad, aircraft hangar; 76 pieces and their pictures in assets/pc_files.txt, then codex-models, codex-art,
solid-shapes; smokes `buildings workshop aircraft starport`) and **9g07u9 b809e329** (rock ceilings and floors in tunnels and old mines, the camera stays under them;
needs cave-kit-models, cave-kit-art and cliff-scans-look from before; smoke `load`; `world` has tunnel phases but no recent pass).

**Added 12-27: 47tlkc 8e50566f** (drow faces: head shapes, four faces per sex, pointed ears; sneed accepts them for now). Art steps again: creator-bodies, makehuman-bodies,
race-parts, race-art, then the hair steps in their order; smoke `newgame`, look at the eye size.

**Added 12-27: 8xpyfd 088c45b94** (new outsides for hospital and hangar after sneed's words: 84 pieces, 45 models changed; check of faces lying in one another,
tools/check_doubles.py). Copy ALL models and pictures from project files 8xpyfd/hh-briefs/pieces to the PC again (not the folder `astra-outside`), then
codex-models, codex-art, solid-shapes; smokes `buildings aircraft`; look at the walls from outside.
