# IN pass 2 (last pass) — review of pass 1 by Claude
Pass 1 is very good (7/7 tests, 106 scan layers, 130 props, clean previews). Keep it; fix these.
- Room splits are too regular: the family house top view is a 3x2 grid of equal boxes. Use a real plan grammar:
  public zone at the entry (living/kitchen open plan), private zone at the back (bedrooms off a short hall),
  wet rooms (bath, kitchen) sharing a plumbing wall, room sizes by type (bath 2x2..2x3, bedroom 3x3..4x4, living
  biggest), corridors only where needed, irregular widths. Same idea for every type.
- Bathrooms: toilet + shower/tub + basin, mirror; kitchens: counters along walls in L/U, stove + sink + fridge.
- State must read at a glance: looted = drawers open, furniture knocked over/moved, broken items, scattered loot
  debris; abandoned = dust, plants creeping in, water stains; ruins hand-off: accept a "damaged walls/roof" mask
  from the ruins module (tools: ruins RuinGen) and leave broken rooms partly empty.
- Answers: 1) yes, per-wing sub-footprints for huge landmarks with shared plotId seeds; 2) yes, per-level cellMask;
  3) keep TC_18 placeholders.
- Lighting: ceiling/wall lights per room by type (the Unreal side needs light points: position, colour temp, lumens).
- Previews: use real scan colours for floors and walls (download 1K diffuse of your chosen Poly Haven sets;
  dl.polyhaven.org works here), plus one eye-level shot inside a room. Make `out/previews/pass1_vs_pass2.jpg`.
  Update REPORT.md.
