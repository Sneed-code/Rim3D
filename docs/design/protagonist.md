# The protagonist: walking a colonist yourself

Code: sim side `ColonySim/Commands.h` (`ControlPawnCommand`, `DirectMoveCommand`), `Things.h`
(`PlayerControl`), `Sim.cpp`, `MovementSystem.cpp`; Unreal side `game/Source/Rim3D/ProtagonistPawn.*`,
`ProtagonistSubsystem.*`. Tests: `Tests/ControlTests.cpp` and the smoke test `protagonist`
(`tools/smoke.ps1 -Test protagonist`). Task U9.

In direct mode the player walks one colonist, the protagonist to start with, in first or third
person. One key (Tab) switches between that and the overseer view. In the overseer view the colonist
goes back to the sim's own routines.

## Who owns what

**The sim decides, Unreal shows.** The colonist is a normal sim pawn all the time. What changes in
direct mode is who moves it.

| | Does |
| --- | --- |
| Sim | owns the position, keeps the pawn out of walls, turns the player's request into movement and a velocity in the snapshot, saves and replays all of it |
| `AProtagonistPawn` | the camera body: reads WASD and the mouse, keeps a local copy of the position, moves it against the sim's walls each frame |
| `UProtagonistSubsystem` | tells the sim who is controlled, sends the position every step, switches views, draws the HUD |
| `USimPawnSubsystem` | draws the colonist exactly like every other pawn: from the sim's snapshot, motion matched (it is the nearest to the camera, so it gets full detail) |

So the body you see is the sim's pawn, not a second character: it follows the same blend between
snapshots, plays the same animations (the Game Animation Sample mannequin, or a MetaHuman with
`Pawns.MetaHumans 1`) and is animated from the velocity the sim reports.

## The two commands

- `ControlPawnCommand{pawn}`: the player takes over `pawn`. Only a living colonist on the map (one
  that works, so it has a `Worker`). Its job ends (`JobSystem::interrupt`: reservations let go,
  what it carries put down, a `JobEnded` event "interrupted: taken over by the player"). Taking a
  second colonist lets the first go where it stands, and its job system takes over again. `kNoEntity`
  lets go of whoever is controlled. The pawn gets the `PlayerControl` component, its path is
  cleared and it stops. A downed or dead colonist can't be taken over.
- `DirectMoveCommand{pawn, x, y}`: where the body wants to be, in metres. Sent **every sim step**.
  The sim moves the pawn toward it by at most `kDirectMaxStep` (0.5 m a step, 15 m/s at 1x, over
  three times the fastest pawn), tries the whole move, then sliding along one axis, then staying
  (`pawnFitsAt`, the same test the pathfinder's smoothing uses), and sets the pawn's velocity to the
  distance it really moved. A step without a command leaves the velocity at zero. Fails only if the
  pawn is not the controlled one or the numbers are not numbers.

While a pawn has `PlayerControl`, the movement system skips it (the other pawns still steer around
it), and so does the job system (`JobSystem::step` skips it; `orderHaul` refuses it). **Any new think-list
node or system that acts on colonists must skip pawns with `PlayerControl` too.** A controlled colonist who
goes down or dies (F1) is let go by the sim in that step.

Both are logged like every command, so a session with direct play replays exactly (`simrun
--replay`), saves in format 7 and is part of `stateHash`. A `DirectMove` per step is about 3 MB of
command log per game day, as the bridge doc already planned.

## Unreal side

**Moving.** `AProtagonistPawn::Move` runs every frame: the keys give a direction relative to the
camera yaw, the speed is the pawn's own (`stats.moveSpeed` times 30, 4.6 m/s for a human) times the
sim's ground and slope factor (`walkSpeedFactor`, so sand and hills slow you like any pawn), Ctrl
walks at 1.5 m/s, and the velocity eases in and out. The new position is checked with the sim's
`pawnFitsAt` and slides along walls the same way the sim does, so the two agree.

**Once per step** (`USimSubsystem::OnBeforeStep`), the subsystem submits a `DirectMoveCommand` with
that position. **Once per frame** it compares with the snapshot: if the local copy is more than a
metre away from the sim's pawn (a wall appeared, a load, a hitch), the sim's position wins
(`Reconcile`). In the smoke test the two stay within 0.22 m and never needed a correction.

**Speed.** The body moves in real time, so direct mode holds the game at **1x or paused**
(`USimSubsystem::SetMaxSpeed(1)`; the 2 and 3 keys and buttons clamp to 1). Paused, the body
freezes (the sim would not apply its moves anyway) and the view still turns. Leaving direct mode
lifts the cap.

**Camera.** First person (Caps Lock, [first-person.md](first-person.md)): at the eyes of the body as it moves, its head not
drawn. Third person: 3.5 m behind and above a point 1.5 m up, wheel zooms
(1.5 to 8 m), never under the ground. The camera follows the sim's blended position, so it moves
as smoothly as the body.

## Keys

These are the defaults; all are rebindable and the full list is in [controls.md](controls.md).


| Key | Does |
| --- | --- |
| O (overseer view) | take control of the selected colonist, else the protagonist (was Tab until 2026-11-17) |
| O (direct mode) | back to the overseer view, centred on the colonist, which is selected |
| W A S D | walk, relative to where the camera looks; Ctrl for a slow walk |
| mouse | look (yaw and pitch, up to 80 degrees); `Protagonist.MouseTurn` (0.7 default, about 0.05 degrees a mouse count) sets how fast |
| wheel | third person distance |
| V | first and third person |
| Y | take over the colonist under the crosshair (within 25 m; was T) |
| Space, 1 | pause, 1x (2 and 3 stay at 1x) |
| F5, F9, F8, F7 | the bridge's keys (F5 quicksave, F9 quickload); a save made in direct mode puts you back in direct mode when you load it |
| N, F on a bed | sleep the night away, 18:00 to 6:00 (W A S D, N or Esc: get up) |
| B | the build screen over this view ([handson.md](handson.md) "The build screen") |

**The screen** (sneed 2026-11-25): the clock and date flush in the top right corner (where the overseer view has its
clock), who you are bottom left, the crosshair, what F would do bottom middle with any weapon box under it (no box for
bare fists), an item's pick-up key over the item itself. No "F1 keys" box: F1 (or Menu > Settings > Key list) still
shows the key list bottom right.

The overseer's inspect panel also has a **Take control (O)** button for a selected colonist. The
console has `Protagonist.Enter` and `Protagonist.Exit`. The game starts in direct mode with `-Direct`
(use `-SimScenario=Crashlanded` so there is a protagonist; without a scenario the sim has no
colonists and the game says so in the log).

## Smoke test `protagonist` (about 30 s)

On a 128 m flat map with the Crashlanded start and a wall def added to a copy of `data/` (the real
data has no buildings yet):

1. `overseer_view`: the overseer is active, nobody is controlled, the cap is 3x.
2. `direct_possess`: Tab takes the selected protagonist; aiming at another colonist and pressing T
   takes it over; taking the protagonist back lets the other one go (it stands still); three
   `ControlPawn` commands are logged.
3. `direct_walk_third_person`: holds W for 5 s: at least 12 m, 3 to 5 m/s in the snapshot, the
   local position within a metre of the sim and at most 2 corrections, the drawn pawn within 60 cm
   of the sim, full motion matching in 90% of frames, the camera at least 2 m away, the game held
   at 1x, the HUD drew.
4. `direct_wall`: a wall across the way; the colonist stops short of it (never inside, in the sim
   or locally), then slides along it for at least 2 m.
5. `direct_first_person`: the camera is at the head and the body is hidden.
6. `direct_pause_and_speed`: paused, the body does not move; pressing 3 gives 1x; the body shows
   again after leaving first person.
7. `direct_save_and_load`: a save made in direct mode, loaded from the overseer view, puts the
   player back in direct mode on the same colonist.
8. `back_to_overseer`: Tab leaves direct mode; the sim lets the colonist go; the colonist is
   selected and visible; the cap is lifted; the whole session (about 600 commands) replays to the
   same state hash.

The keyboard and mouse themselves are not covered (the test drives the same methods); a person has
to try W A S D, the mouse and Tab once.

## Not done here

- **Facing and strafing.** The body turns toward where it walks, so walking backwards turns the
  character around, and aiming does not turn it. Strafe and backpedal animations need the
  sample's aiming databases and a facing in the snapshot (U11 needs both for shooting).
- **Camera against walls.** The third person camera only avoids the ground. Walls are debug boxes
  until U4; it can see through them for now.
- **Stairs, jumping, crouching, sprinting.** None of them (no levels in Stage 1, no sim state for
  stance). The slow walk is a key, not a sim state.
- **Hands-on work** (chop, mine, build, pick up) is U10, done ([handson.md](handson.md)); shooting is U11. Both use what is here:
  the controlled pawn, its position and the crosshair.
- **Pawns in the way.** Other pawns steer around the player, but the player walks through them
  (`DirectMove` checks walls only).
- **Injuries do not slow the player.** Pawns slow down when hurt (the Moving capacity), but direct
  control walks at full speed; the sim only caps a step at 0.5 m. Needs the capacity in the snapshot.
- **Colonists that fall asleep or are drafted while controlled.** Sleep and drafting don't exist yet
  (C6, F4). A controlled colonist who goes down or dies is let go by the sim, and the game returns
  to the overseer view (also if the thing stops existing).

## Mind rules: mood never takes the protagonist from the player

The protagonist is *your* character; colonists and other pawns are people with minds of their own.
**The protagonist has no mood and no recreation need** (sneed, 2026-11-15), and is immune to
psychological effects. The `Mood` and `Joy` components stay (other systems read them), but every step
the mood is held at the base level with no thoughts, memories or bands (so no psychic drone or soothe,
no insult or lovin thoughts, no inspirations), and recreation, comfort and outdoors are held full, so
nothing sends them to play; a Joy hour in their schedule is a free hour. The snapshot gives -1 for their
mood, joy, comfort, outdoors and beauty need, so the UI shows none. **No rest need either** (sneed, 2026-11-16): rest
is held full and shown as -1, and sleeping only passes the night (F on a bed or N, [needs.md](needs.md) "The protagonist
sleeps the night away"). Food, health and temperature
are still needs. Nothing takes control away either:

- no mental breaks (C19): the natural roll skips them and `StartMentalBreakCommand` fails;
- no social fights: an insult or a jealous rage never starts a fistfight with them;
- no panic when burning while the player steers (a steered pawn is already skipped by the job system and
  the break system, so the panic run never touches them). In the overseer view, when the sim runs the
  protagonist, they panic and run for water like any colonist, because standing still in a fire kills them
  (a first version exempted them there and a seed-42 colony burned a protagonist to death);
- no refusing orders and no AI-driven behaviour overrides (none exist for colonists today; any new
  one must ask the rule below).

All of it is one function, `mindIsPlayersOwn(registry, pawn)` in `ColonySim/Protagonist.h`
(true for a `Colonist` with `protagonist` set). Any new system that could override a pawn's
choices (berserk, fire-starting spree, jealousy, prisoner-style behaviour) must ask it first. To
change the rule later, for example "exempt only while the player is steering" (`PlayerControl`),
change that function.

## Death

Protagonist death is game over, shown the Elden Ring way (sneed, 2026-11-23). Code: `UProtagonistSubsystem`
(`BeginDeathScreen`, `TickDeathScreen`, `DrawDeathScreen`, `LeaveDeathScreen`), the sim rule in `Health.cpp`.

**Downed counts as dead.** The protagonist is never downed by the body zones (a leg or the torso under a quarter does
not down it; it dies when its zones have lost 100 hit points). Knocked out is different: with the head under a quarter
or under 1000 of 3000 blood the protagonist **dies instead** (`DeathCause::Wounds` for the head, `BloodLoss` for blood),
and on a body without zones one who would be downed by pain or a capacity dies the same way. The rule flag is
`zones.protagonistDownedDies` in `data/defs/Rules/Rules.json` (true); a later quest that needs the protagonist to be
knocked out sets it false. Sleeping is not unconsciousness here (`SleepCommand` is a job, not a health state), so a
sleeping protagonist is untouched. Tests: `Tests/BodyZoneTests.cpp` ("Protagonist: ...").

**The screen.** When the controlled protagonist's `PawnDied` arrives, the player no longer goes back to the overseer
view. The camera stays on the body (the body is frozen: no walking, jumping, aiming, mode keys; the mouse still turns
the camera). Then, all times in real seconds:

- the world runs at a fifth of its speed (`SetGlobalTimeDilation 0.2`; the sim ticks on world time, so it slows to 0.2x
  too, and no separate sim time scale is added or the two would multiply);
- the colour drains to grey over 1.5 s (the camera's own post process, `ColorSaturation`);
- over 1 s a dark band fades in across the middle with a big, widely spaced dark red YOU DIED (the engine has only the
  sans UI font, so there is no serif; weight and glow come from drawing each letter a few times);
- the cue `Player_Died` plays once, heard everywhere (not spatial) and ignoring the time dilation;
- after 2 s a small prompt: "Space: load last save" (or "Space: back to the title" with no save at all), and "Esc: menu".
  Space loads the newest `.save` by file time among `quicksave`, `autosave-N` and manual saves
  (`USimSubsystem::FindNewestSaveSlot`). With no save it opens the title (the main menu; in a debug scene, the scene's
  way back to the title). Esc opens the main menu at any time (settings, load, quit work while dead).
- nothing saves while the screen is up (autosave and F5), so the newest save is always a living one.

Time, colour and the overlay go back to normal as soon as a game loads (Space or the menu's Load) or the screen
closes. Design choice: only the protagonist gets this; another colonist you took over and who dies still sends you back
to the overview.

**Sound TODO.** `Player_Died` has no recording yet: it plays a low 55 Hz tone (`data/defs/SoundCues/Cues.json`). It wants a
dark, low piano chord or horror piano sting: add a CC0 row to `assets/sound_freesound.json` with a real Freesound id and
name it for `Player_Died` in `assets/sound_picks.json` (a note there marks it).

