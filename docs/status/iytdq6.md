# iytdq6: beliefs for every faction, the Party Line, towns of 60 houses (2026-12-24)

On top of `mks6fz-more` b359403b (holds the gore of 65ojmo and the voices of hewip4). Built in the cloud, **no PR until the line is clear, never compiled in Unreal**.

- **Customs** ([customs.md](../design/customs.md)): 16 factions, all data. Gifts are worth what they make of them (some insult), caravans carry their own goods,
  guests comment on what they see, their dead want a certain burial, clothes, one holiday each.
- **The Party Line** ([party-line.md](../design/party-line.md)) replaces the Hollow Choir: night calls to lonely colonists, a hediff that ends in walking off, the
  operation *seal an ear*, people who come home changed, a door that is further along with everyone they take, operators with three powers.
- **Towns** ([faction-towns.md](../design/faction-towns.md)): the largest tier of every style has 60 houses, one number per style. New style `PartyLine`, 76 new pieces.
- **Unreal**: Factions window shows the creed, a Customs button and the state of the door; the gift window what they like; debug scene "Party Line town". uecheck clean. Emblem: a brass horn on a chair.
- **The Guess** is in the game ([party-line.md](../design/party-line.md) "The Guess"): modelled, rigged and moved by rule, one of it behind raids of 1500 points and
  up. New for anyone: a faction's `brings`, `race.tireless/sightless/unfeeling`, a tool's `windup`, `rig.gait` and `rig.carry`, hands as feet in `LegPlant`.
- Old saves: a faction called HollowChoir no longer exists; nothing with it was ever merged.

**Before the PC test**: unpack `iytdq6/town-kit.tar.gz` (project files; replaces sodt7p's pack) into `Rim3D_Codex`, and `iytdq6/party-guess.tar.gz` too,
then codex-models, codex-art and animal-art.
Smokes: trade_gift, hud, buildings, sites, load. Look at first: frame time with a whole 60-house town in view (22,000 to 34,000 dress pieces), headset and
back rig on their bones, the doorway of `TW_LineDoor` (it can be walked through).
The Guess, to look at first: its hands on the ground at full speed and over sandbags (not sliding, not turned the wrong way round), whether its 0.46 s blows came in at
60 pictures a second, its neck in a hard turn. Smokes: animals, melee. Spawn it with the developer menu's event for the Party Line at 1600 points.
**Second pass, 12-24** ([monsters.md](../design/monsters.md)): `race.monster` (Guess, hive insects): never down, whole while alive, the killing blow tears what it
struck. `race.hunter` (Guess): smart hunting, measured over 93 raids. New save section "hunters". Unreal: `ASimAnimalActor::TearFlesh`, `FSimMachineWreck::MeasureCut`,
`MeasureWound`, `TearOffBone`; torn ends checked in Blender with the game's own shapes, never in Unreal. Look at first on the PC: a Guess killed by a blade at a leg
(limb flies, both ends raw), by a shot in the trunk (open flank with ribs), by a grenade (nothing left but bits), and one loaded dead. Smokes: animals, melee, gore.
Cloud, 12-24: every test passes but one, "Town children: a few of them live in Thalassa" (children stray into the market, one jump). It fails the same with this
branch's monster data switched off, so it comes from the packed branch: a child's way home (`TownChildren::goTo`) may lead through a place it must not enter.
