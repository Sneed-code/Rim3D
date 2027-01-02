# Smoking, drinking and taking drugs, as it is seen

sneed, 2027-01-01: many smoking motions, puffs of smoke that last a bit, idle motions for the various drugs, and the mood that
comes with it. What a drug does to a body is in `drugs.md`; here is where people go for it, how they move, what they hold, and the smoke.

## Where and how long (sim)

- Every drug says how it is taken: `drug.use` Smoke, Drink, Sip, Snort, Inject, Pill or Eat (`Things/Drugs.json`), for RimWorld's own time.
- It is carried to a place for it (`DrugJobs.cpp`, weights in `DrugRules.json` `leisure`): a seat, a wall to lean on, or standing
  close to somebody who smokes or drinks already. Never the same spot for everybody; the same game gives the same one. An injection or a pill goes where they stand.
- Those who smoke or drink side by side both remember it (`Thoughts/Drugs.json`). The high's own mood is RimWorld's.

## Movements

Rows in `Motions.json`, chosen by rule: `jobs` Ingest and `uses`, seated or not, `wall`, `at` (furniture). Highs, hangover and
going without are idles by hediff (`hediffs`, `fromSeverity`), now and then, with a face (`face`). A variant is kept for the whole smoke.

A take (`MotionTakes.json`) with `seconds` 0 is still to be filmed: whatever needs it is left out, so a clip is put in by its numbers alone:

- `draws`: from when to when the thing is at the mouth. Measured: `blender -b --python tools/mocap/draws.py -- <folder> out.json <Clip>`.
- `breaths`: when the breath goes out, as seen in the film. Without it, it follows the draw by itself.

`tools/mocap/game_prep.py` keeps both when a clip is registered again.

Two who smoke within 1.6 m of each other, both on their feet or both on one couch or bench, share: on their feet one gives a light, then they pass
one between them or talk with one each; on a seat (`sharing a smoke on a seat`) it goes over and comes back. That clip is the filmed one and then the
same backwards, so nobody has to change places; `passes` lists every hand-over.

A rail or fence is leaned on with both forearms (`rail`): a building says how high it is with `building.leanM`, a motion what it was filmed at (`railM`,
`aheadM`). The trunk comes up or down for the difference (`WorkMotion::railBend`), the head stays level; who is too short for it stands or sits elsewhere.

A motion with `hediffs` comes now and then while standing about. With `seated` it comes only on a seat, in free time, with empty hands and nobody
to talk to: nodding off after too much smokeleaf.

## In the hand and at the lips

`HandHolds.h` (`colony::holds`) says how each kind of thing is held, from the hand's own bones: between two fingers, by the bowl,
round the bottle, a needle, a straw, a pill, a hose. `exhale::atLips` is 0 away from the face and 1 at a draw, over 0.45 s, and turns
the thing to its goal: lips, nostril or the crook of the other arm. Then the arm brings its end there (`ASimPawnActor::UpdateHandToFace`),
on any body, whatever the clip's own body was. The lips are measured on each body shape (`BodyTubes::Of`). They close round the thing and round off to blow.

The water pipe's hose (`holds::hose`) hangs from the pipe to what is held, laid of short pieces, never under the floor.

The things are `WorkTools.json` `motionTools` (hold, goal, half width, the point that meets the lips, the lit end; Unreal's axes, so y is the other
way round than in Blender). `looks` names other rows: each person has one of them (four pipes, two bottles and a mug, two lighters). `fresh` is
drawn before it is lit, `end` when it is dropped. Models by Astra (2027-01-01), laid out by `tools/smoking/pack.py`, listed in
`assets/smoking_art.json`, art steps `smoking-models` and `smoking-art`. A new one: its name in `pack.py`, a row here.

A take says what is in the hands and when: `held` (a start or an end that brings it to the mouth has it all through), `litFrom`, `drops` (let go of, it
falls and lies there to be trodden on), and a second thing in the left hand: `other`, `otherHeld`, `otherAt`. The left hand brings that thing's `meets`
to the lit or `far` end of the first one, by the same rule as the right hand goes to the lips: the lighter's flame to the joint, the mirror under the tube.
`tool` and `lights` are for one of a pair who holds something else than the motion's tool: a lighter, which goes under the end of the partner's
smoke on any two bodies, the other hand along with it round the flame. Who is given a light has the smoke and begins the sharing.
`OtherHand` is no thing at all: the second hand round the same cup, also away from the face.

The pipe's bowl lies among the fingers as far as they were filmed to close (`holdAmong`): it is moved out of every finger and never goes through one.

## Smoke (`Exhale.h`, drawn by `USmokingSubsystem`)

Every parcel keeps the smoke it got: wider means thinner. So a breath is thick at the lips, a cloud a metre on, then a haze that hangs 8 to
13 s in a still room and is gone in a second or two in the wind, with no set lifetime. Breaths differ: ahead, up, aside, through the nose, slowly, in rings,
with a cough. The glow follows the draw; a thread of blue smoke comes off it. At most 900 parcels; far away people have no thread.
`Smoking.Enable 0` hides it all. Textures and materials: `-run=BreathArt` (art step `breath-art`).

## Checks

`Tests/SmokingTests.cpp`; smoke test `smoking` (records only so far, `docs/setup/record-only-checks.md`).
Not possible yet: the colonist you control cannot take a drug by hand.

## Passing one from hand to hand

Of two who share, one draws and hands it over, the other draws: one round of `PairPassJoint`. Who got it last begins the next round, so the two change parts
each round (`MotionBook::turnAbout`) and whoever draws is always who has it. `passes` says when it changes hands; `find_touches.py SmokeShared` turns that into a
touch, the giver's hand on the other's, since the tracking left them a hand's breadth or two apart. A pair filmed together is cut by `game_prep.py` first: the other
one becomes `...B`, about its own spot (`PairPassJointB`).

## Sniffing, pills, injectors

`SnortOver` is the filmed `Snort` mirrored (`tools/mocap/mirror_clip.py`), since the one filmed had the nose hand on the left and the game holds things in the
right. Its other hand, below the face, has the mirror with the powder. A pill lies on the open palm and runs out along the
fingers when tossed. `draws` of a thing that goes to the arm or the nose are written by hand, as `draws.py` measures to the lips.

Made but not used yet (project files `ro6qp7/smoking/pieces`): ashtrays, matches, papers, pouch, flask, glass, cigar, spirit bottles, teapot, pill bottle (an open
hand does not close round it), vial, snuff box, a water pipe to stand on a table.
