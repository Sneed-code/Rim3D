# The Onlooker: a floating monster with a great eye and nine small ones that hurt (2026-12-26)

sneed (2026-12-26): "can you make a monster thats basically a dnd beholder in great detail etc? ... it has size, scale skin varieties".

- **The monster**: shape, scaled hide, wet eyes, teeth, horns, ten movements, 13 sound cues. Three sizes (a young one that comes in threes, a grown one, an old one) and five hides. [onlooker.md](../design/onlooker.md).
- **Lids** (sneed: yes to a moving lid): blinks, a squint before a ray, a flinch; `lids.py` proves no lid touches an eye.
- **Alive** (sneed: "i hope its mouth isn't just locked"): the modelled spittle is gone; drool is worked out as it moves (Drool.h, `UDroolSubsystem`, any creature with a `drool` block in the
  art table: [drool.md](../design/drool.md)). Jaw, lips, tongue, brow and stalks never stop, more when it hunts. The tongue had been stuck to the jaw; mended. `bites.py` proves nothing goes through a tooth.
- **Looks that hurt** are one rule for any creature: a `gaze` block on its def (Gaze.h). Fire, ice, a shove, rot; an eye fills with light first, and running across the line gets you out of it.
- **On screen**: every eye looks for itself (AnimalActorGaze.cpp), rays with real light (GazeRaySubsystem, new material `M_SpellRay` in the art step `spell-art`).
- **Dead** it falls limp: new joint kind `stalk` in LooseRules.json.

Built on `kk0xs1` and holds all of it. That branch's Clatter and Widow Fig were missing in `assets/codex_art.json` (the PC would never have made their models); added here.

**For the PC**: `rjaht2/onlooker.tar.gz` from the project files into `Rim3D_Codex` (`Onlooker`, `OnlookerBog`, `OnlookerAsh`, `OnlookerRust`, `OnlookerDeep`, listed in `assets/pc_files.txt`), then the art steps `codex-models`,
`animal-art` and `spell-art`. `spell-art` also makes the drool's `M_SpellDrool`. Smokes: animals, load. **Never compiled in Unreal yet**; `uecheck.py` is clean.

Things to look at in the game first: whether each eye turns the right way (AnimalActorGaze.cpp takes "ahead" from the resting skeleton), the rays at noon and at night, how it lies on a slope, and whether its drool hangs from the teeth (AnimalActorDrool.cpp takes the resting skeleton's axes the same way).
