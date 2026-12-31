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

## Flurry of blows

sneed 2026-12-31: punch, punch, kick, punch, high kick in 1.1 s with bare hands, 20 focus, 20 s; kicks 1.5 times a punch; it follows whoever it is for.
Slot 32, bar place 34 (Num +). Code: `MartialHands.cpp`. Numbers: `Flurry` in Abilities.json; the blows' moments and reach in `Rules/FlurryRules.json`,
which `tools/melee/flurry.py` measures on the clip and writes (never by hand).

- The clip `Motion_Flurry` is put together from recorded karate and boxing takes (CMU, free). Its root stays put: **the sim moves the body**, so that each
  blow lands at arm's or leg's length: after someone who gives way, no farther for someone who stands, never closer than both bodies' radius. Each blow pushes them by weight (`Push.h`).
- **One flowing combination** (sneed 2026-12-31): the takes give the legs; `whole()` in flurry.py lays hips, shoulders, lean and fists over them, so that every punch is
  driven from the floor, the arm is right out as it lands, and the next blow is on its way while the last one goes back. The arm on the kicking side swings down behind the leg.
- Whoever is struck covers up (`cast::Kind::Cover`): forearms before face and ribs, beaten down by the last punch so that the head is open for the kick. With something in
  their hands they don't. Either way their arms give way to whoever strikes them (`ASimPawnActor::UpdateUnclip`).
- The player's own keys still walk at `pace` (half) of a run on top. A dodge, or the key again, breaks it off. Without a target it goes where they look.
- The last kick goes to the head: `cast::Rig::kick` lifts or lowers the leg to `MartialView::kick` over the last 0.17 s; no higher than the leg can go on a giant.
- Weapons are away while it lasts (`handsAway`, drawn by `CombatSystem::handsFree`); a weapon with `"fistWeapon": 1` stays on and its damage is used.
- **Steady**: ordinary staggers do nothing to them (`CombatSystem::setSteady`). What moves a body (a blast, a car, a charge, being thrown: `HitFrom::moves`) still does.

## Guard

sneed 2026-12-31: 10 focus, 12 s; a light green wall that takes up to 100 damage for 2 s, only from the side they face; they turn but can't walk.
Slot 33, bar place 35 (Pause). Numbers: `Guard` in Abilities.json (`holds`, `arc` 60 degrees to each side, `turn` 300 degrees a second: ours).

- Shots, blades, blasts, fire breath and thrown bodies are asked for at the wall (`guardAcross`, `pastGuard`). More than is left: the rest goes through and the wall is gone.
- Drawn by the one force field kit ([field-bubble.md](field-bubble.md) "A wall"), the arms by `cast::Kind::Ward`; each hit goes through the arms into the back.
- **The AI** (`GuardSense.h`, one pure function for any fighter that knows the move; `SimGuard.cpp` tells it what comes): shots and grenades on their way,
  guns aimed at them, blows being wound up, blasts, cars and bodies, each with its moment and its hurt. It guards when enough of that comes from one side and it can't step aside
  (held by roots, no stamina, a wall behind, several at once in front) or stepping aside would hurt more. It faces the worst of it, and lets go when nothing comes.
  Never against what the wall can't stop, or when most comes from behind.
- Nobody knows it by default. Developer menu, Abilities: "Every fighter knows the guard".

## Adding a move

A def with `kind`, `move` and `focus`; a kind in `AbilityKind`; its branch in `MartialSystem::start` and `stepOne`; its key in `KeyBindings` and place on the bar.
Its numbers appear in the master menu by themselves.
