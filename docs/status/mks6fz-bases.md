# Combined branch 4 of 5, bases: robotics facility, robots and drones, base wear, storms, jungle sounds (2026-12-22)

In it: `hiry0r` (robotics facility, build stages; holds `pihk7g` big bases), `tzogm3` (guard robots, gun drones), `ce4ogk-looks`
(entry effects `n2t2mo`, wet ground `lg7ley`, mech sounds `fyqkme`), `bff9x8` (base wear), `v0w131` (storms and sky), `w3hol8` (jungle
sounds). Needs `war`.

- **Files for the PC first** (project files): `hiry0r/kit` (`cat kit.tar.* | tar x`, then `tar x` of `buildsite.tar`) to `Rim3D_Codex`;
  `tzogm3/models` and `tzogm3/sounds` to `Rim3D_Codex\_claude_robots`. New art steps: `robot-models`, `robot-art`, `wear-textures`
  (downloads), `building-detail`, `build-look`; `fight-materials`, `terrain-textures`, `terrain-materials` and `wet-look` run again. The
  last one patches every building material, so expect one long shader build.
- **Smokes:** load, animals, buildings, holes, walls, bigbase, levels, fire, newgame, aircraft. **By hand: `sky`** (no rule picks it; it
  proves puddles and the storm front), `starport`, `sound`.
- **Merged on purpose:** two different "mud" pictures had one name; the scanned wet mud of `lg7ley` stayed. All saved graphics
  options of the four branches are kept.
- Not made: an automatic smoke for the robots and for the robotics facility's bay door.

These combined branches replace the separate ones: open no PR from a branch named here. Each group holds the one before
it, so they go in one at a time in this order: PR 723, `colony`, `story`, `war`, `bases`, `land` (all named
`claude/project-thread-mks6fz-<group>`). The original branches are untouched; every merge is a merge commit, so git knows
they are in. **Nothing here has been compiled or seen in Unreal.**

## Ready for its test (2026-12-23)

- **Kept art:** `codex-models` (about 10 min) now has a cache, so a retest or the game update copies it back. The other long steps
  can't have one: `docs/setup/update.md`, "What must not get cacheDirs".
- **Smokes that never ran on the PC** (`profile quests bigbase allies devtravel screens binders`): their sim steps were played in the
  cloud. `binders` would have failed twice and is fixed: raising a mech needs steel in a storage zone, and frenzy needs half of all
  focus. In all seven a frozen frame now uses up at most 0.1 s of a phase (`MaxPhaseStep`), and four phases wait up to a minute for
  what they check (`FPhase::Ready`): the portrait, the small map's picture, the wear upload, the friends' marks.

## Second PC run (2026-12-23, 7:31pm): 20 of 26 smokes passed, the other six fixed

- **All plants were drawn plain (trees white, bushes black), also before this branch:** the engine allows a material two parameter
  collections, and the plant materials read three (wind, shuttle downwash, wet look). The downwash now lives in `MPC_Wind`, and the
  `wet-look` step fails when any material reads more than two. No smoke had noticed: look at the pictures.
- `animals`: the breacher mech had no idle hum (`assets/mech_sounds.json`).
- `fire`: counted lights that were only fading out (`LightSlot::leaving` tells them apart now).
- `breakage`: kits with chunks of their own (`visual.chunkMeshes`) break into those, and roof pieces have no hit points: neither
  breaks as a pre-broken model.
- `profile`: a scope fits rifles only; the revolver gets a long barrel.
- `allies`: the Factions window belongs to the view from above. `devtravel`: measured the camera, not the body.

## Third PC run (2026-12-24, 11:56am): all but two of the smokes passed, both fixed

- **`walls`: shot walls showed no holes for more than 14 seconds.** Cutting a wall into its breakable pieces takes 10 to 20 ms, but the
  job waited in the engine's shared worker pool, behind long distance field builds. It now runs on a short thread of its own (at most
  four at once), so holes open at once in the game too. (Inferred: every other step runs each sim step; the log of that run is gone.)
- **`mechs`: the Disruptor lay on its side but read as standing.** The tilt was measured with its bone's own Z axis, which may point
  along the ground: rolling about it changed nothing. It is now measured with what was straight up when the machine died. A wreck
  that still stands gets a fourth push at 6 s.

## Fourth PC run (2026-12-24, 2:44pm): `walls` passes; `newgame`, `mechs` and `parkour` failed, all three fixed

The PC was short of memory, so frames froze for seconds. That showed three places where the picture did not keep up with the sim,
which can happen to a player too.

- **`newgame`: crash inside the engine's hair code.** A hairstyle was swapped off and unloaded while the engine was still fetching its
  strands. Grooms now stay loaded for 60 s after a load or a swap (`StrandHairHold`; the same guard as PR 652's 7e000642f, plus the
  MetaHuman grooms in `SetGroom`). Keep one copy when 652 is merged.
- **`mechs`, strikes:** the clip ran by the frame's length, so a long frame carried the blade past its blow 0.25 s before the sim's hit.
  It is now moved by the sim's time to the hit. The smoke compares the clip's time left with the sim's time left.
- **`mechs`, Disruptor:** three legs gone, its hull still propped on what was left. From the third push on, legs that still carry it
  tear off, and a hull that itself touches the ground (by its shape, not its bounds) counts as fallen. (Inferred from the log and
  the picture, not yet seen on the PC; the log line `WreckCollapse` now says how high the hull is.)
- **`parkour`: a foot 9 cm in the wall.** After a hitch the sim does several steps in one short frame, and the correction that keeps
  the feet out was eased by that frame's length. It now goes by the climb's own time.
- **Freezes of 30 to 80 s in six smokes:** the engine complains once a run that a mesh's ray tracing data was evicted (older than this
  branch: PRs 638, 644, 652 and 665 have it too), then packs a crash report. Smokes now run with `-nocrashreports`; the complaint
  and its call stack stay in the log.
