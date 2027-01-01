# Main quest seven: the count of Thalassa (2027-01-01)

sneed 2027-01-01: after the temple the voice on the radio says the records carry an imperial signature; go to Thalassa. In a government building there sits its lord, a
woman. One can't barge in, so there is a process and more than one way through it. She goes alone: coming with a party gets a warning, then the guards shoot, without a loss
of reputation but 1 for each of theirs killed ("at least atm": numbers in `company` of `Story_Signature`). Text by Neon, edited here. Design: `docs/design/story.md` ("In the
city"), `city-rooms.md` ("Rooms of the story"), `factions.md`. Built and tested in the cloud, **never compiled in Unreal**. No PR until the line is clear.

- **Sim**: `StoryCity.cpp` (the people, F at them, silver, company near the city), `Story.cpp` (goals `Visit`, `Talk`, `Choose`, `Leave`; steps with `if`; `inCity`), `Trade`
  (`openFire`, `ceaseFire`, `placePerson`), city rooms with `cast`, `place`, `late`, `lot`, `apart`. Save sections `storyPeople` (new) and `grudges` 2. Tests `ThalassaTests.cpp`.
- **Data**: chapter `Story_Signature`, 18 logs (`StoryLogs/Thalassa.json`), 15 talk scenes made from them (`tools/story/talks.py`), quest item `TallySheet213` (no model yet, only its name), five PawnKinds, Tamsin's 17 lines, three rooms
  in `data/city/districts.json`. Every other room of the city stays where it was.
- **Unreal**: `QuestPanelSubsystem` (the question with its answers, walking and in the overseer's window; the marker works on the city's maps), `HandsOnSubsystem` (F at the story's people),
  `ProtagonistPawn` (the wheel goes through the answers).
- **Holds** the named travel points (3nrc2z), the scenes that film themselves with the looks between people (k8bd1r, buo47y), the temple's new ending with the
  checkpoints (fkwbfi) and the player's party (gd0lpy), on `mks6fz-next` bbaf45282. Taking this branch takes all of them; their notes name their own smokes and art steps.
- **With them**: checkpoints before the answer to the registrar and before the Count; fast travel to the city warns only when somebody of the party would come along.
- **No art steps and no PC files of its own** (the temple's: `spell-art` again). The morgue's drawers are metal lockers for now.
- **Smokes**: quests, scenes, handson, devtravel. By hand: walk into the petition hall in the Palatine, pick an answer with the wheel, look at the Count behind her desk and at the morgue.
- **Tests (Linux, whole join, 2027-01-01):** all simulated games and 4,249 of 4,251 unit tests pass. `FilmTests` didn't know that a talk has no shots of its own: mended here, passes.
  `LooseJointTests` "a heap of limbs stays cheap" takes 67 ms where 60 is the limit, on this cloud machine, alone too (61 on the party's; not touched here). `check_defs`, `uecheck` and
  `simcheck` of the files touched: 0 problems. No Windows run yet.
- **Meets** 0a33ef (races of the city's people): `placePerson` must stay on `readKind`, so the chapter's people stay human.
- The next chapter: the *Courtesy* takes on ice at Kyrene; the Count reports at first light. Which way was taken and what the Count was told stay in the save.
