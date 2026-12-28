# Shield belts

sneed 2026-12-26: as in RimWorld, a melee item: stops ranged damage, can't be shot out of, up when a melee weapon or nothing is in hand,
takes so much, fizzles out, charges again over 5 minutes; sizes and qualities; not a huge amount.

Code: `ShieldBelt.h` (`BeltModel`, `BeltCharge`, `BeltHit`), `Private/SimShieldBelts.cpp`, `Sim::shieldStops` (`SimMechWarfare.cpp`).
Tests: `ShieldBeltTests.cpp`, `BeltWearTests.cpp`. Saved in section `shieldBelts`.

## Rules

- **Three belts** (`Things/ArmorMore.json`, `shield`): light, ordinary, heavy stop 20, 33 and 57 damage at normal quality; quality times 0.6 to 2.1.
  Ordinary is RimWorld's (110 energy at 3.3 a point); the others and the 5 minutes are ours.
- **The field is a ball round the whole wearer** (`Sim::beltBubble`): from the ground to over the head, more for winged people, times the
  belt's `shield.size`. It keeps its size when they crouch and rises with them on a mount or in the air.
- **Stops on its surface** whatever an enemy sends: bullets, arrows, thrown weapons, things hurled at 8 m/s or more. A shot that would only have
  gone past the shoulder is stopped too. Friends' shots go through unless they would strike the wearer. A shot from inside goes out.
- **Rockets and fireballs burst on it** (`FieldFlyer::Burst`); their blast, not their blow, costs charge. A blast's shock is stopped, and a
  blast that breaks the field still knocks down.
- **Goes through**: blows, fire (blasts that are half fire or more), cold, gas, beams (`projectile.passesDomes`), shells from the sky.
- **The hit that breaks it is still stopped whole.** Lightning and EMP break it at once. It then charges 5 real minutes at 1x and comes back full.
- **Down** with a gun in hand, while casting, while winding up a grenade. It takes 1 s to come up.
- **Who wears one**: colonists with a gun leave them lying, the others take the strongest. Raiders with a melee weapon, of industrial
  factions or better and power 65 or more: 30%, with a hand shield 12%.
- **Research, recipes, traders and loot**: in the data beside the ordinary one.
- `BeltBlocked`, `BeltBroken`, `BeltRaised`; their sounds are the belt's `visual.sound` slots `fieldHit`, `fieldDown`, `fieldUp`
  (Astra's, `SoundCues/ShieldBelts.json`), and `fieldHum` while it is up, within 12 m (`UWornBeltSubsystem`).

## Drawing

- **The belt** (`UWornBeltSubsystem`, rule in `BeltWear.h`): measured once from the body and clothes as drawn, any race, build and outfit, over the
  root of a tail; strap and cables are a small mesh of their own, generators and pods are models (`tools/shieldbelt/make.py`). Within 14 m it
  follows the bending body and gives way to it. Its lamps go dark when the field breaks and pulse while it charges.
- **The bubble**: [field-bubble.md](field-bubble.md).
- **Check a fit without Unreal**: `tools/shieldbelt/fit.py` runs `BeltWear.h` on every body, build and pose. Known: very fat bodies bending far
  fold up to 6 cm of belly over a unit.
- **Charge shown**: a blue bar with what is left (or the time until it is back) under health and stamina, on the character page, on a
  selected colonist's needs. The words are `ShieldBeltText.h`.
