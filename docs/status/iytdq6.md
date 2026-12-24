# iytdq6: beliefs for every faction, the Party Line, towns of 60 houses (2026-12-24)

On top of `mks6fz-sky`. Built in the cloud, **no PR until the line is clear, never compiled in Unreal**.

- **Customs** ([customs.md](../design/customs.md)): 16 factions, all data. Gifts are worth what they make of them (some insult), caravans carry their own goods,
  guests comment on what they see, their dead want a certain burial, clothes, one holiday each.
- **The Party Line** ([party-line.md](../design/party-line.md)) replaces the Hollow Choir: night calls to lonely colonists, a hediff that ends in walking off, the
  operation *seal an ear*, people who come home changed, a door that is further along with everyone they take, operators with three powers.
- **Towns** ([faction-towns.md](../design/faction-towns.md)): the largest tier of every style has 60 houses, one number per style. New style `PartyLine`, 76 new pieces.
- **Unreal**: Factions window shows the creed, a Customs button and the state of the door; the gift window what they like; debug scene "Party Line town". uecheck clean. Emblem: a brass horn on a chair.
- **The Guess**: one monster, only a drawing so far (project files `iytdq6/`). Waits for sneed's word; not in the game.
- Old saves: a faction called HollowChoir no longer exists; nothing with it was ever merged.

**Before the PC test**: unpack `iytdq6/town-kit.tar.gz` (project files; replaces sodt7p's pack) into `Rim3D_Codex`, then codex-models and codex-art.
Smokes: trade_gift, hud, buildings, sites, load. Look at first: frame time with a whole 60-house town in view (22,000 to 34,000 dress pieces), headset and
back rig on their bones, the doorway of `TW_LineDoor` (it can be walked through).
