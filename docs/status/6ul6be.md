# Screens for travel, mortars and defence roles (2026-12-22)

Asked for by sneed (2026-12-22, "we still need more work ... do this backlog fast"), gaps 1 and 4 of the missing-features
list. The sim could already do all of this; nothing in the game sent the orders. Unreal and sim, no data or art steps.

- **World map, Travel part and trip window** (`TravelPanelSubsystem`, `docs/design/travel-screen.md`): send people and goods
  on foot, by transport pods or by shuttle, follow them on the map, let them in, look at their map, bring them home. Quest
  sites can be marked (`SetMarkedPlaces`).
- **Gun tiles and Defence window** (`DefensePanelSubsystem`, `docs/design/defence-screen.md`): man, aim, hold fire and stand
  down for mortars and rocket launchers with range and miss circles; alarm role and post per colonist, shelter room.
- **Sim**: public dry runs of each command's checks (`TravelPlan`, `checkMan`, `checkAim`, `checkRole`, `checkShelter`), so
  greyed buttons say the sim's own reason. A drafted or alarm-called colonist can be sent straight to man a gun.
- **Not compiled by Unreal yet.** New smoke test **`screens`** proves all of it in one run.
