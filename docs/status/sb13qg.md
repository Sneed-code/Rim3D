# The garage mends vehicles (2026-12-26)

sneed ("do it"): the pre-made vehicle workshop's tool benches take the bill "mend vehicle" and mend the worst damaged
machine of ours parked in the bay, a quarter a job, as the star port does. One rule for both (`StarPortSystem::mendable`),
one set of numbers (`RepairMachineBase`). New: any def with `vehicleBay` is a garage bench; its place is its room. The bills
panel says what a machine's bill is waiting for. Design: `docs/design/vehicle-workshop.md` "Mending vehicles".

On the playtest pack (3ed92ebd), because the roller doors that let vehicles in are there. Never compiled in Unreal: the only
Unreal change is the "waiting: ..." line in `PanelsSubsystem.cpp`. No art steps, no new files for the PC. Workshops already
built in a save work too (the benches' def changed, not the buildings). Smokes: workshop, starport.

Not done: `tools/workshop/make_preset.py` was not rerun as a whole (it would reorder `assets/codex_art.json`); the tool
bench's line was taken from its output.
