# Furniture, benches, machines, turrets and stored goods made again, in the game's files (2026-12-27)

sneed: use Astra's spare allowance for what the game still needs. 224 of the oldest models have new ones (docs/design/colony-basics.md).
On this branch, on top of `mks6fz-frontier` 4dda0a611. Data, art steps and tools only; one default number in `Topple.h`.
**Never seen in Unreal.** The Blender half of the import ran in the cloud for all 224.

- **BEFORE A PC TEST:** the models must be on the PC in `Rim3D_Codex\_colony_basics\` (224 folders and `CB_Textures\`; about 1.5 GB). Until then
  the art step `colony-basics-models` fails. Make the pack with `python3 tools/colony_basics/pack.py <ro6qp7/colony_basics> <folder>`.
- Look at in the game: lamps lit at night and off without power, glass (generators, casket, vat), shelves with stacks on them, somebody
  sitting, sleeping and working at a bench, a half-built bed, the watermill's wheel turning, stacks of steel, cloth, meals and medicine on the ground
  and on shelves, somebody on a throne (`seatHeight` 0.5 and 0.8 now), and frame time in a big base.
- Smokes that show them: `orders`, `power`, any with a furnished base.
- Solid shapes of 169 of them were measured again in the cloud (`tools/solids_cloud.py`).
- One rule number changed: a running body hits at 0.9 m, not 1.0 (`ToppleRules.bodyPushHeightM`). The new bed's posts are 5 cm taller, and a body
  thrown at it would have knocked it over; low wide things should slide.

## New sounds for every weapon, explosions and fire (2026-12-26)

sneed: "they dont sound great (gunpowder)", then of Astra's trial "sounds are great. get it to do all weapons".
Built on `mks6fz-more`. No PR of its own: goes in with a pack. **Not compiled in Unreal yet, not heard in the game.**

- **214 cues, 612 files** made by Astra (original audio): all 25 hand guns with their own shot, distant shot and reload
  actions, turrets, mortar, rockets, bows, flamethrower, every explosion, fire, and the shield belts (pw44lf) and four spells (qnecy8), whose defs come with their branches.
- **To the PC:** unpack project file `ro6qp7/Weapon_Sounds_2.tar.gz` into `Rim3D_Codex\_backlog\` (makes
  `Weapon_Sounds_2\` with `DONE.txt`), then art step `astra-gun-sounds`. Until then the older sounds play, as now.
- `tools/astra_guns/install_sounds.py`: of two sets with the same cue the later one is installed. Older sets stay.
  `pack_sounds.py` (cloud) gathers finished sound jobs into the set.
- **Faults fixed** (`SoundSubsystem.cpp`): a cue with Astra files now plays only those, so a gun no longer mixes the
  recordings of several guns; and the outdoor tails were in `alsoPlays`, which means "pick from these files too", so
  about half of all shots would have been a bare tail with no shot. The tails are now part of each shot.
- **Tech shotgun**: `shotTap` (let go under half a charge) and the full blast; `ShotFired.amount` says how far it was
  charged. `chargeHold` is back as a quiet strain with faint ticks, no hum. It vents after each shot (the `pump` slot).
- Turrets, mortar, rocket and charge turrets have their own distant shots.
- Spare, nothing plays them: `Fire_Burning_Big`, `Flame_Stop` (project files `ro6qp7/sound-jobs/spare`).

**Listen for on the PC:** loudness against the other sounds, minigun and LMG in long bursts, the flamethrower joining its
2 s pieces, reload clicks landing on the motion.
