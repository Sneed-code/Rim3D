# Job: remake the launchers (grenade, incendiary, smoke, EMP, toxbomb, triple rocket, doomsday)

Remake these seven to the gun contract. Inputs: `old/<Def>/` (old model, contact sheet; size and a starting idea
only). Five are break-open or single-shot launchers and must still look like **different weapons** at a glance
(shape, colour bands on rounds, sights); they may share inner parts.

| Def | Muzzle from grip origin | What it is |
| --- | --- | --- |
| `Gun_GrenadeLauncher` | 42 cm fwd, 5 cm up | Single-shot break-open grenade launcher, wood or polymer stock, flip-up ladder sight, olive-drab steel. Round: frag grenade with a gold ogive. |
| `Gun_IncendiaryLauncher` | 42 cm fwd, 5 cm up | Same family, heavier barrel with a heat jacket, red-banded rounds, a stencilled flame warning. |
| `Gun_SmokeLauncher` | 42 cm fwd, 5 cm up | Same family, short barrel, folding stock, pale green or grey rounds. |
| `Gun_EMPLauncher` | 58 cm fwd, 12.3 cm up | Spacer single-shot launcher with a side-opening breech, coil rings round the barrel, blue-white status light; round: EMP canister. |
| `Gun_ToxbombLauncher` | 57.5 cm fwd, 10.4 cm up | Single-shot launcher for gas shells with a side-swinging breech, gas-tight seals, yellow-black hazard bands on rounds only, heavy rubber stock. |
| `Gun_TripleRocketLauncher` | 76 cm fwd, 18 cm up | Shoulder-fired three-tube rocket launcher, rear-loading tubes with hinged rear covers, optical sight on the left, front grip, carried over the shoulder. Rounds: three rockets as `Rocket_01..03`. |
| `Gun_DoomsdayLauncher` | 44 cm fwd from grip to the muzzle end, 14.5 cm up | Single heavy rocket: a fat warhead sits in the front of a short launch tube (muzzle-loaded like a rocket-propelled grenade), big optical sight, rear blast cone. Round: the whole doomsday rocket. |

Extra clips beyond the core set (launchers have no `MagOut`/`MagIn`, `Check` = peek into the open breech/tube):
- Break-open three, EMP and toxbomb: `BreechOpen` (barrel drops or breech swings, spent case pops out on `ShellOut`),
  `LoadOne` (round in on `ShellIn`), `BreechClose`. `Fire` = shot only. `FireLast` = Fire.
- Triple rocket: `Fire` fires the next tube (the game says which; make `Fire1`, `Fire2`, `Fire3`), `CoverOpen`
  (rear covers flip), `LoadOne` per tube (`Rocket_0N` slides in from behind), `CoverClose`.
- Doomsday: `Fire` (the rocket leaves, the tube is empty), `LoadOne` (new rocket pushed into the front of the tube
  and twisted to lock, event `ShellIn`), `SightUp`/`SightDown`.
