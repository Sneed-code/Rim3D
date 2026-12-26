# Worker machines: models, motions, sounds

The hauler, builder, farmhand and sweeper have models of their own, and the breacher has a mining motion. What the machines *do* is
in [binders.md](binders.md); this page is how they look and sound. Everything here only shows what the sim says.

## The four

One family: worn bone paint over dark wet steel, a red eye, and a second dull paint each. The outline says the job.

| Machine | Outline | Height | Second paint | Its work |
|---|---|---|---|---|
| Hauler | squat fork-lift on two legs, forks for hands, weights on its back | 1.28 m | slate | lifts, carries with forks level, stacks |
| Builder | welder's mask, gas bottles, wire reel, lamp on a boom, turning tool head | 1.49 m | oxide brown | welds and drives bolts, low and high |
| Farmhand | wading bird: long legs, seed drum, burlap crop sack, sickles for hands | 1.40 m | olive | cuts with alternate sickles, sows with a dibber |
| Sweeper | low shell on six legs, dust drum with a hose, two disc brushes, roller | 0.40 m | blue-grey | swings its nose, brushes turning |

About 98,000, 93,000, 91,000 and 61,000 triangles; painted sheets of 4096 (sweeper 2048) from scanned metals, paint, rubber and burlap
with chips, rust, grime, mud, seams and bolts.

**Damage:** each has 4 to 8 armour plates that tear off as its health falls (`rig.shed`), with real machinery under them; limbs can be shot
off (`rig.sever`); sparks, smoke, fire and oil come from named points (`Fx_*`); it staggers, shuts down, restarts and collapses.

## Which motion plays when (`AnimalActorWork.cpp`)

| What the sim says | Clip |
|---|---|
| at work mining | `Mine` (breacher: one claw drills while the other rakes) |
| sowing | `Work_Sow` |
| building the upper half, taking down, windows, roofs | `Work_High` |
| any other hands-on job, or standing at dirt to clean | `Work` |
| carrying something | `Idle_Carry`, `Walk_Carry`, `Run_Carry`, with the item drawn on the forks (`Fx_Hold`) |
| takes up or puts down a load | `Lift`, `Lower`, cut short as soon as it walks off (the sim does it in a moment) |

A clip a machine lacks falls back on `Work`, then on standing. Weld sparks and light, stone dust, soil and swept dust follow the clip's own sound
events, so moving a sound in `assets/mech_sounds.json` moves its effect. Workers change from walk to run at the middle of the two speeds.

## Shot where it stands

`data/defs/Hitboxes/WorkerHitboxes.json` holds boxes measured from each model, upright and collapsed (they used a person's before).
The sweeper is on a two-legged body plan like the rest, so its middle legs count as its legs and its brush arms as its arms.

## Making them again

Scripts in `tools/worker_mechs/`: `kit.py` and `family.py` (parts all four share), one file per machine, `motion.py` (walks, springs, rams),
`paint.py` then `rig.py` (sheets, then skeleton, clips, measurements and checks), `look.py` (pictures), `tunneler_mine.py`, `make_sounds.py`
(CC0 recordings from Freesound), `wire.py` (writes the game data from the measurements).

`rig.py` checks every clip: no limb past its length, feet that stand don't slide, loops close, nothing under the ground, rams inside their travel.

`repaint.py` with `tunneler_paint.py` gives the breacher the Remnant's whitish paint inside its finished file (4K, 482 pixels a metre;
shape, bones and clips stay as they were, and the script compares them afterwards). Another finished GLB needs only its own module like it.

On the PC the finished files go in `Rim3D_Codex\_claude_workers`; the art step `worker-mechs` installs them.
