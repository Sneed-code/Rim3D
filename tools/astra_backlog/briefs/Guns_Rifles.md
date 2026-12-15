# Job: remake the rifles and SMGs (assault rifle, heavy SMG, hellcat rifle, bolt-action rifle, sniper rifle)

Remake these five two-handed guns to the gun contract. Inputs: `old/<Def>/` (old model, contact sheet; size and a
starting idea only). Make all five.

| Def | Muzzle from grip origin | What it is |
| --- | --- | --- |
| `Gun_AssaultRifle` | 61 cm fwd, 7 cm up | Gas-piston 7.62 mm-class battle/assault rifle, 30-round curved steel mag, side-folding stock (open in rest pose), non-reciprocating left charging handle, picatinny top with a simple 1x red-dot, muzzle brake. |
| `Gun_HeavySMG` | 36.5 cm fwd, 9.6 cm up | Big-bore .45-class SMG, 30-round straight mag, roller-delayed blowback, top tube receiver, rear cocking tube handle on the left (`ChargingHandle` locks back in its notch for the HK-style slap), retractable stock, vertical foregrip. |
| `Gun_HellcatRifle` | 44 cm fwd, 8.7 cm up | Compact frontier bullpup 6.5 mm-class, 30-round polymer mag behind the grip, ambidextrous forward charging handle, integral suppressor shroud, small magnified optic; dark grey polymer with one sand-tan accent. |
| `Gun_BoltActionRifle` | 69.5 cm fwd, 3.2 cm up | Classic bolt-action hunting/service rifle, wood stock, 5-round internal box loaded by stripper clip or singly, turn-bolt with a bent bolt knob, iron sights. |
| `Gun_SniperRifle` | 89.5 cm fwd, 12.6 cm up | Modern heavy-barrel bolt-action precision rifle, 5-round detachable box mag, chassis stock with adjustable cheek riser and monopod, large scope with flip caps, bipod, muzzle brake. |

Extra clips beyond the core set:
- Assault rifle, heavy SMG, hellcat: `Fire` bolt carrier cycles; `FireLast` bolt held open (heavy SMG has no hold-
  open: its `FireLast` = Fire, `Dry` from closed, and its `Chamber` = handle back, lock in the notch, slap down).
  `ChamberRelease` (bolt release pressed) where the gun has one; `Chamber` with the charging handle.
- Bolt-action rifle: `Fire` (shot only), `Cycle` (bolt up, back, casing out on `CasingOut`, forward, down; the game
  plays it after every shot), `BoltOpen`, `ClipLoad` (stripper clip of five pushed down into the magazine, clip
  removed; ship `<Def>_Clip`), `LoadOne` (one round thumbed in), `BoltClose` (round up). No `MagOut`/`MagIn`; its
  `Check` = bolt lifted and drawn 1 cm.
- Sniper rifle: `Fire`, `Cycle` as above, `MagOut`, `MagIn`, `Chamber` = full bolt cycle; `BipodDeploy`,
  `BipodFold`, `ScopeCapsOpen`.
