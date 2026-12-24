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
| `Throw` | no spell: chalk dashes for anything thrown or lobbed by hand or gun | a scuffed ring as wide as the blast, a small cross in the middle |

`bReaches` false takes the colour out and makes it gutter. No circles, runes or arrows: it should look like the spell, not a menu.
All detail is shader code in `Rim3DEditor/SpellGuideShader.h` (material `M_SpellGuide`, art step `mind-art`). See it without the game:
`node tools/spellguide/preview.js job.json out.jpg` draws that same code over any picture.

## Spells

sneed, 2026-12-24. Both cost 40 psy and wait 25 seconds; both are cast with one hand. Turn them on where telekinesis is.

| Do | Fireball (8) | Thunderbolt (9) |
|---|---|---|
| Press the key | Fire catches in the open hand at once and swells to full size in 1.5 s | Marks a spot; red with the reason where it can't be called (under a roof, too far) |
| Left button | Lobs it at the crosshair at the size it has now | Calls the lightning down there. The spot is fixed; walk where you like, it strikes 2 s later |
| Right button | Lobs it at whom you are locked on to | Calls it on the place where they stand |
| Key again, Escape | Puts it out; nothing is lost | Stops choosing |

- Fireball: full, it can be held 2 seconds more, then it goes by itself. Smallest to full: bursts over 1.4 to 4.5 m for 12 to 36 burn
  damage at the middle. The shock is minor (`shock` 0.4), nearly everything that can burn catches (`igniteChance` 0.9).
- Thunderbolt: 2.4 m round the spot, 70 electrical damage, double to machines (`machineFactor`), stuns 2.5 s, shuts machines down for 6 s.
  In water it reaches 2.2 times as far, weaker. An energy dome over the spot takes it instead, and pays 2.5 times.
- Knocked over, stunned or hit hard: the cast breaks, and the psy and the wait are gone.
- Sim: `Spells.h` (`SpellSystem`), the numbers in the `spell` block of the def. The burst and the strike are ordinary explosions of
  the damage types `Fireball` and `Electric`; fire, burns, stuns and domes are the systems the game had.
- On screen: `USpellSubsystem` (keys, aim, arm, the fire, the shock wave, sounds), `ULightningBoltSubsystem` (the bolt, small arcs).
  Materials `M_SpellFire` and `M_SpellBolt` from art step `spell-art`; `node tools/spellfx/preview.js` draws the same code without the game.
- Sounds `Spell_*`, `Lightning_*`: real thunder, fire and arcs, `tools/make_spell_sounds.py`. Far off, a strike is only its roll, and late.

## The bolt

Every `LightningStrike` the sim sends is drawn by `ULightningBoltSubsystem`, a thunderbolt's or a flashstorm's. The shape is
`colony::lightningBolt`: one crooked channel out of the cloud and branches that fork down and never touch the ground. A faint leader
feels its way down, the channel lights, goes out and lights again two or three times (branches only the first time), then cools from
straw to dull red. The light comes from the channel, so shadows swing out from the spot. `Spells.Flash` turns the flash down.

## Free hands (one rule for every cast)

Whatever is cast needs empty hands: `CombatSystem::needHands(pawn)` each step it does. The gun or blade goes back to its place on the
body (12 steps), the cast starts when the hands are free, and a moment after the last one it is drawn again. Nobody shoots or strikes
meanwhile. Telekinesis asks for it too. `Snapshot` has it as `hands`; `UWeaponDrawSubsystem` holsters by it. A new ability only calls `needHands`.

## Getting clear (one rule for every charge)

Anything that is plainly being charged up is a warning in `FighterSystem::setWarnings`: what will strike, where, how wide, when, and
where it can be seen. A fireball counts from about a third of its size, a thunderbolt by the caster's raised arm and, in the last second, by
the air crackling over the spot, telekinesis while a thing hangs over people. Fighters who have it before their eyes with nothing in between (200
degrees, or within 1.5 m) take their moment to understand, then run out of the circle, as they do from grenades. Bystanders do the
same. Someone looking away, or behind a wall, doesn't know. A new attack adds its warning and nothing else.

## A new ability

1. A def in `data/defs/Abilities` with its number key (`slot`), psy, cooldown and `kind`. The bar and the tick boxes list it by themselves.
2. A new `kind` needs its rule in `AbilitySystem` and its look in `UAbilitySubsystem`. Its aim is drawn by the guide above.
3. A second key needs an action next to `Ability0` in `KeyBindings.h`.

Tests: `AbilityTests.cpp`, `SpellTests.cpp`; in the game the smoke tests `mind` and `spells`.

## Grenades

Hold the button and see the way it will go, let go and it goes that way (sneed 2026-12-24). One rule for every kind:

- From the belt (G): anything with a `thrown` block. `ExplosiveSystem::throwPath`. Locked on, it shows the way to that enemy.
- From a gun (left click): any gun whose projectile bursts and falls as it flies, `CombatSystem::lobs` (all five launchers today; rockets, bows
  and pellets are not). `CombatSystem::lobPath`, with the launch code of the shot itself. One shell for each press.
- Both fly the same steps as the real one (`flyLob`, `bounceStep`), on past every bounce to where the fuse runs out, so the ring is where it
  goes off, not where it first touches. The player's own lobs have no scatter (`playerMissFactor` 0); everybody else's do.
- Right click puts a held grenade away; R, a dive or changing weapons does it for a launcher.
- What it can't know: people who walk into the way later, and energy domes.
- A new grenade or launcher is in by its def alone, also in the test ("every kind of grenade goes where the path shown for it ends").
