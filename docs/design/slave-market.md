# The slave market: buying and selling people

sneed 2026-12-22: "the city needs a slave market too". Two halves: rules that let any trader who deals in people buy and sell them, and
a place in Thalassa where a dealer always does. It builds on the slave rules of `prisoners.md` and the trade rules of `trade.md`.

## Who deals in people

A visit whose `TraderKinds` def lists `Prisoners` under `sells` has people for sale; under `buys` it takes the colony's. That word was
already in the data on `Slaver` (free hold caravans and bases). A trade ship never does: nobody is on the ground to hand a person over to
(RimWorld's slaver ship lands them; not here yet).

- `Slaver` caravans and bases bring 1 to 3 people along (`SlaveMarketRules.brought`, ours).
- The city's market has the trader kind `SlaveMarket` and a visit of its own beside the town's. Its people don't wander: `Visit::range` is 0.
- People for sale are pawns with `Visitor{role Slave}`, of the pawn kind `MarketSlave`: always adults (18 and over, tested), unarmed, and with no clothes of their own (sneed 2027-01-02: being undressed is an ordinary state of
  anybody in this game, as after stripping). Once bought they dress by the colony's outfit rules like everybody else. They take no part when the
  town turns hostile, and nobody shoots at them.
- Empty stalls fill up when the town restocks (`settlementRestockDays`). Sold people walk to a free stall.
- Hostile to the Concord: the market is shut (`startSlaveMarket` starts nothing).

## What a person costs

`TradeSystem::personValue`, RimWorld's market value (https://rimworldwiki.com/wiki/Human_resources, https://rimworldwiki.com/wiki/Market_value):
1750 (the race's `stats.marketValue`) times

| Factor | |
|---|---|
| Health | 0.2 at nothing left, 1 when whole |
| Each capacity (sight, moving, ...) | 0.6 when gone, 0.5 to 1 when weakened |
| Average skill level | 0.2 at 0, 1 at 5.5, 3 at 20, straight lines between |
| Traits | `statOffsets.marketValue` of `Traits.json` |
| Beauty | +20% a point |

never under a tenth, plus the implants' own value. Then the trade factors of `trade.md`: the colony buys at 1.4, sells at 0.6, the negotiator's
Social and a town's 2% on top. Numbers in `data/defs/Rules/SlaveMarketRules.json`.

## What happens

`TradePersonCommand{visit, negotiator, pawn, buy, map}`, one person at a time, all or nothing.

- **Buy:** silver off the map, the person becomes the colony's slave at once (`PrisonerSystem::takeSlave`: start suppression, slave work limits). It has
  no side to run back to, so freeing it or a rebellion sends it off as nobody's.
- **Sell:** only the colony's prisoners and slaves who can walk to the trader. The trader must have the whole price in silver. Every colonist
  but a Psychopath gets `KnowSlaveSold` (-3 for 4 days, up to 5 at once, RimWorld), at home too when it was sold in the city.
- Event `PersonTraded` ("bought" or "sold"). Views: `VisitView::people` and `buysPeople`. Panel: the lists "People" and "Your prisoners and
  slaves" in the trade window, one button each.
- Trades and gifts struck while another map is on screen now carry that map's tile (`USimSubsystem::Submit`). Before, the panel sent them to the
  home colony, where they failed.

How they stand, sit and walk in chains: `captives.md`.

## The place

`CityDistrictSlaveMarket.cpp`, pieces in `tools/citygen/district/slave_market.py`. The rule: the free 34 by 29 m plot on a street (not a lane) nearest to
the square, 45 to 130 m off, with room left for the row of houses that closes the square (`Packer::claim`, before anything is packed). Nothing
is parked or piled up in front of its gate. In Harbourside that is one block from the square.

| Part | Piece |
|---|---|
| Gate, 8 m wide with a 5.4 m arch | `DX_MarketGate`, `DX_CageLamp` |
| Empire emblem: medal over the gate, four banners beside the arch | `IS_Medal`, `IS_EmblemCloth` |
| Ten holding cells, gates slid open 1.3 m | `DX_HoldingCell`, `DX_CellNumber0..9` |
| Galleries and rooms over the cells | the city's own fronts, rails, vines |
| Sale stage under a glass roof, price board | `DX_SaleStage`, `DX_SaleCanopy`, `DX_PriceBoard` |
| Clerk's booth, benches | `DX_ClerkBooth`, `DX_MarketBench` |
| Shops either side of the gate, offices behind | ordinary lots; `LotKind::Office` has no shops |

The scene's people marked `captive`, `dealer` and `warden` are not crowd places: on the map they become the stalls, the dealer's place and the
guards' places (`CityGround::market`).

## Not here

Bidding, slaves with a past or a side of their own, buying back one's own captured colonists, a precept that likes or hates slavery, slaver
ships, anyone sitting on the benches.

Tests: `SlaveMarketTests.cpp`, `CityDistrictTests.cpp`, `CityGroundTests.cpp`.
