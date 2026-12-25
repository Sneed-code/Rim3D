# Remnant clusters, and machines out of the sky

sneed 2026-12-23: mech clusters with atmospheric entry that looks good, made by rules, and what enemy machines still lack.
Numbers from the RimWorld wiki (Mechanoid cluster and its buildings' pages, checked 2026-12-23); ours are marked `ours` in the data.

## What a cluster is

`RemnantCluster` (narrator, from 400 points). `planCluster` (MechClusters.h) lays one out from rules, no hand-made layouts:

- 55% of the points buy machines, 45% buildings. Which buildings: every def with a `warCluster` block, by its `role`, `cost`,
  `weight`, `most` and `minPoints`. A new building needs only that block.
- Causers in the middle, then the inner buildings, machines asleep in files on two to four spokes, turrets on the rim behind
  low walls, one thing that wakes it, lamps.
- It lands 40 to 110 m from the colony on ground it can use, piece by piece, 9 to 26 steps apart.

| Role | What it does |
|---|---|
| causer | works on the whole map from the start: smoke, dark, weather, toxic fallout, temperature, resonance drone or suppression, blackout, dying plants |
| turret | charge, inferno, mini-slugger: awake with the cluster; below 20% health may blow up |
| mortar | shells the colony every two minutes, asleep or not |
| shield | low stops bullets, high stops shells; an EMP takes them down |
| assembler | a machine a day, four at most |
| capsule, beacon | machines inside; more called down, when it wakes |
| proximity, countdown | wake it: somebody within 12.9 m, or after half a day to 14 days |
| power | an unstable cell: goes up when it is hurt |

It sleeps until it is hurt, somebody trips it or its time is up. Awake it holds its ground; below half its strength its machines
go for the colony. Everything beaten: +4 mood for ten days. A sleeping machine is nobody's target and sets off no alarm.

`RemnantSkyRaid` (half of `RemnantRaid`s) drops machines on the colony on the same path. Dev: threat window, or `StartThreatCommand`.

## The fall

The sim knows only the step a piece lands (`Snapshot.skyFalls`, event `SkyFallLanded`, `amount` = metres from its middle to its
edge). `SkyFallPath.h` says where to draw it: all of one cluster from one quarter of the sky, on a slant that steepens, near
orbital speed at 70 km high eight seconds out, 85 m/s drawn at the ground. Its `speedMps` and `altitudeM` go to `UEntryFxSubsystem`,
which gives heat, shock, wake and smoke by the piece's own size (`entry-fx.md`). So the fireball burns high up, goes out about 350 m
away, and the piece comes down dark, glowing underneath and smoking. Walls that `ride` come down with the turret before them.

`USkyFallSubsystem` draws it with the thing's own model; machines brake and land on their feet. The blow: earth thrown up, dust,
scorch, shake and sound by its size. Cargo pods (`LettersSubsystem`) use the same path. It also draws what a standing cluster shows:
shield domes and, from `warCluster.fx`, plumes (`puffsPerSecond`, `width`, `tint`) and arcs (`arcsPerSecond`).

## The models

`tools/clusters/`, one family: burnt heat-shield foot on splayed legs, dark plates bolted over a black frame, hoses, gills, a cold
ring of light. Seven shared sheets (`RC_*`), soot licking up from the foot. All in the cloud:

    python3 tools/robotics/fetch_scans.py <scans>                    CC0 scans
    python3 tools/clusters/make_textures.py <scans> <tex>            shared sheets
    python3 -I tools/clusters/export_kit.py <tex> <Rim3D_Codex>      GLBs, RC_Textures; wires defs, solids, codex_art
    python3 -I tools/clusters/show_kit.py ...  fall_preview.py ...   previews

The finished files must be in `Rim3D_Codex` on the PC before the art step `codex-models` runs (project storage `r1vdkm/`).

## The landing

`UBlastFxSubsystem::SpawnLanding`, dust of the ground it strikes (soil, sand, stone, mud), in three parts so it never reads as a
ring of puffs: dark earth in seven uneven tongues, stronger ahead of the way it came; a low skirt born over a third of a second,
small fast lumps in front and big slow ones behind, that the air stops within a second; a few thin billows that stand over the
place and leave with the wind. The heat still in the piece lights the first moments. `fall_preview.py` `landing_dust` has the
same numbers.

## Colour

sneed 2026-12-23: whitish, not like the colony's things. Off-white shell with dark primer showing where it is chipped and heat
stains low down (`make_textures.py`), red watch lights. One rule dresses every plate (`dress()` in `pieces.py`): a groove, a
vent, a lid, a junction box, ribs, a grab rail, screws or a tag, no two neighbours alike.

## What enemy machines still lack against RimWorld

Done: clusters and all their buildings, sleeping machines, drops from the sky, the centroid's three guns (`race.weapons`), and in
`mech-moves.md` the last five machines, their commanders' attacks and the special moves.

## Shapes and surfaces (the third round)

sneed: "id want to avoid simple shapes", "not everthing has to be dirty but fine grain etc is needed. dirt should be a wear etc thing".

- **No bare cone, pyramid, box, flat clamp or flat glowing disc.** The shared parts do it: in `tools/remnant_mechs/war.py` `fin`
  (bolted shoe, curved blade, steel edges, lapped plate, ribs), `claw` (hot clamp: lug, pin, ram, split cover, forked nose), `mouth`
  (tiles, coils, vanes, cracked heart, curved grating), `lid`, `pad_foot`, `plate_on`; in `tools/clusters/pieces.py` `fin`, `lapped`,
  `strakes`, `collar`, `hearth`. Use them before drawing a new shape.
- **Glow is never one colour.** Mechs: `M.heat = [(surface, middle, reach)]`, hottest in the middle, breaking up into a dull red
  crust. Clusters: `ember()` for burning things and `lit()` for tubes and slits in `make_textures.py`.
- **Clean coat first, wear on top.** `M.wear` (0 to 1, default .35, or the environment's `WEAR`) and `M.mud` lay chips at edges, feet
  and vents, a few hits, grease in corners and mud on the feet. At 0 the machine is new and must still look good: every loose piece
  has its own tone and gloss, and the coat has a scan's grain. The cluster sheets take the same `WEAR`.
- **Close-up grain** comes from the game itself (branch g39irc); previews lay it with `tools/worker_mechs/grain.py`.
- `tools/check_surfaces.py` (g39irc) must pass: no plain part over a third of a model, no missing map, 100 pixels a metre at least.
