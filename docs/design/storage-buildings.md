# Storage buildings and bunk beds (2026-12-15, thread hko25u)

sneed: "storage props must show the items actually stored in them, not baked-in contents"; bunk beds sleep two.
Part of the preset buildings (`docs/design/preset-buildings.md`).

## Storage buildings
- A building stores items on its own cells when its def has either:
  - `building.storeShows: {"slots": N, "stores": [groups]}` (the preset kit): N stacks in all, over its whole footprint;
  - RimWorld's `building.storageStacksPerCell` (the shelf: 3): that many stacks on each cell, every item.
- `stores` names groups in `Rules/StorageRules.json`. An item is in a group by its `thingCategories` (`Apparel`: any
  item with an `apparel` block), its stuff categories, a parent def anywhere up its chain (`Def::parents()`), or its
  defName. No `stores`: every item.
- Storage buildings store at `StorageRules.buildingPriority` (Preferred, RimWorld's shelf default), so haulers move
  things from Normal stockpiles onto shelves. A shelf standing in a stockpile follows the shelf's rules for its cells.
- Hauling: `JobSystem::roomFor` lets a storage cell take a stack onto a same-def stack with room, or a new stack while
  the building has a free slot; `place` and `placeCarriedAt` add to the matching stack, never another def's.
  `findStorageCell` looks at storage buildings at their priority, nearest first, like stockpile cells.
- Storage cells must be walkable (kit storage props are PassThroughOnly), as pawns stand on the cell to put down and
  pick up, as with RimWorld's shelves.
- A broken or knocked-over storage building stops storing; its stacks stay on the floor where they were (they spill)
  and get hauled elsewhere.
- Not yet: per-building storage settings (priority and filter set by the player), the armour stand's mannequin, the
  fuel tank gauge and storage doors that open while a pawn uses them.

## Showing what is stored
- The kit's storage models carry `Slot01`, `Slot02`... sockets; `make_preset.py` copies them into
  `visual.storeSlots` (`at` in metres in the model's frame, `size` the slot's box).
- The snapshot gives each item on such a building `storeOn` (the building) and `storeSlot` (its order among the stacks
  on the building, by entity). Unreal (`BuildingSubsystem`) draws one model of the stack at that socket, turned with the
  building and scaled down to fit the slot's box.

## Bunk beds
- `building.bunk: true` with `sleepingSlots: 2` on a 1 x 2 bed. Beds hand out slots as before (slot i is footprint cell
  i, so the two sleepers never claim the same cell), but the snapshot puts both over the bunk's middle and gives
  `bunkTier` (the slot). Unreal lifts each sleeper to `visual.sleepHeights[bunkTier]` (m; `make_preset.py` reads the
  model's `Sleep0`/`Sleep1` sockets, else 0.45 and 1.55).

## Poses: how a rack holds a thing (sneed 2026-12-26, armoury)

A slot (`visual.storeSlots.N.pose`, from kit `storage.pose`) can say how things are held. The game turns the thing by its own box, so a new
weapon needs no numbers. Rule: `colony::storePlace` (`StorePose.h`, `StorePoseTests.cpp`); drawn by `UBuildingSubsystem`.

| Pose | Longest side | Thinnest side | For |
|---|---|---|---|
| `stand` | up (a gun's muzzle up) | along the rack | rifles in a row |
| `hang` | up | towards the wall | blades and shields on a wall |
| `show` | along the rack | front to back (sights stay on top) | heavy guns in cradles |
| `lie` | along the rack | up | pistols in a case |

Without a pose a slot works as before. New groups in `StorageRules`: Guns, Melee, Ammo (shells and grenades for now; add new ammo items
there), Subcores. A vat with another shape says where its body floats in `visual.vatBodyAt`
and how much bigger each weight of body is drawn in `visual.vatBodyScale`.
