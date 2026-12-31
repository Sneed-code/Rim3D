# Living economy (2026-12-24)

sneed 2026-12-24 (from the list of missing features). On top of mks6fz-sky. Cloud only, no PR until the line is clear. Full text:
`docs/design/economy.md`.

- Sim: `Economy` (14 kinds of goods in every trading town, troubles, raids, wagons and trains as numbers); `TradeSystem` asks it for prices; saved
  and hashed. Other maps use the colony's. Selling now never pays more than buying (sculptures did, with the best haggler).
- Data: `Rules/EconomyRules.json`, one more slider in `QuestTuning.json` (`economy.swing`).
- Unreal, **never compiled**: arrows, reasons and line totals in `TradePanelSubsystem`; town prices, goods on the way and news in
  `WorldScreenSubsystem`.
- PC smokes: `trade`, `trade_gift`, `hud`, and the one that opens the world map. Look at the trade window: does the reason fit beside the price?
- **Any new way to trade must charge by `TradeSystem::quote` and go through `trade()`**, or it opens a money loop.

# Goods wagons and freight trains you can meet, guard or rob (2026-12-24)

sneed 2026-12-24 ("do 1 - 3", number 2). On top of mks6fz-more. Cloud only, no PR until the line is clear. Full text: `docs/design/convoys.md`.

- Sim: `ConvoySystem` (Convoys.h) turns a load of the living economy into people, animals, wagons, trucks or a standing goods train while somebody
  of the player's is on a tile of its way, and back into numbers after. Wave down, trade, guard for pay, hand over, attack, unload; robbers and
  enemies come for it too. What is taken is gone from the economy (`Economy::rob`), moves prices and costs goodwill.
- Data: `Rules/ConvoyRules.json`. Developer menu: Spawn an event, "goods wagons". Tests: `Tests/ConvoyTests.cpp`.
- Unreal, **never compiled**: `ConvoySubsystem` (models, panel), packs and harness on `AnimalActor`, two goods cars in every train
  (`RailwaySubsystem`), letters, carts on the world map, smoke `convoys`.
- **Before the PC test**: unpack project files `dprq3q/wagons-pack.tar.gz` (sha256 e99b78e5295f7964b3c5701a194da7a7553ddd6db666776bcac1fc2ff331444f)
  into `Rim3D_Codex`; the steps `codex-models` and `codex-art` do the rest. New art step `convoy-packs` (Blender, five short runs, before `animal-art`)
  fits packs and harness to the horse, buffalo, camel and elephant: **read its log for `PACKS WARNING`** (something cuts more than 15 mm into the animal).
- PC smokes: `convoys`, `trade`, `trains` if there is one, `hud`. Look at: do packs sit well on muffalo, yak, camel and elephant (here only the horse was
  the real model); does a trailer's eye stay on
  the truck's hook in a bend; do wheels touch the ground on a slope;
  do two trucks on a narrow jungle road keep out of the trees.
- Trucks tow a goods trailer (`DrawTrailer`), hung where the truck's own model ends (`GetTowHook`, found when first drawn, one log line "a trailer hangs").
  Packs and harness are skinned to each animal's own body by one rule (`tools/wagon/fit_packs.py`, `ASimAnimalActor::SetGoods`). Maps under 256 m have no world roads, so everything comes with pack animals there.
- **Merging with the connected world** (mks6fz-world), not built together yet. `Trains`: keep both sides; `show()` stays, `update` goes through it, and
  `along(pass)` must return the world branch's `along(route, pass.s, pace)` (times `pace` for the speed). `OtherMaps`: keep the `convoys_->setEconomy(...)`
  line for joined tiles too. `UAircraftSubsystem::GetTowHook` should ask that branch's `FindMachine(Id)`, not `Machines.Find(Id)`. A load leaves one tile and is met again on the next by itself (`EconomyFreight::at`). `ConvoySubsystem` draws moving things
  only and drops them by itself at the swap: watch one wagon over the line in `joinedwalk`.
