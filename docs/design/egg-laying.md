# Eggs of harpies, Serpentrix and lizard-kin

sneed, 2026-12-24: the women of these three lay an egg now and then, about every 5 days, on waking or just before bed. It is a large
food source, worth twelve hen's eggs, and she puts it in the food store herself. Buteos don't lay. The eggs never hatch.

## The rule

One rule for every race, `colony::EggLaying` (`ColonySim/EggLaying.h`). It knows no race: a gene with an `eggs` block lays.

- `Genes/RaceGenes.json`: `"eggs": {"thing": "EggHarpy", "everyDays": 5}` on HarpyBody, SerpentrixBody and LizardKinBody.
- `Rules/EggLaying.json`: how long each part takes (real seconds at 1x), how soon after waking, when she tries again. All ours.
- Grown women only. People who belong to a town, not the map, are left out. Prisoners lay, but don't haul.
- **When:** due, and either within an hour of getting up or about to lie down. A day overdue she no longer waits. Hungry, she eats first.
- **Where:** a free cell beside her own bed, else a quiet spot near by, indoors if there is one, away from others.
- **Called away** (drafted, attacked, downed) she stops where she is and tries again an hour later at the soonest. Once the egg is out
  it is an ordinary item, whatever happens to her.
- **After it** she carries it to the best store once (`makeHaulJob`). No room, or something in between: whoever hauls next takes it.
- A small mood lift, `LaidEgg` (+4 for half a day).

**Cooking:** one egg is 3.0 nutrition, six simple meals' worth, so a recipe of one food makes as many meals as what went in covers
(`BillSystem::batches`), with the work to match. Recipes of several foods leave far too big things alone.

## The motion

Jobs run through `EggPhase`: undress 2.6 s, squat 1.8, strain 8, drop 1.4, look 2.4, rise 1.8, dress 2.6. `colony::eggPose` (`EggPose.h`) poses
the body for all three races, on longer or shorter legs, bird's feet or a person's: hands to the waistband and down with it, a deep squat
with the feet flat and turned out, three pushes (breath in, held, let go; the last the longest), the shoulders drop in relief, she looks
down at the egg, gets up and dresses. A bodily function, nothing else.

- **Trousers:** `ThingView::eggBare`. What she wears on her legs alone isn't drawn then, by the path that draws anybody without it; it
  stays hers and worn. A one-piece (robe, scraps, suit) stays on.
- **Wings and tail** follow their own rules at rest: wings packed, tail round to one side (wings-tails-rest.md).
- **Face:** the pain face for the strain, eyes closed and a smoothed brow for the relief.
- **The egg** is let go of beneath her with a little forward speed and spin (`ULooseSubsystem::DropItem`) and falls, bounces, rolls and lies
  still by the loose things' rule (loose-things.md).
- **Voice:** the events `EggStrain` (each push) and `EggLaid` play `Voice_<Race>_F_Strain` and `_Relief`; without such a cue, silence.

### The belly

sneed (12-25). The egg shows through the skin of her lower belly (`EggBelly.h`): a soft bulge while she undresses, a little lower and drawn tighter with
each of the three pushes, back by a third when she lets go, and flat as the egg drops. The outside of the lower belly and nothing else: a soft box round
it (`eggBellyWay`) keeps lap, hips, ribs and arms still. One size for the three races. What she wears over it goes along. It is the
stretching-skin rule (skin-stretch.md "In the game"); called at the end of the pose by `ASimPawnActor::ShowEggBelly`. Numbers to
turn: `kBellyFlesh` (how far it stands out, 4 to 5 cm now), `kBellyFirst` and `kBellyLast` (where). In the deep squat with the hands on the
knees much of it is hidden from the side; it is seen best while she still stands and from the front.

## The eggs

`tools/eggs/eggs.py` makes all three from seeds (art steps `eggs`, `eggs-prep`, `eggs-art`). Harpy: 15 cm, hard shell with pores, buff with brown
speckles in two depths. Serpentrix: 19 cm, long, dull and leathery, with a dent or two. Lizard-kin: 17 cm, cream, the same kind of skin.

## Another race

An `eggs` block on its gene and an egg in `Things/AnimalProducts.json`. Tests: `EggLayingTests.cpp`, `EggBellyTests.cpp`. In the game: smoke `rest`, phase `rest_egg`.
