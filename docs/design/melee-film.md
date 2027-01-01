# Looking at melee without the PC

`build/duel` plays presses through the real sim and writes where both fighters are and which clip shows, every step.
`tools/melee` re-creates what Unreal does with that (montage blends, slots, turning, `FootPlant` itself) on real bodies.

```
./build/duel --weapon Melee_Gladius --gap 1.6 --play "L L L wait30 H" --out d.json   # tokens: top of Tools/duel/main.cpp
cd tools/melee
python3 review.py d.json                 # per clip: cm slid, worst jump, hand speed at the hit
blender -b -noaudio -P film.py -- d.json OUT --at 0.7,0.8     # or --range 0,4 --fps 30
python3 sheet.py sheet.jpg 6 OUT         # the frames in one picture
python3 strip.py d.json Melee_Longsword Motion_Hammer_Overhead   # a clip alone, no sim
python3 timing.py [moveset]              # is the blade fastest at the hit?
```

Setup once: `tools/mocap/pair/setup.sh` (bodies), then `blender -b -P tools/melee/extract.py -- clip.fbx ...` for the clips.
After `melee_clips.py --root paths.json`: `roots.py paths.json Name ...` (paths into MotionClips.json), `hands.py --write`.

A plain walk is drawn under upper-body clips (a stand-in, not the game's own run cycle; an "R" press starts at a sprint).
It does not show: the settle layer after a clip, arms
kept out of the body, both hands on a grip, hit pauses, camera, particles. Those need the PC.
