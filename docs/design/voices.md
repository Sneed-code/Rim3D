# The voices of the races

Every race cries out in its own voice: a light hit, a bad hit, dying, lying hurt, straining at a blow, anger and fear.
The sounds were made from free recordings and checked only by measurement (pitch, length, loudness, a program that names
sounds). **Nobody had listened to them when this was written**; sneed judges them.

## How a voice is made

`python3 tools/sounds/voices.py` reads two files and writes everything else:

- `assets/sound_voices.json`: the recordings (Freesound, CC0 or CC BY), with author, licence and page, and the takes cut from them.
- `data/defs/Voices/Voices.json`: one def per race with the name of its lineage. Its `make` says pitch, throat length, roughness,
  breath, tilt, a growl, and which animal lies under it and how loud.

It writes `game/Content/Rim3D/Sounds/cues/Voice_<Race>_<F|M>_<Kind>/<n>.wav`, `Guess_<Kind>/`, the cue defs
(`data/defs/SoundCues/Voices.json`) and the credits block in `Sounds/CREDITS.txt`. Never edit those by hand.
The wavs are in Git, so nobody needs the raw recordings (the tool fetches them again when remaking).

| Races | Made as |
|---|---|
| Drow, impid, ashborn, delver, frostkin, warbred | people with another pitch, throat and roughness; a little animal in some kinds |
| Orcoid, cat-strain, harpy, panther-, wolf-, fox-, lizard-kin | people blended with a real animal (boar, cat, bird of prey, big cat, dog, fox, lizards) |
| The Guess | nobody's voice: many people layered, warped, reversed, with whispers |

Women of a deep-voiced race go down only `womenShare` of the way, so they still sound like women.
No recording of a child, nor one by an uploader who says they are under 18, is used.

## What the game does (`Sound.cpp`, `SoundSubsystem.cpp`)

- `soundRaceCue` finds the cue: the Voices def with the lineage's name, else the one its lineage names in `voice`, else
  **Baseline: a new race sounds human until it gets a voice.**
- A hit under `badHit` (14) damage is `Hurt`, from there `Pain`. Going down is `Pain`, a violent death `Death`, lying awake `Downed`.
- **sneed's recordings stay**: human women keep theirs for light hits, going down, dying and lying hurt; human men for light hits,
  going down and lying hurt.
- `Effort` at a blow (sometimes; a heavy blow always), `Anger` when it spots an enemy, fights back, is cornered or goes berserk, `Fear`
  when it runs for cover or dives from a grenade. These wait for silence, have a cooldown per pawn, and no two pawns shout within a third of a second.
- **Children (under 18) make none of these sounds**, nor the general pain and death cries.
- A big body speaks deeper (`sizePower`), everyone a little differently (`personal`), always the same for the same pawn.
- No cue plays the same take twice in a row (all sounds, not only voices).

## Adding a race

1. Add a def to `data/defs/Voices/Voices.json` with the lineage's name; copy the nearest race's `make`.
2. Run `python3 tools/sounds/voices.py --raw <any empty folder> --only <Race>`: it fetches the recordings and makes the sounds.
3. `python3 tools/check_defs.py`, `python3 tools/sound_assets.py --check`, and the `voices:` tests.

To share another race's voice, put `"voice": "<Race>"` on the lineage instead.

## The Guess

`Guess_Idle`, `Guess_Hurt`, `Guess_Pain`, `Guess_Death`, `Guess_Effort`, `Guess_Anger`, `Guess_Fear`. The creature is not in the game yet;
name them in its def's `visual.sound` (`idle`, `hurt`, `death`).
