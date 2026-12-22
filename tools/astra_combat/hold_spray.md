# Area B: how every weapon is held, and gun spray patterns

## Goal

1. **Holding**: review how every gun and melee weapon is held (ready, aim, block, walk/run/sprint carry, holstered
   draw, the off hand on the gun, two-handed hafts, shields, bows, launchers on the shoulder, the minigun's side handle,
   pistols one- and two-handed) and make every hold natural: the weapon sits where a trained person holds it, both
   hands on their grips with natural wrists (no broken wrists or elbows, no hand off its grip, no hand through the
   weapon or body), the stock in the shoulder when aiming, the weapon never through the wielder's own body or head,
   and **no pops or snaps when switching ready/aim/block/sprint or drawing/holstering**.
2. **Spray patterns**: review every gun's firing pattern (spread, bursts, recoil climb and recovery, shot cadence,
   tracers matching where the bullets go, the player's shots going where the crosshair is) and make each one feel
   right for its kind (pistol, revolver, SMG, assault rifle, LMG, minigun, shotgun pellets, sniper, charge weapons,
   launchers), staying on RimWorld's accuracy numbers (accuracy touch/short/medium/long, burst counts, warmup and
   cooldown); only our own patterns/feel numbers may be tuned.

## You own

- `data/defs/HoldStyles/HoldStyles.json`, the `hold` blocks in `assets/guns.json` and weapon defs (`data/defs/Things/`),
  `ColonySim/ArmPose.h` and the arm/hold sim code, `GunRecoil.h` and the gun firing/spread code in the sim
  (`Combat.h/.cpp`, aiming), with tests (`ArmPoseTests`, `GunRecoilTests`, `AimingTests`, `CloseShotTests` ...).
- Unreal: `HoldDraw.cpp/.h`, `WeaponDrawSubsystem.cpp` (and Bow/Pila draw files), `WeaponHolster.cpp`, the
  FMakeHumanArmsNode hold parts in `MakeHumanAnimInstance.cpp`, `GunViewAnim.cpp`, the shot/tracer/spread parts of
  `FightSubsystem.cpp` and `ShooterFeelSubsystem.cpp`, `SmokeTestGunRange.cpp`, `SmokeTestHolsters.cpp`.
- Not melee attack clips (area A) and not hit reactions (area C).

## Do

1. Inventory every weapon (guns.json, melee defs) with its hold style, places, grips and support hand. Known open
   items: the pistol hold was never finished; long hair covering the rifle stock and support hand in third-person
   aim; grenade launcher aim with its real model unchecked; minigun left hand side handle (`hold.offRollFree`,
   guns.json offHand overrides the def's off point).
2. Check each hold numerically: rebuild the arm solve the game does (colony::arm limits: elbow 0-145, twist 85, wrist
   70/28, reach 99.5%, swivel) for each place and report wrist bend, elbow, reach, hand-to-grip error, weapon vs body
   clearance. Where you can, render a preview in Blender (MakeHuman body from `C:\Dev\Rim3D\game\Saved\Mocap\MixamoNew`
   rig + the weapon model from `C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\<Name>\` or
   `assets/raw/`) to see it. Fix places, grips and solver limits in data first.
3. Transitions: the change between places (ready/aim/block/sprint/holster) must be eased, never a snap, and the hands
   must stay on their grips through it.
4. Spray: read the firing code and every gun's numbers; describe each gun's current pattern (simulate N bursts with a
   fixed seed through the sim and plot the hit spread on a target at 10/25/50 m: save the plots in astra_out). Make each
   pattern believable and distinct by kind (tight first shots, controlled climb and recovery for rifles, wider SMG
   bloom, shotgun pellet cone, minigun spin-up stream with no recoil climb (sneed removed it), sniper single tight
   shot), keep sneed's gun rework (shots stored and cooldown rules in `docs/design/shooter-feel.md`), keep the
   player's shots on the crosshair (`aiming.md`), and keep tracers drawn along the real bullet paths. Determinism:
   all spread through `colony::Rng`.
5. Smoke checks: the gun range smoke has hold notes (HAND TURNED, HAND OFF ITS GRIP); extend them for anything you add,
   and add a spray check (shots fired vs hit pattern) if there is none. Doctest tests for every sim change.

## Read also

`docs/design/weapon-hold.md`, `aiming.md`, `shooter-feel.md`, `shooter-feel-draw.md`, `gun-range.md`, `bows.md`,
`gear-size.md`, `weapons.md`, `vanilla-gear.md`.
