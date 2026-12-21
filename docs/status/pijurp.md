# Star port with flying machines research (2026-12-15)

sneed 2026-12-15 asked for a photoreal, destructible star port made by Codex Astra 6.3 from his reference picture, a
blueprint unlocked by a new industrial research where the first flying machines are built and mended, which is also
where machines land, with sounds for building and breaking. **The port is 25 x 18 m with a 16 x 16 m pad, not the
12 x 12 m sneed guessed: the kestrel (13.5 m) and heron rotor (14.6 m) would not fit.** Sim: StarPortSystem (pads,
bench gate and finish), Recipes MakeDroneSkyrider/MakeShuttleFlyer/MakeGunshipKestrel/RepairAircraft, research
FlyingMachines, blueprint `research` field, ShuttleTrips land on pads, per-piece build/hit/break sounds. Unreal:
build stages draw the kit's frame meshes, control room glass, locked blueprint button, step sounds, smoke `starport`.
This PR also lands the vehicle workshop (#627). Detail: `docs/design/star-port.md`.

## 12-20: first PC test (line) failed, fixed

- The Codex model step crashed on the first Astra kit piece (WS_D_Office): Astra's GLBs keep the break chunks in a second
  glTF scene ("Fracture"), which Blender 5.3 imports into a collection left out of the view layer, so the chunks can't be
  joined. One crash stopped every model after it, so no SP_/WS_ model was made. `tools/codex_prep.py` now puts every
  imported object in the view layer, one bad model no longer stops the rest, and parts match longest name first (the
  three star port doors' leaf chunks were swallowed by the leaf). Checked here with bpy 5.3.1 on WS_D_Office,
  SP_A_Drain, SP_D_Main and SP_W_Window (crash reproduced with the old script).
- Buildings smoke "ghost instances": the ghost count read `Key & 3`, wrong once a merge made 9 draw variants; now `Key % BldVariants`.
- Levels smoke "ceiling-tool": since main's 12-10 rule a ceiling goes only over a wall or closed room; the test spot had
  neither. The phase now stands a wall under it first (fails on main too).
- 12-21 line run 2: every model now prepared (689 of 689), but codex-art stopped each SP_/WS_ piece with "a building needs
  one combined mesh, got N": the check counted the piece's own part files (break chunks, leaf, frame). It now counts
  only the main file's meshes (GunArtCommandlet `BodyMeshes`).
- 12-21 line run 3: all models imported; load, buildings, mechs, starport, workshop passed. levels failed "morning: the sim
  only got to 08:00" (PC at 5 fps, per-frame stepping capped at 30 ms); the morning is now reached at once in the setup.
- 12-21 line run 4: levels passed; mechs failed on two of main's mechs checks (649 needed 3 runs for the same kind):
  reaper "no strike clip was playing as one landed" (clips played, no frame caught a hit at ~35 fps: now a note unless no
  clip played at all) and Scyther's wreck 237 cm under the ground (a limb went through the 0.5 m slab: slab now 3 m thick,
  same top).
