# Nine monsters of stone, iron, wood, clay, fire, ice and glass (2026-12-27)

sneed (2026-12-27): "id like to see variations of fantasy world monsters ... quality fluid movements physisc etc. and dismemberment on death as a thing too like other monster."

- **Golems**: the Tor (rock), the Firebox (iron), the Hogshead (casks), the Slip (wet clay): [golems.md](../design/golems.md). **The Gutterfiend**, a gargoyle that waits as a statue and really flies:
  [gargoyles.md](../design/gargoyles.md). **The Old Growth**, a walking oak: [old-growth.md](../design/old-growth.md). **Fire, ice and lightning**: the Slagheart, the Calving, the Fulgurite: [elementals.md](../design/elementals.md).
- Three looks each, with a shape of their own: 27 models. Movements, 86 sound cues, incidents, hitboxes, texts.
- **Dead ones come apart in lumps cut from their own skin**, eight ways by one table (`BodyShards.h`). Any other body can use it.
- **Animals and monsters with wings fly**: a `flight` block and a `Fly` clip is all it takes (`ASimAnimalActor::PlaceFlying`).

**Never compiled in Unreal yet**; `uecheck.py` and `simcheck.py` are clean. No PR: it goes in a pack when the coordinator says so.
