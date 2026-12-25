# Thrown bodies: the T-rex's grab, run-downs and riders flung off

Things in the air, blows between things and people, and telekinesis use the same law: [abilities.md](abilities.md).

sneed, 2026-12-23: a T-rex that bites, lifts, holds, shakes and flings a pawn; the pawn bounces off solid things and gets up
again; the same for people flung from or hit by vehicles; and whatever hits someone is slowed by their weight. All of it is one
rule in the sim (`Thrown.h`, `ThrowSystem`). RimWorld throws nobody about, so every number is ours (`Rules/ThrowRules`).

What the fall itself does is the one rule of `falls.md`.

## The rule

1. **Something gives a body a speed** (`fling`). A beast's jaws, a bumper, a horse that stops dead. Nothing else is special.
2. **It flies by plain physics**: gravity, and the same swept path as thrown weapons (`CombatSystem::flyBouncing`). A wall,
   rock, tree or closed door stops it: `wallBounce` of the speed comes back, `wallKeep` of the speed along the wall is left.
   The ground gives back `groundBounce`, then holds it by friction (`groundFriction`) until it lies still.
3. **How hard it strikes decides the hurt.** Up to `safeSpeed` (5 m/s) nothing. Above it: `hurtBase` plus `hurtPerMetre` for
   each metre of the fall that ends in that speed, which is parkour's hard landing ([parkour.md](parkour.md)). Every impact counts, so a
   wall and then the ground hurt twice. Furniture it strikes can topple.
4. **Flying into someone** at `knockSpeed` or more bowls them over, and the thrown body loses speed for it by their weight.
5. **It lies there, then gets up**: `restSteps`, more for more damage. Downed or dead bodies fly by the same rule and stay down.

## Whoever hits pays for it

A strike is one push shared by weight. With closing speed `v`, striker `M`, struck `m` and a little spring (`give`):

    struck gets    (1 + give) * v * M / (M + m)
    striker loses  (1 + give) * v * m / (M + m)

Measured at 12 m/s (43 km/h) by the test:

| who hits whom | striker loses | struck flies at | hurt (that run) |
| --- | --- | --- | --- |
| motorcycle, person | 3.1 m/s | 5.3 m/s | 3 |
| buggy, person | 1.3 m/s | 9.1 m/s | 12 |
| armed truck, person | 0.6 m/s | 10.9 m/s | 17 |
| buggy, horse | 4.6 m/s | 6.2 m/s | 5 |

Each person hit costs again, so a crowd stops a car. Under `hitSpeed` (4 m/s) a vehicle only shoves people aside.

- **Vehicles**: `AircraftSystem::checkSpeed` takes the speed off. Enough lost at once is a crash, and an open vehicle's rider goes
  over the bars, whoever sits behind too.
- **Mounts, charging animals, mechs**: anything of `runKg` (150 kg) or more at a run strikes the same way. Its size comes from its
  weight. It keeps the share of its pace it has left (`Checked`) and is back to full within a second.
- **Riders thrown off** keep `riderKeep` of the speed they had.
- **Who isn't hit**: the computer's drivers don't run down their own side; the player's vehicle hits anyone. A
  calm tame animal doesn't bowl over its own colony, and riderless animals don't bowl over each other.

## The grab

Any animal whose def has a `grab` block does this instead of a bite when its prey is in range. Steps are counted from the start of its clip,
and are the clip's own moments (30 a second).

| steps (T-rex) | what happens |
| --- | --- |
| 0 to 14 | aims: turns with the prey, steps up to them |
| 14 to 28 | committed: the head comes down on its side, jaws to either side of the body. Rolling or walking away now makes it close on air |
| 28 | `closeStep`: whoever is within `catchRadius` of the jaws is held and bitten (`bite`) |
| 28 to 110 | lifts them to about 5 m; the teeth go in again at each jerk of the head (`shakes`, `shakeDamage`) |
| 110 | `flingStep`: opens, and throws at `flingSpeed`, `flingUp`, `flingLeft` degrees (for a body of `catchKg`; heavier flies slower), plus the head's own swing |
| 137 | done; `cooldown` before the next |

**The bite is a melee blow** (sneed 2026-12-23), not a rule of its own: as strong as its teeth are in a fight (45, on the
trunk), the shakes 6 each on the trunk, an arm or a leg, all through armour (`penetration`: 45 times RimWorld's 0.015) and
`HealthSystem::applyHit`, with a `MeleeHit` event. So wounds, bleeding, blood, sound, worn armour and torn-off limbs come from
the rules every blow has.

**Killed or torn apart in the jaws, nobody is thrown.** What is left falls with at most 3 m/s of the jaws' own swing; a body
burst into pieces leaves nothing to drop. The grip ends the same way when the beast is killed, stunned, knocked down or hurt by
`letGo`, or the prey is gone. The beast is then free at once for whatever it does next.

`track` is in the beast's own ahead, left and up. The map's y runs to the RIGHT of its x (Unreal draws it so), so left of the way it
faces is `(facingY, -facingX)`. The held pawn's place is `track`, so what the sim hits and what is
drawn are the same place. Nothing over `maxKg`, nobody riding. The grab is saved half way (section `thrown`).

Measured: held 82 steps, up to 4.9 m, thrown 12 m, about 80 damage in all in the open to someone without armour.

**Monsters that grab** (sneed 2026-12-25): a `race.hunter` with a `grab` block does the same (`FighterSystem::startGrab`). With `keep` it doesn't throw: from
`flingStep` on it has them aboard (`ThrowSystem::aboard`) and runs for the nearest way out of the map. They count as carried off (`Kidnapped`, the usual alarm and rescue);
at the edge they are gone like anybody a raider carried off. Killing it, stunning it or hurting it by `letGo` puts them down. The protagonist is never kept, only thrown.

## On screen

- `ASimAnimalActor` plays `AttackGrab` locked to the sim's steps, so the jaws shut on the step the sim says.
- **No body through the snout** (sneed 2026-12-23), four rules for any holder with a `mouth` (its head and jaw bones) in
  `assets/animal_art.json`:
  1. The clip tips the head on its side for the bite (`tilt`, `nod` in `act`), so a standing person fits between the jaws.
     Biting from above puts the chest inside the snout whatever else is done.
  2. The hips and chest lie across the mouth as it is DRAWN (`GetMouth`, `JawsAcross`), so the body turns with the head.
  3. The thighs leave the mouth through the gap between the lips, side by side, within 10 degrees (`KeepThighsInLane`; found by
     the no-clipping rule's own check of this clip). Below the knee the legs are free.
  4. The jaw opens by how thick the body is, from its height and weight (`DrawGrab`).
- **Out of a grab, on time or cut short**, the beast eases for 0.45 s from the pose it is in into its next clip, and its jaws part
  for a moment if it drops someone. This and the jaw are drawn on a poseable copy of the body (`Eased`), only while needed. A
  save loaded in mid-grab starts at the right moment of the clip.
- `ASimPawnActor`: a held or thrown pawn is a live ragdoll (`bTossed`). The hips follow the sim's path; the limbs are Unreal's own physics
  with muscle, and struggle while held. When it lies still the get-up clip is picked by how it really lies (front or back)
  and blended in from that pose.
- `BodyImpact` events give dust, a thud and a small camera shake.

## Another big animal

The method, in order. Only steps 1 to 3 are work; the rest is data.

1. **A clip** named `AttackGrab`: reach down, shut, lift, shake, open. Use the model's own if it has one, or make it from its own
   bones with `act` in `assets/animal_art.json` (`tools/animals/wild_prep.py`), as the T-rex's.
2. **Two points** in the mouth, one in the head bone's space and one in the jaw's, on the middle line and near the front (T-rex:
   0.45 m behind the teeth). Further back and the pawn disappears in the mouth.
3. **The track**: `tools/animals/grip_track.py` plays the clip in Blender and prints it. Check the lowest point is about a body's middle
   (0.8 to 1 m) when the jaws shut.
4. **The def**: a `grab` block with that `track`, the clip's moments and the throw.
5. **`mouth`** in `assets/animal_art.json`: the names of its head and jaw bones; `turn` and `tip`, how many degrees that head looks
   to the right and up in the model's rest pose (the T-rex's looks 23 degrees aside; read it off the head bone's matrix in the
   GLB); `lips`, the gap the legs leave by, in metres at the model's own size: to each side of the middle, over the jaw's hinge.
6. **Check and look at it** with a real physics ragdoll before Unreal: the preview tools (MuJoCo, Blender) are in the project files,
   `7n9xzd/grab-film-tools/`. They use the same rule but another physics engine, so limbs move a little differently in the game. `check.py` there
   measures how deep the person's skin goes into the animal's, through the hold, for four body sizes. T-rex: 10 to 15 cm at worst,
   at the teeth and gums.

An animal that rams instead (a bull, a rhino) needs none of this: weight and speed already do it.

## Save and hash

Section `thrown` version 1: `Thrown`, `Held`, `Grab`, `RunDown`, `Checked`. Older saves load without it. The hash covers a body
only while it has one of them.

## Not done

- Nothing here has been compiled or seen in Unreal. What to look at first: [the status note](../status/7n9xzd.md).
- Arms and lower legs of a held body are kept out of the head only by the ragdoll's joints: the shared no-clipping rule (branch
  uqvyde, `no-clipping.md`) skips ragdolls.
- There are no trains in the game. One would need only its weight and speed.
- Vehicles are still not stopped by trees.
- Only people and animals on the ground level are thrown, not those upstairs or on a roof.
