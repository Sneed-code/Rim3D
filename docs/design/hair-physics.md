# Hair physics

## The universal rule (2026-12-15)

Start outside the face and body. Carry that shape with the head. Give the lengths a small, bounded response
to movement through drag, with gravity and contact still active. The same final geometry check applies to every cut,
both sexes, hats, undercoats and static hair. The sections below describe earlier settings.

**Geometry.** In Blender metres, front is -Y. Measure both FBX eyes together. Protect +/-55 mm around their centre,
from the chin (85.5% of stature) to 14 mm above the top of the eyeballs, from 35 mm behind their centre out to infinity
in front. Test every straight segment against the box. Point counts alone missed segments with both ends outside.
The style's fringe trim still defines the cut. After all fitting, hat pressure and combing, check_hair.py lifts short
fringes and sweeps longer locks to one side at 66 mm, easing out below the chin. It projects embedded points onto
the skin using a 2 mm ray grid followed by nearest triangles. A second plane constraint handles curled ends pressed
back by hats. Keep the roots above the transition and choose guides after correction. Two 29 mm head capsules follow
the eye columns to the jaw within the existing 94 shapes. Runtime subtracts the 2 mm guide radius. These rounded
guards resist a swing toward the face. They cannot enforce the entire infinite box during simulation.

**Motion.** UE 5.8 NiagaraDataInterfaceHairStrands.cpp differentiates the already scaled bone velocities. A 30 cm
pop at 60 Hz with the previous 0.3 scale supplies 540 cm/s and then the opposite acceleration on the next frame.
A 180 degree turn in one frame still supplied 2160 degrees/s at the old 0.2 spin floor. A changing spin scale itself
created acceleration. In NiagaraStaticCollisionConstraint.ush friction acts on node velocity relative to the moving
surface. NiagaraAngularSpringMaterial.ush damps the relative motion of neighbouring nodes. Neither bounds the
incoming bone impulse. Rest points inside barriers repeatedly demand opposing contact and spring corrections.

Replace chest space, the spin ramp and the moving teleport threshold with local head space, both bone scales zero
and TeleportDistance zero. The component follows even a warp. The only extra force input is opposite head travel
at 12%, limited to 60 cm/s, filtered over 120 ms and limited to 360 cm/s². Ignore samples at or above 1200 cm/s
or 720 degrees/s and frames over 100 ms. Add weather at the single AirVelocity assignment. No velocity derivative
of this input is sent to the bone solver. Moving damping is 0.055, rising to 0.08 after 0.6 s still over another
0.6 s, easing out over 0.3 s. Keep friction 0.6 to 1.5, preload, ten substeps, ten iterations and 32 nodes.
Hold bend at 0.08 for the first 35%, taper to 30% at the tip. Existing braid material overrides stay intact.

**Refits.** The old minimum over all garment vertices always beat or tied the directional minimum, so a seam
could suppress an entire outward fit. Take the median within 35 degrees, at least three vertices, plus puff and
3 mm. Keep 4 cm normal and 11 cm armour growth limits. On a changed fit avoid SetPhysicsAsset, which calls
ReleaseResources. NiagaraDataInterfacePhysicsAsset.cpp collects the asset every tick but refreshes extents only
when primitive counts change. Alternate one scalp sphere with a 0.1 mm capsule to refresh extents without adding
a primitive. Reuse the same variant while the fit key is unchanged. This depends on UE 5.8 internals.
Keep forced LOD and distance hysteresis. Removed explicit ResetSimulation on show. UE still initializes at
hidden-to-visible activation. Count rising reset flags during continuous visibility.

**Evidence and limits.** The cached base cuts had 34,883 intersecting curves in 55 of 100 combinations. Replaying
the correction cleared all 100 and 144 extra variants. Female LongStraight itself had zero at rest. A moving curtain
cannot be diagnosed from that rest shape alone. Base-cut sampled worst skin depth went from 14.63 to 0.80 mm.
The bare groom can intersect a vest by centimetres before collision. The revised shell still leaves some exposed
garment vertices. A hand crossing the hair, extreme sliders, a moving collar, guide interpolation and activation
still need the PC stress run. No new solver passes or guide budget. GPU time and in-game stability are unverified.

The hair-grow step raises on failed face clearance. The hair-check step reopens both exported sets, checks counts,
face and sampled skin depth and reports shirt/vest overlap before hair-grooms. For old files use Blender in background
with --python-exit-code 1 --python tools/makehuman/check_hair.py -- BODY.fbx GROOM_DIR --preview-fix.
Drop --preview-fix to check what was actually exported.

sneed (2026-11-19): "the hair on my female character (long) clips through my body!! why?! how hard is it to have
natural hair that obeys laws of physics?" Long hair must hang, swing and rest on the body, on every pawn and every
hair style, without costing much when many pawns are on screen.

## Why it clipped

Long hair on MakeHuman bodies moves on bone chains (`mh_common.add_hair_bones`: five chains, `hair_c1_1` to
`hair_c5_4`, down the back, the back corners and the sides; a ponytail has its own `ponytail1...` chain). Until now
the game swung those chains with a home-made spring that knew only where the head was: it bent the hair towards the
ground and swung it against the head's starts and stops. Nothing in it knew where the back, shoulders, chest or arms
were. Whenever the body moved into the hair (turning the head, hunching to aim, a shoulder rolling forward in a swing,
an arm coming up, bending forward) the hair went straight through. (An earlier AnimDynamics version had collision
spheres but flung the hair into a sheet now and then, so it was replaced, and the collision went with it.)

## What it does now

Cosmetic only, never sim state. The solver is plain C++ (`ColonySim/HairStrands.h`, so it builds and is tested in the
cloud); `FMakeHumanHairNode` in `MakeHumanAnimInstance` feeds it and turns its answer back into bone rotations.

- **Strands.** Each hair chain is a strand of points (its joints and a tip). The root is pinned to the head. Every
  other point falls under gravity (980 cm/s²), keeps its length exactly, and a spring pulls it back towards the hair
  style's own shape: 400/s² at the root (it sags about 2.5 cm) down to 25/s² at the tip, so the ends hang loose and a
  bowed head lets the hair fall forward. Its swing relative to the head dies away (damping 7/s; a sprint start throws a
  waist-length strand's tip back about 25 cm, settling in about a second), so it lags behind starts, stops and turns.
  Each point is moved after the one above it (follow the leader) with the move taken back off the point above's speed,
  so the chain never gains energy. A segment never turns more than 80° from the style's shape. Steps of at most
  1/120 s, three constraint passes each.
- **The body.** Capsules round the skull, the neck, the chest and upper back (across the body at the top spine bone),
  a yoke towards the base of the neck, the middle of the back, the small of the back (lowest spine bone), the front of
  the chest (a bust bar ahead of the spine, sized from the chest shape: hair falling forward over the shoulders lies on
  it when she leans back), the hips (across the pelvis), both shoulders (collarbone to arm) and both upper arms.
  Each rides on its bone, so it moves exactly as the body is drawn. Every hair segment is pushed out of them by turning
  it about its upper end, just to the surface. **Hair that touches the body lands and stays**: the push out is never kept
  as speed away from the body (no bounce), sliding slower than 4 cm/s stops dead (grip) and faster sliding dies away at
  20/s (friction), so hair lying on the back or shoulders comes to rest and stays still. Between frames the body
  and the animated hair are blended step by step, so a quick turn does not jump through.
- **Fitted to each body.** The shapes are sized from the skeleton (its height and shoulder width), then fitted to the
  hair as it was styled in the reference pose, where it lies on the body: a shape is shrunk if the resting hair would
  be inside it, and the ones hair rests on (neck, chest and back, shoulders) are grown to touch it if it lies a little
  off them. So hair at rest stays exactly where the artist (`add_hair_bones`) put it, and any body shape works.
- **One sheet.** Neighbouring strands round the head (never across the face) are kept between 0.55 and 1.35 times
  their styled distance apart, so the sheet of hair does not tear open or bunch up when one strand is pushed.
- **Ponytails** use the same strands (they were an AnimDynamics chain with no collision).

## Why it pulsed (fixed 2026-11-20)

sneed (2026-11-20): "it just seems to me like the hair touches the body and freaks out to pulse off it ... why can't
it just rest normally?" Two mistakes in the first version (#376): the push out of the body was kept as speed (about 70%
of the speed it came in with, so hair was thrown off the body, fell back, was thrown again, for ever, even standing
still), and the follow-the-leader correction passed every push of a point back up to the point above as a kick into
the body. The push could also overshoot the surface by over three times the depth. Measured on long hair styled lying
on a still body: the old solver never settled (points still moving at 260 cm/s after ten seconds); now nothing moves at
all once it settles, and an idle's lean moves the hair only as fast as the body (tests "comes to rest and stays still",
"lands and stays").

## Strand hair (step 1, 2026-11-20)

sneed (2026-11-20) chose real strand hair over the wig meshes ("try a makehuman with strandgroom ... can you make it look
good / real?"). A groom is tens of thousands of hair curves rooted in the scalp, drawn as strands with hair shading and
swung by Unreal's groom physics. The wigs stay as they are (the default) until strands are proven.

- **Step 1 (this PR):** `StrandHairAttach` (`StrandHair.h`) puts a groom made for the MetaHuman head (the PawnFaces copies,
  `GA_Hair_*`) on any body with a `head` bone: the groom's curves are moved from the MetaHuman face mesh's component space
  onto this body's head (head bone onto head bone, scaled by the two necks' neck_01-to-head lengths, within 15%) and ride
  on the head bone; groom physics collides with the body through the mannequin physics asset (same bone names). Creator
  switch `-CreatorGroom=GA_Hair_Long` shows it on the MakeHuman bodies instead of the hair meshes; tuning cvars
  `Pawns.StrandHairScale`, `Pawns.StrandHairOffsetX/Y/Z`, `Pawns.StrandHairYaw`; the log line `STRANDHAIR` gives the fit.
- **Next:** our own grooms, the pawn's hair colour and strands only near the camera: step 2 below.
- **One-time per style:** each groom is made and imported once; fitting to each head is automatic. Cost measured on the
  PC (2026-11-20): one MetaHuman close-up with groom physics about 9-13 ms GPU, about the same as the creator scene with
  four card-hair bodies.

## Growing our own grooms (step 2, 2026-11-20)

**Only changed styles grow again (2026-12-22).** The art step runs `tools/makehuman/grow_hair_cached.py` per base: each
style (with its Hat and Under versions) has a key in `game/Saved/Grooms/<Base>/grow_keys.json` of exactly what it was
grown from (the body's rest shape as `grow_hair.py` reads it, `grow_hair.py` and `mh_hair_import.py`, the style's
settings, the hat, the still list, the seed, a MetaHuman groom's files; `hair_keys.py`). Only styles whose key changed
or whose files are missing grow (`grow_hair.py --skip` keeps the rest); `grooms.json` is always written again (head
sliders, collision shapes), so a change to the body's sliders alone regrows nothing. Unlisted styles are removed.
A folder with no keys yet keeps its grooms only when the last hair-grow there had today's inputs and the body FBX and
MetaHuman files are older than `grooms.json`; otherwise everything grows once.

`tools/makehuman/grow_hair.py` (headless Blender, the styles in `tools/makehuman/hair_styles.json`) grows strand hair
on a creator base's own body, so it fits that scalp exactly and can be grown again whenever the base changes:

```
blender.exe -b -noaudio --python tools/makehuman/grow_hair.py -- game/Saved/MakeHuman/CreatorFemale/CreatorFemale.fbx game/Saved/Grooms/CreatorFemale --preview
```

- **Roots** are scattered evenly over the scalp, inside a hairline round the skull (a sphere fitted to the crown): high
  at the forehead, lower at the temples, above and behind the ears, lowest at the nape.
- **Combed with gravity.** Each strand leaves the skin along the style's flow (away from a middle or side parting, straight
  back, or towards a ponytail's band) lying along the scalp; with each step it turns further towards the ground. Every
  point is pushed out of the body mesh to the strand's own small distance off the skin, so the hair has layers and
  volume and lies on the head, shoulders and back without passing through. Long hair falls behind the shoulders (some
  locks from in front of the ears fall in front) and may not spread outwards below the neck, so it never runs down the
  arms. A ponytail's strands are combed to the band at the back of the head, then hang from it, spreading a little and
  narrowing to the ends.
- **Then** strands are pulled into clumps towards their tips, waved (a whole clump together), given a little frizz, cut
  to length (`to`: waist, mid back, shoulder, chin, ear, with a soft U at the back) and checked against the body again.
- **Styles:** LongStraight (waist, middle parting), LongWavy (mid back, side parting), Ponytail, Bob, Short, Buzz,
  and (2026-11-21, below) Braid, Afro and Messy; 30,000 to 60,000 strands each. Each is written as `<Style>.abc` (centimetres, relative to the head bone, the body's
  axes) with `grooms.json`; `--preview` renders the head from three sides and the whole length from behind with Cycles.
  Blender also runs as a Python module in the cloud (`pip install bpy`), so styles can be tuned there with test renders
  on MakeHuman's base mesh (`--joints` with its head and neck joints).
- **Import:** needs the engine plugin AlembicHairImporter (on in `Rim3D.uproject`; off by default, and without it the groom importer reads no Alembic at all). The `HairGrooms` commandlet (`Rim3DEditor/HairGroomsCommandlet.*`) imports every style of every base in
  `assets/hair_grooms.json` as `/Game/Rim3D/Generated/Grooms/GA_<base>_<Style>`: Unreal's default Alembic conversion
  (gives the body's own axes), guides made from the strands for the physics (one in 40), the physics on, the MetaHuman
  hair material, and a second LOD with a third of the strands for further off.
- **Hair colour:** the pawn's hair colour drives the groom through the MetaHuman hair material's melanin and redness
  (`StrandHairSetColour`, the same mapping as the MetaHuman route's grooms).

## Fit to each head (2026-11-21)

sneed (2026-11-21), on the MetaHuman groom test: "way too big ... the hairline's too high ... looks like it was made to
fit a head 35% bigger". That groom was sized by the two skeletons' neck-to-head lengths, and our bodies have longer necks
but smaller heads than the MetaHumans, so it was blown up 15% instead of shrunk. Now:

- **MetaHuman grooms** (`-CreatorGroom`) are worn at a set 0.85 of their size (`Pawns.StrandHairMetaHumanFit`).
- **Our grown grooms** fit the base's own head exactly (grown on it). Height scales the whole body and the hair with it.
  The creator's sliders are morphs, which move no bones, so `grow_hair.py` measures each one: it fits the skull sphere
  again with that morph on and writes how much the skull grows and where its centre moves (`grooms.json`
  `head_morphs`, Unreal axes, cm). The game adds these up by each person's morph weights and grows or shrinks the hair
  about the skull centre to match, so a wider, longer or smaller head gets matching hair. The log line `STRANDHAIR`
  shows the head-slider scale and move.
- The grown styles' hairline is a little lower (forehead 22 degrees above the skull centre, was 27).

## Braid, afro and messy (2026-11-21)

The last three creator styles that still wore their wig meshes up close are grown too (`hair_styles.json`, new steps in
`grow_hair.py`), so every creator style now has strands:

- **Braid:** combed back flat to a band low at the nape (found on the head's own back surface), each strand to the part
  of the band on its own side of the head, then plaited: three round bundles weaving over the middle in turn (x =
  sin a, y = sin 2a / 2, a third of a turn apart; `braid` width 4.2 cm narrowing to 2.4 cm, a full turn every 11 cm)
  down the back to the waist, its middle line kept off the shoulder blades, tied 7 cm from the end with a small loose
  tuft below. Strands still wandering after 40 cm join the plait, so none hangs loose beside it. 30,000 strands on 200
  points (0.6 cm apart, so the weave stays round). Physics on, like the ponytail.
- **Afro:** each strand grows straight out from the head (sagging a little) until it reaches a rounded shell 6.8 cm out
  from the skull, so the outline is round; then wound into its own tight coil (2.8 mm across, about 1.1 cm a turn, each
  strand its own phase and pitch) and loosely clumped. 45,000 strands, 1.8 mm segments. No physics (`hair_grooms.json`
  "still": it holds its own shape, and Unreal's groom physics would let the coils sag). Under a hat the strands above
  the brim are combed down along the scalp, with no coils, and puff out below it behind the ears; in front of the
  ears they end at the brim, so nothing puffs over the cheeks.
- **Messy:** a 9 cm cut (sides shorter, lengths vary 15%) whose flow is a smooth random field over the head about 8 cm
  across (`messy`, `messy_size`), so each patch of hair goes its own way in locks rather than fuzz; it lies only partly
  flat on the scalp (`hug` 0.8) and leaves the skin at a steeper angle (`rise`), strongly clumped, with a little frizz.
  Physics on, like Short.

Cloud previews (MakeHuman's base mesh, `--preview`): `/mnt/project-files/hair-grown/braid_afro_messy.png` and
`..._hat.png`.

## Hats and helmets (2026-11-21)

Every grown style (but Buzz) is also grown as `<Style>Hat`: everything above the hat's brim (`hair_styles.json` "hat",
1.2 cm below the skull centre's height) is pressed within 4 mm of the scalp, and below the brim it hangs as usual, so a
hat or helmet sits over the hair with no strands through it while the hair below shows and swings. `Want(...,
bUnderHat)` picks it; headgear that covers all the hair still hides it all (`apparel.hidesHair`). The groom physics keeps
colliding with the body (below); when MakeHuman bodies wear hats (clothes thread), the hat also gets a collision sphere
so swinging hair below the brim cannot pass into it. Creator test: `-CreatorHairHat` (pressed hair, no hat drawn).

## What the strands collide with (2026-11-21)

First PC pictures of the grown hair: with Unreal's groom physics off it hung exactly as grown, with it on every style
puffed out into a ball (long hair spread from the crown to the waist, Short and Crop stood straight up, the hat
versions lifted). The cause: the strands collided with the body's own physics asset, whose shapes wrap each bone's
vertices and stand centimetres proud of the scalp and back, and our hair is grown lying within millimetres of the
skin, so it started inside them and was pushed out (the body was also added as a collision component, which brings in
the same shapes, so the mannequin asset had the same trouble).

Now `grow_hair.py` fits collision spheres inside the skin (`grooms.json` "collision", about 40): 12 filling the cranium,
the neck, and every 5.5 cm from the top of the shoulders to the waist one in the middle of the body and two towards
each side (two more at the shoulders), each at the middle of the body's depth with the largest radius that stays 4 mm
inside the surface. The game builds a physics asset from them once per body mesh (head spheres on `head`, the neck on
`neck_01`, the rest on the nearest spine bone) and the groom collides with that alone. Hair at rest never touches them;
hair swinging into the body is pushed back out at the skin. Buzz has no physics at all (`hair_grooms.json` "still").
`Pawns.StrandHairCollision` 1 fitted (default), 0 nothing, 2 the body's own asset (to compare). (Since 2026-11-25 the
shapes reach just out of the skin and the head's follow the head sliders: "One barrier, for good" below.)

Short, Messy and Bob are still too (sneed 2026-11-25, character screen: "the hair seems to sink into the scalp
revealing a lot of it"): under Unreal's groom physics these short styles, grown standing a little off the scalp, sagged
under gravity down to the collision shapes 4 mm inside the skin, flattening onto and into the scalp. They now keep their
grown shape and move with the head. A groom that comes into view (or a new style on the same component) starts its
simulation from the grown shape (`ResetSimulation`), and a style change no longer shows the old style's wig again under
the new strands.

## Sitting on the scalp, for every style (sneed 2026-11-25)

After the short styles were made still, sneed: "you succeeded in fixing the sinking into the scalp but now it's above ...
this hair still sinks a bit and shows hairline at scalp ... consistent with any size / gender ... as i move the hair
does and it just seems like the collision point is still too low"; the bob had stopped moving. Four causes, each fixed
once for every style (the grower and the import, nothing per style):

- **Sagging under gravity.** Unreal's groom physics starts the strands at their grown shape and lets gravity pull them
  down until the bends give, so hair grown on the scalp settled onto and into it. Every simulated groom now has gravity
  preloading on (`SolverSettings.GravityPreloading` 1: the solver works out the pull that holds the rest shape up), so
  hair rests where it was grown and swings from there, and stiffer bends near the root (bend stiffness 0.05, scaled 1 at
  the root to 0.15 at the tips; Unreal's default is 0.01 everywhere), so the roots keep their lie as the head turns and
  stops (`HairGroomsCommandlet`). Short, Messy and Bob have their physics back; only Buzz and the afro stay still.
- **Collision too low on the head.** The head had 12 spheres at set places 4 mm inside the skin; between them hair could
  sink up to a centimetre. `grow_hair.head_collision` now picks 16 spheres greedily to follow the scalp, 1.5 mm inside
  it (on MakeHuman's base mesh: hair can sink 3.6 mm median, 8.5 mm at worst, gaps included), out of 94 shapes in all
  (Unreal reads fewer than 100; the body keeps its 78).
- **Floating layers.** Strands stood off the scalp at a style's lift plus volume, up to 2.6 cm for the bob, with most of
  them near the outside: a helmet with the scalp showing through its sparse inside. Now every style lies in a layer at
  most `MAX_LAYER` (8 mm) thick over `MIN_CLEARANCE` (1.2 mm), most strands near the scalp (`clearance = 1.2 mm + layer *
  u^1.6`).
- **Scalp between the strands.** Every style but Buzz and the afro gets an undercoat, `<Style>Under`: half as many
  strands again, 3.5 cm long, a little thicker, lying flat 0.7 to 1.9 mm off the scalp, combed the same way. The game
  wears it as a second groom riding on the style's (`StrandHairWearUndercoat`, same fit and colour, shown and hidden with
  it, never simulated), so wherever the hair parts or swings, hair shows under it, not skin. A future style gets all of
  this by being grown.

## Full detail near the camera (sneed 2026-11-25)

The grooms have two LODs (HairGroomsCommandlet): every strand, and from screen size 0.4 a third of them, a little thicker.
In the colony creator and over the shoulder in game a head is small enough on screen for the second, so the scalp showed
through there while the Debug creator, whose camera is closer, looked right. `UStrandHairSubsystem` now forces LOD 0 on
everyone within `Pawns.StrandHairFullDetail` metres (8) and leaves Unreal's pick beyond; the undercoat (`<Style>Under`)
always draws all of its strands. Every place that shows people (game, colony creator, Debug scenes) wears hair through
this subsystem, so a hair fix is made once, here, in `grow_hair.py` or in the commandlet.

## Near and far (step 2)

`UStrandHairSubsystem` decides who wears strands. Every MakeHuman person the creator's apply dresses (the creator, the gun
range's random people) asks for strands for their hair style (`assets/hair_grooms.json` "creator" maps the creator's
style names to grown ones; every creator style now has one). Four times a second the people within
`Pawns.StrandHairNear` metres of the camera (10) are sorted by distance and the nearest `Pawns.StrandHairMax` (6) wear
strands, their wig hidden; the rest wear the wig. People wearing strands keep them a metre further, so nobody flickers at
the edge. Strand hair is the default (`Pawns.StrandHair 1`) with the wig as the fallback: far off, past the count, for a
style with no grown groom, or with `Pawns.StrandHair 0` (wigs for everyone). The colony's pawns are still MetaHumans
(their own MetaHuman grooms); they get this when they move to MakeHuman bodies. A style whose groom has not been grown and imported keeps its wig.

## Animal fur and manes (plan)

The same script can grow on any mesh: what changes per animal is where hair grows and how long it is. Plan, in order:

1. **Manes and tails first** (horse, thrumbo, lion-like predators, muffalo's shag): a `region` per animal style picked by
   painting, as a vertex group in Blender, or by bone weights (neck and head bones for a mane, tail bones for a tail),
   grown with the same comb-and-gravity steps, combed along the bone chain instead of from a parting. A few thousand
   strands each, so they cost about a quarter of a human's long hair.
2. **Attached to the animal's skeleton**, not a head bone: Unreal grooms on animals need a groom binding to the skeletal
   mesh (made by the commandlet, as PawnFaces does for the MetaHuman faces), so the roots follow the skin as the animal
   moves. Animals play single clips with no animation graph; groom physics runs on its own, so that is no obstacle.
3. **Short body fur** (dogs, cats, wolves) as strands only on the nearest few animals and only for the furriest kinds;
   further off, and for the rest, the textured mesh as now. Full-body fur is 100,000+ short strands, so it is a
   per-animal choice, not a default.
4. Same near/far rule as people (`UStrandHairSubsystem` with its own count), and the animal's own colour drives the fur.

Waiting on: animal models with clean UVs and skin weights (the free animals vary; some manes are solid mesh that would
need hiding where the strands grow).

## Cost and distance

About 30 points against 10 capsules: a few tens of microseconds per pawn per frame, on the animation worker threads.

| Distance from the camera | Hair |
|---|---|
| up to 25 m (`Pawns.HairSimFar`) | full simulation |
| 25 to 50 m (`Pawns.HairCollideFar`) | as animated, but pushed out of the body (no swinging) |
| beyond 50 m | as animated |

## Console and checks

- Strand hair: `Pawns.StrandHair`, `Pawns.StrandHairNear`, `Pawns.StrandHairMax`, `Pawns.StrandHairCollision`,
  `Pawns.StrandHairMetaHumanFit`, `Pawns.StrandHairScale`; Unreal's `r.HairStrands.Simulation 0` turns groom physics off.

- `Pawns.HairPhysics 2` (default) full, `1` only pushed out of the body, `0` as animated (stiff).
- `Pawns.HairDebug 1` draws the capsules (green) and the strands (yellow).
- Cloud tests: `Tests/HairStrandsTests.cpp` (hangs, falls, swings and settles, pushed out of a body styled through it,
  a shoulder sweeping into it never passes through, rough motion at any frame rate stays steady, teleports, pausing,
  the sheet, the fitted shapes clear the resting hair with no pop at the start).
- On the PC: the creator's `-CreatorHairDemo` (`-CreatorFemale -CreatorHair=Long -CreatorHairDemo -CreatorRecord=36`):
  the woman seen from behind shadowboxes and swings a sword with physics on, with the hair as animated, then on with
  the capsules drawn; pictures `Saved/Smoke/creator/hair_NN_*.png`, and the notes say how deep the hair went into the
  body against how deep the animated hair alone would have gone.

## Not yet

- MetaHuman strand hair (grooms, `Pawns.MetaHumans 1`, not used by the game's pawns now) has no physics.
- Short styles and the afro have no bones and stay as styled (they don't reach the body).
- Hits, blasts and wind don't push the hair yet. Clothes are handled for strand hair (below); the wig node's capsules still ignore them.
- The bust bar is sized from the skeleton and the back hair, not from the mesh, so a very large or very flat chest is
  only roughly matched; reading the body mesh needs CPU copies of the meshes (not kept in packaged builds).
- Five chains carry the whole sheet of hair; the mesh between two chains is blended between them, so where two chains
  part round a shoulder the hair between can cut the corner. More chains need the MakeHuman hair rebuilt
  (`add_hair_bones` azimuths) and re-imported on the PC.
- Animals: the solver and the body shapes take any chain of points and any capsules, but none of the animal models has
  bones in its mane, fur or tail to swing yet (their manes are solid mesh) and animals play single clips with no
  animation graph; a model with mane or tail bones would get the same node.

## Body collision and the parting (sneed, 2026-11-22)

Long hair went through the chest, back and arms: the groom only collided with head, neck and a few torso spheres.
`grow_hair.py` now lays torso slices with spheres at the front and back (30% and 70% of depth, plus left and right of
centre at the front) and spheres along each upper arm (4) and forearm (3), each bound to its own bone in
`StrandHair.cpp`. The spheres stay 4 mm inside the skin, as before, so strands rest on the body instead of fighting it
(the wig's jitter came from shapes outside the skin). At most 90 spheres (Unreal reads about 100; the smallest torso
ones go first). A middle or side parting is now soft: each strand's side is picked from its distance to the line plus
noise (`parting_cross` 0.6, `parting_width` 1.4 cm), so strands cross over and the scalp line no longer shows.

## A shell with no gaps, grown out to the clothes (sneed, 2026-11-22)

After the parting and arm spheres, long strand hair still went into the back and through the shirt (gun range, aiming
the bolt-action rifle). Measured on the CreatorFemale body and its garments (cloud, `bpy`):

- **Gaps.** The spheres sat in a few columns, so between them a strand could sink 2 cm into the back (median), up to 5 cm,
  before anything stopped it; 1.4 cm on the chest and shoulders.
- **Clothes.** The garments sit 0.5 to 1 cm off the skin and the material pushes tops out 1.5 cm more (0.6 a layer), so
  hair grown 0.15 to 1.15 cm off the skin rests 1.5 to 3 cm inside the shirt, and the physics never saw the shirt.

**The shell.** `grow_hair.py` (`collision_shapes`) now picks the shapes instead of laying them in a grid: candidates are
spheres and capsules 1.5 to 5 cm under the skin (along its normal), each as big as stays 4 mm inside it; the one that
most cuts how deep hair could sink into the skin is taken, again and again, until 90 shapes in all (12 spheres in the
cranium, then about 40 capsules over the torso, 7 on the neck, 2 on each shoulder top, 13 on each arm). The depth is
measured at the skin's vertices from the waist to under the skull, the back and the shoulder tops counting double. Every
shape belongs to the skin of one bone (its vertices' largest skin weight: torso, neck, a clavicle, an upper arm, a
forearm), moves with that bone, and only counts for that skin. Left and right are mirror images. Hair can now sink 0.7 cm
into the back (median; 1.2 cm for 99 in 100 points, 1.8 worst), the chest, shoulders and arms the same, against 2 and 5
cm before; the 4 mm inside the skin is the floor, so resting hair still never starts inside a shape (no jitter). Eight more capsules fill the core (three columns down the middle of the torso's depth and one along the neck): the shell
alone was hollow, and in one PC walk the long hair, once past it, stayed sunk in the bare back; now 95% of the torso's
inside is held by a shape (89% without the core), so hair that gets in is pushed back out. Each
shape also keeps the skin's outward normal (`out` in `grooms.json`); capsules have `a_cm` and `b_cm`.

**Clothes.** `StrandHair.cpp` builds the physics asset per body mesh *and outfit*: for each shape (not the head's) and
each worn MakeHuman garment (`SK_MHG_*` following the body), if at least 3 of the garment's vertices lie within 6 cm of
the shape and within 50 degrees of its `out`, the shape grows to the garment's nearest vertex there (never past its
nearest vertex anywhere round the shape), plus the garment's puff, plus `Pawns.StrandHairClothGap` (0.3 cm: the drawn
strands follow the colliding guide strands give or take half a centimetre); the outermost covering garment wins, at
most 6 cm more. A short sleeve leaves the forearm's shapes alone. Measured with the blouse, tee, knit sweater and winter
coat: hair could sink 0.4 to 1 cm below the cloth's surface (median), against 2.5 to 4 cm with the shapes left inside the
skin. The outfit is checked four times a second, so clothes put on or off remake it (one log line per new asset:
`STRANDHAIR collision for ...: N shapes ..., K shapes grown out to the clothes by G cm`). The garment vertices come from
the mesh's CPU copy (kept in the editor build the game runs in; a mesh without one is logged and left out).

Console: `Pawns.StrandHairClothes 0` leaves the shapes inside the skin (to compare), `Pawns.StrandHairClothGap` (cm),
`Pawns.StrandHairDebug 1` draws the shapes on the posed body (green inside the skin, yellow grown to the clothes).

**PC check:** the creator's `-CreatorStrandDemo` (with `-CreatorFemale -CreatorHair=Long`, and `-CreatorDressed
-CreatorSelect=2` for a T-shirt under a jacket): close from behind and from the side, standing, aiming a rifle, swinging
a sword, shadowboxing, walking, then aiming with the shapes drawn; pictures `Saved/Smoke/creator/strand_NN_*.png`.
Needs the `hair-grow` art step again (new `grooms.json`; `update-and-play.bat` runs it). The grooms simulate with 10
sub-steps and 10 iterations (Unreal's default 5 and 5 let bare-skinned long hair pass the shell as the body turned on
the spot mid-walk; `HairGroomsCommandlet`). Right after a quick 180-degree turn on the spot the bare-skinned long hair dipped into the back or whipped round the
side for a moment (PC strandwalk frames), then lay back on the back. Simulating it in the chest's frame
(`Pawns.StrandHairTurnFollow`, Unreal's local simulation; it also overrode the groom's own settings, which silently
thinned the collision and softened the bends: see "One barrier, for good") was tried at 0.25: the swings went stiff and the hair stayed
sunk after turns, so it is off by default. Turning the body at half the speed (360 degrees a second, PR #450 round 1) made no difference, nor did holding the
hair at rest through every turn (round 2; held rigid, hair on a bowed head lies inside the chest). Seen from above
(round 3) the hair went into the torso, tips showing through the back. Two causes in the groom itself: Unreal's solver
keeps only its guide points out of the shapes, 8 points along a guide by default, so on waist-long hair the straight
pieces between points (10 cm) cut into the back; and with one guide per 40 strands, the strands drawn between two guides
lying round the back cut a chord into it. `HairGroomsCommandlet` now gives each guide 32 points (`StrandsSize`, about
2.5 cm apart) and one guide per 20 strands, each strand following only its nearest guide (`bUseUniqueGuide`: blended
between a guide over the shoulder and one down the back, a strand was drawn through the chest). Round 4 cost about 1.3
ms of GPU per strand-haired person (4 people: 20.4 to 25.6 ms). The 180-degree jumps in the creator's walk turned out to be frame hitches (a quarter to half a second): a pawn's
turn now advances by at most a twentieth of a second of turning per frame, so after a hitch it finishes the turn over the
next frames instead of landing it at once (`PawnActor`; log `PAWN facing snap` for any left). With the hair simulated through every turn and hitch (round 7) it blew into a frizzy cloud after hitches, and with
the simulation off (`r.HairStrands.Simulation 0`) the authored hair lies clear of the body the whole time. So **while a
body turns faster than 240 degrees a second, or a frame takes longer than 0.1 s**, its hair is held at that resting
shape on the head, turning with the body, and swings freely from there 0.08 s after (`Pawns.StrandHairTurnHold`,
`Pawns.StrandHairHitch`, `Pawns.StrandHairTurnHoldAfter`; the groom's simulation is reset each held frame; log
`STRANDHAIR turn hold N`). Still open: thin dark streaks on the chest and belly show even with the simulation off, so
they are shadow or rendering, not hair through the body. Dressed bodies are clear (the
shapes stand 3 cm further out). `-CreatorRecord=1` with the demo also saves every other frame of the walk
(`strandwalk_NNNN.png`). `-CreatorStrandWalkPitch=-70` holds the walk's view still, from one side and looking down
at that pitch, so a turn shows whether the hair goes round the body or through it.

**No more snapping (sneed 2026-12-04: "when i roll or jump the hair instantly snaps back to its default ... fix it once
and for all universally").** The hold above reset the groom to its rest shape every frame a body turned fast, a hand
swung near the head or a frame hitched, which rolls, jumps and attacks all did. It is gone: the simulation is reset only
after a real stall (`Pawns.StrandHairHitch`, now 0.5 s; counted in `GetHairResets`). Instead, while the chest turns faster
than `Pawns.StrandHairSpinEase` (240 degrees a second) the groom's `AngularVelocityScale` drops towards
`Pawns.StrandHairSpinFloor` (0.2 at twice that speed) and comes back over `Pawns.StrandHairSpinBack` (0.35 s), so a spin
moves the hair less instead of flinging it into a cloud, and it swings and settles by itself. The forearms and hands no
longer push the hair (`Pawns.StrandHairForearms` 0): a swing near the head shoved it. Long hair also casts no shadow on
the body any more: under virtual shadow maps that shadow is traced through the hair's voxels and showed as a grainy dark
patch down the chest to the groin (`r.HairStrands.Voxelization.DensityScale.Shadow=0`; self-shadow unchanged).

## One barrier, for good (sneed, 2026-11-25)

sneed: "why is it so hard to have a system that avoids hair clipping issues? even when i change brow height it seems to
clip. also the longer hair still clips shoulder blades ... when i stop and start the acceleration of long hair still
makes my hair clip my skull". Measured on CreatorFemale (cloud, `bpy`, the PC's own body and grooms.json), there were
three holes, each a different one from the ones fixed before:

- **The barrier was inside the body, with gaps.** The shapes stood 1.5 mm (head) and 4 mm (body) inside the skin, and
  between them hair could sink 3.8 mm into the scalp and 6.6 mm into the back (median; 6.9 mm and 1 cm for 1 point in
  10) before anything stopped it. Unreal also gave each guide a collision thickness tapering from 1 mm at the root to
  0.1 mm at the tip, so the lower half of long hair lay on the shapes themselves. Now `grow_hair.py` fits the shapes to
  reach **out** of the skin: the head's 26 spheres up to 1 mm (`HEAD_MARGIN`), the neck's the same, the body's up to
  6 mm (`BODY_MARGIN`). Hair can sink 0.9 mm into the scalp (2.4 mm for 1 in 10) and none into the back (median -1.2 mm,
  3.5 mm for 1 in 10). Every guide is 2 mm thick to the collision from root to tip (`StrandHairGuideRadiusCm`, set by
  `HairGroomsCommandlet`), and the game makes each physics shape 2 mm smaller, so shape plus thickness lands exactly on
  the fitted barrier. The hair is grown outside it (`clear_of_shapes`: every point of a simulated style 1 mm past the
  body's shapes), so resting hair never starts inside it: it can only meet it when it swings or the body moves.
- **Drawn strands under their guide.** Unreal moves only the guides (one strand in 20) and draws each strand at its rest
  offset from its nearest guide. Its own guides were any strands, so a strand lying under its guide (the hair layer is
  up to 8 mm deep) went that far into the skin whenever the guide was pressed onto the body. Now `grow_hair.py` writes
  the guides itself (`choose_guides`, curve attribute `groom_guide` 1, extra copies so every strand is still drawn): the
  hair is split into patches round random strands and each patch's guide is its innermost strand, so every drawn strand
  lies on or over its guide. The commandlet imports them (`GuideType=Imported` when `grooms.json` says the file has
  guides).
- **The sliders moved skin out from under the hair.** The hair followed the head sliders by the skull sphere's even
  growth. The head width slider widens the head 16% and leaves its height alone, so the sides came 7 mm out through the
  hair; the brow slider moves the forehead under the hairline 7 mm up. Now `grow_hair.py` (`head_axes`) fits each
  slider's scalp movement as a scale along each axis about the skull centre plus a move (head width: 0.2 mm left over),
  and keeps what that leaves at each scalp vertex (mm out along the skin's normal: brow 3.1 mm, the imp, orc and
  masculine faces 4 to 7 mm). The game adds the sliders up by each person's weights, leftovers point by point, and
  grows the hair about the skull centre until it clears the largest leftover less the 1 mm the hair lies off the scalp
  (`StrandHairHeadShapeOf`; log `STRANDHAIR head sliders on ...`), so skin is never left outside the hair, for any slider
  added later too. The head's collision spheres move and shrink with it (a physics asset per head shape to the mm).
- **Start and stop.** Walking and running reach full speed in about a tenth of a second (a jolt of 6 to 7 g at the
  start), which flung long hair through the barrier. The hair is now simulated in the upper chest's frame feeling 30% of
  the body's starts and stops (`Pawns.StrandHairInertia`, Unreal's local simulation `LinearVelocityScale`) and all of its
  turning. The 2026-11-22 trial of local simulation went through the component's `bOverrideSettings`, which also replaced
  the groom's bend stiffness and collision thickness with the component's defaults (soft, 0.01 mm): it swung stiffly and
  sank. Only `SimulationSetup` is set now (Unreal reads it either way). A severed head simulates in its own head's frame.

Still grooms (Buzz, the afro) and the undercoats are left where they were grown (they never move, so never meet the
shapes). Needs the `hair-grow` and `hair-grooms` art steps again (`update-and-play.bat` runs them).

## The scalp follows the hair (2026-11-28)

sneed (2026-11-28): "some races or elongated skull types have the scalp visible ... can you fix this with a system wide
fix?" The game moves the hair with a person's head sliders by one scale per axis about the skull centre and a move
(`head_axes`), and lifts it for what that leaves. MakeHuman's brow ridge target also pushes the back of the crown out
(at full it moves the scalp up to 6 cm), and with the ethnic base shapes a Melanesian preset left skin 10 mm out at the
back of the crown while the lift (capped at 12%) floated the hair 9 mm off everywhere else. No one transform follows
that, so the scalp now follows the hair instead:

- **`tools/makehuman/scalp_follow.py`** (plain numpy, run by `mh_creator.py` on the variant builds' vertex dumps before
  the base is built with them; one extra plain build `_base` gives the rest positions): each morph's change on the
  hair-covered scalp (inside grow_hair's hairline) is replaced by the scale per axis and move that fit it best, blended
  back to the morph's own change from 5 to 17 degrees under the hairline (forehead, temples, nape) and kept off the ears.
  Ear morphs (pointed, large, sticking out, the cat head) and the live face units are left as they are. Every mesh gets
  the same rule by where its vertices are (wig cards and hats sit on the scalp too). The scalp then changes exactly as
  the game moves the hair, for any mix (the fits add up), so `scalp_left_mm` comes out near zero and the lift with it.
  The face below the hairline is untouched; a bald head keeps each slider's overall change but not the brow ridge's
  bulge at the back.
- Measured in the cloud on the PC's CreatorFemale and CreatorMale (surface to surface: each morphed scalp vertex against
  the moved hair surface), 13 mixes (Melanesian, West African, East Asian, brow ridge and forehead at full, orc, imp,
  masculine...): skin out at most 1.1 mm (1.6 mm on the man at full brow ridge; the hair lies 1.2 mm off the scalp), hair
  float median about 1 mm (lower brows 3 to 6 mm). Before: up to 20 mm out, 9 mm float.
- **The body's collision follows the body sliders.** Morphs move no bones, so the shapes the hair rests on stayed on the
  base's skin while broad shoulders, a heavy, masculine or orc build and the ethnic shapes moved that skin 1.5 to 7 cm
  out past them (measured): resting long hair sank into the shoulders and back. `grow_hair.py` `collision_morphs` writes
  per slider and shape the average move of the skin the shape guards (within 12 mm of it) and how much it must grow
  (85th percentile); the game adds them up by morph weight (`StrandHairBodyMovesOf`) and moves and grows the shapes, and
  refits when they change. Cloud check: that skin's 95th percentile went from 13 to 68 mm outside to under 1 mm.
- **Hair colour:** the MetaHuman material's melanin came from 1 - 1.6 sqrt(luminance), which gave every blond none at
  all: platinum white. `StrandHairMelanin` maps the creator's palette by luminance (black 1, brown 0.64, light brown
  0.43, blond 0.2, platinum 0.08, the Drow's white 0).
- **Eyelashes:** their material was never tinted, so every lash was the texture's own pale colour. Now near black with
  18% of the hair colour; the Drow's take the hair colour.

## MetaHuman styles and 50 in the creator (sneed, 2026-11-30)

sneed: "we have 7 we need a total of 50 ... gendered ... does meta human have ethnicity type hair styles?" It does: the
MetaHuman Creator plugin ships 38 strand grooms (`/MetaHumanCharacter/Optional/Grooms/GroomAssets/Hair/<Name>/<Name>`, one folder per groom in UE 5.8), among them
360 waves, afro fade, coil, coil buzz cut, cornrows, curly fade, twisted braids and long afro curls.

- **Export** (art step `metahuman-hair-export`, `ScanSkin -Hair`): reads `assets/metahuman_hair.json`, writes the groom
  head (`mesh_head.json`) and each groom's strands from its hair description (`<Groom>.strands`: `RHS1`, curve count,
  point count, points per curve, xyz in cm) to `game/Saved/MetaHumanHair`.
- **Onto our heads** (`tools/makehuman/mh_hair_import.py`, called by `grow_hair.py --metahuman`): the MetaHuman head is
  turned to face the same way, then a per-axis scale and move are fitted to the cranium (skull spheres, then six rounds
  of closest points). Each strand follows; its root is shifted onto our scalp and every point pushed 1.2 mm clear of the
  skin. Thinned to the style's budget (60000; drawn width grows to keep it as full, at most 1.6x) and resampled every
  4 mm. From there it is written like a grown style: collision barrier, guides, a pressed-flat hat version, slider fit.
  A groom whose `.strands` is missing is skipped, and the creator hides styles with no groom.
- **Creator table** (`SmokeTestCreator.cpp` `CreatorHairStyles`): 50 entries, each women's, men's or both; random
  colonists pick only from their own and the shared ones. Indices 0-8 stay as before so saved characters keep theirs.
- **Grown additions**: `NaturalCurls` (sneed liked the curly look of the braid's loose moment), `ShoulderWavy`, and the
  existing `LongWavy` now in the menu.
- **Short sank into the skull**: four forehead collision shapes (30 head shapes), and a narrower, crossing parting so
  the scalp no longer shows through.
- **Braids exploded into loose hair then re-bundled**: the soft-tip bend constraint let guides relax out of the plait's
  zigzag. `assets/hair_grooms.json` `"bend"` gives braids a stiff root-to-tip bend (0.5 to 1.0) in `HairGrooms`.

## Lying on clothes without puffing (sneed 2026-11-30)

"This hair puffs up over the shoulders and goes normal when I run": standing in a jumper, long strand hair stood off the
shoulders. The collision shapes under worn clothes grew their radius all round to reach the cloth (up to 6 cm), so a
shoulder capsule under a thick top grew upwards and sideways too, and hair resting on it was held out; running leaned the
body forward and the hair fell behind, off them. Now a shape under clothes moves half its growth along its outward normal
and grows by the other half (`StrandHair.cpp`, the shape loop): its outer side still reaches just past the cloth, its
sides and top swell half as much, and the growth is capped at 4 cm (`StrandHairClothRadius` MaxGrowCm).

## Fringes above the eyes, undercoats for the imported styles (sneed 2026-12-03)

"This hair's not quite right, it goes into the forehead and eyes" (Bob with bangs, Long with bangs) and "top sees the
scalp, is it the hair type or not enough density or is it sunk in the skull?" (Long clumped).

- **Fringes** (`mh_hair_import.trim_fringe`): the MetaHuman grooms' bangs stop at the MetaHuman's brows, but the head fit
  only lines up the cranium, and on our faces the eyes sit higher under it, so the bangs hung over the eyes. `grow_hair.py`
  now reads the eyes from the creator FBX (their own mesh) and any imported strand that comes down in front of the face
  (between the outer eye corners, above the chin) is cut where it first goes below the brow line (8 mm over the top of
  the eyeball). Hair over the forehead (`lift_front`) stands 3.5 mm off the skin instead of 1.2 mm, so the physics
  settling it onto the forehead's collision no longer sinks it into the forehead at rest. Per style `"trim_fringe": false`
  or `"front_clearance"` in `assets/metahuman_hair.json` changes it.
- **Scalp through clumps**: not sunk (every point is pushed 1.2 mm out of the skin) and not the density as such: the
  imported styles had no undercoat, which every grown style has. A clumped groom parts into locks with bare scalp between.
  Every imported style that moves (not the still short cuts, whose scalp shows on purpose) now gets `<Style>Under` from its
  own strands (`mh_hair_import.undercoat`): half of them, their first 3.5 cm pressed 0.7 to 1.8 mm off the scalp, a little
  thicker, still. The game already wears any `<Style>Under` it finds.

## Natural colour, dyes, pigtails (sneed 2026-12-08)

"add natural hair color and accepts dyes (is this a colour setting or new hairs needed?)": a colour setting. The
MetaHuman hair material every groom wears has its own ombre, highlights and dye; the creator sets them
(`FStrandHairTint`, look keys `hairOmbre`, `hairStreaks`, `dye` + `dyeR/G/B`): **Sun-lightened ends** (ombre towards the
tips, 35% of the hair's melanin there, a touch redder), **Lighter streaks** (highlights at 30% melanin) and **Dye** (eight
colours and a wheel; the far wig takes 60% of the dye). Eight more natural shades in the hair colour swatches (dirty
blond, honey, sun-kissed, strawberry blond, ash brown, chestnut, auburn, white).

**Pigtails** (women): `Twintails` in `hair_styles.json`, a ponytail gather split in two (`gather.twin`: each strand
combed to the band on its own side of the head, 0.9 skull radii out and 0.5 back, behind the ears; since 2026-12-09 each tail is swept back from its tie and hangs
behind the shoulders 2.5 cm off the back, drawn in toward the spine: `twin_tail_path`, `back_profile`; it lay on the chest
before); the far wig is the
ponytail's. Strands that miss their own band join the tail once near it or after 25 cm (before, they steered off
sideways like wings). It grows in 4 to 5 minutes alone. `grow_hair.py --styles` now keeps the other styles in grooms.json. The bangs and face locks it had for one day are gone (sneed 2026-12-10: "theres no hair on the face.. what is this? it
clips too"): every strand is combed back into the tails (a `fringe_part` brings them back). Every style, the men's
MetaHuman cuts on women and the women's on men, is offered in the creator ("just add all the metahuman hairs";
`CreatorPeople::HasHairStyle`; all grooms are grown on both bases); random people still get their own sex's.

The material's ends and streaks only show with its `Ombre` and `Highlights` switches at 1 (both 0 by default, so the first
version did nothing). A dye multiplies the hair's own colour, so dark hair is bleached first (melanin at most 0.08, no
redness) and the dye then shows as itself, like real dyed hair.

## Fringes over the eyes (sneed 2026-12-09)

Some MetaHuman styles still came into the forehead and face after the brow-line cut (#534). `mh_hair_import.trim_fringe`
now picks a mode per style (`fringe_mode`): a style's own `"fringe"` in `assets/metahuman_hair.json` wins ("remove" for
Long with bangs and Bob with bangs, "trim" for the pixie); otherwise a style with more than 1.5% of its strands coming
down in front of the eyes is a bangs style and those strands are cut back to a 1.5 cm stub at their roots (the undercoat
keeps the scalp covered), and one with fewer is only cut at the brows as before. The grow log prints each style's share.


## Face frame group (2026-12-21, PR 652)

Strands rooted round the face (root within 9.5 cm of the eye line sideways, in front of the eyes,
long enough to reach the eyes) are grown as their own groom group (`groom_group_id` 0,
`check_hair.face_frame`). The HairGrooms commandlet turns simulation OFF for that group: those
strands keep the face-clear shape check_hair combed them into and move with the head, so no
style can curtain the face. (Stiff roots, bend 0.6, were tried first: layered, low ponytail and
messy hair still fell over the face on the PC.) The rest of the style simulates as before, and
StrandHairSettle (damping floors, airflow, wind) looks only at the simulated groups.
Wind reaching hair is capped at 100 cm/s (`Pawns.StrandHairWindCap`): a stirring breeze, never a gale
that throws hair over the face. The `hair` smoke checks face cover as the median over frames where the head
is within 25 degrees of upright and turning under 90 degrees a second (rolls, ragdolls and snap turns don't count), limit 5%.

`assets/hair_physics.json` holds physics-only settings read by the HairGrooms commandlet alone (art step
hair-grooms), so changing them re-imports the grooms in minutes and never regrows the hair. Its `bend`
entries win over `hair_grooms.json`. The low ponytail is a rope like the braid ([0.5, 1.0]): tied at the
nape, its loose back hair must not swing round the head onto the face.

## Live PC findings (2026-12-23, PR 652)

- With physics off every style is clear of the face: all face cover comes from the simulation.
- Low ponytail: simulated, its crown strands creep forward over the face standing still (16-52 %); wind, head-travel
  air and stiffness are not the cause (stiffer was worse). It is listed `still` in `assets/hair_physics.json` (physics
  off, no regrow) until its own job finds why. Gravity is already turned into the head's frame by Unreal's solver graph:
  turning it in code as well blew hair sideways off the head.
- Layered bowing: 1-11 % run to run with the same settings, all just after standing up (hair falling back). The
  `hair` smoke counts face cover only once the head has been upright for 1 s. `travelAir` in hair_physics.json can
  scale a style's head-travel airflow (none listed).
- Groom streaming reads (HairStrandsDatas.cpp FHairStreamingRequest) capture the asset's bulk data and nothing cancels
  them when a groom is swapped or freed: the game keeps every groom it loads or swaps off for 60 s
  (`Pawns.StrandHairHoldSeconds`, `StrandHairHold`).

## Lifelike long hair (trial, sneed 2026-12-24)

One extra long style, `LongLifelike`, aimed at the strand detail of current big-budget games. **A trial: nothing in the game uses
it, no existing style changed, and it has only been seen in Blender.** Grown by `tools/makehuman/grow_lifelike.py` from
`lifelike_styles.json` by the rules in `hair_lifelike.py`. It is apart from `grow_hair.py` and `hair_styles.json` on purpose: a
change to `grow_hair.py` or `check_hair.py` makes every style on both bodies grow again (about an hour on the PC).

**What it does that the other styles do not**

- The locks are combed over the skull with the depth of hair that is really under them, and then left to hang until they
  rest on neck, shoulders and back. Some fall in front of the shoulder, more on one side than on the other.
- Strands blend between the locks round their root: one smooth sheet at the crown, big locks (about 250) further down, points
  at the ends because strands in a lock differ in length.
- A crooked parting that some strands cross, strays, flyaways, 5,200 fine short hairs along the hairline.
- **The waves are in the drawn strands, not in the guides.** The guides hang straight, so the physics never has to hold a wave up;
  waved guides either straightened out or crimped when they moved. Each strand keeps its place relative to its guide.
- Locks that would hang over the face are left out of the blend (27 of 1,900).

**The film's movement is a stand-in.** It was worked out by a small solver outside Unreal (gravity, length, touching the moving
skin and top, neighbours that keep together). Unreal's own hair physics moves the same guides in the game and will not match it
exactly. Measured on all 192 frames against the real triangles, 24,000 points a frame: under 0.05 percent of the points inside
the body in seven frames of eight, 0.17 percent at worst, in the deep bow where hair is pinched between arm and ribs.

**Detail by distance (a plan, costs are ESTIMATES until measured in Unreal).** The basis is one MetaHuman groom with physics
in close-up, measured at 9 to 13 ms (2026-11-20).

| Distance | Strands | Points | Width | Estimated GPU time, one person |
|---|---|---|---|---|
| Close-up, under 2 m | 76,000 | 3.0 million | x1 | 12 to 16 ms |
| 2 to 5 m | 26,600 (35 %) | 0.5 million | x1.7 | 3 to 5 ms |
| 5 to 10 m | 9,100 (12 %) | 0.12 million | x2.9 | 1 to 2 ms |
| Beyond 10 m | the wig there is now | | | next to nothing |

The current LongStraight with its undercoat has 2.4 million points. The full version is for one or two people at a time.

**To put it in the game** (after sneed says yes): grow it on both bodies after `hair-grow` in an art step of its own (hair-grow
removes files of styles it does not know, so the step writes to its own folder), import with the three levels above, add it
to `hair_grooms.json` and the creator's hair list, then measure milliseconds, face cover and flicker on the PC. Not done yet: a
version under a hat, the men's body, and a scalp tint under the parting.
