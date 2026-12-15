# Job: remake the heavy guns (LMG, minigun, incinerator)

Remake these three to the gun contract. Inputs: `old/<Def>/` (old model, contact sheet, and the old BRIEF.md where
there is one). This **replaces the minigun and LMG part of the `NeonRemake_GunsCore` backlog job**: if that job's
outputs are in `old/` use them as the starting point. No rainbow heat tint and no toy colours.

| Def | Muzzle from grip origin | What it is |
| --- | --- | --- |
| `Gun_LMG` | 78 cm fwd, 11.8 cm up | Belt-fed 7.62 mm-class light machine gun, 60-round soft or hard box on the left feeding a disintegrating-link belt, top feed cover with feed tray, quick-change barrel with carry handle, bipod, open bolt. |
| `Gun_Minigun` | 88 cm fwd, 16.5 cm up (support hand sits 14 cm to the left on a side handle) | Man-portable six-barrel rotary gun, electric drive, 250-round ammo box hanging under the left side feeding by a flexible chute, two handles (rear trigger grip, side grip), heat glow only as a separate `T_Gun_Minigun_HeatMask.png` near the muzzles. |
| `Gun_Incinerator` | 64 cm fwd, 10.8 cm up | Pressurised napalm flamethrower: wand with a pilot light at the nozzle (`S_Pilot` socket), a swappable fuel canister (`Cell` bone plays the canister) under the barrel with a quick-connect and pressure gauge. |

Extra clips beyond the core set:
- LMG: `Fire` (bolt cycles, belt steps one link: `Belt_01..NN` shift, a link and a casing out on `CasingOut`);
  `FireLast` (open bolt stays back); `CoverOpen`, `BoxOut` (empty box off), `BoxIn`, `BeltOn` (first rounds laid in
  the tray), `CoverClose`, `Chamber` (charging handle back, bolt held back); `BipodDeploy`, `BipodFold`;
  `BarrelSwap` (optional, if time allows). No MagOut/MagIn.
- Minigun: `SpinUp` (0 to full speed in 0.5 s, event `SpinUp`), `SpinLoop` (one full revolution, loopable),
  `SpinDown` (1.2 s); `Fire` = one round through the feed (the game plays it over the spin); `BoxOut`, `BoxIn`,
  `ChuteOn`; no `FireLast`, `Chamber` = a feed button pressed.
- Incinerator: `Fire` (valve and nozzle pulse), `Ignite` (pilot lights, event `ChargeUp`), `CellOut`/`CellIn` (the
  canister twists a quarter turn and drops), `Chamber` = pump the pressure lever 3 times. Its `Jam` = a clogged
  nozzle; `ClearJam` = a sharp knock and a burst of flame (`Shot` event).
