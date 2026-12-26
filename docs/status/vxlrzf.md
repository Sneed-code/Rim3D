# Main quest three: somebody who knows the ship (2026-12-25)

sneed 2026-12-25: after the ship, find somebody who knows something about it. Tamsin explains the radio; a masked voice answers later and wants
nine people first; then a hidden village, three days, its leader's head, and the chip in it. Built and tested in the cloud, **never
compiled in Unreal**. No PR until the line is clear. Design: `docs/design/story.md` ("The stranger", "A village that comes up", "Quest items"),
`scenes.md` (scenes that belong to no thing, things held in the hand).

- **Chapters move**: 4 `Story_Stranger` (new), 5 `Story_ColdDeck` (was 4), 6 to 8 planned. A save that is already in the cold deck stays in it.
- Sim: step goals `Ask`, `Wait`, `People`, `Reach`, `Kill`, `Head`, `Scene`; `StoryChief` (one named person of a faction, there once);
  `World::addSettlement`; `makeVillage`; quest items (`giveItem`, no things on a map); event `StoryScene`; quest command `scene` and, for tests,
  `advanceStep`; save section quests 7 and a new one, `storyChiefs` (older saves load). Tests `StrangerTests.cpp`.
- Data: `Story.json`, `StoryLogs` `Call_Stranger_1` to `_4`, `QuestItems/`, scenes `TheRadio` and `TheChip`, faction `LowWater` (Bask, Marl Longnoon),
  thing `ShipRadio`, two topics and three remarks of Tamsin's.
- **The village stands on world tile 76, 30** if that will do (`village.prefer`). The thread "Fix the world map and highways" keeps that tile
  free; once its `World::reservedTile("lizard village")` is in the same branch, use it in `Sim::makeVillage` in place of `prefer`.
- Unreal: `FilmSubsystem` (loose scenes, grip, held parts), `WeaponDrawSubsystem` (weapon away meanwhile), `HandsOnSubsystem` (F at the body, F to
  answer), `PersonaSpeechSubsystem` (calls on screen, one speaker after the other), `QuestPanelSubsystem` (button for the call),
  `InventoryPanelSubsystem` and `CharacterProfileSubsystem` (quest items).
- **Before the PC test** unpack `vxlrzf/longnoon-models.tar.gz` (project files) into `Rim3D_Codex`; art steps codex-models and codex-art
  make the rest. The people of Bask need the lizard-kin pack (`klsapb.md`), their houses the town pack (`5vezlm.md`).
- Credit: the head is made on "Model 59B - Sling tailed Agama" by DigitalLife3D, CC BY 4.0.
- Smokes: quests scenes profile load handson. Look at: `Scene.Play TheChip` indoors, outdoors and at night: the cord runs out of the fist and not through the
  fingers, the head hangs still enough to read its face, the scar faces the camera, the chip comes out of the slit; `Scene.Play TheRadio`; F at Longnoon's
  body; the head's picture in the bag; a call on the screen beside the health and weapon boxes; the village on the world map.
- Voices: each line can name a sound with `voice`; the stranger's needs a mask that hides man or woman.
- Not yet: Longnoon's own head on Longnoon's body is a lizard-kin head like others, not this very model.
- Cloud check 2026-12-25: all 3,557 unit tests and the 48 other checks pass, `check_defs.py` and `uecheck.py` clean.
