# 7wu4mf: railway, port town, roads between towns (2026-12-23)

On top of mks6fz-empire and bn7uf0 (home world). Cloud only, no PR until the line is clear. Full text: `docs/design/railway.md`.

- World map: railway Thalassa, Saltreach (port), Tormere, Argate, Belwick, Norburg; roads join all towns; both drawn on the world screen.
- Maps: track, bridges, stops, quay, roads to them, continuous from tile to tile. Trains run by a timetable.
- Models: 19 of the station, 25 of the line and the port. Packed in project files `7wu4mf/railway-pack` (one part beside
  dhl24z/city-district-pack-2; `pack.py --unpack A B`).
- Unreal side (`RailwaySubsystem`, world screen, smoke `railway`) never compiled.
- Next: riding trains, driving the roads.
