# Neon assets (Google Gemini 4 Neon) and AI Studio sounds

> **Rule (sneed, 2026-11-27, standing): never make living things (animals, insects, any creature) with Neon or
> Codex.** They looked awful. Living things come from free Fab or Sketchfab models only; Neon and Codex make
> machines (mechanoids), buildings and items. The AI-made animals (batches 7 to 9, PRs #472, #476, #481) and the
> two chitinids were taken out again and their briefs deleted.


Tested 2026-11-21/22 for sneed, who has Google AI Pro. Neon is a second headless asset maker next to Codex
(`codex-models.md`); same briefs, same deliverables (GLB, PBR maps, previews, contact sheet, README).

## Making assets with Neon

- Neon is in Google's **Antigravity CLI** (`agy`, 1.5.14 at `%LOCALAPPDATA%\agy\bin\agy.exe`, not on PATH), not
  in the Gemini CLI. It reuses the Antigravity app's Google sign-in: no browser login.
- Model ids `gemini-4-neon-low|medium|high|xhigh` (`agy models`). We use **high**.
- Runner: `tools/neon_assets/run_neon_assets.sh` (Git Bash on sneed's PC; `MODEL`, `OUT`, `JOBS`). Each
  `tools/neon_assets/<Name>.md` is a full brief: `tools/codex_assets/_common.md` + the asset brief + an animation
  part (named glTF actions on the moving parts and a `preview_anim.gif`).
- Headless command per job, run in the asset folder:
  `agy.exe --model gemini-4-neon-high --sandbox --dangerously-skip-permissions --output-format json -p "<prompt>" < NUL`.
  `--sandbox` limits the terminal only, not file writes: the prompt keeps the job in its folder. Blender only with
  `-b`. `agy -p "/usage"` shows the quota.
- Output: `Documents\Rimworld3D\neon_test\<Name>\`, copied to `Rim3D_Codex\<Name>\` so `tools/codex_prep.py` and
  GunArt import them like the Codex models.

## Results

| Asset | Animations | Time | Tokens | Verdict |
|---|---|---|---|---|
| ShipSensorCluster | DishScan, BeaconBlink | 28 min | 383k | close to brief, a bit clean |
| CowboyHat | none | 22 min | 289k | strong |
| Gun_Minigun | SpinUp, Firing, SpinDown, TriggerPull | 33 min | 386k | best gun; heat tint too rainbow |
| Gun_LMG | TriggerPull, Reload, BipodDeploy | 28 min | 326k | complete, colours a bit toy-like |
| ShipComputerCore | Boot, Idle (fans, crystal, lights) | 41 min | 462k | good cabinet, crystal looks like paper |
| PowerSwitch | SwitchOn, SwitchOff, Spark | 24 min | 308k | very good |
| Hatchery | LidOpen, LidClose, Incubate | 25 min | 328k | charming, plain box |

All seven first try, under their triangle budgets, named parts at their pivots. Quota: a static prop about 3% of
the weekly Gemini allowance and 10% of a 5-hour window, an animated one about 3% and 11%; three at once is fine.
**Claude Opus 5.5 in Antigravity** has its own, much smaller quota: one revolver job used the whole 5-hour window and
54% of the week and stopped unfinished. Not usable as an asset worker on this plan.

## Batch 23 (2026-12-12): machine core, autodoor, cooler

sneed asked for three good Neon high assets the game still lacked (no living things). Picked from what is still drawn
as a stand-in or code boxes in every colony:

- `MechCore` (item): the armoured core taken out of a dead machine (`MechCores.json`), until now the subpersona core's
  model blown up 3x. One model for all six cores, `visual.scale` by size: drone 0.6, light 0.7, medium 0.85, heavy and
  breacher 1.0, superheavy 1.2 (0.46 m long at 1.0).
- `Autodoor`: its own sliding leaf (it borrowed the hand-built colony door's leaf); same size and slide as the door.
- `Cooler`: the in-wall cooler as a 1 x 0.5 x 3 m wall section (walls join it) with the indoor unit on the cold side
  (the front, the way it faces) and the exhaust on the hot side; fans `FanCold`, `FanHot` spin while it runs (`Running`
  loop), and wind down when it stops (`SpinDown`, held). The Codex cooler and autodoor (2026-11-20) stay unused.

Run on the PC with `tools/neon3_test.ps1` (Neon, then the art steps and the buildings smoke in a test clone).

## Batch 24 (2026-12-13): detailed decor

sneed: "we need heaps of decorate stuff, props i want realism and a lot of detail ... realistic pot plants ... computers".
Eight Neon high models, defs in `data/defs/Things/Batch24.json`: `PottedPalm`, `PottedMonstera`, `PlanterLong`,
`FloorVase`, `DeskComputer` (emissive screens, `SEAT` empty), `ServerRack` (emissive LEDs, Impassable), `CoffeeTable`,
`SideTableRadio` (amber dial). The briefs ask for real modelled leaves 1-2 mm thick and no alpha cutouts, since the game
draws them opaque. Run on the PC by a light pcqueue job (`game/Saved/gkt4va/neon8.ps1`, four at a time); the GLBs go to
Rim3D_Codex and the next `update.py` imports them. They have `building.solid: false` until measured with
`-run=SolidShapes -Only=<Name>` (BACKLOG).

## AI Studio sounds (sneed's Chrome)

- Works through the Claude in Chrome extension on aistudio.google.com while sneed is signed in (AI Studio use is
  separate from the Gemini app quota). Playback must be silenced first: a page script mutes media elements and routes
  Web Audio through a zero gain before generating. Chrome saves downloads to sneed's Desktop.
- **Lyria 3.5** (`/new_music?model=lyria-3.5`): a 1-minute track in about 20 s. **Lyria 3 Clip**: 30 s clips; it
  will make non-musical sound design (robot servos and hydraulics, insect chittering) when told "sound effects only".
- **Gemini 3.8 Flash TTS** (`/generate-speech`): stock voices (Algenib gravelly male, Kore female), a free-text style
  and tags such as `<grunt> <groan> <scream> <whimper> <sob> <pant> <moan> <hiss> <growl>`. Several sounds per take
  with `<short pause>`, then cut apart by silence (`ffmpeg silencedetect`, -38 dB, 0.25 s). Voice Design and voice
  cloning need a paid API project (not set up). Non-human TTS still sounds like a person imitating a machine.
- Headless alternative: an API key sneed makes in AI Studio, stored as an environment variable on the PC.
- Samples live on the PC in `Documents\Rimworld3D\ai_studio_sounds\` (not in Git); the cut set is in the game (below).

## Moving parts (in the game, 2026-11-22)

- `tools/codex_prep.py` reads each model's glTF actions. Parts named in `assets/codex_art.json` (`"parts"`) are split
  off as their own meshes (`<Name>_<Part>_Game.fbx`, pivot at the part's origin, `pivotCm` in `info.json`), and every
  action is sampled per frame into `Content/Rim3D/Generated/PropAnims/<Name>.json` (not in Git): per clip, per part,
  keys of location, rotation and scale away from the pose the mesh was baked in, in Unreal's frame (cm).
- A part that rests shrunk to nothing (the power switch spark) is baked at its biggest pose and kept hidden at rest
  (scale 0 in `rest`). A part that stays at rest through a clip gets no track there.
- Buildings: `visual.moving` in the def (`parts` with their meshes, `play` rules). Rules: `always`, `running` (powered,
  or needs no power), `on` / `off` (the power switch), each `loop`, `hold` (played once and held at the end) or neither (played once, then the next rule takes the part); the first rule whose clip moves a part wins.
  `BuildingSubsystem` adds a part instance per building and moves it every frame (`AnimateMoving`, like doors);
  cosmetic only. Sensor cluster: dish scans while running, beacon always blinks. Computer core: Boot once then Idle
  (fans, crystal, lights) while powered. Hatchery: egg wobbles and lamp glows. Power switch: lever and lamps follow
  on/off, the spark crackles while on.
- The **minigun** barrels spin up while firing (5 turns a second, 1 s up, 1.5 s down) in the gun range and in pawns'
  hands (`spin` on a part in `assets/guns.json`). The LMG's reload and bipod clips are imported but unused (no reloads).
- The **cowboy hat** is a rigid head prop (`visual.headProp` on `Apparel_CowboyHat`: mesh, `at` cm from the head bone,
  `yaw`, `scale`), not a cut garment; it hides the scalp hair.
- Art steps: `codex-models` (prep) then `codex-art` and `gun-art` (GunArt imports), run by `update-and-play.bat`.

## Sounds in the game (2026-11-22)

`tools/neon_sounds.py <sounds folder>` cuts the AI Studio set into committed cue folders (`neon_*.wav`, mono, trimmed,
peak -1 dB). Picks are by measurement, not by ear (sneed can swap any): cut-off or breath-only takes are left out.

| Cue | Files | From |
|---|---|---|
| `Voice_MaleHit` / `Voice_MaleDowned` | 23 / 4 | gruff male takes, split at 0.75 s |
| `Voice_FemHit` / `Voice_FemDowned` | 19 / 15 | female pain (split at 0.75 s) plus all begging in Downed |
| `Voice_LovinFem` | 3 | pleasure sounds strung into 28 s takes; lovin only |
| `Animal_Mech_Idle/Hurt/Death` | 8 / 4 / 2 | the Lyria robot clip (servo steps, two dead stops) |
| `Animal_Chitinid_Idle/Hurt/Death` | 6 / 5 / 1 | the Lyria insect clip (chitter, hiss, final stop) |

Downed people who are awake beg and groan every 6-14 s (`every` on the cue, `femaleDowned` / `maleDowned` slots);
mechanoids and chitinids use their own idle, hurt and death cues.

## 2026-12-15: wall fittings, conduit, piano, poker table

Six Neon high models for `wall-fittings.md`: `CoolerSplit`, `CoolerCompressor`, `VentGrille`, `PowerConduit`, and
`PianoNeon` / `PokerTableNeon` (copied into Rim3D_Codex as `Piano` and `PokerTable`, replacing the Codex models). Job
script: `game/Saved/7gbsjl/neon.ps1` on the PC (agy from the Claude package's LocalCache when run by the queue); sheets on
branch `claude/shots-7gbsjl`. Note: the batch 24 run of 2026-12-14 failed at once (agy.exe not at the plain
%LOCALAPPDATA% path for the queue runner) and needs running again the same way.
