# IN — Interiors: rooms and furniture by building type (Neon pass 1)
Read `/work/neon3/_common/COMMON.md` first. Job folder: `/work/neon3/IN` (write only here).

Goal: fill any building footprint (preset buildings, Thalassa city buildings, shop rows, town buildings, ruins) with
believable rooms and furniture by rules. What exists: preset buildings (`docs/design/preset-buildings.md`),
city buildings + districts (`docs/design/city-buildings.md`, `city-districts.md`, `town-hall.md`, `shop-row.md`,
`Private/ShopRow.cpp`), Thalassa generator (`tools/citygen/astra_design/`, it leaves "sim interiors" to the host),
rooms/room stats (`docs/design/rooms.md`, `room-stats.md`, `data/defs/Rules/RoomStatRules.json`), furniture defs
(`data/defs/Things/BuildingsFurniture.json`, `FurnitureMore.json`, `Batch22.json`, others), storage buildings.
- Building types: family house, tenement flat, barracks, clinic, workshop, shop (several kinds), bar/noodle stall,
  warehouse, office, lab, police post, temple, school, hotel, market hall, factory floor, palace/court rooms.
- Room grammar per type: split footprint into rooms (entry, corridor, living, kitchen, bedrooms, bath, storage ...)
  with RimWorld room size/impressiveness rules; doors where traffic flows; windows on outer walls; furniture
  placement by wall-hugging, facing, clearance, interaction spots (chairs at tables, beds with access side), lighting.
- Wealth/era/state variants: poor/middle/rich, tidy/lived-in/abandoned/looted (feeds ruins), faction style.
- Clutter: small items on tables/shelves, rugs, wall decor, by type and wealth; real stored items in storage.
- Sim output: real furniture things (existing defs by name; new defs only with RimWorld-baseline stats) placed in
  cells, plus cosmetic clutter pieces. Textures: wall paint/plaster/tile/wood floor/carpet/concrete variant groups.
- Coordinate: the Thalassa city thread owns streets and building shells; you own everything inside the walls.
- Code: `colony::interiors`, prefix `interiorGen`. Tests: every room reachable, no door blocked, every bed/chair/
  workbench interaction spot free, furniture inside its room, counts per type.

## Newer city code (from the city thread, MUST read)
- Newest Thalassa generator: `/work/neon3/_common/citygen_tcr/tools/citygen/astra_tcr/` (INTERFACE.md gives the plot,
  footprint and structure records you fill; modules.json = city pieces). Your interiors consume those footprints.
- Astra job TC_18 (`/work/neon3/_common/citygen_tcr/tools/citygen/astra_design/jobs/TC_18.md`) is modelling clinic,
  Watch and guild interior pieces (meshes only). Plan to use its pieces by those names; list them as "pending TC_18".
