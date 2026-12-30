# Martial arts: focus, dash, heroic leap, whirlwind, steel wind strike

sneed, 2026-12-29. Moves done with a melee weapon in the hands. They cost **focus**, a pool of its own beside mana and stamina.
Sim: `Martial.h/.cpp`. Numbers: the four defs in `data/defs/Abilities/Abilities.json` (`move`), `Rules/MartialRules.json`. All of them can be changed
in the game ([ability-tuning.md](ability-tuning.md)). What happens when a body runs into something: [pushing.md](pushing.md).

**Focus**: 100 when full, 1.5 a second back, 3 more for each ordinary blow that lands (ours). Kept by `AbilitySystem` with the waits and charges.
The older talent `FocusedAim` (slow time while aiming) has nothing to do with it; it is shown as "steady hand".

| Move | Key | Focus | What it does | From sneed / ours |
|---|---|---|---|---|
| Dash | Num 1 | 10, two charges, each back after 15 s | The weapon's thrust, 6.6 m in 0.4 s, through whoever and whatever gives way; each of them is struck once. The air it drags along blows loose things aside (`wind`, `wake`: 7 m/s for a kilogram, 1.6 m to each side) | cost, charges, wait, three times a thrust's 2.2 m / speed, damage |
| Heroic leap | Num 2 (hold to see where, let go) | 20 | Up and down on them, 11 m at most, 3.5 m up; a blow, and a shove by weight for everybody within 3.5 m, landed in a deep crouch and up again in 0.55 s; a wave of air goes on to 7 m (the `air` block, a front of [Surge.h](abilities.md)), staggers people, blows things about and breaks panes | cost, shorter than the jetpack / distances |
| Whirlwind | Num 3 | 30 | Nine times round in 3 s while walking, every turn a blow to everyone in reach; two-handed weapons only | 3 s, two-handed, blows / cost, turns, pace |
| Steel wind strike | Num 0 (hold to see whom, let go) | 50 | From one enemy to the next within 12 m, five at most, never through a wall | cost, five, blockable, harder on poise / range, speed |

- A steel wind strike can be parried and dodged, but a parry wins nothing by it: no reeling, no counter (`MoveBlow::noAnswer`, switch `noAnswerMoves` in ParryRules).
- Every blow is an ordinary one of the weapon (`MeleeSystem::moveBlow`): it can be blocked, parried or missed, with more poise harm (`poise`) and more
  guard broken (`guard`).
- **Everything they hit is hit**, walls and goods too, apart from what the two switches spare ([abilities.md](abilities.md) "Friends and buildings").
  With buildings spared a dash stops short of a wall instead of breaking it.
- A move goes through phases: Wind, Go, (Strike), End. `MartialSystem::step` runs before `MeleeSystem`'s. A move carries the body itself (`carries`);
  a whirl leaves the walking to the player at `pace` of a run.
- Something too heavy: the dash is done on the spot against it, or throws them back a little.

## How they look

- The dash plays a straight thrust: a spear's own, else `Motion_DashTwo` or `Motion_DashOne` (`tools/melee/thrust.py`; most weapons' own thrust is a leap with a whole turn in it), held at its blow while the body flies; the strikes use the light and heavy blows.
- The leap has `Motion_LeapTwo` and `Motion_LeapOne` (`tools/melee/landing.py`): a recorded blow from the air, a deep crouch with the weapon at the ground, the stance again.
- **Whirlwind** has a clip of its own, `Motion_Whirlwind`: the feet of a recorded spinning cut under the arms of a wide level cut, made by
  `tools/melee/whirl.py`. It is once round with its turning taken out (`"loop": 1`: the last frame is the first); the sim turns the body, clockwise seen from
  above, so a blow falls where the blade is drawn. `PawnActor::UpdateMotionClip` never plays a looped clip on by itself, it is put at the sim's moment.
  New art file: `Mocap/clean/Whirlwind/Whirlwind.fbx`.
- **Speed blur** (`Feel.MoveBlur`, Settings, "Speed blur in fast moves"): the camera's own motion blur, only while such a move is fast (`MartialView::fast`).
- Films without Unreal: `tools/melee/arts.py` (sim, bodies, limp bodies, blur).

## Adding a move

A def with `kind`, `move` and `focus`; a kind in `AbilityKind`; its branch in `MartialSystem::start` and `stepOne`; its key in `KeyBindings` and place on the bar.
Its numbers appear in the master menu by themselves.
