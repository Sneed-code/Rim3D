# Abilities: telekinesis and the bar

sneed, 2026-12-24: lift a loose thing or a person up to 300 kg, hold them up, aim, hurl them any way, or just let go. "Key thing
is realism with tossing and how the pawn thing reacts, and the stuff I hit with it. Physics, as universal rules."

It isn't tied to a talent or the story yet: turn it on under Developer options, **Abilities, talents and powers**.

## Playing it

| Do | What happens |
|---|---|
| Press 0 | Takes aim. What you could lift within 20 m gets a thin outline and its weight; too heavy or fixed goes red with the reason |
| Hold the left button | It strains, comes loose, hangs and lags behind your aim. The 20 psy go now |
| Look, wheel | It follows your view round. Looking up raises it, and it stays up when you look down again to aim, so there is height to slam from. Wheel: nearer or farther (2 to 20 m) |
| Let go of the left button | Hurls it where the crosshair is: floor, wall, ceiling, sky, a person |
| Right button | Sets it down softly |
| 0 again | Drops it where it hangs |

Held 5 seconds up to 75 kg, 3 at 300 kg, evenly between. Then 15 seconds until the next. A stun, a stagger, a knockdown or one
hard blow (12 damage) breaks the hold. Whom the character is locked on to, or anyone close to the crosshair, draws the throw to
them, with the drop allowed for. The curve, the place it strikes and the damage shown are worked out by the same code as the throw.

## The one law (sim)

- `Abilities.h`: psy, cooldowns, the hold (`AbilitySystem`). `Flung.h`: things in the air (`FlungSystem`). `Thrown.h`: people in the
  air (thrown-bodies.md). Numbers: `data/defs/Abilities`, `AbilityRules`, `FlingRules`.
- A throw gives everything the same energy: speed = 25 x sqrt(75 / kg) metres a second, 39 at most. So 300 kg leaves at 12.5.
- A thing is a box of its real size and weight. It turns, tips, bounces and slides, and lies on a side, not on a corner.
- Whatever strikes whomever shares its momentum by weight. A person hit hard enough to be moved at over 2.5 m/s is flung in turn,
  by the same rule as one thrown by a T-rex. Damage goes with the energy of the blow and how hard the thing is. Walls and
  furniture take it too, loose things are knocked away, and somebody thrown is hurt by what they hit.
- Bolted down: buildings that aren't minified or loose. `canGrab` gives the reason in plain words.
- Any other code that wants to hurl a thing calls `FlungSystem::fling`; nothing else moves things through the air.
- When it lies still, `ULooseSubsystem` (loose-things) takes over with the last of its motion: one rule for all that rolls about.

## On screen

- `UAbilitySubsystem`: keys, mouse, bar, outlines, path, bent air, grit, arm, blows. The talent moves give their tiles to the same
  bar (`UTalentMovesSubsystem::GetTiles`). What stands at the foot of the screen goes above it (`GetBarRoom`).
- Art step `mind-art` (`MindArtCommandlet`): `M_MindOutline`, `M_MindField` (only bends what is behind it, paints nothing), `M_MindDot`.
- A held person is the thrown body's physics without a grip: hardly any weight, limbs trail and drift, and they struggle
  (`ASimPawnActor::SteerTossed`, `mindHeld`).
- The caster has no recorded motion for this. The hand is on a spring pulled by the weight. A filmed motion can replace it later.
- Sounds `Mind_*` come from `tools/make_mind_sounds.py`; `Mind_Loose` plays at the moment it comes free.
  Every blow has two voices, the flung thing (`MagnetHit_*`) and what it struck (`Hit_Blunt_*`), through
  `USoundSubsystem::PlayBlow`: louder with the energy, deeper with the weight; a thrown person landing uses it too.

## A new ability

1. A def in `data/defs/Abilities` with its number key (`slot`), psy, cooldown and `kind`. The bar and the tick boxes list it by themselves.
2. A new `kind` needs its rule in `AbilitySystem` and its look in `UAbilitySubsystem`. The aim (lock, path, marker) can be reused.
3. A second key needs an action next to `Ability0` in `KeyBindings.h`.

Tests: `AbilityTests.cpp`; in the game the smoke test `mind`.
