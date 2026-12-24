# Concubines by mutual choice (2026-12-24)

sneed 2026-12-24: a consensual concubine relationship. Two free adults who both choose it, any number of partners, a no
costs nothing, either ends it at any time; right click suggests it. Sim: `Concubines.cpp`, the `Concubine` bond,
`SuggestConcubineCommand`, save section `social` 5. Unreal: the right-click menu and the word in the Social tab (**not
compiled in Unreal yet**). Numbers in `SocialRules.concubines`. Detail: `docs/design/concubines.md`.

**The concubine role** (a sub-job, apart from the relationship): offered to a free adult woman, who answers for herself. Own work
type: massage (10% faster work for 7 days), company, music, drinks, calming. Sim: `Attendants.cpp`, `AttendantJobs.cpp`,
`ConcubineRoleCommand`, save section `attendants` 1, numbers in `Rules/AttendantRules.json`.

**A concubine's libido** (sneed 2026-12-24) comes back 4 times faster into twice the reserve, by the relationship or the role:
`SocialRules.concubines.libidoRecharge` and `libidoReserve`.

**Couples: free with free or slave with slave, never across, no prisoners** (anyone could before).

Still to do: motion for the massage (needs a table or stool and the lying clips) and for music; see the design doc, "Motion".
Before its PC test: copy Mocap/clean/PairShoulderRubA and B to `game\Saved\Mocap`.

On top of `mks6fz-sky`. Clash to expect with j1te75: the `OrderWorkHereSelected` line for a clicked person (keep both: a
slave opens its menu, a free colonist this one) and `bEnabled` in the menu, which both add alike.
