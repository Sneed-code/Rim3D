# iokg7y: Thalassa can be broken (2026-12-31)

Built in the cloud on uq3bue `56bef818c`, for the new pack; **no PR, never compiled or seen in Unreal**. Design, files, traps: [city-breaking.md](../design/city-breaking.md).

- Every weapon and spell breaks the city, by kind of piece: windows, doors, balconies, street things, trees and lamps that fall over, holes in walls
  with a room behind, floors, and whole houses with heaps people walk round. Bystanders run when a house is about to fall.
- Repairs happen while the player is away (small things 1 day, walls 4, houses 20). No pawn does it.
- Stay up by rule: highway, railway, landmarks. More can be named in `data/city/breaking.json` `numbers.standing`.
- A new city piece without a kind fails `breaking_check.py` (also a test in `tools/tests`).

**On the PC after merging:** put project files `iokg7y/city-district-add/part-41-0.bin` on top of uq3bue's part 28 (listed in `data/city/district_files.json`),
art step `district-art` once (it also makes the `_BR` materials), smokes `district` and `devtravel` (new phase `devtravel_break`).

**The packer must join**, as they are not in this base: crushing wave (`ofs4t2`) and singularity (`h7utny`) to `sim.cityDamage()->press`, meteor (`uwq14l`) to `blast`.
Clash spots: `Combat.cpp` (traceOn, impact, damageStruck, explode), `Save.cpp` (new section `cityDamage`), `DistrictSubsystem.cpp`, `DistrictArtCommandlet.cpp`.

Checked in the cloud: full build, all 3,946 unit tests, all 50 other ctest runs, `check_defs`, `uecheck`, `simcheck` on the changed files.
Night City centre (`vfermz`): its NC_ pieces have kinds here, its five tower plots are in `numbers.standing`; nothing to do when both are merged.

First look in Unreal at: edges of holes (mask), dark smashed windows, whether dust is enough, frame time while a tower falls.
