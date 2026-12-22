# FJ — Forests and jungle beyond ground cover (Neon pass 1)
Read `/work/neon3/_common/COMMON.md` first; it holds the shared rules. Job folder: `/work/neon3/FJ` (write only here).

Goal: real tropical forest and jungle structure on the map, built by rules on top of the terrain work (ground cover,
runoff, slope, horizons in TerrainRules/TerrainDress; plants in `data/defs/Things/Plants.json`, `docs/design/plants.md`,
`data/defs/Biomes/`). Today the map has scattered wild plants plus ground tufts; it must read as layered rainforest,
mangrove, bamboo groves, palm coast, cloud-forest on ranges, clearings, treefall gaps, forest edges.
- Stand rules: canopy / sub-canopy / understorey / ground layers; emergent giants; lianas and vines; epiphytes, mosses,
  bracket fungi on trunks; buttress roots; fallen logs + stumps + leaf litter + deadfall; edge thickets; light gaps
  where a big tree fell (sapling flush); succession age patches; riverbank and swamp species; mangrove at brackish
  water; density by moisture (runoff), slope, aspect (north sunny), altitude, soil fertility, distance to water.
- Two outputs: (a) sim plants: which existing plant defs spawn where and how dense (keep RimWorld plant defs; add new
  tropical plant defs with RimWorld-baseline stats only where needed, list them); (b) cosmetic dressing pieces
  (logs, roots, vines, litter decals, epiphytes, fungi, rocks under canopy) in the terrain_props.json format.
- Textures: forest floor variants (leaf litter dry/wet, mud, moss, roots, needles under pines on ranges) as
  variantGroups, many scans each; bark/leaf atlas sources for the trees (Poly Haven / Megascans plants and bark).
- Paths stay walkable: never block more than RimWorld does; trees are solid trunks (existing rule).
- Budget: 1 km map dressed in < 400 ms; instance counts printed. Code: `colony::forest`, prefix `forestGen`.
