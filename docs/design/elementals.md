# Fire, ice and lightning

Three that are what they are made of ([golems.md](golems.md) for the family and the coming apart).

| | **the Slagheart** | **the Calving** | **the Fulgurite** |
|---|---|---|---|
| What | a fire that stood up in a slag heap: crust over embers, no legs, hangs 0.25 m up | a piece of a glacier, with what it has frozen in on the way | the glass root lightning leaves in sand, with the bolt still in it |
| Size | 2.7 m, 700 kg | 3.2 m, 1.1 t | 3.0 m, 160 kg |
| Looks | slag, obsidian, charcoal | glacier, black ice, moraine | dune, volcanic, rust |
| Pace | 7.5 m a second | 6.4 | **10.5**, the fastest thing on foot |
| Harm | burns: two rakes and an embrace | an ice maul, a hand that freezes, an icicle straight out | electric: two hands, and itself as a bolt |
| Weak to | cold | fire, hammers | one good blow with a hammer |
| Hardly hurt by | fire | cold | electricity |

The fire, the sparks and the cold round them are the game's own live effects, never part of the model: the model only has the glow under the crust and in the glass.

## How the live effects hang on them

Data only, in the monster's art entry (`assets/animal_art.json`, written by `pack.py`: `LIVE`, `LAMP`), so any creature can have them:

- `live.burns`: limbs (`bone`, `to`, `fat` in metres) that feed the live fire kit as capsules, so flames lean and trail when it moves. The kit takes 14 burning shapes near the eye at most: the Slagheart uses 6.
- `live.arcs` and `arcsASecond`: small bolts jump between these bones, more while it strikes. Only limbs and the head: an arc between two bones of the trunk runs inside it and is never seen.
- `lamp` with `steady: true`: a light in the chest that stays on while it strikes and goes out when it dies.

`ASimAnimalActor::FeedLive` does it; all three stop at death. Cold mist round the Calving isn't made yet.
