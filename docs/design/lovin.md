# Double beds and lovin

Code: `Private/Lovin.cpp` (part of `SocialSystem`), bed sharing in `JobSystem::findBed` (`Private/NeedJobs.cpp`), the
`wantToSleepWithPartner` situation in `Sim.cpp`. Tests: `Tests/LovinTests.cpp`, and the save audit has a double bed and
a couple. Data: `DoubleBed` (`Things/Buildings.json`), `SocialRules.lovin` (`Rules/Rules.json`), thoughts `GotSomeLovin`
and `WantToSleepWithPartner` (`Thoughts2.json`). Decision: [0008](../decisions/0008-abstract-lovin.md). It stands on
social life ([social.md](social.md)) and beds ([needs.md](needs.md)).

Partners (lovers or spouses) share a double bed, and now and then have **lovin**, as in RimWorld. It is abstract and
adults only: the two stay lying in their bed under the covers a while, and afterwards each is happier and thinks a
little better of the other.

## The double bed

`DoubleBed`: 2 x 2, two sleeping slots side by side, 85 stuff, 200 HP, work 1100 ticks (1,584 s), beauty 2, comfort
0.75, rest effectiveness 1.0 (RimWorld's numbers, recalled). Unlocked by **Complex furniture**. A room with one double
bed is a bedroom (rooms count beds, not slots).

## Sharing a bed

- A pawn whose partner owns a bed with a free slot moves into it when it next goes to bed, giving up its own bed.
- Two colonists who both have a social life share a bed only if they are partners (RimWorld's rule): a stranger never
  takes the free slot of someone's double bed. Pawns without a social life (no `SocialRules`) share as before.
- `AssignBedCommand` still puts anyone in any free slot: the player decides.
- **Want to sleep with partner** (-3, RimWorld): a partner on the map whom the pawn thinks well of (opinion over 0),
  and no bed in common.

## Lovin

Checked every game second for each couple (`SocialSystem::stepLovin`, after the fights):

- Both lie in the **same bed** on their sleep job, and the later of the two lay down at most `windowMinutes` (30, ours)
  ago. We have no awake-in-bed state; RimWorld asks that the partner be awake, and the window stands for that.
- Both are free for it: alive, on the map, on their feet, **a Colonist record with age at least `adultAge` (18)** (a
  pawn without one never has lovin), not in a mental break, a fist fight or under the player's hand, not asexual (ours),
  and past their own `nextLovin`.

Then both get a `Lovin` component (partner, start, end, pose) for 6 to 66 minutes (RimWorld's 0.1 to 1.1 hours, from a
hash roll). While it lasts each stays lying in bed whatever its rest. It ends early, with no thought, if either gets up
(drafted, the alarm, fire, starving), is downed or taken under the player's hand.

When it ends in time each partner gets:

| Effect | Size | Where from |
| --- | --- | --- |
| Mood thought *got some lovin'* | +10 for 1 day | RimWorld, recalled |
| Opinion memory *lovin'* about the other | +10 for 1 day, one at a time | RimWorld, recalled |
| A pause before the next | RimWorld's curve over age: 1.5 hours to 22, 4 at 30, 12 at 50, 36 at 75, plus a normal spread of 0.3 hours, at least 0.5 | recalled |

The opinion helps marriage proposals (they need 40 both ways) and keeps cheating less likely (it needs the partner
under 60).

**Pose** (`LovinPose`, cosmetic): side by side, spooning or embracing, one per lovin from a hash roll. Unreal lays the
couple under the covers in it and shows a small hearts icon; a kiss now and then is fine. No fade (the game runs in
real time), no nudity in it and no sex animation.

## Harems (sneed 2026-12-04)

`SocialRules.harems.on` (data, on in Crashlanded). No orientations (gay, bisexual and asexual are out for now):

- **Men love women only. Women love men, and women.** A woman's romance weight towards a woman is
  `womanForWomanWeight` (0.25) times the ratio of adult women to adult men (1 to 4): women prefer men, and turn to
  women more when men are scarce.
- **A man may take many women** (lovers or wives; `MarriageProposal` works for each). A woman has one man at most, and
  any number of women besides (a harem's women often pair up with each other). Another man may not court a woman who has
  a man; only a woman who takes a second man is cheating (the old jealousy). A pawn who already has a partner courts at
  `addPartnerWeight` (0.5) times the usual weight.
- **A harem** is a man with two women or more, and his women. Each harem woman's lovin, wedding and wedding party
  thoughts are her own half-size ones (`GotSomeLovinHarem` +5, `GotMarriedHarem` +10, `WeddingPartyHarem` +5), and the
  lovin opinion she gets is half (`share` 0.5).
- **Harem jealousy** (`HaremJealous`, -2, situation): a harem woman whose man has had lovin with another since he last
  had it with her (`Social.lastLovin` of his against her `lastManLovin`), until she gets hers.
- **Bed turns**: the man takes his women in turn, one a night (`SocialSystem::bedmateTonight`, by entity id, a night
  running noon to noon; anyone away or down is skipped). Before a pawn finds its bed (`JobSystem` `beforeFindBed`),
  `rotateHaremBeds` puts tonight's woman in the man's double bed in place of last night's, who takes tonight's woman's
  own bed (or finds one). A harem woman picking a free bed takes one in her man's room first (`bedPreferred`), and her
  `WantToSleepWithPartner` holds only while her bed is not in his room. A woman not on her night may share with one of
  her women. A room whose beds belong to one man and his women counts as a bedroom (`Rooms::setMatesOf`).

## Libido (sneed 2026-12-04)

`Social.libido`, 0 to 1, for colonists of age with a Colonist record (snapshot `libido`, -1 for none; the colonist
panel's Libido bar):

- Fills from 0 to full in `libido.days` (3 game days), not while lovin lasts. New colonists start at `start` (0.5).
- Lovin lowers it by 40% (`dropWoman`, `dropMan`), 20% for anyone in a harem (`dropHarem`).
- Under `willingFrom` (1%, so 0% on the bar) a pawn has no lovin, whatever its partner wants. Lovin starts when both are
  willing and one wants it: a woman over 40% (`wantsWoman`), a harem's man over 20% (`wantsHaremMan`), any other man over
  0 (`wantsMan`). Lovin is checked for any two lovers or spouses lying in one bed (a woman and a woman too).
- **Self-lovin**: a pawn with no lover or spouse, over 50% (`selfLovinAbove`) when it lies down in a bed, has a `Lovin`
  with no partner and pose `Alone` (snapshot `lovinPose` 3) for 45 real seconds at 1x (`selfLovinSeconds` 1350 game
  seconds), then libido drops by `selfLovinDrop` (0.4, ours). Abstract like lovin: under the covers, a small heart.
- **Sexually frustrated** (`SexuallyFrustrated`, -2, situation) while libido is full.

## Concubines (sneed 2026-12-24)

A colonist may take a slave woman to bed. Same as any lovin on screen: the two lie in a double bed under the covers. Code: `Lovin.cpp`
(Concubines), `NeedJobs.cpp` (Visits). Tests: `OverseeTests.cpp`. Numbers: `SocialRules` `concubines`.

- **Adults only, always.** `ofAge`: a known age of 18 or more for both. `SocialRules::adultAge` can't be read lower than 18, and a pawn with
  no record of its age never passes. Every way in (seeking, the order) goes through `concubineReason`.
- **Who.** Free colonists, men and women; the slave a woman (for now) whom the player hasn't switched off (Prisoners screen, "Concubine:
  yes/no", on by default).
- **Seeking** goes by libido. A colonist with no lover or spouse looks for one over 50% (`seekAboveSingle`), one with a partner only over
  80% (`seekAbovePartnered`), and those without a partner choose first. Only when just in bed or with time on its hands, never in working hours
  or an alarm, and nobody deep asleep is woken. It takes the slave it likes best.
- **A visit** (`ConcubineVisit` on both): to the colonist's own double bed if it has room, else hers, else the nearest nobody owns. The guest's
  slot is only lent. Off if one is called away or it takes over two hours.
- **Afterwards.** The colonist: the usual lift, opinion and libido drop. The slave: libido drops too, a smaller lift (`ConcubineLovin`, +4 where
  lovin gives +10), no better opinion. One in ten (`attachedShare`, settled the first time) grows attached, "Stockholm syndrome" on the
  Prisoners screen: her opinion of that colonist rises as a partner's would.
- Not cheating, no bond, and outside a harem's turns and jealousy.
- **The order:** select a colonist, right-click the slave, "Take to bed as a concubine" (`SlaveCommand` Concubine). It skips the libido marks,
  but both need some libido left and a pause since the last time; greyed with the reason otherwise.

## Kisses (sneed 2026-12-04)

The `Kiss` interaction (Interactions, `requires: partner`): lovers and spouses in earshot by day. The asker walks to the
free cell beside the other (both on a `Party` job; the other waits), then both step in to `kiss.gap` (0.5 m) apart,
the sim turns them to face each other (`Posture` facing) and the `Talking` component shows `Kiss` for `kiss.seconds`
(120 game seconds, 4 real seconds at 1x). `KissDate` holds the pair meanwhile (gives up after `walkSeconds`). Opinion
"kissed me" +3 for a day, mood `Kissed` +2 for 6 hours.

Unreal: the asker plays Mixamo `Kiss`, the other `KissB`; the face goes soft and happy with the eyes shut. **Heights**:
`ASimPawnActor::UpdateKissLean` is a closed loop on the drawn bodies. Every frame both head centres are measured where
the animation really puts them, and each upper body turns about `spine_01` by a small damped step towards the meeting
point (head centres `Pawns.KissGapCm`, 17 cm, apart): the taller one closes more of the forward gap and does all the
lowering, the shorter one stays upright. The step is the least-squares answer for the forward and downward errors (a lean
of t moves the head forward r cos t and down r sin t per radian, r the measured spine-to-head length), so any clip,
height or build meets without set numbers, and the heads ease together without passing through each other.
`WeaponDraw` adds it to the spine bend; it eases back at 30 degrees a second afterwards.

## What Unreal sees

- **Snapshot:** per pawn `lovin` and `lovinPose` (0 side by side, 1 spooning, 2 embracing, 3 alone); `asleep` stays
  true; `libido`. A small heart shows over each pawn having lovin (`LovinHearts.h`, both views).
- **Event:** `Lovin` (`thing` and `target` the partners, `message` "started" with `amount` its seconds, "done" or
  "interrupted").
- **Reads:** `sim.social().inLovin(pawn)`, `lovinIntervalHours(pawn)`, `stats().lovins`.

The cuddling poses under the covers are still a PC task in `BACKLOG.md`. No sex animations, ever: lovin stays abstract.

## Save and hash

Section `social` 2: `Social.nextLovin` and the `Lovin` component (older saves load with neither); `social` 4: libido,
`lastLovin`, `lastManLovin` and `KissDate`. A pawn that moves to
another map loses its `Lovin`, and an away pawn's pause is not kept (`maps` 1). Everything is in `Sim::stateHash`.

## Not yet

- RimWorld's health and opinion factors on how often (we use age only).
- Pregnancy and children: not in the game.
