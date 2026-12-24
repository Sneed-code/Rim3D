# The great insect lair

sneed, 2026-12-23: a large pre-built cave complex under the home map, entered by a hole in the ground that goes down into an ant
colony's spread, full of hives and insects, with a queen; a walk from where one lands; a quest. One per game, on the home map only
(`MapSettings::lairRules`, simrun `--lair`, `-SimLair`; new games have it on).

## Shape (sim: `InsectLair`, numbers in `data/defs/Rules/LairRules.json`)

- A crater 5.5 m deep with a raised lip, its tunnel mouth in one side. The start map names the place (area `lair`, (345, 350), 216 m
  from the landing); other maps look for dry open ground 170 to 230 m away.
- Below: about 25 chambers over 120 x 120 m, winding tunnels between them, always deeper to the queen's hall (32 x 24 m, 11 m high).
  Kinds: gate, brood, nursery, den, larder, midden, pocket, queen. The same seed gives the same lair.
- It is a map level of its own, `Map::kDeepLevel` (5). Ground and lair meet at the seam in the mouth: one walks in, no loading.
  Its floor height is its own. Shots and sight pass through the mouth only.

## Life (sim: `LairSystem`)

- Filled when somebody first comes within 45 m: 26 to 64 insects by points (`setPoints`, else 3600) and the queen. Gate and hall have
  guards, dens sleepers, brood chambers tenders. Everyone keeps to their own chamber until they see, hear or feel somebody.
- Nobody hatches in another's body: each kind has a reach (`reachOf`), the queen 7 m, and no eggs or shells lie within it. Big ones
  standing still, and the queen always, are solid: others slide round them (`MovementSystem::setBigBodies`).
- The queen stays within 3 m of the middle of her hall, strikes who comes within 8.5 m, and calls the nest. While she lives and people
  are inside, one more hatches every 40 s up to the first number. When she is dead the nest is cleared.
- Quest hook: `Sim::siteByKey("lair.home")` (found, entered, cleared). Quest text, XP and difficulty belong to the quest system.

## The drawn lair

- `lairMesh` (24 m blocks, 0.4 m voxels): scooped walls; it only ever digs outwards from what one walks in.
- `lairMouthLid`: the earth over the mouth. `lairMouthRocks`: about 30 boulders round and over it, and up every steep bare side.
- `lairPieces`: eggs, cocoons, comb, resin ribs, glow pods, shells, bones, strings, roots from the lair kit
  (`tools/lairkit/lairkit.py`, 30 pieces, art steps `lair-kit-models`, `lair-kit-art`). Hives are the game's own Hive building.
- Unreal: `UInsectLairSubsystem`. Lamps only in the nearest pods (5 to 18 by quality). Console `InsectLair.Enable`, `InsectLair.Lights`.
  Overseer: Page Down from the ground shows the nest once somebody has been in.

## What the hive grows (`lairGrowth`, cosmetic)
The lair must feel alien: over the earth lies a wet, hardened hide, made by rule from the lair's own shape (`LairGrowth.cpp`), so every
lair gets its own and nothing is saved.
- Where: thick round mounds, eggs, combs, wrapped bodies and in the queen's, brood and nursery chambers; it runs out in ropes and fingers
  along the tunnels; none in the first metres behind the mouth. The trodden middle of a floor stays mostly bare earth.
- Shape: a second skin 5 to 35 cm off the wall, in ropes of three sizes; over head height it hangs in folds up to 65 cm. Tendons run from
  wall to ceiling in bunches of 3 to 6, thin torn skins hang between them. Its edge dips under the earth, so there is no lip.
- **It never enters a walker's space**: at most 3 cm on the walked floor, nothing further in than about 20 cm between shin and head.
  A test checks it on the whole lair.
- Slime: each corner knows how wet it is; slime fills the hollows, near mirror-smooth and green-yellow.
- Drawn with M_LairHide and M_LairFilm (`LairHideCommandlet`, art step `lair-hide-art`) from one seamless square of 2.4 m baked by
  `tools/lairkit/hide_tex.py` (art step `lair-hide-tex`: scanned willow bark and leather, plus sinews, veins and pores by rule).
- Sacs of cold green light (`LK_sac_*`, `LairPiece::cold`) sit high on the walls where the hive breeds, against the pods' amber.

Where the hide runs out it is thin and full of earth, so it has no edge; its grain is laid on twice, large and 4.3 times smaller.

## Underfoot (`lairLitter`, cosmetic)

Small pieces of the lair kit, strewn a block at a time by rule from the lair's shape: earth crumbled off the walls (`LK_crumbs`) and
fallen heaps against their foot (`LK_heap`), bits of shed shell where they sleep and eat (`LK_shreds`), slime run together where they
breed (`LK_puddle`), warts of the hide (`LK_warts`), hair roots through the ceiling near the top (`LK_hair`). They lie with the
floor's slope, never in a cell where something stands, low enough to walk over. Seen to 45 m, no shadows.

## Everything breaks

sneed, 12-24: "i assume its all destructible too etc can be mined / damaged". It is, by pick, bullet and blast:

| What | How | What is left |
|---|---|---|
| The nest's earth walls (`Rock_NestEarth`, 400 hit points) | mining mark or pick, blasts, slowly by bullets | a passage with its own floor and ceiling; the earth behind can be dug in turn |
| Eggs, wrapped bodies, combs, resin ribs, shells, bones, strings, glowing pods, wall sacs, roots (`Nest_*`) | the same; a few shots do | the cell is free, a pod's light goes out, combs give jelly |
| Hide, ropes, skins | dug or blasted off, worn by shots (`Map::scar`) | bare earth |
| Dripstone columns in caves (`Rock_CaveColumn`) | the same | open floor |
| Rock faces, ledges and spikes in caves | go with the rock cell behind them, or in a blast | nothing hangs in the air |
| Mountain rock and ore | pick as before; now blasts and, slowly, bullets too | rough stone floor |
| Brood mounds, the queen | as any building or creature | |

Not breakable: the earth round the way in (`kLairStub`; it holds up the crater), earth with less than 4.5 m of roof over the new
floor, the outer edge of the nest, solid wrecks and mine timber.

- A cell's own rule: what leans on a wall falls when the wall behind it is gone (`Mineables::dropUnheld`).
- RimWorld has no such walls, so their hit points are ours. Bombs hurt rock by its building, impassable and wall factors, guns by
  their building factor; rock behind rock is safe.
- The lair's shape is made again from the seed on loading, then dug again from the missing rock records. Save section "caves" keeps
  the scars and says that a save knows of all this; older saves load with everything whole.
- Drawn: `InsectLair::blockVersion` goes up where something changed, and only those 24 m blocks are worked out again, on their own
  threads, skin, hide and litter together; what was there goes in the same frame. Broken pieces shrink to nothing.
- A broken wall is drawn as torn clods, not as the hive's smooth scoops (`lairMeshClod`, where `cutAt` says so), with more rubble under it.
  A wall one cell thick between two diggings stays drawn as a wall (tested).
- By hand: a pick, blade or gun in your own hands finds nest walls, eggs, sacs and columns; `mineable.reachM` is how high each can be hit.
- Marks: Mine works when looking into the nest (Page Down); somebody on the ground walks in to dig.

## The mouth (`lairMouthLid`, `lairMouthRocks`)
One rounded mass of earth, meshed like the lair itself, with the tunnel cut through it; its boulders are each sunk about a third into its
surface and clear of the way in (tested).

## The queen

`tools/insects/queen.py`: our ravager's front 1.9 times larger, and a 5 m brood sac made by rule. The sac keeps hold of the ground in
every clip and rolls onto its new lowest point when the front drops (checked frame by frame: never under the ground).
`tools/insects/surface.py` paints it.

## Previews

`simrun --home --size 1000 --lair-json FILE`, then `tools/lairkit/lair_scene.py` in Blender: what is drawn is what the game draws.
These pictures found faults no test had: guards inside the queen, a square block over the mouth, ribs ending in mid-air.

## What one hears

- Every sound is cut from real insect recordings (`assets/sound_picks.json`, CC0): bees piping inside a hive (a microphone on
  its wall), a hissing cockroach, a swarm of roaches walking. Slowed three to four times they are the queen's size.
- `Queen_Call` with the `queencall` news (heard 220 m off; dull through the earth from above), `Queen_Idle`, `Queen_Hurt`,
  `Queen_Death`. The other insects keep their own.
- Ears inside the lair (`InsectLair::under`) are in a cave: the bed is `Amb_Nest`, not the forest above; rain is dull, the
  echo long. A sound on the ground and ears in the lair, or the other way, are three walls apart, one near the mouth.
- Brood mounds hum (`visual.sound.life`: a building that sounds as long as it stands), heard within 14 m.

## Not done

- Never compiled in Unreal. No smoke test yet, no rain running into the crater. Nobody has listened to the sounds yet: they
  were checked by level and spectrum only.
- The mounds are the ordinary Hive model.
