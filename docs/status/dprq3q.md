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
