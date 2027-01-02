# Abilities: telekinesis and the bar

sneed, 2026-12-24: lift a loose thing or a person up to 300 kg, hold them up, aim, hurl them any way, or just let go. "Key thing
is realism with tossing and how the pawn thing reacts, and the stuff I hit with it. Physics, as universal rules."

It isn't tied to a talent or the story yet: turn it on under Developer options, **Abilities, talents and powers**.

## Playing it

Keys are the first ones: every ability sits in a slot of the action bar (controls.md), where its key can be changed.

| Do | What happens |
|---|---|
| Press 0 | Takes aim. What you could lift within 20 m gets a thin outline and its weight; too heavy or fixed goes red with the reason |
| Click | It strains, comes loose, hangs and lags behind your aim. The 20 mana go now. No need to keep the button down |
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

- `Abilities.h`: mana, cooldowns, the hold (`AbilitySystem`). `Flung.h`: things in the air (`FlungSystem`). `Thrown.h`: people in the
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
- The caster's motion: "The body in it", below.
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
| `Storm` | nothing: only the ring | sparks creeping to the middle. Only while choosing: gone the moment the cast begins, and nobody but the player sees it (sneed 2026-12-24) |
| `Frost` | needles of frost along a straight line | a star of frost |
| `Maw` | nothing: only the ring | black threads drawn inward |
| `Blink` | violet threads along the way they would take | two rings of threads where they come out |
| `Knell` | faint rings along a straight line, one line per pulse | a bruise of rings |
| `Throw` | no spell: chalk dashes for anything thrown or lobbed by hand or gun | a scuffed ring as wide as the blast, a small cross in the middle |

`bReaches` false takes the colour out and makes it gutter. No circles, runes or arrows: it should look like the spell, not a menu.
All detail is shader code in `Rim3DEditor/SpellGuideShader.h` (material `M_SpellGuide`, art step `mind-art`). See it without the game:
`node tools/spellguide/preview.js job.json out.jpg` draws that same code over any picture.

## How long they wait

sneed, 2026-12-28: every spell has a cooldown, 10 seconds for those that cost little mana and 20 for the dear ones, "we can refine that later", unless he named a number for one.

- The rule is `Rules/AbilityRules.json`: `dearFrom` (25 mana, ours), `waitCheap` (10), `waitDear` (20). An ability without a `cooldown` in its def waits by it.
- A def has a `cooldown` only where sneed named one, and its `source` says so ("cooldown 90 s"): telekinesis 15 s, fireball and thunderbolt 25 s. `check_defs.py` minds it.
- It counts from the end of the cast; for flight from when it is over.

## Spells

sneed, 2026-12-24. Both cost 40 mana and wait 25 seconds; both are cast with one hand. Turn them on where telekinesis is.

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
- Knocked over, stunned or hit hard: the cast breaks, and the mana and the wait are gone.
- Sim: `Spells.h` (`SpellSystem`), the numbers in the `spell` block of the def. The burst and the strike are ordinary explosions of
  the damage types `Fireball` and `Electric`; fire, burns, stuns and domes are the systems the game had.
- On screen: `USpellSubsystem` (keys, aim, the caster's body, the fire, the shock wave, sounds), `ULightningBoltSubsystem` (the bolt, small arcs).
  Fire in the air and bursts: `USpellGasSubsystem`. Materials `M_Spell*` from art step `spell-art`; `node tools/spellfx/preview.js` draws the same code without the game.
- Sounds `Spell_*`, `Lightning_*`: real thunder, fire and arcs, `tools/make_spell_sounds.py`. Far off, a strike is only its roll, and late.

## Cone of cold

sneed, 2026-12-25: 30 mana, a blast of dense icy wind over 8 m, nearly a cylinder with a slightly tighter nozzle, no casting indicator, only a brief delay and then a
huge blast; real physics, bounces off things like gas, a lot of force; what it reaches is frozen for up to 8 s; it puts out fires; damage breaks the ice, and that
damage is all the harm there is. Key 7: pressed is cast, 0.6 s later it goes where the crosshair is by then. No ring, no picture of the reach.

**The rules (sim).** `ColdFlow.h` lets 280 parcels of air out of the mouth over 0.42 s at 38 m/s. They swell, slow down, sink, bounce off walls and things and run along them, so
the wind goes round a corner and not through a wall. All else comes from what those parcels did (`Frost.h`, `FrostSystem`):

- What they touch gathers cold. At `touch` it freezes for 3 s, at `full` for 8 s. Half in cover is half frozen. People, animals, machines and loose things.
- They push: people are driven back over a metre (`push`) the way the wind goes, loose things fly by their weight (`fling`) by the one rule for thrown things.
- They put out fires, on the ground and on people.
- Shut in ice: no moving, no acting, no taking aim. **The first blow that does damage breaks it, for that damage and no more.** Then up and on at once: it is a stun.
- Things frozen don't lose anything by it. Doors aren't frozen shut and water doesn't freeze over: not asked for.
- Numbers: the `cold` block of the def. Save section `frost`.

**The wind (screen).** The live fire's own simulation (below, "Live fire") with cold instead of fuel: heavy, white, no light of its own, sinking along the ground.
`USpellGasSubsystem::Blow` starts one, `MoveBlow` moves its mouth with the hands. It takes one of the same two places a burst of fire takes. Look: `M_SpellCold`:
while it rushes it is torn into threads and ropes along its way (`Rush`), with earth in it near the ground; afterwards only slow mist. The usual blast wind blows grass, hair and cloth.

**The ice (screen).** Real solid shapes, no pictures of ice and no recorded film: `IceShape.h`, plain C++, the same code in the game, the tests and the film.

- First the wind: for 0.45 s whoever is caught is driven back and staggers (`IsCaught`), and only then is held stiff in the pose that leaves them in (`IsStiff`).
- On a body: a skin of ice grown out of its own drawn surface as it stood that moment, thickest on the side the wind struck, drawn out downwind into ridges and spikes.
- On ground, walls and things: the same, where the wind's parcels struck, in a mesh of its own that grows in three goes.
- Broken: that very ice is cut along flat cracks into up to 26 pieces with their own weight. They fall, knock and are kicked about by the loose things' rule
  (`ULooseSubsystem::TakeShape`). Splinters, chips and lumps up to the size of a head fly in the wind, bounce and break (`FrostBits.h`). Then it melts.
- All shapes are worked out on another thread. A body stands still in the pose it was caught in (`FIceHold`) and goes on from there, so nothing jumps.
- Look: `IceLook.ush` in `M_SpellIce` (bodies and world) and `M_SpellIceBit` (splinters). `UFrostSubsystem` runs all of it.

**What it costs.** Sim: 0.012 ms a step while it blows (cloud). Ice on a person: about 0.1 s once, on another thread, 60,000 triangles close by, fewer far off. The wind: as much as one
fireball's burst on the graphics card. Never more than two winds or bursts are live, and `Spells.IcedBodies` caps the bodies that wear real ice at once.

**Seeing it without the game.** `tools/coldfx`: `cone.cpp` runs the sim's wind and the ice, `tools/spellfx/live.cpp` the live wind, `film.py` draws the ice in Blender, `comp.py` puts
the wind in. `tools/spellfx/shaders.py` compiles every shader of it as the engine's own language. Tests: `FrostTests.cpp`, `IceShapeTests.cpp`, `CastMotionTests.cpp`.

## Knell, Frostbolt, Starless maw, Blink

sneed, 2026-12-26: a black zone like Baldur's Gate 3's Hunger of Hadar (20 mana), a triple blast like its Eldritch Blast (10 mana), World of Warcraft's blink (10 mana)
and a frostbolt. "Knell" and "starless maw" are our own names for the first two. Frostbolt's 15 mana is ours, as is every number sneed didn't give. All four are cast on the move.

| Do | Knell `-` | Frostbolt `=` | Starless maw `[` | Blink `6` |
|---|---|---|---|---|
| Tap | Three pulses at the crosshair, a sixth of a second apart, the first after 0.2 s | A splinter of ice grows over the palm, 0.6 s | A ring on the ground shows where | At once as far ahead as could be walked, 18 m at most |
| Hold | The world slows to a fifth for up to 3 s; left clicks mark whom each pulse is for, the same one up to three times; letting go sends them | (stays full for 2 s, then goes by itself) | | Shows where it would come out; letting go goes there |
| Left button | Marks, while held | Throws it, only when it is full grown | Opens it there | |
| Key again, Escape | Nothing is spent | Nothing is spent | Nothing is spent | Nothing is spent |

All keys can be changed under Options.

**Knell.** Each pulse: 60 m/s, 30 m, 10 blunt damage, and the push of 6 kg at that speed, 360 kg m/s, by the one rule for thrown bodies and things. So 52 kg fly
seven metres, 150 kg not two, an elephant isn't moved. A pulse locked on to a big animal aims no higher than it can be hit (`SpellSystem::lockAt`). The aim guide is one straight
line per pulse. **All three may be for the same one** (sneed 2026-12-26): a locked pulse bends after its target in the air (`kKnellBend`), so the second and third find a body where
the last one has thrown it, and each push comes on top of the last. A thrown body's hitboxes fly with it (`Sim::setAloft`), for shots too. One marked who dies or leaves before their pulse goes is dropped; the pulse goes straight on.

**Frostbolt.** 45 m/s in a straight line, 36 m, 14 frostbite, half to machines. Where it strikes, a small burst of the cone's own cold (`Frost.h`) shuts who is there in ice for 3 to 6 s;
the first blow breaks it, as with the cone.

**Starless maw.** A ball of black reaching 6 m every way for 12 s, up to 18 m away (`DarkZone`).

- Dark is one rule, in `Cover`: a line of sight that goes through it is shut as thick smoke shuts it, for anybody but its caster's own side, allies of the colony included (`sideOf`). So turrets, mechs, animals and raiders lose whoever is in or behind it, and stop
  shooting at them. Machines are blinded like everybody.
- It fills the room it is opened in, goes out by open doors and round corners, never through a wall; looked at again every half second, so opening a door lets it out.
- Every 1.5 s it bites everybody in it, own people too: 4 frostbite, a fifth of that to machines. The other side walks 60% slower in it, the caster's own side at its usual pace. It puts out fires.
- Enemies told of it by the charge get out of its way like any other charge ("Getting clear").

**Blink.** The way is a real path (`SpellSystem::blinkWay`): floor to floor, at most 1.35 times as long as straight, a step of 1.2 m at most, so up stairs and ramps, never through a wall, a shut
door or into a thing or person. It ends at the farthest free place of it. They arrive with the pace they had.

**On screen.** `UArcaneFxSubsystem` draws what the sim says; nothing is recorded.

- Streaks (`SpellStreak.ush`, `M_SpellStreak`): knell as Baldur's Gate 3 has it (sneed 2026-12-26): two wound strands of sea-green light with
  lightning and black rags about a white head, limbs of black smoke that curl up round the caster (`SsGather`) and a burst of splinters on the struck (`SsBurst`), with strong green lights at the hands, along the way and at the blow; frostbolt a cold breath with frost in it, blink violet threads along the way they took. One box each,
  marched in the shader, in metres.
- The splinter: `FrostShard.h`, a real crystal with flat faces, in the cone's ice material. The ice on the struck is the cone's.
- The maw: the live gas again (`KInk` in `LiveGasKernels.ush`): black ink that swells, folds and puts out tongues round people and walls. It takes one of the two live places; a third is a still
  shape of the same look (`Still`). Its own side sees the same black, thinner only within 3.5 m of the eye, with folds that drift past whoever stands inside (`See` 1).
- Outlines: `USpellSightSubsystem` marks who and what stands in a maw of one's own side, and `M_MawOutline` (art step `mind-art`) draws them over the black: enemies red, own people and allies green, structures yellow,
  calm animals pale. Everybody else's eyes get neither.
- Air: haze rings on the knell's pulses and blows, and where a blink leaves and ends.
- Bodies: `CastMotion` kinds `Knell` (right, left, right palm), `Bolt` (over the shoulder), `Maw` (both hands up and pulled apart downwards) and `Blink` (a duck and a lean, and the same coming out).
- Aim guides: `Knell`, `Frost`, `Maw`, `Blink` in "The aim guide". Only while aiming, only the player.
- Sounds: 17 cues `Spell_Knell*`, `Spell_Frost*`, `Spell_Maw*`, `Spell_Blink*`. **Stand-in tones until real ones are made.**

Tests: `MoreSpellTests.cpp`, `CastMotionTests.cpp`. Smoke test `spells`: phases `spells_knell`, `spells_frostbolt`, `spells_maw`, `spells_blink`. Films without the game: `tools/spellfilm`.

The void rift, which only enemies open so far, has the same live gas: [void-rift.md](void-rift.md).

## The body in it

sneed, 2026-12-24: casting is an effort of the whole body, fluid, in time with the spell, and it works while walking and running. One
system does it for every spell there is or will be: `ColonySim/CastMotion.h`, plain C++, the same code in the game, the tests and the films.

| Spell | What the body does |
|---|---|
| Fireball | The right hand holds it up on the open palm; the left strokes round it like tending a hearth, quicker as it takes. Shoulders, hips and face go with each stroke. Wound up and thrown with the whole back |
| Thunderbolt | One hand strains slowly up from the hip in three heaves as if the sky hung on it, then tears it down like a chain as it strikes |
| Cone of cold | The whole body shoves it out (sneed 2026-12-25): coiled back over the rear leg with both hands at the chest, then the left foot steps out, the rear leg drives up onto its toes, hips, back, shoulders and both arms go forward behind the blast, and it kicks back into them. Running, there is no step: hips, back, shoulders and arms go into it over the stride |
| Blizzard | Both arms come up from low at the sides and stir the sky round over the head, wider and harder, the body turning under them; then they tear it open like a heavy curtain, down and apart |
| Crushing wave | Down into the knees, both hands low as if under a great weight; they haul it up out of the ground to over the head, then the whole body goes forward behind both palms and shoves it off |
| Braced (not a caster's) | Whoever stands in a storm leans into the wind, chin down, one forearm before the face. It grows and goes with the wind on them |
| Telekinesis | The hand is on what it holds, the shoulder goes after it, the body leans against the weight and goes with its swing; both hands over 110 kg |

- `Motion` turns the spell's own numbers (how far it is, thrown or not, where it is aimed) into where hands and trunk want to be. All of it follows on springs that can't
  overshoot, so it can be broken off, turned or begun again at any moment without a jerk. It is only followed through if it really went off.
- `Rig` lays that over the animation: hips, back, neck and head share it, the feet stay where the animation has them, the arms are solved last. Any body with a trunk, arms and legs.
- In the game: whoever draws an ability calls `USpellSubsystem::CastWith(caster, input)` each frame while it is cast and simply stops calling at the end.
  It runs on the sim's time and is laid on by `FPawnCastNode`, after the hands' other goals and before the no-clipping rule.
- Standing, a foot may step, off the ground and at a set time (`Motion::stepOut`), never slide. Walking and running, the feet are the clip's.
- The bent air of telekinesis hangs on the grip, not on the motion: it is drawn whatever the caster does. Only what lies behind it is bent, so the thing held stays sharp.
- A new spell: add a `Kind` and one function that says where the hands and trunk go. Then `python3 tools/spellfx/casting.py check` (every spell, standing, walking and running, seven bodies,
  broken off at several moments: feet, clipping, jerks, what is left at the end) and `Tests/CastMotionTests.cpp`.

## The bolt

Every `LightningStrike` the sim sends is drawn by `ULightningBoltSubsystem`, a thunderbolt's or a flashstorm's. The shape is
`colony::lightningBolt`: one crooked channel out of the cloud and branches that fork down and never touch the ground. A faint leader
feels its way down, the channel lights, goes out and lights again two or three times (branches only the first time), then cools from
straw to dull red. The light comes from the channel, so shadows swing out from the spot. `Spells.Flash` turns the flash down.

- No two alike, by one rule: `colony::boltStyle(seed)` takes everything that differs from the strike's own seed: how far it leans, how
  crooked, how many branches and how wide, the tint, one to six strokes with uneven gaps, and whether the last one goes on burning.
- Before one that is called down (`CallDown`): the cloud above flickers and faint feelers come down and die high up, more often as the
  strike comes nearer. Over the spot there is nothing: no ring, no column and no light (sneed 2026-12-24).
- Where it goes in, the air bursts: the gas below, coloured as plasma and white steam, not as fire.

## Live fire

sneed, 2026-12-24: the burst must not be a recording played back; walls, things and people have to shape it. So a fireball's burst is
worked out while it happens, on the graphics card, by the plugin `game/Plugins/LiveGas` (its own, for shaders must be known before the game's module loads).

- What it does: a box of 128 x 128 x 128 cells that grows with the fire (2 to 5 cm a cell for a small one, up to 17 for a full one).
  Each step carries the hot gas along, burns its fuel, lets heat rise, curls it, pushes it apart where fuel burns and then finds the pressure that gives
  the air its room (four grids, coarse to fine). Solid cells let nothing through, so in a room it fills the room, runs along the ceiling
  and comes out of the door and the window. A blast front lifts dust where it can be seen from the burst; twelve burning pieces fly out with trails.
- What is solid: `ColonySim/FireSolids.h` gives walls as thick as they are drawn, open doors, broken windows, roofs, rock, trunks and
  furniture; `fireBlocksKey` changes when a door opens or a wall breaks, and the box is filled again at once. People are capsules that also drag the gas along.
- One text for both: `Shaders/Private/LiveGasKernels.ush` (the physics), `LiveGasLook.ush` (what it looks like) and `LiveGasPlan.h` (sizes, times,
  steps) are what the game runs and what `tools/spellfx/live.cpp` and `look.cpp` run in the cloud for previews. Change them there and look first.
- In the game: `FLiveGasFire` (one burst), `USpellGasSubsystem::StartLive`, material `M_SpellLive`. `Spells.LiveFires` (2) burn live at once, within
  `Spells.LiveMetres` (70) of the eye. Any more, or farther off, are played from the recording below, which knows no walls.
- It never jumps: when the box grows, its cells grow by small steps, and grain, edges and light are measured in metres, never in shares of the box. (sneed saw it leap 0.8 s in: everything
  hung on the box's size.) After any change to the look or the plan: `python3 tools/spellfx/steady.py <look> <folder of .liv>` compares every frame with the one before.
- Its price is in the GPU stat `LiveGas`; a frame works out six steps at most and takes longer steps when it is behind. Not measured yet.
- Damage is not its business: `CombatSystem::explode` stops at walls by itself.

## Blast wind

`ColonySim/BlastAir.h`: every explosion sends out a front of moving air, a hard shove and then a weaker pull back, less with distance, little of
it through a roof. `UWindSubsystem::Blow` keeps them (six at once) and whatever asks for the wind gets it: strand hair, worn clothes, flags,
curtains, smoke. Plants whip by `UGroundTouchSubsystem`, bodies and loose things are thrown by `UBlastFxSubsystem`, a fireball's shock at about half strength.
The camera shakes by distance (`UShooterFeelSubsystem::OnExplosion`). A new thing that should feel a blast asks `UWindSubsystem::GetVelocityAt`.

## The gas

The ball in flight, the clap of a thunderbolt and bursts far off are fire simulated beforehand, not pictures on cards. `tools/spellfx/gas.cpp` works out in the cloud how hot fuel blows
out, burns, rolls up, rises as a mushroom and turns to soot; two files come out, `assets/spells/burst.gas` (48 pictures over 4.8 s, each a
block of heat and soot) and `flight.gas` (a ball flying, 32 pictures that loop). They are in Git, 16 MB. The art step `spell-art` makes
volume textures of them with the light worked out (`SpellGas.h`); `USpellGasSubsystem` marches through them, so the fire has depth, dark
folds and a far side, and can be walked round.

- Held beside photographs of real fuel fires: bright cells between black folds, whole patches already cooled to soot, thick black smoke
  under the last flames. `Sooty` in the material does that, more of it as a burst ages (`BurstSooty`); at first it is nearly all flame.
- Any other explosion can have it: `"visual": {"burst": "gas"}` in its damage type.
- The simulation again: `g++ -O3 -march=native -ffast-math -fopenmp -std=c++20 tools/spellfx/gas.cpp -o gas -lz`, then `gas burst 0.8 burst.gas`
  (minutes to a quarter of an hour on 4 cores) and `gas flight 0.9 flight.gas`. Size and timing are in `SpellGasShape.h`; the art step stops if they don't match.
- One shadow-casting light for each burst, as bright as the fire is at that moment. `Spells.GasSteps` (60) is the price of the marching.
- The game's own fires on things that burn are another system and stay as they are.

## Cinders

`SpellCinders.h`: a burst flings out a few hundred glowing pieces, a ball sheds them as it flies. They arc, slow down, bounce, lie glowing and
go out. At most 900 at once, all one mesh and one draw, worked out on the processor, no light of their own. They bounce off the ground, walls and roofs.
The fire hides those inside and behind it (`Past`). They set nothing alight; the sim does that. `Spells.Cinders 0` turns them off.

## Free hands (one rule for every cast)

Whatever is cast needs empty hands: `CombatSystem::needHands(pawn)` each step it does. The gun or blade goes back to its place on the
body (12 steps), the cast starts when the hands are free, and a moment after the last one it is drawn again. Nobody shoots or strikes
meanwhile. Telekinesis asks for it too. `Snapshot` has it as `hands`; `UWeaponDrawSubsystem` holsters by it. A new ability only calls `needHands`.

## Twister

Key `/`, 40 mana. A whirlwind up to 40 m away that goes on the way you were looking for 18 s. The ground shows its path. What it does: [cyclone.md](cyclone.md).

## Chain lightning

sneed, 2026-12-27: 30 mana, strong on the first, up to four leaps, 15% less each, at once, to enemies within 10 m in line of sight. Key `'`.

- **Whom** (`SpellsChain.cpp`): whoever they are locked on to, else whoever the crosshair meets, else the enemy nearest to the way they aim, within 25 m. Then the nearest
  enemy that can be seen from the last one struck. Nobody twice, never own people. People don't stop it; walls, rock and the ground do. A force field takes it and ends it.
- **How hard**: 45 electric, then 38, 33, 28, 23; stuns (0.8 s, machines 1.5 s and half as much damage again). All of it in one step of the sim.
- **On screen** (`ULightningBoltSubsystem`, `lightningLeap`, `leapBeat`, `leapArcs` in `Lightning.h`): each leap strikes several times in half a second, never the same way twice.
  The first is the thickest and brightest; the later ones are thinner and straighter, so who struck whom can be followed. The light stands up to 1.15 m off the body, on the side
  the bolt came from: a light inside or against a body burns it out to a flat white shape. Then arcs crawl over the limbs, smoke, burnt cloth.

## Flight

sneed, 2026-12-27: "fly is like levitation", 20 seconds. Key Backspace, 25 mana (ours). The key again: down now.

- **Rules** (`Levitate.h`): up 1.3 m by itself, then where they like: 8 m/s, 14 with sprint, up with the dive or jump key, down with crouch, up to 40 m over the ground. Walls, roofs
  and trunks stop them, doors open. Hands are free: casting and shooting work. Three seconds before the end it falters; then it sets them down gently from any height. Knocked senseless, they drop.
- **The body** (`FloatMotion.h`, laid over the animation in `PawnCastNode`): hangs upright, legs loose, leans into the way it goes, never quite still. No flapping, no swimming.
- **Round them** (`ULevitateSubsystem`): dust and leaves pressed away as they rise and land, grit and leaves that come up under them and hang there (`LiftedGrit`), slow rings in the
  air, and a faint shimmer close round them. Nothing glows.

Nobody but the player casts these two: no AI casts any spell of this list yet.

## Singularity

sneed, 2026-12-27: "a gravity spell that acts like a singularity that sucks things in (everything loose, but some weaker rigid structures would get sucked at it and flex), 30 mana, lasts 8 seconds". Slot 18 (Delete). Every other number is ours.

- **One formula**, `ColonySim/GravityWell.h`: how hard it pulls (46 m/s² right by it, half of that at 4.5 m, nothing past 14 m), how it opens (0.45 s) and
  draws together at the end, how what falls in goes round, how far what stands leans. The sim, the screen and the films all ask it.
- **Rules**, `GravitySystem` (`Gravity.h`, numbers in `Rules/GravityRules.json`). It hangs 2.4 m over the floor, 1.7 m under a roof; at most four at once.
  - *Loose things* near it are picked up and fly by the one rule for flying things (`FlungSystem`); up to 400 kg all fall alike, heavier ones slower. When it shuts it lets go of them.
  - *People*, your own too, but never its caster: they walk slower away from it; within about 7.5 m a standing body loses its hold (crouched and lying ones hold longer)
    and falls in as any thrown body does (`ThrowSystem`); in the last two metres it wrings them, 5 blunt twice a second. Those who see it get out of its reach.
  - *What is built* bears what it bears in a storm (`CycloneSystem::bears`). Under that it leans and groans; over it, it breaks and is sucked in. A wooden wall gives way within about 4 m,
    glass earlier, thin roofs peel off within about 4 m; granite bends and holds. Trees go by the thickness of their trunk.
  - Not affected: vehicles and flying craft.
- **On screen**, `UGravitySubsystem`. `SingularityLook.ush` works in a ball of 6 m: a pure black ball, and space round it drawn in, dragged round and
  run through by waves that wind inwards, so that all that lies behind it and the ground are seen bent. **It gives no light, nothing glows round it and nothing is mirrored in it** (sneed 2026-12-28: "just have a black hole with no light and the
  distortion effect", "no reflection or shine"). True lensing was tried: close to the black it shows the scene upside down, which looks like a glass marble. What stands before its middle is never bent. It samples the
  finished picture, so other see-through things (fire, smoke) behind it aren't in it.
  A small one hangs over the palm while it is called.
- **Leaning walls**, `FGravityFlex`: every board, stone and post near it is tilted by itself, its foot fixed (`gravity::leanOf`), roofs corner by corner; when it shuts they swing past and come to rest, and each is
  put back exactly. It works on the instances of wall kits and buildings through `FIsmDiff::GetIds`. Doors that slide and parts that turn stay upright.
- **What it tears off** flies by `UCycloneSubsystem` (`CycloneDebris.h`): each piece finds its own ring and is slowly ground up. Plants, smoke, cloth, hair and pebbles go by
  `UGravitySubsystem::AirAt`, the wind that would press as hard (`UWindSubsystem`, `ULooseSubsystem`).
- Console: `Gravity.Steps`, `Gravity.Flex`. Films without the game: `tools/singularity` (`film_sim.cpp`, `film.py`, `comp.py`).

## Time stop

sneed, 2026-12-28: 50 mana, 90 seconds to wait, "freezes time for 5 sec with sound distortion you can act everything else freezes ... literally everything stops including explosions, except what you do. your projectiles etc
move until it hits something so you'd see the beginning of an explosion". Slot 21, bar 20 (Num 4). The charge (1.1 s) and the way down after it (0.9 s, before they cast again) are ours.

- **Rules** (`SimTimeStop.cpp`, `StopFor` in `Things.h`). `Clock::steps` stands still and `held` counts instead, so no timer anywhere runs on; `ran()` is both. Each system asks `Things` who is stopped:
  only the caster walks, shoots, strikes, reloads, casts. What leaves their hands flies until it touches something. Damage is done at once; what follows from it (falling, flying off, burning, bleeding) waits
  until time runs. It ends early when the caster is gone, down or no longer played. No other map runs on meanwhile. A save made in the middle keeps it; the autosave waits.
- A new system that moves things by itself must skip what is stopped, and one that keeps a time must keep it in `steps`. `TimeStopSpellTests.cpp` compares the whole world before and after.
- Nobody but the player casts it.

### Time stop: the look

- **The world's clock** (`Rim3DSlowTime::SetStop`, run by `UTimeStopSubsystem`): Unreal's own clock comes to rest in 0.14 s, so water, leaves, flames, cloth and physics stop by themselves, and is eased up again in
  0.22 s. The caster's body and all that hangs on it run in real seconds (`BodySeconds`), the player's view and hands too (`PlayerSeconds`).
- **Any new effect** takes its frame from `EffectSeconds(World, Age, Delta)`: what the caster begins in stopped time runs at full pace for 0.07 s, runs down by 0.26 s and hangs there: the first moment of a burst, a flash, a splash.
- **The cast** (`Motion::halt`; sneed: "like dio. that put their arms out float a bit and shout then go back on the ground"): drawn together, fists before the chest, for the first 0.45 s; then all of it opens, arms flung wide,
  chest up, and they float a third of a leg's length off the ground; time stops while they hang there, and they are set down with knees that give. The shout is the caster's own race's angry shout (event `shout`, half way through the charge).
- **The bent space** (`TimeStopLook.ush`, material `M_TimeStop`, art step `time-stop-art`; sneed: "theres a huge distortion field as its cast"): a ball that swells to 16 m round the caster from the moment the arms open. Land, sky and people behind it are
  drawn in, turned and pushed about in waves; its rim is a lens. It is gone 0.4 s after time has stopped. In first person its middle lies ahead of the eye. The caster (custom stencil 49) is never bent, nor seen twice.
- **Grey**: the whole picture at once, the moment time stops, and its colours back at once when it runs (sneed: "instantly rather than a pulse out"). Whoever cast it, what they wear and hold keep theirs. Settings > Graphics has a tick box for the
  grey (`Look.TimeStopGrey`); the bent space stays either way.
- Films without the game: `tools/timestop/film.py` and `comp.py`, with the same shader text.

### Time stop: the sound

Every sound that is playing runs down like a tape brought to a halt (0.42 s), hangs silent and is spun up again (0.26 s), music too (`USoundSubsystem::UpdateStoppedTime`). What the caster does sounds as always; a sound that
begins farther off than 2.5 m from them gets its first 0.12 s and hangs. Five cues of its own: `Spell_StopCall` (1.1 s, all through the charge), `Spell_StopHit`, `Spell_StopHold` (loop), `Spell_StopLast` (0.9 s, begins that long before the end), `Spell_StopRuns`.
## Shockwave, Blast wave, Dragon's breath

sneed, 2026-12-28. Shockwave: 20 mana, "a quick raise of the right foot arms up then a stomp and roar", a sonic boom in a large cone "with alot of force pushing everything back", weaker the further it goes, "like wind".
Blast wave: "blasts a 5m radius around you with fire with great force burning and igniting everything near you. can be toggled to not hit friendlies (or stuff you own!)". Dragon's breath: 30 mana, a deep breath, then
"a quick cone of fire infront of you ignitin everything with force as well", short reach. They wait 10, 20 and 20 seconds by his rule for cheap and dear spells. Blast wave's 30 mana and every other number are ours.
Keys Num 5, Num 6, Num 7 (slots 20, 18, 19).

| | Shockwave | Blast wave | Dragon's breath |
|---|---|---|---|
| Cast | 0.75 s, held back while the foot is up | 0.5 s | 0.55 s |
| Goes | 26 m, 34 degrees to each side | 5 m all round | 8 m, 1.9 m to each side at its end, for 0.7 s |
| Does | throws, 10 blunt right by it, a fifth of its force left at its end | 30 to 16 burn, throws, lights whoever and whatever burns | 30 burn, drives back, lights |

- **One formula**, `ColonySim/SurgeFront.h`: where the front is at any moment and how much force is left there. The sim, the screen and the films all ask it.
- **Rules**, `SurgeSystem` (`Surge.h`, numbers in the `surge` block of each def). Everything is hit as the front reaches it, not at once. People fall by the one rule for thrown bodies (`ThrowSystem`), loose things fly by
  `FlungSystem`. What is built, glass and trees meet the shockwave as a storm (`WindMeets.h`, the rule `CycloneSystem` uses too), with `load` as its pressure. Walls stop all three. The breath runs in parcels, as the cone of cold does, so it splashes and rolls round corners.
- **Whom they spare** is one rule for every spell now, see "Friends and buildings".
- **The body**: `CastMotion`, kinds `Shock`, `Ring`, `Breath`. The mouth opens with the roar and the breath (`USpellSubsystem::GetOpenMouth`, `ASimPawnActor`).
  The breath (sneed 2026-12-28): clenched fists forward as they breathe in, then a slight crouch with both arms flung back while the fire comes, and a long smooth recovery. The fire starts 8 cm **in front of the lips** of the drawn head, a kin's muzzle counted (`USurgeSubsystem::MouthOf`), never in the head.
- **On screen**, `USurgeSubsystem`. The shockwave's front bends what is seen through it, whitens for its first metres and carries earth off the ground (`SurgeLook.ush`, art step `surge-art`); gusts go with it for grass, hair, cloth and smoke
  (`UWindSubsystem::Blow`). Ring and breath are live gas (`FLiveGasFlame`): the fire is driven outwards or out of the drawn mouth and does the rest itself.
- Console: `Surge.Steps`. Films without the game: `tools/spellfilm` (`shock`, `blast`, `breath`) and `tools/surge`.
## Entangling roots

sneed, 2026-12-28: "roots burst out over a target and wrap around it constricting them, it has to adjust to the target size. it restrains them like a stun for 5 seconds. the roots are destructible but offer
no protection. 10 mana", cooldown 10 s. Slot 22. Every other number is ours (listed under `ours` in the def).

- **Rules**, `RootSystem` (`Roots.h`, numbers in the def's `spell.roots`). A tap throws it at whoever is under the crosshair, holding shows the ring first. It needs ground within 4 m under the feet, so nothing that flies high.
  Bound is the same stun as ever: no walking, no hands, no dodging. Thrown again at the same body it holds for the whole time again.
- **Destructible, no cover.** They are no thing on the map: no shot stops at them and no path goes round. A shot through them, a blast beside them, fire, and every hurt to the one they hold tear at them;
  at nothing left they are free at once. Heavier bodies are held for less, tanks not at all ("Frost nova", held by weight). Bigger bodies get thicker roots with more hit points.
- **One wrapping rule**, `RootShape.h`, for a child, a man with a rifle, a muffalo or a mech: the screen hands it points of the skin that is really drawn, in the pose it has. From these it makes a field of distance to the body, and every
  strand climbs along that field at its own thickness away from the skin. Nothing in it knows a kind of body, so a new creature needs no work. Horns,
  spikes and tufts don't hold the roots out: they close on the body under those and only go round the thin thing itself. `tools/rootfx/rootfx.py check` measures how deep any strand sits in ten bodies
  (people at most 8 mm, the biggest and shaggiest a few places of 1 to 3 cm, in hair and between plates).
  A strand that has lost the body ends there, it never grows off into the air (test: 12 seeds on three bodies).
- **On screen**, `URootsSubsystem`. The skin is read once (`BodySkin`, shared with the ice), the wrap worked out beside the game, then eight lots of strands grow, tighten, strain and wither. Animals and mechs stand stiff in them and heave;
  people pull against them with the whole body (`cast::Kind::Bound`). Torn, the lots come off as loose wood by the one rule for loose things.
- The bark and the broken earth are scans (`RootLook.ush`, art step `roots-art`). Console: `Spells.RootsMetres`. Films without the game: `tools/rootfx/film.py`.
## Meteor

sneed, 2026-12-28: "summon a meteor, 70 mana. It spawns from high above and takes about 7 seconds but crashes with great force. Short cast time, 2 minute cooldown. A fiery rock that strikes at terminal velocity
and can punch through roofs and multiple ceilings, it conflagrates too, and the meteor itself explodes, losing chunks; if it hits solid ground the whole thing explodes and damages the ground beneath it."
Slot 25 (Num 9). Every other number is ours (`Rules/MeteorRules.json`, `Abilities.json`).

- **One formula**, `ColonySim/MeteorFall.h`: a stone 2.4 m wide, 25 tonnes, falls as fast as the air allows such a stone, 311 m/s, on a slope of 58°. So it starts 2.2 km up its way when it is called and is there 7 seconds later.
- **Rules**, `MeteorSystem` (`Meteors.h`). It goes where it was sent; nothing turns it aside. At most three at once. It can't be called under a mountain or on a level below ground. Whom it spares: "Friends and buildings"; with buildings spared it goes through a roof without a hole.
  - *Roofs, floors and walls* on its way are holed (1.7 m round) and don't stop it. Each costs it 12% of itself, takes four burning lumps off it, hurts who stands within 3.5 m of the hole and starts fires on that storey.
  - *Solid ground* stops it, and it bursts: an Explosion of the damage type `Meteor`, 12 m, 150 in the middle, twice that on buildings; everything within 7 m may catch fire; 18 lumps are thrown out, which burn where they land.
    The ground is left with a hollow 4.4 m to the rim and 1.5 m deep, with a wall round it, also where it had been levelled for a house. Round it the ground is burnt, as by any fire (`Fire::scorch`), and that fades in 6 days. In deep water there is a splash, no fire and no hollow.
    `MeteorSystem::scars` keeps where the ground was broken up (the last 48, saved).
  - *Everybody sees it coming*: from 4 seconds before it strikes, people who can get clear do (`GrenadeDanger`), from 1.8 seconds the ones who only hear it too. It hurts your own as well.
- **On screen**, `UMeteorSubsystem`. The rock is a lava boulder with its cracks aglow (`MeteorGlow`). `MeteorLook.ush` has the rest, marched through: `MeteorTrail`, its fire and its smoke. The fire goes with the rock and is out when it strikes.
  The smoke belongs to the air (sneed 2026-12-29: "its a hot rock, its not a geyser stream"): each puff is born where the rock was, stays there, and only widens, thins, rises (`MtRise`) and drifts with the wind (`MtDrift`), also while the rock still falls and seen from far.
  Over the hollow hangs the burst's dark smoke. The live gas ends after 6 seconds, so `MeteorPall` (material `M_MeteorPall`) takes over from 2.6 seconds on, while that fades: no source, no stream, the whole cloud only widens, lifts, drifts and tears for some 20 seconds more. All of a meteor's smoke keeps the one wind it began with.
  Nothing runs along the trail: what tells puffs apart hangs on where they were born alone. The oldest, highest ones go first (after some 14 seconds), the last by the ground after some 30. `tools/meteor/puffs.cpp` proves it in the code, `follow.py` in finished pictures; `MeteorEarth`, the earth it throws up, worked out from where each clod must have started to be where it is now. The burst itself is the live gas of the fireball.
  Its light runs shadows over the ground, the ground trembles for the last three seconds. Hot stones lie in the hollow for a minute and a half, then sink away.
- **The broken ground** (sneed 2026-12-28: the hot parts fade until only the ground is left, damaged). `ColonySim/MeteorGround.h` makes one skin over the hollow from the scar's seed: slabs tipped outwards on the rim, clods, a melted and cracked floor,
  loose lumps out to three times the hollow, never over floors, walls, rock or water, and laid afresh when somebody builds or digs there. It is worked out beside the game and drawn within 160 m. Material `M_MeteorGround`: the terrain's own scanned mud, burnt and baked (`MeteorSoil`).
  It glows from the cracks and is dark after about 45 seconds (`MeteorEmbers`), smokes for 75, and the black washes out in 6 days: then it is bare torn soil. The game's own rules see only the hollow; the skin is to look at.
- **The ground shakes**: a blow that runs out from the strike at 150 m/s, felt up to 240 m, a jolt and then a rolling that is weaker the farther you stand (`Shake`, `UShooterFeelSubsystem::AddShake`). Dust jumps off the ground where it goes by, out to 46 m.
- **What it breaks** flies outwards by `UCycloneSubsystem`, falls as wrecks do (`UWreckSubsystem`).
- **Its sound** is there all the way down and gets louder and higher; `Spell_MeteorClose` starts 1.5 seconds early so that its scream is cut off by the blow.
- Console: `Meteor.Steps`, `Meteor.Lumps`. Films without the game: `tools/meteor` (`film_sim.cpp`, `film.py`, `look.cpp`, `comp.py`; `ground.cpp` for the broken ground).
## Blizzard

sneed, 2026-12-30: "aim a blizzard at a location (large circle 5m radius then creates a blizzard at the location howling frigid wind pelting down ice and freezes the area -50C it slows pawns in the area by 5% every sec
while they are in it (and blizzard lasts 10 seconds) it creates frost and does light damage to enemies it creates a frigid icy storm cloud over it to unleash it ... ice and effects thaw over 10 sec after application and increase as pawns are in it."
Slot 29, bar place 31 (Num /). 35 mana, 30 m, a cast of 1 second and 2 damage a second are ours. It waits by the one rule.

- **Rules**, `BlizzardSystem` (`Blizzard.h`). It breaks loose over its spot and stays there. Three may blow at once; a fourth makes the oldest die down. It stands still in stopped time.
  - *Cold and slow* take everybody in it, the caster too: a twentieth of their pace each second, so half after ten, 75% at the very most with one storm after another. Two storms over one spot chill no faster than one. Outside, or when it is over, all of it goes in ten seconds, however much it was.
  - *The ice* (damage type `Frostbite`) strikes once a second whom the spells don't spare (`Spares`), never its caster; a quarter of it to machines.
  - *The air* in it is 50 below (`airAt`), in rooms and outside, so whatever goes by temperature notices. It puts fires out bit by bit.
  - *Walls* keep it out: it spreads from its middle through what is open (`Blizzard::cells`), looked at anew twice a second, so a door that opens lets it in. Under a roof the cloud hangs at 2.5 m, else at 7.
- **One formula** for the sim, the screen and the films: `blizzard::strength`, `rime`, `windAt` in the same header.
- **On screen**, `UBlizzardSubsystem`. During the cast the cloud gathers over the spot; the storm takes over the same cloud. `BlizzardLook.ush` marches through all of it in one box: cloud, driven snow, veils of wind (material `M_BlizzardLook`).
  Hail and splinters are real little shapes that fall on the wind, strike and skip (`BlizzardIce.h`). Rime grows over the ground from a scanned snow crust (`M_BlizzardGround`), and melts from the thin places first. The cloud throws a shadow. Plants bend in it (`UWindSubsystem`).
- **People in it** brace (`cast::Kind::Braced`) and turn white: `Rime` in `M_GrimeOverlay`, the layer that already holds their dirt and blood. Animals too, unless they wear marks of their own or have a cut-out coat.
- **What it costs** is bounded: two storms are drawn in full, any more with half the steps and no hail; one box, one ground mark, one draw per kind of splinter. Console: `Blizzard.Steps`, `Blizzard.Hail`.
- Art step `blizzard-art`, then `blood-art`. Films without the game: `tools/blizzard`.

## Shadowbolt

sneed, 2026-12-31: "throw a inky highly detailed powerful bolt of energy at a target. does full damage to target it hits (if any) the small aoe of inky dark void mist does minor (15%) of the base damage. 20 mana ... fiers straight and if
its hits anything it explodes ... it has the arrow when aimed the cast time is brief ... you slow a bit moving to throw it ... its not a seeking bolt but curves slightly so its dodgable. base damage 30 ... magical / elemental damage".
Slot 30, bar place 32 (Num *). Range 36 m, 28 m/s, 9 degrees of curve, a cast of 0.45 s and mist of 2.2 m are ours. sneed on the first film: a casting move of its own, and "a bit bigger" (1.4 times, 31 cm across; `spell.ball` and `spell.radius` in the ability menu).

- **Rules**, in `SpellSystem` beside the frostbolt (`gloom` in `SpellsMore.cpp`). It flies straight but for a slight bend that is settled the moment it leaves the hand; it never turns after anybody. Whatever it meets breaks it: body, wall, ground, force field.
  Who is struck takes 30, everybody else in the mist 15% of that; walls keep the mist out. Friends by the one rule below.
- **It shoves** whom it strikes by the one pushing rule (pushing.md), as 60 kg at 10 m/s would (`spell.shove`, ours; less for one thrown half gathered): a man reels back two or three steps and flinches, an elephant stands.
- **Its own move**, `CastMotion` kind `Shadow`: both hands drag the dark in from the sides and press it at the right hip, back bowed; then a sling from the hips across the body, the left arm flung behind.
- **Its own damage**, `Shadow`: elemental, with its own resistance beside fire, cold, toxic, electric and psionic (armour.md).
- **On screen**, `UArcaneFxSubsystem`: `SpellStreak.ush` kind 6 the bolt with 6.5 m of trail, all as wide as `spell.ball` says, laid along the way it really came, 7 in the hand, 8 the cracks of light as it breaks. The mist is worked out live (`KGloom`, `USpellGasSubsystem::Gloom`), black, with violet light only in its cracks;
  without room for one there are puffs. The aim guide is look 9.

## Frost nova

sneed, 2026-12-31: "works like the wow one - a big aoe freezes things at the ground rooting them lasts up to 8 seconds heavier things break free sooner (2 sec) ... beyond a certain size ie tanks they're not affected. does very minor chill damage. 20 second cooldown 20 mana."
Slot 31, bar place 33 (Num -). 8 m round the caster, a ring that runs at 18 m/s, 3 damage and 10 hit points of harm to crack the ice are ours.

- **Rules**, `FrostNovaSystem` (`FrostNova.h`). The ring starts when the palms are down and takes hold of whoever it passes; walls keep it out, and feet more than 1.2 m up are out of its reach. Only feet are held: no walking, rolling, jumping, dashing or climbing, but they shoot, swing, block and cast.
- **Held by weight**, `HoldByWeight.h`, one rule for this and entangling roots: whole time up to 90 kg, shortest from 5,000 kg (an elephant, the biggest mech), by the logarithm between, and not at all above 10,000 kg.
- **It is ice like any other**: it thaws by itself, three times as fast in fire, and breaks when whoever stands in it is hurt enough.
- **On screen**, `UFrostSubsystem`. The cold is worked out live (`KNova`), rime runs out over the ground with it (`M_BlizzardGround`) and melts in 9 s. The ice at the feet is a real solid made from the drawn skin of the lower legs (`ice::onFeet`), for any number of legs and any size, and comes apart like the cone's.
- **In the ring's front** ice crystals shoot out of the ground (`ice::onRing`), on open ground where nobody stands, and are melted after three and a half seconds.
- **Caught in stride**: the body lurches on at the waist and the arms go out for balance for 2.4 s (`StuckArms`); not with a weapon in hand.
- **Feet that stay**: `bFeetStuck` in `PawnAnimInstance`. No foot moves or turns whatever plays; a foot caught in the air comes down first; hips stay near enough for both legs; the body turns 75 degrees over them at most. Animals and machines neither walk nor turn.

## Who casts by themselves

Whoever knows shadowbolt or frost nova and isn't led by the player uses them (`FighterSpells.cpp`), by the player's rules: mana, waits, a weapon put away for it, a blow that breaks it. A nova when somebody stands within 3.5 m or it gets two and more, a bolt from 4 m to 80% of its range with a clear way.
Enemies know them only with the developer tick "Enemies cast spells too" (in normal play nobody has spells yet). A bolt that comes at people is a charge they try to get clear of (below).

## Crushing wave

sneed, 2026-12-31: "spawn a large wave of water like a powerful ocean surf wave in front of the caster and launch it with some speed. its real water with water physics ... the damage it does is small but it
knocks stuff over and has alot of force ... it also douse flames ... the water disappears slowly after 15 sec but wetness lasts normally like rain" and "it can also knock down buildings etc too but it depends on strength force etc".
Slot 34, bar place 36 (Scroll Lock). 25 mana. Its size (3 m high, 9 m wide), speed (11 m/s), way (24 m) and force are ours. It waits by the one rule.

- **The water** (`WaveWater.h`): how deep it stands and how fast it runs, half a metre to a cell in a square of 36 m that goes with the spell, twice a step (the shallow water equations). Magic only lifts it out of the ground and
  drives the crest for its 24 m; the rest is water: it runs downhill, piles up at what holds, goes round it, pours through any gap, falls off an edge. In 15 s the ground has drunk it. No water stays in the map. The same on every machine, and saved.
- **Rules**, `WaveSystem` (`Waves.h`). It stands still in stopped time. Three may run at once.
  - *People, beasts and vehicles* go by weight (`Push.h`): the share of them that stands in water, times its speed. A man flies about 5 m from the full wave, an elephant gives ground. 6 damage at the most, once. Never its caster; friends by `Spares`.
  - *Loose things* are swept along by the rule for loose things.
  - *What is built*: the water presses on it with its depth and with its speed (`depth + v²/2g`), and that is held against what the piece bears, the same measure as for a storm (`CycloneSystem::bears`): material, thickness, roof, neighbours. So there is
    no "times ten against buildings": thin boards and glass go at once, granite is scratched. `spell.wave.press` is the one number for it. What gives lets the water through in the same step.
  - *Fire* goes out where it is deeper than a hand. *Wetness*: the ground dries in 4 hours of the game's time, people in 40 minutes, as after rain (`wetAt`, `wetOf`).
- **People see it coming** and run clear to the side, as from a grenade (`warn`). No AI casts it: none casts any spell of this list yet.
- **On screen**, `UWaveSubsystem`. One flat mesh whose dots `WaveLook.ush` lifts to the water, crest leaning over and all; the engine's own water shading (`M_WaveWater`); foam that rides on it and thins out into lace; one box of mist (`M_WaveSpray`);
  drops that fly (`WaveDress.h`); wet ground as a decal per 40 m of map (`M_WaveWet`). Planks and bricks of what broke float and roll in it (`CycloneDebris::wash`). Hair and cloth stream with it (`UWindSubsystem`).
- **What it costs** is the same whatever it hits: two pictures of 72 by 72 dots sent each frame, one mesh, one box of mist, a few hundred drops. Console: `Wave.Steps`, `Wave.Drops`.
- Art step `wave-art`. Films without the game: `tools/wave` (`film_sim.cpp`, `motion.py`, `film.py`, `look.cpp`).

## Psychic scream

sneed, 2026-12-27: living enemies in a cone cower in fear or flee a bit, 25 mana, 4.5 seconds. Key End, waits 25 s (ours). It goes where the crosshair is, 0.55 s after the key.

- **Whom** (`DreadSystem`, `Dread.h`): enemies with a mind that can be reached (people, animals, monsters; not machines, not the psychically deaf), 35 degrees to each side, up to 12 m.
  The front runs at 40 m/s, and each is taken when it gets to them. Walls, rock and closed doors stop it; force fields don't. Never own people. No warning, so nobody jumps clear.
- **What it does** (component `Terrified`): 0.3 s of flinching, then they cower (85% close by, 35% at the far end) or run straight away from the caster, at most 14 m, and cower
  where they stop or are cornered. Weapons are put away; nobody shoots, strikes, casts or thinks. Harm doesn't end it, and it does no harm. After 4.5 s they go on as before.
  A cowering one is held by the ordinary `Stunned`, so whatever ends a stun ends this. Other effects can use `terrify()`.
- **On screen**: the scream is kind 5 of `SpellStreak.ush`, one box with the ray marched through it: skins of light that race out one after another (worked out, not searched for, so
  they stay sharp), rays out of the head that beat like a scream, and darkness behind them. `UArcaneFxSubsystem::DrawScreams` adds haze rings that bend the air, two lights and a gust.
  At each victim something of them is torn out behind the head. People cower with the motion `CowerInTerror` (clip `ScreamCower`: head jerks back, hands to the ears, down into a trembling half crouch) and a frightened face; animals lie flat.
- **The caster's body**: `cast::Kind::Scream`. The hands press the temples, the back curls, then the head is thrown forward and the hands are torn away. The mouth stays shut:
  the player's character never speaks, so neither look nor sound may be a voice.

## Dimensional door

sneed 2026-12-30: "creates a portal you place in the distance (up to 133m away) ... like the portal in the game portal but circle shaped ... the portal is 3d, so no
matter how you look at it, it looks like you're looking at it front on". 30 mana, eight seconds, 3 m across. Slot 28, bar place 30, key NumPad `.`

**Playing it.** Hold the key: a cord of light runs off to where it will open, a loop round it at every metre, a bigger one at every fifth, the biggest at every tenth, with
the metres beside the ball. It sits on the ground like the heroic leap's mark; the **middle mouse button** changes to free air, where the **wheel** pushes it nearer or
farther. Let go to cast, right button to call it off. One end opens 2 m before the caster, the other where it was aimed. One pair at a time: a new one shuts the old.

**The rule (sim, `PortalWay.h`, `Portals`).** The two ends are balls, and the space in one is the space in the other, moved over: whatever crosses the surface of one from
outside goes on from the same spot of the other, with the same heading and speed. No turning, so nothing to work out for the eye or the body.
- It opens from a pinhole within 0.4 s and lets nobody through before that (step 12); it draws together over 0.35 s.
- **Through go:** people, animals that fit (under 2.9 m tall, 2.5 m wide), whoever jumps, flies, glides or is thrown, loose and falling things, furniture that falls, bullets,
  arrows, grenades, spells that fly, and water. **Not:** vehicles and aircraft, blasts, flames, gas, beams, sight (nobody aims through it; it hides what stands behind it).
- Out of an end in the air you fall (`Parkour::runOffFrom`), and take the harm of that fall. What is inside when it opens stays on its side.
- **People and the AI** take it as a short cut (`Pathfinder::setDoorway`, `wayThrough`): when they can be at an end before it shuts, it saves over 6 m and a fifth of the way,
  and the drop at the far end is one they would jump. At most two such looks a step.
- **Water** that stands at one end runs out of the other: a hole that size, by the height of the water over it (`Flood`), falling if that end hangs in the air.
- Events: `open`/`opens` (the ends), `through`, `water` (cubic metres a second, at the end it leaves), `shut`/`shuts`.

**On screen (`UPortalSubsystem`, `DoorLook.ush`, `M_Door`, art step `door-art`).**
- A second camera stands to the far end as yours does to the near one, after your camera has moved. Its picture is laid in the ball point for point, so the window is round and
  right from every side and nothing jumps as you go in. Its size goes by how big the ball is on the screen; farther than 400 m or out of view, none is taken. No door in a door.
- Nine threads of light round the edge, sparks, thin colours as on a soap skin, and the air bent out to 1.6 times the ball (sneed: "a bit of a distortion field around it").
- **Whoever walks in** is drawn before the window till they are through (custom depth mark 50, `SpellFxData::StencilDoor`), so nobody is cut off by the glass.
- **Your own body goes first, the camera after it:** the pawn is on the far side at once (aim and all), only the camera component stays behind and looks at you through the
  window till it is in the ball itself (`AProtagonistPawn::PassDoors`, `UPortalSubsystem::CameraBack`). Everybody else's last seen place is moved over with them
  (`USimSubsystem`), so nobody glides over the way between.
- Water out of an end in the air is a falling stream in the waterfall's own material.
- Sounds `Spell_Door*`: `tools/make_door_sounds.py`. Console: `Portal.Size`, `Portal.Lumen`, `Portal.Show`.
- Film without Unreal, with the same shader text: `tools/door`. The cord: look 8 of `SpellGuideShader.h`, `tools/spellguide/preview.js`.

## Friends and buildings (one rule for every spell and move)

sneed, 2026-12-29: "a friendly toggle (or structural toggle) in some settings somewhere to minimize collateral (this applies to all of these abilities)".
Two switches, on the settings page "Spells and moves": **Spare friends** (on at first) and **Spare buildings and goods** (off at first).

- Code: `Spares` (`Sim::spares()`). Every spell and move asks `spares(by, thing)` before it hurts, pushes, freezes or lights anybody or anything; fire asks
  `ground(by, cell)`: with buildings spared none is laid within 2 m of one. **A new spell must ask too.**
- They hold for whoever fights on the player's side; an enemy's spells spare nobody. A friend is anybody who is no enemy. Wild animals aren't friends, and
  whoever is locked on to is always hit. Whatever telekinesis throws hits what it hits. They are saved with the game.
- They replaced the blast wave's own switch (Ctrl and its key).

## Getting clear (one rule for every charge)

Anything that is plainly being charged up is a warning in `FighterSystem::setWarnings`: what will strike, where, how wide, when, and
where it can be seen. A fireball counts from about a third of its size, a thunderbolt by the caster's raised arm and, in the last second, by
the air crackling over the spot, telekinesis while a thing hangs over people. Fighters who have it before their eyes with nothing in between (200
degrees, or within 1.5 m) take their moment to understand, then run out of the circle, as they do from grenades. Bystanders do the
same. Someone looking away, or behind a wall, doesn't know. A new attack adds its warning and nothing else.

## A new ability

1. A def in `data/defs/Abilities` with its number key (`slot`), mana, cooldown and `kind`. The bar and the tick boxes list it by themselves.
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
