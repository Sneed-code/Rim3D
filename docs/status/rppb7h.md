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

**Massage on a stool and music on a chair** play recorded motion now (`ShoulderRub`, `PlayForThem`): she needs a stool for the
client, a chair for herself. The **massage table** is modelled and in the data, but not in the build menu until the clips of lying
on it are filmed; what to do then is in the design doc, "The massage table".

**Massage for everyone** (sneed 2026-12-24): two free adults who get on may give one another a massage by chance, on a stool or dining
chair. **The massage table works** (2026-12-25): back and shoulders, lying on the front, in the build menu, 10 cm higher than before.
Beds stay off (the video tool refused those clips); on the back at the table is still to be filmed. New anchor `OnBed` (kneels on the mattress) in `PawnActor.cpp`. Fixed: the massage's hands stood still for most of it.

Before its PC test: copy Mocap/clean/PairShoulderRubA and B, PairBackRubTableA and BackRubTableLie to `game\Saved\Mocap`, and the project files' `rppb7h/models/MassageTable`
to `Rim3D_Codex` (the 2026-12-25 file: a taller table). To look at in Unreal: turning over on the table, her hands on the shoulders, the seat's height, the ukulele in her hands.

On top of `mks6fz-sky`. Clash to expect with j1te75: the `OrderWorkHereSelected` line for a clicked person (keep both: a
slave opens its menu, a free colonist this one) and `bEnabled` in the menu, which both add alike.
