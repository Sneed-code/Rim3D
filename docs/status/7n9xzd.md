# 7n9xzd: riding and shooting from mounts (2026-12-22)

Branch `claude/project-thread-7n9xzd`, made in the cloud on top of `f103ru` (real animals), so it merges after that one. No PR
until the coordinator says the line is clear.

- Horses, camels and elephants can be ridden; motorcycles and buggies drive themselves and carry a passenger. Pawns shoot
  their own guns from them; raiders come mounted; colonists ride to far jobs. How: [riding.md](../design/riding.md).
- The horse is a real model (Akhal-Teke, CC BY 4.0, shareable), 50,000 triangles, with walk, trot, gallop and grazing.
- New save section `riding` version 1 (old saves load). `animals` stays at 4.
- Smoke `riding` (new, in `smoke_map.json`), also run `aircraft` and `animals`.

**Only Unreal can prove** (nothing here was compiled or drawn there):

- where the hips, feet and hands land on the horse, the motorcycle's pillion and the buggy's second seat, and whether legs cut
  into the horse's sides
- the turn of the back up to 115° when shooting sideways or behind, and the gun's hold while it is turned
- the hands on the reins (there are none on the model: they hold air at the neck) and going from reins to gun
- getting on and off, which has no animation: it snaps
- the seat's bob as the horse changes from walk to trot to gallop
- the horse's import: its colour (the unprepared model came in near black; this one has no metal map and one UV0 fix),
  clip names, size, and that `Eating` plays while it grazes
- the camera's height behind a mounted player, and WASD by the view
- the frame cost of many mounted pawns

**Before the PC test**: the source `assets/raw/sketchfab/akhal-teke-stallion-rigged-animated-3d-model/source/
Akhal_Teke_Horse_uv0.glb` must be in the tested folder (it is in `C:\Dev\Rim3D`), besides what `f103ru` asks for.

**Clashes to expect**: `Fighters.*` with `1xmd9u` and the squads group; `Commands.h`, `Bridge`, `Replay`, `Save`, `Sim.cpp` with
every branch that adds a command; `AircraftSubsystem`, `WeaponDrawSubsystem`, `FightSubsystem`, `ProtagonistSubsystem` on the
Unreal side with 638, 648 and 716.
