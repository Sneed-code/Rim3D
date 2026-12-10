# Bows

sneed 2026-12-02: "there's no pull, no draw, no separate arrow. The bows don't work at all, completely fix this."

The short bow, recurve bow and greatbow are guns to the sim (RimWorld's numbers: range, warmup, cooldown, the arrow
projectile and its damage). Everything here is how they look and how the player draws them. The code is
`game/Source/Rim3D/WeaponDrawBow.cpp` (`UWeaponDrawSubsystem::UpdateBow`).

## The models

The Codex bow models (`Rim3D_Codex/Gun_*Bow*/`) were always made as three objects: `Body` (stave and grip), `String` (the
straight resting string) and `Arrow` (the nocked arrow), plus empties at the string's ends. They used to be joined into
one mesh. Now `assets/codex_art.json` keeps `String` and `Arrow` as their own parts (codex_prep "parts", and
"splitParts" writes each to its own `<Name>_<part>_Game.fbx`, since importing one file joined them into the body) and
`assets/guns.json` imports those files ("partFbx", "clean") and lists them (`body`, `string`, `arrow`), so the game can
move them. The art steps `codex-models` and
`gun-art` remake them by themselves after an update.

Everything is measured from the parts' own boxes, so a new bow needs no numbers: the string's ends are the two ends of the
`String` box along X (the limbs lie along X after the bows' "xz-swap"), the nock is the arrow's middle on the string's
line, the arrow points +Z and passes the grip at Z = 0 (the arrow shelf).

## What is drawn

- **The string**: the model's straight string is hidden. Two pieces of it (the same mesh, stretched) run from the limb
  tips to the nock.
- **Nocked**: with an arrow ready and the string hand on the string, the arrow sits on the string at the nock.
- **Up and set**: while the bow is up (the player aiming with the right mouse button or holding the left one; an AI
  aiming at its target) the stance plays the longbow pack's aim clip (`Hold_Bow` "aim",
  `A_ProLongbowStandingAimOverdraw`): bow arm out, and the string hand's fingers are set on the string at the nock (the
  MakeHuman right-hand reach, the elbow back along the arrow and a little out), the string taken only as far as the hand
  must come to hold it, the arm up to 98% straight (`BowSetReachShare`). sneed 2026-12-06: "the hand has to be on the base
  of the arrow before I draw, not away from it": until then the set string was capped at 4 cm of give, so where the aim
  stance's arm could not reach the nock the hand floated short of it.
- **The draw**: only while the left mouse button is held (sneed 2026-12-04: "it draws automatically for me, it should be
  undrawn until I click to draw"; an AI while it aims at its target) is the string pulled back to the cheek, over the
  bow's draw time (see "The draw to the cheek"). The arrow lies from the nock across the shelf.
- **The let-down**: R, a dive, a sprint or a weapon switch while drawing lets the string down without a shot
  (`UFightSubsystem` `bBowLetDown`): it comes forward under control over about half a second, the hand riding it, and the
  arrow stays nocked. Holding the button on after a let-down draws nothing until it is pressed again.
- **Loosed**: on the sim's `ShotFired` the string is straight again at once and shivers for 0.35 s (7% of the draw, 11
  times a second); the nocked arrow is gone. The flying arrow is the arrow projectile's model (`visual.mesh`, drawn by
  `UFightSubsystem`'s tracers, stuck in the ground where it lands), and it now starts at the nocked arrow's point
  (it used to start at the top limb's tip, where a gun's muzzle would be). No muzzle flash.
- **The next arrow** (sneed 2026-12-07: "the arrow spawns (the end) in the hand and then the arm moves back to position
  (non draw) for the next shot; if it's clicked it just draws immediately after the arrow's in position"): right after
  the loose the new arrow is in the string hand, its nock end in the fingers, and the hand rides forward along the arrow's
  line from the cheek to the set point on the string (`BowHandBack`) as the draw eases off; there the arrow is laid on
  the string at once, aimed or not, while the reload runs out (sneed 2026-12-10, a screenshot shooting on the left button
  alone: the arrow hung in the hand off the string through the whole reload, because it was laid on only once the sim
  said loaded and the bow was aimed). A click while it comes back is kept (`UFightSubsystem` `bBowClickQueued`) and draws the moment the arrow is
  on (a quick click: nock and loose). The old way, kept for a bow that is lowered: over the sim's wait for the next shot (its refill bar, else its cooldown or reload) the arrow is
  hidden for the first 40% (the hand goes back for it, the `Hold_Bow` "reload" clip `A_ProLongbowStandingDrawArrow`),
  then held in the string hand along the forearm, and it stays in the hand until the hand takes the string; it rides
  the fingers onto the nock (sneed 2026-12-08: it used to slide onto the string by itself from 78% of the wait, ahead of
  the hand). **Loaded and in the hands, the arrow is always on the string with the fingers on its nock** (sneed
  2026-12-10), aimed or not; only the pull waits for the button. It used to be held in the hand off the string whenever
  the bow was not aimed.
- Slung on the back, a bow shows no arrow (they are in the quiver; there is no quiver model yet).

## The player's controls

sneed 2026-12-03: "bows are not like guns. If I click it fires. Bows take an arrow, draw (slowly over 0.7 s, sped up by
attack speed), then release when you release. The draw determines the power: 1 s is full draw, 0.5 fires but less
distance."

A bow's `charge` block (`data/defs/Things/WeaponsMore.json`): **press** the left mouse button to nock and draw, **let go**
to loose, **R** to let it down (the panel says so). The string comes back over `charge.drawSeconds` (short bow 0.65 s, recurve 0.7, greatbow 0.9) divided by the
archer's attack speed (`HealthSystem::attackSpeedFactor`; `CombatSystem::bowDrawSeconds`). A press shorter than
`charge.minSeconds` (0.25 s, the nock) still nocks before it looses. Right mouse aims over the shoulder as with any gun.

### The draw's power

The seconds held make the draw: `power = held x attack speed / drawFullSeconds` (1 s, 1.2 the greatbow), at least
`drawMinPower` (0.15), at most 1 (`CombatSystem::drawPowerFor`). A bow is a spring: the arrow leaves at `power` times
its full speed and with `power` squared of the energy, so the damage is `power`^2 times (Sim's ShootCommand,
`Shooter::speedFactor` and `chargeFactor`). sneed 2026-12-04 ("arrow shots should be pretty straight"): the speed does not
fall all the way with the draw: `charge.drawMinSpeed` (0.5) of the full speed at no draw, rising evenly to all of it
(`CombatSystem::drawSpeedFor`), so half a draw flies at 3/4 speed and reaches a little over half as far.

### Aiming

The arrow is aimed for the speed it actually leaves at, so a short draw goes where the crosshair is as long as it is in
reach (it used to be aimed as for a full draw and fell short). sneed 2026-12-04: "it kind of fires too high but sometimes
straight ... I can't even hit something 5 m in front of me": the crosshair a little off a near target was on the ground
far behind it or on the sky (150 m), and the arrow was **lobbed** at that point, up to 45 degrees, far over the target.
Now the player's arrow at a point past the bow's range, or out of its reach, flies **straight along the line** to it and
drops on its way (Combat `launch`, `player`); within range it is aimed a little high so its drop brings it onto the point
(a recurve over 25 m: about 2 degrees). Test: GunTweakTests "the player's arrow goes where the crosshair is".

### Aiming up and down

sneed 2026-12-04: "when I aim up or down the bow and my body holding it should too, like any ranged weapon ... seamless,
not jarring". While the bow is up the whole upper body leans about the waist (the pawn's spine bend) to the line from the
shoulders to what the crosshair is on (an AI: its target's chest), from 50 degrees down to 60 up, following smoothly
(exponential, `WeaponBowPitchRate`) and easing in and out with the bow (`UWeaponDrawSubsystem::BowAimPitch`). Loosed, the
drawn arrow leaves along the bow and eases onto the sim's flight over a few frames (`FightArrowSettleRate`).

### Real arrows

The arrow is a projectile in the sim (Combat `launch`), falling under gravity (9.81 m/s^2, CombatRules `gravity`) and
drawn in Unreal where the sim has it each frame, nose along its velocity, so its arc shows (UFightSubsystem tracers; it
used to fly a straight line too fast to see: `data/tuning.json` triples every projectile's speed, which the arrows now
undo). Real figures, full draw:

| bow | arrow speed | arrow mass | energy | longest flight (45 deg) |
|---|---|---|---|---|
| short bow (~30 lb) | 45 m/s | 20 g | 20 J | ~200 m |
| recurve (~45 lb) | 58 m/s | 26 g | 44 J | ~340 m |
| greatbow (war bow, ~100 lb) | 55 m/s | 70 g | 105 J | ~300 m |

Over 25 m a recurve's arrow takes 0.43 s and drops about 0.9 m, so the sim aims it a little high. RimWorld's damage,
armour penetration and range stay.

### Loose arrows and pilas (sneed 2026-12-08)

"Arrows, pilas etc should have weight and fall to the ground when loose under physics when not lodged." A missed arrow or
pila (`UFightSubsystem::StickOrLooseArrow`) only stays stuck where its point meets something drawn (the ground, a wall, a
tree) within 25 cm of where the sim ended it, coming in steeper than 25 degrees; the sim's ground can differ from the drawn
one, and a throw that runs out of range ends in the air (PC picture: pilas lying on nothing). Too shallow, it skids on
along the surface at 35% of its speed; with nothing there it flies on point first under gravity (80% of the shot's speed,
at most 30 m/s) and sticks where it comes down steeply and fast (6 m/s) enough, else bounces (up 22% of its fall, on at 35%,
at most 3 times) and lies flat along the slope it lands on. Glanced and worked-loose ones fall the same way.

## Arrows in bodies

sneed 2026-12-03: "arrows get lodged in pawns, they penetrate say 1-5 inches (depending on armour to sharp, more =
less). Arrows last 60 seconds before falling out, then disappear 60 s later. Arrows also get broken into pieces when they
collide with something when lodged."

Cosmetic, in Unreal (UFightSubsystem `LodgeArrow`, `UpdateLodgedArrows`): an arrow that hits a body stays in it, its point
in by 1 inch (armour stopped the blow) to 5 inches (all of the arrow's damage got through, bare flesh), in between by
the share of damage that got past the armour. It rides the bone nearest its point. After 60 s it falls out, drops to
the ground, lies there 60 s and goes; it falls at once if the body is gone. Each lodged arrow looks along its shaft 12
times a second: when a tree, wall or rock is in the way (the body walked past it), the arrow snaps there; the stub stays
in the body and the rest falls. At most 160 at once (the oldest go).

## The draw to the cheek

sneed 2026-12-03 (screenshot with a red line): the string hand drew up over her head. It now comes back to the right
cheek, the hand at the corner of the jaw (head bone + 7 cm forward, 7 right, 3 down): while drawing, the bow is turned
about its grip so the arrow runs from the anchor through the grip, and a full draw ends at the anchor (WeaponDrawBow,
`BowAnchor*`). The body faces the crosshair while a bow is drawn.

## The pila (sneed 2026-12-04)

sneed (with a GIF of a javelin throw): "this is how pila is thrown and you see the projectile. its heavy so the range isn't
as far ... the pila itself lodges in the target if it hits half the time, for 5 seconds before falling out. it breaks too
like arrows if it collides with stuff. when the pila is thrown another is drawn. there should be pilas on the back x3".

- **The throw** (sim, Combat `startThrow`): when the shot goes off (the player at once, the AI after its aim) the weapon's
  `throw.clip` plays (`Motion_Pila_Throw`, Mixamo ThrowObject: step in, the arm cocked back behind the head, thrown overhand);
  the pila leaves the hand at the clip's release (its `hitSeconds`). A blow or stun in the wind-up stops it; nothing is
  thrown. The body turns to the aim.
- **The next one** (`updateThrowDraw`): once the throw's follow-through is done, `throw.drawClip` (`Motion_Pila_Draw`, the
  melee-axe over-the-shoulder draw, at 1.25x) plays on the upper body with the feet free, and no pila can be thrown until
  it is done (`Shooter.throwStage`, saved, combat section 8).
- **Thrown flat** (sneed 2026-12-07: "the throw arc is too high ... I can't hit things 10 m away"): the player's pila
  thrown at a crosshair past its range (the ground behind the target, the sky) takes the low arc that comes back onto
  the line to the crosshair 60% of its range out (11 m), so it is at chest height through 10 m and carries on; it used
  to go up at 45 degrees (and straight along the line it fell into the ground at 9 m). Within reach it takes the lower
  arc onto the crosshair.
- **Damage and weight**: twice its old damage (`data/tuning.json` Spear_Pila damageAmountBase 2.0, undoing the -50% on
  ranged hits); 4 kg (`projectile.massKg`), so it knocks what it hits (body-weights.md "Heavy thrown weapons").
- **Sounds**: `impactSet` Pila: `Pila_Steel` on a machine or plate (a steel point on a clanker, three made layers),
  `Pila_Flesh` in a body; elsewhere the arrows' cues.
- **Heavy and short**: 18 m/s (`data/tuning.json` Spear_Pila `projectile.speed` 0.15), so it flies a visible arc and drops.
- **In bodies**: half the hits lodge (`visual.lodgeChance` 0.5) and stay 5 s (`visual.lodgeSeconds`) before falling out; the
  rest glance off and fall to the ground (UFightSubsystem `DropGlancedArrow`). A lodged pila snaps where its shaft meets a
  tree, wall or rock, as arrows do.
- **Drawn** (WeaponDrawPila.cpp): three pilas on the back (`visual.backStock`), fanned up over the right shoulder; two while
  one is in the hand. Through the wind-up the hand pila turns about its grip to point at the crosshair or the target; once
  thrown it is gone from the hand (the flying one starts at its point); the draw takes the nearest back one where it lies and
  brings it round into the hand by the clip's end. The hand follows the clips (hands free, as in a swing).
- Smoke: `-SmokeTest=gunrange -GunRangeScript -GunRangeOnly=pila`: two throws filmed from the side and behind,
  numbers `pila_throws`, `pila_grabs`, `pila_aim_frames`, `pila_hidden_frames`, `pilas_from_hand`.

## The reach for the next arrow (sneed 2026-12-09)

"when doing a bow draw the pawn reaches back and loads the arrow now. make sure the arm (right arm) doesn't go through the
body." While the next arrow is fetched (the `Hold_Bow` reload clip), the right hand gets an arm goal in its own animated
place (`EMakeHumanGoalSpace::Animated`, `bClearTorso`): pushed out of the chest's tube (spine_01 to spine_05, 0.36 of the
shoulder width, plus 5 cm) if the clip puts it inside, and the elbows swing round the chest as they do round a gun. Eased
in and out at 5 a second (`BowClearW`), so it never pops.
## Tests

`-SmokeTest=gunrange -GunRangeScript -GunRangeOnly=bows`: each bow ready, drawn (behind, side, front), loosed and
nocked again, pictures in `game/Saved/GunRange/`, numbers `bows_made`, `bow_draw_frames`, `bow_most_draw_cm`,
`arrows_from_bow`.

## Not done

- The limbs don't bend as the string is drawn (the stave is one rigid mesh).
- No quiver on the back.
- A short arrow with blue and white feathers shows through the archer's right hip in the gun range pictures; it is not
  one of the bow's parts (not found yet).
