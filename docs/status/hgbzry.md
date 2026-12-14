Photoreal walls (sneed, 2026-12-14; sim, Unreal, art; `wall-kits.md`): **wood, stone and steel walls are now built
piece by piece from photoreal modelled kits**. Neon (high) made sandstone, granite, limestone, marble and slate block
kits, a plank-on-stud kit and a log kit (new **log wall**); Codex Astra 6.3 (high) made the steel kit (2 cm riveted
sheet on a thin 5 cm frame, sheet size by run width) and 57 steel sounds (bullets clang and whine off, heavy rounds punch
through, blades screech, hammers boom, sheets tear, the wall crashes down, debris clangs on what it lands on). Courses
and joints run true along whole runs, corners interlock, a lone or free end of stone is toothed until something is built
beside it. **Wood and stone walls are 25 cm thick** (doors, windows, climbing and wall tops follow). Holes break the
kit's own bricks, boards, logs and sheets. Smoke test `walls` takes pictures of every kit.

Wall holes (sneed, 2026-12-14; `wall-holes.md`): **walls now break like a shelled city block**. Every shot, blow and
blast is remembered where it hit; the wall loses real pieces there (bricks, concrete lumps with rebar sticking out,
splintered planks, torn steel sheet) by how much damage it took, pieces with nothing holding them fall, chunks bounce
and settle into rubble, and dust is tinted by the wall's material. Repair puts the pieces back, newest damage first.
Automatic for every wall, new ones included. Smoke test `holes` takes pictures.

Realistic breaking (sneed, 2026-12-11; Unreal, art steps `break-inside-textures`, `breakables`; `breakage.md`):
**every building now breaks like the real thing** instead of into grey blocks. Each model is split once, offline in
Blender, along its own parts (a chair's legs, seat and back; a bed's frame and mattress), and each part is cracked the
way its material cracks: wood splinters along the grain, stone in curved shells, metal in a few ragged tears, glass in
shards, electronics at their seams. The cracks show **39 real inside materials** (wood grain and end grain, raw granite,
torn steel, foam, stuffing, circuit board, porcelain... all free ambientCG photos), tinted to the part. In the game a
blast first tears the parts apart at their joints, then cracks the parts it reached by how strong their material is
(a cushion bursts, wood splinters, steel only right by the blast), throws them out, and every break puffs dust in the
part's own colour, with sparks off metal and arcs off electronics. Walls break as their stuff: stone blocks in courses,
planks off a timber frame, steel sheet. New buildings get the same by themselves (only new models are redone). New
smoke test `breakage` pictures every model before and after a blast.
