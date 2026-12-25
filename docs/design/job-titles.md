# Job titles beside names

sneed, 2026-12-24: "pawns have a job title (which can change) but highlights their priority job and the job thats done more than
any other next to name just as a reference. farmer, builder, miner etc." RimWorld has nothing like it, so the numbers are ours
(`data/defs/Rules/JobTitleRules.json`). It is only for the eye: nobody works differently for it, and it is not in the state hash.

## How a title is found

- Each game minute the sim notes what kind of work (Work tab column) each of the colony's own people, slaves too, is at. Work the
  player orders, or does with their own character's hands, counts as well.
- Work done 3 days ago counts half, so the title follows what somebody does these days.
- Each kind of work weighs what was done of it, more when it is set first (1.5 times at priority 1, 0.9 at 4). On top comes a start
  that depends only on its priority (8 hours' worth at 1, 1 hour's at 4) and on their skill and passion for it. So a new person goes by
  what is set first, then by what they are good at; after a few days it is what they really do.
- **It changes slowly:** every 10 minutes the heaviest is looked at, and only one 25% heavier than the present one takes over. Work
  switched off (priority 0) loses its title at once.
- Hauling and cleaning count 60% unless set to priority 1, because everybody carries and sweeps between jobs.
- Emergencies and self care (fires, being a patient, bed rest, flicking switches) give no title. Nor do prisoners, guests and
  raiders have one. A slave's reads "slave farmer".

The names are `title` on each def in `WorkTypes.json`; a new kind of work gets a title by adding it there.

## Where it shows

The box of the selected colonist ("Sass, farmer") and its Bio tab, the hover text of the faces along the top, the Work, Schedule and
Assign tabs, a department's people in the Colony tab, the patient's heading in the Medical window, and the "i" window (Job). Names
under the faces stay names alone: there is no room.

## Code

`JobTitles.h` (`JobTitles`, and `WorkRecord` on each person, save section `jobTitles`), stepped after the departments. On the Unreal side
every place asks `JobTitleText.h`. Tests: `Tests/JobTitleTests.cpp`. `simrun --scenario crowd` prints how many there are of each.
