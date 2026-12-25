# Concubines

Code: `Private/Concubines.cpp` and the bond in `Private/Social.cpp` (`SocialSystem`). Tests: `Tests/ConcubineTests.cpp`.
Data: `SocialRules.concubines`, `Interactions` `AskConcubine` and `EndConcubine`, `Bonds` `Concubine`, thoughts
`NewConcubine` and `HasConcubine`, three letters. It stands on [social.md](social.md) and [lovin.md](lovin.md).

sneed 2026-12-24: consensual, both allow it, it changes the relationship, and they can have more than one partner.
A **concubine** and her **partner** are two free adults who both chose it. It promises nothing: either ends it when they
like. Concubines are women for now.

## Who

Checked in code (`freeAdult`, `soundMind`, `concubineBar`), not in data:

- **Free**: of the colony, no `Slave`, no `Prisoner`, no `ArrestOrder`. **Never loosen this**: someone owned or held can't
  freely say no. An emancipated slave is an ordinary colonist, asked and answering like any other; freedom is never tied
  to it.
- **Adult**: a Colonist record of 18 or over. `adultAge` can raise the age, never lower it.
- **Of a clear mind**: not downed, not in a mental break, not drunk or high (any non-medical drug's high).
- The colony's rules for couples: attraction both ways (`attractedTo`), a woman has one man and any women, a man any
  number of women.

Every other romance, proposal, kiss and lovin' asks `equalStanding`: **free with free, slave with slave, never across**, and
no prisoner. Slaves may be a couple among themselves (RimWorld, sneed 2026-12-24); a colonist and a slave can't be.

## How it starts

`AskConcubine` is rolled like any other talk. The asker must want it (libido 20%, opinion 10). The other then decides:
0 under its own libido or opinion mark, else `successBase` (0.5) x (1 + its opinion / 100) x (1 + the asker's looks / 100)
x (0.5 + its libido), at most 95%. Single pawns look first: each of the two who already has a partner makes the ask
`partneredWeight` (0.25) as likely.

**A no costs nothing**: no mood, no opinion. Neither asks or is asked again for `retryDays` (1).

**Right click** (undrafted colonist selected, on another): "Suggest A asks B to be concubine and partner"
(`SuggestConcubineCommand`), greyed with the reason if it can't be. A must want to; it walks over (`ConcubineAsk`) and
asks, and B answers for itself. Nothing forces a yes, `InteractCommand.outcome` 1 included. The player answers for their
own character, who is never asked unprompted.

## What it does

- Both: *new companion* +8 for 5 days, *good company* +3 while it lasts, opinion +20. Kisses and lovin' as other couples.
- **Lovin** is the existing abstract kind and lowers libido as before, so both are frustrated less. Every night each says
  yes or no for itself (`concubineTonight`): libido 20%, opinion 0, a clear mind, then an 80% roll. A no has no effect.
- She counts in the man's bed turns (lovin.md "Harems"), but gets the whole lovin' mood, is never *harem jealous* and
  never minds sleeping apart. A wife or lover beside her keeps the harem rules she had.
- She is not bound: if she takes another man as her lover this ends, and nobody was cheated on.

- **Her libido** (sneed 2026-12-24), while she is somebody's concubine or holds the role: it comes back 4 times faster
  (`libidoRecharge`) into twice the reserve (`libidoReserve`). Her bar shows the share left, so one time takes 20% instead of 40%
  and the bar fills in 1.5 days instead of 3: enough for 4 times as often. It is only a reserve: she still says yes or no each
  time, by the same marks. Back to normal when she stops, with the same share on the bar.

## How it ends

Either ends it (`EndConcubine`, on its own once its opinion is 0 or less; or the player's suggestion), at once: no bad
mood, no "ex", no opinion lost. It also ends by itself the moment one of them is enslaved or imprisoned. A death is
mourned as a lover's.

## The role

Code: `Attendants.cpp` (`AttendantSystem`) and `AttendantJobs.cpp`. Data: `Rules/AttendantRules.json`, work type `Concubine`,
five `Serve...` interactions, thoughts `LookedAfter`, `LookedAfterWell`, `LookedAfterBeautifully`.

A sub-job for a free adult woman: select her, **Offer the concubine role** (`ConcubineRoleCommand`). **It is apart from the
relationship above**: the role brings her no partner, and lovin' is no part of the work, its priority or its schedule. No
order starts it. **Keep it so**, and every service clothed and non-sexual.

- **Her answer**: 0.5, more or less by her mood, what she thinks of the others and her traits; never under mood 25. After a no
  she isn't asked for 3 days. She gives it up by herself after 2 days under mood 20, or when asked to. No penalty for either.
- **Her work** has its own column in the Work tab (greyed without the role), and follows her schedule. Warden and Social keep
  their meaning. She goes to free colonists of 18 or over, men and women, at most every 8 hours each.
- **How good she is**: 0.5 + 0.05 x Social scales joy, rest and the small lifts, and picks the thought (+2, +4, +6).

| Service | When | Gives |
|---|---|---|
| Calming | their mood is under 35 | joy, 3% faster work for 6 hours |
| **Massage** | at most every 6 days each, then before the rest | joy, rest, **10% faster work for 7 days** (sneed 2026-12-24) |
| Company, music, a drink | otherwise, in turn | joy, 4 to 5% faster work for 6 hours |

The massage gives the same 10% whoever does it. Lifts never add up: a new one takes the place of an equal or weaker one.
Those at work go on working while she plays or pours. Save section `attendants` 1.

### Motion

- Company and calming play the chat for two, the drink `HandOver`.
- **Massage: seated on a stool, hooked up.** The client walks to a free stool within `seatRange` (30 m) and sits, she goes behind and
  works on the shoulders (`Motions` `ShoulderRub`: clips `PairShoulderRubA` and `B` from a real recording, CMU 22_09 and 23_09,
  `tools/mocap/cmu_pair.py`). It waits up to `inviteSeconds` for the client. Without a stool the two stand face to face as before.
  Each clip alone passes `tools/clipping/check.py`; together six of seven pairs of bodies do (a giant with a very heavy woman has
  2.2% of frames over, limit 2%), and the hands' reach starts with a jerk. Not seen in Unreal.
- **Music: the ukulele, seated** (`PlayForThem`, the `Guitar` clip and the `Ukulele` tool, both already in the game). She takes a free
  chair or stool within `sitRange` (7 m); without one she stands and no clip plays. A clip of playing it standing is on the filming list.
- **At a chair with a back** (dining chair) whoever gives it stands behind the back; at a stool on any side.
- **On a bed**: `Motions` `BackRubBed`, `LegRubBed` (on the front), `ArmStretchBed`, `LegStretchBed` (on the back). See below.

### Massage for everyone

sneed 2026-12-24: anybody may give one, on a chair by chance or on a bed; the two need not be lovers. Plain and non-sexual: the
client is covered, the other is dressed, hands stay off private areas.

- `Interactions` `FriendlyMassage`: comes up like small talk between two **free adults** who both think at least 20 of each other,
  both idle, with a place for it within 15 m. Seldom (weight 0.03, and only once the last lift has worn off).
- It gives the same **10% faster work for 7 days**, but its mood and rest are weaker: `quality` 0.6 of a trained hand's. Whoever
  holds the concubine role gives none by chance: it is part of that work, longer and better.
- Never slaves, prisoners, guests or anyone under 18. Service `casual` in `Rules/AttendantRules.json`, last in the list because saves
  hold its number.
- **Places** (`seats`, best first): the role uses the table, the client's own bed, a stool, a dining chair; friends a stool or a
  chair first. `ownBed` is a bed they own, 0.35 to 0.75 m high, no bunk, nobody else asleep in it.
- **Front or back** goes by the side: the other is always at the client's own left, so at the bed's local +x side they lie on the
  front, at -x on the back. With room on both sides it changes from day to day. No mirrored clips needed.
- On a bed the other **kneels on the mattress beside** the client (`leadKneels`); at the table they stand. Several motions for the same
  place are taken in turn, 10 real seconds each at 1x.
- **Beds and the table switch themselves on**: a place counts only once there is a motion for it. The takes stand in `MotionTakes`
  with 0 seconds, which means "still to be filmed". `game_prep.py --register` gives them their length; then put the measured
  `apart`, `alongHead` and the turns into `Motions.json`. `ConcubineTests` plays them all with made-up lengths.
- **The table works** (2026-12-25): `BackRubTable`, back and shoulders, lying on the front. `ShouldersTable` (on the back) is still to be filmed. **Beds stay off**: Google's
  video filter refused a massage with somebody kneeling on a bed, so `PairBackRubBed`, `PairLegRubBed`, `PairArmStretchBed` and `PairLegStretchBed`
  don't get filmed that way; their rows wait and cost nothing.
- The client lies down on the back (`BedLieDown`), turns over onto the front in 1.2 s (`rollOver`), and back again to get up.
  `BackRubTableLie` is the filmed client turned to lie as sleepers do, so turning over is a roll and not a spin.
- The hands **stroke**: a touch with `slides` lets a hand go where the clip has it, but on the skin of the back it is on (pair-motions.md).
- Job titles (branch xsjp30) must not count a friend's massage as work of the concubine role.

### The massage table

`MassageTable` (Things/Massage.json), 1 x 2 cells: 1.90 x 0.70 m, the padding **0.82 m** high (the height the massage was filmed at), head
end to the north, face rest there. In the build menu under Furniture. Whoever gives the massage stands at the east side (table
facing north), so that side has to be free; against a wall the massage takes a stool instead. Our own model
(`tools/massage_table/table.py`, painted by `tools/lab_grave/make.py`; `solids.py` measures its shape, `look.py` renders it).

## Save

Section `social` 5: `Social.nextAsk` and `ConcubineAsk`; the bond kind is `BondKind::Concubine`. In `Sim::stateHash`.
