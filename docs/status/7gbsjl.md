# Coolers and vents like windows, split cooler, ribbed conduit, piano and poker table (2026-12-15)

sneed, 2026-12-15; sim, Unreal, data, Neon high models (art steps `codex-models`, `codex-art`); detail in
`docs/design/wall-fittings.md`. **Coolers and vents sit in the top third of their wall**: the wall beside them runs through
the cell (in its own material) with an opening from 2.0 to 2.85 m that the machine fills. Beaten to 0 hit points they
are **not destroyed but leave a hole** (the cell still blocks walking and holds the roof, air passes like an open vent)
until a builder repairs it (`building.holeWhenBroken`, `Things::holeInstead`: **every new damage path must call it before
destroying a building**). **The cooler is a split system**: a wall-mounted indoor unit whose air flap swings while it
runs, a line set down the outside face, and an **outdoor compressor on the tile behind the wall** (`building.companion`:
planned, built and taken down with it; the cooler only cools while it stands whole). **Blue and red arrows** show the
cooled side and the exhaust while placing a cooler and on a selected one. The **power conduit** is drawn as ribbed
flexible metal conduit with die-cast junction boxes (`visual.cableArt`), and the **piano** and **poker table** have new,
much more detailed Neon models. **Repair is now Y** (only when the selection can be repaired), so R and E turn a thing
being moved. **God mode ripens sown crops in 5 seconds.** **The fitting models assume 0.5 m walls** (opening 0.8 m wide,
sleeve 0.5 m deep); thinner walls need new models.

2026-12-19: merged main after #635 (25 cm walls, wall kits). Coolers and vents now join the wall kit with their opening,
and their models are fitted to the thinner wall at import (`wallSqueeze`, `wall-fittings.md`).
