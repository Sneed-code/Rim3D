# Squads: the RTS command layer

sneed, 2026-12-21: "when activated you can command much larger groups like squads etc to give them general goals ie
attack move from A to B but they still preserve intelligent behaviour helping team mates taking cover etc. they're not
like sc2 units that fight to the death, they have common sense whether defending or attacking (defenders retreat,
attackers take cover). it still uses the core pawn mechanics and game." It will need a lot of tweaking: every number is in
`data/defs/Rules/SquadRules.json`.

Sim: `Public/ColonySim/Squads.h`, `Private/Squads.cpp`, command `SquadCommand`, save section `squads`. Unreal:
`game/Source/Rim3D/OrdersSquads.cpp` (+ small hooks in `OrdersSubsystem.cpp`). Tests: `Tests/SquadTests.cpp`.
All ours: RimWorld has no squads. The gaps it closes are from the "Check pawn AI for big RTS battles" review (12-21).

## What it is

A layer **on top of** the fighter AI (`fighters.md`, `team-play.md`), switched on and off with the **Squads on / off**
button beside the Draft button (`startOn` in the rules for a new game). Off, nothing here runs and the game is exactly as
before. Turning it off lets every squad go.

A squad never fights for its members. Every member stays an ordinary fighter: it picks targets, takes cover, steps out to
shoot, flanks, suppresses, pushes, helps a friend in melee, falls back hurt or shaken, throws grenades. The squad only sets
four fields on each member's `Fighter` at each think (every `thinkEvery` steps):

| Field | What the squad puts there |
|---|---|
| `anchor` | the member's place in the formation (moves along with the squad) |
| `leash` | how far from that place it may go while it fights (0 = no limit) |
| `advances` | attack-moving and steady: it closes in to get a shot |
| `retreat` | the squad is falling back: it falls back whatever the odds near it |

## Orders

| Goal | What happens | Leash |
|---|---|---|
| **Move** | march to the cell in formation; members shoot back from where they are but the squad doesn't stop to fight. A right click on the ground does this while the layer is on, for any number of drafted colonists (no more 25-spot limit). | `moveLeash` 3 m |
| **Attack-move** | march to the cell; when any member knows an able enemy seen in the last `contactSeconds`, the squad's middle stops and its members fight; once the enemies are gone it goes on | `attackLeash` 0 (none: sneed's "no 10 m leash") |
| **Hold area** | members spread over the area (radius `holdRadius` 12 m unless the order gives one) facing the way they came (or a given way), and fight from inside it | the area left from their place, at least `holdMinLeash` 4 m |
| **Guard** | members stand in a ring (`guardRing` 4 m, wider for many) round a pawn or building, follow a pawn that walks off (`guardFollow`), fight off whoever comes. If the guarded thing is gone they hold where they are. | `guardLeash` 15 m |
| **Fall back** | back to where the last order was given (its rally point), then hold there | `fallBackLeash` 3 m |
| **Disband** | they leave the squad and stay drafted where they are (the usual drafted 10 m leash) | |

A pawn ordered on its own (the old move order) leaves its squad. An attack order on one enemy (the right-click menu) keeps
it in the squad. The player's colonists are drafted by the order; pawns of another side (tests, battle scenes) must be
fighters already, and a raid's pawns leave their raid.

## Moving together

The squad has a middle that walks toward the target at `pace` (3 m/s; a pawn walks about 4.6) while the members keep up:
when they are on average more than `regroupLag` (6 m) from their places it waits for them. `moveTogether` false sends
everyone straight to their places at the end instead. A member walks again only when its place moved `slotFollow` (2 m).

## Formations

Loose (a spaced blob, each place shifted a little, fixed per place), Line (`lineWidth` 12 wide, more rows behind), Column
(`columnWidth` 2 wide), Wedge (a filled arrowhead), Box (square). `spacing` 2 m, `rowGap` 2 m, Loose is
`looseFactor` 1.6 times wider. The formation faces the way the squad goes. Any number of members: each place is snapped
to the nearest free walkable cell (within `slotSearch` cells) the member can reach, never two on one cell. At the order
each place is taken by the nearest member still without one, so few paths cross. Change formation at any time with the
panel's buttons.

## Morale: common sense, not fight to the death

The squad counts its able members, its losses since the order (`started`), and the able enemies its members know of.

- **Attackers** (Move, Attack-move): at `pinRatio` (1.5) enemies per member, or `pinLost` (25%) down, while in contact,
  the squad is **pinned**: it stops, nobody presses on, they fight from cover. At `breakRatio` (3) or `breakLost` (50%)
  it **falls back** to its rally point.
- **Defenders** (Hold, Guard): at `defendRatio` (2.5) or `defendLost` (40%) it **falls back** to a second line
  `fallBackDistance` (15 m) behind the area, away from the way it faces.
- Fallen back, there and with no contact for `regroupSeconds` (20 s), it steadies and **holds** where it is (losses count
  afresh). The player gives the next order.
- `moraleHysteresis` keeps it from flipping at a threshold. `morale` false turns the squad's own morale off (members still
  fall back one by one as the fighter AI always did).

## Control groups

With the layer on: **Ctrl+1..9** binds the selected colonists to that number, **1..9** selects them (the numpad's 1-3 keep
the game speed; the top row's 1-3 are control groups while the layer is on). Saved with the game.

## The panel

With the layer on and colonists selected, a box above the bottom bar on the right: the squad's goal and mood, how many are
on their feet and how many enemies they see; buttons Attack-move, Move, Hold area, Guard (each arms a click on the map;
Esc or a right click drops it), Fall back, Disband; and the formation buttons.

## Crowd fight brain

Big fights cost about the square of the head count (every fighter checks every other one). Measured on the cloud box with
the skipped bench test (`SQUAD_CROWD_SIDE=200 ./build/colonysim_tests -tc="Squads: crowd cost*" --no-skip`), riflemen and
swordsmen, everyone kept alive:

| per side | before | after (2026-12-21) |
|---|---|---|
| 100 | 8.7 ms a step | 4.4 ms |
| 200 | 32 ms a step | 13.5 ms |

A step has 33 ms at 1x, so 200 a side went from unplayable to about 40% of one core. The fixes change no decision (the
same plans and sight checks happen; old replays play the same):

- **Shot lines** (`CombatSystem::trace`): the cheap "is this pawn anywhere near the line" test runs first, with the biggest
  hitbox any body has, before the per-pawn lookups.
- **Friendly fire checks** (`FighterSystem::friendInLine`): its nine traces share one cull of the crowd (only pawns near
  the line are tested), instead of each trace looking at every pawn on the map.
- **Melee reach** (`MeleeSystem::reachBound`): a fighter skips everyone farther than its longest possible reach before
  the exact per-pair check.
- **Body size and "has clips"**: looked up once per race, not per pair per step.

More speed since, armies that stood still, and squads on an attack-move now suppressing, flanking and pushing: `big-battles.md`. Above the squads, a commander for whole armies and raids:
`commander.md`.

Still open for thousands of pawns: far-away bodies with a cheaper brain (plan less often), and a spatial grid for sight.

## Not done yet (next steps)

- Danger-aware paths (pawns still walk the shortest way under fire), big-picture enemy AI using squads, friendly
  factions, and cheap far-away bodies for hundreds of pawns are separate tasks (see the RTS review).
- No drawn formation preview or squad markers yet beyond the usual order rings.
- The middle moves in a straight line toward the target; members path round walls on their own, so a formation bends
  round big obstacles rather than keeping its shape.
