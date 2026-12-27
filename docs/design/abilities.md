# Abilities: telekinesis and the bar

sneed, 2026-12-24: lift a loose thing or a person up to 300 kg, hold them up, aim, hurl them any way, or just let go. "Key thing
is realism with tossing and how the pawn thing reacts, and the stuff I hit with it. Physics, as universal rules."

It isn't tied to a talent or the story yet: turn it on under Developer options, **Abilities, talents and powers**.

## Playing it

| Do | What happens |
|---|---|
| Press 0 | Takes aim. What you could lift within 20 m gets a thin outline and its weight; too heavy or fixed goes red with the reason |
| Click | It strains, comes loose, hangs and lags behind your aim. The 20 psy go now. No need to keep the button down |
| Look, wheel | It follows your view round. Looking up raises it, and it stays up when you look down again to aim, so there is height to slam from. Wheel: nearer or farther (2 to 20 m) |
| Left click | Hurls it where the crosshair is: floor, wall, ceiling, sky, a person |
| Right click | Hurls it at whom you are locked on to, wherever you look (within 24 m); without a lock, at whoever is nearest the crosshair |
| Space | Drags it instead: W A S D move it over the ground as you look, wheel up and down raises and lowers it, and you stand still. Space again leaves it hanging there; then throw it from there |
| 0 again, Esc | Sets it down gently |

Dragging speed goes by weight: 400 / kg metres a second, so 1.33 at 300 kg and 4 at 100 kg, 8 at most (`dragKgSpeed`, `dragTop`). The
hold time runs on while you drag.

Held 5 seconds up to 75 kg, 3 at 300 kg, evenly between. Then 15 seconds until the next. A stun, a stagger, a knockdown or one
hard blow (12 damage) breaks the hold. A throw at a person allows for the drop and for how they
move. With somebody locked on to, a second, fainter guide shows where the right button would send it. The curve, the place it strikes and the damage shown are worked out by the same code as the throw.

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
- Art step `mind-art` (`MindArtCommandlet`): `M_MindOutline`, `M_MindField` (only bends what is behind it, paints nothing), `M_SpellGuide`.
- A held person is the thrown body's physics without a grip: hardly any weight, limbs trail and drift, and they struggle
  (`ASimPawnActor::SteerTossed`, `mindHeld`).
- The caster has no recorded motion for this. The hand is on a spring pulled by the weight. A filmed motion can replace it later.
- Sounds `Mind_*` come from `tools/make_mind_sounds.py`; `Mind_Loose` plays at the moment it comes free.
  Every blow has two voices, the flung thing (`MagnetHit_*`) and what it struck (`Hit_Blunt_*`), through
  `USoundSubsystem::PlayBlow`: louder with the energy, deeper with the weight; a thrown person landing uses it too.

## The aim guide

One piece for every spell, `USpellGuideSubsystem`: a stream along the way it will fly, a seal on the surface where it comes down, a
halo round whoever it will strike. Fill in an `FSpellGuide` and call `Draw(Key, Guide)` each frame it should show; it fades by itself
when the calls stop. `Look` picks what it is made of:

| Look | The way | Where it lands |
|---|---|---|
| `Mind` | a braid of bright nerves that tightens towards the target, light running down it | an iris: wandering threads, fibres drawn inward, a dark still middle |
| `Fire` | flames and embers streaming along, wider with `Charge` | black earth with fire in the cracks, a ring of small flames |
| `Storm` | leaders that never strike the same way twice (a straight line from the sky is enough) | sparks creeping to the middle; the ring closes as `Charge` goes to 1 |

`bReaches` false takes the colour out and makes it gutter. No circles, runes or arrows: it should look like the spell, not a menu.
All detail is shader code in `Rim3DEditor/SpellGuideShader.h` (material `M_SpellGuide`, art step `mind-art`). See it without the game:
`node tools/spellguide/preview.js job.json out.jpg` draws that same code over any picture.

## A new ability

1. A def in `data/defs/Abilities` with its number key (`slot`), psy, cooldown and `kind`. The bar and the tick boxes list it by themselves.
2. A new `kind` needs its rule in `AbilitySystem` and its look in `UAbilitySubsystem`. Its aim is drawn by the guide above.
3. A second key needs an action next to `Ability0` in `KeyBindings.h`.

Tests: `AbilityTests.cpp`; in the game the smoke test `mind`.
