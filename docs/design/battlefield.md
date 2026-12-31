# The Debug battle

sneed (2026-12-03): "a scenario in debug where there's two factions of pawns, 30 each side, in a battlefield with
sandbags, structures, cover etc, two hostile factions that will engage to see how combat AI works. Half of the pawns are
naked, half have varying levels of gear, all have different weapons, including marine armor. Any changes to the whole game
apply to this, so don't make it a separate project: it's just placing pawns that auto generate like a random raid."

## How to start it

Command line only since 2026-12-29 (`-SmokeTest=battle`): it is the check of big battles. To watch a fight in your own game: F10,
Developer options, Spawn an event, **two sides that fight each other** ([dev-events.md](dev-events.md)). The scene loads inside the one game (`DebugScenes.cpp`, scene `battle`,
smoke test `battle` in `SmokeTestBattle.cpp`), so every change to fighting, bodies, gear and drawing shows here too.
The overseer camera starts over the middle of the field and the speed buttons work. A line at the top says how many of
each side still stand, are down, dead or fleeing, and the shots fired. **K** starts a new battle (a new seed: new people,
new gear deal, new layout). **F10** goes back to the title.

## 100 a side, every race (sneed 2026-12-26)

"add in the battle scene pawns of all races and increase the size to 100 vs 100". `perSide` (100) sets the size; the numbers of a side,
its gear, grenadiers, front and cover are written for `sides.count` (30) and grow with it. `lineages` lists who stands on both sides, dealt
round so that each side has about as many of each: 16 peoples, 6 or 7 of each, about 19 winged (harpies, Serpentrix, Buteos). A new race
needs its name in that list and nothing else. Winged people get every kind of weapon like the rest (guns, bows, blades) but no shield and
nothing on the back. How they fight in the air: [flight.md](flight.md) "Like crows", "Round behind them". What it costs:
[crowd-fps.md](crowd-fps.md) "100 against 100".

## You in the battle

sneed (2026-12-03): "add my character from the gun range there so I can participate (they never attack me but I can get
hit by stray shots)". You start as the gun range's player (the creator's woman, or `-GunRangePlayerLook=<file>`) at the
field's south edge, level with its middle, in third person facing the field: the range's rack of every gun and melee
weapon at your feet (number keys and the panel pick, as on the range), the assault rifle in hand, a jump pack with 300
chemfuel and five frag grenades. `colony::addBattlefieldPlayer` makes you a protagonist (`Sim::addProtagonist`) with
`NobodysTarget`: no fighter of either side knows you as an enemy, aims at you or goes for you, as with a prisoner or a
visitor (they keep you out of their line of fire as they do a friend), but shots that miss and blasts still hit you.
O goes to the overseer view and back. Test: "battlefield: you stand at the edge and nobody goes for you".

## What the sim does

`colony::setUpBattlefield` (`Battlefield.h`), on a sim started with the `Battlefield` scenario (no colonists, no
protagonist, a flat rainforest map of `BattlefieldRules.mapSize`, no wild animals):

- **The field**: plants cleared off a 100 by 70 m patch. Each side stands in a band 8 m deep, `sideDistance` (76 m)
  from the other, with **two sandbag lines** in front (`sandbagSegments` segments of `sandbagLength` bags with gaps, the
  second line staggered and further forward, some with a short arm back). Between the sides: **ruined buildings**
  (`ruins`, granite walls with two doorways and a quarter of the wall fallen) and **barricades** (`barricades`, side on,
  in ones and twos). All finished buildings with their full hit points (`Construction::complete`).
- **The fighters**: each side is a skirmish squad (`RaidSystem::startSkirmish`): every pawn made exactly like a raider
  (`makeRaider`, the same code `startRaid` uses: a whole person with traits and looks), fighting as an Assault raid that
  goes for the other side's start. Every faction is the enemy of every other, so the two squads fight each other and use
  the raid AI: squad morale (advance, hold, fall back, rout when half are lost), the fighter AI's cover, team play
  (suppress, flank, push, fall back), melee charges and lunges.
- **Gear**: `naked` (15) of each side wear nothing; the rest are dealt the `gearSets` (clothes, duster and hat, flak,
  flak jacket, **marine armour**, recon, cataphract), shuffled through the side. **Every fighter on a side has a different
  weapon**: the `weapons` list (21 guns from revolver to triple rocket launcher, bows and pila, 13 melee weapons from knife
  to zeushammer) shuffled per side.

Everything above is data in `data/defs/Rules/BattlefieldRules.json` (sides and factions, counts, gear sets, weapons,
cover). Tests: `Tests/BattlefieldTests.cpp` (the scene itself: 100 a side, every race, the winged ones shoot from the air and dive; and with 30 a side: 15 naked, at least one marine, 30 different weapons a side,
cover built, a new seed is a new battle, the sides close in and fight).

- **Drawn as real people** (sneed 2026-12-04: "I don't see any marine armour, just normal clothes, and no one naked"):
  the fighters were drawn as the plain orange mannequins, because only people from the character screen had a creator
  look, so nothing they wore (or didn't) could show. Now every person the sim makes at random (raiders, traders,
  wanderers, everywhere in the game) is drawn as the creator's random person, seeded from its looks
  (`Pawns.RandomPeople`, 0 goes back to mannequins). Marine, recon and cataphract armour are drawn as cargo trousers,
  a uniform jacket and a tactical vest over it in the armour's own colour (green, dark slate, steel; `visual.wornColor`),
  the flak jacket as jacket and vest; helmets as their models on the head. The heavy sets wear no trousers under the
  armour.
- **Grenadiers**: a side's `grenades` (`thing`, `fighters`, `count`) go to its first gunmen; the pirates have four
  with three frag grenades each, the clan none (RimWorld's tribals carry none).

## Seen in the cloud run (seed 7)

The sides meet near the middle about 30 s after the start; in the next half minute about 800 shots and 150 melee blows;
both squads rout once half are down, and the few left standing walk off.

After the 2026-12-03 AI pass (`team-play.md` "Holding the line"): gunmen stay behind the bags (half as many push), the
pirates' grenadiers throw four or five frags a battle, and the last fighters left hunt each other down instead of
standing about. The melee half of each side still sprints across in about 13 s, so the fight is mostly decided in the
first minute. The skipped doctest "battlefield: AI audit" prints what each side does every 13 s.
