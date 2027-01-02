# Main quest seven: the Count's mission (2027-01-01, remade)

sneed scrapped the four ways past the queue and asked for a solo combat mission: the Count sends the player to a tower in the city to fetch a woman who sells secrets to a rival power, carry her out on their back
through people who want her back, and drive her home hunted. Design: `docs/design/story.md` ("In the city", "The mission"). Built and tested in the cloud, **never compiled in Unreal**. No PR until the line is clear.

- **The words are Neon's** (gemini-4-neon, thinking high, AI Studio, 2027-01-02), facts mended to fit the mission; no drafts left, the chapter is no longer `held`. Written with the saved system instruction FR1 (sneed chose it over a version without it, 2027-01-02); the brief's limits keep the scenes non-sexual. The prompt: project files `qivse2/neon-brief.txt`. Each line has its mood and how the listener takes it (`answers` in `tools/story/thalassa_moods.json`).
- **Sim**: `StoryMission.cpp` (new: guards, tying, car, waves, chase, arrival), `RideFit.cpp` (new: drivers take streets a car fits through), `StoryCity.cpp`, `Story.cpp` (goals `Seize`, `Carry`, `Deliver`, steps with
  several people), a venue's `over`, `Health.cpp` (an environment hediff with `lethalSeverity` 0 never kills). Save section `storyPeople` is 2. Snapshot `carrySeatNear`.
- **Data**: chapter `Story_Signature`, faction `Regency`, its PawnKinds, `Vehicle_Getaway`, `Apparel_PunkTop`, `PunkSkirt`, `PunkJacket`, blueprint `story/FT_RegencyTower`, the Lanterns scene.
- **Unreal**: only the prompt "put in the car" (`HandsOnSubsystem`).
- **PC files**: project files `qivse2/punk-clothes.tar.gz` (6 pictures, in `assets/pc_files.txt`). **Art steps**: makehuman-garments (three new garments), the getaway car (`assets/aircraft.json`, made of the technical's art), the
  city scene again; the temple's `spell-art`.
- **Holds** 3nrc2z, k8bd1r 9daeaa19f (camera techniques), buo47y, fkwbfi, gd0lpy, on `mks6fz-next` bbaf45282.
- **Smokes**: quests, scenes, handson, devtravel. By hand: fight up the tower once and judge how hard it is, get into the car with her, the chase, the scene at the kerb and the one inside.
- **Meets** 0a33ef: `placePerson` must stay on `readKind`.
- **Known**: pursuers sometimes ram something and go on on foot.
