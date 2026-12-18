# Job: remake the spacer energy guns (charge rifle, charge lance, pulse laser, needle gun, heavy charge blaster)

Remake these five to the gun contract. Inputs: `old/<Def>/` (old model, contact sheet; the pulse laser has no model
yet, so design it new). These are far-future military weapons: real materials and finishes, cooling fins, cell
housings, cables, small status LEDs. Glow only in `_Emissive.png` and a greyscale `T_<Def>_ChargeMask.png` the game
fades with charge or heat; never a glowing toy.

| Def | Muzzle from grip origin | What it is |
| --- | --- | --- |
| `Gun_ChargeRifle` | 55.8 cm fwd, 5.2 cm up | Pulse-charge rifle: fires bursts of charged shot from a swappable 24-shot power cell in a mag well ahead of the grip; charging lever on the left primes the capacitor. |
| `Gun_ChargeLance` | 73.7 cm fwd, 15.7 cm up | Long-barrelled spacer rifle that fires one powerful charged bolt; rail-like twin barrel with capacitor rings that glow as it charges; cell behind the grip (bullpup). |
| `Gun_PulseLaser` | about 60 cm fwd, 6 cm up | Spacer laser rifle firing three-pulse bursts; focusing lens stack at the muzzle, heat sink fins, top-loading cell. New design. |
| `Gun_NeedleGun` | 66 cm fwd, 4 cm up | Gauss needle rifle: fires a single fast flechette; coil stack under a slim shroud, a 20-needle cassette mag, folding front sight. |
| `Gun_HeavyChargeBlaster` | 121 cm fwd, 12 cm up | Huge two-handed charge blaster (normally mech-carried; a strong person can carry it): long cooling shroud, ammo/cell backpack-style pack on the side, side handle, burst fire. |

Extra clips beyond the core set: `CellOut`/`CellIn` replace MagOut/MagIn (`Cell` bone, `<Def>_Mag` = a full cell and
`<Def>_MagEmpty` a drained cell with dark indicator); `Chamber` = prime the cell (lever, switch or slide), event
`ChargeUp`; `Fire` includes vent motion (`Vent_*`) and the event `Shot`; `Overheat` (vents open fully and stay 1.5 s,
then close) for the blaster and pulse laser; `Jam` = a cell fault (cell half ejected), `ClearJam` = slap it home and
prime. No casings: `CasingOut` is a small vent puff instead (the needle gun has none at all).
