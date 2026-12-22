# Repair, bill details and drug screens

Gap 7 of the 2026-12-22 gap list: the sim could repair gear, fit gun parts, set bill options and change a drug policy drug by
drug, but no screen sent those commands. Smokes: `profile`, `panels`, `hud`.

## Workshop page (character profile, second tab)

Code: `CharacterProfileWorkshop.cpp`; what it says comes from the sim (`RepairInfo.h`: `workshopGear`, `repairOutlook`,
`fitOutlooks`), so the page and the job rules can't disagree. Tests: `RepairInfoTests.cpp`.

- Left: what you wear, your weapons, your bag, then the colony's gear that waits for the bench, lies in storage or by you, with
  its condition and what is ordered for it.
- Repair: the material and how much lies by the bench, the bench, who would do it and how long. In orange, in plain words, the
  first thing that stops it (no bench, no power, nobody with the skill, material too far away).
- Upgrade parts (guns): one card for each part that fits, with its good and bad effects, skill, stock and what stops it. The
  button is off while none has been made.
- A crafter only works on gear lying on the map, so carried gear has "Put it down for repair" / "Put down and fit". Worn clothes
  can also be mended by the wearer; the main character does that only while nobody steers them.
- On the Gear page: "Repair" on worn-down clothes, "Bench" on each weapon. Both open the piece here.
- Alerts say "Gear repaired" and "Gun upgraded".

## Bill details

`PanelsBillDetails.cpp`. In the bills panel each bill has Up, Down and Details. Details opens a window beside the panel: skill range,
how far ingredients may come from, which stockpile the products go to, and which ingredients it may use. "Do until you have"
also has where to count, and "Rest once there are enough" with the number to start again under. A stockpile that was removed
is set back to anywhere.

## Drug policies

`UColonyHudSubsystem::DrawDrugsScreen`: Assign tab, Drugs, or Edit beside a colonist. Pick a colonist and a policy, then change
it drug by drug: for a craving, for fun, on a plan (every so many days, only under a mood or fun level). The changes are that colonist's own
(`DrugState::edits`): a star marks them, "Undo changes" takes them off, "Same for everyone" copies policy and changes to all.
Picking a policy drops the changes. The Assign tab used to show the default policy whatever was picked (it looked for the
drug state in the wrong place); fixed here.
