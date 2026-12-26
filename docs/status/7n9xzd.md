# 7n9xzd: riding and shooting from mounts (2026-12-22)

Branch `claude/project-thread-7n9xzd`, made in the cloud on top of `f103ru` (real animals), so it merges after that one. No PR
until the coordinator says the line is clear.

- Horses, camels and elephants can be ridden; motorcycles and buggies drive themselves and carry a passenger. Pawns shoot
  their own guns from them; raiders come mounted; colonists ride to far jobs. How: [riding.md](../design/riding.md).
- The horse is a real model (Akhal-Teke, CC BY 4.0, shareable), 50,000 triangles, with walk, trot, gallop and grazing.
- New save section `riding` version 2 (old saves load). `animals` stays at 4.
- Smoke `riding` (new, in `smoke_map.json`), also run `aircraft` and `animals`.

**Only Unreal can prove** (nothing here was compiled or drawn there):

- where the hips, feet and hands land on the horse, the motorcycle's pillion and the buggy's second seat, and whether legs cut
  into the horse's sides
- the turn of the back up to 115° when shooting sideways or behind, and the gun's hold while it is turned
- the saddles' fit on the animals as they move, above all the elephant's (only tried on a stand-in body), and the hands on the reins
- getting on and off: feet on the ground, hips onto the seat, the right side of the mount, the climb up a camel and an elephant
- the import of the tack (one file a piece, material shared, bones put where the body's are)
- the seat's bob as the horse changes from walk to trot to gallop
- the horse's import: its colour (the unprepared model came in near black; this one has no metal map and one UV0 fix),
  clip names, size, and that `Eating` plays while it grazes
- the camera's height behind a mounted player, and WASD by the view
- the frame cost of many mounted pawns

**Before the PC test**: the source `assets/raw/sketchfab/akhal-teke-stallion-rigged-animated-3d-model/source/
Akhal_Teke_Horse_uv0.glb` must be in the tested folder (it is in `C:\Dev\Rim3D`), besides what `f103ru` asks for.

**Better horse, utahraptor, T-rex** (same day): the horse has a clean 4K coat with short hair, and a real mane, forelock and tail
(new art step `animal-coat`, Blender, about 6 minutes, cached). Two new animals to ride: the utahraptor (new def) and the T-rex,
with saddles from `animal-tack`. The T-rex is tamed meal by meal ([riding.md](../design/riding.md) "What can be ridden").
Save section `husbandry` is now version 5 (`meals`; old saves load): if another branch also takes 5, this one takes the next.
`riding` smoke has a new part, `riding_giants`.

**Raw files that must be in the tested folder** (all are in `C:\Dev\Rim3D`):

- `assets/raw/sketchfab/akhal-teke-stallion-rigged-animated-3d-model/source/Akhal_Teke_Horse_uv0.glb`
- `assets/raw/sketchfab/tyrannosaurus-rex-animated-science-based/source/Tirannosaurus_Rex_v5_Sketchfab.glb`
- `assets/raw/fab/pbr-velociraptor-animated/source/RaptorSF/Raptor/`: `Raptor_Animated_FBX.fbx` and `Textures/` (Pattern A and
  C, `Raptor_NormalDetailed.png`, `Other_Albedo.png`)

The T-rex is now imported from the cleaned `rim3d-animals-3/clean/TRex.glb` (12 m, its eyes no longer white), so look at the wild
one too. The utahraptor's clips are named as Blender 5.3 shortens the FBX's long names (`Raptor_Idl_4f1dc38`); another Blender may
name them otherwise, then `animal-wild-prep` stops with the list of names it found.

**Clashes to expect**: `Fighters.*` with `1xmd9u` and the squads group; `Commands.h`, `Bridge`, `Replay`, `Save`, `Sim.cpp` with
every branch that adds a command; `AircraftSubsystem`, `WeaponDrawSubsystem`, `FightSubsystem`, `ProtagonistSubsystem` on the
Unreal side with 638, 648 and 716.

**Getting on and off, and tack** (same day): both take a moment in the sim and are drawn with motion capture; saddles, bridles
and harness for the horse, the camel and the elephant. [riding.md](../design/riding.md) "Getting on and off" and "Tack". New
art steps `animal-body` and `animal-tack` (Blender, about 5 minutes an animal, cached), then `animal-art` and `makehuman-clips`.

**Copy to the tested folder before the PC test**, each to `game/Saved/Mocap/<Name>/<Name>.fbx`:

- from project files `Mocap/clean/`: MountHorse, DismountHorse, MountBike, DismountBike, MountQuad, DismountQuad, EnterBuggy, ExitBuggy
- from project files `7n9xzd/clips/`: the same eight names with `Mirror`

The same rows in `assets/animations.json` also come with the mocap branches (`sqqub6`, `58ea81`): keep one of each at the merge.

**Raptor and T-rex attacks, roars and sleep** (same day): [animal-fights.md](../design/animal-fights.md) "The raptors and the
T-rex". The 75 kg raptor now also comes from `rim3d-animals-3/clean/` (made by `animal-wild-prep`), with its own walking and
running speeds measured, so its feet should no longer slide. One new animal mode, `Roar` (20); the animals branch takes 21 and 22.
Look at in Unreal (smokes `animals` and `riding`): the bite touching the victim, the roar's sound with the mouth, lying down and
getting up, no jump between clips, feet on the ground when asleep and dead, no roar or bite with a rider.

**Joined with the animals branch** (dogs, cats, petting, `StrayPet`): the test "Jinx sends the good news by himself over a year"
now uses seed 22. With seed 21 the new event changed the draw and only three kinds of good news came in that year; seeds 19, 20, 22
and 23 had five to eight, so the events themselves work.

**Stronger raptor attacks** (2026-12-23): the raptors spring at people and knock them down (`pounce` on their defs, `Fighters`
`spring`, `landPounce`), and have seven attack clips, two or more for each weapon; the T-rex has a third. Nothing new in the save
file. Look at in Unreal: the leap's clip against the ground it covers (`PounceClipRate`), the landing beside the fallen person, the
mauling bite reaching them.

**The T-rex's grab and thrown bodies** (2026-12-23): it takes a pawn in its jaws, lifts, shakes and flings them; people struck by
vehicles, mounts and charging beasts, and riders thrown off, fly by the same rule; the striker loses speed by weight. How:
[thrown-bodies.md](../design/thrown-bodies.md). New save section `thrown` version 1, new events `BodyThrown` and `BodyImpact` at the end
of the list, new def `Rules/ThrowRules`, `grab` on the TRex. The `riding` smoke covers the files. The clip is in the T-rex's
prepared model, so the art step `animal-wild-prep` must run again.

Only Unreal can prove, most likely to go wrong first:

- the hips following the sim's path while the limbs are physics (jitter, stretching, the body turning over in the jaws)
- the held pawn between the teeth and not inside the head; the held gun
- the change from ragdoll to the get-up clip, on grass and on a slope
- dust, thuds and camera shake: strength
- a crowd run down at once: frame cost of many live ragdolls

**The bite without clipping, with wounds** (2026-12-23, later): the T-rex tips its head to bite, the body lies across the drawn
mouth, the jaws open to its size; the bite is a melee blow (45, was 16); a kill or early end drops the body instead of throwing
it. Fixed on the way: the sim held the body on the other side of the head than the clip has it. No save change. `AttackGrab` changed, so
`animal-wild-prep` must run again. In Unreal look at: the poseable copy (`Eased`) taking over without a flicker, its eyes and coat
colour; the easing after a kill; limbs against the head (thighs are led out between the lips by `KeepThighsInLane`; arms and lower legs only by the joints).
