# The voices of the races

Every race cries out in its own voice: a light hit, a bad hit, dying, lying hurt, anger, fear, and grunts at its own blows and
behind a guard. sneed on the first set (2026-12-24): good, but some cut off quickly and a little tinny and robotic. This is the second.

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
| Serpentrix | people whose voice comes out of a hiss and runs out into one (`lead`, `tail`, `own`, `bright`): light and breathy, no growl, unlike the lizard-kin |
| Buteos | human: their lineage says `"voice": "Baseline"` (sneed, 2026-12-24) |
| The Guess | nobody's voice: many people layered, warped, reversed, with whispers |

Women of a deep-voiced race go down only `womenShare` of the way, so they still sound like women.
No recording of a child, nor one by an uploader who says they are under 18, is used.

## Whole, warm and human (sneed, 2026-12-24)

- A take runs on into its own decay (`read`), whatever was cut is let down (`settle`), and a short dark room lies round it (`room`).
- Pitch and throat move together, by speed alone. Shifting them apart, an even buzz and hard overdrive are what sounded like a machine;
  roughness is an uneven flutter now (`flutter`), beside the clean voice.
- `warm` lifts the chest and lets the shrill part down as far as it stands out.
- **`faults` turns down** what ends or drops off abruptly, is thin, or beats evenly; the tool then tries again, and
  `tools/tests/test_voices.py` checks every file. It found fault with 281 of the 682 sounds of the first set and none of these.
- Sounds a classifier took for a robot or a child are listed under `remake` in `assets/sound_voices.json` with how many tries to skip.
- No AI-made voices as sources, for humans neither (the Neon lines are out of these cues since the second round).
- **No spoken words** (sneed heard someone say "roar"): run speech recognition over new takes; a shouted "no" is the only word left.
- `fused` animals (panther, wolf, fox, cat, lizard) share one throat with the person: one swell, one colouring, the animal's rasp tears the
  human voice (`fuse`). The other animals lie under the voice (`blend`).
- **Harpies have four voices** (sneed: all but the fast trill, an even chance): `variants` on the Voices def. `SoundPerson::id` picks one
  for life. Any race can have more voices this way.

## Grunts in a fight (sneed, 2026-12-24)

| Cue | When |
|---|---|
| `Attack` | its own light blow begins |
| `Strong` | its own heavy blow begins |
| `Vicious` | an execution, a critical blow (riposte, backstab, a stab at one lying down), or a blow that downs or kills: MeleeHit `count` 4 |
| `Block` | a blow caught on its weapon or shield, or it leans its shield into somebody (`ShieldShoved`) |

Each has a 1 in 3 chance. Once one of the first three is heard, that pawn gives none of the three for 10 s; `Block` has its own 10 s. The
harder the blow, the louder and the farther it carries. Three takes each.

## Pleading and the last breath

`Plead` (wordless sobbing and begging; women 5 takes, men 3) and `Last` (choking on the last breath, 3) exist for every race. **Nothing in
the sim plays them yet**: they are for the executions on downed people, whose own rules say who pleads and who stays silent. Never for
anyone under 18. Little of the race's shaping is left in them, because a shaped sob soon sounds like laughter or a machine; every take was
checked with a sound classifier for laughter, a sexual tone and robots.

## Laying an egg

`Strain` (a breath in, a held push, letting go; 3 takes, about 2.4 s) and `Relief` (one long breath out, 3) exist for the women of a voice
with `eggs`: harpies (all four voices), Serpentrix, lizard-kin. Heavy work and then relief, nothing else: checked against a sexual tone.
They must sound clearly like a woman (sneed, 2026-12-25: the first ones "sounds like a guy doing it almost"; they were a man's lifting grunts,
played faster). So they are never slowed down for a big throat, and the animal only lies quietly under them instead of being fused in.
**Women's cries are made from women's recordings only**, for every kind and race; `tools/tests/test_voices.py` checks it.
A part may be played a little `higher`. A `Strain` is put together from `parts` in `assets/sound_voices.json`. The egg-laying work plays them.

## What the game does (`Sound.cpp`, `SoundSubsystem.cpp`)

- `soundRaceCue` finds the cue: the Voices def with the lineage's name, else the one its lineage names in `voice`, else
  **Baseline: a new race sounds human until it gets a voice.**
- A wound under `badHit` (14) damage is `Hurt`, from there, or when a part comes off, `Pain`, whatever made it. Going down is `Pain` (or what
  the voice's `fall` names), a violent death `Death`, lying awake `Downed`. These replace the general `Pawn_Hurt` and `Pawn_Death`.
- Humans are made from the game's older voice files where there are some (`sneed` in the list), and scream when they go down as when they are killed.
- `Anger` when it spots an enemy, fights back, is cornered or goes berserk, `Fear`
  when it runs for cover or dives from a grenade. All grunts, shouts and gasps wait for silence and have a cooldown per pawn; no two pawns shout or gasp within a third of a second.
- **Children (under 18) make none of these sounds**, nor the general pain and death cries.
- A big body speaks deeper (`sizePower`), everyone a little differently (`personal`), always the same for the same pawn.
- No cue plays the same take twice in a row (all sounds, not only voices).

## Adding a race

1. Add a def to `data/defs/Voices/Voices.json` with the lineage's name; copy the nearest race's `make`.
2. Run `python3 tools/sounds/voices.py --raw <any empty folder> --only <Race>`: it fetches the recordings and makes the sounds.
3. `python3 tools/check_defs.py`, `python3 tools/sound_assets.py --check`, and the `voices:` tests.

To share another race's voice, put `"voice": "<Race>"` on the lineage instead.

## The Guess

`Guess_Idle`, `Guess_Hurt`, `Guess_Pain`, `Guess_Death`, `Guess_Effort`, `Guess_Strong`, `Guess_Vicious`, `Guess_Block`, `Guess_Anger`, `Guess_Fear`. Its def names
them in `visual.sound`; `Strong`, `Vicious` and `Block` are not used yet.

## The other three monsters (sneed 2026-12-25)

`python3 tools/sounds/monsters.py --raw FOLDER` makes `PorchLight_*`, `Cradle_*` and `Undertow_*` (94 files, 24 cues) from the 109 recordings in
`assets/sound_monsters.json`, with this page's own helpers, checks and rules (whole endings, no spoken word, nobody under 18). Each sound is laid together from pieces:

- **The Porch Light**: dry timber, a gas flame, glass, a stag underneath. `Knock` is the three polite knocks, `Out` its light going out before a strike.
- **The Cradle**: shushing and rocking, bones, telephone bells, and the races' own cries down a telephone line. It dies like a call that is cut off.
- **The Undertow**: breaths dragged in past water, coughs, surf, wet hands. Never sighs: a sound classifier took the first ones for something else.

Cries (idle, hurt, effort, death) are named in the def; everything that belongs to a movement (knocks, the ribs shutting, the dunking, every step) in `sounds` in
`assets/animal_art.json`, written by `tools/monsters/pack.py`.

## Things that have no throat (sneed 2026-12-25)

`python3 tools/sounds/monsters_stone.py --raw FOLDER` makes the nine of [golems.md](golems.md) and `Hit_Stone|Iron|Clay|Ice|Glass` the same way, by one table of what each is made of (`STUFF`: what is struck,
what breaks, what drags, what runs through it, the small bits, the weight). `<Name>_Break` is played when the dead body comes apart (the def's `visual.sound.break`).

`python3 tools/sounds/monsters_hard.py --raw FOLDER` makes `Clatter_*`, `WidowFig_*` and `Hit_China|Wood` (98 files, 21 cues) from
`assets/sound_monsters_hard.json` and the wood and thuds of the three before. None of them has a voice: what they say is said with what they are made of. The Clatter's roar is every
plate it has, shaken, and then silence; the Widow Fig pulls roots out of wet ground. Loudness is set per piece, so leaves are kept 5 dB
under the rest or they hiss over everything.

## All eye and all mouth (sneed 2026-12-26)

`python3 tools/sounds/monsters_float.py --raw FOLDER` makes `Onlooker_*` and `Gaze_*` (52 files, 13 cues) from the recordings of the three monsters and the races' people. The Onlooker breathes through all its
gills at once, its eyes click wet in their sockets, and its call is a question asked with a throat that size. A look is heard twice: the eye filling (`Gaze_Aim`, the warning), then the
line in its own voice (`Burn`, `Cold`, `Shove`, `Rot`) and the spot it lands on (`Hit`).

## Down below (sneed 2026-12-27)

`python3 tools/sounds/monsters_den.py --raw FOLDER` makes `Spider_*`, `Mimic_*`, `Slime_*` and `Leech_*` (206 files, 46 cues) from the recordings of the monsters before them and of the races' voices. A spider hisses
and creaks and its feet tick; a mimic is wood, hinges and a wet throat; a slime has only mud and water; a mindleech breathes in through its feelers, and its thought is a held note that ends in a knock.
