# Hunting and butchering (task N2)

A hunt mark on a wild animal, the Hunting job (walk up, shoot it dead), carrying corpses home, and the butcher table
cutting a corpse up into meat and leather. Code: `HuntJobs.cpp` (the scanners and the three jobs),
`Husbandry.cpp` (the mark and the corpse questions), `Bills.cpp` (the butcher recipe). Tests: `Tests/HuntingTests.cpp`.
Numbers: `data/defs/Rules/HusbandryRules.json` and the `ButcherCorpse` recipe. Builds on
[animal-life.md](animal-life.md) (corpses), [husbandry.md](husbandry.md) (marks) and [crafting.md](crafting.md) (bills).

## The player's side

| Command | What it does |
| --- | --- |
| `MarkAnimal` `Hunt` | A wild, living animal is marked for the hunt. `on` false takes the mark off. A tame animal can't be marked (slaughter it). Marking an animal for the hunt takes its Tame mark off, and the other way round. |
| `AddBill` `ButcherCorpse` | A butcher table cuts corpses up. Count, until-you-have and forever work as for any bill; **until you have counts all raw meat** on the map. The bill's radius limits which corpses it takes (from the table). |

The snapshot's `ThingView::markHunt` shows the mark.

## Hunting

- Who: a colonist with the **Hunting** work type, **a gun in the hands** (a melee weapon is no hunting weapon) and working
  hands. The work type is Violent, so a colonist who can't do violence is never sent. The scanner (`HuntDesignated`) lists marked,
  living, wild animals on the colonist's level, nearest first. **Dangerous animals are skipped:** one that turns manhunter when hurt
  at a chance of `huntAvoidManhunterChance` (10%, ours) or more, which is every predator (bear, wolf, cougar: 20%) and tusker (boar, thrumbo: 50%).
  The mark stays on, so the player sees the colonists leave it; take it off or hunt it by hand with a draft.
- The `Hunt` job is one long step. The hunter walks at the animal (a new path every `huntRepathSeconds`, 3 s, or when the animal
  has moved three cells) until it is within **80% of the gun's range** (`huntRangeShare`, at least 3 m: ours) **times the animal's size
  against a man's** (the height of its aim point over a standing man's 1.15 m, to the power `huntSizeExponent` 1: ours) with a clear
  line of sight, then stands still and shoots (`CombatSystem::shoot`, an aimed shot: the gun's warm-up and its spread by the hunter's Shooting skill).
  It holds still while aiming and firing a burst, and shoots again whenever the gun is ready. A runner is followed.
  A hare (aim point 0.19 m) is shot from about 3.5 m with a revolver instead of 20 m: at 20 m it is a tenth of a man's target and
  nearly every shot missed, so a hunt timed out and started again for game hours (the year run: 107 given up, 7 animals hunted).
  Test `Hunting: a hunter with a revolver brings a hare down`: 7 or 8 hares of 8 in three hours (before: 2).
- The job ends when the animal is dead: `Husbandry::finishHunt` takes the mark off, sets the corpse's `collect` flag, counts it
  (`stats.hunted`) and sends `AnimalHunted`. It fails (and the colonist keeps away from that animal for ten minutes) when the mark is
  taken off, the gun is gone, no path is found, or **15 minutes (`huntMaxSeconds`, ours) pass without a hit**, counted from the first chance of a shot; the walk to the animal may take up to two hours (`huntReachSeconds`, ours; before 2026-12-22 it used up the 15 minutes, and half the hunts ended before a shot) (each new wound on the animal restarts the clock, `Job::count` the wounds seen and `Job::progress` the seconds into the hunt of the last hit; before, a deer that took longer than 15 minutes was given up and the hunt began again).
- **Hunted animals turn on the hunter** through N5, not through anything new here: every bullet that hurts an animal calls
  `AnimalSystem::hurt`, which makes tuskers and predators fight back and lets any hurt animal turn manhunter by its chance
  ([animal-fights.md](animal-fights.md)); the colony alarm then calls the colonists up as for any enemy.

## Corpses

A corpse is the dead animal itself (a pawn with `Health::dead`), as for N1. `Husbandry::isCorpse` says an animal is a corpse to cut up: dead,
on the map, and its def has a `race.meatDef` or `race.leatherDef`. `wantsHauling` says a hauler should move it: it has
the `collect` flag (killed by a hunter, or slaughtered) or still has the hunt mark (a marked animal that something else killed).
The 15-day clear-away timer of N1 still runs, in a stockpile as anywhere.

**Hauling** (`HaulCorpses`, in the Hauling work type, after `HaulToStockpile`): a corpse that wants hauling and lies outside every
stockpile is carried to the nearest stockpile cell that takes it (a stockpile takes it unless it disallows the animal's def) and
that holds no item, no other corpse and nobody's reservation. A corpse in a stockpile stays. Nobody hauls without a stockpile.
The job `HaulCorpse` is the rescue job's steps (walk up, lift, carry: the corpse's position follows the carrier) and then
`DropCorpse`, which puts it down in the cell centre (`PawnAction::DropCorpse`). Animals that learned Haul don't carry corpses.

## Butchering

- The recipe `ButcherCorpse` (users: the butcher table; skill Cooking; giver `DoBillsButcher`, in the Cooking work type) has a
  `butcher` field; `Recipe::butcher` is set, and the bill giver makes a `Butcher` job instead of fetching item stacks.
- **Which corpse:** the nearest to the table of the dead animals that `isCorpse`, that the bill's radius and filter allow (0: anywhere), that
  nobody else holds, that the colonist hasn't just failed on and can reach. Any dead animal will do, not only hunted ones.
  **People are left out by default** (RimWorld's default filter): a new butcher bill's `disallowed` list holds every Things def of
  category `Pawn` with `race.intelligence` `Humanlike`. `SetBillOptions.disallowed` takes pawn defs (races) on butcher and cremation
  bills, so the player lets people in with a list that leaves `Human` out. A dead person (`Human`, `race.meatDef` `Meat_Human`,
  `Leather_Human`) is then cut up the same way, a full body's yield. Before, colonists butchered their own dead in the year run.
- **People as meat and leather (moods, `Mood.cpp`):** items and stuffs of human origin carry `humanlike: true` (`Meat_Human`,
  `Leather_Human`). The butcher of a corpse whose race is `Humanlike` gets `ButcheredHumanlikeCorpse` (-15, 6 days). Eating
  raw human meat gives `AteHumanlikeMeat` (-20, 2 days); eating a meal cooked from it (`PawnAte.part` 1, read from the meal's
  ingredients) gives `AteHumanlikeMeatAsIngredient` (-10, 2 days). Wearing a piece made of human leather gives
  `HumanLeatherApparelSad` (-4, a situation, `apparelHumanLeather`). **Cannibals** do not mind the butchering, like eating
  (+20 raw, +10 in a meal) and like the leather (+4); **psychopaths** feel nothing for butchering or eating and like the leather
  (+4). Situations may now list `notTraits` and `anyTraits`. All the numbers are unverified (ours until checked).
- **The job** (`Butcher`): walk to the corpse, lift it, carry it to the cell beside the table, work, finish. The work is
  **648 seconds** (RimWorld: 450 ticks, wiki; 1.44 seconds a tick), done at the colonist's Manipulation times the light.
  *Not* by body size and not by Cooking skill: skill decides the yield.
- **The yield** is `race.meatAmount` and `race.leatherAmount` of the animal's def, times its body size against an adult's
  (a young animal gives less), times the **butchery efficiency** = (75% + 2.5% per Cooking level) x (1 + 0.9 x (Manipulation - 1)),
  at most 150% (the wiki's formula; the table has no penalty). Cooking 8 with healthy hands: 95%. A deer (90 meat, 50 leather):
  86 and 48 from an adult. The colonist learns Cooking (30 xp).
- The corpse is destroyed and the meat and leather are dropped by the colonist (haulers carry them off). Events: `AnimalButchered`
  (`thing` the butcher, `def` the animal, `target` the table, `amount` the meat, `part` the leather) and `RecipeDone`;
  `PawnAction::Butcher` when the work starts.

## Butchering in the field (sneed 2026-12-10)

"To avoid silly carrying issues, we'll do butchering on the spot (and you get meat) so we don't need a butchering table":
with `fieldButcher` on (`HusbandryRules.json`, default true, ours) nobody carries animal corpses home.

- **The job** `ButcherField` (`HuntJobs.cpp`): walk up beside the corpse, cut for **`fieldButcherSeconds` (3 s, sneed's number)**,
  done at Manipulation (at least a quarter speed), then the corpse is destroyed. The yield is the table's (`butcherYield` with
  `butcherEfficiency`: Cooking and Manipulation), the colonist learns Cooking, events `AnimalButchered` (target none) and
  `PawnAction::Butcher` when the cut starts.
- **The meat and leather go in the cutter's bag** (`Gear::inventory`, `JobSystem::bagNewItems`): onto stacks already there,
  then new stacks, up to the bag's carrying capacity; what doesn't fit is dropped beside the corpse (an elephant's meat).
- **Who and when** (`ButcherInField`, a task in **Hunting**, first, and **Cooking**): any colonist with hands, nearest corpse
  first, a corpse that `wantsFieldButcher`: a dead animal with the `collect` flag (a hunter's kill, a slaughter) or still marked for
  the hunt, or **marked Butcher** (`MarkAnimal` `Butcher`, any dead animal; the overseer's Butcher tile). So a hunter cuts up their
  own kill straight away.
- **Unloading** (`UnloadBag`, in Hunting and Hauling): a colonist (not the one you control, not an animal) with meat or leather in
  the bag carries each stack to a stockpile cell that takes it (`findStorageCell`), the haul job's carry and place steps. No
  stockpile: it stays in the bag.
- **By hand**: in control of a colonist, F on a dead animal within 2.6 m cuts it up (hands-on job, the same 3 s); the bag is yours.
- `wantsHauling` is false for animal corpses while this is on (`HaulCorpses` still carries people to graves and crematoria). The
  butcher table still works for any corpse brought to it.
- Tests: `HuntingTests.cpp` "field butchering" cases (hunter cuts and unloads, 3 s beside the corpse, Butcher mark rules,
  overflow dropped, hands-on, no capture of animals).

**No capturing animals** (sneed 2026-12-10, "remove the ability to capture animals you can't anyway"): the drafted Capture and
Arrest orders refuse an animal ("tame or hunt them"), and the game no longer offers Capture on a downed animal.

## Saves, hash, replay

Section `husbandry` is **version 2**: `markHunt` and `collect` per animal care record and `hunted` in the counters (version 1
files load with none). The state hash adds them only when set, so older recordings hash as before. The job check accepts
`Hunt`, `HaulCorpse`, `Butcher`, `ButcherField` and `UnloadBag`. The command is `MarkAnimal` with mark `Hunt` (nothing new in the replay format).

## Not done

- No skill experience for hunting itself (Shooting xp for the shots is up to the combat system), no hunting with melee weapons.
- The butcher spot (70% yield) and tool cabinets next to the table, the mood effects of butchering and eating people, damaged
  corpses giving less (the wiki says 66%, marked "fact check") and rotting corpses.
- A bill's "store in this stockpile" doesn't move meat and leather: they are carried like any item.
- A hunted animal that drifts off the map edge stays marked; the hunter gives up when its time is up.
