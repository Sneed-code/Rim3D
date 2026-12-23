# Levels, quest XP and the first talents (2026-12-23)

sneed 2026-12-23. On top of `mks6fz-empire`. Sim, data, Unreal; no art steps. Detail: `docs/design/talents.md` ("Levels, XP and points", "High jump"),
`parkour.md`, `light.md`.

- Levels 1 to 100, 100 XP each, from quests only (`TalentSystem::addXp`; the amounts are the quests thread's, favtxw). Each level: +2% of base
  health, one talent point, one trait point (counted only).
- Eight new talents in the trees' first rows, and Fleet Foot is now 2% x 3. Every talent's place is `column` and `row` in the data. 36 in all.
- High jump: hold the jump key (T) to charge, a tap is the usual jump. Our reading: 10 m more safe fall **a rank**. Two ranks clear or mount a 3 m wall; one doesn't.
- Night vision on key 5 with Dark Vision.
- Piercing Rounds is now called magnum rounds (it adds damage; Armour Piercing is the new one).
- **Meets other branches**: real magazines (stat `magazine`, read `magazineSize(pawn)`), the shared fall rule of 7hxvjo (hand it
  `statAdded(pawn, "fallSafe")` instead of `ParkourSystem::setFallSpare`).
- **Not compiled in Unreal.** The Talents page was drawn in the cloud with its real code. On the PC: smokes `profile`, `hud`, `load`, `parkour`; look at
  the leap's clip, the charge bar and night vision's strength.
