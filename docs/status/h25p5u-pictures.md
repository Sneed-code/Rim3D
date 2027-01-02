# Pictures only: one woman's new eyes and skin (2026-12-29)

**Never merge this.** It stands on bodies 93a10d52f, holds nothing of the orcs, and exists to show sneed the new eyes and skin in Unreal, in about an hour of PC time.
The real work is branch h25p5u. Everything new is off (`Pawns.LifelikeClose 0`) except in the smoke phases `newgame_close_*`. One woman only; the man comes with the pack.
Not compiled or seen in Unreal, and the body step was not run anywhere: only its new files and entries were read through.

**Where:** a copy of its own, never the bodies trial copy. It needs the trial copy's finished art: `game\Content\Rim3D\Generated`, `game\Content\ThirdParty`, `game\Saved\MakeHuman`,
`assets\raw`, real copies and not junctions (three steps below write into `Generated` and `Saved\MakeHuman`). `tools\update.py` must NOT run there: it would remake all four bodies, clothes and hair.

**By hand, in this order** (times are guesses from the full steps' times; nothing here opens a window except the game itself). `CMD` is `UnrealEditor-Cmd.exe <copy>\game\Rim3D.uproject -unattended -nosplash`.

| | What | Command | About |
|---|---|---|---|
| 1 | Build the editor (`BodyLife.h`, `PawnActor.h` changed, so much of the game module) | as always | 10 to 20 min |
| 2 | The woman's body in Blender: new lids (`EyesSet`), real face shapes, lashes, wet pieces | `python tools\makehuman\mh_creator.py tools\makehuman\creator.json CreatorFemale` | 8 to 15 min |
| 3 | Bring her in, without `-StartClean` | `CMD -run=MakeHumanArt -Body=CreatorFemale -nullrhi` | 24 min |
| 4 | Skin pictures | `python tools\makehuman\skin_rules.py`, then `scalp_sheet.py`, then `makeup_sheet.py` (same folder) | 1 min |
| 5 | Skin rules | `CMD -run=SkinRules -nullrhi` | 2 min |
| 6 | Eye and lashes | `CMD -run=EyeLife -nullrhi` | 1 min |
| 7 | One start of the game, 6 stills and the film | below | 5 min |

Left out on purpose: the skin bake (so the old body colour stays, not MetaHuman's), clothes fitting, hair, micro-surfaces, wet-look.
Step 2 needs the old scanned pictures to stay: before it, check that `game\Saved\MakeHuman\CreatorFemale\skin_scan.png` is there, and again after it. Without it step 3 uses the plainer 4K skin.

```
powershell -File tools\smoke.ps1 -Test newgame -NoBuild -ExtraArgs "-SmokePhases=newgame_title+newgame_loadpage+newgame_scenario+newgame_people+newgame_close_woman_front_old+newgame_close_woman_front_new+newgame_close_woman_turned_old+newgame_close_woman_turned_new+newgame_close_woman_eyes_old+newgame_close_woman_eyes_new+newgame_close_woman_film -EyesFilm"
```

Stills and film are in `game\Saved\Smoke\newgame` (`newgame_close_woman_*`, and `eyes_woman_000.png` to `_089.png`).

**If it goes wrong:** a phase says which of eyes, lashes, lids, pores is missing. Steps 5 and 6 fail with the shader's own error line in the log and save nothing then: send that line to thread h25p5u.
If time runs out after step 1, steps 4 to 6 and the stills still show the new skin and the new eye on the old body (lashes and lids missing, so the `_new` phases report a fail, but their pictures are good).

## Second run (1 January, about 14 minutes): compile, skin rules, then one start of the game

Only code changed. One short art step runs again before the game: `CMD -run=SkinRules -nullrhi` (2 min). If it fails, start the game all the same: it saves nothing then,
and only the two `newgame_eyecolour_lively_*` stills are worthless. The first run showed every hidden part up close (all wigs, cat ears, rings): hiding on the body's
second level went by section 0 instead of by slot. That is the likely cause, read from the code; the log line `slot list of the second level` proves it or not.
Stills have a still face with eyes ahead. Ten `newgame_close_pale_*` stills find out why the iris goes grey from the side.
`newgame_eyecolour_*`: two women with blue and with brown eyes in the new eye, the old one and MetaHuman's, near and far; they fail when a picked colour does not arrive. `lively`: the livelier skin.
The `const` in front of `UMaterialInterface* Worn` is gone here too: undo the same edit made by hand on the PC first (`git checkout -- game/Source`).

```
powershell -File tools\smoke.ps1 -Test newgame -NoBuild -ExtraArgs "-SmokePhases=newgame_title+newgame_loadpage+newgame_scenario+newgame_people+newgame_close_woman_front_old+newgame_close_woman_front_new+newgame_close_woman_turned_old+newgame_close_woman_turned_new+newgame_close_woman_eyes_old+newgame_close_woman_eyes_new+newgame_close_pale_right_all+newgame_close_pale_left_all+newgame_close_pale_right_noscatter+newgame_close_pale_left_noscatter+newgame_close_pale_right_checker+newgame_close_pale_left_checker+newgame_close_pale_right_noreflect+newgame_close_pale_left_noreflect+newgame_close_pale_right_nolamps+newgame_close_pale_left_nolamps+newgame_eyecolour_life_blue+newgame_eyecolour_life_brown+newgame_eyecolour_life_far+newgame_eyecolour_before_blue+newgame_eyecolour_before_far+newgame_eyecolour_metahuman_blue+newgame_eyecolour_metahuman_far+newgame_eyecolour_lively_blue+newgame_eyecolour_lively_brown+newgame_close_woman_film -EyesFilm"
```

## Third run (compile, two short art steps, then about 6 minutes of game)

After the compile: `CMD -run=SkinRules -nullrhi` (2 min, the smudge under the inner eye corner) and `CMD -run=EyeLife -nullrhi` (1 min, thinner lashes). If one fails, go on all the same.
The brows here are the old pack's drawing; the hair-by-hair ones come with arcana.
Only code, `assets/eye_life/lash.png` and `DefaultEngine.ini` changed (`r.SSS.Checkerboard=1`). Proves the clear iris, in motion too, and looks for a dark speck in her left iris.

```
powershell -File tools\smoke.ps1 -Test newgame -NoBuild -ExtraArgs "-SmokePhases=newgame_title+newgame_loadpage+newgame_scenario+newgame_people+newgame_close_woman_front_new+newgame_close_woman_eyes_new+newgame_close_pale_right_all+newgame_close_pale_left_all+newgame_close_pale_right_nooutline+newgame_close_pale_right_nohair+newgame_close_pale_right_nocontact+newgame_close_pale_right_nolidshade+newgame_eyecolour_life_blue+newgame_eyecolour_life_brown+newgame_eyecolour_lively_blue+newgame_eyecolour_lively_brown+newgame_close_woman_film -EyesFilm"
```

## Fourth run (about 7 minutes): same as the third

Compile, `SkinRules`, `EyeLife` (must say "made" for both; if it exits 1, stop and send the log: the eyes would be grey), then the third run's command without the
four speck stills (`_nooutline`, `_nohair`, `_nocontact`, `_nolidshade`) only if time is short.

## Fifth and last run (about 20 minutes with the compile; no body is made again)

Proves three mends: no red spot under the inner eye corner, lashes without dots, a blink that shuts. The dark speck in the left iris stays in these pictures: its mend needs the bodies
made again, which the last pack does by itself. There are no stomach stills any more.
Compile, `SkinRules`, `EyeLife` (if it exits 1, stop and send the log), then:

```
powershell -File tools\smoke.ps1 -Test newgame -NoBuild -ExtraArgs "-SmokePhases=newgame_title+newgame_loadpage+newgame_scenario+newgame_people+newgame_close_woman_front_new+newgame_close_woman_eyes_new+newgame_close_pale_right_all+newgame_close_pale_left_all+newgame_eyecolour_life_blue+newgame_eyecolour_life_brown+newgame_close_woman_film -EyesFilm"
```

Send back the `newgame_close_*` and `newgame_eyecolour_*` stills and the film frames 40 to 56; leave `newgame_people.png` out.

## Proof run (about 7 minutes): the patch under the eyes

Only `SkinRulesCommandlet.cpp` changed. Compile, `SkinRules`, then (no film):

```
powershell -File tools\smoke.ps1 -Test newgame -NoBuild -ExtraArgs "-SmokePhases=newgame_title+newgame_loadpage+newgame_scenario+newgame_people+newgame_close_woman_front_new+newgame_close_woman_eyes_new+newgame_close_pale_right_all+newgame_close_pale_left_all+newgame_eyecolour_life_blue+newgame_eyecolour_life_brown"
```

Right when the skin under both inner corners is as even as the cheek, on the fair and on the dark woman.
