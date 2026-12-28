# Crowd frame rate

Why 60 people on screen are slow, what was done about it without changing the picture, and the one PC run that
proves it. Read from the code in the cloud (2026-12-22): **every gain below is an estimate until that run.**

## What was already measured (sneed's PC)

| scene | fps | note |
|---|---|---|
| battle, 60 mannequins (2026-12-03) | 98 | |
| battle, 60 MakeHuman people with clothes (2026-12-04) | 24.9 | only 888 x 500, so it is not the pixels |
| 100 clothed MetaHuman pawns ([clothes-draw.md](clothes-draw.md)) | | game thread 13-15 ms, render thread 6-9 ms |

So the MakeHuman bodies and their clothes cost about 30 ms a frame for 60 people. No measurement splits those 30 ms.

## Ranked: cost, fix, gain

Gains are for 60 people. "Timed" means timed in the cloud on the real data; "guess" means judged from the code.

| # | cost | fix | done | expected gain |
|---|---|---|---|---|
| 1 | Every body and garment is a skinned mesh with no simpler version for far away, so all of it is skinned, shadowed and ray traced at full detail at any distance | simpler far versions of bodies and clothes made by an art step on the PC, behind a setting | no, proposal | largest (guess: 10 ms or more of render thread and GPU), unknown until "no bodies" and "no shadows" are run |
| 2 | The visible body copies the hidden one's pose every frame, with arms, soft tissue and hair on top, even where the hidden one only moves 8 or 20 times a second | tick box "Simpler movement for faraway people", off by default: past 40 m the visible body also moves 8 times a second. It can show as small steps and a hand a little off its weapon | yes, off | guess: 1-5 ms of animation work, only with many people past 40 m |
| 3 | Each person's look was worked out from scratch every frame: creator text read, the whole random person rolled, about 60 settings looked up | kept until the sim's look changes | yes | guess: 2-6 ms of game thread |
| 4 | A moving face (within 15 m) made every garment throw away and set again all its shapes each frame, face shapes included | clothes only follow the shapes they really have, and only the ones that changed | yes | guess: 1-3 ms in close fights, little from high up |
| 5 | How a weapon is held was read from the data 3 to 5 times per person per frame; the holster's clothes thickness and two debug sentences too | read once per weapon and garment; sentences only made when a test asks | yes | about 1-1.5 ms (timed: 4.9 us per lookup for the assault rifle, 0.01 us kept) |
| 6 | Faces near the camera but behind it still played their capture | they hold still until seen again | yes | guess: under 1 ms |
| 7 | With `Pawns.MetaHumans 1` (gun range, creator) the hidden MetaHuman under a MakeHuman body still animates | stop its meshes while hidden | no: tests switch it on and off, needs the PC | only those scenes |
| 8 | Bodies off screen are posed every frame | slower off screen | no: wounds, stains and carried weapons read those bones | guess: 1-3 ms |

3 to 6 are on by default and look the same. The one visible difference possible: a face that comes back into view shows its
last expression for one frame. `Pawns.CrowdSavings 0` switches 3 to 6 off, for comparing.

Looked at and small: strand hair (at most 6 people within 10 m), blood, grime, sounds, fires, the overseer's panels,
animals. The sim's fighter AI and player buildings belong to other tasks.

## 100 against 100 (2026-12-26)

Three times the people of the measured battle, so without help about 90 ms a frame for bodies and clothes: some 10 fps. New rule
`Pawns.BigCrowd` (100, 0 never): with that many people or more, whoever is past `Pawns.NearDistance` (40 m) is posed 8 times a second and
left out of ray tracing; flyers in the air keep every frame, their wings sweep too far for steps. Near people look as ever. Gain not
measured: only the PC can tell (row `far` against `new` below). Fix 1 (simpler far bodies and clothes) stays the largest one open.
The sim's share is known from the cloud: see [big-battles.md](big-battles.md).

## The one PC run

From a built checkout with the PC free (about 20 minutes, offscreen, no windows):

```
python tools\crowd_fps.py
```

It plays the same battle (seed 4242, 1 minute, 2560 x 1440) nine times and writes `game\Saved\Smoke\crowd_fps.md`:

| compare | it proves |
|---|---|
| old and new | what 3 to 6 gave (columns PawnLooks, PawnGarments, LiveFace, Weapons, and fps) |
| new and new again | how much two equal runs differ: smaller gains than this are not proven |
| new and far | what the big crowd rule gives; look at its screenshot too |
| new and mannequins | everything MakeHuman bodies and clothes cost |
| new, no bodies, no shadows | whether fix 1 is worth making, and for which part |
| new, no bends, no faces | what bend shapes and moving faces cost |

All nine use one build. The battle takes `-BattleSeed=`, `-BattleCvars="A.B=0+C.D=1"` and `-BattleCsv` for any
other question. The crowd's timers (`RIM_CROWD_SCOPE`, `CrowdTiming.h`) also show in Unreal Insights as `Crowd_*`.

Before a PR merges, on the PC also: `battle`, `clothes`, `faces`, `finishers`, `holsters` and `hurt`, plus the smokes the line picks, because
clothes shapes, faces and the weapon notes those tests print went through changed code.
