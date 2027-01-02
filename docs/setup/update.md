# One game folder, one click to update

sneed's rule (2026-11-21): **there is one game, `C:\Dev\Rim3D`, and every merge reaches everything in it** (the
colony, the title screen, the gun range, the character creator, the test scenes). No separate copies to play from.

## Play (sneed)

Double-click **`C:\Dev\Rim3D\tools\update-and-play.bat`** (close the game first). It:

1. pulls the newest version from GitHub (`main`),
2. builds it (the build governor, `C:\Tools\BuildGovernor`, keeps the PC at about 85% CPU and 4 GB RAM free),
3. redoes only the one-off art steps whose inputs changed since they last ran on this PC (hair, clothes, blood,
   wetness, explosions, sounds, guns ...),
4. starts the game on its title screen. The gun range, the character creator and the other test scenes are under
   **Debug** there (`docs/design/new-game.md` "Debug scenes"); **F10** in a scene comes back to the title.

`tools\play.bat` starts the title screen without updating.

### Desktop shortcut: "Update and play CRASHLANDED"

`Update and play CRASHLANDED.bat` on sneed's desktop (source: `tools/desktop/`) is the always-works button. It lives
outside the game folder, so it runs whatever branch the folder was left on: it waits for a running update, puts
`C:\Dev\Rim3D` back on `main` (changes in tracked files go to a named `git stash`, the branch stays, nothing is lost),
then runs `tools\update-and-play.bat`. When `tools/desktop/` changes, the thread that merged it copies the new file to
the desktop.

## The game folder stays on main (all threads)

`C:\Dev\Rim3D` is always on `main`. Never check out a PR branch there: test PRs with the PR test line
(`docs/setup/pcqueue.md` "PR tests"). On 2026-12-05 a thread left it on its test branch and every
update printed "not main: not pulling", so sneed played without the day's merges. `update.py` now guards this: in the
game folder (`C:\Dev\Rim3D`, `RIM3D_PLAY_FOLDER` overrides) it stashes tracked changes, switches to `main` and pulls; if
it can't switch it stops with exit code 2 and a loud message. Test clones on other branches are still left alone
(`--main` switches any copy).

## After every merge: headless update (all threads, standing)

Once your PR is merged, update sneed's game yourself so sneed never has to (sneed, 2026-11-29 and 2026-12-05): through
the PC session, in `C:\Dev\Rim3D`, run

```
python tools\update.py
```

Queue it through the PC job queue (`docs/setup/pcqueue.md`) so a dropped Remote Control session can't stop it:
`python C:\Tools\PcQueue\pcqueue.py add --name update --cwd C:\Dev\Rim3D -- python tools\update.py`, then `wait <id>`.

That pulls `main`, builds and runs the changed art steps. **No game launch and no pop-up windows**: never
run `update-and-play.bat` or `play.bat` for this. It waits by itself if another update holds `update.lock`; never delete
the lock or start a second one alongside. Respect PC hours (from 9am Queensland time), bedtime (wrapped by 11:30pm) and
one Unreal job at a time (wait for another thread's build or test to finish). Say in your reply that the game is updated
(or what failed). If the update fails, fix it in a follow-up PR rather than leaving the game broken.

If an update is already running (one Claude started after a merge, or an earlier click), the new click **waits for it to
finish** before going on and starting the game (`game/Saved/ArtSteps/update.lock` holds the running update's process id).
It used to say "close it first" and offer to play at once, and a game started while the explosion art was being baked
loaded half-written flame pictures: fire drew as grey checkerboard squares until the game was restarted (2026-12-04).

## How the art steps work (Claude)

`tools/update.py` runs the steps in `tools/art_steps.json`, several at once (2026-12-05, below). Each step has a fingerprint: the Git blob ids of
its `inputs` (scripts, asset lists, defs), of its commandlet's own source files and the project headers they include,
the names, sizes and times of the files in its `raw` folders (downloads and Blender output, not in Git), and its
command line. A step with `rawSubdirsFrom` (`{"file": <repo JSON>, "key": <table>}`) lists only the top-level
folders of its `raw` folders that the table names (its keys and their `"from"`): `codex-models` reads only the model
folders in `assets/codex_art.json`, so Megascans and the Astra work folders in Rim3D_Codex no longer rerun the 35-minute
Codex chain (2026-12-21). A step that ends well but leaves something in its `makes` missing (or a `makes` folder with
no files) counts as failed. `playFolderOnly` in `art_steps.json` names hand-made inputs that are not in Git and that no step
makes (`game/Saved/Mocap`): any other copy (a PR test copy) gets the files it lacks from the game folder before the steps
plan, and never overwrites its own; absolute paths into such a folder in its JSON clip lists (`mixamo.json`) are made
relative to the repo, in every folder (a list copied from another folder pointed there). An Unreal step starts 15 s after the last one ended and is tried again (twice, 30 s
apart) only when it died on Unreal's busy cache state (`ZenServerState.cpp`, `!m_IsReadOnly`). The fingerprints of the last successful runs live in `game/Saved/ArtSteps/stamps.json` on each PC. A step
runs when its fingerprint changed, when a step it comes `after` ran in this update, or when something it `makes` is
missing. A step `coveredBy` another is done by that one when both would run (the full `MakeHumanArt` run also makes the
garments). A step that failed is not tried again on the same inputs (`--force <step>` does). Logs go to
`game/Saved/ArtSteps/logs/<step>.log`.
  `rawNamedIn` (`{<raw folder>: <repo JSON>}`) does the same for one of several raw folders: only the subfolders the JSON
  names in its paths. `inputsPart` (`{<repo JSON>: <table>}`) counts only that table of an input: only for a step whose script
  reads nothing else of the file (`codex-models`). A step must use one of the two for `assets/raw/codex` and `{codex}`, which every pack writes to.

```
python tools/update.py --list        what would run now, and why
python tools/update.py --adopt       mark every step done for the files as they are (after running steps by hand)
python tools/update.py --force blood-art wet-look
python tools/update.py --no-pull --no-build --offline
```

**When you add or change a one-off step** (a new commandlet, a new Blender or download script, a new input file), add it
to `tools/art_steps.json` in the same PR, so the next update runs it on sneed's PC by itself. Never tell sneed to run a
commandlet by hand. Steps that write files in Git (`MotionClips`, `tools/clothes_art.py` setting defs) stay out: their
output is committed. Needs Blender 5.2 with MPFB for the MakeHuman steps (`BLENDER` overrides the path); a step whose
need is missing waits for the next update. `{codex}` in a step is the Codex models folder outside the repo
(`RIM3D_CODEX` overrides `~\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex`).

### Steps side by side, no fixed throttles (2026-12-05)

The updater sets no low priority, compile-job cap or worker cap of its own any more: the build governor
(`C:\Tools\BuildGovernor`) lowers whatever is building when the PC is busy. `--threads N` still caps the compile jobs
if ever wanted.

Art steps run side by side. A step starts once every step it waits for has finished: its `after`, `coveredBy` and
`waitsFor` steps (`waitsFor` is order only: it waits but is not re-run because the other ran), any earlier step whose
`makes` is inside its `raw` folders or `makes`, and, for a step with a commandlet, the commandlet step before it, so
Unreal steps still run one at a time in list order. Blender and Python steps (mostly one core each) run beside the
Unreal one, up to 4 at once (`--jobs N` or `RIM3D_ART_JOBS`; `--jobs 1` is the old one at a time). A step starts only
if the free RAM, less what steps started in the last minute will still take, covers its expected size (10 GB for a
commandlet step, 3 GB Blender, 1.5 GB Python; a step's `"ramGB"` overrides) and leaves 4 GB free; while a step waits
for RAM no later step starts ahead of it. Each finished step is stamped right away. **When a new step reads what
another non-Unreal step writes, give it `after` (or `waitsFor`, or list the file in the other's `makes`)**, or they may
run at the same time.

### Art cache (2026-12-16)

A step with `"cacheDirs"` (creator-bodies, scan-skin-bake, hair-grow, cobra-bake: the slow Blender ones) keeps the
files it wrote there in `C:\Dev\Rim3D-artcache\<step>\<key>` (`RIM3D_ARTCACHE` moves it; `off` turns it off). The
key is the step's own inputs plus the keys of the steps it comes after or reads from. When a step would run and its key
is in the cache, the files are copied back instead (`copied from the art cache` in the log): the PC queue's warm test
copy and the game update after a merge reuse each other's Blender work. Each update also stores up-to-date output the
cache doesn't have yet; `--seed-art-cache` does only that. The newest 2 keys of each step are kept. Give a new slow
Blender step `cacheDirs` too (the folders it writes into; only files it changed are kept). A step that rebuilds only
the part of its output whose inputs changed (hair-grow) also needs `"cacheWhole": true`: it keeps every file in its
`cacheDirs`, because the part it wrote here alone would leave a copy that is further behind with old files under new keys.

**What must not get `cacheDirs`** (looked at 2026-12-23): `codex-art`, `solid-shapes` and `building-detail` all write into
the same mesh files, and `breakables` and `build-look` also change shared master materials. A copied-back cache of one
would undo the others' work or skip the material change. `codex-models` is safe: its folders are its own except for the
models of other steps that use `codex_prep.py`, which `cacheSkipFrom` (their model lists) leaves out. **A new step that uses `codex_prep.py`
with its own list must add that list there** (`test_update.py` checks it).

### Only what changed (2026-12-22)

Three slow Blender steps now skip work whose inputs haven't changed, even when update.py runs them:
- **hair-grow** grows only the styles whose key changed (`grow_keys.json`, tools/makehuman/hair_keys.py).
- **garments-fit and stumps-fit** fit a creator base again only when its key changed (tools/makehuman/fit_keys.py).
  The key covers the base's settings from creator.json, the garment and limb lists, the limb models, and every repo
  file the fit read last time (fit_trace.py records them). Their keys sit in `Garments/fit_keys.json` and
  `Garments/Stump_keys.json`; the log says `unchanged since the last fit, kept`. A change to creator-bodies that the
  clothes don't read (a skin texture, the MetaHuman-layout bases) no longer refits every garment. `--all` fits every
  base again.

Inside a base, creator-bodies, garments-fit and stumps-fit build only the body shapes a change touches, and hair-life loosens
only the styles it touches (2027-01-02, [shape-store.md](shape-store.md)).

All three set `cacheWhole` and are written only after a step finishes. A missing output file means the work is done again.

**hair-grow's two bases run side by side** (`"runsSideBySide": true`). This happens only when free RAM covers both
(6 GB each, `runGB`) above the 4 GB reserve; otherwise they run one after the other. One hair run peaked at 3.8 GB.
`RIM3D_SIDE_BY_SIDE=off` turns it off.

## Stopping an update part way

Closing the window or pressing Ctrl+C during an art step leaves that step half done (the MakeHuman import, for
one, clears its folder first). `update.py` then stamps nothing for it, so the next `update-and-play.bat` runs it
again; every other step running at that moment is stopped too and runs again as well. `makehuman-bodies` also lists the creator bodies in its `makes`, so a missing body is redone even when
nothing changed (2026-11-26: the colony creator showed Unreal's grey dummy after a stopped import).

Each step is stamped with its fingerprint taken when it finishes, not when the update started: steps whose raw
folders earlier steps fill (`makehuman-bodies` reads the Blender bodies, `hair-grooms` the grown hair) used to look
changed on every update and ran again for nothing.

## Test copies (Claude only)

PR test builds on the PC use their own copies (`C:\Dev\Rim3D-pr<N>`), but nobody plays from them, and
`update.py` never pulls a test copy that is not on `main` (the game folder itself is switched back to `main`, above).

## Letting Claude update without a typed OK

Claude Code's auto mode safety check on the PC used to refuse `git pull` and `update.py` in `C:\Dev\Rim3D` until sneed
typed OK. `tools/allow-claude-updates.ps1` (run once, 2026-11-28) adds narrow allow rules (`git pull`, `update.py`,
`update-and-play.bat`, `smoke.ps1`) and an `autoMode.environment` note saying these and the `C:\Dev\Rim3D-*` test
clones are routine, to `%USERPROFILE%\.claude\settings.json` (auto mode reads `autoMode` only from user settings, not
project settings; it keeps narrow allow rules and drops broad ones like `Bash(*)`). It keeps existing settings and
saves a backup. Restart the Claude desktop app afterwards.
