# Combined branch 7, progress: how you get ahead in the game (2026-12-23)

On top of `mks6fz-empire`, never inside it. Its PR comes after empire's, when the coordinator says.

- **Holds:** `p8gwn4` cd3421fb9 (fly-anywhere camera, F4), `0zbfaf` 85b8473ca (levels 1 to 100 from quest XP, first talents, high jump, night vision, one rule for
  every fall), `3nrc2z` af7d7ab52 (fast travel between visited places, caravans in real time), `h88fip` 671d21f35 (a menu to spawn any event), `7wu4mf` 2e8c8008d
  (railway, port town, roads between towns, with the fixed start map `bn7uf0` 9e4188dc5), `dr2gnq` 3767654aa (real magazines and reloading, with Astra's 26 guns
  `e0y45k`), `favtxw` 3206fd6e9 (first quests, difficulty, event timing), `5avmlk` 818099b64 (power poles and hanging wires), `gcu6pv` (oil, pipes,
  refinery, plastic, fuel). Each has its own note here.
- **Still to come:** factions (`85hmdp`), the joined world (`qqbk8o`).
- **Compiled in Unreal 12-23:** 306645d2e (only the first three). What came after it has not been compiled.
- **PC files first:** `7wu4mf/railway-pack` (project files) Astra's guns (`e0y45k.md`), `5avmlk/powerlines-pack`, `gcu6pv/oil-models` (replaces the old `Chemfuel` model).
- **Not here:** floating mountains `7hxvjo` (it contains the harpies, so it goes with the bodies merge), then insectoids and caves `ud3xgp`.
- **Clashes solved:** the lists of keys (`KeyBindings.h`) and of smokes (`smoke_map.json`); both sides kept; the bigger
  magazine talent now counts in every gun's real magazine (`combatGunOf`).
- **Changed while merging:** the wreck of the Long Mercy lies on the place the start map keeps for the ship (`holds` on the area); shots at
  somebody up a power pole go up there; a torn wire lies on the floor under its end; poles never need plastic.
- **Smokes:** quests, wires, oil, power, flymode, devtravel, screens, profile, hud, load, parkour, horizon, orders, jump, saves, devevents, railway, gunrange, melee. `flymode` and devtravel's two fast travel phases are new.
