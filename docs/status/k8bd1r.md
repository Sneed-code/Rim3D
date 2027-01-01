# Scenes that film themselves (branch claude/project-thread-k8bd1r, on mks6fz-next 3985ee710)

A talk scene is now only writing: who stands there, what they say, in what mood. The game picks the shots, checks that nothing is in the way,
moves people to a clear spot, and has them look, gesture and make faces. Format, rules and how to start one: `docs/design/scenes.md` "Talks".

- **Sim**: `TalkScene.h/.cpp` (rules), `TalkSight.h/.cpp` (the map as it stands), `SimTalk.cpp` (`Sim::startTalk`, command `QuestCommand` "talk",
  the others held still while she walks in), `mendFilm` in `Film.cpp` (the same test over shots made by hand), `BodyLife::direct/undirect` (a scene says
  whom somebody looks at). Data: `Rules/TalkScenes.json`, `Scenes/TalkTrial.json` (only for the checks). Nothing new in the save.
- **Unreal**: `UFilmSubsystem` plans and plays it, `APawnActor::SetSceneGesture`, `SetLiveFace` with an amount, `UProtagonistSubsystem` gives the
  body away while she walks in.
- **Existing scenes** keep their shots; one is only turned when something stands in front of it.
- **Tests**: `TalkSceneTests.cpp` (pairs of bodies from 0.9 to 2.7 m, rooms, jungle, the city). `tools/check_defs.py` checks every talk.

**Never compiled or played in Unreal.** Smoke `scenes`, new phase `scenes_talk`, records only. Look at on the PC: faces and gesture clips, light, walking in
and stopping, models finer than the sim's shapes, seated people.

**For the merge**: the gaze branch (buo47y) also changes `BodyLife::choose()`; `directed_` stays first in it. Afterwards each mood's `feel` in
`TalkScenes.json` can be given to its `feelsNow`.
No art, no PC files.
