# Factions, reputation, goals and smarter enemies (2026-12-23)

On top of `mks6fz-empire` with `favtxw` (first quests, difficulty, event timing) merged in. Sim, data, a little Unreal; no art steps. Detail: `docs/design/factions.md`.

- 15 human factions: one friendly each of tribal, medieval and industrial, their hostile mirrors, Thalassa's people and deserters from them, survivor colonies without reputation, and four always hostile
  modern ones that come later (pirates, mercenaries, cyberpsychotics, cultists). All wear and carry things the game already has.
- Reputation: start 10, ally 50, war -50. Striking the Concord's people brings its guards, never a war.
- Every enemy has its goal and leaves when it is reached. Scouts, memory, chosen way in, regrouping, all in the one raid commander.
- **Bug fixed that others had too**: riders in a commanded raid ignored where they were sent when nobody was near to fight, and the raid stood still for hours.
- Old saves keep their worlds (world generator number 2; new worlds are 3).
- New tool: `simrun --faction-raids`. Run it after touching raids, the commander or troops.
- Still to do: psy powers or monsters for the cultists (sneed is thinking); own towns' looks for the new factions (the Red Ledger borrows the pirates').
- **Not compiled in Unreal.** On the PC: smokes `trade_gift`, `quests`, `hud`; look at the trade window's faction list.
- Found by those raids and fixed: thieves ran home with an old shirt and the rest lost heart; frenzied raiders fell back with their squad, or froze when an order interrupted a meal.
- Measured (docs/design/factions.md, "Proof"): plans help clearly against a base with a weak side (63% to 71% of raids work), little against one with guns all round.
