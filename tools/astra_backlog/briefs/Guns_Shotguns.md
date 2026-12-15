# Job: remake the shotguns (pump shotgun, chain shotgun, tech shotgun)

Remake these three to the gun contract. Inputs: `old/<Def>/` (old model, contact sheet; size and a starting idea
only; the tech shotgun's old model followed a picture sneed liked, keep its overall shape and spirit).

| Def | Muzzle from grip origin | What it is |
| --- | --- | --- |
| `Gun_PumpShotgun` | 86 cm fwd, 7.8 cm up | 12-gauge pump-action, 6-round tube under the barrel, steel receiver, wood or polymer pump and stock, bead sight, side ejection port right, loading gate underneath, shell carrier on the receiver's left side with 4 spare shells. |
| `Gun_ChainShotgun` | 54.7 cm fwd, 13.2 cm up | Automatic 12-gauge combat shotgun, 10-round drum magazine under the gun, gas-operated, top carry handle with sight, left charging handle, heavy shroud. |
| `Gun_TechShotgun` | 86 cm fwd, 6.4 cm up | Spacer charge shotgun: fires one charged blast, then a power cell recharges (glow builds); swappable `Cell` behind the grip with a latch. |

Extra clips beyond the core set:
- Pump shotgun: no magazine. `Fire` = shot only; `Pump` (fore-end back, spent shell out on `CasingOut`, forward,
  next shell up on `RoundUp`; the game plays it after each shot); `LoadOne` (one shell through the loading gate into
  the tube, `TubeRound_01..06` shift); `ShellToPort` (an emergency shell dropped into the open port, then pump
  forward, for the empty reload); `Check` = pump 2 cm back and forward. `Jam` = a shell under the carrier, `ClearJam`.
- Chain shotgun: drum `MagOut`/`MagIn` (the drum rocks in front-first), `Chamber` with the charging handle;
  `FireLast` bolt held open.
- Tech shotgun: `Fire` (a shot and a vent puff, vents open on `Vent_L/R`), `Charge` (charging glow build-up over
  2.5 s, event `ChargeUp`), `CellOut` / `CellIn` (in place of MagOut/MagIn), `Chamber` = a priming switch flicked.
  Ship the glow as `_Emissive.png` plus a greyscale `T_Gun_TechShotgun_ChargeMask.png` the game fades in with charge.
