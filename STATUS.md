# Status

Updated 2026-12-14.

Fluid combat motion by Codex Astra 6.3 high (sneed, 2026-12-14; data, sim, Blender, Unreal; tools
`tools/astra_combat`, `souls-combat.md`, `weapon-hold.md`, `shooter-feel.md`, `body-motion.md`, `smoke-tests.md`): three
Astra jobs reviewed every melee attack, every weapon hold and every gun's spray, and every hit reaction. **Melee**: 49 of
67 attack windows revised; all eight hand-keyed attacks replaced by 18 cuts of real mocap (art step `melee-clips`
remade them); light strings meet on the same frame, extra ground travel is walked by the legs, no glide. **Holds**: hands
stay on their grips (worst miss 19.6 -> 1.5 cm), no weapon through the body, smooth raise/lower and draw paths;
automatic fire settles after the first kicks (LMG 25 m spread 4.6 -> 0.8 m), minigun level; the pump shotgun stays a
single RimWorld blast. **Hits**: light hits are an upper-body flinch that never stops a swing; poise breaks take one real
stagger step (no second shove); pushes, shoves and work approaches are walked, not slid. New smoke checks: foot slide
meters in duel/hurt/fights/motion/melee/handson, attacker never frozen by a reaction, gun range `spray`. Built on #632
(settle layer, jab) and #612 (arms clear of the body). PC compile and smokes pending.
God mode for testing (sneed, 2026-12-14; sim, Unreal; `god-mode.md`): **F10 > God mode** (also in Developer options)
unlocks every tech (your own research comes back when it goes off), puts one of every weapon that fits into the main
pawn's bag (taken away again when it goes off), makes every plan **build itself in 5 seconds** with no builders or
materials, and adds a **Make instantly** button to every bill. Developer options also lists every vehicle to park beside you.

Walls up to three storeys and item icons (sneed, 2026-12-13; sim, Unreal, icons; `construction.md` "Tall walls",
`ui-layout.md` "Item icons"): with a wall in hand, **keys 1, 2, 3 set how many storeys it goes up** (3 m each). Storeys
are built **from the bottom up**; a builder climbs onto the finished wall beside the next storey (or under it) and builds
from its top, so a 3-high room is always finishable. **Every item now has an icon**: ChatGPT painted icons for all
non-weapon items, and **weapons show a picture of their real model** (gun body and parts, seen from the side).

Eight detailed decor props, batch 24 (sneed, 2026-12-13; data, art steps; `neon-assets.md` "Batch 24"): Neon high models
of a **potted palm**, a **monstera** on a moss pole, a **long planter** of mixed tropical plants, a **floor vase** of dried
pampas, a **computer desk** with two glowing screens, a **server rack** with status lights, a cluttered **coffee table**
and a **side table with a valve radio**, all under Furniture. Not yet measured for solid shapes (`building.solid` false).

Smaller bottom bar (sneed, 2026-12-13; Unreal): the bar's buttons and text are 15% smaller, the bar shrinks further by
itself when its buttons still don't fit the screen's width, and the buttons sit flush on the screen's bottom edge.

Three Neon models, batch 23 (sneed, 2026-12-12; data, art steps; `neon-assets.md` "Batch 23"): **machine cores** have
their own model (an armoured capsule with a glowing cell and torn cables, sized by the machine), **the autodoor** has
its own machine-made sliding leaf, and **the cooler** is a real in-wall unit whose fans spin while it runs.

Clothes stay outside the body at bent joints (sneed, 2026-12-12; Unreal, art step `garments-fit`; `clothes-draw.md`
"Bend shapes"): every MakeHuman garment gets **26 bend shapes** made in Blender (arm down, out, up, forward, across, back;
thigh forward 45/90/120, out, back; elbow and knee bent, each side) that push the cloth back out where plain skinning sank
it into the skin, and every pawn on screen blends them from its own joints each frame (`ColonySim/GarmentBends.h`). Works
for every body type and garment; `Garments.Bends 0` turns it off to compare. PC compile and art steps passed; before/after pictures pending.

Mechs re-rigged by Codex Astra 6.3 (sneed, 2026-12-12; tools `tools/codex_assets/rerig`, `codex-models.md` style briefs):
the **juggernaut, sentinel and bastion** keep their look, bones and clip timing but get a real mechanical rig: **pistons
that slide** (barrel and rod on their own bones, 14 to 30 pairs per machine), clean rigid parts, **closed sockets** where
damaged parts fall off (plus a few more parts that can be knocked off), and **wreck pieces** that break at sensible
joints. Astra worked from a brief per machine (made from `assets/animal_art.json`, so the game's wiring stays valid); it
only ever runs as `gpt-6.3-astra` at medium effort and stops any run that starts on another model. They go into the game
once the PC `mechs` smoke (now also checking the juggernaut's blows) passes in a test clone; the other 10 machines wait
for sneed's go.

Interior features and skyhull parts, batch 22 (sneed, 2026-12-11; sim, data, Unreal, art steps; `codex-models.md`
"Batch 22"): **rugs** (woven, round, hall runner, grand) you walk on; **wall-mounted things** that need a wall behind them:
wall lamp, wall torch, three **paintings** (art), curtains, wall clock, mirror; **ceiling lights** that need a roof or ceiling
(chandelier, ceiling lamp); a **couch**, ottoman and grandfather clock. Paintings, couch, lamps, clocks and mirror are free
photoreal Poly Haven models; the rugs, torch and curtains are Codex. For the late-game **skyhull** and orbital platform:
pilot console, small and large chemfuel tanks, small thruster, vac barrier, oxygen pump, lift field extender, signal jammer,
lift anchor, orbital scanner (Codex) and the moving **lift engine** and **large thruster** (Neon), with lift panels, lift core
and voidstone, four research projects; they are built and stand there, flying is not simulated yet.

Creator: MetaHuman faces on, still skull, tank back, pubic line, pigtails, all hairs (sneed, 2026-12-10; Unreal, art
steps `creator-bodies`, `garments-fit`, `hair-grow`; `faces-mocap.md`, `clothes-draw.md`, `makehuman.md`,
`hair-physics.md`): **MetaHuman face shapes are on for every new person** (the tick box still goes back to the old
ones). **Surprised no longer lifts the skull out through the hair**: no face expression moves the hair-covered scalp
(old or MetaHuman shapes). **13 more MetaHuman faces** in the viewer (furious, terrified, joyful, grieving, astonished,
laughing, smiling, smirking, kiss, scowling, disgusted, sceptical, wincing). **The tank top's back no longer shows
holes through the body**: the skin hidden under clothes now always stops 3 cm short of any cloth edge (5 cm at the
shoulders), on every garment and body. **The pubic patch's top is a clean line** (no strays above it). **Pigtails have
no bangs or locks on the face**, and **every MetaHuman hair is offered to women and men**.

Minigun aim and grip, mech cores, shields, mace heavy (sneed, 2026-12-10; sim, data, Unreal; `souls-combat.md`,
`monsters.md` "Wrecks", `weapon-hold.md`): **dual wielding is out of the game for now** (the code stays, switched off);
**raiders and battle fighters holding a one-hand melee weapon carry a shield** (wood for tribes, steel otherwise). **"Not
ready to swing yet" and its block/fire/throw cousins no longer show.** **Minigun**: the crosshair now finds machines and
animals (it only saw people, so close shots passed beside a mech), the burst no longer climbs, and tracers stay on screen
for a moment even at 4 m. **Its left hand holds the side handle** (the one under the front) instead of the top carry
handle. **Machines are no longer carried**: F on a dead machine takes out its core (5-20 kg by size; the wreck stays),
and a core is shredded at the machining table or smashed at a crafting spot for RimWorld's steel and plasteel. **The
one-hand heavy (mace) is real motion capture** (a horizontal axe swing where the free arm swings with the body) instead
of the hand-keyed clip. Waiting on PC pictures before merging.
Arms never through the body (sneed, 2026-12-10; sim, Unreal, art step `melee-clips`; `weapon-hold.md` "Arms clear of the
body"): **the zeushammer's strong attack no longer hides the left arm inside the head** (it was 13 cm in, now 0), and
the same rule now holds for everyone in every animation: arms are kept out of their own chest, neck, head, hips, thighs,
breasts and a worn jump pack. Our hand-made attack clips are cleaned when they are made (the hammer heavy, the two-handed
heavy and both two-handed lunges had arms in the body); every other clip is corrected live, touching only arms that
actually clip, with the hand left where the clip put it. New recorded smoke `duel -DuelClips`.

Animal orders, pictures, field butchering, ragdolls (sneed, 2026-12-10; sim, data, Unreal, art step `animal-ragdolls`;
`hunting.md` "Butchering in the field", `animal-life.md` "Carcasses, pictures and orders"): **click an animal and its orders
show as icon tiles** (Tame, Hunt on wild ones, Slaughter on tame ones, Butcher on dead ones). **The Wildlife and Animals
tabs show a picture of each animal** with a blue/pink sex badge and a baby/young tag, and the age in days or years. The
growing zone's closed crop box shows the crop's picture too. **Butchering happens on the spot**: a 3 second cut on a dead
animal puts its meat and leather in the colonist's bag (hunters do it to their kills straight away, anyone to a corpse marked
Butcher, you with F), and colonists then carry it to a stockpile; no more hauling corpses to a table. **Dead animals fall as
ragdolls**, weighed by the animal's real mass. **Animals can't be captured** any more (the order is gone).

Pod landings redone as a reusable landing system (sneed, 2026-12-10; sim, data, Unreal; `landing-system.md`,
`crash-landing.md`): **the pods come down one after another** (0.7 to 2.4 s apart, yours part way through), **scattered
round the landing spot and facing every way** instead of one tidy row. **Nothing vanishes when the film ends**: each real
pod appears the moment its falling stand-in touches down (the same model in the same place), the camera rises to watch the
others land, then **glides into the overseer view as the clock starts** (no cut to black). **Re-entry is a live Niagara
plasma sheath** on each heat shield (the NiagaraFluids moving fire, tunable from data) with the shield's glow, burning
flakes shed off its rim and smoke trails lower down; the painted pink cone is gone. **The ground below is ready before the
low shot** (horizon tiles built round where the camera will be, textures streamed) and **the map's edge line no longer
shows in the film**. **The ramps are walkable**: the ramp and the pod's inside are open ground for pathing, people are drawn
on the floor and down the slope. A new `Landings` def kind (CrashPods first) holds the vehicle, scatter, film timing, entry
effects and sounds, so jump pods, drop pods and cargo pods can reuse all of it.

Live 3D fire everywhere (sneed, 2026-12-10: "flipbooks look terrible i can tell even from a distance ... i really wanna see
what niagara can pull off"; Unreal, art step `live-fire`; `live-fire.md`): **every fire in view is a real 3D gas
simulation** (Unreal's Niagara Fluids fire, solved on the GPU every frame and ray marched, the flames lighting their own
smoke), not a flipbook: burning ground and grass, campfires and torches, molotov, napalm and incendiary pools, and the
nearest explosion fireballs. **Burning people** carry their own simulation that follows the body, the body a solid the gas
flows round so the flames lick up the limbs and back, and the skin and clothes blacken with soot and char as they burn.
Quality scales with distance (full detail to 20 m, mid to 60 m, coarse to 150 m) under a budget that drops the farthest a
step at a time in a big blaze; a fire changing step lets its old simulation burn out, so nothing pops. All the range
rules are console settings (`Fire.Live.*`).

Real collision and knock-overs (sneed, 2026-12-10: "all structures must have collision ... realistic on the shape of the
object", "knocked over if you run into it ... a button to put it upright or reinstall it", "stuff needs weight too"; sim,
Unreal, data, art step `solid-shapes`; `solids.md`): **every object is solid in its own shape**, for everyone and every
new model: each building model is split into tight convex pieces (the `SolidShapes` commandlet, measured into
`data/defs/Solids/Solids.json`), and bodies stop at those pieces, not at whole cells: you can stand close to a hopper's
side or between a chair's legs, and pawns path round furniture while still reaching beds, chairs and benches. The same
pieces are the models' physics collision, so ragdolls and wrecks land on furniture. **Things weigh what they are made
of** (RimWorld's rule). **Free-standing things can be knocked over**: running into a chair or lamp (not walking) or a
blast tips it over its edge by real physics (the lift of its centre of mass; low wide things like beds and tables slide
instead, so they stay), it falls in 0.7 s and lies where it fell, solid, and stops working until **Set upright (U)** has
a builder stand it up (or Move reinstalls it). CI now fails when a new building model has no measured shape.

No animation resets, a settle layer for every body (sneed, 2026-12-10: "fix the animation reset issue once and for all as
a universal rule"; sim, Unreal; `body-motion.md` "Settling"): **every change of animation now eases on from the pose the
body is really in**, moving as it was moving, instead of jumping: a clip ending with nothing after it settles into the
stance over 0.45 s, a clip starting takes the body over in 0.2 s, and any jump of a joint or of the body's place, whatever
caused it, is caught and smoothed (the hips travel over instead of popping). **Lying, sitting or knocked over**: a body
coming out of a ragdoll eases out of the pose it lay in, and gets up with the get-up for the side it really lies on (back,
front, left, right); a downed pawn that comes round now lies a moment and gets up with a get-up clip instead of standing
at once. The `motion` smoke now films eleven kinds of clip ending and a knock-out and wake and fails on any pop; `jump`
fails on a pop after the landing. Waiting for its PC test (the baseline runs on main first). Next: hits on the drawn limbs.

Carrying a body, glued (sneed, 2026-12-10; Unreal; `pawn-carry.md`): **a rescued or captured body rides back to back,
glued to your back** (or to the outside of your jump pack): it is no longer a loose ragdoll held by a joint, which could
never stop shifting; on the back its physics is off and it is fastened to your upper spine, so it never moves on you or
turns. Both backs are measured from the drawn bodies and pressed together (about 2 cm apart on average down the middle,
touching at the shoulders); then it holds dead still. Its arms hang back over your shoulders, wrists held in your hands
at your chest; its legs hang down by gravity with bent knees, kept off your back, hips and hands even when you lean into
a sprint; its head lolls forward and aside so its hair stays off your face; only legs and head swing a little. Slung weapons are put away while you carry. New smoke test `carry` (walk, run, sprint, turn, strafe,
with and without a jump pack, pictures from five sides).

Photoreal effects, smoke screens, bow nock (sneed, 2026-12-10; sim, data, Unreal, art steps `fx-textures`, `blast-art`;
`blast-draw.md`, `gas.md`, `bows.md`): **fire, fireballs and smoke are real fluid-simulation renders** (Unity Labs' free
CC0 Houdini flipbooks) instead of drawn ones, everywhere they are used (explosions, burning ground, napalm, molotovs,
incendiary launcher, campfires, smoke). **Scorch marks are a photographed burnt ground**
laid see-through on the ground (the soil shows through where it thins), no painted starburst or glowing blobs. **Rocket and
missile exhaust** is a turbulent flame shader. **Smoke shells make a 40 s smoke screen**: a thick rising cloud, not a ring,
and nobody sees through 1.5 m of it; pawns that lose sight of a target fire blind at where they last saw it, drifting.
**Bow**: loaded and in the hands, the arrow sits on the string with the fingers on its nock (aimed or not), and after a
shot the next arrow is laid on as soon as the hand has come forward.


Lunges and dual wield (sneed, 2026-12-10: "the lunging attacks are bad ... they reset at the end and the arms all bent";
sim, Unreal, data; `souls-combat.md` "Lunges by weapon kind", "Dual wielding"): **the one-handed and two-handed sword
lunges (and the dual-wield lunge) are real motion capture now**: the two-handed one is a great sword jump attack, the
one-handed and dual one an axe run-jump attack (a deep gather, a high leap, both hands down together, a step to recover),
measured so the body travels exactly where the feet go. The hammer and mace keep their lunges. **The hammer's slam no
longer leaves a red patch** (it drew the blood pool; now a faint scorch). **Dual wielding works by picking up**: F or E on
a second one-handed weapon puts it in the off hand. A new recorded smoke (`-DuelLunges`) films every lunge standing and
walking to check nothing jumps back; it found the reset: every attack was cut at 75% of its recovery because your colonist
sent the sim a tiny walk each step while the clip carried it, and the mace's lunge leapt ahead and slid back when its
animation ran out a few frames early. Both fixed: attacks now play their whole follow-through and end where the body is.
Ceiling crash, Add ceiling, Remove ceiling, wall hang (sneed, 2026-12-10; sim, Unreal, data; `pitched-roofs.md`):
**building a ceiling no longer crashes the game** (the sound code asked the map about levels 4 to 7, which don't exist,
as soon as the first upper-level cell was stored). **Ceilings go only on top of walls**: over a wall, column or door
(built or planned) or inside a room closed in by them (rock counts); open ground, even beside a wall, and the ground
level are refused (stairs' own landing excepted). **The wall tool has an "Add ceiling" tick**, on by default, C toggles
it while a wall is in hand: a wall drag that closes a room plans ceilings over the room and its walls, as far as support
reaches. **A "Remove ceiling" tool** (Structure tab) cancels planned ceilings at once and marks built ones for a builder,
who takes them down from the room under them (RimWorld's remove-roof work; nothing comes back). The window tools now work
from the menu too (they were refused as blueprints). **Hanging from a wall's edge pulls the body in** until its chest,
knees and feet touch the wall.

Three new mechs, gun range tools, clothes under armour (sneed, 2026-12-10; sim data, Unreal, Neon models; `monsters.md`
"Juggernaut, sentinel and bastion", `gun-range.md`, `clothes-draw.md` "Clothes under armour"): **three new Remnant
machines from sneed's concept art**, Neon high models rigged and animated: the **remnant juggernaut** (a gorilla-like
brute with two hooked claws that knuckle-walks in and leaps the last metres; ours, on the centurion's frame with the
tunneler's claws), the **remnant sentinel** (RimWorld's legionary: slim, long legs, a long needle launcher) and the
**remnant bastion** (the centurion: a four-legged gun platform with a twin-barrelled charge blaster turret). They join
the gun range's machines. **Gun range**: B's spawn menu now shows (the range hides the overseer's panels, and the menu
was one of them, so it opened unseen); the build screen no longer draws stray fight and route lines from the player;
**= opens a weapon picker** (pictures of every rack weapon, click one, Esc closes); **the mouse wheel never changes
weapons**. **Clothes under armour are not drawn** where armour on a higher layer covers them (trousers under marine
armour), still worn.

Eyes, hair colours and faces (sneed, 2026-12-10; Unreal, art steps `metahuman-eyes`, `hair-grooms`, `hair-grow`,
`creator-bodies`; `hair-physics.md`, `faces-mocap.md`): **MetaHuman eyes take the colour you pick**: MetaHuman's iris
looked its colour up on MetaHuman's own chart of eye colours, where a picked hue landed on dark browns whatever it was;
the iris now uses the picked colour itself (deeper towards the rim) under MetaHuman's pattern and shading. **The hair's
sun-lightened ends and lighter streaks sliders work on every style**: MetaHuman's hair material took both from data only
MetaHuman's own grooms carry, so our grown hair showed neither; our copy of it (`HairColourMaterial.h`) takes the ends
from each strand's root-to-tip and the streaks from each strand's seed, and older grooms switch to it in the game.
**Long hair no longer pulses with MetaHuman face shapes**: the hair's fit followed every face shape that touched the
scalp, and each change of expression put the hair back on the head from scratch; it now follows only the creator's
still sliders. **Bangs stay off the eyes**: the hair step never found the eyes (MakeHuman calls them "high-poly"), so the
rule that takes fringes off the face never ran. **Pigtails** match sneed's reference: tied high on the sides of the head,
long straight tails behind the shoulders to the waist, blunt bangs cut just above the brows and thin locks in front of
the ears. **Lips part on open-mouth expressions with MetaHuman face shapes** (in pain, surprise, laugh): the inner lips
had taken a blend of both lips' moves and stretched a web of skin across the open mouth; each vertex now lands on the
MetaHuman lip facing its own way.

Ceilings, roofs, stairs and climbing (sneed, 2026-12-09; sim, Unreal; `pitched-roofs.md`, `parkour.md`): **ceilings can
be built**: every cell was red because the tool aimed at the ground, and a ceiling is the floor of the level above;
picking up the ceiling or a roof while looking at the ground now lifts the view to level 1 (back down when put away).
**Roofs dragged straight onto walls** plan the ceiling under them first and the roof tiles once it is built. **Stairs
plan their landing** (a ceiling where they arrive), and climbing stairs onto open air says so. Tools aim at the level
looked at even with roofs shown. **Wall climbing is a real climb**: reach up, hand over hand (Mixamo "Climbing Up Wall",
whole cycles, hands and feet on the face), then "Climbing To Top" over the edge; nothing is drawn inside the wall, and a
house wall with a ceiling climbs the same way. Also lands PR 590 (the parkour landing roll pop on slow frames).
Realistic stumps (sneed, 2026-12-09; art steps `stumps-fit`, `makehuman-garments`, `blood-art`, Unreal; `body-health.md`
"Authored stump ends"): **a cut-off arm, leg or head leaves a rounded, fitted stump** instead of a flat red lid: made once
per body in Blender for each place the game cuts (shoulder, elbow, hip, knee, neck), it sits over the end of the body's
own rounded stump, a low lumpy dome of cut muscle with a thin rim of fat and skin edge, the joint's glossy cartilage end
ringed by bone standing out of it (at the neck the spine, its cord and the windpipe), and a collar of the body's own skin
rolling into it; it follows every body shape and pose. Pawns only (animals and the severed pieces keep the old caps).

Crash landing redone and build keys (sneed, 2026-12-10; sim, Unreal, data, art steps `fight-materials` and `sounds`;
`crash-landing.md`, `build-menu.md` "Keys and counts over walls"): **the pods stand in one tidy row**, all facing the
same way, each pod and its ramp solid (2 x 4); people walk down the ramp and step off its foot. **The opening film starts
far higher and faster**: 42 km up at about 6 km/s, heat shield first, wrapped in a glowing plasma shock layer and long wake
(new M_ReentryPlasma, no more low-res fire flipbook), then a dip to black with a sonic boom and a lower shot from 1.2 km
without fire; **every pod hits the ground at the same moment**; the landing sounds play once (the falling and thruster
loops played on forever) and new free recordings (Freesound CC0) join them; the fade in from black takes 3 s. **Build
keys**: a door held over a wall shows how far it is from each corner; Delete cancels selected plans and deletes the picked
zone; Ctrl+Z puts them back; Esc closes the tool, Build menu, bar windows and zone panel in one press; crop and material
lists have small pictures.

Combat feel batch (sneed, 2026-12-09; sim, Unreal, data, art step `melee-clips`; `souls-combat.md` "Strong attacks",
`parkour.md` "Hard landings and full hands", `body-health.md` "Blasts on crawlers", `light.md` "Dark
sight", `structure-damage.md`, `bows.md`): **strong attacks for one-handed weapons, dual wielding and two-handed blades**
are new hand-keyed swipes, never held in the air: a 0.35 s pull back, a fast strong diagonal swipe that lands at 0.5 s,
two steps forward through it; dual wielding swings both arms wide and claps them in with the blades facing out; the
two-handed blade leads with its edge (axes no longer hit with the side). Mace and hammer heavies keep their slams.
**Climbing holsters what you hold, and you can't climb while hauling or carrying someone.** **A fall from 5 m or more
lands flat**: no roll, blunt wounds to the legs and torso, down 2 s, then the slow get-up. **A blast on a crawling pawn
punts it** like a body (a short ragdoll throw), it lies still 2.5 s and eases back into the crawl from the pose it lay
in (no stand-up flop, no snap). **Every gun's muzzle flash is the photographed fire** sized per gun (pistol small,
shotgun big), with a flash of light in its colour; charge and laser guns flash their own coloured light; **bullets,
bolts, lasers and beams in flight light what they pass** (the six nearest the camera). **No more mesh puffs**: muzzle
smoke, machine damage and fallback impact puffs are gone or photographed dust. **Your hits on walls, doors and trees show
damage numbers in sandstone orange.** **Flat roofs no longer shimmer where walls come through** (the roof now rests on
the 3 m walls, and no roof is drawn under an upper floor). **Settings > Graphics: light in pitch-black rooms** (on by
default): a soft cool glow over you in a dark roofed room. **The bow's reach back for the next arrow keeps the right arm
out of the body.** Landed PR #590 (the landing roll's pop on slow frames).

Explosions and gas (sneed, 2026-12-09: "the explosions look basic. i want photo realism and physics", "also add tox smoke
to the tox gun"; sim, Unreal, data; `gas.md`, `blast-draw.md`): **smoke and tox gas are real now**: RimWorld 1.4's per-cell
gas layer in the sim. The toxbomb launcher's shell fills its blast with tox gas that creeps out through open ground and
doors, stops at walls and thins over a few minutes; standing in it burns the eyes and lungs (pain, sight and breathing
worse) and builds toxic buildup (deadly in about 45 s of thick gas). A gas mask stops the irritation and cuts the buildup
by 80%; machines don't care. The smoke launcher's shell lays smoke that hangs where it lands. Both draw as low drifting
clouds (sickly yellow-green tox gas hugging the ground, grey-white smoke), and their burst is a pop, not a fireball.
**Blasts**: a rolling dust wall in the ground's colour (soil, sand, stone, mud, water spray) races out past the shock
ring and hangs; chunks fly off walls round the blast in the wall's own colour, and a wall it brings down bursts into big
chunks; a ground burst leaves a lasting crater rim of churned clods (30 minutes); and the blast wave throws every loose
physics object near it (dropped arrows and pila, wreck parts, props), lighter things further.

Art restored, icons, gun range B (sneed, 2026-12-09; Unreal, icons): after the 12-08 Content wipe every art step that
writes into Content was forced to run again on sneed's PC (grass and plants, MetaHuman eyes, hair colour, explosions
and the rest). **B in the gun range opens the spawn menu again** (the overseer's B toggled the Build tab the same frame
and only hid the interface; it now keeps out of the way while the bar is over the walking view, and follows the Build key
binding). **Painted icons for every building in the Build menu, every crop** (the growing zone's crop picker) **and the
roof and blueprint area tools** (ChatGPT, sheets bld00-bld19 in `assets/ui/icons/sheets.json`). Also landed: the parkour
landing roll no longer pops metres off on a slow frame (#590). ChatGPT refused the traps, mortar and turrets, which keep their model pictures. The ground
material step crashed on the copy of a Megascans texture; fixed (it waits for the texture build before saving).

PC job queue (sneed, 2026-12-09; tools only, `docs/setup/pcqueue.md`): **PC jobs now go through a queue** that a hidden
Windows task runs, one job at a time at low priority, waiting for updates and other Unreal or Blender work and for the
quiet hours (23:30 to 10:00), so a dropped Remote Control session no longer stops or stalls PC work.

Crash landing pods and magnet gauntlets (sneed, 2026-12-09; sim, Unreal, data, Neon models, Stable Audio sounds;
`crash-landing.md`, `magnet-gauntlets.md`): **Crash Landed now starts in landing pods** (a new Neon model): an opening shot
where the pods drop out of the sky on fire, brake on four thruster jets and smash into the ground while the ship chunks
come down ahead as burning meteors, the camera riding beside your pod; on impact the screen goes black for a second and
fades into the overseer view, then the hatches fall open and everyone steps out 1 to 3 s apart, only then shown on the
colonist bar and controllable. The pods are **damaged pods**: deconstruct for steel, components and copper. **Magnet
gauntlets** (research, spacer; Neon model, one on each hand): grab a 5 to 100 kg thing near the crosshair, it floats in
crackling lightning, fire it as a real projectile (10 kg at 10 m/s, heavier slower, lighter faster, damage by momentum);
up close against a machine a shock stuns it once, after which that machine has adapted. New sounds for the magnets, the
impacts by material, the pods and the meteors.

Carry and character details (sneed, 2026-12-09; Unreal, art steps; `weapon-hold.md` "Carrying a body", `hair-physics.md`):
**a carried person no longer flails, vibrates or jiggles** while you run (one steady hold on the chest, the run's bob eased,
limbs settle toward the shoulder's motion, nothing else pulls at the body). **The female pubic hair's top edge curves**: 7 mm
higher in the middle, smoothly down to each side. **Large innie sizes stay closed** (the size push no longer drives the
slit's sides across each other). **Bangs that came over the eyes are taken off** (Long with bangs, Bob with bangs and any
style with over 1.5% of its strands over the eyes; the pixie and others are untouched). **Pigtails are swept back**, tied
behind the ears and hanging just off the back instead of on the chest (art steps `creator-bodies`, `hair-grow`).

Melee lunges, dual wielding, the zeushammer's strong attack (sneed, 2026-12-08; sim, Unreal, data, an art step;
`souls-combat.md` "Lunges by weapon kind", "Dual wielding"): **the thrust (wheel click) is a lunge by weapon kind**, hand-keyed
from sneed's five gifs (`tools/makehuman/melee_clips.py`, art step `melee-clips`): two-handed blunt weapons and polearms a
leaping overhead hammer blow into the ground ahead, other two-handers the same leap driving the point ahead, one-handed
blunt weapons an overhand club blow, one-handed sharp ones a long low lunge to full stretch; spears keep their impale.
**Dual wielding**: a second one-handed melee weapon in the off hand (inventory window: the Off hand box, drag from the bag
or Ctrl+click), drawn in the left fist; a three-blow string (right, left, both overhead) where the left hand's blow strikes
with the off-hand weapon, and its own lunge whatever the two weapons; a shield is slung meanwhile (a shield alone keeps the
one-handed moveset). **The zeushammer's strong attack** is a new hand-keyed sledgehammer blow that steps in and lands the
face flat ahead; the drawing no longer pulls the hammer to the ground while it is still behind the head.

Character screen, MetaHuman eyes and faces (sneed, 2026-12-08; Unreal, art steps; `faces-mocap.md` "The tick boxes",
`weapon-hold.md` "Holsters", `hair-physics.md` "Natural colour, dyes, pigtails"): **MetaHuman eyes fixed** (they came out pink
and blank: seven of MetaHuman's eye textures still read MakeHuman's layout, and MakeHuman's cornea shell was painted white over the iris; the `metahuman-eyes` step
remakes the eye). **The three MetaHuman tick boxes sit one per line** (no big gap below them).
**The MetaHuman expressions box now changes the expression list** (ticked: MetaHuman's six loops first, calm included);
**13 more expressions** (laugh, smirk, contempt, wink, kiss, confused, suspicious, bored, tired, determined, shocked, flirty,
crying). **No guns on the character screen's people.** **Settings > Controls: hide your own holstered weapons, and apart
everyone else's** (both off). **Holstered weapons lie on the body** (hip weapons no longer hang below the hips): on the body's own fitted shape (no gap off a slim
back), out over clothes and armour, and over a worn jump pack. **Hair: eight more natural shades, sun-lightened ends,
lighter streaks and dyes** (a colour setting on every style; dark hair is bleached under a dye), and **Pigtails** for women (art step `hair-grow`). Backing
out of Create new colony crashed in the ImGui overlay (the same bug as the main-menu crash, fixed in its own thread).

Weapons, clothes and self-tending (sneed, 2026-12-07, part 2 of 2; sim, Unreal, data; `gear-choice.md`): **colonists
tend their own wounds** without medicine whenever they are free (on by default; "Self-tend" right of Operations in the
Health tab); **tending never uses medicine**. **Weapons by skill**: colonists take guns and melee weapons only from
stockpiles, when free, the most damage a second going to the most skilled (Shooting for guns, Melee for blades); the
weapon they carried goes down in the stockpile for the next. Every weapon has a damage per second. **The selected
colonist's weapons show as icons**: right click to keep it (lock), let them choose, or put it back in a stockpile; a
weapon picked up by hand is kept. **Weapon kinds** per pawn in the Gear tab (e.g. only shotguns). **Tainted clothes
can't be worn**; stripped off the dead they are cut up for materials (armour 1/10, other clothes 2/10). Clothes
stripped off a living enemy stay theirs until they join or die. **Nudists** start naked with clothes in the bag for
fights. Outfits change clothes for **better quality and better material** (switches on the outfit screen). Clothes come
from stockpiles only. **Shots into trees** leave holes of torn pale wood, throw wood chips, and crack the trunk as it
weakens; a cut or fallen tree is clean.

Parkour fix (2026-12-08; Unreal only, `parkour.md`): **no more pop when landing a roll after dropping off a wall**. On a
busy PC (under about 20 fps) one slow frame finished the landing's blend-in, the placing that keeps the roll's hips where
the fall left them refused to move them more than 4 m, and the sample's roll draws its hips 7.4 m back and 8.5 m up, so
the body jumped 8.9 m for the start of the roll. The placing now has no such limit. The `parkour` smoke test judges a slow
frame by how far a fast body really goes in it (the vault's 2 m in a 0.3 s frame was honest movement, not a pop) and
runs the climb back again at 12 fps. That slow run found more: on slow frames your walk stopped up to half a metre short
of a wall (so running at it never climbed) and stood still through hitches (now swept in 10 cm steps); the body was
pulled back 34 cm the moment a vault ended (the walk sent was still where the vault began); and the roll's clip fading
out at 12 fps left the hips 2.5 m off for a frame.

Parkour fix (2026-12-08; Unreal only, `parkour.md`): **no more pop when landing a roll after dropping off a wall**. On a
busy PC (under about 20 fps) one slow frame finished the landing's blend-in, the placing that keeps the roll's hips where
the fall left them refused to move them more than 4 m, and the sample's roll draws its hips 7.4 m back and 8.5 m up, so
the body jumped 8.9 m for the start of the roll. The placing now has no such limit. The `parkour` smoke test judges a slow
frame by how far a fast body really goes in it (the vault's 2 m in a 0.3 s frame was honest movement, not a pop) and
runs the climb back again at 12 fps. That slow run found more: on slow frames your walk stopped up to half a metre short
of a wall (so running at it never climbed) and stood still through hitches (now swept in 10 cm steps); the body was
pulled back 34 cm the moment a vault ended (the walk sent was still where the vault began); and the roll's clip fading
out at 12 fps left the hips 2.5 m off for a frame.

Gun range spawn menu, leap circle (sneed, 2026-12-08; Unreal, a sim helper, an art step; `gun-range.md` "Spawn menu",
`ground-markers.md`): **B in the gun range opens a spawn menu** of every building in the game (buildable or not), A to Z
down the columns, scrolling; a red X marks the ones without a model of their own. Click one, then click the ground: it is
built there at once (R turns it, right click picks another, Esc or B closes). **The K heroic leap's circle** is now a
glowing green World of Warcraft style target on the ground: a fine double ring with tick marks and chevrons, and a slowly
turning band of runes inside, lying over slopes. It is a reusable marker (`UGroundMarkerSubsystem`, target/friendly/danger
colours) for later uses.

Recoil, loose arrows, title gaps (sneed, 2026-12-08; Unreal, a sim-plugin cosmetic helper, a MakeHuman art step):
**natural recoil on automatic guns** (minigun, heavy blaster and the rest): each shot kicks a damped spring instead of
snapping the gun up and back; under sustained fire the shots add up to a held climb with a small shudder, the shooter
braces against it while the muzzle wanders slowly, and it eases back to the aim when the firing stops; quick shots shake
the view less and the view comes back down eased (`shooter-feel-draw.md` "Drawn recoil"). **Loose arrows and pilas fall
under physics**: a miss only sticks where its point meets the drawn ground, a wall or a tree steeply enough; otherwise it
flies on, skids, bounces and lies flat on the slope (no more pilas floating on nothing; `bows.md`). **The next arrow stays
in the string hand until the hand takes the string** (it no longer slides onto the string ahead of the hand). **Title
character's tank top**: the skin near the armholes (shoulders, armpits) is kept drawn 4 cm in from a top's edge (was
1.5), so no see-through gaps where the arm down pulls the skin out of the armhole (garments-fit art step reruns).

Bug fixes (sneed, 2026-12-08; Unreal only): **no crash going back to the title or backing out of the colony screen**
(the ImGui overlay painted last frame's draw list after the level change had freed its mugshot/icon render targets;
`Rim3D.cpp` now collapses the overlay from PreLoadMap until the new world has drawn a fresh frame). **Shot pawns never lift
a hand to the wound** (the hit layer's patching hand reach is gone; patching is a slight bend, none for the head).
**Strand hair**: steadier damping/friction while moving (`Pawns.StrandHairMoveDamping/MoveFriction`), settling eases out
instead of dropping on every idle sway, wider stillness thresholds, always LOD 0 (Unreal's screen-size LOD swaps rebuilt the
simulation), and armour garments (vests, flak, plate) grow the hair's collision up to 11 cm out so long hair lies on them.
**No flicker**: part-built buildings' ghosts stand a hair outside the frame, see-through draw order fixed (zones, floor
plans, plans, cursor ghost), footprint and blueprint part outlines inset so different colours never share an edge, the
walking-view build cursor always uses the sim's ground pick, and the floor cursor ghost lies over the highest corner.

Combat polish and body weights (sneed, 2026-12-07; sim, Unreal, data, tools; `bows.md`, `body-weights.md`): **every bow**
puts the next arrow in the hand nock first, and the hand carries it back to the set; a click during that draws as soon as
it is on the string. **The pila** flies flat past its range (a 10 m throw hits), does double damage, hits with 4 kg of
momentum (stagger, corpse and wreck shoves) and has its own sounds, steel on a mech's plates too. **Gun range**: Space
after dying starts the range again. **One-hand weapons**: the last blow of the string does 50% more. **Blunt hits on
flesh** play one of 6 meaty thuds, only on contact. **Pistol**: steadier move to aim, support hand higher and on the grip.
**Minigun** at rest: left arm out of the body. **Jet
pack**: harness straps cut off, pack stays where it was on the back. **Pump shotgun**: the view comes back from the kick
slowly. **Mech wrecks are solid** for their lying size. **Weights**: every race has `race.massKg`
(`ColonySim/BodyMass.h`); ragdolls, wreck ragdolls, blasts and hits use them without touching motion.

Base work 2 (sneed, 2026-12-07; sim, Unreal, data, art steps; `areas.md` "Home", `work-tools.md` "Welding, dust",
`controls.md`): **U in the overseer view shows resource outlines** (off at the start; the steam geyser is no longer
outlined by default): blue for ore on rock faces and geysers, red for loose useful things outside stockpiles, yellow for
guns, clothes and crafted things, drawn through jungle and walls. **Home area**: every cell within 10 of what you build
or grow, updating itself; the area chip on a selected colonist is now a menu (Unrestricted, Home, your areas). **The
protagonist has no libido.** **Sleeping pawns lie down**: 12 poses made in Blender (art step `sleep-poses`), each pawn
picking one per day, on the ground or in a bed. **Mugshots stay while asleep** (just the Z over them). **Rescue is R**
(over a downed friend), U went to the outlines. **Auto repair** button with an icon (on by default for what you build).
**Welding**: metal frames from half way, metal repairs and the smithy blowtorch put a welding mask over the head (the
real headgear only hidden), the blowtorch in hand, sparks, a flickering light and a blowtorch hiss; all building,
digging and mining kicks up dust. **Wall ladder**: a new straight ladder, built only against a wall, steel (default) or
wood, each its own Codex model; the old angled ladder stays in the data but is off the build menu.

Ceilings and slanted roofs (sneed, 2026-12-07; sim, Unreal, data; `pitched-roofs.md`): the Structure tab has **Ceiling**,
**Gable roof** and **Lean-to roof** next to the floors. A ceiling goes on top of walls and reaches 6 cells from a wall or
column in a square; with nothing in reach it can't be planned. **Stairs poke a hole** in the ceiling over them. Roofs are
dragged out on a ceiling (so at least one level up), in wood shingles or terracotta tiles (any stone), cheap; touching
tiles make one roof whose ridge runs along its longer side, steeper on narrow houses (at most 3 m). Each tile is its own
building; shells burst on the roof instead of in the room; when 51% of the ceiling under it is gone the whole roof falls;
blown-out tiles and the ceiling under them are planned again while repair is on. Drawn with eaves, gable boards, trusses
and a ridge cap, with Codex textures. **Stairs**: walking at them from the side now steers onto the foot and climbs.
**T at a wall climbs it.** **A selected blueprint shows the same build tiles as the built thing** (build copy and the
rest) plus Cancel.

Carrying, jump pack, fire, explosives (sneed, 2026-12-07, part 1 of 2; sim, Unreal, data; `pawn-carry.md`,
`aircraft.md`, `structure-damage.md`): **carried people ride over your right shoulder** (rescue U, capture Y, X), their
back to the camera, on the outside of a worn jump pack; the back holds still and the arms, head and lower legs swing
with real weight. Someone who was crawling now goes limp when lifted (they stayed glued in the crawl, spinning).
**K aims a heroic leap**: a ring where you look, as far as you can see; left click leaps there over walls and cliffs (never
through); the pack holds 200 s of air time. **J holsters your weapon**, always uses the right hand, palm forward.
**Explosives** do 500% to trees and plants, 300% to structures, 80% to living people, 100% to mechanoids (corpses still
tear whole). **Fire:** a burning body burns along the ground where it lies (no more flames floating over it); burnt
ground is soft overlapping scorch marks instead of black squares. **Minigun** bursts no longer climb into the sky (its
kicks were 1 degree a shot over 25 shots). **A shot on a helmet or armour rings like metal**, not flesh. A floor's hover
box says what it is laid over ("Over soil"). Part 2 is above.

Base work 1a (sneed, 2026-12-07; sim, Unreal, data; `construction.md` "Work spots", `sky.md` "Gas giant", `aiming.md`,
`controls.md`, `codex-models.md` "Bullets in flight"): **production benches have a work spot** like RimWorld's: research
benches, stoves, smithies, tailoring, machining and the rest are worked from one cell centred on their front, which turns
with them and is drawn (a yellow square) on the build ghost and on a selected bench; nothing that blocks standing can go
on it, and a bench can't be planned facing a wall. **The overseer camera turns and tilts again** (middle mouse drag,
Q/E, Ctrl+W/S; tilt down to 8 degrees to look at the horizon) and **pans 10 km out** past the edge. **No dot in the
middle of the screen** unless a ranged weapon is in hand (Settings > Controls puts it back always). **Bullets show
again**: each streak is as long as its bullet flies in 0.03 s (a rifle's 6 m), so tracers read like RimWorld's hot lead;
**charge weapons fire lasers**, green from your side and red from everyone else. **A gas giant in the sky** (Settings >
Graphics, off by default, on/off at once): this world is its moon; it hangs still, goes through its phases each day,
lights the night (about 520 lux at full) and eclipses the sun when it passes in front. **Past the map edge the home
country carries on** (`outer-land.md` "Regions"): the same hills, rock, lakes, beaches and woods out to 6 km, fading into
far land by 9 km, all computed on the fly with no extra loading; no ancient threats out there.

Floors, inspect box and build keys (sneed 2026-12-07; sim, Unreal, data; `construction.md` "Floors", `ui-layout.md`,
`controls.md`): **floors are drawn** (they never were, only roads): every laid floor is a thin tile in its own surface, wood
boards, stone tiles in the stone's colour, flagstones, carpet in the fabric's colour, sterile tiles, smooth stone
(Poly Haven CC0 textures, `floor_*` in `assets/stuff_textures.json`). **Floors go under walls, doors and furniture**
(planned or built; laid from the cell beside), and **everything builds on floors and floor plans**. **Replacing**: another
floor or material over a floor plan, or a wall/door/fence in another material over its plan, changes the plan; over a laid
floor or a built wall it is taken up/down first, then the new one goes in. Floors keep their stuff (save `roomstats` 3).
**Inspect box bottom left** like RimWorld's for everything (buildings, items with worth/weight/description, plans, cells
with a plant's growth %), with icon command tiles to its right (hotkey letters; new Repair and Move icons from game-icons.net,
CC BY 3.0). Picking something no longer closes an open tab; **Esc** closes it. **B** opens Build, **T** builds a copy of the
selected building, **Y** switches plans between blue ghosts (now half as opaque) and white outlines. Wooden doors are wood
(the door model takes the material's surface). No yellow earthwork squares round new plans (only with an earthworks tool),
no red "no free soil" error, bottom bar runs past the screen edge. Bio tab: **Show XP** (on) draws a thin XP bar under each
skill name; hovering a skill shows XP / next level, passion rate and today's learning. Sown cells lose their grass tufts.

Batch 21 and the toolkit (sneed, 2026-12-06; sim, Unreal, data; `work-tools.md` "The toolkit"): **a toolkit**, a steel
toolbox of industrial-age hand tools; with one in the bag a colonist builds, crafts, smiths, tailors, cooks, butchers,
farms, digs and doctors **50% faster**, the right tool in hand for each job (hammer, hacksaw, wrench, chisel, shovel,
blowtorch, handsaw, shears, ladle, cleaver, sickle, sowing bag then watering can, first-aid roll); without a Mineaxe its
hatchet and hammer fell trees and break rock. Made at a machining table. **Crash Landed now puts the rifle in the
player's hands and the toolkit in a stranger's bag** (kept through a reroll). Vehicles: **a motorcycle** that leans into
turns and rests on its side stand, **a buggy**, and **a technical** (a pickup with a machine gun whose turret follows your
look). Furniture: bookcase, book, Game of Ur table, small altar, ideogram. Models: 3 Neon vehicles and 8 Codex jobs
(the toolbox, two tool sets split into 16 tools by `codex_prep.py` "from/only/originAt", the furniture), all in;
the motorcycle's raked fork and kickstand hinge come from its rig; smoke `aircraft` has a batch 21 phase.
Long hair settles and stays still (sneed, 2026-12-07; Unreal; `hair-physics.md`): **thin strands lying on the body, shoulders
or face no longer pulse and vibrate**. They were pushed out of the body's collision and pulled back by their own springs
every frame, forever, also while paused (pause stops the colony, not the breathing). Now once the head has been still for
0.6 s the hair's damping and its friction on skin and cloth rise (`Pawns.StrandHairRest*`), so it comes to rest where
gravity puts it and stays; any movement gives it its normal swing back at once. **No more resets in play**: a long stall
now carries the hair along with the body for that frame instead of putting it back to its grown shape, and the near/far
detail switch has a metre's margin (flicking at the edge rebuilt the simulation).

MetaHuman eyes, expressions and face shapes merged (sneed, 2026-12-07; Unreal, tools): the three tick boxes on the
character screen (**METAHUMAN EYES**, **METAHUMAN EXPRESSIONS**, **METAHUMAN FACE SHAPES**, all off by default) are now
on main. The eyes work had sat unmerged on its branch; the face shapes proof rode on top of it.

Roof areas, roof view, tucked shirts, bow hand, geysers (sneed, 2026-12-06; sim, Unreal, data; `roofs.md` "Roof areas",
`controls.md`, `clothes-draw.md` "Tucked in", `bows.md`, `power.md`): **builders now put roofs up**: a room closed by walls
is marked for a roof by itself and colonists with Construction roof it (RimWorld's 65 ticks a cell, 9 cells a build).
Zone tab **Add roof area**, **Remove roof area** and **No roof area** (builders take built roofs off). **\** in the
overseer view shows roofs, ceilings and upper floors (off at the start, rebindable under Controls); hidden roofs still
shade and shelter, and shown ones leave the roof off the room a selected colonist is in. **Shirts tuck into trousers**
(nothing of a skin-layer top is drawn below the legwear's top edge, on every body shape). **The bow's string hand sits on
the nock** before the draw, then pulls back to full draw. **No block warnings** with a weapon that can't block. **Steam
geysers**: about 5 a standard map (was 2), and a geothermal generator now goes right over one and makes power (nothing
had set the vents before). **Vanometric power cell** needs the new very late research "vanometric power" (after the
starship reactor).
Stale update lock (sneed, 2026-12-06; `tools/update.py`, desktop bat): a lock left by a dead update, one whose process
number was reused by another program, or one over 6 h old is now removed automatically with one printed line, and the
lock is always released when an update ends (also at exit). The desktop bat does the same.

Update window fix (sneed, 2026-12-06; `tools/update.py`): clicking inside the update window no longer freezes it (Quick Edit
is switched off for that window only).

Batch 20 (sneed, 2026-12-06; sim, Unreal, data; `monsters.md` "Tunnel wyrm", `artillery.md` "Cruise missile"): **a
cruise missile launcher** (build it, load a missile, fire it anywhere on the map; it climbs, flies out and dives in for
a 16 m blast with a fireball), and raiders may fire one at you from 6 km away. **The Incinerator** flamethrower throws
burning liquid napalm. **The tunnel wyrm**, a burrowing hive centipede that dives underground, tunnels under walls and
bursts up under its prey, knocking them down; and a new hive warrior model. Hives are dressed with 18 kinds of jelly
combs, eggs, cocoons and resin. Models by Neon and Codex (`tools/neon_assets`, `tools/codex_assets`). Also lands batch 19.
Orders, doors and notices (sneed, 2026-12-06; sim, Unreal, data; `orders.md` "Drafted menu, Allow, Haul things and
Prioritize", `rooms.md` "Hinged doors and the autodoor"): **the drafted right-click menu now stays open** until you click
away, press Esc or undraft. **Doors swing on hinges**; only the autodoor slides, and a powered one **opens ahead for
friends** so they don't stop, slides shut slowly and opens again from where it is. Selected items and bodies get an
**Allow** tile (forbidden ones show a small red X in the overseer view); **chunks wait for "Haul things"** (blue ring)
before going to a stockpile. **Right clicking a job with colonists selected lists "Prioritize ..." lines.** Needs bars
are all one colour and size, libido last. Stairs need a free cell at their foot. Notices are colour coded (good news
white), fade after 20 to 60 s and never stay. The map's edge line is gone over water and no longer glows. A build drag
that is all red says why. Three Codex cargo pods (small, medium, large) fall for drop events. Missing models listed in
BACKLOG.

Caravans walk the land (sneed, 2026-12-05; sim; `outland.md` step 3 part 4): **a caravan's colonists now walk on
past the map's edge, out over the land, until they are 150 m out**, then they are on the world map. Coming home they
appear out there and walk in, as do colonists arriving at another tile's map. Colonists walking out there are now
kept in saves. Next: ground vehicles past the edge, once the quad bike is merged.

Shuttle flights to other places (sneed, 2026-12-05; sim, Unreal; `outland.md` step 3 part 2): **the colony's VTOL
shuttle can be flown to another tile on the planet.** A colonist gets in (F, then fly it like the skyrider), and console
`Sim.FlyTo TILE` takes off with everyone standing within 8 m aboard (up to 8). It flies off past the edge, crosses the
planet (20 s of game time a tile), comes in over that tile's map and lands; everyone gets out there, and their places
at home are kept. Fly it home the same way. Saves and replays keep trips in flight. Smoke test `shuttletrip`. Next:
ground vehicles past the edge, then caravans walking the land.

Seeing the map where your colonists are (sneed, 2026-12-05; sim, Unreal; `outland.md` step 3 part 1): **when colonists
walk onto another tile's map, the game can draw that map** instead of the colony's, and orders given there (draft, move,
take control) go to it. The view follows your own colonist from map to map; console `Sim.ViewMap TILE` (and -1 for home)
switches by hand. Saves and replays keep these orders. Smoke test `othermap`. Next: shuttle flights over the planet.

The game folder stays on main (sneed, 2026-12-05; tools, `setup/update.md`): `C:\Dev\Rim3D` had been left on a thread's
test branch, so updates skipped the day's merges. **`update.py` now puts the game folder back on main** (local changes
stashed, nothing lost) or stops loudly, a new **"Update and play CRASHLANDED" desktop shortcut** always works whatever
branch the folder is on, and **every thread updates the game headlessly after merging** (no game launch, no pop-ups).

Drafting, selection rings and repair (sneed, 2026-12-05; sim, Unreal, data; `fighters.md` "Drafted orders" and "Hostile
response", `prisoners.md`, `construction.md` "Unowned buildings", `orders.md`): **things that aren't the colony's**
(the crash's ship chunks, ruined walls, a siege's works) can't be repaired and show no Repair button. **Deconstruct**
no longer draws a separate red ring: the selection ring turns red while the marked building is selected. **Drafted
pawns** have no red ring, and **every selection ring is half as thick**. **Double beds** need no research. **A drafted
colonist's right click** on an enemy attacks it; on anyone else or a building it opens a small menu: attack (friends
too, and walls: it walks up and hits or shoots them), arrest (a pawn on its feet; RimWorld's 60% + 7.5% per Social
chance, else a colonist goes berserk and a visitor breaks free), rescue, capture and tend. The pawn stays drafted and
holds where the job ends; a mental break still ends the draft. **Hostile response** per colonist (the "Hostiles" button
under Draft): Attack (fights until the threat is gone, then back to work), Flee (to shelter) or Ignore (works on); a
"work here" order beats it. **Double click** a thing in the overseer view to select every one of its kind on screen
(plans with plans, built with built).

A RimWorld colonist box, drag numbers, floors planned early, guns that stay slung (sneed, 2026-12-05; sim, Unreal;
`panels.md`, `orders.md`, `levels.md`): **picking a colonist opens their box bottom left** on the bar (it closes the Build
menu or any bar window), RimWorld's layout in our look: name, health/mood/schedule/area chips, age, what they hold and are
doing, Draft and Take control buttons beside it, and a row of **Log, Gear, Social, Bio, Needs, Health** tabs that open above
it (Health has Overview and Operations; the Log has talks and every blow and shot with its damage; no dev tools). The old
box under the faces is gone. **The faces in the colonist bar** get white corner brackets when selected, Zzz asleep,
"Downed" with a yellow edge when down or knocked out, a see-through red fill rising as they are hurt, and a black and white
picture once dead (the dead stay in the bar). **While a drag is held** the zone or rectangle shows its width and depth on
the middle of two sides and its cells in the middle; a line or room of walls shows how many. **An upper floor can be
planned before its walls**: builders leave the plan until a wall, column or door within the roof reach (RimWorld's 6.9 m,
six cells) holds it up, and roofs and floors still cave in when their last support is destroyed. **A slung or holstered
gun stays put during any work** (felling with fists, pulling plants, building), even on the body you play.

Free hand in first person, grabbing items, and arms that no longer look jointed (sneed, 2026-12-04; Unreal, Blender art
step; `free-hand.md`, `makehuman.md` "Twist bones", decision 0013): **J now looks through your own eyes** (the head is
folded away, the body faces where you look; the second exception to third person only). **Left click grabs and the next
click lets go**, so what you hold stays held while you walk: physics things as before, and now **items lying on the
ground** (steel, meals, parts) through the sim's own pick-up, drawn in your palm and put down on the cell under your hand.
**The jointed arms**: the bodies had no twist bones, so every turned wrist twisted the skin at one ring and every rolled
upper arm sheared the shoulder (in rifle holds, J reaches and plain clips alike). Every body and garment now has upper-arm
and forearm twist bones, weighted evenly along the limb, and a new animation step spreads each limb's roll over them
after all animation and aiming. The creator-bodies and garments art steps rebuild the bodies.
The planet past the map's edge (sneed, 2026-12-04; sim, Unreal; `outer-land.md`): **the grey void round the map is
gone**. The land goes on to the horizon: right at the edge it is the map's own ground, then it fades into land made from
the world tile and its neighbours (their height, hills, rain, sea and temperature) and the seed, with rolling ground,
hill ranges and mountains further out, snow on high peaks, beaches and sea where the world has a coast, rivers and lakes
that run on past the edge, and the planet's curve dropping it away. **Trees, bushes, grass and rocks like those at the
map's edge** grow out to 1.5 km. The land is drawn round the camera, finest next to it and coarser with distance, so it
follows you wherever you go (walking, driving or flying out later). A pale line marks the map's edge in the overseer
view. Building, events and the colony stay on the map. `Horizon.Enable 0` turns it off. Smoke test `horizon`. A river
crossing the edge at a slant now runs on as a river (it used to stop after a few metres as a short lake, leaving a
dry channel), dry banks beside the water no longer dip below it, and a river climbs with the land instead of cutting a trench
through the far hills. The water past the edge is now drawn with its depth, as the map's water is, and the river past the edge is
deep enough to show as water (it was a few centimetres deep, so it looked like a dry channel), also from far away.

Hair that never snaps, an Elden Ring lock-on roll, one landing per jump, no disc under severed heads, no hair shadow
patch (sneed, 2026-12-04; sim, Unreal, data; `lock-on.md`, `hair-physics.md`): **hair was being snapped back to its
rest shape** on purpose whenever the body turned fast, a hand swung near the head or a frame hitched, so every roll,
jump and attack reset it. Now it is never reset (except a real stall of half a second): on a very fast spin the hair
only takes less of the spin, and it swings and settles on its own. **A locked-on roll faces the target the whole
time**: it plays a dodge clip for its way (back, left, right, forward roll) instead of rolling the body round and
swinging back after, and the camera follows the body without turning by itself (PC: facing 1.1 degrees off at most,
camera 0). **The second landing after a jump** was the landing clip started at its feet touching while its real impact
(knees taking the weight) comes 0.4 s later: the body landed, stood, then crouched again. A standing landing now starts at that impact,
found from the clip's hips. **The disc under severed heads** was the head's cap: it hung down below all the neck's skin
as a tall cream band and followed the shoulders' skin out as a plate with fins; the head is now cut halfway up the neck (the
body still at its root, so the lower neck is destroyed) with a flush, neck-wide cap.
**The dark patch over one pawn's chest and groin** was her long hair's shadow, traced through the hair as grainy speckles;
hair no longer shadows the body (it keeps its own self-shadow).

Saved blueprints and hotkeys (sneed, 2026-12-05; sim, Unreal; `blueprints.md`): **a new Blueprint tab** after Storage.
Set blueprint, drag over walls, doors, furniture and floors (built or planned), press Enter and name it: it is saved as
a file outside the save games, so every game has it. Up to 25 saved ones show as buttons bottom left; pick one, R turns
it, click to paste it as plans. **A selected thing's order keys win** over the Build menu's letters (C cancels a
selected plan even with the Structure tiles open), and **dragging a zone or building no longer drops the selection**.

MetaHuman face shapes, proof (sneed, 2026-12-04; tools, data, Unreal; `faces-mocap.md` "MetaHuman face shapes"): a third
tick box on the character screen, **METAHUMAN FACE SHAPES** (off by default, works with MetaHuman eyes and expressions):
the face moves with MetaHuman's own shapes for ARKit's 52 curves (51; mouth-close keeps the old one), copied onto our own
MakeHuman head from MetaHuman's face rig (Epic's Ada DNA file, wrapped in the cloud by `tools/makehuman/mh_faceshapes.py`),
built as `Face_MH_<curve>` morphs on both creator bases. Smoke `newgame` shoots six faces (woman, man, tiny, huge, old,
dark) with the old and the new shapes. Waiting on sneed's test before any second pass.

Melee stamina (sneed, 2026-12-04; `SoulsRules.json`): a light (quick) attack now costs 20 stamina and a heavy (strong) one
30 (was 10 and 20); fighters also never learn a "nobody's target" pawn (the Debug battle's you) as an enemy from a blow.

Out past the edge (sneed, 2026-12-04; sim, data, Unreal; `outland.md`): **the land round the home map can be walked**.
The player's colonist walks, runs or sprints straight across the map's edge onto the land past it (the same land the
horizon draws, from one generator the Sim owns), up to 3 km out; trees there are solid and water over 1.1 m deep can't
be waded; a flying drone or gunship's ground out there is that land. **Right-click the land past the edge with colonists
selected** (drafted or not) and they walk out to it and wait there; right-click the map and they come back to that spot.
A colonist left out there (you let go of them, or a game was loaded) walks home by itself, and one standing out there
walks home when hungry or tired. Work, building, fights and events stay on the home map. Footsteps and rain work out
there and the overseer camera can follow out. Smoke test `outland`. Next: shuttle and vehicle flights over the planet,
then caravans walking the land.

Mech ragdoll wrecks, strikes timed to the hit, flinches, breacher reach (sneed, 2026-12-04; sim, data, Unreal art step;
`monsters.md` "Ragdoll wrecks", "Strikes"): **a killed war machine falls as a real physics ragdoll** onto the ground, limp
from where death caught it, with some limbs blown off, then lies still (it sleeps once settled; shots knock it about), solid
in the sim, and X still carries it. **Strikes land on the hit**: the reaper's slash used to finish before the damage came, so
it seemed to stare; now every machine's strike clip winds up over the swing and its blow lands exactly as the sim's hit does,
and the reaper slashes with the blade it is hitting with. **Every machine flinches** when struck. **The breacher can
finally hit**: its wide body stopped it short of its claws' reach. New smoke `mechs`.

Zones and clicking (sneed, 2026-12-04; Unreal; `orders.md` "Zone settings"): **zones are nearly see-through** (about 90%)
with a mild dim outline, and show in full colour only when selected. **A plain click now picks a zone**, menu or not, and
**clicking the same spot again goes round what is there**: people and animals, then other things, then the zone, then
plans, then the tile, then back round. Gun range: **two targets in each group come dressed**, one in marine armour and
helmet, one in a shirt, trousers and leather jacket. The F10 menu has no title any more, just its options.

Photographed impact dust, zeushammer sledgehammer slam, no upside-down hammer (sneed, 2026-12-04; data, Unreal;
`fights.md` "Impact", `souls-combat.md` "The zeushammer"): **every bullet, arrow and blow that hits the world throws up
photographed dust in the colour of what it hit** (soil brown, sand pale, mud dark, stone grey powder, wood light splinter
dust, metal a faint puff with sparks, water white spray), as a jet, a spray of grit clumps and a drifting haze; the white
box chips are gone everywhere (ground, walls, trees, machines, the hammer's slam). **The zeushammer's strong attack is a
two-handed sledgehammer slam** (the great sword's downward slash) with the face landing flat in front, not the old
one-handed axe chop. **At the downed the hammer no longer flips upside down mid-swing** (the aim correction only turns a
weapon already pointing near the body). Smoke `finishers` has `finisher_zeushammer` and `zeus_slam`; any smoke test takes
`-SmokePhases=a+b` to run only those phases.

Batch 19: a quad bike you can roll, the remnant seraph, two hive insects and real spark, arc and plasma effects (sneed,
2026-12-04; sim, data, Unreal, art steps codex-models / codex-fx / animal-art; `vehicles.md`, `monsters.md` "Remnant
seraph" and "Hive insects", `blast-draw.md` "Codex effects", `codex-models.md` batch 19): **the quad bike** (Codex) is
ridden with F and WASD, Shift boosts. It drives along the ground and steers like a car. Yank it round hard at speed and
it **rolls over and throws you** (knocked down, bruised past 4 m/s). F on an overturned bike tips it back onto its
wheels. **The remnant seraph** (Codex) is a white floating sphere with a scope that turns all the way round and fires
pulse lasers. Its **magnetic field** is up 8 s in every 20 and turns 60% of shots from outside 2 m aside, with a
shimmering bubble and blue arcs. **The razorwing and the ravager** (Neon high, original designs) are flying and ground
hive insects. Each hive's insects wear one of six chitin colours, and on death their limbs and wings fly off in yellow
ichor. **Effects:** spark showers on every machine hit, electric arcs, plasma bursts where charge bolts land, and
lightning bolts in thunderstorms (psychic distortion is made, for later). 18 more RimWorld things (war-cluster
buildings, cryptosleep casket, chemreactor, lightball, loudspeaker, bongs, reliquary, slab bed and more) build and draw.
Pila throw and one-handed quick strings (sneed, 2026-12-04; sim, data, Unreal; `bows.md` "The pila", `souls-combat.md`
"One-handed quick strings"): **the pila is thrown with a real overhead throw** (raised over the shoulder and aimed, then
let fly) and flies as a heavy javelin with a short range. **Half the time it lodges in what it hits for 5 s, then falls
out**; otherwise it glances off and breaks like an arrow. **Three pilas ride on the thrower's back**; after each throw the
next is drawn off the back, and the back stock fills up again. **One-handed weapons (with or without a shield) now swing a
3-blow quick string**, a little faster than the two-handed one, stepping into each blow, plus a **strong diagonal swipe**
(held, it charges). No arm pop any more when a swing cuts a stagger or flinch short. PC smoke `-GunRangeOnly=pila` and the
duel recorder pass.

Artificial arms and legs (sneed, 2026-12-04; sim, data, Codex models, Blender art step garments-fit, Unreal;
`artificial-limbs.md`): **five tiers of arm and leg**: wooden (peg leg, wooden arm) works at 50%, prosthetic 90%,
mechanical 100%, bionic 120%, archotech 150%. Mechanical, bionic and archotech take 20% less damage and use less stamina;
wooden and prosthetic use more. **A doctor treating a colonist fits a free peg leg or wooden arm** on any missing limb
(quick, never fails); better ones are fitted by bill. **An artificial limb is never cut off on a living pawn**: it breaks at
the top and stays on at 0 hp, a broken arm hangs and swings, a broken leg drags, and anyone who can craft mends it where
the owner stands (no surgery). Hits on one make no blood, and metal ones throw sparks. It is lost only when the pawn dies
or surgery takes it off. **All ten limbs have Codex models** (Sol 6.2 high), fitted by Blender to every body shape so they
sit snugly over the shoulder or hip with no stump gore: wooden, prosthetic and mechanical limbs replace the drawn limb,
while bionic (plates and notches) and archotech (fine glowing wires) keep the old limb's look. Material costs come later.

Real people in the battle, armour you can see, and the computer's fighters by skill (sneed, 2026-12-04; sim, data, Unreal;
`battlefield.md` "Drawn as real people", `real-time-combat.md` "Skill tiers"): **the battle's fighters were orange
mannequins**: only people from the character screen had a person's body, so raiders (and traders and wanderers everywhere)
showed no clothes, armour or bare skin. Now every random person is drawn as the creator's random person, the same one each
time, so half the battle is naked and the rest in their gear. **Marine, recon and cataphract armour show** as cargo
trousers, jacket and tactical vest in the armour's colour (green, dark slate, steel), the flak jacket as jacket and vest,
helmets on the head. **Melee AI by skill**: 1-4 charge and never dodge, 5-8 roll straight back at least once every 30 s,
9-12 roll aside at least 3 times and fight smarter (footwork, back off when hurt, sidestep a gun aimed at them), 13-16 and
17+ move best and are hardest to hit; 1-8 charge without self-preservation. **Shooting by skill**: the computer's shooters
hit a standing man 33%, 50%, 66%, 80% or every time at 1-4, 5-8, 9-12, 13-16 and 17+.

Centroid core, checkerboard fire and bows (sneed, 2026-12-04; sim, data, Unreal, tools; `monsters.md` "Wrecks", `bows.md`,
`setup/update.md`): **hauling a dead centroid now carries only its top head piece** (the turret dome with its minigun, a
machine rig's new `core`); the body behind comes off and stays where it lay, and whatever is carried rides with its
front 20 cm behind your back instead of inside your chest. **The grey checkerboard fire** was a game started while an update
was still baking the flame pictures (the update-and-play click said "close it first" and offered to play anyway): a click
now waits for a running update to finish. **Bows are undrawn until you hold the left button**: aiming raises the bow and
sets the fingers on the string; holding draws it back to the cheek; letting go looses; **R** (or a dive, sprint or switch)
lets the string down slowly without a shot. **Aiming up or down leans the whole upper body and bow** smoothly with the
aim. **Arrows fly where the crosshair is**: a crosshair just past a near target used to land on the far ground or the sky,
and the arrow was lobbed up to 45 degrees at it; now a point past the bow's range gets a straight shot that drops on its
way, a point in range is hit exactly at any draw, and a short draw still flies fairly fast (half a draw, 3/4 speed).

Work tab, building into walls and faction emblems (sneed, 2026-12-04; sim, data, Unreal; `ui-layout.md` "Work",
`construction.md` "Building into a wall"): **the Work tab's squares are all the same size**, with the work names in two
staggered rows over the columns so everything fits, a **row of painted work icons** (hunter, cook, grower...) under the
last colonist, **flames for passions** (small for a passion, big for a burning one), a **coloured tooltip** with the
work, its priority, the skills it uses, the colonist's average and passion and what the work does, and **Alt** switching
the squares to each colonist's skill level (back to priorities when the tab is reopened). **Clicking a wall** closes any
open side window and shows big tiles bottom left: Build copy, door, autodoor, cooler, vent and window; a fence shows the
fence gate; any building shows Build copy. **Coolers and vents can now replace a wall** (as in RimWorld) and **a gate can
replace a stretch of fence**, turning to run along it. **Every faction has a painted emblem** (three variants each, the
one used is fixed per game) in the Factions window. 20 work icons, the flames, cooler/vent/copy icons and 37 emblems were
painted with ChatGPT (`assets/ui/icons/sheets.json`).
Updated 2026-12-04.

Item tooltips like World of Warcraft (sneed, 2026-12-04; sim, Unreal; `item-tooltips.md`): **hovering a weapon, piece of
gear or item** in the inventory window (worn, carried weapons, bag, within reach), or the selected thing's name, shows its
name in its **quality's colour** (awful grey, poor/normal white, good green, excellent blue, masterwork purple, legendary
orange), then white facts (one/two-hand and slot, damage range and speed or damage per shot, range and accuracy, damage
per second, armour %s, insulation, beauty and comfort for furniture and art, durability, weight), **green equip and use
effects** and fitted gun parts, and its **value in silver** (market value with stuff and quality, not a trader's price).
Inventory boxes of good quality or better are edged in their quality's colour. Built furniture with a quality now sends
it to Unreal too (it was art only).

Skyrider seat and controls, drone minigun, crosshairs, jump pack on K (sneed, 2026-12-03; sim, data, Unreal;
`aircraft.md` "The seat", "Crosshairs"). PC compile and smoke `aircraft` pass. **You sit astride the skyrider**: hips on the saddle, feet on the foot
pads either side, hands on the grips, leaning forward to them, fitted to any body size by one seat system any straddled
seat can use (a machine's `rider` anchors). The hand weapon is holstered while riding and the rider plays no shooting
clip. **Flying**: WASD moves the drone along its own nose (the mouse only looks round), Z up, X down, Shift boosts;
**hold right mouse to steer**: the nose turns to where you look and tips up or down with it, which is also the aim; let
go and it levels out like a quadcopter, keeping its heading. **E gets off** (F still does). **Its gun is now a
minigun**: winds up, then a steady 15 shots a second that spread as the barrels heat. **Crosshairs match the weapon**
(pistol ring, rifle ticks, sniper lines, shotgun ring, spray brackets that open while firing, launcher and bow drop
marks); riding, the crosshair sits exactly on the drone gun's line with a ring as wide as its spread. **Jump pack: K**
bursts to the crosshair from the ground or the air (T only jumps now; it read as a roll), and a tank holds **20
bursts**. Gun range: **Shift+K** brings a kestrel; new targets moved from K to Home, the battle scene's new battle to End.

Realistic fire, mech wrecks, machine muzzle flashes and the scorcher's napalm stream (sneed, 2026-12-03; sim, data,
Unreal art step; `blast-draw.md` "Simulated fire", `monsters.md` "Wrecks"): **fire is now a real fire simulation**: a 3D
gas solver (the same kind as Niagara Fluids and EmberGen: rising hot gas, swirls, fuel burning into soot) is run once by the
blast art step and baked into the flame and fireball pictures, so burning ground, molotov pools, burning bodies, campfires
and explosions show real licking flames glowing white-yellow to orange to dark red. Unreal's live gas simulation (NiagaraFluids) is wired
in for the nearest blasts but off until its template is tuned (it drew a box). **Dead machines are wrecks**: they blow apart (about half their
limbs thrown off as real pieces, with sparks and small bursts), topple and drop until they lie on the ground, and are solid:
nobody walks through them (living machines are now as wide as their models too). **X carries a wreck's chassis on your
back** like a downed person (shredding or rebuilding it later is in BACKLOG). Parts knocked off a machine while it fights now
fly off as real pieces with a small burst, and loose plates land instead of falling through the ground. **Every war
machine's shot has a big muzzle flash; the scorcher sprays a sustained arcing stream of burning gel** that splashes into
burning pools. The breacher is being remade on Neon high (more detailed).

Relationships, harems, libido, self-lovin and kisses (sneed, 2026-12-04; sim, data, Unreal; `lovin.md` "Harems",
"Libido" and "Kisses", `mood.md` "Tooltips"): **men love women only; women love men and, less often, women** (more so when
women outnumber men; gay, bisexual and asexual are out for now). **A man can take many women** (lovers and wives) without
it being cheating; each harem woman's lovin, wedding and wedding party moods and lovin opinion count half, and while her man
has had lovin with another wife since her last turn she has **harem jealousy** (-2). **The man takes his women in turn, one a
night** in his double bed (the beds swap; the others sleep in his room, which counts as a bedroom), skipping anyone away.
Harem women can love each other too. **New Libido bar**: fills in 3 days, lovin lowers it 40% (20% in a harem), at 0% no lovin,
women want it over 40%, a harem's man over 20%; full is **Sexually Frustrated** (-2). A single colonist over 50% at bedtime
has **self-lovin**, alone under the covers for 45 seconds. Lovin stays abstract (under the covers, a small heart now shows
over them). **Daytime kisses**: partners near each other walk over, step close, face each other and kiss (Mixamo Kiss clips);
each upper body leans by a closed loop on the drawn heads so any two heights meet. **Mood lines have tooltips** (the new
moods have funny ones).

Shot pawns no longer fling an arm out, blast damage numbers, scorch marks on the ground, you in the battle, capture and
rescue (sneed, 2026-12-03; sim, Unreal; `body-health.md` "Patching" and "Damage numbers", `blast-draw.md`,
`battlefield.md` "You in the battle", `pawn-carry.md` "Capture and rescue"): **the arm thrown out to the side after a
hit was the patching pose**: a pawn that bleeds and has no enemy near patches itself a moment after the hit, and its arm
was turned by set angles meant for an arm hanging straight down, which threw a head-shot pawn's arm straight out. The
hand now reaches for the wound itself (temple, belly, the hurt arm or thigh). **Your rockets, shells and grenades show
damage numbers over everyone they hurt.** **Scorch marks lie on the ground**: they were put on whatever a downward
trace met first (a plant top, a sandbag, a wall) or 30 cm under a rocket that burst on someone's head, 2 m up; now
always on the map's ground, tilted along hills. **Debug > Battle** now puts you in it as the gun range's player at the
south edge with the range's rack, a jump pack and grenades; no fighter of either side goes for you, but strays hit.
**Y Capture / U Rescue**: right over a downed person and facing them, the key and word float over them, and the key
lifts them onto your back (X sets them down, as before).
Creator body, hair, faces and mugshots (sneed, 2026-12-03; Blender art steps creator-bodies and hair-grow, Unreal;
`makehuman.md` "Thick lips, innie at large sizes, the armpit", `hair-physics.md` "Fringes above the eyes",
`faces-mocap.md` "Angry and the viewer", `ui-layout.md` "Colonists"): **no more hole at the armpit** (the title screen's
woman showed the room through the back of her armpit: a tank top's side hid the arm skin next to it). **Angry** is a
fierce look again, not a caveman's (brows less far down, no rolled lips or jutting jaw), the fight face too; the
expression viewer lists only the made expressions, not the talking captured ones. **Fringes end above the brows** and
stand off the forehead (Long with bangs, Bob with bangs and the other imported styles hung over the eyes and into the
forehead). **The scalp no longer shows between clumps** (Long clumped): imported styles now get the undercoat the grown
ones have. **Innie at the largest genital size** keeps the inner lips tucked (a corrective morph), and a new **Thick lips**
toggle beside Outie and Innie gives fuller outer lips that jiggle, with any vulva. **Mugshots stay put**: a picture is
taken again only when the look, clothes, hidden gear or a limb changes (it was redone whenever anyone arrived, left or
died), and kept pictures are head up and straight ahead (Hawk's looked down at her sowing).
Torso burst blood stays, rifles out of the body, tech shotgun kick (sneed, 2026-12-03; data, sound, Unreal; `blood.md`
"Blood lands on the ground the sim draws", `weapon-hold.md` "Carried under the arm", `aiming.md` "The tech shotgun"):
**a burst torso now leaves its puddle and spatter on the ground** (third time asked). The open ground has no collision, so
the blood code's "where is the ground below" answer was 1.5 m under the body: the puddle went under the earth and the
spray flew on into it, so blood showed for a moment in the air and was gone. It now uses the map's own ground height, so
every hit's blood lands where it should on bare earth too, not only by walls. **Rifles and shotguns at the ready sit
further back under the right arm**, the butt between the arm and the ribs, and every gun's real shape is now tested
against the body as drawn (ribcage and breasts) and moved out until no part is inside, whatever the gun or body; the
left elbow tucks in against the side. **Every gun visibly kicks when it fires** (back into the shoulder and muzzle up,
drawn only, aim unchanged), hardest by far on the tech shotgun, whose shot is now a magnetic railgun spray. **A shotgun
hit now sounds the bang and one flesh hit**: each pellet played its own flesh sound at once, which drowned the shot.

Zeushammer face slam, settling blows, two-handers in the fist, lock-on with guns, real bows (sneed, 2026-12-03; sim,
data, Unreal; `souls-combat.md`, `weapon-hold.md`, `lock-on.md`, `bows.md`): **the zeushammer's strong attack lands on
its flat face** like a sledgehammer (the face leads the whole swing, the haft slopes up to the hands), not its top end.
**No snap back after the last blow of a string**: every attack, any weapon, now fades out slowly while its clip plays on
through the follow-through. **Two-handers at rest are really in the hand**: the weapon rides in the rest stance's own fist.
**Locked on with a gun you face the target**: running away is a backpedal; unlocked, a hip shot behind you waits while
the body turns round to it. **Bows**: press to nock and draw (0.7 s, faster with attack speed), let go to loose; the time
held sets the power (a full draw at 1 s, half a draw throws the arrow at half the speed with a quarter of the energy);
the string hand comes back to the right cheek, not over the head; arrows fly at real speeds (45 to 58 m/s) along a
visible arc under gravity; **arrows stay in bodies** 1 to 5 inches deep by how much armour stopped them, fall out after
60 s and go 60 s later, and snap off when the body carries them into a tree or wall.

Clean seams on clothes (sneed, 2026-12-03; Unreal art step; `clothes-draw.md` "Clean seams"): **the pale lines on the
women's tank top are gone** (a U under the bust and lines down both sides). Clothes that have a women's and a men's
version shared one set of texture names, so the men's textures, made second, replaced the women's: her tank top (and
tee, jeans, trousers, uniform jacket and tactical vest) wore the man's texture laid over her own pattern pieces. Each
body now has its own. Clothes also no longer go see-through at their seams from a distance, and the empty space
between the pattern pieces in a texture is filled with the cloth's colour so it never bleeds into the seams. Dark
cloth takes its colour properly too: the tank top's body came out nearly black and shiny while its thin trim took the
full colour, a pale stripe along the hem. So clothes now show their real colours, a little lighter than before for
dark fabrics, and the title screen's tank top is the pearl it was meant to be (it came out charcoal).

Colony menus and orders (sneed, 2026-12-03; sim, data, Unreal; `ui-layout.md`, `build-menu.md`, `jobs.md` "Work here",
`construction.md` "Repair"): **F10 opens a game menu in the middle of the screen** (it pauses and puts the speed back:
Save, Load, Settings, Keys, Developer options, Main menu goes back to the title); the bottom right Menu button is gone.
**Build tiles: right click lists every material, wood always**, and the pick is remembered; wood floor and stone tiles
are one Floor tile. **A selected building has Cancel (C) for plans, Deconstruct (X) and Repair (R) toggles** and a
small icon after its name; builders now repair damaged buildings at RimWorld's pace unless R switched it off, and
**M moves furniture, benches and machines**: pick the new place and a builder takes it up and puts it down there.
**Right click on work with undrafted colonists selected: they keep at that work there** (12 m round the click, or the
whole growing zone; hauling takes the clicked kind first) until it is done. Building sounds by kind (wood, steel,
stone, wiring, furniture, earthworks) and plant cutting by size. Cargo pods fall visibly 10-70% of the way out from
the middle, and a letter click puts the camera there at once. Doors take their wall's material. Errors show big above
the bottom right. Work tab cells centred; floor plans no longer flicker on levelled earth. Still to do:
ChatGPT icons for crops and buildings, new recordings for the work sounds; not yet compiled on the PC.

Clothes sit on the shoulders, zeushammer ground slam, corpses break up, fighting machines (sneed, 2026-12-03; sim,
data, sound, Unreal; `clothes-draw.md` "Sitting on the shoulders", `souls-combat.md` "Corpses always take the blow",
`monsters.md` "Fighting machines"): **tops no longer float over the shoulders and chest** on any body, the title screen
too: the 1.5 cm a top was pushed out to go over trousers is now only round the waist and hips, pushed straight out
from the body so the garment's seams no longer open into lines of skin. **The zeushammer's strong
attack is an overhead pull back and a slam straight down into the ground in front**: the head goes into the ground, which
bursts in dust, grit and electricity with a thump that shakes the camera. **A blow at a corpse always lands** (it was
passing over bodies lying flat, or past them after a leap) and is spread over its parts, so the hammer takes a corpse
apart limb by limb, then bursts it. **Machines**: no blood; bullets throw bright sparks and ping off as steel, blades
screech a fan of sparks along the cut, clubs and hammers clang with a heavy burst, and the machine rocks with each hit;
armour plates come flying off as parts are lost (more parts to lose on the trooper, reaper, breacher, scorcher and
borer); badly hurt they spit sparks and smoke and their stride stutters; they break down in a shower of sparks, arcs,
smoke and plates when they die; their clips now blend instead of snapping, and a standing machine turns its whole body
to face what it fights, stepping round.

Jump pack, kestrel gunship, ridable skyrider drone, batch 18 (sneed, 2026-12-03; sim, data, Neon and Codex models,
Unreal; `aircraft.md`, `codex-models.md` "Batch 18"): **the jump pack** (RimWorld's: 23.9 m range, 100 chemfuel for five
jumps) is worn on the back; T jumps, **T again in the air bursts to the crosshair** with blue flames and a roar, arcing
over walls, and it refuels from chemfuel in your bag. **Flying machines**, a new sim system: they spool their fans, lift
straight up, fold the gear, tilt the fan rings forward and fly on the wing (banking into turns, slowing to pivot for a
sharp one), and come back to hover over the pad, lower the gear and settle. **The kestrel gunship** (original design,
13.5 m, autocannon chin turret and rockets) patrols an area, makes gun runs on enemies and breaks away; it can be shot
down and crashes in a blast. **The skyrider drone** is ridden: F gets on, WASD flies along the view, Space up, C down,
sprint boosts, left mouse fires its front turret, F lands and gets off. Gun range: P a skyrider, Shift+P our kestrel on
patrol, Ctrl+P a hostile one; the player starts with a jump pack and 300 chemfuel. Plus 19 RimWorld things the game
lacked (gene vat and lab machines, deathrest casket, subcore scanners, vanometric power cell, holding platform, lectern,
pew, skullspike, darktorch, hemogen pack, psychic lances, power beam targeter, advanced helmet), modelled on Codex.

Combat AI follow-ups from the 30 against 30 battle (sneed, 2026-12-03; sim, data; `team-play.md` "Holding the line,
flushing, last stands"): **gunmen now stay behind their cover when the enemy is a whole line**: they only close in on an
enemy that is on its own. Before, every gun going quiet between bursts, or one hurt enemy, sent them out: half of each
side's gunmen left the sandbags in the first 13 s. **Grenadiers flush enemies out of cover**: a lone enemy dug in behind
sandbags, or one they have been working round for 10 s, gets a grenade even when they could still shoot it. **Cornered
raiders make a last stand**: they never back off again, and without a gun they charge with fists. **The last fighters
left hunt each other down** instead of standing about out of sight of each other for ever. The battle's pirates now
bring four grenadiers with frag grenades.

Battle scene, free hand grabbing, item pictures in the colony creator (sneed, 2026-12-03; sim, data, Unreal;
`battlefield.md`, `free-hand.md`): **Debug > "Battle, 30 against 30"**: two hostile raiding factions (pirates and a
savage clan) land at either end of a 160 m field with two staggered sandbag lines each, steel barricades and four
ruined stone houses between them, then advance on each other and fight it out with the normal raid AI (cover, morale,
falling back and routing). Every fighter is a normal raider made on the spot: half naked, half in mixed gear from
clothes and dusters up to flak, recon, marine and cataphract armour, and no two on a side carry the same weapon (21
guns, 13 melee weapons). A live score shows standing, downed, dead and fleeing per side; K starts a new battle. The
whole game's rules apply as usual. **Free hand mode (J) is now real**: it was never built before (the key only existed).
In third person J puts one hand on the mouse; the arm solver reaches for where you point, the wheel reaches further or
closer, the hand rests on what it touches (skin squishes), left mouse closes it and takes hold of anything loose with
physics (gibs, severed limbs, a ragdolled body's arm, cases, up to 40 kg): it hangs from the hand, swings and is thrown
when you let go. Right mouse held looks around. **Every item now has a picture**: the colony creator's cargo pack list
and a new "Landing with" row on the character screen show each starting item as a tile (picture, count, name), and the
storage tab shows the picture in each row (the picture studio now has its own lights and exposure, so they no longer
come out white on the title screen). **The colony creator takes the in-game HUD's look** from a ChatGPT review of both
sets of screenshots: the HUD's glass and colours, sentence case, taller buttons with jade hover outlines, the steps as
tabs in the footer (`new-game.md` "One format").

Clothes fit every body, softer arm jiggle, weapon grips, no ray tracing warning (sneed, 2026-12-02; MakeHuman tools,
Unreal, config; `clothes-draw.md` "Bending with the skin", `soft-body.md` "Limbs ride their bone", `weapon-hold.md`):
**clothes now bend exactly as the skin under them on every body type** (petite, heavy, muscled, any slider mix) and in any
pose: each garment point near the body takes the skin's own bone weights, so a tank top no longer floats over the
shoulders once the arms come down. **Arm and thigh jiggle rides the bone**: the flesh no longer trails every swing (the
whole upper arm bent like a noodle); now about a centimetre of soft wobble when you stop, land or get hit. **The red "ray
tracing geometry memory" line is gone** (2 GB pool for the 16 GB card, the engine's on-screen ray tracing warnings off).
Merged in from the stalled weapon grip thread: **the axe and warhammer are held the right way round**, **rifle stocks sit
under the armpit** instead of inside the body, **shirts cover large breasts** and **tops reach over trousers**.

Bows that really draw, gun range machine crash, shot arm twist (sneed, 2026-12-02; data, Codex model prep, Unreal;
`bows.md`): **bows now nock, draw and loose**: the string is two pieces that bend to the nock, the archer pulls the string
back to the face with the drawing hand (the longbow pack's aim clip), the arrow rides on the string, and on the shot the
string snaps straight and shivers while the arrow flies from the bow itself; the next arrow is taken from behind and laid
on the string. Hold left mouse to draw, let go to loose. The bow models' string and arrow now import as their own parts.
**Spawning machines in the gun range (M) or entering it with machines no longer crashes.** **A shot pawn's arms no longer
swing into the body**: under a hit react the upper arms keep pointing as they were while the chest reels.

Melee chasers run down a backpedalling player, tech shotgun tuning (sneed, 2026-12-02; sim, data, sound;
`souls-combat.md` "Running lunges", `aiming.md` "The tech shotgun"): **enemies with melee weapons or fists now keep running
into you when you back off with a gun** and hit you with running lunges instead of running up, stopping and winding up.
You backpedal at a full run (6.4 m/s); before, chasers only ran at you (never sprinted, as their target spot trailed behind
you), their lunge was capped at 6 m/s, and inside reach they stopped for a standing blow: in the test a player backing
off with a rifle from 8 m took no blows in 20 s. Now they sprint after you, run straight at where you are about to be, the
lunge goes up to 2.5 m/s faster than you (at most 10 m/s) and keeps pace with you to the blow, and they run straight on
after it: 4 to 9 blows in 20 s with every weapon kind and fists, never standing still. **Tech shotgun**: no more hum while
holding a full charge, a heavier, magnetic charge-up sound, the buckshot spread a bit wider (pellet slope 0.13 to 0.16),
and a full charge does 2x a regular shot (was 2.5x).

Two more remnants, bullets you can see, seven new buildings (sneed, 2026-12-02; sim, data, Unreal, Neon and Codex models;
`monsters.md` "Remnant borer", "Remnant breacher", `codex-models.md` "Batch 17"): **the remnant borer** (RimWorld's
termite), a squat armoured four-legger whose **thump cannon lobs concussion shells that wreck walls** (a new thump damage:
30x to walls, 15x to other solid buildings, weak against people), and **the remnant breacher** (the tunneler), a 2.5 m
mining brute that walks through gunfire on 80% armour and **tears people apart with two drill claws**. Both are rigged
and animated (Neon), lose parts as they are hurt, join remnant clusters and stand in the gun range's M group. **Every gun
now fires a real projectile model** instead of the yellow box tracer: rifle, pistol and sniper tracers, buckshot pellets,
blue charge bolts, the long cyan charge-lance spear (it replaces the instant beam), the heavy blaster's magenta plasma
blob, needles, uranium and tech-shotgun slugs, autocannon, thump and 40 mm launcher shells; their light is drawn
additive (a new glow material), so it reads at noon and at night and fades softly. **Seven new buildings** (Codex): grave,
mech gestator, subcore encoder, band node, toxifier generator (makes 1400 W), wastepack atomizer, sleep accelerator
(their special uses are not simulated yet).

Torso explosions in five chunks (sneed, 2026-12-02; Unreal only; `body-health.md` "Organs, guts and torso slabs"): **a
bursting torso now comes apart in five big chunks**: the pelvis, three bands of belly and the upper chest with the
breasts, each made of the body's own skin and clothes, and **every torn edge shows a realistic cross-section**: skin, fat,
the muscle wall, the spine with its cord, the aorta, ribs and lung in the chest, coils of gut in the belly. **One of each
organ** (heart, lung, liver, stomach, spleen, kidney; no loose spine, ribs or fat lumps, and the small scraps are far
smaller so nothing reads as a second organ) and **eight ropes of intestine** instead of four. **An explosion only adds
blood now**: the blood cap used to delete the oldest stains first, so a burst's hundreds of splats wiped the blood
already on the ground; now hidden and tiny spatter goes first and the cap is 1600.

Two-handed swings slowed and flowing, heavy slams, no weapon block (sneed, 2026-12-02; sim, data, Unreal;
`souls-combat.md` "Two-handed light strings"): **two-handed light attacks play at the animations' own pace** (they were
about 1.7x) and **each blow plays its whole follow-through before the next starts**, so string 1 is one unbroken
three-cut combo; a blow from another animation flows in over an extra 0.2 s. **Heavies take twice as long as a light
blow**: the zeushammer leaps into a huge overhead slam into the ground, swords and axes a big stepping spin. **No melee
weapon is held up to block any more** (player or AI); shields and the bare-fist guard stay.

Innie, anus pigment, trimmed natural pubic hair (sneed, 2026-12-02; the creator's Blender build and the skin material):
**the innie vulva is now a smooth closed slit** with no inner lips or hood showing (`mh_common.innie_positions`: the outer
lips close in until they meet and everything between them sinks under them; the old version only moved front-facing
skin, so the inner lips, which face sideways and down, never moved). **Every adult pawn has darker skin round the anus**,
on the same "Darker nipples and genitals" slider (`mh_common._anus_weights` in the pigment mask). **The pigment tint
follows the skin**: pinker (mauve-pink) on pale skin, a deeper brown on darker skin. **Women's natural pubic hair is
trimmed along the top** (1.2 cm lower, a little narrower, rounder corners, shorter top hairs) for a cleaner triangle.

Two-handed fast strings, hit reactions by swing, one hand at rest (sneed, 2026-12-01; sim, data, Unreal, Mixamo clips;
`souls-combat.md` "Two-handed light strings", "Hit reactions by swing", `weapon-hold.md` "One hand at rest"): **two-handed
swords, axes and the zeushammer swing light attacks in strings of three**, Witcher 3 style: fast, each blow a big step
forward, a short pause after the third, and **each new string uses different blows** (overhead/backhand/forehand, then
sweep/overhead/low cut, then low sweep/heavy/spin). **Every pawn hit from in front reacts to the kind of blow**: struck from
the left or right, crushed down, knocked up, doubled over, folding over the legs; a poise break staggers by the swing's
direction. **Two-handed melee weapons rest in the dominant hand** when idle and the off hand takes the grip only to attack
or block.

Tech shotgun, remnant scorcher, hunter-killer drone and 12 new models (sneed, 2026-12-01; sim, data, Unreal, Neon and
Codex models, Stable Audio sounds; `aiming.md` "The tech shotgun", `monsters.md` "Remnant scorcher", "Hunter-killer
drone"): **the tech shotgun** (Neon model from sneed's picture): **hold the trigger and it charges for 1.2 s** with
lightning crawling along its cells, the cells glowing brighter and a blue light on the gun, a rising railgun whine, then
**holds the full charge** with an unstable hum as long as you like; let go for **one brutal spray of 12 slugs**, up to
2.5x the damage in a cone half as wide, then a 2.5 s cooldown; a tap fires it uncharged. **The remnant scorcher**, a
four-legged Remnant machine with a mini-flameblaster that walks up and sprays fire (10 flame bursts that set people and
grass alight). **The hunter-killer drone** flies 1.8 m up, hunts its target, beeps and dives in and **blows itself up**
with an IED (the IED trap's blast, the realistic explosion look); shot down, it still goes off where it falls. **12 new
Codex things**: hellcat rifle, toxbomb launcher, ikwa, axe, warhammer, shadecone, psychic foil helmet, mechcommander
helmet, bandolier, jump pack, broadshield pack, mech recharger (their special uses are not simulated yet).

Lugging downed people, events on screen, 500 m maps, reaper and dragoon in the gun range (sneed, 2026-12-01; sim,
data, Unreal; `pawn-carry.md`, `narrator.md` "On screen", `codex-models.md` "Machines in a fight"): **X next to a downed
person lifts them onto your back, back to back**, over 1.4 s (you stand still and bend down, the body rises in a smooth
arc, its wrists hook over your shoulders), then you walk at 60% with them; **X again sets them down** over 1.1 s, into the
bed beside you if there is one (a medical bed for your people, a prison bed for anyone else, who becomes a prisoner),
else on the ground. Only downed people can be lifted; with someone on your back you can't shoot, swing, roll or climb.
**AI rescues and captures** use the same lift and lay times and the same drawing, so a doctor visibly lifts a patient,
carries them and lays them in bed. **Events now show on screen**: a coloured banner across the top, then a tab at the
right edge (hover to read, right-click to dismiss); **L opens the Events window** with the narrator, the colony's wealth
and threat points (what raids are scaled to), adaptation, when the next big threat is due, recent events and a button to
fire any event. **New colonies default to 500 m by 500 m** (choices 256, 500, 1024; it was 512). **The gun range's M**
also puts a **reaper** and a **dragoon** down range; both are armed, shot they turn hostile, and they lose the parts the
sim destroys (blade arms, legs, head) as well as pieces by overall damage.

Executions and the zeushammer rework (sneed, 2026-12-01; sim, data, Unreal, a Neon model, Stable Audio sounds;
`souls-combat.md` "Executions", "The zeushammer"): **a swing that would kill a standing enemy becomes an execution**
(Space Marine style): both bodies lock into their clips (you swing, they sway groggy and are held), the blow always lands
on the head, kills and **knocks the head off**; the camera swings round to the side and closer, the body and head fly
along the swing, a big electric burst and a long hit stop. First on the zeushammer, which is now **a two-handed great
hammer with a huge head** (new Neon model), its own **fast two-handed moveset** (great sword clips: sweep into overhead,
low sweep, big diagonal heavy, leap and jump slams), **a strong attack that never hangs in the air**, new electric
sounds, and **at the downed it steps by the head and smashes it**, the killing smash taking the head off.

MetaHuman-level faces (sneed, 2026-12-01; Unreal, the creator's Blender build; `faces-mocap.md` "The face shapes",
`makehuman.md` "Facial expressions"): **every face now has Apple ARKit's 52 face shapes** (`Face_AK_<curve>`, built on
both creator bases from MakeHuman's free faceunits01 pack, fetched by the `creator-bodies` art step), the standard
MetaHuman and iPhone face capture use. The captured actors' faces play **one to one** instead of squeezed onto
MakeHuman's 34 old units: eye glances, lip rolls and presses, dimples, sneers, cheek squints, jaw sideways. The pain and
angry fight faces, the dead and sleeping faces and the creator's made expressions are rewritten as ARKit curves (FACS
based); wrinkles follow. Bodies built before keep working through the old map.

Rocket launcher hold, torso bursts, walk drift (sneed, 2026-12-01; Unreal and data; `weapon-hold.md` "Rocket launchers at
rest", `body-health.md`): **the triple and doomsday rocket launchers rest up on the shoulder again** (their own ready place,
the pre-arm-clearance one, and the rifles' low-ready slide no longer moves them); rifles keep the arm-clearance fixes. **A
burst torso throws one of each organ** (it threw two rib cages, two kidneys and three fat lumps, plus loose ribs), **a much
bigger splatter** (18 sprays all round, 8 pools) and a **1.8 m blood pool**; a blast's scorch mark, a see-through plane over
the ground, is drawn faint over a burst body so the blood shows through. **Your pawn no longer walks off and snaps back**:
the standing fidget clips (yawn, swatting bugs, wiping sweat) stepped the drawn body about for 4 s in every 45; they no
longer play on the body you control or on anyone fighting or blocking, and their steps never carry a body off its spot.

MetaHuman hair export fixed (2026-12-01; Unreal editor only): the art step `metahuman-hair-export` found none of the 38
MetaHuman grooms because UE 5.8 keeps each one in a folder of its own (`GroomAssets/Hair/<Name>/<Name>`); the ScanSkin
commandlet now looks there first (old flat layout as fallback), so the step and the `hair-grow` after it run again.

Reaper, dragoon and batch 15 (sneed, 2026-12-01; sim, data, Unreal, Codex and Neon models; `docs/design/codex-models.md`
"Batch 15", `monsters.md` "Pounce"): **the remnant reaper (the scyther) pounces**: from 2.5 to 7 m off it springs at its
prey at 12 m/s and strikes as it lands, at most every 6 s, and its strikes take turns (right slash, left slash, double
stab). New Codex models: the **reaper** (blade arms, sprinting digitigrade legs) and the **remnant dragoon** (the pikeman,
renamed: four legs, a needle rifle on a turret that turns all the way round). **20 new things**: cyberscope goggles,
gunlink, visage mask, airwire headset, gas mask, war mask and blindfold (worn over the eyes, beside a hat or helmet, hair
stays), crown, top hat, tribal headdress, AI persona core, techprof subpersona core, neurotrainer, two mech serums,
wastepack, sarcophagus, gibbet cage, neural supercharger and **ship chunks** (two lie near the Crash Landed landing);
Neon made the **biosculpter pod** (animated canopy and emitter arms). Relics turn up in ancient dangers; the hats, masks,
gas mask and cyberscope can be made.

Crouch, sprint stamina, innie, hair on jumpers (sneed, 2026-11-30; Unreal and the creator's Blender build; `gait.md`
"Crouching (C)", `hair-physics.md`): **C now visibly crouches**: the crouched idle standing still, the sample's crouched
walks moving, at walking pace; sprinting stands you up. **The sprint toggle turns off at an empty bar** (and when it
hovered just above it). **New colony > looks: Vulva Outie / Innie** for women (morph `GenitalInnie`, `mh_common.innie_labia`:
inner lips tucked between closed outer lips; the creator art step rebuilds the body). **Long hair no longer puffs over a
jumper's shoulders at rest**: strand hair's collision shapes under clothes move out towards the cloth instead of
fattening all round, at most 4 cm (was 6). This PR also merges five finished branches that never got merged: arm
clearance on every gun (7ey18i), jiggle/gore cut/inventory (guo145), 50 hairstyles/seams/buttocks (kf5jr9), zone panels
and holsters (#506), batch 14 models (lp5uoy).

Zone settings and holsters (sneed, 2026-11-30; Unreal only; `docs/design/orders.md` "Zone settings",
`docs/design/weapon-hold.md` "Holsters"): **click a zone with the Build menu open, or Shift-click it any time**, and its
settings open above the Build menu (or above the bar): a growing zone shows a picture for each crop it can grow, and
hovering one shows its details at the cursor (grow days, yield, skill, fertility, temperatures, research); a stockpile
shows its priority, a search box and every item group with tick boxes and pictures; an animal zone shows breeding. The
zone gets a coloured outline; Delete zone needs a second press. **Carried weapons now ride the body**: rifles, big guns
and two-handed weapons slung across the back (a second one crosses the first), a pistol or one-handed weapon on the right
hip, a second on the left; placed from the body's own bones each frame, held off the back and thighs by the body's build,
armour and the weapon's thickness, so nothing pokes through the head or sinks into the body. New smoke `holsters`.

Machines fight (sneed, 2026-11-30; sim, data, Unreal; `docs/design/codex-models.md` "Machines in a fight"): **machines are
never downed**, they fight until destroyed. The **Centroid sheds legs and its tail segment** as its health falls, with
sparks and smoke. Spawned machines carry their guns, and shots leave the turret. **Gun range**: M (or Debug > "Gun range,
machines") puts two remnant troopers and a centroid down range; shoot one and it fights back with the raid AI.

Downed strikes and the monosword's plasma (sneed, 2026-11-30; sim, data, Unreal and a material step;
`docs/design/souls-combat.md` "Stepping in at the downed", `vanilla-gear.md` "The monosword's plasma"): **every blow at a
downed body or a corpse is struck from one place**: beside the body, square to it, level with its chest (impale) or
middle, the finisher's distance away. The attacker turns to it at once and **its feet step quickly there** over the start
of the wind-up (the clip on the upper body over walking legs), then the whole-body clip strikes from the same stance every
time. The **impale no longer draws the arm by hand** (the jitter and the offset): its clip plays with the sword in the hand
and the blade turns through the chest, aimed at a steadied chest point. **The monosword burns orange in the hands**: a thin
plasma sheath over the blade (material `M_PlasmaSheath3` on a second copy of the blade, made by the `fight-materials` step), its blue edge lines
put out, and a gentle orange-red light along the blade (no shadows, so no lag). No Blender work needed.

Building and work tools (sneed, 2026-11-30; sim, data, Unreal, Codex models; `docs/design/work-tools.md`, `construction.md`
"Doors face their wall", `build-menu.md`, `windows.md`, `building-draw.md`): **doors turn to face their wall** by themselves.
**Diagonal walls**: a Diagonal drag shape and a Diagonal wall tile on Structure, drawn as one smooth slanted wall. **Windows can
be marked on planned walls** and are cut when the wall is done. **Floors are on the Structure tab** too. Build tiles use
painted icons where there are some. **Mineaxes** (stone from 25 wood at the crafting spot, steel, plasteel at a smithy): light
axe-and-pick tools in the bag, never weapons, 5 times as fast at felling and mining as a melee weapon of the same material;
colonists fetch one. Bare hands go at half a steel weapon's pace, a weapon by its material. **Work animations**: punching
trees bare-handed, chopping with a Mineaxe or weapon, mining with the pick side, a weapon or a stone picked up, building
crouched for low things and a wall's first half then standing, digging for earthworks.

Crawl turns and thrown bodies (sneed, 2026-11-30; sim and Unreal; `docs/design/body-health.md` "Crawl turns", "Thrown
bodies stay on the ground"): a **crawler turns slowly**, 180 degrees in about 4 seconds, dragging itself round in a small
arc along its own facing instead of spinning or sliding on the spot; its arms and knees keep crawling through the turn,
and it picks its next cell ahead of it so it doesn't zigzag. **Bodies thrown by big blasts** no longer jitter through or
get forced into the ground: a blast never pushes a lying part down, the ragdoll's invisible floor follows the body to where
it lands, and fast parts are swept so they can't pass through it. (The rifle through the arm is fixed in the ranged-hold
thread.)
Jiggle, cuts, fatal blows and the bag (sneed, 2026-11-30; sim, data, Unreal, a Blender step and a material step;
`docs/design/clothes-draw.md` "Jiggle", `body-health.md` "Cut surface", "Killed outright", `inventory.md` "The window"):
**clothes jiggle with the body** (tight trousers and tops take the flesh's buttock, belly, thigh and upper-arm jiggle
weights, so legs no longer poke through; loose hems hanging off the body stay as they were). **Cut surfaces drawn per
pixel** (`M_GoreCut`): raw muscle in bundles with fascia, lumpy fat, the dermis, the skin's edge, porous bone and spongy
marrow under a wet blood film, on a much denser cut face fitted into the hole (no low-res blocks); previewed without
Unreal by `tools/gore_cut_preview.py`. **Killed outright** (not downed first): the part struck comes off; a torso blow
takes the head and every limb (`zones.dismember.outrightKill`). **Inventory on I**: a 10 x 10 grid of item pictures
(each thing's own model, photographed once), the outfit round the character's picture with the weapons under it; it
frees the mouse (camera and keys still), click or drag to wear, stow, drop or take; Esc closes it.

Creator polish (sneed, 2026-11-30; Unreal and a material step; `docs/design/new-game.md` "Back from Who you are",
`scanned-skin.md` "Lips, chin and eyes"): **no cicadas or weather** on the landing map and character pages (the title
flag read the next start's options, not the running sim). **Expression viewer** in Looks: a drop-down of all 21 faces,
mouse wheel flicks through them, a tick box loops the chosen one (full face, back to neutral, again a moment later).
**Clearer eyes** (no milky sheen over the iris) and an **any-colour wheel** beside the eye presets. **Inner lips** take
the lip colour instead of a skin line. The **dark mark under the lower lip** (baked into the MetaHuman scan) is off by
default; a face slider fades it in. **Back from "Who you are"** opens the landing map (never the bare UE level); landing
on the same tile keeps the colony as it was, with no wait. The CRASHLANDED title sits higher.

Arms clear of every gun (sneed, 2026-11-30; Unreal, sim arm solver, HoldStyles data; `docs/design/weapon-hold.md` "Arms
clear of the gun"): the arm solver now knows each gun's **real shape** (read from its model, cut into slices along the
barrel) and swings both elbows round it, never through it, at rest and aimed. Long guns rest at a proper **low ready**:
butt in the right shoulder pocket, muzzle down and a little across (the old rest put the stock where the arm hangs). The
gun range smoke measures arms against every gun every frame (`ARM IN GUN`) and pictures each gun close at the ready.
Hair, skin seams and clothes (sneed, 2026-11-30; Blender scripts, editor commandlets, Unreal creator;
`docs/design/hair-physics.md` "MetaHuman styles", `scanned-skin.md` "Texture seams", `clothes-draw.md` "Following the
skin"): **50 hairstyles** in the creator, gendered (women's, men's and shared like bald and afro): the 9 grown ones, three
new grown ones (wavy, **natural curls**, shoulder waves) and the MetaHuman Creator's **38 strand grooms** (incl. 360
waves, afro fade, coils, coil buzz, cornrows, curly fade, twisted braids, long afro curls), exported by `ScanSkin -Hair`
(art step `metahuman-hair-export`) and moved onto our heads by `mh_hair_import.py` inside `grow_hair.py`, so they get the
collision barrier, hat versions and slider fit of the grown ones. **Short hair** no longer sinks into the skull (forehead
collision shapes, narrower parting). **Braids stay plaited** (stiffer guides along the plait, `hair_grooms.json` "bend").
The **reddish lines at the waist and thighs** were the MetaHuman body texture's seams baked in: scan detail now fades to
the MakeHuman skin within 8 mm of them. **No pubic hairs beside the labia.** **Buttocks slider** on the main body panel
(flat to full, independent of weight), jiggle grows with size. **Clothes follow the skin** under them on every build
(thin shoulders no longer float, big builds no longer clip): within 3 cm a garment point rides its spot on the skin,
beyond 7 cm the MakeHuman fit.

Centroid and trooper (sneed, 2026-11-29; Codex models, Unreal, data; `docs/design/codex-models.md` "Centroid and
trooper"): the centipede is now the **Centroid**, a new Codex model from sneed's ChatGPT picture (5.2 m long, as tall as a
person, bone-white overlapping shells, a minigun turret, 16 stubby legs), carrying the minigun. New procedural rig
(`MachineRig.h`): its segments follow the path the head took and ride the ground under them, so it snakes and ripples
like a caterpillar; the turret turns all the way round to its target, the gun tilts -10 to +30 degrees, the barrels spin
as it fires. New **remnant trooper** (`Mech_Militor`, RimWorld militor numbers, `Gun_MiniShotgun`): a 1.2 m two-legged
Codex machine whose waist turns to its target. Smoke `animals` checks both rigs.

Thrust and push-back (sneed, 2026-11-29; sim, data and Unreal input; `docs/design/souls-combat.md` "Advance and push-back",
"The thrust"): the **mouse wheel click is a thrust** with any melee weapon: a quick lunge up to 2.2 m that counts as a
strong attack (-6 poise), 50 stamina, a hidden 2 s cooldown; from close it shoves the target back, from further it drags
it back with you and it staggers. **Every melee attack steps you forward** (a light one step, a strong one two; the
player's sword attacks no longer stay put) and **every blow that meets a person-sized body drives it back the same**,
landed or blocked; big bodies don't move and stop you at their edge; no step at the downed, corpses or a tree right in
front. A moving attack's hit sweeps along its path with a wider arc. The roll keeps the wheel click only until the
movement thread moves it to Space.

Melee looked at frame by frame (sneed, 2026-11-29: "the animations are still jarring ... the camera is not like Elden Ring
... T take over messes up combat ... blocked hits say (Blocked)"; `docs/design/souls-combat.md` "Looked at frame by
frame"): a **duel recorder** (smoke `duel -DuelRecord -BENCHMARK -FPS=30`) plays the duel with real key presses and keeps
every frame plus the numbers (hips, hands, camera, clips, sim state, refused orders); three PC recordings drove the fixes.
**T take over removed** from the walking game (O overseer and Y stay). **Blocked hits show the damage** they would have
done. Player **running attacks** now fire (a units bug), **fighters keep 0.9 m apart** (`fightRoom`), **no sprint-sliding**
through a swing, **no phantom blocks** (an AI guard left up on the body you took over), **smooth catch-up after hit-stop**,
**no hip pop** at a lunge's end, the **held heavy waits sword raised** till let go, the **lock-on camera** is lower and sits
off the right shoulder so the enemy is seen beside you, and the **downed impale** is Mixamo's downward stab.

Combat camera lock and no blur (sneed, 2026-11-29; Unreal and data, `docs/design/lock-on.md` "Camera lock"): with a melee
weapon or fists, a focused enemy keeps the camera locked on it **however you move, sprinting included**; with a gun the
focus no longer moves the camera unless the new Settings > Controls box "Lock the camera on your focus with a gun in hand
too" is on. The lock is far more generous: Tab picks targets up to 40 m away (was 20), it lets go past 60 m (was 25) or
after 8 s out of sight (was 3 s). **No more distance blur**: the third person depth of field is off (`Look.DepthOfField`
0; it cost a little GPU, so this saves a touch).

Models batch 13 (sneed, 2026-11-29; Codex 6.2 Sol, data and Unreal; `docs/design/codex-models.md` "Batch 13"): **arrows,
pilas, rockets, mortar shells and hand grenades fly as real models** instead of streaks and blobs; arrows and pilas that
miss stay stuck in the ground or walls for a minute; **spent cases are real brass and shotgun shells** instead of boxes.
New Codex models: three arrows, three rockets (triple, doomsday, rocketswarm) and three spent cases.

Crashlanded title screen (sneed, 2026-11-29; Unreal, art steps, data; `docs/design/new-game.md` "Crashlanded: the
ship's lounge"): the game is now called **Crashlanded** (painted cracked-titanium logo `tools/title_logo.py`, window
title). The title stands in a **glitterworld starship lounge** (Codex model `TitleShipInterior`, its own lamps) with a
smaller viewport; through it the planet, now made from **NASA satellite pictures mirrored into a new world**
(`tools/title_planet.py`, art step `title-planet`, 16K surface, real clouds, relief, city lights) and **floating wreckage
of a broken ship** (Codex `TitleWreckHull`, `TitleWreckEngine`, `TitleWreckDebris`). Her **relaxed idle**, **drag to
turn her, wheel to zoom**. No subtitle, build note, orbit line or grey notes. Sound: a quiet **ship interior hum** and
very soft space music on the title instead of the jungle; **Insect sounds** setting (`Sound.Insects`: beds with
cicadas and crickets swap to wind in the leaves).
Walk, run and sprint (sneed, 2026-11-29; sim, data and Unreal; `docs/design/gait.md`): **the ` key switches walking
(40% of the old pace) and running (140%)**, **Left Shift switches sprinting (210%)**, each with its own leg animations
(motion matching only searches that gait's walk, run or sprint clips). **Sprinting drains 10 stamina a second**, and after
a sprint **no stamina comes back for a third of the time spent sprinting** (the breather); out of stamina the sprint turns
into a run and Shift turns off. AI pawns use the same gaits: fighters run (140%) once they know of an enemy and sprint
(210%, draining stamina, winded until half the bar is back) when fleeing or charging; everyday work keeps RimWorld's pace.
New default keys: **Space dives** (the roll), **T jumps**, **V locks on**; the wheel click is left for the melee thrust;
the Unreal console moved from ` to Insert. New `SetGaitCommand`, `GaitState` (save section "gait"), `GaitRules.json`.

Visual fixes (sneed, 2026-11-29; art steps and Unreal, `docs/design/pawns.md` "Standing turns", `docs/design/makehuman.md`
"Eyes"): **no more giant flickering capybaras** on the rainforest start (the downloaded model had broken bind poses on
43 unused bones; `tools/animals/glb_merge.py` `fixBind` rebuilds them, so no bone-scale clamps are needed). **No more
per-frame load of the missing water wave material** (it stalled every frame on PCs without it; `water-art` now lists it
in `makes`, and the game only tries once). **Legs turn properly on the spot**: the YOU screen spin now goes through the
turn system, and a fast turn steps quicker or pivots on the feet instead of twisting the legs. **Eyes**: the pupil is
drawn black and grows in the dark and shrinks in bright light (from the camera's exposure, nearly free), the iris has
fibres and speckle instead of a flat colour, the whites are less grey. **Gore cost**: new smoke phases `gibscostbefore`
and `gibscostafter`; on the PC, 90 fps before, 89 fps after blowing up a torso, so no lasting lag from gibs.

More moves, cover and everyday motions (sneed, 2026-11-29; sim, data, art step and Unreal; `docs/design/parkour.md`
"More moves", `docs/design/take-cover.md`, `docs/design/pawns.md` "Everyday motions"): **wall runs** (sprint at a tall
face at a glance), **running up a wall** in one go, **slides** (C at a sprint; they stop at whatever is in the way, never
through it), **skids** on a hard turn from a sprint, **hanging from edges** (walk off a high edge: braced or free hang,
shimmy, pull up, climb down, let go), ladder and stairs clips. **Take cover** with Left Ctrl at any wall, sandbags or
cover in reach: slide along it, right mouse leans out round the side to aim, leave by holding away 2 s, rolling or Ctrl
again; every fighter beside cover toward its target is drawn in it. Walk slowly moved to Left Alt. **Everyday motions**
for every pawn from what the sim says it is doing: sowing, pulling plants, picking fruit, milking, dancing at parties
(women also the catwalk), talk gestures (beckoning, laughing, flirting, arguing, kissing), coughing in a sick bed, a
seizure when stunned, yawns and bug swatting. 72 Mixamo clips through the new art step `mixamo-motions`.

Scanned skin (sneed, 2026-11-28; art steps and editor tools, `docs/design/scanned-skin.md`): the MetaHuman Creator's
free scanned skin baked onto the MakeHuman creator bases' own texture layout, so skin colour, pigment, wrinkles, blood
and clothes keep working. New `ScanSkin` commandlet (`scan-skin-export`) writes the MetaHuman body and face and the
textures; `tools/makehuman/scan_skin.py` (`scan-skin-bake`, Blender; installs OpenCV and the LBF landmark model the
first time) lines them up by skeleton and 68 face landmarks, settles them onto the skin and bakes colour, normal,
roughness and cavity (`skin_scan*.png`); MakeHumanArt uses them for the 4K skin. The body keeps MakeHuman's own colours
(nipples, lips, nails where they were) with the scan's pores, freckles and blotches; the face's colour is the scan's
(synth Ada for women, synth Bruce for men: darker stubbled presets turn green when lightened), toned to the body and
faded into it down the neck; the groin is evened to the body's tone (MakeHuman paints it 25% paler). PC test in a test
clone: both bodies baked at 4096 px (about 3 min each), landmarks 0.4 cm after fitting, MakeHumanArt clean, close-ups
on branch `claude/shots-scanskin`.

Parkour (sneed, 2026-11-28; sim, data, art step and Unreal; `docs/design/parkour.md`): **running at something low
(tables, benches, sandbags, barricades) vaults it in stride**, AI walkers too; **running at a face as high as you or
higher climbs it** (walls, doors, rock faces, roof edges, cliffs) up to **two storeys (6.6 m)**, never trees, never out
from under a roof; the player **stands and walks on wall tops, roofs and rock tops**, steps up onto higher ones and
**drops off edges**; falls of 1.5 to 7 m end in a **forward roll that keeps the run going**, higher ones in a hard
landing, **never any fall damage**. **Stamina**: climbing drains it fast (a full bar is about two storeys), out of it the
climber lets go and falls; a vault costs a little, a jump 10 (`JumpCommand`, no jump on an empty bar). The sim decides
every move and its timing (`ParkourSystem`, saved); Unreal plays the Game Animation Sample's vault, hurdle, mantle and
climb clips held at the sim's moment, their root warped onto the real edge and ending exactly where the sim's move
ends (no pops), with Mixamo's hand-over-hand climb between the catch and the pull over on tall faces (new art step
`mixamo-climb`). New smoke test `parkour`.

MetaHuman-style eyes and finer skin (sneed, 2026-11-28; Unreal editor only, `docs/design/makehuman.md` "Eyes" and
"Skin realism"): the eye material bends each view ray through a **bulging cornea** down to a deep **iris plane**, so the
iris sits inside the eye and shifts with the view, uses **MetaHuman's iris pattern and sclera veins**, a dark limbal
ring, shading towards the lids and corners and a **clear-coat wet film**; the creator's eye colour, strength and the
Drow's red work as before. Skin gets a second pore layer (hides the tiling) and **pore cavities** that dim the shine and
darken the colour slightly. Applies with the makehuman-bodies art step on the next update. PC test (test clone): builds with MSVC, all art steps and shaders clean; creator eye colours were about twice too dark (old formula darkened them by the texture), now used as picked; iris depth 0.6, veins stronger.
Scanned skin projection is its own thread; tear-line and eye-shadow meshes are in BACKLOG.

Running lunges and the jump's landing (sneed, 2026-11-28; sim, data and Unreal; `docs/design/souls-combat.md` "Running
lunges", "The jump's landing"): **chasers run into you** instead of stopping to swing: every weapon kind and the bare fists
have a **running lunge** (one hand and clubs a running slash, two hand a forward greatsword slash, the spear a straight
impale lunge, fists a lunging jab; a dual-wield slot waits for weapons), **6 poise** each. A lunge keeps the pace it ran
at and tracks where you will be, slowing only into the blow; the AI lunges at a target getting away, runs the last
metres instead of walking, and after a lunge that misses a target still running it runs straight on. The player lunges
by attacking while sprinting, with any weapon. **Jump landing**: lift-off and touch-down timed from the jump clips' own
feet, the landing clip's feet down the moment the body is, no foot locks mid-blend; new smoke `jump`.
Scalp, hair colours and lashes (sneed, 2026-11-28; art steps and Unreal; `docs/design/hair-physics.md` "The scalp
follows the hair"): **no scalp through the hair on any head shape.** Some sliders (the brow ridge most, with the ethnic
base shapes) bulged the back of the crown in a way the hair's per-axis fit can't follow: a Melanesian preset showed skin
10 mm out at the crown while the hair floated 9 mm off elsewhere. New `tools/makehuman/scalp_follow.py` (run by
`mh_creator.py`) makes every morph change the hair-covered scalp exactly as the game moves the hair (scale per axis and
move), blended back to the morph's own change below the hairline and off the ears; measured in the cloud on both bases,
13 slider mixes: skin out at most 1.1 mm (the hair lies 1.2 mm off), hair float about 1 mm. **Long hair through the
shoulders:** the body sliders moved the skin 1.5 to 7 cm past the hair's collision shapes (broad shoulders, heavy,
masculine, ethnic shapes); `grow_hair.py` now writes `collision_morphs` and the game moves and grows each shape with the
person's sliders (cloud: 95% of that skin back inside the barrier). **Blond hair** no longer renders platinum white
(new melanin curve, `StrandHairMelanin`). **Eyelashes** are tinted: near black with a hint of the hair colour, the hair's
own colour only on the Drow (they were never tinted: pale for everyone). **Backing out of a new colony** before landing
returns to the real title screen (was the title menu over that colony's bare map). Needs the `creator-bodies`, `hair-grow`
and following art steps (update-and-play runs them).

Sword and shield, third round (sneed, 2026-11-28; sim, data, sounds and Unreal; `docs/design/souls-combat.md` "Combos,
feet, jumps and gore"): **fast combos** (press during a swing and the next blow follows right after it, three in a row),
**the player's sword attacks stay put** with the feet free (walk while swinging; running, jump and critical attacks still
lunge), **jumping heavy** a fast grounded chop with no air time, **jump attack** a lunging slash and the jump carries on
until the attack's clip starts (no drop), **no flinch flicker** over whole-body clips. **Downward blows** (impale, hack,
ground stab, anything at a body on the ground) no longer punt it: it is pinned, with heavy blood spray. **Blows land on the
body you see**: corpses stay over their sim spot like the downed, hit effects go to the ragdoll's chest or head, and the
blade turns through the chest of a body on the ground. **Sounds**: sneed's six blade-in-flesh sounds play at random for
knives, gladius and reaper blades (`game/Content/Rim3D/Sounds/cues/Hit_Blade_Flesh`, swap files freely); the colony alarm
siren (the "school drill ring" in the duel) is gone; no music at all (our tracks, stingers and the Unreal sample level's
Starter Content music bed). **Mouse wheel click rolls, T locks on.**

Sword and shield made tactical (sneed, 2026-11-28; sim, data, sounds and Unreal; `docs/design/souls-combat.md`,
`lock-on.md`): **poise** 10 for a person, a light blow takes 2 and a heavy 6; at 0 the fighter is broken for 2 s, then
can't be broken again for 10 s. **Any press at a broken foe is the impale** (fast, the victim held while it lands, then
staggering, not knocked down). **Swings 25% slower**, real recovery, and a press during the wind-up of the current blow
is too early: it is dropped and that blow doesn't chain, so spamming no longer works. **A blow on a guard adds 0.15 s**
before that attacker's next attack (both sides). **Shield barrier**: a fighter facing a raised shield keeps 0.8 m off
and is eased back. **Shield blocks knock** (new `Block_Shield` cue; the ringing was the 1.2 s sword clash). **Lock-on**
breaks only on distance or lost sight (Elden Ring), locked melee ignores the sprint toggle (hold sprint to run), and
Auto focus also locks on to a melee enemy within 5 m who locks on to you while you hold a melee weapon. Duel rematch
waits 10 s. Practice-duel AI never impales the player.

Sword and shield, PC round (sneed, 2026-11-28; sim, data, art steps and Unreal; `docs/design/souls-combat.md` "PC
round"): checked with the new close looks (smoke `duel -DuelLooks`). **Guard** poses are back (a drafted swordsman
crouched in cover like a rifleman between blows, which hid the stance and the held sword): with a shield the sword is
raised at the right side behind its edge, alone it is held across the body, and in the stance it sits beside the shield
instead of through it (HoldStyles `shieldReady`, `shieldBlock`). **Get-ups** start lying exactly as each fall ends (the
Game Animation Sample's up-from-the-back and up-from-the-front, turned per side, cut to 3 s; no slide at the end).
**Jump attacks** no longer pop 70 cm up when the attack's clip takes over the jump. **The impale** goes straight in (its
lunge stepped sideways and missed), the victim turns to the blade, stands on it doubled over for 0.4 s with the blade held
in its chest, then staggers back. **Real shield**: the steel medium shield is a CC0 round shield from OpenGameArt (new
`shield-download` and `shield-real` art steps). Smoke `finishers`: the downed impale passes (point 15 cm from the chest's
centre); `tab_run` still fails as before (not this change).

Sword and shield refined (sneed, 2026-11-28; sim, data and Unreal; `docs/design/souls-combat.md`): **quick follow-ups**
(the next blow of a combo starts 0.15 into the recovery, lights a little faster) and **an opening** after a chain ends:
a third of a second where the attacker can't attack, roll or guard (a press is kept for after; the AI sees it as open).
**Smoother heavies and leaps**: the clips were checked frame by frame; the old second heavy began mid-air in a leap and
the leap attack drifted a metre sideways, so the heavy chain is now a grounded overhead then the big slash, the running
heavy and the AI's leap are the whole sword-and-shield leap from standing (straight ahead), the jumping heavy the
mid-air slam, and the carry-in to the target is at most 0.5 m, spread over the wind-up. **Downed enemies**: a hack
that injures, or, when the blow will kill, a slightly slower **impale** with the blade driven point first into the
chest's centre (always the torso, always kills). Two clips measured in Blender from the FBX (`Motion_SS_HeavyDown`,
`Motion_SS_Leap`, animations already in the game). Smoke `finishers` has an impale phase (PC round 1: the stab clip stood too far off and missed the chest by
25 cm, so the impale now uses the overhead downward chop from closer in; Tab-run slowing to 3 m/s in that smoke is in
code this change doesn't touch).

Models batch 12 (sneed, 2026-11-29; data only, `assets/codex_art.json`): 22 more non-living Codex models (GPT 6.2 Sol), all first try. **High**: plate, marine, recon and cataphract armour and the flak jacket as items on the ground (worn body armour still has no model), shield belt, smokepop and firefoam packs, and **marine, recon, cataphract, simple and flak helmets**, which are also worn as rigid head props (`visual.headProp`, hide the hair; `at` offsets worked out from the GLB bounds against the cowboy hat's and want a look on the PC). **Medium**: kidney, lung, stomach, eye and ear in medical trays and jars, flak vest and flak pants on the ground, and one folded look for all tops (`ClothingBase`) and one for trousers. The cowboy hat now also lies on the ground as its model. Briefs in `tools/codex_assets/`; the import runs in the codex-models/codex-art art steps on the next update.

Models batch 11 (sneed, 2026-11-28; data only, `assets/codex_art.json`, `assets/guns.json`): 24 more non-living models, all first try. **Neon** (high): a proper sliding **door** leaf (replaces the downloaded roller shutter; the game still draws the frame), **stairs** (twelve 25 cm steps on the sim's exact treads, handrail on one side), a leaning **ladder** and the mechanoids' **heavy charge blaster**. **Codex** (GPT 6.2 Sol; high for food and soft things, medium for stone): a chunk and a block stack for each of the five stones, simple and fine meals, wood, berries, milk, one meat look for every meat, leather, wool, small and large egg clutches. Briefs in `tools/codex_assets/` and `tools/neon_assets/`; the import runs in the codex-models/codex-art/gun-art art steps on the next update.

No AI-made animals (sneed, 2026-11-27, standing rule: never make living things with Neon or Codex; data, art steps and
Unreal): the 21 Neon creatures from batches 7 to 9 and the two chitinids are gone (art table entries, `codex_art.json`
prep, briefs), back on their free models: monkey on the chimpanzee, cougar and boar and boomalope on the lioness and
donkey, hare and squirrel and boomrat on the fox, yak on the buffalo, gazelle on the doe, sheep on the bighorn, duck on
the goose, chicken, ostrich and cassowary on the guineafowl, iguana on the raptor, spelopede and megaspider on the rhino
beetle. The **panther** is now Animated3D's free **Leopard Hybrid_A2** from Fab (a black big cat; walk, run, two idles,
two attacks; `"recentre"` in the art table moves its body back over the actor, it stands 28 m off its file origin) and
the **cobra** DaVe inc.'s free Fab cobra, its path-driven slither baked in place by the new `cobra-bake` art step.
The **thrumbo is out of the game** (def, meat, leather, sounds; a T-rex replaces it); the tortoise has no free model
yet and doesn't spawn. The duel lag the same day was not the game: another session's sound-effects job filled the
16 GB graphics card (the game ran at 2 frames a second even on the title screen).

Sword and shield follow-up (sneed, 2026-11-27; sim, data and Unreal; `docs/design/souls-combat.md`): **heavy attack**
is holding left click (0.22 s, `Melee.HeavyHoldSeconds`; kept held it charges), Shift + click is gone, and the heavy has
its own clips (the sword and shield slash 4, then the overhead blow). **Critical attacks** as Elden Ring has them: a click at
a foe reeling from a poise or guard break is a riposte (the sword lunge through the chest, 3.2x), one from behind a
backstab (2.6x); both catch the victim, can't be blocked, always land and throw it to the ground; any press at a foe
knocked down is a stab on the ground (1.8x); downed bodies keep the old finishers. **Auto lock-on** to an enemy who swings
at you while you face them and are locked on to nobody (Settings > Controls toggle). **Shield** always rides the forearm
(it floated in front of the head whenever the guard was up without the block clip). **Duel** fighters are women drawn as
random creator people (MakeHuman, not mannequins) in daylight; **Esc** brings up the menu while walking, Esc again or Back
to the game puts it away. **Jolts**: the player's local body no longer walks on during a sword clip and snaps back, it
follows the sim between steps, and whole-body clips blend in over 0.15 s. **HUD**: each bottom tab is as wide as its own
icon and label. **Mugshots**: retaken once each colonist stands still with the body built (first ones were taken
mid-stride or before the body and hair had settled).

Models batch 10 (sneed, 2026-11-27; data only, `assets/codex_art.json`): 32 more non-living models. **Codex** (GPT 6.2 Sol, high for detailed, medium for simple): Sleeper shard, prosthetic arm and leg, wooden hand and foot, bionic eye and ear, the five weapon parts, flake, yayo, wake-up, luciferium, hops, composite, copper, potatoes, strawberries, devilstrand, synthread, hyperweave, plant fibre. **Neon** (high): stool, all three tables, plant pot and crafting spot replace the placeholder shapes, and a new **dining chair** (wiki numbers, complex furniture research). Briefs in `tools/codex_assets/` and `tools/neon_assets/`; the import runs in the codex-models/codex-art art steps on the next update.

Elden Ring style melee, sword and shield first (sneed, 2026-11-27; sim, data and Unreal; `docs/design/souls-combat.md`):
**stamina** for every pawn (light 10, heavy 20, half on a blocked hit, roll 30, refills over 2 s, not while the guard is
up; out of stamina breaks the guard), shown green under a red health bar top left. **Attacks**: one press one attack,
Shift + click heavy, hold to charge, running and jump attacks, roll attacks, guard counters, 3-hit combos with an input
buffer; whole-body clips timed to land on the enemy's middle (the attacker turns with it and is carried in), no free
walking mid-attack. **Poise**: staggers when it breaks, knockdowns from charged and jump heavies or a second break, no
chained knockdowns, hyperarmour on heavies, big bodies never fall. **AI** fights the same way (guards, heavies against
a guard, charges, combos by skill, leaps in). `SoulsRules.enabled false` puts melee back as it was; weapons without a
moveset (everything but the gladius and plasma sword for now) keep the old swing. Debug > Sword and shield duel (play)
and (watch). Four new clips measured by `-run=MotionClips` and committed. Next: the spear's flicking, more movesets.
Decapitation, corpse jiggle, shotgun, hit reacts and getting up (sneed, 2026-11-27; sim, data, sounds and Unreal):
**severed parts keep their look**: the copy of a cut-off head or limb never took the body's shape morphs, so MakeHuman's
NoHorns/NoTusks/NoTail went and a human head grew horns and teeth; the copy now takes every morph weight
(`SeveredCopyMorphs`, logs "takes N shape morphs"). **Stumps**: the cap was a round disc sized from a table, which sat
under the skin on the head's neck like a slab of steak; it is now built from the skin's real cut edge (32 bins of radius
and height, measured by skinning the mesh with the cut's bone matrices, `FGoreOutline`), flush with it and curled under
it (`Gore.SkinOutline` 0 for the old disc, `Gore.OutlineLog` logs it). **Corpses jiggle**: soft tissue stays on in the
ragdoll and every bullet or blast on a body, living, downed or dead, kicks the breasts, belly and buttocks
(`ASimPawnActor::KickFlesh`/`BlastFlesh`). **Pump shotgun**: a deep boom (a 50 Hz thump under the shot, bass, compressed,
with an echo tail), about 10 dB louder in its first 0.4 s and 20 dB more below 100 Hz; the far shotgun has more bass
(applies with the next update's sound step). **Hit reacts**: the stance's arms stay as they were under an upper-body hit
react or stagger (the right arm no longer rises and falls), head shots always stagger at full strength, and bullets
play short flinch clips (`Motion_Flinch*`). **Get-up**: a knocked down pawn lies until its fall's clip is over, then
plays the 4.2 s get-up clip (`MotionRules.getUpSeconds`), still unable to act, instead of snapping up; saved in the
explosives section (version 3). The MotionClips commandlet's `-Pose=` logs bone positions for tuning `getUpTurn`.

White skin on the "You" screen fixed (sneed, 2026-11-27; Unreal only, no art step): sneed's update had applied. The
screen's key lamp at the camera (60000 cd) lit dark skin so far over the exposure that the subsurface scattering lost the
skin colour and the lit side came out white (crown, neck, shoulder in his braid picture; face, chest, arms head on).
Lamp off or scattering off gave brown skin; radius, shadows, transmission, hair, exposure and hour didn't matter. The lamp
is now 24000 cd (0.4x: no white on the Melanesian preset, the fair woman still well lit; 0.5x clipped on the chest).
The newgame smoke test adds `newgame_you_dark` (You as Melanesian, `-NewGameEthnicity=`), and `NewGame.PreviewLamp`,
`PreviewLampRadius`, `PreviewLampShadows`, `PreviewLampTransmission`, `PreviewMaxEV` tune the screen's light.

14 more models, batch 9 (sneed, 2026-11-27 afternoon; data and art steps): **Codex** (medium) penoxycyline, psychoid leaves, smokeleaf leaves, cloth, a hay bale, plasteel and uranium, replacing their box shapes; **Neon** (high) rigged and animated thrumbo and boomalope (replacing the white horse and donkey stand-ins) and five new tropical animals: **panther, cobra, tortoise, cassowary** (rainforest and swamp) and **boomrat** (temperate and arid, bursts into flame on death), with RimWorld wiki numbers (`Animals.json`; meat, fertilized eggs for the three egg layers; biome commonality, lifestages and the cobra's plain bite instead of toxic buildup are ours). Smoke test `animals` shows them.

14 new models (sneed, 2026-11-27; data and art steps): **Codex** (medium) steel stock, silver coins, gold ingots, a woven sack of rice, ears of corn, go-juice injectors and a neutroamine canister, replacing their box shapes; **Neon** (high) rigged and animated gazelle, ostrich, duck, hare, squirrel, sheep and yak, replacing their stand-ins (`assets/animal_art.json`; no animal def is drawn by a stand-in model now except polar bear, caribou and muskox). Briefs in `tools/codex_assets` and `tools/neon_assets`; previews on branch claude/shots-batch8-vmjf7f.

Skin back in game, skull limit, pubic hair off, close-up mugshots (sneed, 2026-11-26 evening; Unreal and an art step):
**skin**: colonists showed only clothes, hair, eyes and teeth. Everyone wears the 4K skin since 2026-11-25, but only the
2K skin got the garment cover texture; the 4K one read the parameter's default, the engine's Black, whose alpha 1 reads as
cover bits 24-31, so worn trousers (crotch bit 31) cut away the whole skin. `MakeHumanArt -Garments` now puts the cover on
both skins, and the cut ignores any texture under 64 texels (art step `makehuman-garments` reruns). **Skull**: the face
length, forehead and brow ridge sliders together stay within 1.2 of one slider's worth each way, and the two ethnic base
shapes share one whole (`CreatorSkullLimited`); the Pacific Islander head checks normal on the PC. **Pubic hair** is off
by default (creator, random people, saved looks without the key). **Mugshots**: a close-up straight in front of the face,
512 px with mips, lighter backdrop. Female long, bob, ponytail and braid hair checked from behind and the side: no bare
patches (a faint scalp glow on the bob's crown). Known: the EthAsian/EthAfrican morphs carry MakeHuman's height change
(head 11 cm down / 7 cm up at full, bones stay), a cleanup for a later creator-bodies run.

Creator bodies safe from stopped updates, 14 new models (sneed, 2026-11-26; tools and data): the colony creator drew
Unreal's grey dummy because `update-and-play` redid the MakeHuman import for nothing and it was stopped part way (the
import clears its folder first). `tools/update.py` now stamps each art step with its fingerprint when it **finishes**
(raw folders filled earlier in the same update no longer make steps look changed every time), never stamps a step that
was interrupted (Ctrl+C or a closed window: it runs again next time), and `makehuman-bodies` lists the creator bodies
in its `makes` (`docs/setup/update.md` "Stopping an update part way"). **Models**: Codex (medium) chocolate, herbal
medicine, jade, smokeleaf joints, psychite tea, ambrosia, peg leg, insect jelly; Neon (high) rigged and animated
capybara, iguana, monkey, wild boar, cougar and chicken, replacing their stand-ins (`assets/animal_art.json`).

Ethnicities, face and body variety, live mocap faces (sneed, 2026-11-26; data, art steps and Unreal; built and filmed in a test copy, shots on branch claude/shots-faces-dt19nn): **ethnicity**
(`docs/design/makehuman.md` "Ethnicity and more face and body shapes"): 15 presets (Northern, Western, Southern, Eastern
European, Middle Eastern and North African, South Asian, Central Asian, East Asian, Southeast Asian, Pacific Islander,
Indigenous American, West, East, Southern African, Melanesian and Aboriginal Australian) plus Mixed, each MakeHuman's own
ethnic base shapes (`EthAfrican`/`EthAsian` morphs), a face and build average, skin range and undertone, hair and eye
colours; picked in the colony creator (with "African features" and "East Asian features" sliders) and the Debug creator;
random people come from all of them, weighted fair, with eye colours of their own. **24 more shape sliders** (face length,
forehead, brow ridge, eye tilt, eyelids, deep-set eyes, nose tip and projection, nostrils, cheeks, jaw jut, ears; neck,
shoulders, chest, waist, hips, belly, bottom, thighs, calves, arms), folded under "Face in detail"/"Build in detail" with
Random face/Random build. **Breast jiggle by size** (`SetBreastSize`: mass from the breast slider and weight; lower,
slower, wider swing for larger). **Eyes vanishing on a gender switch** fixed: the old body's hidden sections and material
overrides carried over slot by slot to the new body (`ApplyMakeHuman` now clears them). **Live faces**
(`docs/design/faces-mocap.md`): real actors' facial capture (BEAT, ARKit curves, 122 clips in 8 emotions) plays on every
face within 15 m by mood, talk, breaks, fights, pain, sleep and death, with left/right mouth halves; fight faces on top.
**Skin**: full-quality subsurface scattering, tone-matched sheen, per-person oiliness, older skin shows pores more; the
scanned-skin step is in BACKLOG.

Hair clipping for good, 4K skins, snug HUD buttons (sneed, 2026-11-25; art steps and Unreal): **hair** (`docs/design/hair-physics.md` "One barrier, for good"):
the collision shapes now reach just **out** of the skin (head 1 mm, back 6 mm) instead of 1.5 to 4 mm inside it, with
26 spheres on the head (hair could sink 3.8 mm into the scalp and 6.6 mm into the back, median; now 0.9 mm and none), every
guide strand is 2 mm thick to the collision root to tip (Unreal's default thinned to 0.1 mm at the tips: the shoulder
blades), the guides are the innermost strand of each patch (written by `grow_hair.py`, so no drawn strand lies under its
guide), the hair is grown clear of the shapes, head and face sliders move the hair per axis with a lift for what no scale
follows (head width put the sides 7 mm through the hair, the brow slider the forehead 3 mm) and the head's spheres move
with it, and the hair feels 30% of the body's starts and stops (`Pawns.StrandHairInertia`; turning in full). **4K skins**:
the game and colony creator put the 2K skin back whenever they applied a look; everyone wears 4K now. **HUD buttons**:
icon and label sit snug from the left edge of each button, with the bar tabs as narrow as their longest label needs.

Hair game-wide, face variety, HUD bar and punches (sneed, 2026-11-25 evening; sim, data, art steps and Unreal): **hair**
in the colony creator and in game showed the scalp although the Debug creator was fine: further than arm's length Unreal
dropped the groom to its second LOD (a third of the strands). Now everyone within `Pawns.StrandHairFullDetail` (8 m) draws
every strand and the undercoat always does, in one place (`UStrandHairSubsystem`) for game, colony creator and Debug
scenes (`docs/design/hair-physics.md` "Full detail near the camera"). The braid lies a few millimetres higher (lift 6 mm).
**Face variety** (`docs/design/makehuman.md` "Face shapes"): 12 face sliders (head width, jaw, chin, cheekbones, eye size and
spacing, brows, nose length, width and bridge, mouth width, lips) as `Shape<Part>Lo/Hi` morphs from MakeHuman's own face
targets on both creator bases; every random person gets a face of their own, the colony creator has the sliders and a
Random face button, the Debug creator's Face tab too; expressions, fight faces and the hair fit work on any face.
**HUD bar**: the ImGui "conflicting ID" error (all 11 tabs had the id "##tab", so clicks went nowhere) is fixed; every tab
label is Build's size and the tabs are as wide as the longest needs; Inventory is called **Storage**; the keys and book
buttons moved into the menu as **Keys** and **Tutorial**. **Punches**: the player's next punch can start in the last 8 steps
of the last one's recovery (`MeleeRules.playerFistChainSteps`) and a click is kept for the whole swing.

Models batch 6 (sneed, 2026-11-25; `docs/design/codex-models.md` "Batch 6"): **22 new models**. Gemini 4 Neon (high):
the doomsday launcher, greatbow and EMP launcher (missing weapons), the grand and large sculptures (a jungle guardian with a
sun-disc, a hornbill on a tree), the steam geyser (a low mineral-crusted vent whose pool bubbles) and the ship structural
beam (blinking status lights). Codex 6.2 Sol, high: short bow, pila, small sculpture (jaguar), best medicine; medium: frag
grenade, survival meals, pemmican, beer, nutrient paste meal, chemfuel can, kibble, fence gate, column, meditation spot,
animal sleeping spot. Also in `assets/guns.json` now: the recurve bow (made in batch 4) and the incendiary and smoke
launchers (on the grenade launcher model). Bow and pila hold points are first guesses.

Hair on the scalp, creator and new colony (sneed, 2026-11-25; sim, data, art steps and Unreal): **hair** sits on the scalp
for every style with no per-style tweaks (`docs/design/hair-physics.md` "Sitting on the scalp"): grooms preload gravity
(`GravityPreloading=1`), roots are stiffer than tips (bend curve), the head collision is greedy spheres fitted to the scalp
(median 3.6 mm under the skin), the layered lift is capped at 8 mm, and each style gets a short dense "Under" groom (no
physics) that hides the scalp between strands. The bob swings again (only Buzz and Afro stay still). **Pelvis spike** on
turns gone: the tail swing only runs when the person has a tail. **Pubic hair** finer (4500 thinner tapered strands).
**Creator**: right-drag orbits all the way round (read from the player controller, pitch to 85 degrees up and down),
panels flush to the screen edges, genital size, darker nipples/genitals, up to 4 tattoos and jewellery picks are back
(chosen ones only). **New colony**: no "Land somewhere random" button; Enter presses the main button on each page and lands
on the picked map tile; the landing map opens with a random valid site picked; tropics reach 2 tiles further from the
equator (`tropicsExtraTiles`); no colony on a tile next to a settlement (2 away is fine).

Colony creator, HUD and player polish (sneed, 2026-11-25; sim, data and Unreal): **HUD**: the date box is fully top right
(head of the `HudLayout` right column) with the alarm as a plain **Draft / Stand down** button beside "Day N"; no "F1 keys"
fold box (overseer or walking); the colonist faces sit flush in the top left with the selected colonist's box touching
under them; silver no longer shows under the faces; mugshots are taken front on (the head bone's facing, standing still).
The inspect box names a building with its stuff ("Wooden wall", `stuffProps.stuffAdjective`) and drops the kind/number,
cell, ground height and footprint lines. **Overseer see-through**: people and buildings hidden behind trees, roofs or walls
show a coloured outline and faint fill (post-process `M_SeeThrough`, art step `see-through-art`, `r.CustomDepth=3`,
`Overseer.SeeThrough`), and the overseer view is 0.8 stops brighter (`Overseer.BrighterEV`). **Trees**: the tropical swamp's
willows (and cocoa) had no models and were drawn as low-poly blobs; they now use the island, jacaranda and small tree models
(cocoa: dragon tree). **Red on-screen text** was Lumen's cached-lighting clip warning (our camera reaches EV 15-16, the engine
default covers -8..12): `r.EyeAdaptation.CachedLightingPreExposure=7`, look `maxEV` 15.

Character screen polish (`docs/design/new-game.md`): on Your companions a click on a stranger's card picks them, and **only
the one being shaped stands on the spot**. **Holding the right mouse button orbits the camera** (left-drag still spins,
wheel and - + zoom). **Skin is a slider** from fair to dark (any tone, saved and used in game), with the CLOTHES ON tick
beside it in Looks. **Short, Messy and Bob hair no longer sag into the scalp** (no hair physics on those short styles), and a
style change no longer shows the old hair under the new.

Title and world map: the title's **stars are crisp** (a flat high-resolution `sky_view.png` in front of the galaxy sphere),
the **planet is 8K** with storm spirals, cloud shadows, snowy mountains, rivers, relief, a glinting sea and city lights
(mip-ready `.r3tx` files, art step `title-art`), and its air rim turns orange at the day/night line. The **world map and
landing-site picker are hexagons**: a detailed picture painted once per world (biome textures, shaded relief, sea depth,
surf, beaches, hex grid) with rivers, named settlements, hover and picked outlines, wheel zoom and drag. The sim keeps its
square grid.

Landing, doors and wood: **Crash Landed lands in a clearing** (`Sim::clearLandingSite`: least overgrown dry spot near the
middle, trees and tall plants cleared 9 m round it, ragged edge, grass left). **Doors replace walls** as in RimWorld
(`canPlaceOverWall`): over a wall plan it replaces it; over a built wall the door's ghost shows over the wall until a builder
takes the wall down (normal refund) and builds the door. **Cut grass and bushes** break into clippings that fall and shrink
away over 10 s (`UPlantBreakSubsystem`). **Wooden walls** use Poly Haven brown planks instead of the grey siding that looked
like sandstone (`stuff-textures`, `surface-materials` rerun).

Walking play: the **F prompt and work bar sit bottom middle**, the fists hint strip is gone, the clock is flush top right,
and an **item you look at shows "F  Pick up ..." over itself** (F on a weapon in reach equips it). **Hands-on reach is two
cells, diagonals too** (player only), and **holding F chains to the next target of the same kind** nearest the view
(`JobSystem::nextHandsOn`). **B is the build screen**: the overseer's bar with Build open over the walking camera, cursor
freed, clicks and drags plan under the cursor, the body's keys off; B or Esc goes back. The **fists guard no longer leans
back** (`blockUpright`, `SetUpperUpright`).

HUD batch (sneed, 2026-11-24; Unreal only, `docs/design/ui-layout.md` "Layout v2" onward): bar windows (Work,
Schedule, Build...) sit flush on the screen's left edge and on the bar; the terrain/inspect box moved fully top right, with
the alarm, lessons and alerts stacked under it (`HudLayout.h`); a taller bottom bar; Power/Temperature hidden; F1/F2/F3
engine view keys off; **drag-box selection** (colonists, then other people, then animals, then things of one kind), flat
selection rings, orders to every selected colonist; chop/harvest/mine/take-down marks are flat coloured rings shown only
with their tool or on the selected thing; **RimWorld-style alerts** (short titles, click for a pop-up, right click
dismiss, shift + right click off for good, turned back on in Menu > Message log, 60 s fade); health bars under colonist
faces; the camera starts on your character; Chop marks only trees (`DesignateCommand.treesOnly`, save section
`commands` 8). **Giant grey animals** were the capybara: its leg IK/stretch bones are 0.001 in the bind pose but about 0.105
in its clips, and its skin is bound against a mesh in another unit. AnimalArt now clamps bone scale (`clampBoneScale`)
but the pillars stay, so the Capybara def uses the ShibaInu model as a stand-in until the glb is re-exported from Blender
with the armature scale applied (and its `Piel` material, an instance of Interchange's default, gets morph usage). PC (2026-11-24,
test clone): compiles; `hud`, `orders`, `panels` pass; `newgame` fails only its 2 known clothes checks. The order icons came in #463.

HUD icons (sneed, 2026-11-24; Unreal only): 45 painted icons made with ChatGPT in one style for the bottom bar tabs,
Build categories, every order and zone tool, Draft / Stand down / alarm and area Paint / Erase, in
`assets/ui/icons/` (256 px PNGs, loaded at run time by `HudIcons.cpp`; docs/design/ui-layout.md "Icons").

Models batch 5: remnants, chitinids and the stand-ins (sneed, 2026-11-24; `docs/design/codex-models.md` "Batch 5"):
**30 new models**. Gemini 4 Neon (high) made the hardest ten: the four **remnant war machines** (reaper, striker, ranger,
crawler) rigged and animated (idle, walk, run, strike, shoot, flinch, death), the **chitinid warrior and stalker** (no
longer the stretched beetle), and four benches whose parts move (the wood-fired generator's flywheel and fire while it has
fuel, the forge's bellows and the electric smithy's power hammer and the electric sewing machine while someone works at
them). Codex (6.2 Sol, high) made twenty benches, stoves, beds, lamps and furniture that replace the stretched Poly Haven
stand-ins. **The remnants are drawn as machines** by the animal subsystem now, with their strike and shot clips playing
on a melee wind-up and a shot (`DrawsMachine`, smoke phase `remnants`); building clips take `when: working` and
`fueled`. Art steps: `codex-models` copies the creature GLBs, `animal-art` imports them, `codex-art` the buildings.

Rolls, character screen, bigger text, skill points (sneed, 2026-11-24; sim and Unreal): **rolls curve round to the focus**:
every pawn's roll keeps its path, but its facing turns from the roll's way to the one it is locked on to (an AI's dodge:
whoever it dodged) over the last three quarters of the tumble and the recovery, eased in and out, so nobody swings round at the
end (`MeleeSystem::steerRoll`, `CombatSystem::rollProgress`; test in `FocusTests.cpp`); the locked-on camera keeps
following through the roll, softer, instead of catching up after it (`ProtagonistPawn.cpp`). **Character screen**: it
showed bare mannequins running about because the game had started running underneath it (the world map's landing kept
the title's speed), so every look edit was refused ("can only be edited before the game starts"); the new game now waits
paused at its first second on that screen, the people stand in their calm idle (it plays on while paused,
`SetPreviewLive`), and the strip under them has zoom buttons as well as the wheel. **Text 1.5x everywhere**, boxes keep
their widths and wrap (`ColonyHud::TextGrow`, `HoldWidth`, widths measured on the PC),
and every box gets the glass look (`docs/design/ui-layout.md` "Bigger text, same widths"). **Skills**: trait-point
people get 30 skill levels spread at random over the skills they can use (a disabled skill's share boosts the others,
also when a trait is changed on the screen), one major and one minor passion on their best skills (`skillPointPool`,
`pointPassions`; `docs/design/traits.md`).

Combat polish (sneed, 2026-11-24; sim, data and Unreal): **downed and corpses** are hit a third quicker (`MeleeRules`
`lowTimeFactor` 0.6667, three blows in the time of two) and a corpse in reach with nobody focused gets the very finisher a
downed enemy would; **fists** half as fast again but with no wait after a punch, and a click during a punch is kept for
0.4 s so the next one follows at once; **knife** damage halved (`tuning.json`); **assault rifle** spray 60% tighter
(`spreadFactor` 0.4); **pump shotgun** plays the 12-gauge shot plus a pump sound (`Gun_Pump`); flesh hit sounds (sword on
flesh, stabs, punches) carry much further (`Cues.json` near/volume); **one arm**: a pawn that lost an arm drops and can't
pick up two-handed weapons (`CombatSystem::dropTwoHandersOfOneArmed`), its one-handed weapon goes in the hand it has
(Unreal mirrors the hold to the left hand); **a lost leg** downs the pawn crawling (can't fight). Unreal: a torso burst
leaves a big blood pool (`UBloodSubsystem::AddBurstPool`), rocket smoke trail a third the width, mace/zeushammer block
puts the left hand on the haft (`blockOff` in HoldStyles), **roll** keeps both hands on the weapon riding with the upper
body (`ClipRide`, new hand goal space `AnchorFull`) so no arm through the body, **severed heads keep their strand hair**
(the groom moves to the piece, simulated in the world), head pieces of non-MakeHuman bodies now include the neck. **Roll end
snap fixed**: the clip set-back was worked out before the mesh moved the montage blend on, so a frame hitch at the
fade threw the hips up to 100 cm for a frame; it is now made exact after the pose is evaluated
(`USimPawnAnimInstance::NativePostEvaluateAnimation` -> `ASimPawnActor::RefreshMotionSetBack`), and the drawn body eases
between the sim's place and the player's own when a roll starts or ends (`SourceEase`). New smoke phase
`feel_roll_walking` (W held, rifle; `WALKROLLTRACE`). PC (2026-11-24, test clone): compiles; `feel`, `gore`, `hurt`
pass; `melee` fails only switch_key, which fails on main too.

Gore, liquid fire, rocket and roll (sneed, 2026-11-23 night; Unreal only, the rest of the second combat batch):
**torso bursts** now throw the torso itself cut into slabs (breasts, belly, back, buttocks, the genitals as their own
piece, each with the body's own skin and clothes and a raw fat-and-muscle inside), the organs (heart, lungs, windpipe,
liver, stomach, spleen, kidneys, spine, ribs, fat; the same on every race, sized to the body, in a wet `M_Organ` from
BloodArt), four ropes of intestine that drape over the ground, and much more blood (`docs/design/body-health.md`
"Organs, guts and torso slabs"); **the neck comes off with the head** (cut at `neck_01`); bullets, blasts, blows, swings
and walking feet knock loose heads, limbs, gibs, organs and guts about. **Molotovs are liquid fire**: burning drops flung
out in arcs, a ragged splash that spreads and burns 11 s under black smoke with a flickering light, a dark stain; **every
fire in the game** (ground, bodies, campfires, torches) is drawn with the photographed fire flipbook (`Fire.Flipbook`).
**Blasts** gain white-hot pockets in the fireball, a rising smoke column and burning debris that smoulders where it lands
(`docs/design/blast-draw.md`). **Rockets** fly as a real rocket model (`RocketShape.h`) with a longer white-hot plume and a
motor light; no tracer streak on rockets and shells. **Roll**: the clip now holds its last frame instead of restarting at
the end (the likely cause of the 3.5 m snap back); smoke `feel` logs `ROLLTRACE` each frame. All Unreal code is
unbuilt in the cloud: needs the PC to compile, run BloodArt (art step, automatic), and smokes `gore`, `feel`, `fire`,
`fights`, `melee` (run `fights` and `melee` on main first for a baseline).

Combat feel batch 2 (sneed, 2026-11-23 evening; sim, data and Unreal): **fists** 40% slower with a 0.1 s gap after each
punch (`MeleeRules` `unarmedWindupShare`, `unarmedGapSteps`), **melee** a third slower (`attackTimeFactor` 1.125). **Guns**
(`data/tuning.json`, defs): rockets start at 10 m/s and speed up 7 m/s each second to 60 (`projectile.thrust`, `topSpeed`),
grenade launcher shell 36 m/s, chain shotgun three buckshot blasts and 1.5x recharge, minigun 5x recharge, machine pistol
half the store and 60% less spread (`storeFactor`, `spreadFactor`), revolver +25%, spray guns -25%. **Charge lance**: hold
to charge up to 2 s for up to 2x damage, fires itself at 4 s (`charge` block; `ShootCommand.charge`, saves commands v7),
drawn as a blue beam. **Sounds**: magnum revolver, Glock pistols, minigun motor loop whose pitch follows the barrels' spin
(winds down and back up), melee hits per material sharp and blunt (`Hit_Sharp_*`, `Hit_Blunt_*`), saber swing/hit/hum,
charge-up, zeushammer zap (larger on mechanoids, with blue arc sparks). **Unreal**: aimed guns hang off steadied head and
shoulder anchors and the aimed camera follows softly (no shake walking), waist turn held to 50 degrees through an
upper-body swing on the move, blocks rise and hold (`blockHold`) instead of looping, boxing guard from Mixamo (art step
`mixamo-guard`), breach axe turned round into the left hand (`importRotation`), corpses never pushed into the ground,
no glowing mist/gush blobs off shot corpses, strand hair held still while a hand sweeps past the head, gun range box off
(`GunRange.Panel 1`) and +/- cycle the guns, dirt hits throw soil jets and clods, stronger rocket plume. The rest (gore,
liquid fire, explosions, rocket model, roll) is in the paragraph above. PC (2026-11-23): compiles; smokes `gore` and `sound` pass; `feel` fails on the roll
(the hips snap back the whole 3.5 m at the end, the body never turns over), `melee` fails holsters/switch_key (old) and
3 late blows of 14, `fights` fails fire_at_pawn (0 hits from 12 m), frozen_hit and ragdoll (pelvis 87 cm up); no
baseline on main was run, so run `fights` and `melee` on main first to see which are new. `gunrange` not run (PC busy):
`tools\smoke.ps1 -Test gunrange -NoBuild -Visible -ExtraArgs "-GunRangeScript"`.

Combat feel batch (sneed, 2026-11-23; sim, data and Unreal): **melee** every swing a quarter quicker (`MeleeRules`
`attackTimeFactor` 0.75, finishers and their clips too), a person's fists four times as fast and a quarter as strong
(`unarmedTimeFactor`, `unarmedPowerFactor`: RimWorld's damage per second kept); the player's swing from standing is the whole
body's, so thrusts step in instead of leaning, and setting off mid-swing hands the clip to the upper body (`playerStepIn`,
`stepInFreesFeet`: set both false to go back). **Roll end** no longer snaps body and hair back (the local body follows
the sim through the roll). **Gun holds**: new `Shoulder` anchor; rifles (sniper, bolt action) cheek-welded on the
shoulder, LMG, SMG, minigun and both shotguns stock low on the right shoulder. **4K skin** on every MakeHuman pawn (`Pawns.Skin4K`). **Strand hair** collides with the
breasts (capsules fitted per body, `Pawns.StrandHairBreasts`). **Death screen** (slow motion, black and white, red YOU
DIED, piano sting; Space loads the newest save after 2 s), F5 quicksave, autosave every 15 min (5 kept), protagonist
downed by combat or blood loss dies (`docs/design/saves.md`, `protagonist.md`). **Title from orbit** (`TitleStage`, art
step `title-art`, `Title.Stage 0` for the old glade). **Friendly fire**: a gunman's check treats a friend as a solid body
(a line between the legs was "clear"), allows for the gun's real stray at that distance, and every shooter, drafted or
not, holds a shot through a friend (`Fighters.cpp` `friendInLine`). Boxing guard waits on a Mixamo login. Needs the PC
to compile and run the smokes.

Dismemberment with any weapon, clean severed heads (sneed, 2026-11-23; sim and Unreal, `docs/design/body-health.md`):
**shooting a corpse's leg or head with a pistol again and again now takes it off** (about 19 autopistol shots for a
leg, 13 for a head). The piling rule was right, but the player's shot at a dead body dropped the crosshair's spot on
the drawn ragdoll, so bullets flew at the sim's lying hitboxes (seldom where the ragdoll's limbs are) and hit the ground
or the chest; only blasts, which need no aim, ever took pieces off (`Combat.cpp` `updateShooter`; tests in
`BodyZoneTests.cpp`, pistol and knife). **A severed head no longer trails a long stretched tube**: the hidden
MetaHuman under a MakeHuman body had its face counted as drawn and copied into the head's piece, posed where it was
left, and its neck was drawn out to the stump. Now only meshes really drawn go into a piece, a mesh posed away from the
body is left out, everything outside the piece folds into the piece's own joint, the copy shows the same hair style
and cut-away skin as the body, strand hair stays off a headless body (`SeveredPieceActor.cpp`, `StrandHair.cpp`).
Smoke `gore` has a new `headoff` phase (the head piece must fit in 45 cm, close-up picture). Needs the PC to compile
and run smoke `gore`.

Gun changes (sneed, 2026-11-23; sim and data, `docs/design/combat.md` "Gun changes"): minigun and LMG spray 80% narrower
(`spreadFactor` 0.2); the chain shotgun fires a 9-pellet buckshot load with no spray (strong close, weak far); rockets fly
straight at 7 m/s; the grenade launcher shell is slower (27 m/s) and arcs; frag grenades and launcher shells bounce and burst
on a pawn at once, otherwise 3 s after the first bounce or 5 s after the shot (molotovs unchanged). **Unreal side, not done:**
draw each pellet (they are separate projectiles, one ShotFired), a bounce sound/puff on each `GrenadeLanded` of a shell (its
`thing` is the projectile, not a grenade entity), and check the slow rocket's trail.

Solar panel and wind turbine models (sneed, 2026-11-22; tools, data and Unreal, `docs/design/building-draw.md`
"Downloaded models with a moving part"): the two power buildings were still box shapes. Now they use free Fab models,
downloaded once into `assets/raw/fab/` on the PC: "Animated Wind Turbine" (Glowbox3D, CC BY) and "Solar Panel Array
Rack" (FunkFX, free Personal licence). `tools/fab_prep.py` (Blender) fits the turbine to RimWorld's 5 x 2 footprint
(4.8 m rotor, hub 6.6 m up, tower stretched to suit) and splits off its blades as their own mesh with its origin on the
hub; the solar generator is two racks side by side on its 4 x 4 (their node colours baked to textures). GunArt imports
them (`assets/power_art.json`). A def's new `visual.rotor` turns the blades every frame, faster with more wind power,
still with none (`UBuildingSubsystem::AnimateRotors`). Art steps `power-models` and `power-art` run them in
`update-and-play.bat`. Smoke test `power` (pictures; fails if the turbine makes power and the blades do not turn).

Rocket launcher aim view (sneed, 2026-11-22 playtest): aimed in third person the launcher's back end sat over the
middle of the screen. A gun can now move the aim camera (`assets/guns.json` `"aimCamera": [right, up]`); the rocket
launcher's camera sits further right and higher, so the tubes are low left of the crosshair. **Next:** PC pictures.

Third person only (sneed, 2026-11-22: "lets forget first person view now ... its a 3rd person game"; Unreal,
`docs/decisions/0012-third-person-only.md`): the first-person view is gone (no V key, no first-person aim). Right mouse
with a gun keeps the third-person zoom and steady aim; only a scoped gun (bolt action) goes to a scope picture at full
aim, body hidden, never first-person arms. **Gun holds**: rifles and the shotgun slide back to the right shoulder when
aimed (stock no longer in the cheek or through the head), the left hand keeps its grip (grips moved nearer in
`assets/guns.json`), the grenade launcher is raised and aimed. **Debug scenes load inside the running game**: Debug >
Gun range opens the range in the same window (no close and relaunch) and F10 goes back to the title, with every setting
the scene changed put back (`DebugScenes::Launch`). Smoke `-DebugSceneHop` checks title > range > title in one process.
A scene loaded inside the game once came out almost white (the camera's auto exposure stuck); the sky now reads back the
camera's real exposure and resets the view history if it stays more than 6 EV off (`USkySubsystem::WatchExposure`);
five later in-game loads on the PC were all lit normally. **Next:** rocket launcher aimed view covers the screen centre.

The 18 missing animals and the giant insects (sneed, 2026-11-22; data and Unreal, `assets/animal_art.json`): 18 animal
defs and the 3 chitinids had no model and were drawn as the husky. Each now has a free, rigged, animated model, 13 new
Sketchfab imports (`assets/manifest.json`, batch 2), mostly WildMesh 3D's realistic ones: grizzly and polar bear (bear,
81 clips), caribou and gazelle (doe), goat (mountain goat), sheep (bighorn), muskox and yak (buffalo), goose and duck
(goose), chicken and ostrich (guineafowl), turkey, dromedary (camel), arctic fox (fox), capybara, and the three brood
insects (rhino beetle). Arctic wolf uses the timber wolf, the iguana a small raptor. Lookalikes are marked `stand_in`.
Sketchfab's FBX conversions keep their mesh in another unit than their animation, so `"fit": "pose"` sizes them on their
posed skeleton, and `skipMeshes` drops stray parts. The iguana and wolf spider files still drew 10 times too big or
vanished, so they are left out (the elk file is imported but unused). `AnimalArt` picks the shortest matching clip name.
Smoke `animals` has a phase `animals_new` (fails if any is still the husky) and one close-up picture per new animal. The
4 mechanoids are drawn as people, not the husky, and are left for a later task.

Whole-body melee finishers, held blocks, no crouch slides (sneed, 2026-11-22; sim, data, Unreal, tools,
`docs/design/lock-on.md` "Whole-body finishers"): **finishers at the downed are now whole-body mocap clips** instead of
arms posed by hand (the longsword's arms went through its body, the knife's shook and showed the joints): knife kneels and
drives both hands down, gladius and mace hack low, club smashes overhead, longsword hacks low, spear drives down; the
weapon simply stays in the hand. **The punches and low blows were never in the one game** (made in a test copy): new art
step `mixamo-extra` brings them in. **Right mouse blocks with a melee weapon or fists, for as long as it is held**;
fists stop punches, a blade lands on the forearm. **Crouch slides**: every block, dodge, reload or shout played a
half-second whole-body crouch, so fighters ducked and slid; now only standing work crouches. PC round 1 pictures: block
good, finishers too close (knife lay on the body, gladius and longsword lunged past it, spear thrust over it); now each
finisher steps to its own distance from the body and the spear drives down two-handed. Rounds 2-6: the blow now lands
when the blade comes down (the clips' measured hit was mid-swing), and a downed ragdoll is steered back over the spot
the game thinks it lies on (it fell up to 1 m off, so blows missed or the attacker knelt on it); spear, club, gladius
and longsword now all come down on the body. The melee smoke's `switch_key` revolver check (11 cm) had only passed
because the switch used to crouch the whole body. Round 7: the knife kneels and drives down at his upper body. **Next:**
sneed plays it (title > Debug > Gun range).

Hair no longer through the body or clothes (sneed, 2026-11-22; hair tools and Unreal, `docs/design/hair-physics.md`
"A shell with no gaps"): long strand hair still went into the back and through the shirt. Measured: between the old
collision spheres a strand could sink 2 cm into the back (up to 5 cm), and resting hair lay 1.5 to 3 cm inside the
clothes, which the physics never saw. Now `grow_hair.py` picks 90 spheres and capsules just under the skin that leave no
gaps (0.7 cm typical, 1.8 cm worst; mirrored; each on the bone of its skin, including clavicles and both arm bones), and
the game grows each one under a worn garment out to just past the cloth and its puff, per outfit (remade when clothes
change). `-CreatorStrandDemo` takes the pictures (behind and side; standing, rifle aim, sword, shadowbox, walk, shapes
drawn). Capsules also fill the body's core, and the hair physics takes 10 steps (was 5). PC (4 rounds): dressed hair
stays on the clothes in every pose; nude hair lies on the back standing, aiming, swinging and boxing. Needs the
`hair-grow` and `hair-grooms` art steps (run by `update-and-play.bat`). Quick turns (2026-11-22): right after
a fast turn, nude long hair went into the back for a moment. Slower turns and holding the hair still did not help (PC);
seen from above, the hair's physics only kept 8 points per strand out of the body, 10 cm apart on long hair. Now 32
points and twice the guide strands, each strand following one (`HairGroomsCommandlet`, reruns the `hair-grooms` step),
a frame hitch no longer lands a whole turn in one frame, and through fast turns and hitches the hair is held at its
resting shape (which lies clear of the body) and swings freely again after. **Next:** PC walk-turn frames.

In-game UI in the Canopy look (sneed, 2026-11-22: "make the actual game's UI ... high quality, well made",
`docs/design/ui-layout.md`): every in-game box now matches the title and new-game screens: dark green-black glass, square
corners, a jade bar on each box's top edge (one ImGui end-of-frame hook), jade for what is open or picked (was amber),
ember for costs and warnings. The bottom bar gets a jade top line and a jade edge on the open tab (#447). Part 2 tidies the
overseer screen: colonist names and backstory titles instead of code names, plain job words, no boxes hidden behind the
date box, no stray Factions button. **Next:** Canopy cards for the colonist bar and selected panel, then each tab.

Title screen (sneed, 2026-11-22: "fix the actual title screen ... make the actual game's UI", `docs/design/new-game.md`):
a plain launch no longer opens over the engine's sample level. It starts its own scene, a wild rainforest tile in the
morning (`TitleBackdrop` scenario, no people), with a slow camera circling an open glade, and a new full-screen title:
the big RIM3D name, a menu of large plain words that fade in, no boxes. The load page matches the new-game screens.
Smoke test `newgame` checks the backdrop, its camera and its light. **Next:** sneed's verdict on the look.

Groin and thigh blood band (sneed, 2026-11-22, asked many times; Unreal editor, `docs/design/blood.md`): the ring of
blood round the top of both thighs, like a stocking top, with thin lines up the belly and an arm, came from the woman's
anatomy body: about 47 tiny triangles that stitch the vulva to the body stretch hundreds of texels across the skin's UV
map, right over both thighs, and the skin blood's position map took those texels as "groin", so any groin or hip wound
painted them. `BloodArt` now leaves out triangles stretched over 8x the median (the man's body has none) and grows island
borders from one island only. Smoke `gore -GoreWoman` adds thigh close-ups front and back. Needs the `blood-art` step
(update-and-play reruns it, since the commandlet changed). **Next:** PC before and after pictures, woman and man.

Corpse trunks burst into gibs (sneed, 2026-11-22: "keep overkill damage until it gibs ... until none"; sim and Unreal,
`docs/design/body-health.md` part F "Trunks burst"): once only the trunk is left, another 25 piled past 0 bursts it;
one hit 50 past 0 (a rocket in the chest) takes everything at once. The body goes and 22 chunks fly out (torn muscle with
skin, ribs, bone shards, dark wet lumps, made in code like the stumps) with sprays of blood; they tumble, bounce, leave
splats where they land and lie 5 minutes like blood, then shrink away. **Next:** PC build, smoke `gore` (phases `gibs`,
`gibsclose`), gun range look.

Gore smoke made dependable (2026-11-23, follow-up to #445): on sneed's PC at 1080p the `gore` smoke failed on frame
rate, not on the game: the head snap read 6 degrees (the hit layer's wobble was read only at each frame's end; now its
peak within the frame), a corpse sometimes never slept (a ragdoll that only creeps under 20 cm/s is put to sleep 5 s
after the fall; corpse phase now shows `asleepAtEnd` and `fastestAtEndCmS`, `GORETRACE` log lines), and a rocket at the
dressed corpse sometimes tore nothing off (clothes no longer stop a blast's piece on a corpse; test: 8 sides, 8 tears).

Corpses come apart, jolt and stay silent; blasts throw people (sneed, 2026-11-22; sim, data and Unreal,
`docs/design/body-health.md` part F): **overkill on a corpse is kept until it is in pieces**: every 25 piled past 0 on
the torso takes one more limb off (the most battered first), then the head, until only the trunk is left; what a cut
limb piled past its quarter goes on to the torso. **Rockets tear living limbs off**: a blast piece doing 30% of an arm
or leg's hit points takes it off (a rocket at someone's feet takes a piece off about every other person, test). **Blasts
throw living people** down with the knockdown fall, about 3 m from a close rocket (was a 1.5 m slide), and a body the
blast kills is thrown too. **Corpses jolt** where a shot or blow lands (the ragdoll wakes, then settles again). **The
dead make no vocals** (no grunt or hurt cry on a corpse). **The player's swing hits a corpse** lying before it in reach
(downward clip) when nobody living is there. **Next:** PC build, smoke `gore` (new phase `corpsehit`), gun range look.

Google Neon asset test and AI Studio sounds (sneed, 2026-11-22; tools and docs, `docs/design/neon-assets.md`):
sneed's Google AI Pro plan gives **Gemini 4 Neon** in the Antigravity CLI, now run headless on the PC like Codex
(`tools/neon_assets/run_neon_assets.sh`, Neon High, no windows). It made **seven models first try**: the ship sensor
cluster (turning dish, pulsing beacon), a cowboy hat, minigun (spinning barrels), LMG (reload, bipod), ship computer
core (fans, crystal, boot lights), power switch (lever, lamps, spark) and hatchery (lid, lamp, wobbling egg), each
22-41 min, about 3% of the weekly Gemini allowance each. Opus 5.5 through the same plan ran out after one half-made
revolver. AI Studio in sneed's Chrome made a Lyria theme, robot and insect sound tests and TTS pain, begging and
pleasure noises (muted while made). **In the game (2026-11-22):** the four buildings move (dish scans, beacon blinks,
core boots then hums with turning fans, switch lever and lamps follow on/off with a spark, hatchery egg wobbles:
`visual.moving`, `PropAnims`), the minigun barrels spin up while firing, the LMG is a gun, the cowboy hat sits on the
head as a rigid prop. Sounds: short gruff male grunts, female pain, begging and groans for people lying downed, three
long lovin takes, and robot and insect sounds for mechanoids and chitinids (`tools/neon_sounds.py`, picked by
measurement, sneed can swap). Not fixed: minigun heat tint too rainbow, LMG colours, paper-like crystal (BACKLOG).

Rocket and grenade blasts look high quality (sneed, 2026-11-22; Unreal and blast art, `docs/design/blast-draw.md`): the
fire and smoke pictures are **512 px a frame** (were 256), never streamed at a low mip, no longer **cut off square** at
their edges, and drawn with round billowing lumps (gradient-noise turbulence) instead of boxy ones. Blasts throw **jets
of dark soil** up in a cone; the flying **debris cubes are now lumpy soil clods and stones**; a rocket's trail is soft
grey exhaust smoke with a flame at the nozzle, not solid balls. Needs the `blast-art` art step again (run by
`update-and-play.bat`). **Next:** PC pictures in the gun range, third person.

Playtest fixes from the gun range (sneed, 2026-11-22; sim, data, Unreal and hair tools): **dismemberment piles up
again**: a limb at 0 kept no hitbox, so later shots and blows passed through it and never reached the 13 (arm) or 19
(leg) past 0 that takes it off; now a limb keeps its hitbox until it is really gone (`Combat.cpp`, test in
`BodyZoneTests.cpp`). **Severed parts are pushed** by shots and blows that pass by them and thrown by blasts
(`SeveredPieceActor::Push`). **Crawlers** turn 3x faster and crawl at 5% of walking speed (was 10%, about 3 m in 20 s).
**Bolt action**: no reload pose between shots, only a brass casing flying out; every gun now throws casings (shells
red), in first and third person (`FightSubsystem` casings). **Shotgun and rifles** slide forward along the barrel
until the stock clears the head (`WeaponDrawSubsystem`, up to 12 cm). **Melee**: the feet turn with the body during a
swing, so a mace swing while turning no longer twists the spine. **Hair**: a soft centre parting (strands cross the
line), and the groom collides with the chest, back, shoulders and both arms (90 spheres, inside the skin, so no
jitter); needs the `hair-grow` and `hair-grooms` art steps (run by `update-and-play.bat`). **Gun sounds**: sneed played
the old `C:\Dev\Rim3D-gunrange` copy (171 cues); the one game has 222 cues with 219 recordings. The gun range smoke now
fails if shots are fired but no recorded shot sound plays, or no casing flies. **Groin blood**: not seen in the one
game yet; checked with a PC picture after torso shots. **Next:** PC build and smokes (gunrange, hurt, gore, melee),
pictures of the hair, shotgun aim, groin and crawlers.

One game folder, one-click update, Debug scenes (sneed, 2026-11-21; Unreal and tools, `docs/setup/update.md`,
`docs/design/new-game.md` "Debug scenes"): sneed played the gun range from its own copy (`C:\Dev\Rim3D-gunrange`) and saw
none of the day's merges. Now **there is one game, `C:\Dev\Rim3D`**: the title screen has a **Debug** button with the
gun range (also with unaware guards), the character creator, the body showcase, the rainforest colony, and 13 watchable
smoke tests; Start restarts the game into the scene, **F10** or the scene ending restarts it to the title
(`DebugScenes.h`). **`tools\update-and-play.bat`** pulls main, builds at low priority, and runs only the one-off art
steps whose inputs changed (`tools/update.py`, `tools/art_steps.json`: 34 steps, from sound downloads and Blender hair
to `BloodArt`, `WetLook` last), then opens the title (`tools\play.bat`). New one-off steps go in `art_steps.json` in
their PR. Merged as #435; `C:\Dev\Rim3D` adopted and up to date 2026-11-22. Fix 2026-11-22: the title's buttons could not be clicked (the level's pawn kept the mouse captured, no cursor): the menu now shows the cursor and takes UI input while open (smoke `newgame` checks it). Follow-up: a `codex-models` step (`tools/codex_prep.py` from the Codex models folder, `{codex}`) so GunArt gets the Codex launchers and swords.

Weather words match the sky (sneed, 2026-11-21; sim and Unreal HUD, `docs/design/weather.md`): the Crash Landed
picture said "rainy thunderstorm" over a dry, sunny map. The game's opening clear spell was timed from midnight, so a
morning landing (#432) could start a new weather on the very first second, and the HUD named it at once while the rain
and cloud take 1.6 hours to blend in. Now **the opening clear weather starts when the game does** (`Weather::startAt`,
so every new colony lands in clear weather for 3 to 10 hours), and **the HUD names the weather you see**
(`Weather::shown()`: the old one until the new one is half way in). Needs a PC compile (one line in `SkySubsystem.cpp`).

Title screen and new game (sneed, 2026-11-21; sim, data and Unreal, `docs/design/new-game.md`): a **title screen**
(Continue, New colony, Load, Settings, Quit), the **Crash Landed** scenario (you, an amnesiac, and 2 strangers aged 18,
all landing naked, with 50 survival meals, 200 silver, 50 steel, 30 components, a rifle and cotton shirts and trousers
for all 3; tropical only), a **landing site** step on the world map, then **character creation in two parts** in our
own "Canopy" look (concepts A/B/C turned down): **You** (looks and a name only; you start as the creator's default
woman, the gun range's, so hair and body updates show on you) and **Your companions** (looks, gender, names, and traits
bought from a **10-point pool**: strong traits cost up to 5, drawbacks give points; no backstories). Skill traits
(natural marksman and 11 more, +3 for 3 points) let a skill pass 20, up to 23. Tough is now -30% damage. A turntable
spins the real body (soft tissue swings) and a "clothes on" tick previews the cotton. The screen is lit by day, with the camera clear of trees. Other races shown but locked;
difficulty fixed on standard and hidden. People who join or raid later follow the same trait rules, all points spent.
Sim: `EditColonistCommand`, `SetColonistTraitsCommand`, `Sim::applyPregameCommands`, `PawnLooks::creator`,
`ColonistGenOptions` (trait points), `SkillRecord::bonus`. **Next:** PC compile and smoke test `newgame` pictures;
sneed judges the look. Follow-up: "clothes on" draws the cotton (MakeHuman garments, #425), and Crash Landed
lands at 7:00 (scenario `startHour`; only the calendar moves, steps still start at 0).

Melee finishers, aim assist, Tab and floating weapons (sneed, 2026-11-20; sim, data and Unreal, `docs/design/lock-on.md` "Finishers, aim assist and Tab that keeps you running", `docs/design/weapon-hold.md` "Never floating"): **a swing at a downed enemy is now a finisher of its own per weapon**: the spear rams down into the back, the club drops to one knee and smashes down, the gladius and knife kneel and drive down into the body (the knife slammed down like into a table), the longsword stands and thrusts down; the pawn steps to its place, holds still, and the weapon follows a smooth path so the blade ends in the body (the nearest part of it; a long blade tips back so its point stays on the body and the grip stays in the hands; nothing slides). A finisher ends if its body leaves the map. The weapon path and 3rd person aim drive MakeHuman bodies (gun range, creator); MetaHumans get the sim part. **Melee aim assist** takes neutrals too (never your own side), and the body keeps facing the target through a swing instead of turning to the walk. **Tab no longer stops running or sprint and every Tab cycles**: Unreal's menu navigation was taking Tab (and the arrows) and moving keyboard focus off the game. **Weapons no longer float**: crouched or prone they stay in the hand, and a guard puts any weapon drawn away from its hand back on it. **3rd person aim**: the body turns with the camera and the gun and arms point at the crosshair. Cloud tests in `MeleeFeelTests.cpp` (also fixed its FEEL_REQUIRE running calls twice). New smoke test `finishers`. PC smoke `finishers` passes for all five (round 16: blade tips 2 to 8 cm from the body, no floating weapons); the melee smoke's holster and back-rifle place errors also fail on main (not this change).

Trees block paths and fall when cut (sneed, 2026-11-21; sim, data and Unreal, `docs/design/structure-damage.md` "Trees in the way", "Falling trees"): **colonists, raiders and animals no longer walk through trees.** Paths go round trees (a tree cell costs RimWorld's tree path cost, 42 ticks, about 3.2 m extra), through a forest only where going round is longer; path smoothing never cuts a line through a trunk; and walkers steer round any trunk near them and slide along the bark instead of passing through it (staggers and shoves stop at it too). A goal under a tree is reached beside the trunk. **A tree that is cut down, or killed by blows, shots or a blast, now topples over** away from the woodcutter, the blow or the blast: a copy of the drawn tree leans slowly, then faster (a pole hinged at its foot), lands where its crown meets the ground or a wall, bounces a little and settles with a crash and dust, lies 25 s, then sinks away; nothing snaps. New `UTreeFallSubsystem`, sound cues `Tree_Crack`, `Tree_Fall` (Kenney impacts, run `python tools/sound_assets.py` for the files). Tests `TreeTrunkTests.cpp`; smoke `handson` phase `tree_falls`. **Merged (#429): compiled on the PC and `handson` passed; its last phase films a second felled poplar coming down in 3.3 s, smooth, no bounce. The crack and crash is #426's `Tree_Fall` clip.**

Finer body dirt that fades (sneed, 2026-11-20; sim, data and Unreal art, `docs/design/grime.md`): **dirt on bodies now has fine spray over the broad smudges**, like the blood: mud drops in three sizes flicked up the legs (to the waist, stretched a little upwards) and crowding round each smudge's edge, gritty smudges, dark wet mud in the drops and cores and pale dust at the edges; drops too small to see at range blend into an even tint (no sparkle). **Dirt fades by itself in 10 minutes** (`dirtFadeSeconds` 18,000) whenever nothing is dirtying it, a corpse in the dirt staying dirty; rain, wading and swimming still wash it faster (full rain 5 minutes, swimming 20 s). Cloud preview `tools/grime_dirt_preview.py`. Checked on the PC 2026-11-21 (noon pictures, smoke `hurt` phase `dirt`): fine dark spray over duller lower legs, reads as splashed mud. Needs `-run=BloodArt -force` once per PC.

Blood, spray and dismemberment fixes (sneed, 2026-11-20; sim, data and Unreal, `docs/design/blood.md`, `docs/design/body-health.md`): **the groin pattern** came from the tail's small UV patch overwriting the hip in the baked position map (a hard square) and a too-big exit stain; the bake now lets the body keep contested texels and exits are traced on the drawn body. **Big blood spray**: every melee hit and gunshot throws gushes of streaking blood and droplets (`M_BloodSpray`, `Blood.SprayScale`); the old mist was hidden by its depth fade. **Red flashing** on many hits: decals no longer tie in sort order, skin drops are capped per frame, 16 skin masks. **Dismemberment in play**: an arm or leg now comes off the living once 13 (arm) or 19 (leg) damage has piled up past 0 (a rule change: before only on the dead), and a rocket tears a limb off a corpse. **Head hits wobble** the head about 20 degrees. **Corpses lie still** (animation paused, ragdoll put to sleep) and **explosions throw corpses**. New smoke test `gore` (on a creator MakeHuman body). PC rounds 1-4 on 2026-11-21: smoke `gore` and `hurt` pass; the corpse is thrown about 2.5-3 m with a piece torn off, 30 hits in 3 s grow one steady skin stain with no flashing, the exit is traced on the body. Needs `-run=BloodArt -force` once per PC build (spray material, rebaked position maps). Note: bare colonists without creator looks draw a MetaHuman body (SK_Looks), which still takes blood as decals. **Next: sneed tries it in the gun range and in play.**

Sounds for every weapon, surface and job (sneed, 2026-11-20; sim, data and Unreal, `docs/design/sound.md`): **every gun
now has its own shot** (machine pistol, heavy SMG, LMG, minigun, sniper, chain shotgun, turrets, mortar, charge guns,
bows, pila) from real recordings; **bullets and arrows sound by what they hit** (flesh, wood, steel, stone, dirt, sand,
water; some ricochet), spent cases tinkle after shots, shells whistle in, bullets whiz past your head, blasts have
mortar, EMP, smoke and large kinds with falling debris; **gore** (severing, decapitation, a splat), **work** (chopping,
plant cutting, sowing, deconstructing, repairing, drilling; repeated while working; a tree crashing down), bed creaks,
men's grunts and screams. **Footsteps** are short range, vary by ground, are quieter crouched or prone, and your own
character makes none. 318 free recordings from Freesound (CC0 / CC-BY, credits written) plus the CC0 firearm library;
picked by title, not yet by ear. PC 2026-11-21: download 0 failures, compile clean, sound smoke passes; 5 quiet recordings that trimmed to nothing now recut untrimmed. **Next: re-run `python tools/sound_assets.py --cut` on the PC, and sneed's listen.**

Clothes on MakeHuman people (sneed, 2026-11-20; tools and Unreal, `docs/design/clothes-draw.md` "MakeHuman bodies"):
the MakeHuman bodies wore nothing. Now **34 free MakeHuman community garments** (CC0/CC-BY, `assets/makehuman_garments.json`:
tees, polo, tank, shirts, blouse, sweaters, cargo pants, jeans, trousers, hooded and uniform jackets, cardigan, winter
coat, viking tunic and trousers, knit hats, sherpa hat, flat and patrol caps, bowler, trilby, fishing hat, pith helmet, M1 and KZ helmets, tactical vest) are fitted to both bodies with
**the same slider morphs** so they fit every body shape, women's cuts only on women and men's only on men. Defs list
their **cuts** (`visual.cuts`); each item picks one, and its **colour is a random clothing colour**, not its fabric
(sneed). Wear holes and wetness carry over; **skin under clothes is cut away** so it cannot poke through; hats hide
hair. Duster, cowboy hat, leather jacket and the armour wait for Codex after sneed's go (stand-ins for now). Checked on the PC in 7 rounds (2026-11-21): tees, shirts, blouse, jeans, trousers, viking set and hats fit with no
holes or poke-through (`creator -CreatorDressed -CreatorCut=...`). Needs `mh_garments.py` and `-run=MakeHumanArt -Garments`
once per PC. The hooded jacket is out of the jacket cuts (bulky, zip artefacts). The
colony's MetaHuman pawns are unchanged.

Buildings crack and come down (sneed, 2026-11-20; sim and Unreal, `docs/design/destruction.md`): every building already
had hit points that bullets, blasts, fire and sappers take away, but at 0 it just vanished. Now a building **wrecked by
damage leaves rubble** (1 to 3 layers on its footprint, cleaned like filth) and **a quarter of its materials** (RimWorld's
numbers), and the sim sends a BuildingWrecked. On screen, **walls and buildings crack as they lose hit points** (a crack
network that spreads and widens, from the materials patched by `-run=WetLook`), and a wrecked one **falls apart into
pieces of its own stuff** (granite into granite) under physics, with a dust cloud, the pieces staying as the rubble until
it is cleaned. New `UWreckSubsystem`; smoke test phase `buildings_wreck`. **Needs a PC compile, `-run=WetLook`, and the
`buildings` smoke pictures.**

Rain makes things wet (sneed, 2026-11-20; Unreal only, `docs/design/wetness.md`): before, only the ground soaked;
walls, roofs, furniture, trees, rocks and people stayed dry and a roofed room's floor got wet. Now **every building,
plant, rock, gun, animal and vehicle material** darkens (by how porous it is) and turns glossy in rain, faces up wettest,
undersides dry; **nothing under a roof or upper floor gets wet** (a per-cell cover texture, so a wall's outside face is
wet and its inside dry, and the floor indoors stays dry); **people** soak in about five game minutes outdoors in rain (at
once swimming) and dry in about forty under a roof (skin, hair and clothes). New `UWetnessSubsystem` and
`-run=WetLook` (makes `MPC_Weather` and `T_WeatherCover` and adds the wet look to the generated materials). Smoke test
`sky_rain` checks it. PC compile 2026-11-20: clean, `sky_rain` passes; round 2 fixes (people's materials, `M_WetSolid`, roof cover) passed on the PC and merged (#404). Needs `-run=WetLook` once per PC build.

Buttons for animals, pens, prisoners and slaves (2026-11-20; Unreal UI on the new overseer screens, `docs/design/ui-layout.md`): **Prisoners screen** gets the Enslave and Reduce will modes (with a tip for every mode), each prisoner's will next to its resistance, and a **Slaves** list with a suppression bar (red under a third) and Emancipate / Release buttons. **Animals tab** gets a breeding tick, "with young" and milk / wool fullness, the animal bed it sleeps in, "Release to the wild" on right click, Pen or Zone in the zone column, and a **Zones and pens** list with a breeding tick per zone. **Build > Zone > Animal zone** paints animal zones at last (they show as tan rings; Remove zone takes them off too), and **Build > Orders** has Tame, Hunt and Slaughter drag tools. Fences, gates and animal beds were already on the Structure and Furniture tabs. Sim: the snapshot now carries `breedingOff`, `animalBed` and the zone's `breedingOff`. The `hud` smoke now makes a tame cow, a prisoner and a slave so their rows get pictured. PC compile 2026-11-20: build, `orders_world` and `hud` pass. **Next: PC pictures of the real rows.**

Melee hurts buildings and trees, solid trunks, axe for felling (sneed, 2026-11-20; sim, data and Unreal, `docs/design/structure-damage.md`): **a melee blow now takes its damage off any wall, door, building or tree it meets** (a player's free swing catches one anywhere in its arc); **guns do half** to buildings and trees for now (`data/defs/Rules/StructureDamageRules.json`); **blasts hurt plants** (grass at the heart goes, trees at the edge are hurt). Plants have RimWorld's hit points (a tree 200), the damage is saved. **Tree trunks are solid**: bullets and blows stop at the trunk where Unreal draws it (bark and wood chips fly), and the player's body slides round a trunk instead of walking through it, in the gun range and normal maps alike. **A pawn felling a tree holds a hand axe** (drawn, not an item; Rules def `WorkTools`) and plays the two-handed chop clip on a loop, its own weapon holstered (`UWorkToolSubsystem`; `Work.ChopClip 1` tries Mixamo's horizontal axe swing). Tests `StructureDamageTests.cpp`. Merged (#413), PC compile and `handson` passed; tune the axe in the fist with `Work.AxeRoll/Pitch/Yaw` if it looks off.

Natural blood splats (2026-11-19; Unreal art, `docs/design/blood.md`): the ground blood pictures no longer have the spiky crown that read as starbursts or viruses: drops are uneven round blots with droplets, slanted drops have a short tail, pools are lumpy puddles with drops on the rim. Checked on the PC 2026-11-20: spikes gone. Follow-up: blood on the ground and walls is darker and deeper red (it read pink in sun) (PC checked: fixed). Splats are drawn 1.9x (after the 12 m check read but small; `-BloodSplatScale=` / `-BloodGroundShade=` on the command line now set them, the log prints both) and the pool under a bleeding body spreads faster and up to about a metre across, so it shows round the body from 10-20 m (Blood.SplatScale; it hid under the body before). A downed pawn crawling away now leaves a smeared blood trail and a new pool where it stops (the old one stops growing). **Needs a compile; check the 12 m view with the gun range tour.**

Codex models, batch 3b and 4 (sneed, 2026-11-22; `docs/design/codex-models.md`): **23 more wired in** (8 guns, 2 hammers/axes, ship engine and reactor, double bed, flatscreen TV, sandbags, barricade, spike trap, bionic arm and leg, EMP grenade, HE shell, medicine, spacer component), made at high effort and converted into `assets/raw/codex/`. **Next: the PC import (GunArt -List=assets/codex_art.json, then GunArt), gun hold points tuned from pictures.** Bow and vent made, not wired.

Codex models, batches 2 and 3 (sneed, 2026-11-20; `docs/design/codex-models.md`): **33 more** made by Codex on sneed's PC and wired in (20 buildings from batch 2, 11 buildings and 2 swords from batch 3), converted into `assets/raw/codex/`, same GunArt import as the first 15. Autodoor and wall cooler models made but not wired in; 5 more wait for the Codex usage limit (Nov 22).

Codex models for 15 things free Fab lacks (sneed, 2026-11-19; art and data, `docs/design/codex-models.md`): Codex (GPT 6.2 Sol) made **the grenade launcher, triple rocket launcher, molotov, mini-turret, autocannon turret, mortar pit, IED trap, nutrient paste dispenser, comms console, hi-tech research bench, transport pod, geothermal generator, deep drill, biofuel refinery and the component** on sneed's PC in 1 h 48 min (briefs in `tools/codex_assets/`; grenade launcher, IED trap and autocannon got a second pass). `tools/codex_prep.py` (Blender) turns each GLB into a game FBX plus maps, and GunArt imports them: a new `buildings` list (`assets/codex_art.json`) puts each building or item at `/Game/Rim3D/Generated/Buildings/<Name>/SM_<Name>`, which the 13 defs' `visual.mesh` now name, and the launchers' art is in `assets/guns.json`. **Next: the PC import (codex_prep, then GunArt twice), launcher grip and muzzle points from the models and a look in the game**; later, turret heads that turn (the parts are kept in the GLBs).
Races and wall climbing (sneed, 2026-11-19; `docs/design/races.md`, `docs/design/climbing.md`): sneed's race stats are
in the sim as lineages: **baseline** learns 20% faster; **Impid** (Emberkin) 90% less harm from heat, cold and fire, no
heat injury until 100 C past normal, +5% walk, +5% damage taken; **Orcoid** +10% melee, +10% hit points and blood,
-10% learning and work; **drow** +10% shot damage, dark vision, +10% work in the dark, never cooped up, nocturnal by
default, -10% aim and work outdoors in sunlight; **cat-strain** jumps x2, climbs walls x2, -20% fall and collapse
damage, every penalty a third worse. The player and starting colonists stay human; joiners and raiders roll a race.
**Wall climbing** for everyone: the outside face of a wall under an upper floor is a climb (0.15 of walking speed),
drawn on the face then mantling over the top; the Unreal part (GASP climb clip held to the climb, hands on the edge, cat jump x2) compiled and tuned on the PC in four rounds (#389). **Cat ears remade** as thin cupped pinnae with
tufts (`tools/makehuman/mh_common.py`). Ears got a fur skirt blending into the hair and clearer tufts (rebuilt on the PC). **Next: sneed tries a climb in play.**

Realistic explosions (sneed, 2026-11-19/20; Unreal only, `docs/design/blast-draw.md`): blasts were coloured balls on a
debug material, grey box debris and smoke gone in 3 s. Now a new `UBlastFxSubsystem` draws each sim blast as a **white
flash, a rolling fireball that cools to dark smoke, smoke that hangs 10 to 20 s and drifts with the wind, dirt thrown up, a
ring of dust racing out along the ground (shock wave), heat shimmer, glowing fragment streaks and embers, a shadow-casting
flash of light with an orange afterglow, and a scorch mark that fades over 5 minutes**; debris is soil and stone clods that
trail dust; molotovs get a splash of fire and black smoke. Fire and smoke are our own 8 x 8 flipbooks, ray-marched through
noise by a new `-run=BlastArt` commandlet (`BlastFlipbooks.h`, previews from `tools/blast_flipbook_preview.cpp`); damage and
sound unchanged. Compiled and pictured on the PC over 7 rounds (fireball, smoke, sparks, light and molotov fire look right; fire glows against the camera's exposure, as noon is EV 15). **Needs `-run=BlastArt` once. Weak: the scorch mark is placed (logged) but never shows on the PC yet; follow-up: the scorch first showed in PC round 8 (new `blast_scorch` picture) but as a soft blotch; now a starburst of soot rays with a pale dust ring (#399, PC round 10 good); the core now charred (ash, cracks, sheen, dying embers), needs `-run=BlastArt -force` and a PC look.**

Strand hair on our bodies (sneed, 2026-11-20; Unreal and tools, `docs/design/hair-physics.md` "Strand hair", "Growing our own grooms", "Near and far"): step 1 `StrandHairAttach` fits a MetaHuman groom onto any MakeHuman head (creator `-CreatorGroom=GA_Hair_Long`). Step 2: `tools/makehuman/grow_hair.py` grows our own grooms in Blender on the creator bases (LongStraight to the waist, LongWavy, Ponytail, Bob, Short, Buzz), combed with gravity and kept off the body; the `HairGrooms` commandlet imports them; `UStrandHairSubsystem` gives the nearest 6 people within 10 m strands in their own hair colour and everyone else the wig. 2026-11-21: sneed found the MetaHuman groom too big (fixed: set fit 0.85); grown hair follows head sliders (measured per morph); lower hairline; under-a-hat versions (`<Style>Hat`). First PC pictures: grown hair looks right with physics off, but the physics threw it out into a ball (it collided with the body's own physics asset, which stands proud of the skin); now it collides with spheres fitted inside the skin. Merged as #423. 2026-11-21: **Braid, Afro and Messy are grown too** (a real three-strand plait to the waist; a round afro of tight coils, no physics; a tousled short cut), so every creator style has strands up close. **Next: PC regrow on both bases, `-run=HairGrooms`, creator pictures of the new three; then a hat collision sphere once bodies wear hats, animal fur and manes.**

Hair rests on the body instead of pulsing off it (sneed, 2026-11-20; `docs/design/hair-physics.md` "Why it pulsed"): long hair and ponytails touching the back or shoulders were thrown off the body by their own collision push (kept as speed), fell back and were thrown again, so the hair flopped as if in a gust even standing still. Now hair that touches the body lands and stays, grips it and slides only when moved. Cloud tests: a still body's hair goes from never settling (260 cm/s after 10 s) to dead still. Merged as #408. Follow-up: the body hair rests on now also has **the small of the back, the front of the chest (a bust bar sized from the chest, so hair falling forward over the shoulders lies on it) and the hips**. **Next: PC before/after clip and `Pawns.HairDebug 1` pictures of the new shapes; MetaHuman strand hair comparison; more chains need the MakeHuman hair rebuilt.**

Long hair that obeys physics (sneed, 2026-11-19; Unreal and a plain C++ solver, `docs/design/hair-physics.md`): long hair clipped through the body because **the old hair swing knew only where the head was, nothing about the back, shoulders, chest or arms**, so any move of the body into the hair went straight through it. Now the long, bob, braid and ponytail styles are **strands that fall under gravity, keep their length, lag behind starts, stops and turns and settle, and are pushed out of capsules round the skull, neck, chest and upper back, shoulders and upper arms** that ride on the bones. The capsules are **fitted to each body** from its skeleton and the hair as styled, so hair at rest stays exactly as made and any body shape works; neighbouring strands keep the sheet of hair together. Full simulation within 25 m of the camera, only pushed out of the body to 50 m, as animated beyond (`Pawns.HairPhysics`, `Pawns.HairDebug 1` draws the capsules). 12 cloud tests (`HairStrandsTests.cpp`). Compiled and checked on the PC (`-CreatorHairDemo`, shadowboxing and sword swings from behind): hair went at most 0.6 cm into the body with physics, against 6.3 cm as animated, and swings with the arms. **Next: sneed judges it in play; then hits and wind pushing hair, and capsules for clothes.**

Melee hits, speeds, downed stabs and Tab (sneed, 2026-11-19, gun range feedback; sim, data and Unreal, `docs/design/lock-on.md` "Tab, flicks and landing blows"): **Tab now goes round every enemy**, nearest first, then the next nearest, and so on (it used to swap between the two nearest for ever), standing before downed, judged from where the camera looks; a new round starts after 5 s without Tab. **A quick sideways mouse flick** while locked on with melee switches to the nearest enemy on that side (`LockOn.FlickMouse`). The range locks on to its own targets through the sim (middle mouse works there too now). **Swings are faster**: club twice as fast, every other melee weapon half again as fast (tuning.json). **Swings land unless dodged**: the player's swing takes its lock even a little past reach (you walk into it), or the enemy just ahead, and a target that only shuffled is followed to the blow. **Enemies dodge by skill**: they read swings quicker and then parry, step back, sidestep or roll (35% to 85% of the time by Melee skill). In first person a blow at a downed body now drives down into it. Merged as #378 after PC melee and gunrange passes. Gun range flick check (2026-11-20): it now names who a flick could go to and doesn't fail when nobody alive is left beside the lock.

Realistic dismemberment gore (sneed, 2026-11-19; sim and Unreal, `docs/design/body-health.md` "Part F as built" and "Gore"): **damage past 0 now piles up**: a limb or head past 0 keeps every hit point of damage beyond it, hit after hit, and once the body is dead a part with a quarter of its hit points piled up comes off (13 for an arm or the head, 19 a leg, 25 the torso), so many knife stabs at a corpse take the arm off, not only one huge killing blow; the torso (which throws off head and limbs) still needs one hit big enough on its own; a limb that heals back above 0 starts again; the blow that kills also takes off any limb already battered far enough past 0. **Corpses take hits again** (bullets, the player's drawn aim, swings and blasts; fire and falls still don't), without staggering or crediting anyone. **Stumps are no longer red dots**: the cut limb is squashed flat at the joint instead of shrunk to a point, on the body and on the severed piece, and each flat end gets a stump cap: torn skin rim in the pawn's skin colour, yellow fat, wet uneven muscle, the broken bone with marrow sticking out (two bones below the elbow or knee; spine, cord and windpipe at the neck), and blood keeps dripping for about 2 minutes. Tests in `BodyZoneTests` ("damage past 0 piles up"). Merged as #377 after three PC picture rounds. **The stump mesh was drawn back to front until round 15** (its triangles wound the wrong way for Unreal, so the meat was culled or black and only the skirt's inside showed as a hoop); fixed, and on the PC every stump now shows a full cross-section (skin rim, fat, muscle, bone, marrow). Clothed caps also sit at the measured bulge of skin and sleeve and fit the measured sleeve width (logged per mesh as "bulge ... wide"). Next: rougher, wetter, less even rings (PC round 16). Rounds 4 and 5 (tuning): the stump stands out in front of the sleeve's or skin's own rounded end, measured from the meshes' skin weights (fallback `Gore.ClothLift`), its rim a soaked-red cloth band at the limb's width; wider, brighter fat band, bigger bone ends, lighter wet muscle; the head close-up looks into the neck from the side. Smoke `hurt` close-ups clear the plants round the pieces and the corpse and bring a fill light (they were blocked or black in shade). **Next: PC build, smoke `hurt`, look at the `dismember_close` pictures.**
Fences, animal beds and slavery (sneed, 2026-11-19; sim and data, `docs/design/husbandry.md` "Fences", "Animal beds", "Revenge on a failed taming", `docs/design/prisoners.md` "Slaves"): **fences and fence gates** (Structure): people step over a fence and walk through a gate, no animal crosses either, and a fence ring with a gate is a pen (a tame animal outside its own pen may come in through the gate). **Animal sleeping spots, sleeping boxes (small animals) and animal beds**: each tame animal takes the nearest free one in its zone, sleeps on it, rests on it when hurt and heals as in a bed. **A failed taming** can turn wolves, bears, cougars, rhinos (30%) and boomalopes, ostriches (10%) on the handler (wiki numbers). **Slavery** (Ideology): prisoners have a will; the modes `Enslave` and `ReduceWill` wear it down and enslave; slaves work (not as warden, hunter, artist or researcher, at 85% speed, never drafted), their suppression falls by the wiki's brackets and wardens suppress them, low suppression brings rebellions by the wiki's factors, and the player can emancipate or release a slave (`SetPrisonerModeCommand` "Emancipate" / "Release"). Snapshot `will`, `slave`, `suppression`. Tests: `Tests/SlaveTests.cpp`, new cases in `HusbandryTests.cpp`. **Next: buttons in the new game UI (Prisoners screen modes Enslave / Reduce will, a slave row with suppression, Emancipate and Release) once "Get the new game UI merged" lands; that needs a PC build.**

Elden Ring roll camera (sneed, 2026-11-19; Unreal, `docs/design/shooter-feel-draw.md` "Roll", `docs/design/lock-on.md` "Facing and movement"): in third person **a roll no longer ducks the camera** (it dropped 55 cm and tipped 9 degrees, which looked like zooming in). The camera now **follows the body softly**, barely while running and more in a roll, so it keeps its height and distance and glides after the tumble; exact while aiming; first person keeps the dash. **Locked on, the view eases** to the enemy instead of a fixed 360 degree a second spin, and **after a roll it swings back over half a second** instead of whipping round. Smoke test `feel` phase `feel_roll` now checks no duck and a soft follow that settles. **Next: compile and try on the PC.**

Windows in any wall (sneed, 2026-11-19; sim, data and Unreal, `docs/design/windows.md`): **a window can be cut in any wall for free**: pick *Window* on the Structure build tab and drag along a wall, and a builder does it in a few minutes (*Fill in window* puts the wall back). The wall still holds the roof and the room stays a room, but pawns **see and shoot through** the window over its 0.9 m sill (which gives cover like sandbags), lamps shine out, and **the sun lights the room** behind it (80% of the daylight right inside, fading over 6 m, dark at night). The first bullet, grenade or blast **breaks the glass** (with a shatter sound) and flies on; the Window tool glazes it again. Drawn as an opening with a frame, a stone sill and a see-through pane that casts no shadow. On the PC the walls look right, but the room at noon was far too dark next to the bright outside, so each window near the camera now throws a soft daylight light into the room (as bright as a patch of sky, following the day and the weather), and the camera's eye opens up 5 stops more under a roof (`exposure.indoorBrighterEV` in `data/look.json`). Sunbeams through windows lay sharp sun patches on the floor (checked on the PC), and while you are inside the air near you shows a little dust lit only by the sun (`indoorDust` in `data/look.json`), so the beams draw soft shafts while the outdoors stays clear. Next: the PC `sunbeams` shots to tune it.

Roads and bridges (sneed, 2026-11-19; sim and data, `docs/design/roads-bridges.md`): **a map made for a world tile with roads now has them**: one road in from each side the world map shows a road on, meeting near the middle, routed round rock and hills and across water at the shortest crossing (packed dirt 3 m, flagstone 4 m, broken asphalt 6 m), and **an old stone bridge wherever a road crosses water**. **Bridges can be built** (RimWorld numbers): a wooden bridge (12 wood, 100 HP, shallow water, marsh, mud, gone at once under a 35+ blast) and a heavy bridge (14 steel, also over a river's deep water, blast-proof). A bridge deck can be walked at its own height over deep water; when a span is destroyed pawns path round the gap, items over deep water are swept away and anyone standing there swims ashore; rebuild by planning a new bridge. **Next: the Unreal part (deck drawn at its height, road surfaces in the terrain), then real bridge models with debris when a span breaks.**

Weapons held for real, arms that can't bend wrong (sneed, 2026-11-19; sim, data and Unreal, `docs/design/weapon-hold.md` "Weapon first, then the hands", "Arms that can't bend wrong"): **the weapon is placed first** (a gun aimed puts its sight on the eye line, in first person on the screen's centre; a rifle at the ready has its stock in the shoulder; melee at a chest guard; per hold style, `places` in HoldStyles.json), **then both hands are pinned to its grips** by one arm solver with **human joint limits** (elbow a hinge 0-145 degrees pointing down and out, never stretched, forearm twist 85, wrist 70 and 28 sideways). The old way let the clip's hand place the gun and turned the whole first-person rig to line the barrel up. The elbow swings round to where the wrist can hold the grip (a rifleman's raised trigger elbow), the support hand may turn round a round fore-end or shaft, the shoulder comes forward and the chest blades for a far grip, and the fingers close round the grips. A rifle's front hand is under the fore-end, a pistol gets the other hand cupping it. First-person melee swings move the weapon along an arc and the hands follow. Tests `ArmPoseTests` (20,000 random grips all inside the limits) and `WeaponHoldTests`; smoke `gunrange` now checks both arms on every frame and fails on any joint out of range, and pictures every gun in both views. Eight PC rounds: compiled, smoke `gunrange`, `melee` and `motion` pass, no arm outside human limits in 47,000 hand-frames. Polish (#402, 2026-11-20, PC runs 9-13): the first-person pistol is visible and aimed at arm's length (sight 50 cm) with the support hand cupping the grip hand; the front hand wraps round the fore-end; **aiming turns the body with the view** (it used to keep its old facing, so the rifle pointed off screen); the over-the-shoulder aim camera sits 45 cm right and 8 cm up. Left: long hair still covers a rifle's stock and support hand in third person; the real grenade launcher model (#379) brought its own aim points and still needs a first-person look.

Shots go where the crosshair is (sneed, 2026-11-18; sim and Unreal, `docs/design/aiming.md` "Shots go where the crosshair is"): bolt-action headshots missed because the crosshair was checked against the sim's stock 1.80 m upright dummy, not the body on screen, and the player's spread was a fighter's. Now **the player's crosshair is traced against the body as drawn this frame** (bone-to-bone capsules on the animated mesh, named by body part), the shot carries the pawn, the part and the spot, and **a bullet passing within 7 cm of that spot hits that part**; one that misses the spot meets the stock hitboxes, walls and ground as before (deterministic: the spot is in the command, saves and replays). **The player's spread is now tiny for every gun** (about 2.4 cm at 30 m; it was 25 cm for the bolt-action and over 2 m for the autopistol, which is why some guns hit and others didn't). **Hitboxes scale with each body's height.** Tests "Crosshair" in `AimingTests`. **Next: the PC build and a range check (aim at heads with each gun at 10, 30 and 60 m); then fighters' and melee hitboxes posed from the clips.**

Idle pawns stand still for good, no animation resets (sneed, 2026-11-18/19; Unreal, `docs/design/pawns.md` "Standing still" and "No pops"; PR #365): **the shuffle came back because motion matching still searched the sample's idle and turn-in-place clips whenever a pawn was nearly still**; those databases are gone, and so are the starts and pivots (their "reface" clips spun the legs round under the body when setting off or turning back). Standing pawns play **four measured Mixamo standing idles** (feet move under 0.3 cm), a random one every stop, drifting every 14-40 s to another; **feet are held where they stopped** (legs bend to reach); **standing turns twist the upper body**, and past 40 degrees take **two small steps**. Motion matching keeps 12 blends (dropping one half shown was a pop), jumps at most every 0.15 s, and plays clips at 0.6-1.6x so feet keep up. **Hit reacts play on the upper body**, a **second swing blends from the first**. Smoke test `idle` (pops, foot slide standing/turning/walking, hits, swings; logs `IDLETRACE` lines for every bad frame). First PC run (2026-11-19) failed on pops in start/stop/reface clips, foot slide and no idle drift: fixed in the cloud, limits unchanged; the `motion` test now takes each phase's idle hips from the idle actually playing. Second PC run (c5424cb) still popped at turns and idle loop points and picked `Stand_Turn` clips: now meshes animate after the sim moves them (`TG_PostUpdateWork`), turn/pivot clips and run clips at a walk are banned from motion matching, idles blend over their own loop point, and **walking feet are locked while down**; the melee shield check now uses the shield's average raised place. Third PC run (13d0f2e): stand phase clean, no turn clips; feet popped where the walking lock started dragging a held foot at full body speed, and the hips drifted off the sim position in staggers and after rolls: the lock now never changes a foot's speed at once, hips are kept within 8 cm of the sim position, the drawn facing eases round fast turns. Fourth run (44cd538): the hips' pull acted while a roll or knockdown still blended out (hips up to 2 m off): it and the feet holds now wait for whole-body clips to finish. Fifth run (33b06b6): melee, hurt, pawns pass; roll start 17 cm off, standing toes slid 4.5 and 11 cm, walking feet popped and slid 56 cm/s. Found: pawns were sometimes moved by the last frame's time (tick order), so their speed wavered 20% frame to frame; now fixed. Also the hips' pull moved under the clip blend, feet held by heel or ball and keep their facing, play rate and hit lean eased. Sixth run (01156e3): motion, melee, hurt, pawns pass; idle failed only on walking pops (hips hitting the 8 cm pull hard, running feet taken for landings) and one 4.7 cm standing toe slide: hips pull eased, landings need a slow foot, over-reached standing feet step. Seventh run (109c0f0): standing step spun the toes (stale facing), melee holster 4 cm off: step facing fixed, foot turn sprung, no hips pull over idles. Eighth run (51056f6): only idle fails (running lift-off pops, jitter through lunges, a 7.4 cm toe slide): clips play at the drawn moment, lift-offs keep their speed, foot turn fed forward. Ninth run (0bc9c68): idle errors all lower, worst left are free running feet at the clips' own 30 fps keys: locomotion pose now eased over one key's time (a326cc2: fewest errors; a run without the easing was worse, so it stays). Left: spikes in running starts and AI lunges, a ~5 cm toe slide in fights, walking slip ~44-52 cm/s (limit 25); **merged 2026-11-19 on sneed's choice with `idle` still failing** (motion, melee, hurt, pawns pass). **Next: follow-up thread for the running-start foot blips, AI lunge jitter, fight toe slide and walking slip, then the gun range rebuild.**

Coolers in walls and low power at the target (sneed, 2026-11-19: "refrigeration, coolers", power audit; sim and data, `docs/design/temperature.md` "The cooler stands in a wall"): **the cooler is now RimWorld's**: 1 x 1, built into a wall (it holds the roof and splits the rooms), it cools the room it faces and blows 1.25 times that heat out of its back, less the hotter the back is (none past about 170 C); facing the open, or with a blocked side, it does nothing. Default target 21 C; a freezer is a cooler set below 0 (a 3 x 3 room holds below 0 on a 35 C jungle day). **Heaters and coolers draw a tenth of their power while they idle at their target.** New shapes in the data for power conduits, switches, solar panels, wind turbines, the chemfuel generator, vents, the cooler and the passive cooler (conduits are no longer one-metre grey blocks). Tests in `TemperatureTests`. **Unreal (same PR, compiled on the PC):** Power and Temperature toggles at the bottom right of the overseer screen (`docs/design/panels.md` "Power and temperature views"): grid-coloured dots on every powered building (green has power, red none, grey off), generator watts, battery bars, a grid list (made, used, stored, SHORT); room temperatures over each room and coolers' cold/hot sides; a selected building's power panel with Switch on/off. Conduits are drawn as joined cable runs and walls join coolers and vents (`docs/design/building-draw.md`).

Earthworks and ground fit (sneed, 2026-11-18; sim, data and Unreal, `docs/design/earthworks.md`): **plans no longer dig the moment they are placed**: the ground under a plan only moves once a builder starts work, and the builder **digs or fills it first, about a second (at 1x) per quarter metre per square metre**. **Sandbags, barricades and traps lean with the slope** and never dig; **furniture, benches and turrets can't be planned on ground rising more than 25 cm** ("too steep: level the earth first"). **Open ground between walls** (inside an L, corridors, walls up to 6 m apart) is planned flat with them; roofed rooms too, all as pawn work (the new Earthworks job, Construction). **Level earth** and **Cancel earthworks** tools in the Structure tab (height from where the drag starts, Raise/Lower 25 cm buttons, at most 6 m from the ground). Grass and bushes go where the ground moves; trees in the way are marked for cutting. **Stuck pawns** walk through walls for 3 s after 10 s stuck; **F12 Unstuck** for the player (5 s standing still, then the nearest clear spot). Ground cover and rocks tilt to the slope. **Moonlight brighter** (full moon 3 lux, exposure follows the dark less). Also fixed: a save with a pawn taking up a floor could not be loaded. Until the Unreal part is compiled, the digging already shows on screen (the ground redraws as before) but there is no Level earth button, no F12 and sandbags don't tilt yet. **Next: apply the project files' `earthworks/unreal-earthworks.patch` on the PC, compile, smoke `orders` and `buildings`, open a PR (tilted sandbags, Level earth tool and its amber rings, F12, ground cover), then sneed tries it. Ledge climbing/vaulting is a BACKLOG idea.** Smoke fixes after it (2026-11-19): `handson` keeps its steel on a stockpile, because the player's colonist auto-picks loose steel up; `buildings_new_sim` allows the 17 ancient walls that seed 7 starts with.

Grenades, launchers and molotovs (sneed, 2026-11-19; sim, data and Unreal, `docs/design/explosives.md` "Molotovs, launchers and the player's throw"): **molotovs burst where they land** and set the spot alight (fire then spreads through grass and trees, and rain puts it out); a new **grenade launcher** lobs frag shells in an arc; the triple and doomsday **rocket launchers** get their own launch sound and smoke trails; launchers have placeholder box shapes until the Codex/Fab models land. Player: **G** in third person while locked on throws at the target at once, otherwise **hold G** to see the arc and blast ring and let go to throw; **R** switches frag / molotov; the HUD shows the grenade and count. Molotov blasts draw as a fire splash. Range: grenade launcher and rocket launcher on the rack (keys 5 and 6, melee now 7 to =), five frag and five molotovs on the belt, topped up. **Unreal part needs a PC compile.**

Flat maps for base building (sneed, 2026-11-19; sim, `docs/design/mapgen.md` "Flat ground"): the local map (192 m and up) is now **mostly flat open plain** instead of rolling bumps everywhere. Hills sit together in **a few big hill areas** covering about **15% of a flat tile** (20/25/30% on small-hills, large-hills and mountainous tiles: the world tile's hilliness is now used), rising gently from the plain to rolling hills with **bare rock on the highest tops** (about 4% of the map: less stone and ore than before, which was 15-30% rock); a few lakes; hills and lakes keep about 150 m clear of the middle where colonists land; river banks widen where the ground is high, so no cliffs. Measured on seeds 42, 7, 1 at 1 km: **76% of 16 m building plots are flat within 1 m (was 0.1%)**, under 2% of walkable ground is steeper than 0.5. Saves on maps of 192 m+ from before no longer load. New `Map::hillGround(cell)` for the ground props thread. Pictures: `flat-maps/before_after_heights.png` in the project files. **Next: sneed tries a new rainforest start (needs a fresh playtest build; nothing changed on the Unreal side).**

Lock-on, Elden Ring style (sneed, 2026-11-18; sim and Unreal, `docs/design/lock-on.md`): **every swing at a standing target goes at its focus point**: the chest, **the head for punches**, the nearest body part on a big creature (bear and up); the real swept blow still decides what it hits. Locked on with melee, **A/D walk a circle round the target** at the same distance, S backs off still locked. **With a gun the lock stays but the body and view aren't turned**: free aim. The lock lets go **3 s out of sight**, or (Unreal) when **turned and moving away** for 0.75 s (with melee: sprinting away). AI: a fighter hand to hand **turns on a nearer enemy swinging at it at once**; **gunmen backpedal** from a man rushing in without a gun and shoot him between steps. Sim tests pass (`LockOnTests`); Unreal part not compiled yet. Next: a PC compile and sneed tries it in the range; then the mouse-flick target switch and the head marker for fists.

Team play without fixed squads (sneed, 2026-11-18; sim and data, `docs/design/team-play.md`): fighters on a side now **play together without squads**. Each one always knows where the friends near it are and what they are doing, and picks its own part every half second, F.E.A.R. style: **suppress** when nobody near is shooting its target, **flank** round the side the target's cover doesn't face when a friend is pinning it (at most two, one each way), **push** in (and sprint) when the target is hurt, backing off or its gun has gone quiet on its cooldown, a melee fighter **charging instead of waiting** when a friend is already at the target and **going round to the far side** of it, and **fall back** when friends drop round it. Close enemy shots **keep heads down** (cover counts more). How bold each pawn is comes from its side (raiders bolder), traits (Brawler, Bloodlust, Tough up, Wimp down), skill and a seeded roll of its own, plus a fresh roll each plan, so fights vary but replay the same. Fighters **shout call-outs** ("suppressing", "flanking left", "pushing", "falling back", "man down", "enemy down") as `PawnAction Callout` events. All the old rules still apply (fleeing, cover, weapon swaps, raid retreats, focus fire). **Off switch:** `"teamPlay": false` in `data/defs/Rules/FighterRules.json` puts the fighters back exactly as before. Tests `TeamPlayTests`. **Next: voice barks for the call-outs on the PC; sneed watches a raid.**

Move while swinging, staggers on walking legs, solid bodies, crawling (sneed, 2026-11-18; sim and Unreal, `docs/design/body-motion.md` "Upper-body clips and the player's free feet", "Bodies block the player"): **the player's own swings no longer freeze the feet**: the swing plays on the chest and arms and the walking keys keep moving the body (it used to snap back every second); the blow reaches as far as before. **Staggers and flinches play on the upper body** over legs that walk the stumble the body really makes, through a second animation slot (`UpperBody`) split at the waist; a lock-on or a clip keeps the facing so the legs step back or sideways. **The player can't walk through standing people** (slides round them, can always walk out of an overlap; bodies on the ground are stepped over). **Downed raiders crawl away from the player's colonist** even when it isn't drafted (before, nobody counted as a threat, so they lay still). Compiled on the PC; smoke tests pass (staggers: legs walk in 98% of frames, hips within 8 cm; torso-downed crawl; melee 12/12; range scripted run). **Next: sneed tries it hands-on** (swing while walking and walk into people are not covered by a smoke test).

Blood in the skin (sneed, 2026-11-18; Unreal, `docs/design/blood.md` "Blood in the skin"): blood on a MakeHuman body is now **painted into its skin texture** instead of decals stuck on it (they slid and clipped as the body moved and went into the hair). Each bloodied body near the camera gets its own blood layer; bullet holes, exits, cuts, stabs, bites and heavy blows paint a wound, soaked blood, spatter and runs down the body, drops landing on it paint splashes and a bleeding wound's run grows. Fresh blood is bright, glossy and a little raised, dries dark and matte, fades 3% every 10 s and washes off with swimming. Head wounds darken the hair. MetaHumans and animals keep the decals; clothes show no blood yet. Compiled and checked on the PC (gun range tour: 105 paints on 3 bodies, wounds now read from 10 m and more; fine spray no longer paints freckles). **Needs `-run=BloodArt -force` once (bakes the body position maps, the paint material, and adds the blood layer to the skin material). Next: sneed judges it in play; then blood on clothes.**

Combat range rebuilt on today's game (sneed, 2026-11-18; Unreal and data, `docs/design/gun-range.md`): `tools\play-gunrange.bat` now plays everything merged today: **no reloads** (bursts, then the thin yellow cooldown bar), **Tab** locks on (also to the range's own women) with the HP bar top middle, F1 lets go, the **six Codex melee models** (GPT 6.2 Sol: knife, gladius, longsword, mace, club, spear; FBX in `assets/raw/melee/`, GunArt imports them) held and swung by the first-person arms (raised into view), the runners and the brawler are run by the sim's own fight responses so they **sprint**, K new targets (N is sleep now), U stealth guards. Smoke test passes on the PC (39 shots, 0 reloads, Tab locked on, every melee weapon a model, blood and screams). Not seen in the test: the brawler charging and punching (she was shot down first); the HP bar names her "human".

Blood in the skin (sneed, 2026-11-18; Unreal, `docs/design/blood.md` "Blood in the skin"): blood on a MakeHuman body is now **painted into its skin texture** instead of decals stuck on it (they slid and clipped as the body moved and went into the hair). Each bloodied body near the camera gets its own blood layer; bullet holes, exits, cuts, stabs, bites and heavy blows paint a wound, soaked blood, spatter and runs down the body, drops landing on it paint splashes and a bleeding wound's run grows. Fresh blood is bright, glossy and a little raised, dries dark and matte, fades 3% every 10 s and washes off with swimming. Head wounds darken the hair. MetaHumans and animals keep the decals; clothes show no blood yet. Compiled and checked on the PC (gun range tour: 105 paints on 3 bodies, wounds now read from 10 m and more; fine spray no longer paints freckles). **Needs `-run=BloodArt -force` once (bakes the body position maps, the paint material, and adds the blood layer to the skin material). Next: sneed judges it in play.** Blood on clothes is written too (each wound soaks an uneven blot into the clothing over it, in `M_GrimeOverlay`; compiled on the PC), but MakeHuman bodies wear no clothes yet, so it shows once they do.

Combat range rebuilt on today's game (sneed, 2026-11-18; Unreal and data, `docs/design/gun-range.md`): `tools\play-gunrange.bat` now plays everything merged today: **no reloads** (bursts, then the thin yellow cooldown bar), **Tab** locks on (also to the range's own women) with the HP bar top middle, middle mouse lets go, the **six Codex melee models** (GPT 6.2 Sol: knife, gladius, longsword, mace, club, spear; FBX in `assets/raw/melee/`, GunArt imports them) held and swung by the first-person arms (raised into view), the runners and the brawler are run by the sim's own fight responses so they **sprint**, K new targets (N is sleep now), U stealth guards. Smoke test passes on the PC (39 shots, 0 reloads, Tab locked on, every melee weapon a model, blood and screams). Not seen in the test: the brawler charging and punching (she was shot down first); the HP bar names her "human".
Spear guard and thrust (sneed, 2026-11-18; sim, data and Unreal, `docs/design/weapon-hold.md`): the spear is held in a **low forward guard**, the point ahead where the body faces (new Pole grip; tilted by the hands at most 10 degrees up), and **thrusts with its own clip**, Mixamo's "Bayonet Stab" at chest height (downloaded 2026-11-19 with sneed's OK; 1.5 s, blow 0.73 s in, a 0.43 m lunge forward and back). `MeleeRules.styleAttacks` takes weapon names. PC pictures 2026-11-19: from behind and the side the shaft points ahead, but held 35 degrees up like a pike by the rifle idle's raised front hand, hence the 10-degree cap. **Next: a PC picture of the lowered guard and of the thrust; then sneed tries it in the range.**
Range follow-up after sneed's try (2026-11-18): **middle mouse** locks on and lets go (Tab still shuffles targets; Unreal's F-key debug views such as F1 wireframe are cleared in `DefaultInput.ini`); the Codex melee models are turned on import so the grip sits in the palm (GunArt `autoOrient`); **knife swings x3 faster, longsword/breach axe/spear/monosword x2** via per-def keys in `data/tuning.json` (`Things/<defName>`, paths through arrays). PC: compiled, smoke gunrange passes; third-person pictures show the knife, club, gladius and mace in the palm pointing right (the knife no longer floats); the spear is carried diagonally with its point up (wants a forward guard). Open: spear thrust in third person needs a Mixamo thrust clip.

Fight faces and downward blows (sneed, 2026-11-18; sim, data and Unreal, `docs/design/focus.md` "Faces" and "Blows at the downed"): a pawn **pulls a pain face for about half a second on every hit**, and **looks angry while it fights hand to hand** (swinging, blocking, locked on without a gun, fist fights), using the creator's own "In pain" and "Angry" expressions on the MakeHuman face shapes, brow wrinkles included. **A blow at someone on the ground plays a downward clip** through the body motion system: clubs and hammers the overhead smash (works now), knives a low stab, spears a low thrust, blades a downward hack, fists a stomp (MeleeRules `lowAttacks`; test in `BodyMotionTests`). All five Mixamo clips imported and measured; compiled on the PC, smoke tests `melee` and `gunrange` pass, the pain face shows on a hit target. **Next: sneed tries it (the angry face wants a close look in a fist fight); a smoke phase with a downed target would show the downward blows on screen.**

Melee by material, far shots and real ranges (sneed, 2026-11-17; sim, data, tools and Unreal): melee blows sound by what strikes what (**wood or steel weapons on flesh, wood, steel or stone**: parries, shields, armour, walls, rock); gunshots and blasts are **heard as late as sound travels** and turn into a low boom and echo with distance (far explosions a dull thud); every cue has a real hearing range (rifle 2.5 km, pistol 1.5 km, blasts 4 km, steel clash 160 m). Screams: every downing, and again when killed while awake (the quick second scream was blocked). `docs/design/sound.md` "Melee by material...". **Next: run `tools/sound_assets.py` on the PC for the new recordings, then sneed listens.**

Weapons and shields held properly (sneed, 2026-11-17; sim, data and Unreal, `docs/design/weapon-hold.md`): **one system for every weapon and shield, built once.** Each weapon says how it is held (a hold style: one-handed blade, club, two-handed blade, spear, pistol, rifle, bow, shield, or fists) and where the hands close on it (`hold.main`, `hold.off`); a new weapon needs only that (or nothing: it falls back by kind). The hands close on the grip on every body, the other hand goes onto two-handed weapons, the weapon rides its holster until the pawn is ready, and the upper body plays the style's stance, aim, block and reload clips over the walk. The melee swing set now comes from the style (MeleeRules `weaponStyle` map gone). **First person now has arms for melee, fists and shields** (no more switching to third person; the sim's swing clip plays on the arms, fists jab), and the arms show in the main game's first person (`View.Arms`). Shotgun: the left hand rides the pump; the reload keeps the barrel pointing ahead. **Carrying a downed pawn or corpse**: the body rides limp on the carrier's back (ragdoll held by the chest), the carrier stoops and holds its legs (`ThingView::carryingPawn` / `carriedBy`). Tests `WeaponHoldTests`, `check_defs.py` checks hold styles. **Next: the PC build and smoke tests (melee, gunrange, motion), check the SpearGuard clip path, then sneed tries it.**

Body health part F, the rules (sneed, 2026-11-17; sim, `docs/design/body-health.md` "Part F as built"): **death**: the head or the torso at 0, or two limbs at 0 with the head or torso at half or less. **Hurt arms slow attacks, hurt legs the walk**: half a percent for every percent under 50%, both limbs added. **Healing**: a body part left alone for 10 s with its bleeding patched gets back 0.1% of what it lost each second, double asleep; a limb at 0 stays on and heals. **Dismemberment only on death**: the killing hit went a quarter of the part's hit points over what was left: the arm or leg whole, or below the elbow or knee when the lower limb was struck, the head, or for a torso the head and all four limbs. Never the protagonist. Next: Unreal's cut limbs and ragdolls (PC), severed parts as items that decay.

Shuttle on screen (sneed, 2026-11-17; Unreal and data, `docs/design/shuttle-draw.md`): the Codex **VTOL shuttle** is drawn from the sim's shuttles: it flies in nose first from 160 m out, brakes to a hover with its rear engines swinging down, comes straight down on its eight belly jets with the gear coming out, spools down, and the door slides open with the step folding out; leaving, it climbs, tucks the gear, swings the engines back and flies off. **Jet flames**, a light under the hull, **dust** blown out from under it below 18 m, and the **grass leans away** from it (new `MPC_Downwash` in the plant materials). The roof hides with the other roofs in the overseer view so the cabin shows. Architect menu, Zones: **Landing zone** and **Remove landing zone** tools, drawn as amber tiles. Tuning in `assets/shuttle.json` (F6 reloads). New commandlet `ShuttleArt` (flame and dust materials); GunArt takes `-List=assets/shuttle.json` and emissive maps. Compiled on the PC; smoke test `shuttle` passes (shuttle lands in the painted zone, 10 flames, dust, grass push, door open). **Next: sneed watches a shuttle come in; tune the gear, door and step swings by eye in `assets/shuttle.json` (F6) if they fold the wrong way.**

Dismemberment on screen (sneed, 2026-11-18; sim and Unreal, `docs/design/body-health.md` "Part F as built"): what the killing blow takes off now **comes off the body and lies on the ground**. The sim remembers each severed piece (which, from whom, where) and lets it **rot away after 2 game days**; saved and in the snapshot. In Unreal the corpse's limb or head is folded away on the body, clothes and face, and the piece itself (the same skin and clothes) is thrown clear, tumbles and comes to rest. Smoke test `hurt` has a new `dismember` phase. Compiled on the PC, smoke test `hurt` passes there (wobble, limp, patch, crawl, dismember). **Cuts now have wet flesh and blood** (a red cap on each stump and piece, a gush at the cut, a splash where the piece lands), and the dismember test runs on the real dressed bodies so sleeves and trouser legs come off with the limb. Compiled on the PC, `hurt` passes on dressed bodies (#352; a dressed body folds the cut bones in its own animation, since hiding bones there crashed). The dismember picture is now taken after the pieces land. Next: pieces you can pick up (head trophies, heads on pikes that turn to bone over 4 days).

Overseer screen layout (sneed, 2026-11-14 and 2026-11-17; Unreal and sim, `docs/design/ui-layout.md` "As built"): the overseer view now has **RimWorld's bottom tab bar**, full width: Build, Work, Schedule, Assign, Animals, Mechs, Wildlife, Research, Quests, World, Inventory, with the speed buttons, Keys, Factions and Menu at the right and the date, time and weather just above. **Build** is a two-column category menu with search, tiles with hotkey letters, locked research greyed with a reason, and a strip with material, drag shape and cost. New tabs: Assign, Animals, Wildlife, Mechs, Research tree, colony Inventory with star pins (silver by default). Work tab has **work groups** (sim `SetWorkGroupCommand`, saved) and prisoner rows. Colonist bar shows face pictures. Selected panel has an **i** info window; hover readout bottom left. **Settings** (Menu) has pages Game, Display, Sound, Feel, Controls (where the hotkey menu goes). One look and two text sizes everywhere. The I inventory window no longer covers the clock or the hints. Brought up to date with main 2026-11-19 (landing zone and earthworks tiles in Build, key rebinding in Settings > Controls). New screens (2026-11-19, `ui-layout.md` "Screens"): Assign has Manage outfits, Manage areas (paint on the map), Medical (health report, care, operations) and Prisoners (mode, prison beds); a **main menu** at launch and in Menu: new colony with scenario, narrator, difficulty, seed and map size (the narrator was never switched on before), load a game, settings, quit. Merged 2026-11-20 (#380, all PC smoke tests pass at 1920x1080). Follow-up: a mouse button ImGui thinks is still held (stuck middle button) is let go when Slate says it is up; long Build tile names shrink to fit. Factions window (2026-11-20): goodwill bars with the hostile/ally lines, tech level, what each faction does, and **Call for a caravan** for allies (the comms console's request had no button before). Build tiles show **pictures of the buildings' own meshes** (2026-11-20). The bar's right-hand buttons are line icons (2026-11-20). Factions shows each faction's recent goodwill changes and why (sim goodwill log, saved). The **learning helper** (2026-11-20): 16 short lessons at the top right, each when it matters (hungry, strangers, a trader, cold...), Got it marks one learned; the book on the bar turns it on or off. **Next: UI polish from sneed's playtests.**
Idle pawns stand still (sneed, 2026-11-17; Unreal): a pawn standing where it wants to be now breathes in a calm **Mixamo breathing idle** (`A_ProMeleeAxeUnarmedIdle`, the creator's standing idle) with its feet planted, at a random point of the loop so a crowd does not breathe in step. Motion matching over the sample's idle and turn-in-place clips had kept picking weight shifts and little steps, so standing pawns shuffled a foot and swayed. Moving again, motion matching picks a start as before. `docs/design/pawns.md` "Standing still". **Next: a turn-in-place for standing pawns that turn a long way.**

Body health part E (sneed, 2026-11-16; Unreal, `docs/design/body-health.md` "Part E as built"): **a hit shows where it lands**. The struck zone (head, torso, an arm, a leg) is knocked along the blow and wobbles back in under a second, on top of whatever the body is doing, for bullets and melee, small hits too. A **hurt leg limps** (the body lurches over it), a pawn **patching** bends over the wound with a hand on it, and a pawn **downed by the torso crawls** instead of going limp. Playing a pawn: **H patches** your worst bleeding wound (the gun panel tells you when you bleed), and hits **on you** show as red numbers under the crosshair. New smoke test `hurt`. Next: part F, dismemberment and ragdolls.

Water W1 tuned, W2 bodies make waves (sneed, 2026-11-17; Unreal, `docs/design/water.md`): the water looked opaque because its murkiness was 100 times too strong (Unreal measures the water's depth in centimetres); fixed, so the **bed now shows through the shallows** and the channel fades to murky green-brown, the **white line at the shore is gone** (soft broken froth that follows the bank's real line) and the wet bed is a little lighter. Ripples are stronger but still faint (the ripple texture is weak; left). **W2 (bodies make waves)** is written and compiled: a 256 x 256 wave simulation round the camera that waders and swimmers push (`Water.Ripples`, `Water.RipplePush`, `Water.Param` to tune the water from the console), and **works**: a wader leaves rings and a wake that catch the reflections. The `water` smoke test now walks a wader and a swimmer into the river. **Next: W3 splashes; the W4 Mixamo clips (Treading Water, Swimming) are downloaded to `assets/raw/mixamo`.**
Guns rework: cooldown bursts (sneed, 2026-11-17; merged #344 with the Unreal part, `docs/design/aiming.md` "Cooldown bursts"): **guns no longer reload.** Every gun's shots are a store, three times its old burst (autopistol 3, revolver 3, assault rifle 9, LMG 18), fired at least half the old gap apart (a one-shot gun gets half its cooldown, so the autopistol fires every half second); the gun's cooldown is **hidden and starts at the first shot**, later shots don't add to it, and when it runs out the store is full again. Snipers, bows, launchers and the charge lance (`keepBurst`) keep one shot with the same cooldown. The player fires one shot a click (held: one every gap), fighters fire the whole store as a burst and then wait. Turrets get the shots too, their cooldown from the first shot. **Ranged damage is halved for now** (`tuning.json` projectile damage x0.5; explosions unchanged). The snapshot has the store and refill for a thin **yellow bar** (drawn by Unreal, with the muzzle flash and tracer starting at the drawn gun's muzzle; PC build, fights smoke test and gun range checked). Fighters hold the rest of a burst when a friend steps into the line; an extended magazine adds shots. CombatRules `cooldownBursts`; a gun marked `reloads` keeps its magazine. Tests "Cooldown bursts" in `AimingTests`. Muzzle flash and smoke are now small (a few dim wisps), with no flash or smoke shapes right in front of the camera (they looked like big white blobs in first person); the flash light stays. **Next: sneed tries it in the gun range.**

Blood look rework (sneed, 2026-11-17: "reddish spray-on, no splatter, not seen from afar"; Unreal, sim and data; docs/design/blood.md): every hit that draws blood lays a **splatter pattern on the ground at once** (a fan filled with crowned drops, tailed drops trailing out, a patch under bad wounds), never culled by distance; bigger full-strength marks on bodies and clothes; **all blood fades 3% every 10 s** from when it lands, the sim's blood piles too (gone after 5 min 40 s, indoors too; `filth.fadeSeconds`, save `roomstats` 2). M_GrimeOverlay now compiles as a material (vertex interpolator) and stays patchy instead of coating a body solid red. **Tuned on the PC over five picture rounds (2026-11-18):** the ground fan is carried by solid splashes and crowned drops (big near the body, small far out), pools are broken into splashes with drops round the rim instead of one glossy sheet, blood is less glossy and flatter, thin spatter is drawn more solid so it shows on brown soil; **bodies no longer get the all-over blood flecks of the grime overlay** (they read as a cow print; `Grime.BodyBlood 0`), their blood is the wound marks alone, drawn brighter and less pure red so a wound in open shade reads red, not black. Pictures: `C:\Users\thill\Downloads\blood-shots\after6`. The last body soak size (5.5 + 4 x force cm) is not seen on the PC. **Next: sneed judges it in play; any playtest build needs `-run=BloodArt -force` once. Weak: wounds on a body are small from 10 m and more; the gun range script's scope and swing pictures miss their target at 1920x1080.**

Kill feed and grief only through bonds (sneed, 2026-11-17; sim, data and Unreal, `docs/design/kill-feed.md`, decision 0011): every death flashes up at the **top left** as "Killer ➜ Target", each name on a band that fades to the right (**blue** the colony and its tame animals, **red** enemies and attacking animals, **yellow** wild animals, visitors and prisoners); a death that was nobody's doing shows "**Name killed**". Lines last 5 s, fade, stack under each other and slide up as the top ones go. A kill by the pawn you control plays a short **kill-confirm sound** (`Ui_KillConfirm`, made by `tools/sounds/kill_confirm.py`) and gets a white edge. Sim: a `PawnDied` event's `target` is now the killer (last bullet, blow or blast within a game hour, deaths from wounds only; `Sim::creditKills`, `killSideOf`, `feedName`, tests `KillFeedTests`). **Moods**: seeing corpses, seeing deaths and "a colonist died" are gone; only a lover, spouse, friend or rival dying (and seeing someone you care about die) touch mood. The combat range's gun list moved down to make room. **Next: sneed tries it in the combat range (`KillFeed.Test` shows sample lines).**

Focus, footwork and fight responses (sneed, 2026-11-17; sim, `docs/design/focus.md`): **Dark Souls style lock-on**: `FocusCommand` locks a pawn on to a target (Set), cycles to the next nearest enemy in front (Next, for Tab, WoW style) or lets go (Clear, for F1); a focused pawn faces its target while it moves, and the player's swing with no target goes at the focus's centre when in reach, or **down at a body on the ground** before it (snapshot `meleeLow`, for downward blows). Melee fighters without a gun lock on to their target within 8 m. **Footwork**: between its own swings a melee fighter steps round its enemy or back out of a blow it can't stop, more for skilled and Nimble fighters, less for raiders and the hurt, without ever delaying a swing; a fighter fresh from a swing follows an enemy that runs. **Fight responses** (`SetFightResponseCommand`): Attack (as before), Fists (fights back, unarmed too), Flee (runs 20 s when hurt, no fighting), FleeOnSight (runs as soon as it sees an enemy). AI fighters **sprint** (RimWorld 4/3 pace, with the controls rules) when they run from enemies, flee by their response or charge in to melee from 3 to 30 m. Snapshot `focusTarget`, `focusPlayer`, `footwork`, `fightResponse`, `sprinting`, `lowestPart` (worst body part, for the focus HP bar). Tests `FocusTests`. **Unreal (2026-11-18): Tab locks on to the next enemy, F1 lets go (Settings > Controls turns lock-on off); the HP bar of its worst body part shows top middle under the clock, a dot marks it, the camera keeps it ahead and focused bodies strafe facing their enemy.** Next: pain and angry faces, downward attack clips.

Controls rework (sneed, 2026-11-17; sim and Unreal, `docs/design/controls.md`): **every player key can be changed** in Settings > Controls (change keys), saved with the settings; code reads keys only through `Rim3DKeys` (`KeyBindings.h`). **Left Shift turns sprint on and off** (kept when you take over another colonist); **T rolls** in third person and **dashes** in first person (level view, hard blur, wider view); **Left Alt does nothing**; **F** is the one interact key (now also takes a weapon lying in reach); **O** switches to the overseer view and back (Tab is for the focus task); **Y** takes over the colonist you look at. **Resources are picked up by walking past them** (within 1.5 m, not from stockpiles, not chunks or food; sim `autoPickUp`, CarryRules). **AI pawns sprint only in a fight, fleeing or an emergency** (the focus task's fighter sprint plus rescues and firefighting, `Sim::pawnSprinting`). Tests `ControlsTests`. Keys for focus (Tab, F1, lock-on setting) and free hand mode (J, grip, look, reach; H stays patching) are in the list for those tasks. **Next: compile on the PC and sneed tries the keys.**

Wimp melee (sneed, 2026-11-17; sim and data): a Wimp's melee blows do 10% less damage (Traits `meleeDamageFactor` 0.9), on top of running to cover for 12-20 s when hurt.

Stealth on screen (sneed, 2026-11-18; Unreal, sim sound and data, [stealth.md](docs/design/stealth.md) "For Unreal"): in direct mode a yellow **"?"** floats over an enemy that is suspicious and a red **"!"** for 2.5 s over one that has just been alerted (`UFightSubsystem::DrawAlertMarks`). A soft sting sounds when a fighter grows suspicious and a sharp one when it is alerted (cues `Alert_Suspicious`, `Alert_Spotted`: placeholder tones). In the combat range **U** brings eight **unaware guards**, backs turned, to sneak up on (`-GunRangeGuards` starts with them); N brings the ordinary targets back. Not yet: a spoken bark, a crouch-sneak animation.

Stealth (sneed, 2026-11-17; sim and data, [stealth.md](docs/design/stealth.md)): fighters now have to **see or hear** an enemy before they act. Each has an alert state, **unaware, suspicious or alerted**. Unaware and suspicious ones see only inside a **120 degree cone**, less far **in the dark** (about 18 m at night) and at a **crouched** target; far off they are suspicious for a second before they are sure; within 8 m they are alerted at once and caught off guard. They **hear**: a gunshot 90 m (bows 15 m), a melee blow **8 m**, footsteps 3 m walking and 7 m running, none crouched. Whoever spots an enemy tells friends **within 20 m**; those it called call nobody. **Raiders, drafted colonists and alarm defenders are always alerted** and fight as before; a settlement's guards start unaware; on **another map (a mission)** one detection puts the whole side on guard for good. Left alone, others calm down after 30 and then 20 real seconds. `SetAlertCommand`, snapshot `alert`, event `PawnAction::Alert`, saves (fighters section 5). **Next: on the PC, a "?" and "!" over heads, a bark, and unaware targets in the practice range; then guards that look round and walk over to a noise.**

Muffalo model (sneed, 2026-11-17; Unreal and data): the free **Buffalo_A1** is imported for the muffalo (Animated3D, CC BY; sneed's source.zip unzipped in `assets/raw/fab/buffalo-a1`), textured, 2.9 m, facing forward in the `animals_close` shot. The free version has **no walk or run clip** (only idle, death, lying and a turn), so the muffalo **stays on the Quaternius bull** until the buffalo has walk and run clips (one line in `assets/animal_art.json` swaps it); an animal model with no walk clip now falls back on its idle instead of not drawing. Every FBX import now gets its material moved onto the skinned copy of the engine master (no black models). **Next: a buffalo with walk and run clips to stop the sliding; check raptor and T-rex feet in play.**

Corpses rot, with flies and maggots (sneed, 2026-11-14 and 2026-11-17; sim, `docs/design/spoilage.md` "Corpses"): every dead body except a machine now rots by the warmth it lies in, like food: fresh, rotting from 2.5 days, dried out (dessicated) from 25 (RimWorld's numbers); a cold room or a freezer keeps it. The snapshot tells the PC side the stage and how many flies (within 15 minutes of death, a full swarm after 6 hours, sitting on the body when it is cold) and maggots (from day 1) to draw. Cosmetic only: no mood or disease from them. Save section `corpses` 1, tests in `SpoilageTests`. **Next (PC): draw the flies, maggots and a darker rotting body; real models for the three hive bugs (brood scarab, brood delver, brood stalker = Goliath birdeater) instead of plain shapes.**

Dirt and blood on bodies (sneed, 2026-11-16; sim, data and Unreal; docs/design/grime.md): pawns now get **dirty legs** walking on bare ground (caked in mud and marsh), dirty all over from digging, planting, building or lying on the ground, **bloodied** by their own bleeding wounds (in their own fluid: red, yellow for insects, blue for machines) and **spattered with the victim's blood** when they land a melee blow, which also bloodies the **weapon**. Rain under the open sky, wading, swimming and (slowly) time wash it off; blood dries dark over ~5 minutes. Unreal draws it as one overlay material (`M_GrimeOverlay`, from `-run=BloodArt`) on skin and clothes together and blood on the held weapon (`UGrimeSubsystem`); body blood stains now also wash off when swimming. **Next: compile on the PC, run `-run=BloodArt` and look at a muddy, bloody fighter in daylight.**

Body health part D (sneed, 2026-11-16; sim): a person **downed by the torso** and awake now crawls away from enemies within 20 m, slowly (a tenth of a walk); downed by a leg or knocked out they lie still. The snapshot's `crawling` is for a crawl animation on the PC.

Shuttles and the landing zone (sneed, 2026-11-17; sim, `docs/design/landing.md`): a **landing zone** the player paints (`SetLandingZoneCommand`), and a 12 x 6 m **VTOL shuttle** (`Shuttle_VTOL`) that sets down in it, or with no zone or no room at a clear random spot 14 to 60 m from the colony, flattening grass, bushes and crops; trees, buildings, items, rock, deep water, roofs and slopes over 1.5 m stop it. 12 s down, 10 s up (real time); while landed it is an impassable building. Half of visitor groups and trade caravans now come by shuttle (step out at the door, fly off in it), and walking visits gather at the landing zone. Snapshot `shuttles` and `landingZone` are for the PC side; the 3D shuttle is a Codex job (`Rim3D_Codex/VTOLShuttle`). The Unreal part is in "Shuttle on screen" above.

Clip swings on time, checks follow the clips (2026-11-18; Unreal): the `melee` smoke test's swing phases now read the attack clip (its time to the blow, the hand's travel) instead of the old procedural swing; **a clip that fell behind after a hit-stop plays faster until it is back, so blows no longer show up to 3 steps late**; the `motion` test reads the hips at the end of the frame, as drawn (it was one frame stale, which was the roll's 15 cm), and the set-back no longer reads a frame ahead: hips within 1 cm while a clip plays. The three punch clips were missing from `C:\Dev\Rim3D` (copied in). Both tests pass on the PC. Open: the `melee` test's `shield` phase is flaky (0 blows caught on some runs; sim guard rules), and a swing still lands after the swinger is pushed into a stagger.

Punch clips (2026-11-17): fists now swing with **measured Mixamo jab, cross and hook clips** (`Motion_Unarmed_*`, 0.8 s each, blow at about 0.35 s). `MakeHumanArt -Clips -Only=<names>` imports single clips without rebuilding the whole set. Weapons following the hand during clips is done by the weapon grips work (hand-bone placement), not here.

Body motion on the PC (2026-11-17; `docs/design/body-motion.md` "The measured clips"): **23 real fight clips measured** into `data/defs/MotionClips` (roll, sidesteps, staggers, knockdowns, get-up, club/one-hand/two-hand attacks, all attacks under 1.6 s), and **pawns play the sim's clip with the hips on the sim position** (smoke test `motion`: within 4 to 7 cm, no pop). Bullets flinch on the spot (no flinch clips yet); attack clips that travel over 0.8 m are left out. **Next:** weapons follow the hand during a clip, punch and flinch clips, the creator demo, then the world step (trees, plants, loose props).

Body motion (sneed, 2026-11-16; sim, `docs/design/body-motion.md`): **clips really move the body and it never snaps back.** A roll, a sidestep, a stagger, a knockdown, a blast or a lunging swing now moves the pawn in the sim along the clip's own path, in 5 cm pieces, against walls, rock and other bodies (an equal body is shoved, a heavy one stops you), and the body stays where it ends. Staggers and knockdowns throw the body away from the blow. Melee swings pick only short clips timed to the hit step (no long flourishes), and how close a fighter stands follows its height, its weapon and the target's size (`MeleeSystem::engageDistance`). Clip paths are data (`MotionClips` defs, measured on the PC by `-run=MotionClips`); until they are measured people and animals get plain pushes. Next: the PC step (measure the clips, `ASimPawnActor::UpdateMotionClip` playing them, the creator's fight demo), then tree trunks, plant slow-down, loose props and bending foliage.

Water on screen, W1 (sneed, 2026-11-17; Unreal, `docs/design/water.md` "W1 as built"): rivers and lakes are now a **real water surface** instead of a blue floor: murky green-brown tropical water (Single Layer Water) that is clear at the edge, with ripples that flow with the current, foam at the shore and in fast water, refraction and Lumen reflections; the bank cuts the shoreline and the bed under the water is wet mud and sand. A **swimming body floats** with its shoulders at the surface (the camera follows) instead of walking on the bottom. Costs about 0.3 ms a frame. `Water.Enable 0` brings the old look back. New WaterArt commandlet (run once on each PC), smoke test `water`. **Next: sneed looks at it in play (play-rainforest.bat after running the WaterArt commandlet); tune clarity and ripples; then W2 (bodies make waves) and W3 (splashes).**

Water and swimming, sim (sneed, 2026-11-16; `docs/design/water.md`): water is now a **surface with depth and flow**. Lakes and rivers share one water table (13.2 m); river shallows slope up to the shore and banks no longer sink below the water, rivers flow along their course (1 m/s mid-channel). A body's depth is judged against its height: ankle and waist deep cost RimWorld's shallow water (30), chest deep its chest-deep water (42), past the shoulders it **swims** at 20% of a walk; the current speeds a wader downstream and slows it upstream. **The player's colonist can swim into deep water** (can't roll, shoot or fight there) and swims ashore by itself when let go; other pawns still only wade. Water 0.3 m deep puts out a burning body. Snapshot `waterDepth`, `swimming`; `Map::waterSurface`, `flowAt` for drawing. Tests `WaterTests`. **Next: PC part W1-W4 (real water surface with depth colour, refraction, reflections and flowing ripples; bodies making wakes and ripples; splashes; swim animation).**

Body health part C (sneed, 2026-11-16; sim, `docs/design/body-health.md` "Part C as built"): **poise**: a blow whose force (damage before armour, blunt counts 1.5x) is over 50 knocks a person down, then nothing can knock them down again for 30 s. **Staggers** only for hits over 10% of the struck zone's hit points, at most once per 5 s, for bullets and melee (replaces stopping power for people). Cut and blunt **swings sweep their arc** (30 degrees either side), so a blow meets a man beside the aimed line; stabs go straight, and a sidestep read in time still dodges. Also: people on their feet never walk slower than 40%, a hurt fighter whose side outnumbers the enemy 2 to 1 presses on, and falling-back fighters value cover more. Next: part D (torso-downed crawl), then PC part E (wobble, stagger animations, damage numbers).

Body health part A (sneed, 2026-11-16; sim, `docs/design/body-health.md`): people have **zones** with sneed's hit points (head 50, torso 100, each arm 50, each leg 75; organs scaled with them). **Downed** when the torso, head or a leg is under 25% or three zones are under 50%; **unconscious** with the head under 25% or 1000 blood or less (wakes above 1000); pain and RimWorld's capacity limits no longer down a person. A zone at 75% / 50% / 25% or less **bleeds 1 / 2 / 3 blood a second** from a **3000 blood store** (dead at 0) until tended; **blood comes back** at 10 a second from 30 seconds after the bleeding stops. The **protagonist** is never downed and dies when 100 hit points are gone over the whole body. Animals keep RimWorld's rules. **Part B**: a bleeding person **patches itself** (stands still 1 / 2 / 3 s by how bad the bleed is, then that zone stops bleeding); the AI patches only when no enemy has been seen within 30 m for 2 s, and a fighter bleeding under 1500 blood falls back to cover first; the player's pawn patches on `PatchCommand` (key to bind on the PC). **Wimp** is now psychological (sneed): hurt in a fight, a Wimp runs to cover for 12-20 s, then fights again. Tests in `BodyZoneTests`. **Next: part C (poise knockdowns, staggers at most every 5 s and only for hits over 10% of a part, swings that hit along the whole arc), D (torso-downed crawl); the melee smoke test's enemy is now a dummy that doesn't defend.**

Dinosaurs on screen (sneed, 2026-11-16; Unreal and data): the **raptor** (Ferocious Industries' PBR Velociraptor FBX from sneed's Fab library, 3.6 m, rusty-brown Pattern C skin, idle, walk, run, eat and death clips) and the **T-rex** (Animal Animator's science-based Tyrannosaurus, fitted to 12 m, idle, walk, run) are imported by the AnimalArt commandlet and stand textured, facing forward in the `animals_close` smoke shot (T-rex behind the row; size check now allows 13 m). The commandlet can import a colour map for an FBX model and moves FBX materials onto a copy of the engine master with skeletal and morph-target usage flags (without it the raptor drew black). Rulo's velociraptor has no rig or clips: not used. The free Buffalo_A1 never landed in `assets/raw/fab/buffalo-a1`, so the **muffalo is the Bull again** (scale 1.05) until it does. **Next: download Buffalo_A1 (source.zip) into assets/raw/fab/buffalo-a1, fill its clips and point Muffalo at it; check raptor and T-rex feet sliding in play (walkCm/gallopCm guesses); attack clips (raptor Bite/Tackle, T-rex 04_Attack).**

Raptors and the tyrannosaurus (sneed, 2026-11-16; data, a test and Unreal art): two new wild predators, not in RimWorld so **every number is ours**: the **raptor** (body size 1, fast, packs of 3 to 5, sickle claws) and the rare **tyrannosaurus** (body size 6, tougher than a thrumbo, 45-power bite, turns on whoever hurts it). Both live in the **tropical rainforest** (commonality 0.1 and 0.02), with meat, leather and placeholder tone sounds. They use the four-legged body and hitboxes until a two-legged animal body exists. Art: see "Dinosaurs on screen" above. The **muffalo will switch to Animated3D's free Buffalo_A1** (Fab, CC BY; entry ready in `assets/animal_art.json`) once sneed's download of it is in `assets/raw/fab/buffalo-a1`; until then it stays on the Quaternius bull. The thrumbo stays on the white horse: Fab has no free lookalike (sneed shelved it).

Realistic blood (sneed, 2026-11-16; sim and Unreal, built and `fights` smoke test passing on the PC): a new `UBloodSubsystem` draws every fight's blood from the sim's hits. A bullet throws a small back-spatter at the way in and, through and through, a cone, a jet and a mist cloud out of a bigger exit; a blade throws a cast-off fan along its path; blunt blows, bites, stabs and blasts each their own; all scaled by the hit's force. Glossy drops fly, slow in the air (small ones sooner), fall and splash on ground, walls, things and other bodies, the splat stretched by the angle it came in at. Wounds (hole, torn exit, gash) stick to the bone; a bleeding wound drips at the sim's bleed rate, runs down the skin, spurts with the heartbeat when very bad, and a downed or dead body bleeds a spreading pool. After sneed's gun range try the ongoing bleeding is off for now (`Blood.Bleeding 0`: blood only on the hit), the tissue bits are off, the mist is finer, and each hit leaves a soaked patch round the wound that shows on clothes. Stains stay until rain washes them (outdoors) or a colonist cleans the cell, and dry from wet red to dark brown over 5 minutes at 1x; the sim's filth (blood, dirt, vomit, ash) is drawn too. Sim: each body bleeds its own fluid, `Filth::bloodKindOf` (new InsectBlood for chitinids, MachineFluid, blue, for machines), Filth defs got a `look` with wet and dry colours. Assets from the new `-run=BloodArt` commandlet (procedural splat atlas `BloodSplatAtlas.h`, decal, drop and mist materials); without them the old simple blood draws. `docs/design/blood.md`, test "Filth: each body bleeds its own fluid", smoke test `fights` checks the blood. **Next: a close daylight look at a fresh hit (the night test scene hides it), sneed tries it; then hook the creator demo's own blood to it once its branch takes main.**

Shot grunts and last screams (sneed, 2026-11-16; sim): a woman now grunts at hard **gunshot** hits too (same 50%, over 3 damage, once per 5 s), screams every time she goes down, and if she is killed while lying downed and awake she screams once more about half the time (never when knocked out). **Next: sneed listens in the gun range after a rebuild.**

Lovin sounds, birds and mute keys (sneed, 2026-11-16; sim, data and Unreal): a fourth scream; sneed's six **lovin recordings** play 10 s into a lovin at the bed (man and woman: any of the six; two women: the three women's; two men: none) and fade when it ends; walls and shut doors now keep sound in (-12 dB each, was -5), so a closed bedroom is silent 10 m away. **Tropical birds**: short calls from many species at dawn, dusk and as rain comes, on about 3 days in 5 and never over 2% of the day; rainforest **day and night beds**. **Ctrl+M** mutes music, **Ctrl+S** all sound. `docs/design/sound.md` "Lovin, birds...", tests in `SoundTests`. **Next: sneed listens.**

Gear sized to the body (sneed, 2026-11-16; Unreal, one sim helper): **weapons and shields now sit where each pawn's
hands, hips and back really are** (all their places were measured on the 1.80 m man, so a 1.58 m woman held her gun at
her chin), and they are drawn **half as much bigger or smaller as the body** (LooksRules `gearSizeFollow` 0.5: her sword
6% smaller, a 1.96 m hulk's 4.5% bigger), so they stay real-sized but in proportion. Clothes and armour already followed
the body (skinned to it). The protagonist's first-person eyes and camera pivot follow their height. `docs/design/gear-size.md`,
test in `LooksTests`. **Next: first-person arms and weapon, and hands on the grips, come with the phase 4 combat animations.**

Rest and sleep rework (sneed, 2026-11-16; sim and data): **rest now works sneed's way**. Awake it falls 40% over a 16-hour day (0.6 a day), a night in a bed gives back 50% (1.5 a day lying down, 40% on the ground), so pawns catch up after a short night. Nothing happens until rest reaches 0: then the Exhausted mood and **25% less performance** (work at 75%, aiming, cooldowns, reloads and swings 1/0.75 as long, shooting accuracy x0.75; walking is not slowed). Pawns still go to bed every night (below 85% in a Sleep hour) and get up once full; outside the Sleep hours they nap only below 10% (Work hours: at 0) and get up at 50%. The Drowsy and Tired stages are gone. **The protagonist has no rest need** (held full, -1 in the snapshot, never sent to bed): sleeping only passes the night, Palworld style. New `SleepCommand{pawn, bed, wake}`: the colonist under control lies down in a bed within reach (or on the ground) from 18:00 and the night is skipped to 6:00 with the colonist still under control; refused by day or with a threat, ended by a threat, a fire or getting up (`docs/design/needs.md` "Rest", "The protagonist sleeps the night away"; tests `RestRulesTests`). F5 quicksave was already in the game (F9 loads). Year runs, six seeds: 8,5,5,8,5,6 = 37 alive (39 before; keeping pawns in bed till 6:00 gave 20, so they get up once rested). Unreal: in pawn mode **F on a bed** or **N** anywhere sleeps from 18:00, the screen darkens with the clock running while the night passes, and W A S D, N or Esc get up (compiled on the PC, smoke tests pass). **Next: sneed tries sleeping through a night in play.**

Creator folded into main (sneed, 2026-11-16; Unreal, tools and a little sim): the `makehuman-characters` branch is merged, so the **character creator, MakeHuman bodies and hair, jewellery and markings, the seeded pawn randomizer, the creator WEAPONS window and fight demo, and the mocap/Mixamo clip pipeline** now live in the main game, and every demo and the playtest build come from one place (`C:\Dev\Rim3D`). Two clashes were settled: the protagonist's sprint now also takes the sim's load/hunger move factor, and the `creator` smoke test keeps its UI screenshots. The sim gets one animation-only field, `Mover::pace` in the snapshot (`ThingView::pace`, not saved; test in `MovementTests`). Generated creator assets are not in Git: on a new checkout run the steps in `docs/design/makehuman.md` (or copy `game/Content/Rim3D/Generated/MakeHuman` and friends from an existing build). Creator work now branches from main.

Look fixes (2026-11-16; editor commandlets only): far pawns' **hair cards** drew as a pale lump because `M_PawnHairCards` failed to compile (its coverage sampler is linear and the node had no default texture, so the engine's sRGB default was refused); it now has a linear white default `T_PawnHairCardsDefault` and the copied coverage maps are kept linear. The **mossy rocks and boulder** drew in the default material (grey boxes): the glTF import puts them on an engine master without the Nanite and instanced-mesh usages, so the FoliageMaterials commandlet now gives the rocks solid, still copies on `M_FoliageTex` (like the trees) and the rock scatter uses them. **After pulling, rerun the PawnFaces and FoliageMaterials commandlets.**

Real-time combat, phases 2 and 3 (sneed, 2026-11-16; sim): an AI fighter that would sidestep a **heavy blow rolls clear** with the player's dodge roll (at most one roll every 6 s; light blows still get a sidestep), and a fighter **holds its swing at a raised shield or parry** facing it for up to 2 s instead of hammering into it, then presses. A colonist going about its work who is **hurt by an enemy** drops the job whatever its defense role: armed, it fights back from cover with the attacker known; unarmed, it runs for shelter; being shot sounds the alarm (not when the player silenced it, nor for medics and firefighters). `docs/design/real-time-combat.md` "Phase 2 and 3 as built". **Next: sneed's health rework (body-part HP, downing, consciousness, blood, patching, poise), then the PC phase (staggers, damage numbers, dismemberment).**

Real-time combat, phase 1 (sneed, 2026-11-16; sim): fights move from RimWorld's dice to real-time skill and sense (`docs/design/real-time-combat.md`, decision 0010). **Melee skill sets swing speed and damage** (skill 0: 20% slower and weaker, 20: 20% faster and harder; two numbers in `MeleeRules`). **No melee dice**: an AI swing goes where it aims, with only a small wobble of the hand by skill, so it misses only if the target moved, dodged, parried or was out of reach. **Defending is a timed choice**: a pawn that reads a swing in time (reaction by skill, Nimble quicker) raises its shield, parries with a melee weapon or sidesteps; the third parry in a row breaks its guard (a 2.5 s stagger), and nobody can defend right after its own swing or a sidestep. **Colonists hold with the others** when drafted too (a club colonist charges only an enemy within 6 m or one already at a friend, unless ordered to attack); raiders stay reckless. **Cornered raiders**: a routed raider walled in or hurt by an enemy within 4 m turns and fights to the death. Tests in `MeleeTests`, `FighterTests`, `RaidTests`. **Next: phase 2 (melee spacing, waiting out guards, AI dodge roll), then phase 3 (working colonists take cover when shot at), then phase 4 animations on the PC.**

Combat voices and realistic sound (sneed, 2026-11-16; sim and Unreal): sneed's own **hit grunts and screams** for women are in (`game/Content/Rim3D/Sounds/cues/Voice_FemHit`, `Voice_FemScream`, trimmed and levelled). A woman grunts at half the melee hits that do more than 3 damage, at most once every 5 seconds, and screams when downed or killed by violence; a scream cuts her own grunt short with a quick fade and nothing else. Sound now **falls off like real sound** (full to a near distance, then half as loud for every doubling, eased to silence at the edge of the range), far sounds lose their highs, and the place the ears are in gives an **echo** (forest, room, cave), more of it the farther a sound is. In battles 48 voices play (was 32), ranked by importance and loudness, and at most 6 of one cue, so screams get through. Two reasons sounds went missing are fixed: short sounds were stopped by the game clock before the audio device played them after a long frame, and Unreal's default 32-channel limit dropped some of ours (now 128). `Sound.Debug 2` logs every dropped sound and why. `docs/design/sound.md` "Voices, distance, echo and battles", tests in `SoundTests`, smoke test `sound` phase `sound_voices`. **Next: sneed listens in a club fight.**

Shade, skin and camera toward the cinematic look (sneed, 2026-11-16; Unreal and data): shade under ray tracing is lifted (`data/look.json` `film.skylightLeaking` 0.06, `localExposureShadows` 0.75), so a colonist in shade reads clearly again; every pawn's skin gets a soft sheen (`skin` roughness 0.42, specular 0.5, was a matte 0.55 / 0.35) through shared dynamic instances (`USimPawnSubsystem::GetShinySkin`); the protagonist's third person camera has cinematic depth of field focused on the colonist (`Look.DepthOfField` f/2, off while aiming and in first person). Look bench checked on the PC (`docs/design/graphics-options.md` "Shade and skin"). **Next: sneed judges the depth of field in play; more torch fill in night rooms (done below).**

Torch light in night rooms (sneed, 2026-11-16; data): the torch's light sat inside its own bowl (0.35 m up), so the bowl shadowed everything below it and a room lit by torches stayed black except an arc of wall above each one. The light now sits just above the bowl (TorchLamp `glower.lift` 0.55); lamp brightness (40 candelas) and exposure (`brighterEV` 0.75) are unchanged, since brightening those lit the room only a little and also brightened every outdoor night. Look bench room_lit now reads as a warm firelit room with a dim but visible far corner; rainy and clear nights unchanged.

Food from the bag and starving (sneed, 2026-11-16; sim, one line of Unreal): the **protagonist eats the best food in their bag by themselves** as soon as food drops under 0.3, before getting hungry, steered or not: the best kind first (lavish, fine, simple meal, then raw food), eaten at once on the spot, the rest stays in the bag (`JobSystem::autoEatFromBag`, event `PawnAte` "bag"). **Better meals fill more** for everyone (NeedRules `food.nutritionFactor`: simple 1.1, fine 1.25, lavish 1.5). A **starving** pawn (food 0) walks, attacks and works at **75%** (`food.starvingSpeedFactor`). The snapshot has `starving` and `moveFactor`, and the player's own walk now follows `moveFactor` (so load and worn weight slow it too, which they did not before; not yet compiled on the PC). See `docs/design/needs.md`, tests `FoodBagTests`. **Next: a hunger readout on the player's HUD; a key to put food in the bag.**

Day length (sneed, 2026-11-16; sim): a game day can now last **48 real minutes (the default, as before) to 2 hours** at 1x, set for a new game (`SimSettings::dayMinutes`) and changed in play (`SetDayLengthCommand`). Steps stay real time, so walking, fighting, aiming, swings, fire and work keep their speed; the calendar (the clock, sun, seasons, hunger, rest, joy, health, crop and animal growth, rot, fuel, weather, the narrator) moves on 48 of every `dayMinutes` steps, so with a 2-hour day everything counted by the day lasts 2.5 times as long in real time. The sim keeps two clocks (`GameTime::steps` and `seconds`); with the 48-minute day they are equal and the game plays exactly as before. Saves have a new `clock` section; replays and the command log count by step. See `docs/design/day-length.md`, tests `DayLengthTests`. Unreal: a **Settings** button in the top menu opens a "Day length" slider (48 to 120, Default button); it changes the running game and is kept for new games (`-SimDayMinutes=` overrides), and the fight subsystem's once-a-step checks use `steps` (#294, compiled on the PC, not yet seen in play). **Next: sneed tries a 2-hour day in play.**

Ray tracing and DLSS (sneed, 2026-11-16; Unreal and config): hardware ray tracing is on for Lumen (`r.RayTracing`, `r.Lumen.HardwareRayTracing`; shadows stay virtual shadow maps) and every skinned mesh goes through the GPU skin cache so pawns show in ray-traced light and reflections. The **Settings** window gets a Graphics part: quality step, ray-traced light on/off (software Lumen fallback), TSR or DLSS, render resolution (Native/DLAA to Ultra performance), DLSS ray reconstruction and frame generation, kept in `GameUserSettings.ini` (`UGraphicsOptionsSubsystem`, `docs/design/graphics-options.md`). NVIDIA's DLSS 4.5 plugin v8.9.0 for UE 5.8 is installed on the PC (not in Git) and works; the default upscaler is TSR at native resolution, because the game is held back by the processor and DLSS made it slower (ray tracing itself costs about 3 ms of spare GPU time, a few fps). Close up: truer shadows and warm torch bounce light, but shaded areas are too dark. **Next: brighten shade under ray tracing (exposure/sky light), then skin shading and a cinematic camera toward the SFM look.**

Shields (sneed, 2026-11-15; not a plan task): **small, medium and tower shields** made of wood, steel, plasteel or uranium. A shield works like armour while it is on the arm: a steel tower shield equals steel plate armour (20 / 30 / 10), each size down halves it, the material scales it; it weighs 3 / 6 / 12 kg for steel (wood 0.8 times, plasteel 0.7, uranium 2), slowing walking and attacks like armour, and wears down. A two-handed weapon (rifles, shotguns, bows, launchers, longsword, monosword) slings it on the back: it still weighs but does nothing. Blocking is held (`ShieldCommand`): the pawn can walk and reload but not attack, and a hit from the front (within 60 degrees) lands on the shield with a 60 / 80 / 95% chance by size, loses 40% and then 1 to 3 flat by material (wood 1, steel 2, uranium 2.5, plasteel 3), never below 1 for a hit of 6 or more, then armour. Fighters raise their shield at a shot aimed or a swing wound up at them and lower it to strike; clan warriors carry wooden shields. Wooden small and medium shields need no research (crafting spot), metal ones Smithing, tower shields Plate armor. Event `ShieldBlocked`, snapshot `shieldUp` and `shieldSlung`, save section apparel 4 (`docs/design/shields.md`, tests `ShieldTests`). Unreal (2026-11-16): holding the right mouse button raises the shield toward the camera (a gun no longer aims on it while a shield is on the arm), the shield is drawn on the left arm, in front when raised and on the back when slung (placeholder plate shapes in the material's colour), the body leans into the block, and a hit on the shield throws sparks with a clang (smoke test `melee`, phase `shield`). Four tiers (sneed, 2026-11-16): wood, steel, a new composite (steel's protection at half the weight, made from steel and chemfuel at a machining table with Flak armor) and plasteel, each small, medium and tower: 12 shields, one recipe each; uranium makes none. Real models (2026-11-17): the 12 shields are Blender models Codex made for sneed (`tools/shield_models.py`), imported by the ShieldArt commandlet and drawn in place of the flat boards. Fixed (2026-11-18): a pawn with its shield up no longer parries with its weapon first (the melee smoke test's shield phase saw no blows on the shield half the time; test `ShieldTests` "every run sees them").

Z2 realistic animals, second batch (2026-11-16): Protofactor's free African Animals Pack (Fab, added by sneed through the launcher and copied to `game/Content/AfricanAnimalsPack`, not in Git, always cooked) now draws the **elephant** (with tusks), **rhinoceros** and **lion**, and its lioness stands in for the cougar; each has idle, walk, run, graze and a real death clip. The art table's `imports` can name assets already in Unreal's format by path (`assets`, `parts`). The Akhal-Teke horse still imports near-black (its coat texture does not reach the material even after `tools/animals/glb_uv0.py` moves its UV set and drops vertex colours and metal), so the thrumbo is back on the white Quaternius horse until that is solved. Hippo, zebra and crocodile from the pack have no defs yet. **Next: boar, alpaca and boomalope models; the horse's material; ambient birds and insects.**

Z2 realistic animals, first four (2026-11-16): sneed's free Sketchfab downloads now draw in the game: the monkey is Animal Animator's chimpanzee, the cat their sphynx cat, and stand-ins with real fur and skin for the cougar (spotted hyena) and the thrumbo (Akhal-Teke horse), replacing low-poly Quaternius and fox stand-ins. The AnimalArt commandlet imports glTF from `assets/raw/sketchfab` (table `imports` in `assets/animal_art.json`), and the game draws their separate eyes, teeth and fur cards on the body's pose; an animal with no death clip lies on its side. The `animals` smoke test now shoots at noon with the trees cleared plus a close-up (`docs/design/animal-life.md`). The "Ultimate Animal Pack" download is a preview of a paid pack: not used. **Next: elephant, rhino, boar, alpaca and boomalope need models (Protofactor's free Fab pack); hummingbirds, butterflies and dragonflies as ambient life in the rainforest; death and attack clips.**

Video mocap works (sneed, 2026-11-15; PC only, docs): sneed's RGB MoCap app (FlowHMR) now runs without its window, driven by a script on the PC, and turned 17 free stock clips (Pexels, Pixabay) into Mixamo-skeleton animations: pickaxe, axe, shovel, planting, sweeping, eating, bed, boxing, kick, sword lunge, bow, rifle aim and reload, gathering crops. The FBX files wait in `C:\Dev\Rim3D-bodies\mocap\` for the creator to import; a combat batch (katana, swords, staff and club, shields, kicks, pistol, cover) is running. Stock video has no full-body hammering, sawing, throwing, crawling or box carrying: sneed films those or Mixamo fills them (`docs/plans/animation.md` "Video mocap that works now").

Pace and crops (sneed, 2026-11-16; not a plan task): one tuning value, **`pace.life` (2.75)** in `data/tuning.json`, now speeds every slow living clock at once: plants grow 2.75 times faster and their lifespans shrink the same (rice is grown in 2 game days in good soil, potatoes 3.9, strawberries 3.1, corn 7.6), animals grow up 2.75 times faster (a hare in about 2 days), and pregnancy, egg hatching and the rest between births are 2.75 times shorter; laying, milk and wool stay per day. Playing as a pawn already locks the game at 1x (speed-up is overseer only). The day stays 48 real minutes by default (the day-length option is its own task, `docs/design/day-length.md`). Crops get stand-in Electric Dreams jungle meshes (`visual.meshes`, grown in six stages as before), and the overseer's **Zones menu gets a Growing zone tool** with a crop picker showing the days to grow: sneed had never seen crops because there was no way to make a field in the game. Sim and data, no save change (`docs/design/pace.md`, tests `PaceTests`). **Next: compile and check the growing-zone tool on the PC.**

Tropical animal shortlist Z1 done (2026-11-14, docs only): `docs/plans/animal-shortlist.md`. No free animal model is photoreal; sneed chose free models, upgraded by us (our own fur, skin and grooms), and added Protofactor's free African Animals Pack (elephant, rhino, hippo, crocodile, lion, zebra). The shortlist now lists about 35 more free Fab models with links: Protofactor's Animal Variety Pack (crow, fox, deer, pig as the boar base), Animated3D's monkeys (17 clips each), leopards, buffalo and hyenas, fawns, a cobra, flying birds, and insects and spiders (dragonfly, moth, butterflies, ants, beetles, flies, a golden orb-weaver and a Goliath birdeater as bases for the hive insects), plus the free Truebones zoo. Round 2 and 3: sneed downloaded free realistic Sketchfab animals (Animal Animator, CC BY: hummingbird, dragonfly, butterfly, chimpanzee and more; a toucan and a parrot) into `assets\raw\sketchfab` on the PC; capybara dropped (not free), free and realistic only. **sneed: add the listed packs to the Fab library (the shortlist's "What sneed does"). Next: Z2 on the PC (pipeline, proved on the chimpanzee or monkey).**

Protagonist has no mood (sneed, 2026-11-15; sim): the main character now has no mood and no recreation need and is immune to psychological effects. Their mood is held at the base level with no thoughts, memories or bands (no psychic drone, no insult or lovin thoughts), recreation, comfort and outdoors are held full, a Joy hour is a free hour, and the snapshot shows none of these needs for them. Food, rest, health and temperature still matter. See `docs/design/protagonist.md` "Mind rules".

Rebuilding the gun post (2026-11-16, `docs/design/colony-scenario.md` "Seventeenth pass", script only): after a fire, the year colony now rebuilds the gun post's solar panel before its turrets and battery, and puts its steel barricades back in wood when steel runs short. One seed still loses its gun post for the year, because the colony runs out of steel and components; buying them from traders made the runs worse and was dropped. Year runs, six seeds: 39 alive (39 before). **Next: a steel income for the colony (mining).**

Turrets shoot insects (2026-11-15, `docs/design/defense.md` "Looking", sim): turrets now shoot hostile animals (insects on the attack, manhunters, animals out for revenge) as RimWorld's turrets do, and still leave calm animals alone, so they don't stir up a hive. Before, an insect killed four colonists right next to the year colony's gun post while the turrets ignored it. Test in `DefenseTests`. Year runs, six seeds: 6,7,6,7,7,6 = 39 alive (38 before).

Steel barricades and raiders shooting them (2026-11-15, `docs/design/colony-scenario.md` "Fifteenth pass", sim and script): the year colony's barricades round its turrets are steel now, so a short circuit at the battery doesn't set them alight so easily. Raiders now know a turret behind barricades is there (its gun shows over them) and shoot at it: the barricades take the hits until they break, then the turret does. A lancer that wrecks a bare turret in under two minutes takes up to ten behind barricades (test in `DefenseTests`). Year runs, six seeds: 6,7,5,7,7,6 = 38 alive (38 before). **Next: turrets shooting insects (RimWorld's do).**

Barricades round the turrets (2026-11-15, `docs/design/colony-scenario.md` "Fourteenth pass", script and data): the year colony now rings each mini-turret of its gun post with wood barricades (16 in all). The turret's gun sits on a post (muzzle 1.3 m, ours), so it fires over the barricades while its body hides behind them; a lancer out of the turret's reach then has nothing to shoot, and one inside it is shot at and can't answer (test in `DefenseTests`). Year runs, six seeds: 8,5,5,9,6,5 = 38 alive (33 before). **Next: raiders shooting barricades down; steel or stone barricades by the battery so fires don't take the turrets.**

Mini-turret and mechanoids (2026-11-15, `docs/design/defense.md` "The mini-turret", sim and data): mechanoids shooting the mini-turret from beyond its reach is RimWorld's design (charge lance 32.9 m, needle gun 44.9 m, mini-turret 28.9 m, all checked on the wiki), so mech ranges stay. The mini-turret now has the wiki's numbers: 80 W, 3 components, 2592 s to build, no warm-up, bursts of 2, 77/70/45/24 % accuracy, 0.18 penetration. It also blows up the RimWorld way: the first time it drops below 20 % health it has a 50 % chance to spark and explode 4 seconds later (50 damage in 3.9 m); shot to pieces at once or pulled down, it doesn't. Save section defense 2. A test shows a lancer standing off at about 30 m and wrecking the turret. Year runs, six seeds: 9,3,4,5,6,6 = 33 alive (was 38); no colonist was hurt by a turret blast, the losses were animals and raiders in close fights. **Next: barricades in front of the gun post; barrel wear; show a sparking turret.**

Berserk colonists (2026-11-15, `docs/design/mental-breaks.md` "Others and a berserker", sim): a colonist on a Berserk break is now an enemy to the colony until it is downed. The alarm sounds when someone sees it, armed colonists fight it, the unarmed take shelter, and once it is down the break ends and nobody shoots it. Before, colonists stood by while a berserker beat four of them to death. A test with two armed colonists downs a berserker in four shots with nobody hurt; the six year runs don't change (only one had a berserk break, far from anyone).

Defence plan (2026-11-15, `docs/design/colony-scenario.md` "Thirteenth pass", sim, data and script): the year script now builds a gun post on day 6 (two mini-turrets on a solar panel with a battery for the nights) and a ring of wood barricades 15 m round the colony, where defenders hold their line. New: the barricade (wiki numbers). Two sim fixes: the alarm's "home" no longer counts ruins, geysers and brood mounds (it sat 60 m off the colony on some maps), and colonists no longer take cover beside their own turrets, whose blast downed four when one was shot to pieces. Six test runs end with 38 colonists alive on day 60, up from 32; raids now kill on two seeds of six.

Heat waves (2026-11-15, `docs/design/colony-scenario.md` "Twelfth pass", sim, data and script): the passive cooler now has the RimWorld wiki's numbers (50 wood, cools to 17 C, burns 10 wood a day), and a campfire or passive cooler only works while it has fuel. The year script builds three passive coolers in the barracks the first time the air passes 38 C. Rainforest seed 7, where a heat wave had killed seven of heatstroke, now ends with 8 alive; rainforest seed 42 went from 3 to 6.

Year scenario C25, eleventh pass (2026-11-15, `docs/design/colony-scenario.md` "Eleventh pass", script only): insect mounds and steel. The year script now keeps every colonist out of a 25 m square round any brood mound within 70 m (an allowed area, painted again as mounds come and go), hunts down a mound within 30 m with the armed colonists drafted together, and rebuilds burned steel walls in wood once steel runs low. Rainforest seed 42 went from 1 to 3 alive with nobody killed by insects. Found: a rainforest heat wave killed seven of heatstroke on seed 7 (next).

Year scenario C25, tenth pass (2026-11-15, `docs/design/colony-scenario.md` "Tenth pass", sim, data and script): fire breaks and rebuilding. The fire-starting mental break is now for pyromaniacs only, 2.4 to 4 hours, as on the RimWorld wiki (two plain colonists had burned the barracks on seeds 1 and 7). The year script now rebuilds planned buildings that burned or were broken, and puts the cooking bill back on a rebuilt stove. Day 60 alive: seeds 1, 7, 42, rainforest 4, 5, 0, 6 (were 0, 0, 6, 2). Seed 42 now dies to an infestation beside the storeroom on day 44.

Year scenario C25, ninth pass second round (2026-11-15, `docs/design/colony-scenario.md` "Ninth pass, second round", sim and data): plague and the sick. Immunity in a bed now uses the RimWorld wiki's numbers (bed x1.07, hospital bed x1.11, and x1.10 for resting: 1.177 and 1.221; ours were 1.05 and 1.07), so plague in a bed tended at 0.4 is won on day 1.63 instead of a coin toss. A colonist on bed rest when the alarm sounds stays in bed. Year: seeds 1, 7, 42, rainforest 0, 0, 6, 2 (first round 0, 0, 2, 1); seed 1 lost its beds to a fire-setting break before plague, seed 7 to winter cold and starvation after day 52.

Armour rework, part 1 (sneed, 2026-11-14 and 15; not a plan task): RimWorld's armor rolls are gone (decision 0009). Every hit is now a mix of **blunt, sharp and elemental** damage (bullets 75% blunt and 25% sharp, sword edges 75% sharp, explosions 75% blunt, fire explosions half fire), and every worn piece and creature hide **divides** the damage by (1 + its %), wherever the hit lands, so it never reaches 0. Clothing (one shirt of any look, pants, a hat) sits under armour (head, chest, legs); the better of hat and helmet counts; suits and tribal wear count for chest and legs. sneed's numbers: cotton 4/4/2, wool 5 (no fire, 8 cold and acid), leathers 4 to 8 (bear 12 blunt, thrumbo 16 sharp), devilstrand 6/6/12, synthread 10 (+10 acid), hyperweave 12 (+12 electric and psionic), the new plant fibre 2 (takes 6% more fire); flak 15/30/15, recon 25/40/25, marine 30/55/30 (+30 fire), cataphract 45/55/35 (+15 electric); mechanoids take a tenth of fire but 1.5 times electric. Quality scales every % from half (awful) to double (legendary); a worn-down piece works at 67% and gives -1 mood each, up to -3; every garment gives +10 cold and +2 heat insulation. Penetration takes its share off each %. Sim and data, no save change (`docs/design/armour.md`, tests in `ApparelTests`, `MonsterTests`). Part 2, weight: what a pawn wears and the weapon in its hands slow its walk by 1 / (1 + kg / 100) (a hat under a helmet weighs nothing; clothing weighs its material's 0.25 to 2 kg, armour 1 to 15 kg) and no longer count toward its carry limit; worn armour also makes aiming, cooldowns, reloading and melee swings take (1 + kg / 100) times as long and slows all work by a quarter as much. Clothing goes on at once, armour takes 4 seconds a piece (legs, then chest, then helmet), and a hit stops it (`docs/design/armour.md` "Weight", "Putting it on"). Part 3, fight gear: an outfit can keep armour (and, for nudists, clothes but not hats) in the bag and put it on only when the pawn fights, at 4 seconds a piece with no shooting meanwhile; a hit makes it give up until the fight ends, and afterwards it goes back in the bag. New outfits "Armour for fights" and "Nudist, dressed for fights". A look-only switch hides a pawn's clothes and armour (they still count). Save section apparel version 3; two new commands. **Next: buttons for these in an outfit window (Unreal), nudists dressed for work.**

Copper (sneed, 2026-11-15; not a plan task): **copper** is a new resource, easy to find and quick to mine. Copper ore lumps sit in the rock of every map, about 1.5 times as many as compacted steel, at two thirds of its hit points (40 copper a cell); deep drills, the long-range mineral scanner and the bulk goods trader have it, and both Crashlanded starts bring 150. Power conduits now cost 1 copper instead of 1 steel, and components can be made at the fabrication bench (Fabrication research) from 12 steel and 4 copper. Every other ore on a map stays where it was. Sim data and simrun's map picture, no save change (`docs/design/mining.md` "Copper", tests `CopperTests`). Unreal draws copper in its plain colour until it gets a model.

Year scenario C25, ninth pass (2026-11-15, `docs/design/colony-scenario.md` "Ninth pass", sim and script): close fights and shots into crests. Defenders with clubs no longer run out one at a time to raiders with clubs; they wait with the others until the enemy is within 6 m, and run in to help when it is at a friend (`helpRange` 20 m, `helpReach` 2.5 m). A fleeing raider starts no swing. A fighter judges the ground in front of its shot by the target's real stance (crouched behind a rise, the rise takes the shots), and when none of its 10 best spots has a shot it looks at up to 16 more, so it moves round a rise instead of firing into it. Doctors tend the bleeding and carry the downed before they sleep or eat (RimWorld's emergency work, `JobSystem::thinkEmergency`), and the year script uses the best medicine on bad wounds. Year: seeds 1, 7, 42, rainforest 0, 0, 2, 1 (main the same day: 5, 0, 0, 0); the early raids now kill nobody, plague and raids right after an outbreak still decide the year.

Armour rework, part 1 (sneed, 2026-11-14 and 15; not a plan task): RimWorld's armor rolls are gone (decision 0009). Every hit is now a mix of **blunt, sharp and elemental** damage (bullets 75% blunt and 25% sharp, sword edges 75% sharp, explosions 75% blunt, fire explosions half fire), and every worn piece and creature hide **divides** the damage by (1 + its %), wherever the hit lands, so it never reaches 0. Clothing (one shirt of any look, pants, a hat) sits under armour (head, chest, legs); the better of hat and helmet counts; suits and tribal wear count for chest and legs. sneed's numbers: cotton 4/4/2, wool 5 (no fire, 8 cold and acid), leathers 4 to 8 (bear 12 blunt, thrumbo 16 sharp), devilstrand 6/6/12, synthread 10 (+10 acid), hyperweave 12 (+12 electric and psionic), the new plant fibre 2 (takes 6% more fire); flak 15/30/15, recon 25/40/25, marine 30/55/30 (+30 fire), cataphract 45/55/35 (+15 electric); mechanoids take a tenth of fire but 1.5 times electric. Quality scales every % from half (awful) to double (legendary); a worn-down piece works at 67% and gives -1 mood each, up to -3; every garment gives +10 cold and +2 heat insulation. Penetration takes its share off each %. Sim and data, no save change (`docs/design/armour.md`, tests in `ApparelTests`, `MonsterTests`). **Next in the same thread: weight slowing movement, attacks and work, armour taking 4 seconds a piece to put on, nudist outfits and a hide-clothes look switch.**

Animation hooks AN1 done (sim, `docs/plans/animation.md` "AN1 in the snapshot"): the snapshot now tells Unreal what to animate: each pawn's posture (stand, sit, lie) and the chair or bed, pain, the interaction showing on it (what was said, to whom, whether it spoke and whether it worked; 120 game seconds, `social.md`), a bullet stagger, the melee tool and whether the swing is a strong one (`melee.md` "Strong swings"), the cover height toward its fight target and a low obstacle it walks over. New gameplay from RimWorld: **bullets stagger** a pawn whose body size is at most the bullet's stopping power (revolver, bolt-action rifle, recurve bow and up stagger a man; the autopistol does not): it walks at 0.17 speed for 48 steps (`combat.md` "Stagger", event `PawnStaggered`). Save sections `combat` 3 and `social` 3. Tests `AnimationHookTests`.

Overseer screen layout (sneed, 2026-11-14, docs only): sneed set the layout for the whole overseer UI from RimWorld screenshots: a full-width bottom bar (Build, Work, Schedule, Assign, Animals, Mechs, Wildlife, Research, Quests, World, Inventory; speed, learning helper, factions and menu at the far right), Build as a small 2-column category submenu on the left with search and pixel icon tiles (Cancel and Deconstruct first), a Work tab with work groups, an Inventory box (silver pinned on screen by default), a hover readout of terrain, walk speed, fertility and light, the selected-thing panel with an "i" info window, mugshots in the colonist bar, two text sizes and 1.2 s tooltips (`docs/design/ui-layout.md`, mock-up updated). **Next: a PC thread builds the bottom bar and the Build menu reading `BuildPlanner` in this layout, then the other tabs.**

Build menu and placing plans (sneed: "I can't build anything yet"; not a plan task, sim and data): the game logic for building works (on a rainforest start planned walls are built within 4 hours), but sneed's build clicks never reached the build tool in the packaged game. Cause, fixed on the PC: the ImGui plugin swallows every mouse press while it thinks it wants the mouse, and it stays stuck that way when it misses a release (around Tab to direct mode and back), so ground clicks never reached the game. With a tool in hand, ground clicks are now read before ImGui unless a panel or open dropdown is under the cursor (`Orders.ClickFirst 0` restores the old way), a click on no ground says "Click on the ground", every press logs its tool and cell, the inspect panel sits above the architect bar, and the new smoke test `orders_world` builds walls with real Slate mouse events on the rainforest world start, including after Tab and back with ImGui stuck. New `BuildPlanner` (plain C++, for the overseer menu now and first-person placing later): the architect menu in RimWorld's category order with research-locked entries that say what they need, materials with how much lies on the map, and drags as a single spot, a line, a room's outline (the wall's default) or a filled area (floors' default), each spot checked by the sim's own rule (`Construction::whyNotBlueprint`, `whyNotFloorPlan`) with the order's cost. New remove-floor order (`DesignateCommand` `RemoveFloor`, Construction work, 288 game seconds, half the floor's fixed cost back). No save section change (`docs/design/build-menu.md`, tests `BuildPlannerTests`). Next: repackage for sneed, then the Unreal bar reading `BuildPlanner` (shapes, floor tool, remove floor, locked items) and the UI pass from the mock-up.

Double beds and lovin (sneed, 2026-11-14; not a plan task): the **double bed** (2 x 2, two slots, 85 stuff, unlocked by Complex furniture) is in. A colonist whose partner (lover or spouse) owns a bed with a free slot moves in with it, colonists who are not partners never share a bed, and partners without a bed in common get *want to sleep with partner* (-3). Partners lying down in the same bed now and then have **lovin**, as in RimWorld: abstract and adults only (a real age of 18 or more on both, always checked; the game has no children). They stay in bed together 6 to 66 minutes, then each gets *got some lovin'* (+10 mood, a day) and +10 opinion of the other for a day, and waits by its age before the next (RimWorld's curve: 1.5 hours young, 4 at 30, 12 at 50). New `Lovin` event, snapshot `lovin` and `lovinPose` (side by side, spooning, embracing), save section `social` 2 (`docs/design/lovin.md`, decision 0008, tests `LovinTests`). **Unreal still has to show it** (hearts icon, the couple cuddling under the covers, a double-bed mesh): PC task in `BACKLOG.md`.

Inventory and carry weight (sneed, 2026-11-14; not a plan task): every pawn now has a bag (`Gear::inventory`) next to its worn clothes and weapons, filled and emptied by the new `InventoryCommand` (Take within 2 cells, Drop, DropAll); the bag goes wherever the pawn goes and falls out with its gear. Everything carried counts toward a weight limit: colonists 50 kg, the protagonist 100 kg, tough +15 and brawler +10 (pack mule talent on top). Skills make things lighter for their carrier: Mining halves mined goods at 20, Plants halves crops and wood, Melee takes 1% off everything a level. The first fifth of the limit costs no speed, a full load walks at 75%, an overload slower (CarryRules, tuning `stats.carryingCapacity` 0.6667). Snapshot `loadKg`, `capacityKg` and `inventory`; save section `inventory` 1 (`docs/design/inventory.md`, tests `InventoryTests`). Unreal: `UInventoryPanelSubsystem` opens it on **I** (ImGui: load bar, worn clothes by body slot, weapons, a 5-wide bag grid where a click drops, a Nearby list where a click takes). Drag and drop and a paper-doll picture are later.

Faster plant work (sneed, 2026-11-14; not a plan task): every kind of plant work (cutting grass and bushes, harvesting crops and berries, sowing) is now 7.5 times faster (`data/tuning.json` `work.plantSpeed`; felling trees stays 10 times), and the Plants skill matters less at the bottom: level 1 works at a third of level 20's speed instead of a twelfth, level 8 keeps RimWorld's speed before the speed-up, and better farmers still bring in bigger harvests (RimWorld's 60% at 0 to 113% at 20). A cut plant teaches as much as before. Sim and data, no save change (`docs/design/jobs.md` "Plant skill curve", tests in `MiningTests`). Next in the same thread: carry weight and an inventory for every pawn.

Year run, eighth pass (C25, 2026-11-14; raids and food fires): Orrin's big threats are now always 1.9 days apart (the data had it, the code never read it, and two raids minutes apart killed six), a short circuit hits only a power conduit on a live net, sparks no longer jump through walls, firefighters beat fires at RimWorld's rate (3 times faster than before), unarmed colonists keep fleeing when a raider aims at them, and a hungry colonist no longer sits down to eat beside a raider. The year script keeps a 3-cell firebreak round the storeroom and the greenhouse, and `--scenario year --start CrashlandedRainforest` plays the year in the tropics. Seeds 1, 7, 42 on day 60: 1, 7 and 0 alive (were 0, 0, 4), the rainforest seed 1; no food fire in the last two rounds. Still killing: point-blank fights with one or two raiders, shots into crests, the downed bleeding out (`docs/design/colony-scenario.md` "Eighth pass", tests in `FireTests`, `NarratorTests`, `DisasterTests`, `RaidTests`).

Animation plan written (2026-11-14, docs only): `docs/plans/animation.md` plans every pawn animation on the MakeHuman (MPFB) skeleton, retargeted once: layers (base, grip, action, additive, IK, physics, face), grips per way of holding (fists, one- and two-hand tools and melee, pistol, rifle, heavy, bow, throwable, carry), faces and emotions as baked MakeHuman expression morphs, daily life (sit, lie, sleep, eat standing and seated, shower, lovin as three clothed cuddling bed poses with hearts, kisses and hugs), work, guns, bows, fists and blocks, staggers, knockdowns, downing, the back-to-back carry, parkour and cover; sources (Game Animation Sample, Lyra, Paragon, Mixamo, CMU, Cascadeur, optional FreeMoCap or GVHMR on the PC) and sim hooks. Tasks AN1 to AN15 replace V11 to V14. Photoreal tropical animals (capybara, monkey, elephant, rhinoceros, wild boar, alpaca, blastbuck) are tasks Z1 to Z7, replacing L9. **Next: AN1 (sim hooks, cloud) and Z1 (animal shortlist, cloud) can start now; AN3 waits for the creator to merge.**

Stage 2 research unlocks, last two projects: **Multi-analyzer** and **Long-range mineral scanner** now unlock real buildings, so no research project is empty any more. The multi-analyzer (2 x 2, 200 W, 40 steel + 50 plasteel + 20 gold + 8 components) links hi-tech benches within 8 cells for +0.1 research speed, and the 11 projects that name it as a required facility (Fabrication, Vitals monitor and so on) can now only be worked at a linked bench (before, the field was ignored). The long-range mineral scanner (3 x 3, 700 W) is worked by a researcher under open sky; every 4 days of work on average (8 at most) it puts a mineable lump of its tuned ore on the surface 6 to 25 cells away. New command `ScannerCommand` tunes it (steel, plasteel, components, silver, gold, uranium or jade; four new ores that map creation never makes), the tuning is saved (section `deep` 2, older saves load untuned), new event `OreLumpFound`. Sim and data (`docs/design/multi-analyzer.md`, `mineral-scanner.md`, tests `MultiAnalyzerTests`). Unreal still needs a tune picker and to draw the lump and link.

First-person gun range (sneed, 2026-11-16; makehuman-characters branch): `tools\play-gunrange.bat` opens a flat range where the player is a random creator woman in first person. She holds a real gun with her own arms: the Codex bolt-action rifle (wood and metal, working bolt, scope view when aiming with the right mouse button) and the three free Fab guns since round 3: an assault rifle, a pistol whose magazine drops out, and a Model 12 pump shotgun whose pump slides (models made game-ready by `tools/gun_prep.py`, not in Git). Your hits show floating damage numbers; shooting a downed body bleeds. Ammo is unlimited but the sim's reload plays with a reload clip and the magazine coming out. Targets are 8 random creator women at 10-30 m, the far four walking; they react, go down, die and bleed through the normal sim; N or all down brings a new group. Keys 1-4 or the wheel pick a gun, F6 reloads `assets/guns.json`. Built and tested on the PC (`-SmokeTest=gunrange -GunRangeScript` takes pictures to `game/Saved/GunRange`). Now a combat range: six melee weapons (knife to spear) on the rack after the guns, keys 5-0; a melee weapon switches to third person for the swings, a gun back to first person; the player is the creator's generic woman (`-GunRangeRandomPlayer` for a random one). After sneed's try: one body only (the MetaHuman no longer shows inside a MakeHuman body), blood and wounds on the drawn body where the bullet went in, a scream on every down and every fight death, corpses on the ground, and targets that stand, flee on sight, flee when hit or fight back with fists. Weak: the left hand is rarely in view, the reload clip is a third-person one (`docs/design/gun-range.md`).

Stage 1 G2 playtest build (2026-11-13): the biome focus is now the tropics (rainforest, swamp; the other biomes keep working). The new `CrashlandedRainforest` scenario is Crashlanded on a rainforest tile (world 42: tile 3956, large hills, about 21 C), and `tools\play-rainforest.bat` starts the packaged game on it with the overseer camera (`-SimWorld -SimScenario=CrashlandedRainforest -SimOriginX=300000 -Overseer`). Before this the packaged game opened on the animation sample level with no colony camera. New `-SimOriginX=<cm>` moves the map off the sample level, and the animal art table is now found next to `-SimData` (in the packaged game every animal was a husky). Steps and keys: `docs/setup/playtest.md`. Seen at the start (BACKLOG): capybara, rhino, monkey and elephant have no models (drawn as huskies), plants glow pale green at night, two colonists are both called Chip.

Level ground for structures (sneed, 2026-11-13; not a plan task): anything built on the ground now digs out or fills its ground to one flat height, on fixed 0.25 m steps. Walls that touch share one height so their tops line up (a wall running up a hill steps up a metre at a time), a roofed room's inside is levelled to its walls, floors and upper floors level the ground under them, and a plan levels its ground as soon as it is placed. Sim only; save section `terrain` 2 (`docs/design/levelling.md`, tests `LevellingTests`). Also fixed: two pawns standing on the very same point (two colonists coming down the same stairs at once) pushed each other the same way and drifted off together for hours; they now part (`MovementTests`). The 3-day colony scenario's filth limit went from 12 to 20 layers: 12 was inside the run-to-run spread (0 to 14). **Unreal still has to redraw the ground when it changes** (it shows after a load until then): next PC task.

`simrun --perf` leaves the first step out of its worst-step numbers (BACKLOG item from G3): the step that hands 30 colonists their first jobs at once is now reported on its own as `firstStepMs`, so `maxStepMs`, `p99StepMs` and `worstStep` show the real hitches (`docs/design/sim-cost.md`). Tool only, no sim change.

A couple's room is a bedroom (BACKLOG item from lovin, not a plan task): a room whose beds all belong to one couple (spouses or lovers) is now their bedroom, as in RimWorld, not a barracks, so two single beds no longer give them the barracks mood or the greedy pawn's "no bedroom". A spare or a stranger's bed makes it a barracks again (`docs/design/rooms.md`, test in `RoomsTests`). Sim only, no save change.

Raiders shoot back at turrets (BACKLOG item from F11, not a plan task): the colony's turrets are now enemies a raider with a gun sees and shoots, nearest first like a pawn; bullets wear the turret down and destroy it at no hit points. Melee raiders and grenades leave turrets alone. Sim only, no save change (`docs/design/fighters.md` "Turrets", test in `DefenseTests`). Also rechecked two old BACKLOG findings that no longer happen (colonists starving in a sad wander, rare job failures).

Colonists lay floors (BACKLOG item from C17, not a plan task): `PlaceBlueprint` naming a floor (wood floor, stone tiles of a stone's blocks, ...) makes a floor plan on that cell; colonists bring the floor's materials and work on it standing on it, and the floor is laid when done (costs, work and research from `Floors.json`). Before, floors only appeared at once by a dev command. Sim and data, save section `construction` 2 (`docs/design/construction.md` "Floors", tests `FloorPlanTests`). The Unreal floor tool is still to do (BACKLOG).

Swamps on every world (tropical focus, BACKLOG item from W2, not a plan task): world 42 had no swamp tiles at all, since the swamp noise missed its thin wet bands. Each swampy rule (cold bog, temperate swamp, tropical swamp) now makes at least 30% of the land fitting its temperature and rainfall swampy (`swampiness.minRuleShare`); world 42 has 50 tropical swamp tiles. Worlds change a little, and the `CrashlandedRainforest` start on world 42 moved from tile 3956 to 3776 (flat, about 29 C; `-SimWorldTile=3956` gives the old one) once the game is repackaged (`docs/design/world-map.md`, tests in `WorldTests`). Sim and data, no save change.

No two colonists share a name (G2 playtest note, not a plan task): a colonist who joins a map (the scenario's settlers, wanderers, quest joiners) gets a nickname and first name nobody on the map has; a clash is redrawn from the colonist's seed, games without a clash are unchanged (`docs/design/colonists.md`, tests in `ColonistTests`). Sim only, no save change.

Stage 2 C25 year scenario, seventh pass (not finished): infestations. Insects now guard their mounds as in RimWorld: they go for a colonist within 18 m of a mound and calm down and walk home once nobody is within 30 m (before, every insect hunted every colonist within 60 m). Colonists sheltering from the alarm no longer run into the hive's cave, and defenders no longer walk toward a hive. Year run day 60: seeds 1, 7, 42 have 0, 0 and 4 alive; raids, illness and work near a new hive still kill (`docs/design/colony-scenario.md` "Seventh pass", `monsters.md`, tests in `MonsterTests` and `RaidTests`). Sim and data (`RaidRules.shelterDanger`), no save change.

Stage 2 C25 year scenario, sixth pass (not finished): the year run has a medicine plan. Medicine goes only to the diseases that kill (plague, malaria, flu, infections), the rest are tended by hand, and the colony buys every medicine a visiting trade caravan has (30 to 33 bought per run). Year run day 60: seeds 1, 7, 42 have 0, 6 and 0 alive: seed 7 beat its plague with bought medicine, seed 1 lost to plague during two raids and late malaria, seed 42 to a short-circuit fire that burned all its food (`docs/design/colony-scenario.md` "Sixth pass"). simrun only, no sim or save change.

Stage 2 C25 year scenario, fifth pass (not finished): colonists no longer shoot each other in close fights. A colonist with a gun now checks that no friend stands in the line of its shot (or just beside it) before planning or taking it, and steps aside or holds its fire; before, a colonist with a revolver shot again and again through a friend fighting a chitinid hand to hand and downed it. Year run day 60: seeds 1, 7, 42 have 7, 0 and 4 alive (main the same day: 0, 1, 0); disease with no medicine left still kills (`docs/design/colony-scenario.md` "Fifth pass", `fighters.md` "Friends in the line of fire", tests `CloseFightTests`). Sim only, no save change.

Stage 2 C25 year scenario, fourth pass (not finished): colonists now win more small gunfights. An armed Medic or Firefighter shoots back at a raider aiming at it, colonists focus fire on one raider, a colonist with a club waits in cover until a gunman is close, raiders no longer shoot downed colonists while another colonist still stands, shots at a raider crouched behind a hill go over the crest instead of into it, and a colonist below a raider on a steep slope no longer holds its fire for good. Walkers step over a colonist asleep on the ground, and nobody sleeps in a doorway. Year run day 60: seeds 1, 7, 42 have 0, 0 and 4 alive (were 0, 0, 1); plague with weak doctors, infestations and fire sprees still kill (`docs/design/colony-scenario.md` "Fourth pass", `BACKLOG.md`).

Stage 2 C25 year scenario, third pass (not finished): the year script plays like a player (steel storeroom, a firebreak cut every morning, every colonist armed with the loose guns, healroot and medicine kept for disease, best doctors and cooks on top priority, the best doctor as the alarm's Medic), and the runs found five sim bugs, each fixed with a test: walks through a newly built wall jostled for hours, downed pawns in a doorway blocked a doctor for 637 minutes, the colony's own animal gone mad was never an enemy, the narrator's infestations came up under built roofs (now only under overhead mountain, as in RimWorld), and fighters on a hillside fired hundreds of shots into the crest between them (they now check the shot clears the ground). Seed 42 now lasts the 60 days with one colonist alive; seeds 1 and 7 still die out, mostly to small raids that the colonists lose (`docs/design/colony-scenario.md` "Third pass", `BACKLOG.md`). Sim and simrun, no save change.

G2 playtest fixes (sneed played the rainforest build): the tropical rainforest is now half open ground (a tree here and there among bushes and grass) and half dense jungle, in 64 m patches (biome `forestPatches`, `docs/design/plants.md`); felling a tree is 10 times faster and building, mining and bench work twice as fast (`data/tuning.json` `values`, `docs/design/jobs.md` "Work speed-ups"); nudists are comfortable 10 C colder (`docs/design/traits.md`); the mouse turns the view about 6 times faster in direct control (`Protagonist.MouseTurn`, 0.7); F3 steps the game speed 1x, 2x, 3x. Sim, data and Unreal; no save change.

Stage 2 research unlocks, fifth batch: **Tree sowing** and **Cocoa** now unlock real content. Growing zones take trees (oak, poplar, pine, teak, cecropia, palm, bamboo after Tree sowing, the new cocoa tree after Cocoa; Plants 6 or 8, open sky, no tree next to another, a grown tree is felled for its wood or 20 chocolate and the cell is sown again) and the new Chocolate item exists; a def's research prerequisite now also gates the zone's crop. Sim and data, no save change (`docs/design/farming.md` "Trees in zones", tests `TreeSowingTests`). 7 empty projects remain (`BACKLOG.md`).

Stage 2 research unlocks, nutrient paste: the `NutrientPaste` project now unlocks the nutrient paste dispenser (125 steel + 3 components, 200 W, 3 x 4) and the hopper (15 steel); a hungry colonist takes a meal from a powered dispenser whose hoppers hold 0.3 nutrition of raw food (the meal is 0.9 nutrition, awful tier, -4 mood for a day, not for an Ascetic). Sim and data, no save change (`docs/design/nutrient-paste.md`, tests `NutrientPasteTests`). 16 empty projects remain in `BACKLOG.md`.

Stage 3 transport pods: the `TransportPod` project now unlocks the pod launcher (50 steel + 1 component, 1 x 2, holds 150 chemfuel that colonists refuel) and the transport pod (60 steel + 1 component, 150 kg). `PodCommand` Load names pods, colonists and stacks: haulers carry the stacks in (new `LoadPod` job, Hauling's `LoadPods` task), then the colonists walk in. Launch burns 2.25 chemfuel a tile from each pod's launcher (66 tiles full) and the pods fly to a world tile, where they land on the colony's map or another visited map, form a caravan, or are a gift to a settlement for goodwill. Sim only (Unreal window later), save section `pods` 1 (`docs/design/transport-pods.md`, tests `PodTests`).

Stage 2 research unlocks, second batch: the autodoor (opens at 4 times a door's speed while powered, a plain door without power), the flood light (50 W, 17.45 m) and the vitals monitor (powered, in the 8 cells around a bed: +7% tend quality, +5% surgery success, +0.02 immunity gain speed) now exist and unlock from their projects (`docs/design/autodoor-lights-monitor.md`, tests `MoreBuildingsTests`). 13 empty projects remain, listed in `BACKLOG.md`. Sim and data, no save change.

Stage 2 research unlocks, Microelectronics: the **comms console** (200 W) and the **orbital trade beacon** (40 W) now exist. A trade ship only comes to a colony with a powered console; trading with it needs the console and a powered beacon, and only goods lying within 7.9 m of a beacon (not behind a wall) can be sold, given or paid, with bought goods landing by the beacon. The console can also ask an allied faction for a trade caravan (19 goodwill, once in 4 days, it comes 2 days later). Sim and data, new save section `comms` 1, command `Comms` (`docs/design/comms-console.md`, tests "Comms:" in `TradeTests`).

Stage 2 sieges: a new raid strategy, `Siege`. Raiders walk to a camp 35 to 70 m from the colony, have shells dropped in, build two mortars and lines of sandbags (new `Sandbags`, wiki numbers), man the mortars and shell the colony (its pawns, else its buildings), get up to 3 more shell drops, and assault when the shells run out, they lose 40%, their mortars are gone or 2 days pass. The narrator picks it for raids of 300 points and up from factions that can build (weight 8 of 108); one with no room for a camp comes as an assault. Mortars manned by raiders target the colony's pawns. New save section `raids` 3, event `SiegeChanged`, snapshot `siegeStage` and `camp` (`docs/design/sieges.md`, tests `SiegeTests`, and the raid round of `EventScenarioTests`). Unreal still has to draw the camp and the drops.

Stage 2 research unlocks, artillery: the `Mortars` project now unlocks the mortar (225 steel + 6 components, RimWorld's Classic mortars numbers since reinforced barrels can't be made) and the high-explosive shell (machining table, 25 steel + 15 chemfuel); `RocketswarmLauncher` unlocks the rocketswarm launcher (150 W, 180 chemfuel a volley of 12 rockets). Both fire only while manned: a colonist ordered to the gun stands beside it, or the player's colonist stands next to it. The player aims at a point or a pawn (`ArtilleryCommand`); a manned mortar also picks the nearest enemy itself. Shells land anywhere within the miss radius (mortar 13 m times the crew's Shooting, Manipulation and Sight factor; rockets 5.75 m, each on its own cell), mortar shells fly over walls and only a mountain roof stops them, a mortar under a roof can't fire. New save section `artillery` 1 (`docs/design/artillery.md`, tests `ArtilleryTests`). 7 empty projects remain (`BACKLOG.md`). Unreal still has to draw them and give the player an aim picker.

Stage 2 research unlocks, third batch: the autocannon turret and the uranium slug turret (2 x 2, 150 W, wiki numbers) unlock from their projects. Turrets got two new rules: ammunition on the fuel system (2 steel or uranium a shot, colonists load it, no ammunition no fire) and a gun's minimum range (8.9 and 11.9 m). Mortars and the rocketswarm launcher still unlock nothing: they are manned weapons that need their own design (`BACKLOG.md`). 11 empty projects remain. Sim and data, no save change (`docs/design/defense.md` "Heavy turrets", tests `HeavyTurretTests`).

Stage 2 research unlocks, water: the watermill generator (1000 W, 100 wood + 50 steel) and the moisture pump (200 W, 80 steel + 3 components; numbers unverified) now unlock from their projects. New rules: the map has a moving-water layer (`Map::setFlowing`, placed by S8 later like geysers) and a def flagged `building.onFlowingWater` can only stand on it, all 3 x 3 cells; a powered pump dries the nearest still water cell within 5 cells into soil every 10 game minutes, never moving water. Dried cells are saved (new save section "terrain"). Marsh and mud do not exist as terrain yet, so the pump dries only water. Tests in `PowerTests` (`docs/design/power.md`).

Stage 2 research unlocks, fourth batch: the sterile tile (3 steel + 12 silver, cleanliness +0.6, beauty -1) and the biofuel refinery (150 steel + 3 components, 170 W) with its two chemfuel recipes (70 wood or 3.5 nutrition of raw food make 35 chemfuel) now unlock from Sterile materials and Biofuel refining. New work giver `DoBillsRefine` (Crafting). 9 empty projects remain (`BACKLOG.md`): Tree sowing, Cocoa and Watermill need sim features first, Moisture pump too. Data and tests only, no save change (`docs/design/crafting.md`, tests in `CraftingTests`, `RoomStatsTests`).

Stage 2 research unlocks, first batch: the tube television, the flatscreen television, brewing beer and the packaged survival meal now need their own projects (before: Electricity, Microelectronics, nothing, nothing); the other empty projects in `BACKLOG.md` still wait for content. Data and one test only.

Stage 2 talent tree grown (protagonist): 4 more talents (quick hands and gunslinger shorten reloads, fleet foot and sprinter raise walking speed) and combat XP (1 per shot, 2 per melee blow that lands); sim only, no save change (`docs/design/talents.md`).
Stage 2 winter food done (not a plan task): the year run now keeps every colonist alive to day 60 on seeds 1, 7 and 42 (was 5, 5 and 2 of 6; food left on day 60 on all three). Sim fixes: crop numbers checked against the RimWorld wiki (rice grew in potatoes' 5.8 days instead of 3; potato, corn, strawberry, haygrass, cotton and the raw crops' mass and rot days corrected), hunters shoot from closer at small animals (range scales with body size, so a revolver no longer misses hares from 20 m) and a hunt's 15-minute limit counts from the last hit, butcher bills leave human corpses out by default (allow them in the bill's options; burn bills still take them), health caps are applied after all offsets as in RimWorld (infection plus food poisoning put consciousness at 0), and a failed clean-filth job avoids that cell (a million retries on seed 7). The year-run script adds a roofed storeroom for food, medicine and components, four rice fields from day 2, a four-basin greenhouse and hunting near home (`docs/design/colony-scenario.md` "Winter food", `hunting.md`, `diseases.md`, `jobs.md`, `starting-data.md`). Also fixed a save gap the save audit hit on seed 14 with these changes: the loader dropped a quest's ids of people who are gone, so the loaded game hashed differently (`QuestTests`). New findings in `BACKLOG.md`. No save format change.

Art stage L6 rocks (2026-11-15): boulders and mossy stones (Poly Haven CC0, `assets/tree_art.json`) lie along the foot of rock outcrops (`data/look.json` `rockScatter`, cosmetic), and rock blocks have moss on their flat tops (terrain material, `slope.rockMoss`). **After pulling: `python tools/tree_art.py`, then the `TreeArt`, `FoliageMaterials` and `TerrainMaterials` commandlets.** Left for L6: logs and stumps after felling, dead trees; the rock blocks' stepped sides need a cliff mesh or material (L3). Unreal and data only.

Art stage L6 first sitting (2026-11-15, tropics): the rainforest's teak and cecropia trees are Poly Haven trees (CC0, `assets/tree_art.json`) imported whole with Nanite and their own textures by the new `TreeArt` commandlet, with Rim3D's foliage material on every slot (masked leaves, a light sway); palms are slim Alexandra palms and bamboo is cane palm from Electric Dreams. The look bench now really starts on the rainforest (a biome scenario starts on the world map, as the playtest does; before it fell back to the temperate map) and notes which plants the map grows. **After pulling: `python tools/tree_art.py`, then the `TreeArt` and `FoliageMaterials` commandlets in that order.** Left for L6: logs and stumps, rocks and boulders, cliff sides; the bench's close-up and night shots are now hidden by the jungle and need new camera spots. Unreal and data only, no sim or save change.

Art stage L2 and L3 first sittings, ground mist and night sky (2026-11-15, tropics): the rainforest's grass, bushes, ferns, flowers, moss and palms are Megascans plants from Epic's free Electric Dreams sample (several meshes per plant, picked per cell), drawn with Rim3D's own foliage material (`FoliageMaterials` commandlet; the sample's own is Substrate-only and drew black) with a light wind sway, over a dense cosmetic ground cover of leafy tufts, clover and dead leaves (`data/look.json` `groundCover`). The terrain's soil layer is a mossy jungle floor and its gravel layer jungle leaf litter, edges between ground types wander instead of following the cells, and water is murky with slow ripples. A low ground mist lies in the hollows at dawn and burns off by 09:30 (thicker after rain), and the night sky has NASA's real star map (Gaia stars and the Milky Way) turning with the hour; the moon is now 1 lux at full so moonlit ground reads. The look bench now runs on the rainforest and has two new shots, `dawn_mist` and `clear_night`. About 1 ms more GPU at 1080p (look bench 105 to 120 fps). **After pulling: `powershell -File tools/electric_dreams.ps1` (needs the Electric Dreams project from the Fab library), `python tools/sky_textures.py`, then the `TerrainMaterials`, `FoliageMaterials` and `SkyArt` commandlets** (`assets/manifest.json`). The project turns on virtual textures (`r.VirtualTextures`), so the first editor start recompiles shaders. Unreal and data only, no sim or save change.

Art stage L4 first sitting done (walls): every building part made of stuff now shows the stuff's own material instead of a flat colour: weathered wood boards, granite, limestone, sandstone, slate and marble blocks, rusty steel plates and clean plasteel panels (free CC0 ambientCG textures, `assets/stuff_textures.json`, projected along the world's axes so walls run on without seams). Walls join their neighbours (walls, doors, rock) as 0.5 m thick walls with a base course and a cap instead of full-cell boxes, and door frames are as deep as a wall. The look bench builds its room of wood, adds a sample wall of every stuff and a ninth shot, `walls`. **After pulling run `python tools/stuff_textures.py` and the `SurfaceMaterials` commandlet** (`assets/manifest.json`); without them walls keep their plain colours. The project now turns off the engine's Fab editor plugin: its 2026-10-29 update added a module the installed engine's build rules don't know, which stopped every build. Left for a second sitting: roofs from outside, scaffolding on frames, columns and fences (`docs/design/building-draw.md`). Unreal and data only, no sim or save change.

Art stage L1 done (light, camera and the look bench): light in real-world units from `data/look.json` (sun 110,000 lux at a clear noon, moon 0.5 lux, lightning 30,000), a camera exposure that follows the light (EV 15 at noon, 0.8 of a stop per stop, so dusk and night read as dusk and night) with a narrow auto-exposure window and a jump on time skips, fog coloured by the sky atmosphere (no more purple) with a grey or snow-white veil under cloud, volumetric fog and a low-sun mist, contact shadows and cloud shadows, the engine's neutral film curve and one colour grade per season, and `Look.Quality` 0 Low to 3 Epic (High default: Lumen GI and reflections, volumetric fog). `Sim.ShowTimings` is off by default and the key list folds behind F1 (`UI.KeyHelp`). The build ghost material ignores exposure now: **delete `M_BuildingGhost.uasset` and rerun the `BuildingMaterials` commandlet after pulling.** New smoke test `look` takes eight fixed shots of seed 42 and `tools/look_sheet.ps1` lays them beside the last run in `game/Saved/Look/` (`docs/design/look.md`). GPU cost no higher than before. Unreal only, no sim or save change.

Stage 3 W4 done: caravans. `CaravanCommand` Form/Move/Stop/Enter: colonists and the stacks they take walk to the map edge facing their way, step off and travel the world tile by tile by RimWorld's numbers (4412 ticks a tile, biome movement difficulty, hills, winter, roads halve, x2 empty to x1 full load, 35 kg per body size, moving 6:00 to 22:00 and sleeping at night). They eat from their food, a death leaves a corpse in the caravan, they arrive at settlements (`CaravanArrived`) and walk back onto the map at home. `Snapshot::caravans`, save section `caravans` 1, `simrun --caravan` (`docs/design/caravans.md`, tests `CaravanTests`, CTest `simrun_caravan`). No trading or visiting yet (C23, W5); W3 draws them.

Stage 3 W5 done: other maps. A caravan waiting on another tile can `Visit` it (`CaravanCommand`): the tile's map is made the first time from its site (biome, climate, map seed; 256 cells, 384 with a settlement) as a sim of its own, kept from then on and stepped in time with the colony's. Colonists move between the sims with everything they are (wounds, needs, gear, drugs, ties), and the colony keeps their places (`AwayPawn`) so beds and bonds still name them; `Form` with `map` = the tile sends them home from there. `Sim::otherMaps()`, `Snapshot::otherMaps`, save section `maps` 1 (`world` 2, `commands` 3), `simrun --caravan --visit` (`docs/design/other-maps.md`, tests `OtherMapTests`, CTest `simrun_visit`). Settlements have no buildings or people on their map yet, and Unreal can't show another map yet (BACKLOG).

Stage 3 W6 done: a settlement on its map. The first time a caravan walks onto a settlement's tile, its map gets the faction's base, built as construction would (walls and doors of a stuff its tech level allows, 3 x 3 blocks of rooms round a yard: barracks with beds, dining room, kitchen, workshop, storeroom, torch lamps; a campfire by the trader's spot; a wall with four gates round industrial and spacer bases; the same layout every time), and its 8 to 12 people: a trader of the faction's base kinds, guards and villagers who walk about the base for good, or defenders when the faction is hostile (pirates; anyone at -75 goodwill turns on the colony). `TradeCommand`/`GiftCommand` take `map` = the tile to trade there, 2% better prices (RimWorld's settlement offset), stock rolled again every 30 days; that map's goodwill is the colony's. `OtherMapView` adds faction, visit, residents, hostile; save sections `trade` 2, `commands` 4; `simrun --caravan --visit --check` now sells the trader three meals (`docs/design/settlements.md`, tests `SettlementTests`). Attacking a settlement and Unreal's view of it are in BACKLOG.

Art stage V20 done and V21's PC part done: the game now plays sound (`USoundSubsystem`, `docs/design/sound.md`, smoke test `sound`). Sim events and the snapshot become cues (shots, hits, steps by floor, work, doors, machine and fire loops, animal calls), with a 32-voice budget by priority and distance, walls and roofs muffling, ambience beds by biome, time of day, roof and weather with thunder after lightning, music that turns tense with raiders or the alarm, and a mixer (master, effects, ambience, voices, music) folded under the overseer's settings, saved in the user settings. `tools/sound_assets.py` downloaded the ten scriptable free packs and now cuts the files `assets/sound_picks.json` names into cue files with ffmpeg: 68 of 140 cues have real sounds, 7 calm and 3 tense music tracks; the rest play placeholder tones (loops stay silent). **Still to do for V21:** Sonniss GDC or Freesound CC0 files by hand for explosions, fire, hums, alarm, horn, wind, thunder, the day and night beds and all animal calls, combat music, and sneed listening to the picks. Unreal only, no sim or save change.
Stage 2 C25 (colony-year scenario), second pass, still red: the 60-day storyteller runs found and fixed a row of real bugs. Caravan guards and prisoners no longer knife colonists they stand beside; nobody sleeps or lies sick within 2 cells of fire or in a room hotter than they can stand, and sleepers wake when fire comes; lightning never strikes a roofed cell; a burning pawn puts itself out in 5 to 9 game minutes (was 43) and runs through unburnt ground; flashstorms now use RimWorld's numbers (45 to 60 m circle anywhere on the map, a bolt every 461 to 1,152 s, 10 damage; they were a 21 m circle on a colonist with 30-damage bolts every 4 minutes); a colonist with serious heatstroke or hypothermia drops any job to find a safe spot; a starving colonist leaves the alarm to eat (an infestation kept it on for days); a walk that ends off its cell walks again. The year scenario's checks now follow the plan row: deaths from raids, disease and animals are notes, starving or freezing, being stuck an hour and the colony dying out fail. Results on 60 days: all three seeds still die out (seed 7's flashstorm burns the wooden storeroom and all meals on day 11, then starvation; seeds 1 and 42 lose colonists one by one to animals, plague and raids). Next for C25 is the scenario's play, not the sim: a steel storeroom, a cut firebreak, more armed colonists, medicine kept back (`docs/design/colony-scenario.md`, "The year scenario"; BACKLOG).

Stage 2 C25 (colony-year scenario) wired up, not green: `simrun --scenario year` plays the year run with the narrator on, and a nightly CI job (`colony-year`, seeds 1, 7, 42, allowed to fail) reports who survives. First runs with Orrin: all three seeds fail (everyone dead by day 8 to 40 on seeds 1 and 7, 5 dead on seed 42), the narrator's early letters hit a colony with no walls or guns. It stays red until T2 (PR #215) and the winter food plan land, so C25 is not ticked in `docs/plans/stage-2.md` (`docs/design/colony-scenario.md`, "The year scenario").

Stage 2 T1 traders and visitors: the narrator now fires `TraderCaravanArrival`, `VisitorGroup` and `OrbitalTraderArrival` (workers pick a non-hostile faction by chance and start a visit through C23's `startVisit`; letter with a jump-to cell). Tests in `TradeTests`. Sim only, no save change.

Stage 2 T3 trouble events finished: the narrator can now fire the six disease outbreaks (colonists fall ill, 30% of them, plague 50%), chitinid infestations, remnant clusters and prison breaks (docs/design/disasters.md). Sim only, no save change.
Crop blight now starts small, spreads plant to plant over days and withers the plants after 1 to 3 days (`docs/design/disasters.md`; rest of old PR #185 was already on main).

Stage 2 ship ending on screen done (the Unreal side of the spaceship ending): a **Ship** button in the panels' menu row once a ship part stands (the warm-up days left, green when it can launch), a ship window (parts against what a launch needs, Start reactor, the warm-up bar and waves, a colonist list for each cryptosleep casket, Launch greyed with the reason) and an ending screen naming who left, with Keep playing; log lines for the reactor, waves and launch. The snapshot's `ship` adds `reactor` and `aboard`, and `ShipCommand` has a dev action `FinishWarmUp` (`docs/design/panels.md` "Ship", smoke test `ship`).

Art stage look pass planned (2026-10-27, after sneed called the screenshots awful): `docs/plans/art-stage.md` "Look pass" has ten PC tasks L1 to L10, biggest change on screen first: light and camera with a fixed screenshot bench (L1), real grass and ground cover instead of the cones (L2), ground and water (L3), walls, doors and roofs (L4), a quick UI style (L5), trees and rocks (L6), full materials on furniture (L7), weapons and resources (L8), realistic animals (L9), a look check (L10). Free art from Epic's Electric Dreams sample (sneed adds it on Fab once), Poly Haven and ambientCG. It replaces V16, V18 and V19. **L1 is done, L2, L3 and L4 half done (below); next on the PC: stumps and logs (L6), cliff sides and the rest of L3, then the rest of L2.**

Stage 2 quest panel done (not a plan task; the Unreal side of Q1): a **Quests** button in the panels' menu row counts the offers waiting (amber until seen), and the quest window lists the offers (the quest's text, who comes, the raid's size, the rewards, how long the offer stands) with **Accept** and **Decline** (`QuestCommand`), the quests under way (when the raiders come, how long is left to beat them) and the finished ones with how they ended. The message log says when a quest is offered, answered, done, failed or lapsed (`docs/design/panels.md` "Quests", smoke test `quests`). Unreal only, no sim or save change.

Stage 2 U19 part done (trade and thermostat): a trade strip under the clock, a trade window (buy from the trader, sell what lies on the map, prices at the chosen negotiator's Social skill, `TradeCommand`), a gift window (`GiftCommand`, shows the goodwill it earns), a factions window with every faction's goodwill, and a heater/cooler thermostat slider (`SetThermostatCommand`) (`docs/design/panels.md`, smoke test `trade`). **U19's animals tab, outfits, power, temperature and beauty overlays are still to do.**

Stage 2 G3 done: the game is packaged for the first time (`tools\package.ps1`) and measured with a new `perf` smoke test (1 km, 30 colonists, about 580 animals, a fire, rain and a 40-pirate raid at 3x, 1440p): 133 to 219 fps, game thread 4 to 6 ms, the sim about 1 ms a frame, so the sim stays on the game thread (`docs/decisions/0007-sim-stays-on-game-thread.md`, `docs/design/perf-check.md`). The hourly plant pass (a 14 ms step on 1 km) now runs a sixtieth of the map a step over a game minute. `simrun --perf` and the game share `ColonySim/PerfColony.h`. Fixed an editor-only call in `VisualMesh.cpp` that broke the game's non-editor build.
Stage 2 save audit done (not a plan task): `Tests/SaveAuditTests.cpp` plays a busy colony (narrator, raids, caravans, diseases, fire, breaks, hunting, taming, a prisoner, farming, research) on three seeds, saves it at about 25 moments, loads and runs the original and the copy side by side; a soak mode (`AUDIT_SOAK=60`) does the same for many seeds (`docs/design/saves.md`, "The audit"). It found and fixed: (the pending-wound and weathering fixes landed first through #198), the game could write a save its own loader refused (two jobs on one prison bed cell; the loader now accepts it and prisoners no longer take a reserved cell), and a loaded game applied the difficulty's adaptation before any narrator was picked. It also caught two bad merges on main that made every save unloadable: a doubled `raids` section and a job-type check that refused newer jobs. **Every task that adds sim state or an incident should add it to `auditSession`.** Sim only.
Save audit extended (follow-up): `auditSession` now also drives drugs (policies, taking doses), quests (offer, accept, decline), inspirations, worn-out and torn clothes with repair, an organ harvest, an execution, the night skip and a fast travel (own quiet-night test, saved mid-skip). 30 seeds soaked clean, so no new gaps found. Sim only.
Stage 2 year-run survival fixes (not a plan task): the winter-survival work (#159: colonists seek warmth and pick up loose guns) and the year run's heated greenhouse (#169) are on main, plus four sim fixes the year runs found: RimWorld's **expectations** mood (+30 for a poor young colony, falling as wealth rises; `docs/design/mood.md`, save section `expectations` 1), **doctors feed downed colonists** (the Doctor work's `FeedPatients` task, job `FeedPatient`; `medicine.md`), a pawn is **never pushed into a wall's cell** (it got shut in and starved; `movement.md`), and the job system **skips a pawn another pawn's job destroyed in the same step** (the run crashed when a dead colonist was butchered). Year runs, colonists alive on day 60: seed 1 5 of 6, seed 7 5 of 6, seed 42 2 of 6 (current main before: 0 on every seed). Winter food is what still kills (`docs/design/colony-scenario.md`, `BACKLOG.md`). Tests `SurvivalTests`.

Bug hunt 1 (not a plan task): `simrun --roundtrip SECONDS` saves, loads a copy, compares hash and file, and runs both 600 steps on; over 40 seeds of a busy Crashlanded colony (animals, narrator, raids) it found two save gaps, both fixed: rain's faster wear on things outdoors was forgotten for the first step after a load, and a wound added in the last step before a save was downed at once on load (walk stopped, no `PawnDowned` event) instead of at the next step; health section 6 saves `downed` and `dirty`. CTests `simrun_roundtrip` and `simrun_roundtrip_rain`. Also fixed: a bad merge had left the `raids` save section written twice, so no save would load; `tools/check_save_sections.py` (in the data job) now fails on a section named twice. And a stale `job <= RearmTrap` check in the save loader refused any save holding a seek-shelter, operate, party or stand-by job (field-care test failed on main); removed.
Stage 2 allowed areas done: named areas of cells (`CreateArea`, `PaintArea`, `DeleteArea`, `AssignArea`) and a pawn limited to one takes no work and hauls nothing outside it, as in RimWorld; the rest of the work priority, schedule, stockpile and bill rules were checked against RimWorld and match except gaps listed in `docs/design/areas.md` and `BACKLOG.md` (`docs/design/areas.md`, tests `AreasTests`, save section `areas`). Sim only.

Stage 2 loot done: `LootTables` defs say what raiders carry (survival meals, pemmican, medicine, silver, scaled by raid points), what a cargo pod holds, and what an ancient danger, ruin stash or quest supply cache hides; a raider that dies drops its pack, the `ResourcePodCrash` incident now has a worker (one stack 10 to 40 cells from the colony, with a letter), and `sim.loot().roll/drop` is there for quests and map generation (`docs/design/loot.md`, tests `LootTests`). Numbers are unverified. Sim only, no save change.
Stage 2 long-lasting foods done: pemmican (16 from meat and plants at a stove, `Pemmican` research, keeps 150 days, traded by the clan shaman), the packaged survival meal can be cooked (Cooking 7, keeps 60 days) and both go through the C16 rot rules; a recipe's `fuelUses` sets the wood a run burns, so 50 kibble or 16 pemmican burn one wood, not 50 or 16 (`docs/design/crafting.md`, tests `PreservedFoodTests`, `FuelTests`). 
Stage 2 H2 done: wounds can turn infected (tending in time stops it), pawns catch flu, plague, malaria, sleeping sickness, gut worms, muscle parasites and food poisoning, and fight them in RimWorld's immunity race; doctors tend them, the sick rest in bed, T3 can start outbreaks (`docs/design/diseases.md`).
Crash test sweep (2026-10-26): raid soak over 30 seeds, 100-day weather/animal runs and 60-day colony scenarios over 5 seeds ran with no crash or hang. Found and fixed one save bug: items left in the open wore at the wrong rate for the first minute after a load (the weather's wear factor was not restored); test in `SpoilageTests`. Note: the scripted colony scenario has no farm, so past about 5 days its colonists starve (by design).
Stage 2 social extras 2 done: every colonist has a fixed orientation (straight, gay, bisexual or asexual, from the world seed) and romance needs it both ways; seeing a spouse, lover or friend die in the same room or within 12 m is an extra bad thought; an insulting mental break now insults for real (opinion drop, maybe a fistfight) (`docs/design/social.md`, tests `SocialTests`, `MentalBreakTests`). Sim only.
Stage 2 C22 leftovers done: a prison cell must now be a fully enclosed room (walls and doors all round, roofed) or no prisoner is carried there, and `ArrestCommand` has a warden carry one of the colony's own (not the protagonist) to a closed prison bed, where it stays locked up (NoInteraction) until the player releases it back to work or has it executed. A visitor or trader can be arrested too: its faction turns hostile the moment it is seized (as in RimWorld) and the rest of its group leaves. Executing an arrested colonist gives the colony RimWorld's "colonist executed" thought instead of the stranger's (`docs/design/prisoners.md`, tests `PrisonerTests`). Save section `prisoners` 3. Execution itself came with the executions task. Sim only.
Stage 2 S8 done: rivers with fords, shallow water, marsh and mud, old ruins and steam geysers; new games are 1,024 m; saves from before on maps of 192 m or more no longer load (`docs/design/mapgen.md`). On a world the map takes its biome and seed from the start tile (W2) but not yet the tile's rivers, hills and roads (`Sim::site()`, next step).
Stage 2 T2 done: the narrator's good-news and nature events work: a wanderer walks in and joins, cargo pods fall, a hurt survivor crashes in a pod, a herd comes through, a wild animal joins, cold snaps and heat waves move the temperature, an eclipse dims the sun, an aurora lights the night, berry and healroot patches sprout (`docs/design/nature-events.md`, tests `NatureEventTests`, save section `nature`; snapshot `narrator.conditions`). Herds graze about rather than march across the map; Unreal shows none of it yet (U20).
Stage 2 trait effects done: the traits that only had numbers now work. Industrious and lazy (and neurotic) change every work speed and research, fast walkers walk faster, careful shooters aim better and slower and trigger-happy ones the opposite, tough takes half the damage, a wimp goes down at less pain, fast and slow learners learn faster or slower, a great memory forgets skills slower, a brawler is unhappy with a gun in hand, a pyromaniac enjoys fire and only breaks into a fire spree, an ascetic ignores tables and meal quality and likes plain bedrooms (`docs/design/traits.md`, tests `TraitEffectsTests`). Bloodlust kills, Jealous and a few more are in `BACKLOG.md`. Sim only, save format unchanged.
Art stage V7 sim half done: the snapshot now carries each pawn's visible wounds (`Snapshot::wounds`, `ThingView::firstWound`/`woundCount`): body part, skin region (torso, head, left or right arm or leg), kind (cut, bruise, burn, bite, gunshot, infection, scar, missing), size as a share of the part, bandaged or not, still bleeding; plus `bloodLoss` and `bleedPerDay`. Injuries to organs and bones inside are left out and a lost limb is one stump entry. Hediffs got `woundKind`, BodyParts got `skinRegion`; nothing saved or hashed (`docs/design/wounds.md`, tests `WoundTests`). A septic wound (H2) shows as an infection once the disease is noticeable. The Unreal drawing half of V7 is for the PC.
Stage 2 power audit done: added the chemfuel generator and the geothermal generator (unlocked by `GeothermalPower`, needs a steam geyser, `Map::setGeyser`; S8 places geysers); the electric stove, electric smithy, machining table and hi-tech research bench now really draw power (their numbers sat in fields the grid never read). Watermill waits for S8 rivers (`docs/design/power.md`).
Stage 2 P4 done: clothes, armor and weapons can be repaired and guns upgraded (`docs/design/repair.md`, sim only). The player marks a damaged piece lying on the ground (`RepairGearCommand`); a colonist with Smithing (weapons, at a smithy or machining table) or Tailoring (apparel, at a tailor bench) carries it to the bench and mends it for work and material (steel, cloth or the stuff it is made of) taken from stacks within 12 m. Five upgrade parts (scope, extended magazine, long barrel, recoil compensator, hair trigger), made at the machining table, are fitted to a gun by `FitUpgradeCommand` (one part per slot) and change its range, accuracy, magazine, reload, cooldown, warm-up and recoil; all numbers ours. Save section `repair` 1; events `GearRepaired` and `WeaponUpgraded`. Not yet: taking parts off, a colonist fetching the material, melee damage from stuff and quality; Unreal has no mark icon or parts list yet.
Bug hunt on tonight's merges: saving a running colony and loading it back found three bugs, all fixed. The weather's effect on food wear was forgotten on load (so the first minute after a load was wrong), a downed pawn stopped walking only in a loaded game, and a predator that finished eating a kill lost its new state when the corpse was destroyed (a reference was used after the destroy; destroy things last). Also fixed a bad merge on main: the save wrote two `raids` sections (F12 and colony adaptation both bumped it to version 2), so no save could be loaded. New tests `SaveSoakTests` play a real colony with animals, fires, raids and breaks, save at awkward moments and compare the loaded game step by step with the one that kept running. Sim only.

Stage 2 colonist backgrounds done: 72 backstories of our own (28 childhoods, 44 adulthoods, each with a written description, negative as well as positive skill gains, disabled work, banned traits and chance-forced traits), settler and raider categories, skills with the vanilla shape (0 to 4 for backstory-defined skills, older colonists a little better), gear by pawn kind (`CrashlandedSettler`), raiders made from the Raider backstories, and `RerollColonistCommand` / `simrun --reroll` to reroll a starting colonist before the game starts (`docs/design/colonists.md`, tests `ColonistTests`). The Unreal start screen that shows the reroll buttons is not planned yet (BACKLOG). Because every colonist is now different, the CTest seeds for `simrun_temperature` (43), `colony_scenario` and `house_scenario` (3) changed: seeds 42 and 5 hit a rare job failure (BACKLOG). Sim only.
Stage 2 deep mining done: a ground-penetrating scanner (research, 700 W, needs open sky) is worked by a colonist and finds a deposit of steel, silver, plasteel, uranium, jade or gold after about 3 game days of work (6 at most); a deep drill (research, 200 W) takes a portion out of the deposit within 2.6 m every cycle, scaled by the miner's yield; `DeepResources::findDeposit` is the hook for a later long-range mineral scanner (`docs/design/deep-mining.md`, tests `DeepMiningTests`). Chunks, stonecutting and mining yield by skill were already in. Save section `deep` 1. Sim only.
Art stage V7 sim half done: the snapshot now carries each pawn's visible wounds (`Snapshot::wounds`, `ThingView::firstWound`/`woundCount`): body part, skin region (torso, head, left or right arm or leg), kind (cut, bruise, burn, bite, gunshot, infection, scar, missing), size as a share of the part, bandaged or not, still bleeding; plus `bloodLoss` and `bleedPerDay`. Injuries to organs and bones inside are left out and a lost limb is one stump entry. Hediffs got `woundKind`, BodyParts got `skinRegion`; nothing saved or hashed (`docs/design/wounds.md`, tests `WoundTests`). Infection shows once H2 is merged. The Unreal drawing half of V7 is for the PC.
Stage 2 animal training effects done: an animal that has learned Obedience keeps close to the nearest drafted colonist, and one that has learned Rescue carries a downed colonist to a free bed (it never tends); Haul, decay and the trainer's Animals skill were already in (`docs/design/husbandry.md`, tests `HusbandryTests`). The Release trick still only counts steps. Sim only, no save change.
Stage 2 hydroponics done: a powered hydroponics basin (new research `Hydroponics`, 100 steel + 1 component, 70 W) gives its cell fertility 2.8 and takes a growing zone, plant pots count as fertility 1.0 spots, and a powered sun lamp within 5.5 m lets a lit crop grow through the night as well, so a heated, roofed room with basins and a sun lamp feeds the colony through winter (`docs/design/farming.md`, tests `HydroponicsTests`). Sim only. Numbers wiki-checked 2026-10-26.
Stage 2 items and crafting follow-ups done: tailoring now teaches Crafting, the electric tailor bench works at half speed with no power, an "until you have" bill can count only the stock in one stockpile (`countZone`, `SetBillOptions`), and a butcher table's "store in this stockpile" takes the meat and leather there (`docs/design/crafting.md`). Saves: `bills` 3, `commands` 2.
Stage 2 year-run greenhouse done: `simrun --scenario colony --year` now builds a heated greenhouse from day 15 (wood walls, wood-fired generator, heater, two lamps, six hydroponics basins with a rice zone) and keeps trees marked so the generator has wood; on seed 42 it holds 21 C in the cold and grows rice, but the colonists still die of predators and hunger, so the colony does not last the year yet (`docs/design/colony-scenario.md`). Scenario only, no sim changes.
Stage 2 clothes durability done (sneed's rule): worn clothes no longer lose hit points or fall apart. They wear a separate durability (RimWorld's 0.4 hit points a day as a steady rate, so a shirt is at 76% after a year; armor hits and the wearer's death wear it too), capped by the hit-point share; at 0 a piece is tattered: -20% armor and insulation and a -1 thought (ratty -3 and tattered -5 are gone). Only basic clothes (T-shirt, button-down, pants, tuque) can still be shot to pieces once worn out. Hit points still go on the ground (outside, fire). P4's repair mends both for about a tenth of the cloth (a 40-cloth T-shirt: 4) (`docs/design/apparel-durability.md`, tests in `ApparelTests` and `RepairTests`). Save section `apparel` 2. Follow-up: colonists mend their own tattered (or marked) clothes at a tailor bench while wearing them, with no stripping (new job `MendWorn`, part of changing clothes, so every colonist does it; `RepairGearCommand` now takes worn clothes).
Stage 2 F10 done: the alarm's Medic and Firefighter roles (they tend, rescue and put out fires only where the enemy can't see, and wait behind the line otherwise), and fighters drag downed friends out of the line of fire when the way is reasonably safe (`docs/design/field-care.md`).
Stage 2 X2 done: resonance, the setting's magic: attuned pawns with an attunement level, strain and focus, and four powers (stun, numb, burden, and jump at level 4 as in RimWorld) through commands and the fighter AI; a stunned pawn can't move or act (`Stunned`, checked by every system that acts) (`docs/design/resonance.md`).
Stage 2 protagonist mind rules done: the protagonist never has a mental break, never gets into a social or jealousy fistfight (a steered protagonist never panics when burning either; one the sim runs still does, to survive), because mood must not take the player's character away (mood is still tracked); one rule function `mindIsPlayersOwn` so it is easy to change later (`docs/design/protagonist.md`).
Stage 2 protagonist mind rules done: the protagonist never has a mental break, never gets into a social or jealousy fistfight and does not panic when burning, because mood must not take the player's character away (mood is still tracked); one rule function `mindIsPlayersOwn` so it is easy to change later (`docs/design/protagonist.md`).
Art stage V2 and V3 done: pawns now show their seeded looks. A new `PawnFaces` editor commandlet (about 2 minutes, nothing downloaded, no sign-in) uses the engine's own MetaHuman Creator plugin to put five face morphs on a copy of Kellan's face (a female face, and face width, brow, nose and jaw from the 29 Creator presets), copies 13 of its hair grooms, 6 beards with moustaches and 11 eyebrows for the sim's styles (moved onto Kellan's head and bound to the shaped face), makes an eye material per eye colour, and draws 10 tattoo, 6 scar and a body hair mask; `ApplyLooks` swaps them in. Tattoos, scars and body hair are decals on bones that only show where skin is the nearest surface, so never on clothes. Smoke test `faces`; `docs/design/looks.md`.
Art stage V2b done: women get a woman's face texture and the skin under the clothes matches the face and hands. The `PawnFaces` commandlet now also makes a face colour and normal map for 13 female and 15 male Creator presets with the plugin's own offline texture synthesis model (from each preset's skin settings), on our skin material so the pawn's skin colour still drives it; a woman picks a female one and a man a male one or Kellan's, by the face sliders. The bare skin layer gets `M_PawnBareSkin` (lit like the face, in the pawn's colour). U16's garment material on the PC was stale (no stuff tints, no torn holes, beige bare skin); rerunning `ClothesArt` fixed that. Far pawns (away from full detail) now draw their hair style as the Creator groom's own hair cards in their hair colour instead of no hair (`Pawns.HairCards`, about 0.4 ms GPU for 80 pawns at 1080p). Smoke test `faces`; `docs/design/looks.md`.
Art stage V1 done: every humanlike pawn now has a seeded face (face shape, brow, nose and jaw sliders, eye colour), one of 14 hair styles, a beard (men only; Emberkin are beardless), a body hair amount (Frostkin furry), and 0 to 3 tattoos for about one pawn in five; a healed injury that leaves a scar on the skin adds a scar mark on that body region (Slash, Claw, Burn, Puncture, Ragged, Stitched by injury). It is in the snapshot, the state hash and saves (`looks` 2) and the numbers are in `LooksRules` (`docs/design/looks.md`, tests `LooksTests`). Sim only; V2 and V3 draw it.

Stage 2 recreation types done (also: a wandering or hiding pawn about to starve ends its break and goes to eat): poker (table 1.3), television (tube 1.2, flatscreen 1.4, megascreen 1.6, powered), telescope (1.2, open sky), meditation spot, stargazing by night, relaxing socially in chairs join the horseshoes, chess, billiards, walk, clouds and table chat; joy falls and moods by the wiki's stages; tolerance grows by two thirds of the joy gained, a kind above 50% tolerance is boring until under 30% and pawns then pick other kinds (`docs/design/recreation.md`, tests `RecreationTests`). Save section `recreation` 2. Sim only.
Stage 2 event bug hunt (not a plan task): `EventScenarioTests` fires every incident in a running colony, plays it on, saves and loads mid-way and checks the loaded game stays the same; it also runs each raid strategy, mech and insect threat, visit kind, every drug taken six times, a night raid across a save, killed visitors and traders, and a 5-day week with everything at once played twice (same hash). All clean. Found and fixed: the narrator's raids were always plain assaults, they now draw sappers, pods, thieves or kidnappers (`pickStrategy`). Also found (fixed in #163 before it merged): drugs and diseases both took the rest fall, so colonists tired twice as fast. Still not sent by the narrator (no worker yet): infestation, mech cluster, traders and visitors, nature events, blight/short circuit/flare need crops or power to exist.
Stage 2 art done: sculptures (small, large and grand, in `Art.json`) are planned like buildings and built by colonists with the Art work type and the Artistic skill, which learns from it; the finished piece rolls a quality from the artist's skill (awful to legendary) and its beauty and value scale by it (-0.1 up to 8 times beauty, 0.5 up to 5 times value) from the wiki's 50, 100 and 400, so a sculpture lifts a room's beauty, wealth and impressiveness. Stone stuffs got the wiki's work factors and marble's 1.35 beauty plus 0.5 (`docs/design/art.md`, tests `ArtTests`). Sim only. The room stats, beauty need and their mood thoughts were already in since C17.

Stage 2 S9 done: a sim step on the Stage 2 colony costs 0.66 ms, down from 0.96 (`simrun --perf`, `docs/design/sim-cost.md`, budget in `docs/decisions/0006-sim-cost-budget.md`, nightly).
Stage 2 breeding follow-up done: young animals born to a tame mother follow her (they walk back when more than 4 m off), a pregnant mother in the cold (below -10) or heat (above 45) does not get on with her young until it is mild, and a new hatchery building (30 wood) keeps fertilized eggs within 2.5 m warm so they hatch in any weather (`docs/design/breeding.md`, tests `BreedingTests`). Save section `breeding` 3.
Stage 2 vanilla weapons and armour check done: every base-game gun (machine pistol, chain shotgun, heavy SMG, LMG, minigun, sniper, charge rifle and lance), bow, pila, launcher, grenade, ultratech sword, armor set (flak jacket and helmet, plate, marine, recon, cataphract) and belt (shield, smokepop, firefoam) is now a def with the wiki's numbers and a recipe; new materials plasteel, uranium, gold, chemfuel and advanced components, a fabrication bench, four new research projects. Rockets and shells burst where they land. Shield belt, pop packs, EMP and smoke effects are data only (`docs/design/vanilla-gear.md`, `BACKLOG.md`).
Stage 2 weapon quality done: a weapon's quality and stuff now count. Melee blows get RimWorld's quality factor (awful 0.8 up to legendary 1.65) on damage and armor penetration, times the stuff's sharp or blunt factor (wood 0.4 and 0.9); guns get the quality's accuracy factor (capped at a sure hit) and bullets carry its damage factor (masterwork 1.25, legendary 1.5). Fists never scale (`docs/design/weapon-quality.md`, tests `WeaponQualityTests`). Save section `combat` 2. Sim only.
Stage 2 party gatherings done: a wedding sends every free colonist within 80 m to stand round the couple for an hour (new `Party` job), chatting and gaining joy (`docs/design/social.md`, tests `SocialTests`). Saves keep working.
Stage 2 C23 done: other factions' visitors, trade caravans and orbital traders come, stay and leave; the colony buys and sells with silver at RimWorld's prices (Social skill and talents help), and faction goodwill is tracked (`docs/design/trade.md`). Goodwill now changes: a gift (`GiftCommand`, 1 point per 40 silver of value) raises it, releasing a prisoner gives +12 with its faction, a visitor dying costs 25 and an executed prisoner 10 (`noteExecuted`, for the executions task), and a faction at -75 or less is hostile: its visits leave and the narrator may send its raiders. Nothing starts a visit by itself yet: T1's incidents call `TradeSystem::startVisit`.
Stage 2 drugs done: beer, smokeleaf joints, psychite tea, flake, yayo, go-juice, wake-up and luciferium with the wiki's numbers. Colonists take them as their drug policy says (an addict first, then a schedule, then recreation), a high changes how they work, tolerance builds, addiction and withdrawal follow (luciferium never heals and kills about ten days after the need runs out), hard drugs overdose, and a drunk pawn gets a hangover. New crops (smokeleaf, psychoid, hops), a drug lab and a fermenting barrel with recipes, four new research projects, five drug policies, three commands (`TakeDrug`, `SetDrugPolicy`, `SetDrugPolicyEntry`), save section `drugs` (`docs/design/drugs.md`, tests `DrugTests`). Sim only.
Stage 2 executions done: `SetPrisonerModeCommand` has a fifth mode, `Execute`; a warden walks up, works 60 s and kills the prisoner (`DeathCause::Executed`). A raider caught in a raid counts as guilty for 24 hours, anyone else as innocent. Every colonist except Psychopath, Bloodlust and Cannibal ones remembers "a guilty prisoner was executed" (-2, 6 days) or "a prisoner was executed" (-5, 6 days). Organ harvesting: the surgery recipe `HarvestOrgan` takes a healthy kidney, lung, stomach, eye or ear (heart and liver refused) from a living pawn, drops an `Organ...` item and calls `PrisonerSystem::noteOrganHarvested`, so the moods fire (victim -30, colony -6, Bloodlust +4); tests `SurgeryTests`. Goodwill: an execution costs 10 with the prisoner's faction (our rule, via `TradeSystem::noteExecuted`; the wiki has none) (`docs/design/prisoners.md`, tests `ExecutionTests`). Save section `prisoners` 2. Sim only.

Stage 2 T3 disasters done (sim): the narrator can send a solar flare (every power net dark), toxic fallout (plants outside die, buildup on pawns outdoors, -5 mood), volcanic winter (-7 degrees, 30% less light, 7.5 to 40 days), a flashstorm (lightning and fires in a circle), psychic drone and soothe (one sex's mood -12 to -32 or +16), a short circuit (batteries blow, fire), crop blight, a manhunter pack sized by threat points and a mad animal (`docs/design/disasters.md`, tests `DisasterTests`, section `disasters`, `Sim::disasters()`). Diseases, infestation and the prison break are not in this. Sim only.
Stage 2 mechanoids and hives done (sim): four Remnant mechs (scyther, lancer, pikeman, centipede blaster) and three chitinid insects (megascarab, spelopede, megaspider) with the wiki's health, speed, armor and attacks, mech guns, brood mounds that make jelly, breed and spread, and two callable incidents (`StartThreatCommand` "Infestation" / "RemnantCluster", or `sim.monsters()`); natural armor and bloodless, painless mechs are new in the sim (`docs/design/monsters.md`, tests `MonsterTests`). No narrator hook or letter yet.
Stage 2 follow-up (U17 and M4 findings): nothing grows under an upper floor (laying one clears the plant below, no planting or growing there), and an upper wall with open air outside, such as a corner whose two sides stand, is built from the level below, so corners can be planned in any order (`docs/design/levels.md`).
Stage 2 heat armour done: a burning pawn's flames now go through the heat armour of the clothes over the part they hit (bounce, half damage, wear on the piece), so a hyperweave duster and hat save most of the burns; clothes already carried the heat stat from RimWorld's numbers (`docs/design/fire.md`, test in `FireTests`). Sim only.
Stage 3 W1 done: the world map. A seeded planet of 120 by 60 wrapping tiles with elevation, temperature, rainfall, a biome from the Biomes defs by data rules, hills, rivers that run downhill into the sea or a lake, about 86 settlements of the humanlike factions with territory, roads between near settlements, and choosing a start tile (`World::generate`, `chooseStartTile`, `suggestStartTile`, `siteFor` for the map generator); `simrun --world world.png --check` draws it (`docs/design/world-map.md`, `docs/plans/stage-3.md`, defs `WorldGen`, tests `WorldTests`). Sim only; the sim does not own a world yet (W2) and no save section was added.
Stage 3 W2 done: the game can be played on a world. `SimSettings::world` (off by default) makes the world before the map; the start tile (the player's, or picked by the scenario's biome) gives the colony's map its seed, its biome (plants, wild animals, weather) and its yearly mean temperature (the biome's seasons, moved to the tile's climate). `Sim::world()` and `Sim::site()` are what W3 (world screen), S8 (hills, rivers, roads and terrain from the site) and W4/W5 build on. Save section `world` 1 (made again on load and checked by hash), replays carry `settings.world`; `simrun --on-world [--world-tile N]` (`docs/design/world-map.md`, tests `WorldSimTests`, CTest `simrun_on_world`). Settlement state (goodwill per settlement, destroyed bases) waits for the tasks that change it.

Stage 3 W1 done: the world map. A seeded planet of 120 by 60 wrapping tiles with elevation, temperature, rainfall, a biome from the Biomes defs by data rules, hills, rivers that run downhill into the sea or a lake, about 86 settlements of the humanlike factions with territory, roads between near settlements, and choosing a start tile (`World::generate`, `chooseStartTile`, `suggestStartTile`, `siteFor` for the map generator); `simrun --world world.png --check` draws it (`docs/design/world-map.md`, `docs/plans/stage-3.md`, defs `WorldGen`, tests `WorldTests`). Sim only.

Stage 2 F12 done: raid strategies. `StartStrategyRaid` (and `RaidSystem::startRaid`/`pickStrategy` for the narrator) sends a raid as Assault, Sappers (dig through the wall that shuts the colony in, 4 hit points a second each), DropPods (land 8 to 24 m from the target, inside walls too), Thieves (each lifts the most valuable loose item and runs off the map with it) or Kidnappers (carry a downed colonist off the map for good; never the protagonist), or `Auto` by weights (sappers favoured when walls shut the colony off), and `hour` holds a raid for a night attack (`docs/design/raid-strategies.md`, tests `RaidStrategyTests`, `simrun --raid POINTS --raid-strategy NAME`). Save section `raids` 2. Sim only; T1 (PR #98) should call `pickStrategy`.
Stage 2 F7 fix done: the raid soak's findings are fixed. Fighters pick spots by the real effort of the walk (slopes, hurt pawns), keep their spot when held up in a crowd, don't plan shots at the very edge of their gun's range, advancing raiders follow the squad's route when no spot gives a shot, and a squad of hurt-but-up pawns routs. Over 80 seeds the open share is 6 to 9% (was 13.6), raids still on after a quarter day 0 to 4 (was 4 of 37) and stuck fighters 1 to 2 (was 18 of 40 seeds); the soak's limits are now the 10% rule and one seed in 20 (`docs/design/raid-soak.md`). Doctors no longer chase a hurt colonist who is walking about in a mental break; they tend it when the break ends.
Stage 2 C25 done: good-mood colonists get inspired. Every 48 minutes of game time a colonist at mood 50 or more rolls (mean wait 210 days at mood 50, 15 at mood 100) and may get inspired creativity (its next craft is two quality levels better, the only way to legendary), surgery (its next tend keeps the medicine), recruitment (the next attempt has twice the chance), trade (better prices once trading exists) or a shooting frenzy (less spread, faster cooldown), for about 2.5 days or until used (`docs/design/inspirations.md`, tests `InspirationTests`, events `InspirationStarted` / `InspirationEnded`, save section `inspirations`; no work frenzy yet).
Stage 2 H3 done: a doctor can operate. Operations are planned on a patient (`AddOperationCommand`, `RemoveOperationCommand`: amputate a limb, take a part off, fit a peg leg, wooden foot or hand, prosthetic or bionic part); the patient goes to bed, a skilled doctor (Doctor work type) fetches the part and a medicine and operates, and it works by RimWorld's rule (skill, bed, room cleanliness, medicine, capped at 98%). A failed operation cuts the part and may kill. Artificial parts change the capacities (a peg leg walks at 60%, a prosthetic 80%, a bionic leg 125%), take their own damage, and come back as items when taken off (`docs/design/surgery.md`, tests `SurgeryTests`). Health save section 4, medicine section 2. The health panel's operation tab is U18.
Stage 2 C14 done: every work table takes bills, done by colonists with the matching work type (smithy, machining table, hand and electric tailor bench, crafting spot, stonecutter's table, electric stove); what a bill makes can be made of its stuff (clothes and weapons take cloth, leather, steel or wood, one kind at a time) and gets a quality from the crafter's skill by RimWorld's table (no legendary without an inspiration); bills have a skill range, an ingredient radius, an ingredient filter, "store in this stockpile", "pause when satisfied, restart at" and can be moved up and down (`SetBillOptions`, `MoveBill`). **Butchering is left to N2** (a corpse is not an ingredient yet), and melee weapons carry stuff and quality but their damage does not use them yet (`docs/design/crafting.md`). Save sections `bills` 2 and `crafting` 1.

Stage 2 smelter and crematorium done: an electric smelter smelts weapons and clothes into 25% of their metal (components and cloth are lost) or just destroys them, and an electric crematorium (worked by haulers) burns corpses, weapons and clothes; checked against the vanilla bench list, the missing ones are in the open gear (#170), drug (#163) and art (#155) PRs (`docs/design/crafting.md`, tests `SmeltingTests`, `HuntingTests`). Sim only.
Stage 2 adaptation done: colony wealth (items, buildings at half, colonists and tame animals) and the raid points formula were already in from F6 and T1; what was missing is now in: the wiki's adaptation. The colony's AdaptDays start at 0 (factor 0.8), grow every 12 hours (not above 0 in the first 30 days), fall by 30 when a colonist dies and by 3.5 to 8 when one goes down, and the difficulty's adaptationGrowth and adaptationImpact scale them, so raids get tougher over a calm year and eased after losses (`docs/design/narrator.md`, tests `RaidTests`). Save section `raids` 2. The growth table's per-day reading is unverified. Sim only.
Stage 2 T1 done: the narrator (Orrin, Maren, Jinx) sends incidents by RimWorld's rules (threat cycle, mean days between, weights, earliest days, cooldowns) with threat points from wealth, colonists, difficulty and narrator; the raid is the first incident; letters are `Letter` events (`docs/design/narrator.md`). **The narrator is off until a `SetNarratorCommand`: U20 sends it at game start. Event tasks add a worker per incident (`sim.narrator().setWorker`).**
Stage 2 quests done (sim side): a quest is an offer with rewards that waits a few days for accept or decline. Four kinds need no world travel: refugees run in with raiders behind them (paid when the raid is over), a wanderer asks to join, a supply cache is dropped for the colony, and "hold the line" sends a raid for a reward. The narrator offers them with `quests().offerRandom` or the `Quest` command; the snapshot lists them (`docs/design/quests.md`, tests `QuestTests`, defs `Quests/`, `Rules/QuestRules`). Save section `quests`. Sim only; the quest window is the quest panel entry above.
Stage 2 spaceship ending done (sim): research chain (Starflight basics, ship cryptosleep, starship reactor, ship drive, Sleeper persuasion), six ship parts with the wiki's sizes and costs, `ShipCommand` StartReactor / Board / Launch: the reactor takes 15 days while waves of raiders come, launch needs 3 engines, a core, a sensor cluster and a rider in a casket touching a beam, then `Sim::ship().won()` (`docs/design/ship.md`, tests `ShipTests`). Save section `ship` 1. Research costs and the sensor cluster are ours (unverified).
Stage 2 drug side effects done (on top of drugs): highs change pain (smokeleaf -20%, tea x0.9, flake and yayo x0.5, go-juice x0.1, luciferium x0.8, beer more the drunker, ours), work speed (wake-up +50%, go-juice +20%) and hunger (smokeleaf +30%); colonists other than the protagonist binge on their drug (a bad mood or withdrawal starts it); heavy use permanently hurts the liver (alcohol), lung (smokeleaf) or kidney (psychite), a major overdose hurts the brain and wake-up can cause a heart attack; ambrosia and penoxycyline (keeps malaria, plague and sleeping sickness away for 5.5 days; `DrugSystem::preventsDisease` is the hook H2 asks). Save `drugs` is version 2. Tests in `DrugTests`. Sim only; see `docs/design/drugs.md`.
Stage 2 colonist needs extras done: a colonist outside its safe temperature walks to the nearest comfortable (else safe) cell and waits there (`SeekShelter` job, `docs/design/temperature.md`); Gourmand's faster hunger, Quick sleeper's faster rest, Night owl's moods awake at night or by day and Greedy's mood without a bedroom are in (`docs/design/needs.md`, `mood.md`). Tests: `ColonistTraitNeedsTests`. Save format unchanged (new job type number at the end).
Stage 2 winter survival done: colonists whose hypothermia sets in walk to a warm room and stay until it is gone (job `SeekWarmth`, `docs/design/temperature.md`), and pick up loose guns (job `EquipWeapon`, at most three armed colonists, `docs/design/weapons.md`); hunger interrupts hunting and butchering. The year run adds a campfire, parkas, extra guns, three rice fields and more hunting. Year runs on seeds 1, 7, 42: 2, 6 and 4 colonists alive on day 60 (before: 1 each), nobody died of cold; food and fire sprees are next (`BACKLOG.md`). Tests `ColdAndArmsTests`. Sim only.
Stage 2 research tree filled in: the research defs now hold all 67 vanilla base-game projects with the wiki's costs and prerequisites (42 were missing and 5 were wrong: Hydroponics 700, Firefoam 600, Gun turrets now need Blowback operation, Foam turret is its own project, the breach axe moved to Smithing). Existing guns, flak armor, helmet, IED and turrets are gated by their projects; unlocks for content that doesn't exist yet are in `BACKLOG.md` (`docs/design/research-data.md`). Data only.
Stage 2 animal extras done: tame animals can be named (`SetAnimalName`), one command marks every wild animal in a rectangle to tame or hunt, or every tame one to slaughter (`MarkAnimalsInArea`), and doors are gates to animals: they never walk through one (`docs/design/husbandry.md`, tests `HusbandryTests`). Save section `husbandry` 3. Sim only.

Stage 2 P5 done: night skip and fast travel. `SkipNightCommand` runs the clock on to 6:00 when every tired colonist on a Sleep hour is in bed and nothing threatens the colony (no raid, enemy, hostile animal, fire, mental break or drafted colonist); `FastTravelCommand` takes the controlled colonist to a place it has walked near (8 m blocks, saved) after the time the walk would take; either stops at once when a threat appears or on `CancelSkipCommand`. A skip runs 1,200 (night) or 120 (travel) game seconds inside one `Sim::step`, with the narrator held (`NarratorSystem::postpone`) and animals standing still at night (`docs/design/skip-travel.md`, tests `TravelTests`, events `SkipStarted` / `SkipEnded`, `Snapshot::travel`, save section `travel`, numbers `ours` in `TravelRules`). Sim only; a later U task adds the bed button and the map click.
Stage 2 hydroponics done: a powered hydroponics basin (new research `Hydroponics`, 70 steel, 70 W) gives its cell fertility 2.8 and takes a growing zone, plant pots count as fertility 1.0 spots, and a powered sun lamp within 5 m lets a lit crop grow through the night as well, so a heated, roofed room with basins and a sun lamp feeds the colony through winter (`docs/design/farming.md`, tests `HydroponicsTests`). Sim only.
Art stage planned: `docs/plans/art-stage.md` (26 tasks V1 to V26: faces and hair, body hair, anatomy, jiggle, wounds, dismemberment, destructible clothes, real animation, Niagara fire, real buildings and items, destruction, sound, styled UI). Docs only.
Art stage V21 cloud half done: `assets/sound_sources.json` names free sources (Kenney, OpenGameArt, Sonniss, Freesound CC0) with licences and a cue map for all 140 cues, `tools/sound_assets.py` downloads them (PC) and `--check` runs in CI. Gap: no free animal calls found; fire, hums, weather and ambience need Sonniss/Freesound by hand (`docs/design/sound.md`). Docs and tools only.

Stage 2 heat armour done: a burning pawn's flames now go through the heat armour of the clothes over the part they hit (bounce, half damage, wear on the piece), so a hyperweave duster and hat save most of the burns; clothes already carried the heat stat from RimWorld's numbers (`docs/design/fire.md`, test in `FireTests`). Sim only. Also folded in (from PR #132): hunters skip animals that turn manhunter when hurt at 10% or more, and a butcher table can cut up dead people (`Meat_Human`, `Leather_Human`).
Art stage V20 cloud half done: `docs/design/sound.md`. 140 sound cues are defs (`data/defs/SoundCues`, each with range, priority, volume and a placeholder tone), and defs name theirs under `visual.sound` (gun `shot`, damage type `hit`, terrain `step`, door `open`/`close`, bench `work`, animal `idle`/`hurt`/`death`, weather `loop`/`thunder`, biome `day`/`night`...). `Sound.h` `soundForEvent` turns sim events into cues (tested), and `check_defs.py` fails on a cue that is missing or unused. Not yet: the Unreal half (`USoundSubsystem`, voice budget, occlusion, ambience, mixer) is the PC task V20, and real sounds are V21.

Stage 2 human flesh moods done: butchering a person gives the butcher a bad memory (-15, 6 days), eating human meat -20 (-10 in a meal cooked from it), wearing human leather -4; cannibals don't mind the butchering and like the meat (+20 raw, +10 in a meal) and the leather (+4), psychopaths feel nothing for butchering or eating and like the leather (+4) (`docs/design/hunting.md`, tests `HumanFleshTests`). Numbers are unverified. Sim only.
Stage 2 colony "knows" moods done: when someone butchers a person every other colonist gets "knows someone butchered a person" (-5, 6 days; not cannibals or psychopaths), and when a colonist dies every other living colonist (psychopaths aside) gets "colonist died" (-5, 15 days). Prisoners, guests and enemies do not count. Executions and organ harvesting have no sim yet (BACKLOG). Numbers are unverified. Tests `HumanFleshTests`. Sim only.

Stage 2 U14 done: lamps, fires and burnt ground are on screen. Every lamp the sim has lit (campfire, torch, standing and sun lamps) is a real warm light that goes out when its fuel or power does; campfires and torches have flames and embers; each burning cell has flames, embers and smoke in proportion to its size, with an orange light per 4 m block of fire; burning pawns have flames and a light; burnt ground is a charcoal skin and ash a grey patch, exactly the sim's cells (`docs/design/fire-draw.md`, smoke test `fire`; `UFireSubsystem`; defs got `glower.lift` and `visual.flame`; no sim changes). Particles are instanced meshes like the fight effects (the engine's unlit material does not work on instances), so flames are lit; real Niagara fire is later.

Stage 2 year-test fix: a pawn carrying a corpse or a downed pawn (butcher, corpse hauling, rescue) no longer stops dead because of the body it carries: the movement system ignored nothing, so the carried body, lying exactly where the carrier stands and unable to move, counted as a pawn in the way. Before it, butchers froze for up to 2,000 game minutes mid-walk (and a colonist starved with 180 meals in stock because the only other healthy colonist was frozen); with it the stuck-butcher reports on seeds 1, 7 and 42 are gone (`docs/design/movement.md`).
Stage 2 year-test fixes (not a plan task): colonists no longer sow a crop that frost would kill before it ripens and gets picked (they look at the weather ahead, `docs/design/farming.md`), filth under the open sky fades over about six days and faster in rain so animal blood no longer piles up (`room-stats.md`), an unarmed colonist runs for shelter when the alarm sounds instead of punching a wolf and an armed one stands and shoots when something as fast as it is at arm's length (`raids.md`, `fighters.md`), and the year run arms its best shot, hunts, butchers and fixed a crash at its end. On seeds 1, 7 and 42 no crop is lost to frost any more and one colonist of six is alive on day 60 (all six died by day 51 before); what still kills the rest (winter cold, one armed colonist, predators, no winter food) is in `BACKLOG.md` and `docs/design/colony-scenario.md`.
Stage 2 early year test (not a plan task): `simrun --scenario colony --year` plays the colony for 60 game days with animals, a rice field and a stockpile. On seeds 1, 7 and 42 nothing crashed, nobody got stuck and the run is deterministic, but all six colonists starve by day 37 to 51 once autumn frost kills the crops; the list of what is missing is the first entry in `BACKLOG.md` and C25 should start from it (`docs/design/colony-scenario.md`, "The year run").
Stage 2 N2 done: a hunt mark on a wild animal sends a colonist with a gun and the Hunting work to shoot it dead (it follows a runner, and a hurt animal may turn on the hunter through N5), haulers carry hunted and slaughtered animals' corpses to a stockpile, and a butcher table's bill carries a corpse to the table and cuts it up into meat and leather by RimWorld's butchery efficiency (75% plus 2.5% per Cooking level), so the fine meal can now be cooked from hunted meat (`docs/design/hunting.md`, tests `HuntingTests`). Save section `husbandry` 2.
Stage 2 M4 done: `simrun --scenario house` (CTest `house_scenario`, seeds 42 and 7, in CI) has the six Crashlanded colonists build a two-storey steel house (ground walls and door, stairs, a wood upper floor over all of it, upper walls, six beds), sleep upstairs and haul cloth up and stone blocks down the stairs for three days, and writes `house-level0.png` and `house-level1.png`. It found that an upper corner wall cannot be reached once its two neighbours stand (nothing to stand on outside the ring), so the script builds corners first (`docs/design/house-scenario.md`). Sim only, no sim code changed.
Stage 2 M3 done: roofs fall when their support goes. A built roof, the mountain's roof over a mined-out cell (a cave wider than about 14 m with no wall inside) and an upper floor all need a wall, column or rock within 6.9 m; when the last one goes the roof or floor falls and crushes what is under it, floors drop their pawns and items a level and lose their buildings, and a chain of falls ends in one step (`docs/design/roofs.md`, event `RoofCollapsed`, `Snapshot::roofCollapses`, save section `roofs`).
Stage 2 U21 done: shooter feel on screen. In direct mode holding the right mouse button with a gun blends the view to over the shoulder (or first person with `Feel.AimView 1`); the sim's gun kick lifts the view while the crosshair, and so the shots, stay put; shots, hits, knock-downs and blasts shake the camera and pulse motion blur, vignette and fringe; Left Shift rolls (the body somersaults in time with the sim's 27 steps, the camera ducks); G throws a grenade; grenades in flight are drawn and blasts make a fireball, smoke, sparks, a flash and Chaos debris thrown over an invisible floor; the overseer's folded Feel panel has sliders for shake, blur, kick and aim view (`docs/design/shooter-feel-draw.md`, smoke test `feel`; `UShooterFeelSubsystem`; no sim changes).
Stage 2 M2 done: stairs and ladders link levels; colonists climb them, build upper floors with materials and work, and haul, build and sleep across levels (`docs/design/levels.md`).
Stage 2 C14 done: every work table takes bills, done by colonists with the matching work type (smithy, machining table, hand and electric tailor bench, crafting spot, stonecutter's table, electric stove); what a bill makes can be made of its stuff (clothes and weapons take cloth, leather, steel or wood, one kind at a time) and gets a quality from the crafter's skill by RimWorld's table (no legendary without an inspiration); bills have a skill range, an ingredient radius, an ingredient filter, "store in this stockpile", "pause when satisfied, restart at" and can be moved up and down (`SetBillOptions`, `MoveBill`). (Butchering was left to N2 and is done.) Melee weapons carry stuff and quality but their damage does not use them yet (`docs/design/crafting.md`). Save sections `bills` 2 and `crafting` 1.
Stage 2 U16 done: pawns wear what the sim says they wear. Kellan's own hoodie and trousers are hidden, a skin layer in the pawn's skin colour shows what nothing covers, and each worn piece's A5 meshes go on over it with the pawn's body shape, tinted by its stuff, torn (holes and dirt) as its hit points drop, and gone when it is taken off, stripped or worn out; tuques and helmets hide the hair (`docs/design/clothes-draw.md`, smoke test `clothes`; `ASimPawnActor::ApplyApparel`; no sim changes). **Run the `ClothesArt` commandlet again on each machine** (`docs/design/looks.md`, about 1 minute) for the skin meshes and the torn-look material; without it Kellan's own clothes stay on.
Stage 2 firefoam extras done: a popper leaves firefoam on the ground (nothing catches there until it fades, about 12 hours), bursts when it is destroyed, a powered foam turret (new `FoamTurret`, `Firefoam` research) shoots fires in 20 m, and a burning colonist runs for water within 12 cells and is put out (`docs/design/fire.md`, tests `FireTests`).
Stage 2 thermostats done: a heater or cooler holds its room at its own target (`SetThermostatCommand`, `docs/design/temperature.md`); the slider panel is U19.
Stage 2 E4 follow-up done: burning colonists run about in panic (a colonist within arm's reach beats the flames out) and the firefoam popper (new `Firefoam` research) puts out all fires within 9 m when one comes within 3 m, then is used up (`docs/design/fire.md`).
Stage 2 U13 done: the sim's clock and weather are on screen. The sun and moon cross a sky atmosphere with clouds and fog (sun height by season, moon phase over 30 days), rain and snow fall in a block of air round the camera and stop under roofs, the ground gets wet in the rain and white with the sim's snow, thunderstorms flash, and the overseer's top bar and direct mode's time box show "Spring 6, Year 1   12Â°C, rain" (`docs/design/sky.md`, smoke test `sky`; `USkySubsystem`, `USnowSubsystem`; no sim changes). **Run the `TerrainMaterials` commandlet again on each machine to give the ground its `Wetness` input** (`assets/manifest.json`); without it everything else works and the ground just does not get wet.
Stage 2 skills check done: XP per level, decay, passion factors and the quality table already matched the wiki. Fixed: research speed is 8% + 11.5% a level (was 20% + 10%), tend quality by Medical skill follows the wiki table (1.0 at level 8, 1.55 at 20) with a plus or minus 25% roll, surgery success by skill uses the wiki table (10% at 0 to 110% at 20; nothing reads it yet), and the daily 4,000 XP cap counts net experience (decay is taken off first). Fast/slow learner and Great Memory are in (trait effects).
Stage 2 social extras done: the Social skill makes good chats count more and romance likelier, lovers may stray (the betrayed one is upset, thinks worse of both and may fight the new lover), and a wedding gives the couple and every free colonist a party thought (`docs/design/social.md`).
Stage 2 C20 done: colonists talk (chitchat, deep talk, kind words, slights, insults, romance, proposals, breakups), hold opinions of each other, become friends, rivals, lovers and spouses, and an insult can start a fistfight (`docs/design/social.md`).
Stage 2 P1 done: a pawn carries a rifle, a sidearm and a melee weapon (`docs/design/weapons.md`).
Stage 2 E4 done: fire spreads over flammable ground, burns things to ash, heats rooms, sets pawns alight and is put out by rain, snow and colonists with the Firefighter work type in the home area (`docs/design/fire.md`).
Stage 2 animal products checked against the wiki: milk only from cow (14/day), yak (11/day), goat (12 per 3 days), caribou (10 per 2) and dromedary (18 per 2); wool alpaca and sheep 45 per 10 days, muffalo and muskox 120 per 15 (wool stuff stats fixed); chickens lay daily; ostrich and turkey lay only fertilized eggs (timer waits at half until a male has mated her); new animals goat, sheep, yak, duck, goose, turkey with meat, eggs and wool defs (`docs/design/breeding.md`, tests `BreedingTests`). Sim only. Odyssey animals (emu, cassowary, tortoise, elk, bison) not added.
Stage 2 N4 done: tame animals mate and bear young, hens lay eggs, calves and chicks grow up, colonists milk and shear (`docs/design/breeding.md`).
Stage 2 D10 done: narrators (Orrin, Maren, Jinx), difficulty levels, 30 incidents, ten factions with goodwill, visitor, trader and guard pawn kinds, trader kinds and price rules (`docs/design/narrator-data.md`).
Stage 2 F11 done: turrets and traps (`docs/design/defense.md`).
Stage 2 C13 done: growing zones with a chosen crop, colonists sow and harvest them (Growing work), crops grow by light and temperature, frost and heat kill them (`docs/design/farming.md`).
Stage 2 C22 done: wardens carry downed enemies to prison beds, feed prisoners, talk their resistance down and recruit or release them; `PrisonerSystem::breakOut` is the hook for T3's prison break (`docs/design/prisoners.md`).
Stage 2 U17 done: upper floors, stairs and ladders on screen. Upper floors are drawn as board floors with a ceiling under them, rooms upstairs get their roofs, buildings, items and pawns stand on the floor, stairs are drawn as steps and ladders as steep ladders, and climbing pawns ride up the slope. In the overseer view Page Up and Page Down choose the level looked at and cut away everything above it; clicks, the inspect panel, move orders and the architect's tools work on that level (the upper floor tool lays floors over open air). In direct mode walking into stairs or a ladder climbs them (new `ClimbCommand`). No floor is drawn over stairs (a stairwell on screen only: the sim keeps the floor there so the upper room stays closed). `docs/design/levels-draw.md`, smoke test `levels`; `ULevelsSubsystem`.
Stage 2 C24 done: carrying is by mass (capacity over item mass), a hauler takes neighbouring stacks of the same def in one trip, a load slows walking up to 25% (`docs/design/jobs.md`).
Stage 2 U22 done: melee and weapon switching on screen. In direct mode the left mouse button swings a melee weapon (or fists), the right holds it up to block, Q brings up the next carried weapon; every carried weapon is drawn (rifle on the back, sidearm and melee weapon on the hips); swings are procedural poses timed to the sim's hit step, with hit-stop, flinch, blood and sparks, a dipping sidestep and a raised blade for blocks (`docs/design/melee-draw.md`, smoke test `melee`). No human melee animations exist yet, so the arms do not move.

Stage 2 defense extras done: colonists with the Construction work type now rearm sprung spike traps by themselves (new `RearmTrap` job, 13 s of work, never an IED), and a spike trap's stabs go through the victim's armor like bullets, so vests and helmets turn them away and wear (`docs/design/defense.md`, tests `DefenseTests`). Sim only.

## Where we are

Stage 0 (foundation) is done. Stage 1 (the playable prototype) is planned and starting.

Stage 0 in short:
- Step 1: game design and architecture docs (`docs/`).
- Step 2: repo, sim plugin, tests, `simrun`, CI on Linux and Windows, data checker, Unreal
  project and the `USimSubsystem` bridge. sneed's PC has Unreal 5.8.3 and Visual Studio 2026;
  the project is at `C:\Dev\Rim3D` and compiles (`docs/setup/pc-setup.md`).
- Step 3: Stage 0 tests, results in `docs/decisions/0001` (sim speed) and `0002` (characters
  and terrain). The Game Animation Sample is in `game/Content/` (not in Git, see
  `assets/manifest.json`).
- Step 4: the Stage 0 results are locked into `docs/architecture.md` (hierarchical pathfinding
  with a per-step budget counted in work, not time; animation detail by distance; real body
  types and our own skin material; runtime terrain; levels in every grid interface; sim on the
  game thread through Stage 1). Stage 1 is planned as 43 one-sitting tasks in
  `docs/plans/stage-1.md`.

Things (pawns, items, buildings) are EnTT entities made from defs since S1. Since S2 the map has
regions (16 m blocks, doors as their own regions, links, reachability groups; `Map::regions()`).
Since S5 Unreal talks to the sim only through commands (`Sim::submit`), per-step events and a
read-only snapshot; every session can be saved as a replay file and played back with
`simrun --replay`, and CI checks Linux and Windows give the same state hashes
(`docs/design/bridge.md`). Since S3 paths are hierarchical: region route, then cell A\* inside that
corridor, asked for through a queue with a work budget per step (`sim.pathfinder().request`, an
answer the next step at the earliest); a long 1 km search costs about 1,500 cells instead of
34,000 (`docs/design/pathfinding.md`). Since F3 buildings and ground have heights, so the
sim can say how hidden a pawn is from each of eight sides (`Map::cover()`), whether one pawn can see
another (`lineOfSight`, with standing, crouching and prone) and which ground a faction's enemies
can shoot at (`Sim::threatMap`); `docs/design/cover.md`. Since S6 the whole game state saves to
one binary file and loads back to exactly the same game (`saveSim` / `loadSim`, `simrun --save`,
`--load`, `--save-json`; `docs/design/saves.md`). Since S4 pawns walk instead of hopping from cell to
cell: the cell path is straightened where a pawn fits, speed follows the ground (soil 87%, sand 76%, as
RimWorld) and the slope, and pawns steer around each other deterministically; the snapshot has each
pawn's velocity, ground height and route ahead (`docs/design/movement.md`). Since U2 `USimSubsystem` steps the sim one second at a
time, passes events to `OnSimEvent`, keeps the last two snapshots and blends positions between them
(`GetBlendedLocation`, the one place sim metres become Unreal centimetres), loads `data/defs`, shows
sim timings on screen, and has keys: Space pause, 1/2/3 speed, `.` step, F7 saves a replay to
`Saved/Replays/` (the bug-replay key U12 planned). Since U6 there is an overseer camera (`-Overseer` or console `Overseer.Enter`): WASD pan, Q/E turn, wheel zoom, middle-drag orbit, click to select a pawn, thing or ground cell (picked against the sim, not Unreal collision), with an ImGui speed bar and inspect panel; ImGui is the free VesCodes plugin in `game/Plugins/ImGui/` (not in Git, `assets/manifest.json` says how to get it back) (`docs/design/overseer.md`). Since U5 every sim pawn is drawn as an actor without a movement component that follows the snapshot: the 20 nearest the camera are motion matched (Epic's motion matching run from our own C++, no Animation Blueprint; trajectory from the sim's route), the rest play walk, run and idle loops updated 20 or 8 times a second; the sim's `PawnAction` events (pick up, put down) play a short action animation; `Pawns.MetaHumans 1` draws them as MetaHumans with strand hair only up close (`docs/design/pawns.md`). Since U12 the game saves and loads: F5 quicksave, F9 quickload, an autosave every game day (three files in turn) and F8 writes a bug report folder (replay, save, readable dump, notes) to hand to the cloud (`docs/design/saves.md`, smoke test `saves`). **Every task that adds sim state must add it to the
save** (the doc has the steps) and to the save round-trip test. Since C2 the map has plants: a grid layer (kind, growth, age per cell, `sim.plants()`) filled at map generation from fertility and the temperate forest biome (about 119,000 on a 512 m map) and grown hourly in the growing hours 06:00 to 19:00, dying at their lifespan; `simrun --png` draws them; save format 9 (`docs/design/plants.md`). Since U9 you can walk a colonist yourself: Tab switches between the
overseer view and direct mode on the protagonist (or the selected colonist), in first or third person (V), T takes over the colonist
under the crosshair. In the sim that is two commands, `ControlPawn` and `DirectMove` (a position every step, kept out of walls); while a colonist
is controlled its job ends and the job system and movement system leave it alone until control is let go (**a new think-list node or system
that acts on colonists must skip pawns with `PlayerControl`**); a controlled colonist who goes down or dies is let go. Direct mode holds the game at
1x or paused. Start it with `-SimScenario=Crashlanded -Direct` (the game's default start still has no colonists); save format 7
(`docs/design/protagonist.md`, smoke test `protagonist`).

Since A3 pawns have seeded looks (`docs/design/looks.md`, smoke test `looks`): every humanlike pawn
gets a lineage, body type, weight, height, skin and hair colour from a seed (`PawnLooks`, save format 14;
`data/defs/Lineages`, `LooksRules`; dev command `SetLineage`). As MetaHumans they get real body shapes
(thin, heavy, female, from the engine's MetaHuman body type files) as morph targets on the body *and*
the clothes, our own skin material coloured per pawn, their height as scale, and Emberkin get red skin
and horns. The shapes and materials are made by the `PawnLooks` commandlet (new editor module
`Rim3DEditor`) into `game/Content/Rim3D/Generated/` (not in Git; `assets/manifest.json` says how to
make them again). Everyone still has Kellan's face and outfit.

Since U4 the game draws buildings and items (`docs/design/building-draw.md`, smoke test `buildings`): `UBuildingSubsystem` reads the snapshot and keeps one instanced mesh component per kind of thing per 32 m chunk, rebuilding only chunks whose things changed. Walls, doors, beds, stools, tables and the stove are boxes and cylinders from each def's `visual.parts`, coloured by their stuff; blueprints are blue see-through ghosts, frames rise inside their ghosts as materials arrive and work is done; a door's leaf slides into the wall as the sim's door opens and shuts; items are little piles that grow with the stack. Pieces of this are shared with the terrain's plants (`VisualMesh.*`). Ghosts use a material the `BuildingMaterials` commandlet makes (`assets/manifest.json`; the engine's own translucent materials draw black on instanced meshes). Picking uses the drawn height of a building. Everything stays on the ordinary static-mesh path, so DLSS stays possible.

Since U7 the player gives orders (`docs/design/orders.md`, smoke test `orders`): `UOrdersSubsystem` holds a tool for the left mouse button. The bottom bar has Orders (Mine, Chop trees, Harvest, Deconstruct, Cancel), Zones (Stockpile, Remove zone) and one button per architect category from the defs' `designationCategory`; a building is chosen with a stuff, shown as a grid-snapped ghost that is green where it can be planned and red where it can't (R turns it; a 1 x 1 building can be dragged out along a line), and everything else is dragged out as a rectangle. The sim's marks are drawn from the snapshot as instanced meshes (orange mine, green cut, yellow harvest, red deconstruct, blue stockpile cells). R drafts the selected colonist, a right click with a drafted colonist selected is a move order (on ground) or an attack order (on a pawn of another side), drafted colonists get a red ring and lines to their spot and target, and the Alarm button drafts everyone (a placeholder until F6's defence plans). Orders given while the game is paused make the sim step once so they show. Esc puts a tool down before it clears the selection. No sim changes.

Since U8 the overseer has colony panels (`docs/design/panels.md`, smoke test `panels`): `UPanelsSubsystem` draws a top-left bar with Work, Schedule and Log buttons and one button per colonist coloured by mood; the Work tab (a priority 0 to 4 per colonist and kind of work, left click up, right click back) and the Schedule tab (anything, work, joy or sleep per hour); with a colonist selected a panel with needs, mood and its thoughts, skills and passions, health and bed (assign or free); with the stove selected its bills (add, change mode and count, pause, remove); and a message log under the alarm (deaths, wounds, mood trouble, finished bills, refused orders). All through commands, none changes the sim.

Since U11 fights show on screen (`docs/design/fights.md`, smoke test `fights`; no sim changes): `UFightSubsystem` draws a muzzle flash (blobs, a short light, smoke) at every `ShotFired`, a tracer that flies from the muzzle to where the bullet ended at the bullet's own speed in real time, and an impact when it arrives (dust, sparks and chips, blood); a pawn that is hit flinches (a lean); downed and dead pawns become physics ragdolls on an invisible floor made under them; hits on flesh leave a dark patch on the body at the nearest bone and blood on the ground (**needs `game/Content/Rim3D/Generated/Fights/M_WoundDecal`, made once per machine by the `FightMaterials` commandlet, `assets/manifest.json`**); armed pawns show a placeholder gun floating at the chest (from the weapon def's `visual.parts`); standing pawns that aim face the sim's facing. In direct mode the left mouse button fires at the crosshair through the sim (`ShootCommand` with `player`, aimed by the sim's own `trace`), R reloads, C crouches, Z lies down, E picks up the nearest gun, and a small HUD shows the gun and rounds. `Fight.Hitboxes 1` draws every pawn's hitboxes, and every pawn hit is checked to lie on them (within 5 cm in the smoke test). `Fight.Effects 0` turns the effects off. Not here: a real gun in the hands or aim animations, sounds, first-person gun.

Since U10 the player works with their own hands (`docs/design/handson.md`, smoke test `handson`, tests `HandsOnTests`): in direct mode the crosshair finds a rock, plant, item, building plan or frame (against the sim, not Unreal collision) and **holding F** runs the sim's own job on it in place with the colonist's skill and speed: mine, chop, pick, pick up (at once), put materials into a plan, build a frame; **X** puts down what is carried; **B** takes the architect menu's Build tool in hand with a grid-snapped ghost aimed by the crosshair (wheel picks the building, Q the stuff, R turns, click plans, and the gun stays quiet meanwhile). Sim side: `HandsOnCommand{pawn, mode, thing, cell}` (Work, PutDown, Stop), jobs with a `handsOn` field that skip the walking steps and end as interrupted if the player steps out of reach (**a job on a `PlayerControl` pawn is ticked only if `handsOn`; the think list still skips it**), a made-for-the-job designation that goes again if the work is dropped, `JobSystem::planHandsOn` (the prompt), `jobProgress` (the bar; `ThingView::jobProgress`), save format 19. Letting go of the colonist puts down what it carries. No work animation or sound yet.

Since D7 the data for medicine and disease is in `data/defs` (`docs/design/medicine-data.md`, test "medicine and disease data"): herbal, ordinary and lumen medicine with their potencies, diseases and sicknesses (infection, flu, plague, malaria, sleeping sickness, gut worms, muscle parasites, food poisoning, hypothermia, heatstroke, frostbite, toxic buildup), scars, nine artificial parts with install surgeries, the hospital bed and a crafting spot, and `MedicineRules`. Nothing in the sim reads most of it yet (H1 and E2 do).

Since U3 the game draws the ground and plants (`docs/design/terrain.md`, smoke test `world`): `UTerrainSubsystem` starts
by itself with any sim and builds one mesh per 32 m chunk (a 1 km map is 32 x 32 chunks, about 220 ms
to build). The ground has a vertex per cell corner at the sim's height, coloured by terrain type and soil fertility; **rock stands on it as a
solid 4 m block** (`TerrainDraw::RockHeightM`, picking and the overseer camera know), and a mined cell becomes a rough stone floor, with the mountain's thick
roof still over it. The thin roof of C5's rooms is a second section of the chunk; **roofs are hidden in the overseer view and shown in direct mode**
(`Terrain.Roofs` overrides). Mining rebuilds only that chunk (about 0.1 ms). Plants are instanced low-poly meshes made at start from
each plant def's new `visual` field (stem and crown shapes with colours; A1 can set `visual.mesh` instead), one component per chunk and kind, with cull
distances for grass; the sim's plant events and a rotating scan of chunk plant sizes keep them current, no snapshot copy. Since A2 the ground
has CC0 PBR textures (grass, sand, gravel, rock blended by terrain type and slope; the generated material is not in Git, without it the old flat colours are drawn). The old Stage 0 terrain test is still the `terrain` smoke test; the other smoke tests now
get their ground from this subsystem. No sim changes except `USimSubsystem::GetSimGeneration`.

Since F1 every pawn with a body (`race.body`) has per-part health: the Human body's 64 parts, injuries
with pain and bleeding, blood loss, downed (pain shock, unconscious, can't move) and death, slow natural
healing and tending (`sim.health().applyDamage`, the dev commands `DamagePawn` and `TendPawn`, events
`PawnInjured`/`PartLost`/`Downed`/`GotUp`/`Died`, `downed` and `dead` in the snapshot, `sim.healthReport`;
`docs/design/health.md`). Injured pawns walk slower and downed ones stop. Capacities now work per limb
(one lost leg is 50% moving), see `starting-data.md`. The protagonist from the Crashlanded start has 2x
part hit points. Infections and diseases came with H2 (below).

Since C1 pawns work through a job system like RimWorld's (`docs/design/jobs.md`): a think list
(work, then idle; emergencies, defense, needs and schedule slot in ahead of work later), the 20 work
types from the data in Work tab order with priorities 1 to 4 per pawn (`SetWorkPriority`; colonists
can't do the work their backstories and traits rule out), work scanners that take the nearest target
and skip ones nobody can reach, reservations so two pawns never go for the same thing, and jobs as
steps with fail checks (a pawn that fails remembers the target for 10 minutes). Stockpile zones
replace the placeholder stockpile: priorities Low to Critical, a filter, one stack per cell, better
stockpiles pull from worse ones (`CreateStockpile`, `RemoveZoneCells`, `SetStockpilePriority`,
`SetStockpileAllowed`), and `OrderHaul` is "prioritize hauling". Hauling is the first job on it;
items stack up to their stack limit. A downed pawn drops its job and what it carries. Events
`JobStarted`/`JobEnded`, and the snapshot shows each pawn's job, load and the zones. Save format 6:
**saves from before C1 (U12's quicksaves too) no longer load** (`docs/decisions/0005`).

Since C6 colonists have food and rest (`docs/design/needs.md`): food falls 1.6 a day and rest 0.95 a
day in bands, as the RimWorld wiki says; a hungry pawn picks the tastiest food it can reach, takes it to
a chair next to a table if there is one (else eats where it lay) and eats; a pawn sleeps in its own bed,
else the nearest free one (which it then owns), else on the ground; the hourly schedule (Anything, Work,
Joy, Sleep; standard Sleep 22:00 to 05:59) sends tired pawns to bed, and a pawn hauling or waiting puts
the job down when it gets hungry or tired. Starving kills (`DeathCause::Starvation`). Commands
`SetSchedule` and `AssignBed`; events `PawnAte`, `PawnWokeUp`, actions `Eat`, `LieDown`, `GetUp`; the
snapshot has `food`, `rest`, `asleep`. Needs exist only where the data has a `NeedRules` def. The Crashlanded
colonists eat through their starting food in about 5 days and begin to starve around day 8, so **farming (C2, C3) and cooking (C7) are now the way to
keep them alive**. Beds, tables and chairs are C4's defs: it reads `building.bed`, `building.isTable`,
`building.isSittable` and `stats.bedRestEffectiveness`. Save format 8 (formats 6 and 7 still load).

Since C3 colonists mine, chop and harvest on the player's marks (`docs/design/mining.md`): the map has a rock layer
(`sim.mineables()`: 2 or 3 rock types in patches and ore lumps inside them, each cell with hit points), `DesignateCommand` and
`CancelDesignationsCommand` mark rock, trees and bushes, and the Mining and Plant cutting work types dig, fell and pick. Mined rock
leaves chunks (or steel, silver, components) and the cell becomes rough stone, so regions and paths open up. Speed and yield follow the
Mining and Plants skills, which also gain XP. Events `CellMined`, `PlantRemoved`, `PlantHarvested`, `DesignationsChanged`; the
snapshot lists the marks; save format 14. `simrun --gather RADIUS` marks everything near the colonists and reports what got done.

Since C9 colonists have a mood, 0 to 100 (`docs/design/mood.md`): base 50 plus trait offsets plus thoughts, the
level following at 12 an hour up and 8 down and standing still asleep. Situations (hungry, ravenous, starving;
drowsy, tired, exhausted) count while they hold; memories (ate without a table, ate raw food, ate a fine or
lavish meal, slept on the ground) last 0.6 days. The three break thresholds (35%, 20%, 5%, moved by traits
like Nerves) are recorded as `MoodBand` with a `PawnMoodBand` event; **no mental breaks yet**. "Slept outside"
starts when a pawn wakes up outdoors (C5). `thoughts()` is what the colonist panel (U8) reads. Thought
numbers other than Hungry are recalled, not verified. Save format 11.

Since C10 there is one test that runs the whole colony together (`docs/design/colony-scenario.md`,
`simrun --scenario colony`, in CI on seeds 42 and 7): the six Crashlanded colonists build a walled room with a door,
six beds, a table with stools and a stove, mine, chop and pick on marks, cook from a bill and sleep in assigned beds for 5 days. It fails
if anyone dies or starves, stands stuck for a game hour, or a mark or building is left undone. Its first runs found four real
bugs, now fixed: a wall finished under a walking pawn left the pawn thinking it had arrived; pawns walking past shoved builders and
cooks out of their working cell (new `Mover::hold`, set by the job system for stand-still steps); two pawns slid along a wall for
65 game hours without giving up (sliding is no longer progress, so they time out and re-path) and starved; steel lying under a new
wall was destroyed instead of moved, failing the delivery that was fetching it. **Anything new that colonists do should get a line
in that script.** No save format change (`Mover::hold` is not saved).

Since F2 pawns can shoot (`docs/design/combat.md`): five guns from the wiki, real bullets that fly
with speed (RimWorld's x3, `tuning.json`) and drop, a spread cone instead of a hit roll (sized so a
standing man in the open is hit as often as RimWorld's hit chance; Shooting skill tightens it),
recoil, warm-up, bursts and cooldown. Bullets stop at the ground, rock, walls and sandbags (which
lose hit points and break) and pawn hitboxes for standing, crouching and prone (downed pawns lie
prone); armor (flak vest, flak pants, helmet) deflects or softens hits by RimWorld's rule, then the
part hit is injured. Commands `Equip`, `Shoot` (aimed, or the player's trigger) and `SetStance`;
events `ShotFired` and `ProjectileHit`; snapshot projectiles, stance, facing and gun; save format 12.
The fighter AI that uses them is F4's (next paragraph).

Since F4 pawns fight sensibly (`docs/design/fighters.md`): `DraftCommand` takes a colonist off work and
the fighter AI on; `MoveOrderCommand` (go there and hold, in the best cover within 2 m) and
`AttackOrderCommand` (shoot this one) are RimWorld's move and attack. Pawns have sides (`Faction`;
none means the player's) and every other side's pawn fights by itself and advances; until raids (F6)
the dev command `SetFactionCommand` makes enemies. Twice a second a fighter looks for enemies (its side
shares what it sees), picks the closest able one, scores the cells within 10 m for cover against the 4
nearest threats, being seen, having a shot, range, walking and crowding, then walks there, crouches,
and pops up over sandbags or steps out past a wall's end to shoot, then ducks back. Outnumbered two to
one or badly hurt it falls back. The F3 threat map isn't used (too slow to rebuild; fighters.md says
why); 30 against 40 costs about 0.35 ms a step in the cloud. Snapshot `faction`, `drafted`,
`fighting`, `fightTarget`, `fightSpot`, `fallingBack`; save format 15. **A new system that acts on
pawns must skip pawns with `Fighter`** as the job system does.

Since C20 colonists have a social life (`docs/design/social.md`, tests `SocialTests`, the colony scenario prints `talks`): every
pawn with needs gets a `Social` component (opinion memories, stored bonds). A pawn thinks of another by a hash-based compatibility
(-10 to 10), the other's traits (`opinionOfMe`: Abrasive -20), bonds (lover +40, spouse +60, ex -25) and fading memories; friends
(both 20 or more) and rivals (-20 or less) are worked out, never stored. About every 6 game hours a pawn with someone in the same room within
6 m picks an interaction by D9's weights and the opinion limits (chitchat, deep talk, kind words, slight, insult, romance attempt,
proposal, breakup); at a table or game beside others every 15 minutes. Each changes the listener's opinion, starts mood thoughts and
gives the talker Social experience. Romance and marriage are bonds only (one at a time, adults, orientation both ways); a death gives
the spouse, lover, friends and rivals their thought. An insult can start a fistfight (`SocialFight`: both walk up and swing fists even
with a gun in hand, ends at pain 0.25, a downed pawn, 5 minutes or a draft). Events `Interaction`, `BondChanged`, `SocialFight`,
dev command `InteractCommand`, snapshot `partner` and `socialFight`, save section `social`. **A new system that acts on pawns must skip
pawns with `SocialFight`, as for `Fighter`.**

Since F5 fighters aim like players (`docs/design/aiming.md`): Shooting skill sets a reaction time
before shooting a new target (0.5 s at skill 0, 0.17 s at 20), how well a shot leads a moving target
(a skill 20 shooter hits a man walking past about as often as one standing, a novice almost never)
and reload speed. Guns have magazines (revolver 6, assault rifle 30...; ours) that reload by themselves
when empty, `ReloadCommand` reloads early, and fighters top up in cover when they have no shot.
Fighters sidestep slow projectiles they see coming in time (bullets are far too fast; for grenades
and arrows later). Events `PawnAction` `Reload` and `Dodge`; snapshot `rounds`, `magazineSize`,
`reloading`; save format 17.

Since F6 there are raids and a colony defense (`docs/design/raids.md`): `StartRaidCommand` (dev until
the narrator) buys pirates with RimWorld's raid points (from colony wealth and colonists, the wiki's
curves; about 50 points for the Crashlanded start) among three gunner kinds (`data/defs/PawnKinds`,
`Factions`), each a whole person with a gun and some flak, and walks them in at a map edge toward the
colony. The squad advances, holds or falls back by comparing its strength (health, gun, armor) with
the enemies it knows, and routs off the map after losing half its pawns or after 10 to 15 game hours.
The colony alarm sounds by itself when a colonist spots an enemy (or `SoundAlarmCommand`) and stops
when no enemy can fight any more; colonists then follow their defense role (`SetDefenseRoleCommand`):
Defender (holds its defense spot, or a line 15 m from home toward the threat and fights freely once
in contact), Shelter (goes to the room marked with `MarkShelterCommand`) or Keep working (until an
enemy is within 20 m). Drafting still wins. Events `RaidArrived`, `SquadChanged`, `AlarmChanged`,
`PawnLeftMap`; snapshot `alarm`, `squads` and per pawn `defenseRole`, `defending`, `sheltering`,
`fleeing`, `squad`; save section `raids` and `fighters` 2. `simrun --raid POINTS --armed` plays a raid and reports it (CTest
`simrun_raid`). Findings for F7: on open ground, crouched pawns are hit about 1 shot in 100 at 20 to
30 m, so fights take long and downed colonists bleed out (no rescue or doctors yet).

Since D3 the game has real starting data in `data/defs/`, written by hand with RimWorld's numbers
from the RimWorld wiki (there is no RimWorld install to import from; `docs/decisions/0003`):
terrain fertility, wild plants and the temperate forest, basic items, the Human, skills, work
types, traits, our own backstories and names, the Crashlanded start, the Human body, capacities,
injuries and blood loss (`docs/design/starting-data.md`). `check_defs.py` now also checks that
defs name defs that exist. `simrun --pawns/--items` runs on the real data.
Not written yet: sandbags and thoughts; the tasks that use them
(C9) add them the same way. F6 wrote the raiders (the Pirate faction, three gunner pawn kinds, `RaidRules`). C7 wrote the recipes (simple meal, four simple meals, fine meal) and `BillRules`. Guns, bullets, flak gear and hitboxes came with F2. C4 wrote the buildings (wall, door, bed, stool, three tables,
fueled stove).

Since C4 colonists build (`docs/design/construction.md`): `PlaceBlueprintCommand{def, stuff, cell, rot}`
plans a building, pawns with Construction work carry the materials to it (the blueprint becomes a frame
with the first delivery), build it at a speed from their Construction skill and Manipulation, and
`DeconstructCommand` takes a building down for half its materials back (`CancelBuildCommand` takes back
a plan and gives every delivered material back). Blueprints and frames are things that block nothing and
are not on the building layer; a finished building spawns, rebuilds the regions and pushes out pawns and
items it lands on. Wall, door, bed, stool, three tables and the fueled stove are in
`data/defs/Things/Buildings.json` (costs, work and hit points from the wiki), numbers in
`ConstructionRules`. Save format 10 (formats 6 to 9 still load); the snapshot has each plan's stage, progress
and materials. Not built yet: failed builds and skill learning, repair.

Since C5 doors open and cost time, enclosed rooms get a roof, and rooms have roles (`docs/design/rooms.md`). A pawn
can't walk into a closed door's cell: it waits at the edge while the door opens (23 steps) and the door stays open
55 steps after the last pawn; paths count a door as 3.5 m extra; an open door stops blocking sight. A room is
the regions joined across every border except doors; a room that reaches the map edge or is over 2,000 cells is the
outdoors; any other room gets a thin roof by itself (cells within 6.9 m of a wall, door or rock) and a role from what is
in it (2 beds Barracks, 1 Bedroom, a stove Kitchen, a table DiningRoom). `sim.rooms()` answers `roomAt`, `roleAt`,
`indoors`; the snapshot has the rooms, the roof cells and each door's openness; "slept outside" now starts. Rooms and
roofs are rebuilt from the walls, not saved; save format 13 adds door states. Not built yet: roof collapse, room
temperature, cleanliness and beauty, locked and per-faction doors, owner-assigned bedrooms.

Since C7 the stove cooks (`docs/design/bills.md`): `AddBillCommand{building, recipe, mode, count}` puts a bill
on a work building (modes: do X times, do until you have X, do forever; `RemoveBillCommand`, `SetBillCommand` change
or pause it), and colonists with Cooking work fetch the ingredients (the nearest raw food to the stove, up to 8 stacks,
all reserved), work at a speed from their Cooking skill and Manipulation, and drop the meals by the stove, where
haulers and hungry pawns find them. Recipes are a new def kind (`data/defs/Recipes/`): simple meal (10 berries, 300
ticks), four simple meals at once, fine meal (needs Cooking 6 and meat, which no item is yet). Simple and fine meals
are in `Items.json`. A job that ends early gives the ingredients back. New job `DoBill`, event `RecipeDone`, action
`Cook`; save format 18 (formats 6 to 17 still load). **Not built: skill
learning, bill reordering.** (Stove fuel came with C11, below.)

Since 0004 the game has its own setting (`docs/design/lore.md`: the year 6650, slow star travel,
the fallen Lattice, magic called resonance) and our own names for RimWorld's proper names
(`docs/design/naming.md`: Impids are Emberkin, mechanoids the Remnant, insectoids chitinids,
storytellers are narrators named Orrin, Maren and Jinx). **Use those names in new data, code and
docs**; plain words like steel and rifle stay. Item words like plasteel are only proposed so far.

Since E5 buildings can have power (`docs/design/power.md`, tests `PowerTests`, `simrun --power`): conduits and closed switches join the
buildings beside them into nets; generators (wood-fired, solar by the sun and the open share of its roof, wind turbine by wind and clear air),
consumers (lamps, heaters, benches; any def with `power.consumption`) and batteries (charge kept at 50%, `idleDrain`) balance every step, and a
net that cannot cover its consumers goes dark as a whole, coming back only after its batteries hold a minute of the shortfall. `sim.power()` answers
`running(b)` (**a building that draws power must be checked with it before it works**; bill jobs already are, via `JobSystem::buildingRuns`),
`powered`, `netOf`, `nets`, `wattsOf`, `storedIn`, and does `flick` (`FlickCommand`: switches, consumers, generators), `setDraw` (E2's heaters ask for
less when warm) and `shortCircuit` (`ShortCircuitCommand`; empties the net's batteries, `ShortCircuit` event with the energy for T3, F9 and E4).
Events `PowerChanged`; `ThingView` `power`, `powerNet`, `powerWatts`, `batteryFill` and `Snapshot::powerNets` for U19. Save section `power` (version 1).
Solar panels follow E3's `lights().skyGlow()` and lamps that draw power glow only while `running` (the lamp layer is made again when power changes). **Two things are stubbed until their tasks land, each a one-line hook on `sim.power()`:** wind is
a constant until E1 calls `setWind`, and **wood-fired generators run without fuel until C11 calls `setFuel`** (whoever merges second wires it).
Since E3 every cell has a light level (`docs/design/light.md`, tests `LightTests`, `simrun --light FILE --hour H`): the sun by the hour of the day on cells with no roof, plus lamps (`glower`, with new `TorchLamp` and `Campfire` defs) falling off to their radius and stopped by walls; `sim.lights().lightAt(cell)`. Dark cells slow work (mining, plants, building, cooking) to 70% and walking to 85% at full dark. Rebuilt on change, not saved (no save format change). **The sim starts at midnight, so a test with the real defs that counts work steps needs a lamp beside the worker**; the tests' own small defs have no `LightRules` and no night.

Since E1 the sim has a calendar, an outdoor temperature, weather and snow (`docs/design/weather.md`, tests `WeatherTests`, `simrun --days 60 --weather` prints a line a day): the 60-day year in four seasons (`SeasonChanged`), `sim.weather().outdoorTemperature()` from the biome's season means, a day cycle (coldest about 04:20, warmest about 16:20) and a slow random drift, and weather chosen by the biome's commonalities among the kinds that can happen at that temperature, lasting its `durationHours`, blending in over 1.6 hours (`WeatherChanged`, snapshot `weather`). Under the open sky rain, fog, storms and snow slow walking, cut the hit chance, shorten how far a fighter sees and dim the sun (`Lights::skyGlow`). `weather().wind()` drives wind turbines. Snow falls and melts hourly per cell (`weather().snowDepth(cell)`) and slows walking by depth. `SetWeatherCommand{weather, hours}` is the dev command. E1 checked D4's weather numbers against the wiki and fixed them (`weather.md` lists what). New save section `weather` (the sim and snapshot gained a Weather system; no save format change). **The weather is random from the first hours, so a test with the real defs that needs a clear sky or an exact walking speed sends `SetWeatherCommand{"Clear", 1000}` first** (`LightTests` and `PowerTests` do); the tests' own small defs have no climate and always clear weather.

## Stage 1 progress

40 of 43 tasks done (D1, D2, D3, U1, S1, S2, S5, S6, F3, S3, U2, S4, U6, U5, C8, U12, F1, C1, U9, C6, C2, C4, C9, F2, C5, C3, F4, A3, F5, U3, U4, U7, C7, U8, U11, U10, C10, A1, A2, F6); G1 and G2 are left (F7 done). Tick tasks in `docs/plans/stage-1.md` as they merge.

## Stage 2

Planned 2026-10-25 in `docs/plans/stage-2.md`: "a colony that lasts a year", 74 tasks in seven
waves (seasons, weather, temperature, light, fire, power, farming, crafting, apparel, research,
medicine, animals, melee and grenades, two-storey buildings, the narrator and events, prisoners,
traders, protagonist talents and loadout). Its extra rules keep parallel threads from colliding.
**Wave 1 is open now in the cloud, alongside the rest of Stage 1:** S7 (saves and commands that
merge in parallel; every sim task that saves state waits for it), E3 light, and the data tasks D4,
D5, D6, D7, D8, D9, D11. D4 and D6 done (crops, three climates, weather kinds; apparel, textiles and tailor benches: `docs/design/starting-data.md`). S7 done: a save is
now named sections, each with its own version, and commands are saved by name, so **sim tasks that
save state can start; none of them bumps the save format number again** (it stays 20; add your own
section, `docs/design/saves.md` "Adding to the save"; a new system's checklist is in
`docs/design/bridge.md`). Format 6 to 19 saves still load. Count in the plan. Tick tasks in `docs/plans/stage-2.md` as they merge.

Stage 2 done so far: **D7** medicine and disease data (`docs/design/medicine-data.md`), **D11** building data 2 (power, climate, light, floors, furniture;
`docs/design/starting-data.md`).
**D5** animal data (15 animals, bodies, meat, leather, milk, eggs, wool: `docs/design/animals.md`).
**E5** power (`docs/design/power.md`).
**E3** light and darkness (`docs/design/light.md`).
**E1** seasons, weather, outdoor temperature and snow (`docs/design/weather.md`).
**D8** production data (work tables, stone blocks, melee weapons with tools; the meal recipes still list only the fueled stove, C14 adds the electric stove).
**C18** recreation, comfort and outdoors (`docs/design/recreation.md`, tests `RecreationTests`, colony scenario): colonists have three new needs (`Joy` component; save section `recreation`). The standard schedule now has **Joy 19:00 to 21:59**; in Joy hours (or when bored with no work, Anything hours) they play horseshoes, chess or billiards, chat at a table, stroll or watch the clouds (`JobType::Recreate`), kinds wear in with tolerance. Comfort follows the bed or chair in use, Outdoors the roof. The D9 thoughts apply by stage (`MoodSystem::conditionValue` is where a task adds its own staged condition). Snapshot has `joy`, `comfort`, `outdoors`. Not yet: talk while chatting (C20), weather for the clouds (E1), the Unreal side (animations, a need bar; a U task).

**C21** research (`docs/design/research.md`, tests `ResearchTests`): one current project, `SetResearchCommand` picks it; colonists with the Research work type sit at a research bench and add points per second by Intellectual skill and bench speed (`JobType::Research`); finished projects open the defs with a `researchPrerequisite` (plans and bills fail until then); `Snapshot::research`; save section `research`. A new colony has nothing researched (a scenario may list `startingResearch`). Not yet: multi-analyzer bonus and facility check, skill XP, gating floors/plants, the Unreal research tab (U18).

**H1** doctors, medicine and rescue (`docs/design/medicine.md`, tests `MedicineTests`): the Doctor work type tends colonists' wounds (`JobType::TendPatient`, the bleeding first) with the strongest medicine their care setting allows (`SetMedicalCareCommand`: NoCare, NoMedicine, Herbal, Normal, Best), quality from Medicine skill, medicine and bed offset (`MedicineSystem::tendQuality`); downed colonists are carried to a medical bed, else their own or a free bed (`JobType::Rescue`, the patient's position follows the rescuer's); hurt colonists rest in bed until healed (`JobType::BedRest`, work types Patient and PatientBedRest); hospital beds are not slept in; healed injuries may leave scars or old wounds (`Injury::peak`, `PawnScarred`); emergency work types are asked first at each priority and a pawn on a droppable job looks for them every 10 s; events `PawnTended`, `PawnScarred`, actions `Tend`, `LiftPawn`, `LayPawn`; save section `medicine`, health section 3. Also fixed: saves made while someone was cleaning filth could not be loaded.

**H3** surgery and prosthetics (`docs/design/surgery.md`, tests `SurgeryTests`): `Operations` on a patient (`AddOperationCommand`, `RemoveOperationCommand`, `SurgerySystem`), the `Operate` job (`JobType::Operate`, DoBill steps with the patient for the bench, work giver `Operate` under Doctor), the success chance (`SurgerySystem::successChance`), artificial parts in `Health::added` (`installPart`, `uninstallPart`, `removePart`, `botch`, `partCondition`; efficiency replaces the part's, children are covered), `DeathCause::Surgery`, event `OperationDone`, action `Operate`; patients with an operation go to bed (`JobSystem::needsBedRest`); health save section 4, medicine section 2.

**H2** infections and diseases (`docs/design/diseases.md`, tests `DiseaseTests`): `Health::diseases` and `immunities`; every `diseaseUpdateSeconds` (60) immunity rises and severity moves (not immune up, immune down, tended down by quality) until the pawn dies at the lethal severity (`DeathCause::Disease`) or the disease ends (immunity stays, except infection); wounds roll `infectionChance` when dealt (`Injury::infectAt`, 6 to 18 h, tending first may stop it; cleanliness scales the chance); `tendAll` tends diseases for `tend.durationDays` and `needsTending`/`needsRest`/`urgentlyNeedsTending` know them; gut worms and muscle parasites cure at a total tend quality of 3; stages add capacity offsets, caps and pain; `foodRateFactor`/`restFallFactor` feed `NeedsSystem`; poisoned meals give food poisoning (the spoilage handler); mood situation `illness`; `ContractDiseaseCommand`; **T3 hook:** `HealthSystem::outbreak(disease, candidates, victims, rng)` and `onsetMtbDays`; events `PawnSick`, `PawnRecovered`; health section 4; D7's disease numbers replaced by the wiki's. Not yet: vomiting, animals' diseases, rotten-food poisoning, the health tab's disease list.
**C22** prisoners (`docs/design/prisoners.md`, tests `PrisonerTests`, save section `prisoners`): a bed marked with `SetPrisonBedCommand` becomes a prison bed (`PrisonBed`; only prisoners sleep in it, `findBed`, `findPatientBed` and `assignBed` keep the two apart); the Warden work type has three scanners, `CapturePrisoners` (a downed enemy of another side goes to a free prison bed by the Rescue job's steps, `JobType::CapturePrisoner`, unless an able enemy is within 25 m), `FeedPrisoners` (`JobType::FeedPrisoner`, food rises, `PawnAte` "fed") and `ChatWithPrisoners` (`JobType::WardenInteract`, every 6 game hours); a `Prisoner` component (mode, resistance 5 to 9 at the start, times) keeps its `Faction` but it has no `Fighter`, no `Raider`, no Work tab row and a prisoner thinks only in `JobSystem::stepPrisoner` (sleeps in its bed, never fetches food); fighters, turrets, the alarm and raid squads ignore prisoners (**a new system that picks enemies must skip pawns with `Prisoner`**); `SetPrisonerModeCommand` (NoInteraction, ReduceResistance, AttemptRecruit, Release); a talk lowers resistance by 1.0 x mood factor x the warden's negotiation (Social, Talking); recruiting joins the colony, release walks off the map; doctors tend prisoners; events `PrisonerCaptured`, `PrisonerChatted`, `PrisonerRecruited`, `PrisonerReleased`, `PrisonBreak`, actions `Chat`, `FeedPawn`; thoughts `Captive`, `Captured`, `WardenTalk`; snapshot `prisoner`, `prisonerMode`, `resistance`, `prisonBed`. **T3 calls `PrisonerSystem::breakOut` for the prison break incident.**
**C23** trade (`docs/design/trade.md`, tests `TradeTests`, save section `trade`): `TradeSystem` keeps faction goodwill (a start from the seed and the faction's `startingGoodwill`, drifting back 0.2 a day; hostile at -75), and visits: `startVisit(faction, Visitors|Caravan|Orbital, traderKind, edge)` brings villagers, a trader with 2 to 4 guards, or a pawnless ship with stock and silver rolled from its `TraderKinds` def. Visiting pawns carry `Visitor`, walk as Flee-mode fighters (never shoot) and are nobody's enemy (fighters, turrets, the alarm, wardens skip them); they gather near the colony's middle, wander, and walk off the edge when their time is up (visitors 6 to 14 h, caravans 12 to 20 h, ships 16 h). `TradeCommand{visit, negotiator, buy, sell}` trades all or nothing: the colony buys at 140% and sells at 60% of market value (weapons 0.2, furniture 0.7), bettered by the negotiator's Social skill (30% at 20) and the protagonist's trade talents, capped 39.5%; silver is the silver items lying on the map, and every item on the map is the colony's to sell (no trade beacon yet); a trader short of silver takes the surplus goods free. Also `StartVisitCommand`, `AdjustGoodwillCommand`, events `VisitArrived`, `VisitLeft`, `TradeDone`, `GoodwillChanged`, snapshot `visits` and `goodwill`. **T1 must call `startVisit` from its incident defs** (`TraderCaravanArrival`, `VisitorGroup`, `OrbitalTraderArrival`) and `setPriceDisadvantage` from the difficulty; U19 builds the trade window on `unitPrice`, `priceImprovement` and the snapshot stock. The state hash adds nothing until a visit or goodwill change happens, so older replays keep their hashes.

**P2** recoil kicks and a dodge roll (`docs/design/shooter-feel.md` "Built", tests `ShooterFeelTests`, save section `feel`): each gun has a `recoilKicks` list (degrees up and to the right per shot of a spray); the player's shots (`ShootCommand` with `player`) fly where the shots before have lifted the aim, the kick holds 5 steps then wears off, and the spray restarts after 15 steps; `Snapshot` has `kickUp`/`kickSide` for the camera. `DodgeRollCommand{pawn, dx, dy}` rolls the protagonist 4 m: 3 steps start-up, 15 rolling (bullets pass through for the first 12), 9 recovery, 6 waiting; the sim moves the pawn (**`DirectMove` is ignored while `rollLocked`**), shooting is off, a roll cancels aiming and firing but not a reload; snapshot `rollPhase`/`rollStepsLeft`/`rollDir`/`hitProof`, `PawnAction::Roll`. Numbers are ours (`CombatRules`, `Weapons.json`). **Not verified on screen: U21 binds the key, plays the animation over the sim's motion, applies the camera kick from the snapshot and must follow the sim's position during a roll (it must not keep sending its own).**
**P3** talent tree (`docs/design/talents.md`, tests `TalentTests`): the protagonist earns talent XP from finished jobs (100, 125, 150... XP per point), spends points with `SpendTalentPointCommand` on seven talents (build speed, aim spread, carry capacity, trade price; second tier needs rank 3 of the first); stats applied through `TalentSystem::statFactor` in `JobSystem` and `CombatSystem`; `Snapshot::talents`, event `TalentPoint`, save section `talents`. Not yet: combat XP, the trade stat (no trade system), the Unreal talent screen.
**P1** several weapons (`docs/design/weapons.md`, tests `WeaponsTests`, save section `weapons`): `Gear::stowed` holds the weapons carried on the body besides `Gear::weapon` (the one in the hands, which everything else still reads); one weapon to a slot (`WeaponSlot` Primary, Sidearm, Melee; guns say `weaponSlot` in their def, the revolver and autopistol are sidearms). `CarryWeaponCommand{pawn, item}` adds a weapon, `SwitchWeaponCommand{pawn, slot}` brings one up in `CombatRules.weaponSwitchSteps` (rifle 36, sidearm 18, melee 27 steps) during which the pawn can't shoot, reload or swing; each gun keeps its own magazine. The fighter AI (`chooseWeapon`) takes a melee weapon within 2.5 m of its target, a sidearm within 9 m, else the rifle, with a 2 m margin to stop flip-flopping; pawns with one weapon behave as before. Weapons on the body count in C24's load (`bodyWeaponMass`: slower walking, less room for hauling). Snapshot `carried[3]`, `switchSlot`, `switchStepsLeft`; `PawnAction::Switch` and `WeaponSwitched`. **U22 binds the switch key and draws holstered weapons; nothing is on screen yet.**

**D12** research data (22 projects, tech levels, two research benches, content gated by `researchPrerequisite`: `docs/design/research-data.md`).
**E2** room temperature is in (`docs/design/temperature.md`, tests `TemperatureTests`, `simrun --outdoor C`, CTest `simrun_temperature`): every roofed enclosed room has a temperature that follows the outdoors through its roof, walls, doors (open ones much faster), vents and rock, mixes when rooms join and split, and is pushed by heaters, coolers and campfires (`heatPusher` in the defs; **E5 power decides which run**: `Sim` wires `PowerGrid::running` into `TemperatureSystem::setSourceRunning`, a campfire needs none, and C11 fuel will add its test the same way). Pawns get Cold and Hot thoughts outside their comfortable range, and hypothermia or heatstroke (new *environment hediffs* in `Health`, with stages on the capacities and death at 1.0) outside the safe range, and a rare frostbite injury below -10. **Outdoor temperature is a stand-in until E1** (`Sim::outdoorTemperature()`: the biome's season and a daily swing; E1 replaces its body and everything else reads `temperature().outdoor()`); **what a pawn wears widens its comfort range** (C15 replaced the flat 12 degree stand-in: `Sim` wires `ApparelSystem::insulation` into `setComfortModifier`; a naked human has the plain 16 to 26). Colonists seek shelter since the colonist needs extras (see the top of this file). Save: section `temperature` 1 and `health` 2, no format change.

**F8** melee is in (`docs/design/melee.md`, tests `MeleeTests`): fists and the D8 melee weapons swing with a
wind-up, a hit moment and a recovery (the whole swing is the tool's cooldown, so RimWorld's damage per second
holds); at the hit a level strike is traced against hitboxes as far as the weapon reaches (fists 0.85 m, spear
1.9 m), aimed with a spread that hits a standing man as often as RimWorld's melee hit chance; damage goes through
armor like a bullet's (`CombatSystem::hitPawn`). Defenders read a swing after a reaction time from Melee skill,
then sidestep (fighters, as often as RimWorld's dodge chance) or block with a melee weapon from the front (ours).
Fighters with a melee weapon or the Brawler trait and no gun charge; others strike back at enemies in reach, and
unarmed fighters no longer walk at their target; a fighter falling back stands and fights an enemy at arm's
length. `MeleeCommand` (Attack, Block) for the player and dev use, events `MeleeSwing`, `MeleeHit`, `PawnAction`
`Block`, snapshot `meleePhase`, `meleeStepsLeft`, `meleeTarget`, `blocking`, save section `melee`. **C20's
social fights and N5's animal fights start swings with `MeleeSystem::attack`.**

**F9** explosives and grenades are in (`docs/design/explosives.md`, tests `ExplosiveTests`): `CombatSystem::explode`
is the one blast (radius, falloff to 40% at the edge, three sample points per pawn traced from just above the
ground so cover and walls shield, a prone pawn takes less, 2 to 4 fragments each through `armorPass`, a knock-down
for a big hit, and buildings take x2/x4/x8 by material with walls between shielding). A frag grenade (50 damage,
radius 1.9 m) is a Things item on a pawn's belt (`Belt`, 10 per pawn, `ExplosiveSystem::take`/`give`); `ThrowCommand`
winds up (none for the player), throws it in a flat or steep arc planned against walls and cover, and it explodes
50 steps after landing. A grenade is a `Grenade` entity (no `Thing`) in the snapshot's `projectiles`. Fighters
**dive** from a grenade they see (run out of the radius, or lie prone if there is no room; F5's `dodgeUntil`) and
**throw** at two or more enemies together or at one they cannot shoot, never with friends in the radius.
`ExplodeCommand` is the dev/player blast. Events `GrenadeThrown`, `GrenadeLanded`, `Explosion`, `PawnKnockedDown`,
`PawnAction` `Throw` and `Dive`; save section `explosives` 1. **Molotovs wait for E4 (fire); F11's IED trap, F12's
sappers and U21's effects call `CombatSystem::explode`.**

**F11** turrets and traps are in (`docs/design/defense.md`, tests `DefenseTests`): `Turret_Mini` is a powered building (100 W, research
`GunTurrets`) that picks the nearest seen, able, non-animal enemy in its gun's range, winds up, fires bursts of real bullets
(`CombatSystem::fireFrom`, a shot from a gun no pawn holds) and blows up when combat destroys it (any building with `explosion` and
`explodeWhenDestroyed` does; deconstructing never does). `TrapSpike` (5 stabs, 100 total) and `TrapIEDExplosive` (a 3.9 m blast through
`CombatSystem::explode`) spring under any pawn that does not know them: the colony's side always does, an enemy side learns a trap when one
of its pawns springs it or one of its fighters notices it within 4 m, and then its fighters keep their spots off it and bend their walks round it
(`DefenseSystem::avoidsCell` and `detour`). `RearmTrapCommand` sets a sprung spike trap again; **no colonist job rearms traps yet and raiders do not
shoot at turrets (both in `docs/design/defense.md` "Not done yet")**. New events `TrapSprung`, `TrapRearmed`; snapshot `turretPhase`, `turretTarget`,
`trapState`; save section `defense` 1. Research now has 23 projects.

D9 (thoughts, recreation, mental break and social data) is in: `docs/design/thoughts-data.md`. Data only; C15, C17, C18, C19, C20, E2 and E3 read it.
**C15** apparel (`docs/design/apparel.md`): clothes worn in layers with armor and insulation per piece (stuff times quality), wear and tear (absorbed damage and 0.4 HP a day), tattered, naked, nudist and dead man's clothes thoughts, outfit policies (`SetOutfit`, `EditOutfit`, `AddOutfit`, `RemoveOutfit`), a change-clothes think node and a strip job for the downed and dead (`Strip`). Colonists start dressed. Insulation widens the comfortable temperature range (see E2). The starting T-shirt and pants hold a colonist to about 4 degrees outdoors; parkas (C14 tailoring) are what winter needs. Save section `apparel` 1.
**C14** crafting (`docs/design/crafting.md`): a building def's `workGiver` names the work giver that offers its bills (`DoBillsGiver` in `WorkGivers.cpp`; a new bench needs that and its recipes). `CraftingSystem` rolls a product's quality from the crafter's skill (`CraftingRules.qualityChances`, the wiki's table) and picks its stuff; bills have `skillMin`/`skillMax`, `radius`, `storeZone`, `unpauseAt` and `disallowed` (`SetBillOptions`) and an order (`MoveBill`). Save sections `bills` 2 and `crafting` 1. Butchering is N2 (done); the stuff and quality of weapons are stored but not used in damage yet.
**C17** room stats, beauty and filth (`docs/design/room-stats.md`): floors and filth layers, a cleaning job (indoors only for now), space, beauty, wealth, cleanliness and impressiveness by RimWorld's formulas, the beauty need and the room thoughts. Floors come only by `PlaceFloor` command: no floor-building job exists in any plan task yet (BACKLOG). Save section `roomstats` 1.
**C16** rot and storage (`docs/design/spoilage.md`): food rots by the temperature of its cell (stops below 0, full speed from 10 degrees), items with a deterioration rate wear out under open sky, meals remember their ingredients and may be poisoned by a dirty kitchen or a poor cook; `SpoilageSystem::setPoisonHandler` is the hook **H2 must wire to give the `FoodPoisoning` hediff**; E1 can call `setOutdoorFactor` for rain. Save section `spoilage` 1.
D9 (thoughts, recreation, mental break and social data) is in: `docs/design/thoughts-data.md`. Data only; C15, C17, C18, C20, E2 and E3 read it.

**C19** mental breaks are in (`docs/design/mental-breaks.md`, tests `MentalBreakTests`): a colonist under a break threshold gets a roll every 216 game seconds at RimWorld's mean waits (4, 1.5 and 0.5 days, shorter as mood sinks); the band picks the break (minor: sad wander, food binge, hide in room; major: tantrum, long wander, insulting spree; extreme: berserk, give up and leave; fire-starting needs E4). While it lasts **the job system skips the colonist** (like a fighter) and `MentalBreakSystem` walks it; it ends when its time is up and the mood is 10 above the threshold, then Catharsis (+40) lifts it. New: events `PawnMentalBreak`, `PawnMentalBreakEnded`, `PawnInsulted`, `PawnLeftColony`, `PawnAction::Punch`, snapshot `mentalBreak`, dev commands `StartMentalBreak` / `EndMentalBreak`, defs `Rules/MentalBreakBehaviour.json` (our numbers), save section `mentalBreaks`. Orders to a colonist in a break are refused. C20 can turn `PawnInsulted` into a real interaction. **Now hooked up:** berserk fights pawns with F8 melee (`MeleeSystem::attack`, real swings, dodges, blocks) and fire-starting lights fires with E4 (`Fire::ignite`); `Sim` wires both with `setMelee` / `setFire`. The colony scenario prints a `mentalBreaks` count (seed 42 has one minor binge on day 2).

**N1** animals on the map (`docs/design/animal-life.md`, tests `AnimalTests`, `simrun --animals`): `SimSettings::wildAnimals`
(percent of the biome's density; 0 is the default, so nothing else changes) puts wild herds on the map when it is made; animals are pawns
with `Animal` (no `Worker`, side 100), wander in herds behind the lowest-id leader, graze plants, sleep by day or night, walk in from and off
the edges to keep the biome's density, and rot away 15 days after dying. About 300 animals on a 1 km map cost 0.36 ms a step, 80% of it in
`MovementSystem` (for S9). Save section `animals`. Fighters never take an animal for an enemy on their own. Unreal's own start turns `wildAnimals` on at 100% (U15; `-SimWildAnimals=<percent>`, 0 for none, off on flat maps); **code that counts pawns of another faction as raiders
must skip `Animal`**.

**X1** genes and lineages (`docs/design/genes.md`, tests `GenesTests`): 55 genes as defs (`data/defs/Genes`) with stat offsets and factors, skill aptitudes and looks; Emberkin, Frostkin, Warbred, Ashborn and Delver as gene sets (wiki totals for metabolism and complexity; most single-gene numbers are recalled and marked `unverified`). `PawnGenes` on every humanlike pawn is made from its lineage (not saved; rebuilt on creation, `SetLineage` and load). Read today: walking speed, comfortable temperature range, hunger rate, mood, damage taken, wound healing, mining and plant speed, skill levels; every other stat is summed and available through `geneStat`. Looks take skin, hair and horns from genes (the lineage's own `visual` block is gone). Scenario `lineageWeights` rolls colonists' lineages (never the protagonist's); `CrashlandedMixed` does, `Crashlanded` is unchanged. **A new rule that a gene should change reads `geneStat(*sim.genesOf(pawn), "stat", base)`**; Unreal's horn lookup changed in `PawnSubsystem.cpp` (uncompiled until the PC builds).

**N3** taming, training and pens (`docs/design/husbandry.md`, tests `HusbandryTests`): a `MarkAnimal` Tame mark makes a Handling colonist fetch hay (or whatever the animal eats), walk to it and roll
`(0.5 + 0.05 x Animals) x (1 - wildness)`; a failed try keeps the mark. Tame animals join side 1, eat hay, kibble, meat and plants (walking round walls by path tickets), are hand-fed under 25% food and starve after 5 days.
Training (Obedience, Release, Rescue, Haul: 10/5/20/30 steps, one try per 6 h, fades over 6 days) is by `SetTraining`; **Haul makes the animal a Hauling-only worker**. Animal zones and pens (`isPen`: no walkable way out except doors), `AssignAnimalZone`, `Release`, slaughter (the corpse is carried and butchered since N2).
Save section `husbandry` 1, five new commands (`MarkAnimal`, `SetTraining`, `CreateAnimalZone`, `RemoveAnimalZoneCells`, `AssignAnimalZone`). **Obedience, Release and Rescue only count steps; their effects wait for later tasks.** Animals walk through doors (only the pen test treats them as barriers). Not done: names for tamed animals, manhunters on a failed try (N5), a taming line in the colony scenario (C25 can add it).

**N2** hunting and butchering (`docs/design/hunting.md`, tests `HuntingTests`): `MarkAnimal` with mark `Hunt` (wild animals; snapshot `markHunt`), the `HuntDesignated` scanner (Hunting work type; the hunter needs a gun in its hands) and the `Hunt` job (walks at the animal and shoots from 80% of the gun's range with line of sight, up to 15 minutes), the `HaulCorpses` scanner (Hauling; job `HaulCorpse`: the rescue steps plus `DropCorpse` into a stockpile cell with nothing on it) and the `Butcher` job from a butcher table's `ButcherCorpse` bill (`Recipe::butcher`; 648 s of work; yield = the animal def's `meatAmount`/`leatherAmount` x body size against an adult's x (75% + 2.5% per Cooking level) x the Manipulation factor, at most 150%; "until you have" counts all raw meat). A corpse is still the dead animal pawn: `Husbandry::isCorpse`, `wantsHauling`, `butcherYield`. New events `AnimalHunted`, `AnimalButchered`; `PawnAction` `Butcher`, `DropCorpse`. Save section `husbandry` 2 (`markHunt`, `collect`, `hunted`); the hash adds them only when set. `JobSystem::setCombat` wires the hunters' shots. Not done: butcher spot and tool cabinets, human corpses, the -6 mood for butchering people, rotting corpses, skipping dangerous animals (BACKLOG).

**N4** breeding and products (`docs/design/breeding.md`, tests `BreedingTests`, ctest `simrun_farm`): tame, grown animals mate (a male rolls about every 12 hours, picks the nearest willing female of his kind and zone within 40 m, walks to her if she is further than 12 m, and 50% of matings leave a gestating female pregnant); litters are born tame into the mother's zone after the def's `gestationDays`; hens lay an egg every 1.5 days (unfertilized ones stack, a mated hen's next egg is fertilized and hatches into a tame chick after 3.8 days); cows and muffalo fill with milk, muffalo and alpacas with wool, and the Handling tasks **Milk** and **Shear** send a colonist (new job `GatherAnimal`). Everything runs from one pass a minute over the tame animals (`Breeding::step`), so it costs about 0.005 ms a step for 500 chickens (`simrun --farm 500`). Sex is fixed per animal from the seed and its id (nothing saved); save section `breeding` 1; events `AnimalMated`, `AnimalBorn`, `EggLaid`, `EggHatched`, `AnimalGathered`; snapshot `sex`, `pregnant`, `milkFullness`, `woolFullness`. Young animals aren't adults until their last life stage: no mating, products or hauling before. **Also fixed:** a save made while a colonist was taming or feeding an animal used to be refused on load (the job check stopped at `StripPawn`). **Worth knowing for S9:** 500 animals cost about 0.8 ms a step, mostly movement (N1 put 80% of it in `MovementSystem::movePawns`), not breeding. **N4 leftovers done:** young animals have a share of their adult hit points (`healthScaleFactor`), fertilized eggs only progress between 0 and 50 degrees, and `SetBreeding` switches breeding off per animal or per zone (save sections `breeding` and `husbandry` now version 2).

**N5** animal fights and predators (`docs/design/animal-fights.md`, tests `AnimalFightTests`, `simrun --animals` prints the counters): animals have hitboxes now (shots hit them) and reach with teeth and claws. `Animal::temper` (Calm, Hunting, Revenge, Manhunter); anything but Calm is an enemy to the fighter AI and the colony alarm. A hurt wild animal turns manhunter by chance (0.5 tusker, 0.2 predator, 0.02 other), else predators and tuskers take revenge for a while and the rest run; shots, blows and blasts frighten calm animals within 22 m. Hungry wild predators hunt prey up to 1.5 x their size and lone colonists, the prey freezes when caught, the kill is eaten (corpse gone). **`AnimalSystem::enrage` is the hook T3 (manhunter pack) and a failed taming use.** Save section `animals` 2. Not done: packs, pathing round walls for chasers, manhunters from failed taming.
**E4** fire and firefighting (`docs/design/fire.md`, tests `FireTests`, ctest `simrun_fire`): a sparse fire layer (`sim.fire()`), one pass a minute over only the cells that burn. A fire starts from an `Ignite` command, a Burn-damage explosion (molotovs for F9/F11 are now one projectile def away), a burning pawn or a room above 235 degrees, grows on the cell's flammability (building times stuff, items, plant, floor; grass 1.3, wood 1.0, stone and steel 0), burns those things down (a plant, building or item at 0 is destroyed and leaves ash), pushes heat into its room (`TemperatureSystem::addHeat`), and spreads up to two cells away (knight's move, embers need a big fire). Rain and 10% snow put it out outdoors, not under a roof. Pawns in a fire catch fire (a `Burning` component, 2 damage per RimWorld second, drops their job, fire-resistant skin never catches); beating out the fire under a burning pawn puts them out. The **home area** (`SetHomeArea` command, grows by itself round buildings and colonists until painted) is where colonists with the Firefighter work type go: job `ExtinguishFire`, nothing reserved so several fight one fire; a burning colonist is rescued anywhere. Burnt ground (fades in 6 days) and ash are left behind. Save section `fire` 1; events `FireStarted`, `FireOut`, `PawnCaughtFire`, `PawnFireOut`, `PawnAction::Extinguish`; snapshot `fires`, `burnt`, `homeArea`, `onFire`. `simrun --fire` lights a grass fire near the colonists (nothing burns more than two cells in the Crashlanded start, the colonists beat it out in minutes). **Also:** wood logs now have flammability 1.0 (they had none), and wood floor and carpet 1.0 (unverified). Numbers in `FireRules` are partly recalled and partly ours; tune `spreadPerTick`, `plantDamageFactor` and `beatPerTick` after a playtest. Not done (BACKLOG): firefoam, panic running and water for burning pawns, per-colonist allowed areas, fuel buildings catching fire, a home-area tool.

**U15** animals on screen (`docs/design/animal-life.md`, smoke test `animals`): `USimAnimalSubsystem` draws every pawn with a snapshot `lifeStage` of 0 to 2 as an `ASimAnimalActor` on its A4 skeletal mesh (model and scale from `assets/animal_art.json`, fitted to its `lengthM`), playing idle, walk, gallop, eating and death clips picked from the snapshot; `USimPawnSubsystem` skips animals. Animation by distance: every frame within 40 m, 8 Hz within 120 m, a frozen pose within 400 m, hidden beyond (`Animals.NearDistance`, `MidDistance`, `HideDistance`). Not done: far herds as instanced meshes with baked animation (G3 decides if the frozen skinned pose is cheap enough), a lying-down pose for sleep (it slows the idle clip), and the models' facing is unchecked by eye.

**F10** medics, firefighters and rescue under fire (`docs/design/field-care.md`, tests `FieldCareTests`, ctest `simrun_medics`): defense roles 3 **Medic** and 4 **Firefighter** (`SetDefenseRoleCommand`; refused for a colonist incapable of the work). While the alarm is on they are **on duty** (`FieldCare::dutyWorkType`): the job system skips their think list (`JobSystem::dutyStep`) and gives them only Doctor or Firefighter work on targets out of the enemies' sight (`FieldCare::safe`: no enemy (prisoners don't count) within 10 m, none within 45 m with a line of sight), else the new job **`StandBy`** (job type 37) 6 m behind home away from the threat. An enemy within 8 m in sight makes them fight like a Keep working colonist; a duty job whose target comes under fire before they get there is dropped. The alarm's fighters **drag** a downed friend lying in sight to the nearest safe cell (`FightMode::Rescue`, `FighterSystem::startRescue`, `Fighter::rescuing`/`lifted`/`rescueTo`; `LiftPawn`, then `LayPawn` "safe" or "let go") when no enemy is within 8 m of it, a fighter is within 15 m and at most two enemies see any point of the way; then the medic tends it there. `rescuerOf(reg, pawn)`; `JobSystem::needsRescue` now skips a pawn a fighter is fetching. Snapshot `ThingView::rescuing`; save section `fighters` 3; data `Rules/FieldCareRules` (all ours). `simrun --raid N --medics` gives the first two colonists the roles and prints `fieldCare` counters; the colony scenario gives the same roles (no effect without a raid). F7's raid soak now plays each seed's raid a second time with the two roles (`raidSoakMedics` line; only a raid that never came fails). Not done: medics fetching the downed themselves, drafted colonists or raiders carrying the downed, Unreal showing a carried pawn in the rescuer's arms.
**S9** sim cost (`docs/design/sim-cost.md`, `docs/decisions/0006-sim-cost-budget.md`, workflow `nightly.yml`, ctest `simrun_perf`, tests `SimCostTests`): `simrun --perf` plays 30 colonists building, sowing, hauling and mining on a 1 km map with 300 tame and about 290 wild animals, and prints ms per step for each system (`Sim::setProfile(StepProfile*)`, a lap timer round every system in `Sim::step`; not saved or hashed). Step cost 0.96 to 0.66 ms (1.45 to 0.99 ms of a 60 fps frame at 3x) with the **same state hash**: standing pawns skip the steering, steering tries candidates cheapest first and stops early, the mood target no longer builds thought labels and trait numbers are read from the defs once, def path lookups no longer allocate. Budget: average step under 2.0 ms (target 1.0), checked nightly. **Worth knowing:** fire (E2) is not in the sim yet, so the scenario has none; the hourly plant and crop pass is a 10 ms hitch once a game hour on 1 km (not fixed, noted in the design doc); a new system that runs every step should get a `SimLap` line in `Sim::step`.
**M1** upper levels (`docs/design/levels.md`, tests `LevelsTests`): the map has four levels, 3 m apart; upper levels are stored in
16 m chunks made only where something is built, so empty sky costs nothing. A cell up there is `Terrain::Air` until an **upper
floor** is laid (`PlaceUpperFloorCommand`, instant for now; `UpperFloors::lay`): it needs a wall or column within the roof support
radius (6.9 m) on the level below, never over a mountain, and is the roof of the cell under it (`Map::roof` says `Thin`, Rooms puts
no roof of its own there). Buildings and items go only on a floor. Regions, rooms and room temperature work on every level; an upper
room beside open air is outdoors (`Room::openToAir`); heat passes through a floor like a thin roof. Save section `levels`; snapshot `z`
includes the level. **Systems that only know the ground use `Map::onGround(c)` instead of `inBounds`** (plants, zones, growing zones, filth,
fire, snow, lights, cover, threat maps, floors, designations); `Map::inBounds` now takes levels 0 to 3. No stairs yet (M2), no collapse (M3), nothing drawn (U17).

**M2** stairs and ladders (`docs/design/levels.md`, tests `StairsTests`): `Stairs` (1 x 3, 60% walking speed) and `Ladder` (1 x 1,
30%) climb one level towards their facing, from the cell in front of the foot to the cell beyond the head one level up
(`Map::levelLinks`, kept by `Things`). Regions link the two ends, so ground and upper floor share a reachability group; the
pathfinder's region route and cell search climb them at their cost, and a path's cells carry their level. A pawn climbs standing
at the foot while `Mover::climbed` counts up, then stands at the head; the snapshot has `climb` (0 to 1) and moves `x`, `y`, `z`
along it. **Upper floors are built by colonists** now (`UpperFloor` def: 4 stuff, 216 s, planned per cell, worked from below or
beside). Stockpiles and doors work upstairs, and hauling, delivering, building, taking down, food and beds look across levels
(a level counts as 10 m more, `levelDistSq`); other scanners stay on their own level. Save section `movement` 2. Numbers are ours
(RimWorld has no levels). Not done: direct mode climbing and the upper-floor and stairs tools on screen (U17), floors falling (M3).

**C11** fuel (`docs/design/fuel.md`, tests `FuelTests`): a building with a `fuel` field in its def holds fuel
(`Fuel` component, new section `fuel` in the save, format stays 20). The fueled stove holds 50 wood and burns one per meal it makes
and is **stopped when empty**; a campfire and a torch lamp burn all the time (`perDay` or `burnHoursPerWood`, the generator's will too, E5); a new
building starts empty and an old save's stove loads full. A `Refuel` scanner is first in Hauling: low buildings (at or below 30%, or ordered
filled) get the nearest wood stack carried to them (`Refuel` job, 345.6 s of work). `SetRefuelCommand{building, autoRefuel, fillNow}`;
events `OutOfFuel`, `Refueled`, `PawnAction::Refuel`; snapshot `fuel`, `fuelCapacity`, `autoRefuel`, `fillOrdered`. The colony scenario now
checks wood was put in (`woodIn`). A lamp with no fuel is dark and a wood-fired generator with none makes no power (it burns
only while switched on); **new fuel buildings start empty, so tests about something else fill them with `testFueled` (`Tests/FuelTestHelper.h`)**. **A new thing that burns fuel puts a `fuel` field in its def and reads `sim.jobs().fuel()` (`lit`, `canUse`, `use`).**

**Guessed-number check (partial):** checked against the wiki: melee weapon mass and work (knife, mace, spear, gladius, longsword), gun turrets research cost (800 to 500), multi-analyzer and fabrication tech level (Industrial). Still marked `unverified`: furniture and bench costs, floors, crop product mass and values, genes, recipes, and the melee weapon tool powers; the wiki pages fetched did not give those.

**Second wiki check (individual item pages):** floors and furniture now match the wiki: wood floor 3 wood, stone tile and flagstone 4 stone, carpet 7 cloth, smooth stone work; armchair 110 stuff (fabric on the wiki; ours keeps the default stuff list), end table 30, dresser 50, plant pot 20, with the wiki's hit points, beauty and work (ticks x 1.44). Columns are not on the wiki. Stone tile beauty is now 1 (wiki), the two room-beauty tests follow. Wood floor beauty stays 1 although the wiki says 0: with 0 the colony scenario (seed 42) starves a colonist; that scenario is already fragile (seeds 1 and 9 fail on main), worth a look in a food/cooking task. Bench costs, crop product mass and value, recipes and genes: pages gave no numbers, still `unverified`.

**C12** skill learning (`docs/design/skills.md`): every job that uses a skill teaches it (mining, plants, building, taking down, every bill's recipe), with passion factors, the 4,000 XP daily soft cap, the slow loss above level 10 at midnight, and a mood lift (+8 minor, +14 major) while working at a passion. **A new job that uses a skill calls `JobSystem::learnSkill` each working second and is listed in `JobSystem::activeSkill`.** Save: `colonists` section version 2.

**Biomes (all 12 vanilla)** are in `data/defs/Biomes/Biomes.json`: temperate forest, boreal forest, arid shrubland (the savanna-like one), tundra, ice sheet, sea ice, cold bog, temperate swamp, tropical rainforest, tropical swamp, desert, extreme desert. Each has season temperatures, daily swing, rainfall, growing seasons (none on ice), a weather table (no snow in the tropics, almost no rain in deserts), wild plant mix, wild animals with commonalities and a `terrain` mix for S8's map generation. New data: 14 animals (caribou, muskox, arctic fox, arctic wolf, polar bear, dromedary, gazelle, ostrich, rhinoceros, elephant, lion, monkey, capybara, iguana, with meat), 9 plants (pine, willow, palm, cecropia, teak, bamboo, saguaro, agave, moss) and ice terrain. Numbers are recalled wiki values (listed as `unverified`). **`Sim` is still fixed to the temperate forest; S8 adds the choice and reads each biome's `terrain`.** Test `BiomeTests`.

## Next

Wave 1:
- ~~**D1** def database~~ done: `docs/design/defs.md`.
- ~~**D2** RimWorld importer~~ done: `docs/design/rimworld-import.md`. It has only run on test
  fixtures; nothing is imported yet.
- ~~**U1** smoke test harness~~ done: `tools/smoke.ps1`, `docs/design/smoke-tests.md`.

Wave 2:
- ~~**S1** things and the world layout~~ done: `docs/design/things.md`. `ColonySim.Build.cs` now
  exposes `ThirdParty/` (EnTT) as a public system include path; the next PC Unreal task is the
  first to compile it in Unreal.
- ~~**D3**~~ replaced: hand-written starting data instead of importing RimWorld's files
  (`docs/design/starting-data.md`). The importer stays in `tools/` unused.

Wave 3, both cloud:
- ~~**S2** regions and reachability~~ done: `docs/design/regions.md`. A door is a Things def with
  `thingClass` `Building_Door`. `simrun --regions FILE` draws the regions.
- ~~**S5** commands, events, snapshot and replays~~ done: `docs/design/bridge.md`. Only two dev
  commands so far (spawn and destroy a thing); each later system adds its own. New sim state
  must go into `Sim::stateHash()`.

Wave 4, now open: ~~**S3** hierarchical pathfinding~~ done (`docs/design/pathfinding.md`; CI runs
the 1 km, 100 pawn check as `simrun_paths`; the path queue is in the save, save format 2),
~~**S6** save and load~~ done
(`docs/design/saves.md`; saves keep the command log, so a loaded session still records a full replay;
the entity-registry hash order changed, so replays recorded before S6 have different hash values),
~~**F3** cover, sight and threat maps~~ done (`docs/design/cover.md`; `simrun --sight
FILE` draws what a pawn sees; sandbags and barricades were added to the importer list, and
trees and rocks get their height from `fillPercent` when C2 adds plants) and ~~**U2** bridge v2~~
done (PC Unreal; `docs/design/bridge.md`, smoke test `sim`; the first Unreal compile of EnTT and the
S5 bridge, so S1's include path is confirmed). ~~**C2** plants~~ done (`docs/design/plants.md`; save format 9), ~~**C8** colonists
from a seed~~ done (`docs/design/colonists.md`; `simrun --start Crashlanded` lists the six; save format 4) and
~~**F1** health basics~~ done (`docs/design/health.md`; save format 5) and ~~**F2** guns, projectiles
and hitboxes~~ done (`docs/design/combat.md`; save format 12; U11 can now draw tracers and hits);
their defs are in `data/defs/`. Numbers marked `unverified` in a def were recalled, not read from the
wiki; check them when a task leans on them.

Wave 5: ~~**S4** smooth movement~~ done (`docs/design/movement.md`; save format 3; the hauling
placeholder asks for a new path when a pawn gives up a walk; path *choice* still ignores slopes and
sand, the doc says why). ~~**C1** job system~~ done (`docs/design/jobs.md`; save format 6; new jobs add a
`JobType`, their steps and a `WorkGiver`, the doc says how). ~~**U5** pawns with animation by distance~~ done (PC Unreal; smoke test `pawns`;
`docs/design/pawns.md`; the sim's new `PawnAction` event, which C1's jobs should send for their
actions too). ~~**U6** overseer camera and selection~~ done (PC Unreal;
smoke test `overseer`; `docs/design/overseer.md`). ~~**U9** protagonist~~ done (PC Unreal; smoke test
`protagonist`; `docs/design/protagonist.md`; save format 7). ~~**U3** terrain and plants~~ done (PC Unreal; smoke test `world`;
`docs/design/terrain.md`); ~~**U4** buildings and items~~ done (PC Unreal; smoke test `buildings`; `docs/design/building-draw.md`); ~~**U7** orders~~ done (PC Unreal; smoke test `orders`; `docs/design/orders.md`).

Wave 6, open now that C1 is in: ~~**C4** building~~ done (`docs/design/construction.md`; save format 10; ~~**C5** doors,
roofs and rooms~~ done (`docs/design/rooms.md`; save format 13), ~~**C7** bills and cooking~~ done (`docs/design/bills.md`; save format 18; ~~**U8** colony panels~~ done (PC Unreal; smoke test `panels`; `docs/design/panels.md`)), ~~**C6** food, rest and
schedules~~ done (`docs/design/needs.md`; save format 8), ~~**F2** guns and hitboxes~~ done; ~~**C3** mining, chopping
and harvesting~~ done (`docs/design/mining.md`; save format 14). On the PC, ~~**U9**~~ and ~~**A3** seeded looks~~ are done (smoke test `looks`; save format 16).
U6's work tab and a colonist panel can now read `sim.jobs()` (work types, priorities).
~~**F4** fighter AI: where to stand~~ done (`docs/design/fighters.md`; save format 15), ~~**F5** fighter
AI: aiming~~ done (`docs/design/aiming.md`; save format 17), ~~**F6** raid and defense~~ done
(`docs/design/raids.md`; save section `raids`, `fighters` 2), so ~~**F7** raid scenario tests and nightly soak~~ is done (`simrun --raid-soak N`, `.github/workflows/nightly.yml` at 03:17 UTC, `docs/design/raid-soak.md`; it found stuck fighters, 13.6% waiting in the open and some raids that drag on, now in BACKLOG); with U9 and F2 in, ~~**U11** fights on screen~~ is done (PC; smoke test `fights`; `docs/design/fights.md`; it
binds R to reload; reload and sidestep animations are not drawn yet). ~~**C10** colony scenario test~~ done
(`docs/design/colony-scenario.md`); ~~**U10** hands-on work~~ is done (PC; smoke test `handson`; `docs/design/handson.md`); ~~**A1** placeholder art~~ is done (PC; free Poly Haven meshes on the bed, door, table, stool, stove, logs, meals, berries, trees and bushes; `docs/design/building-draw.md`, `python tools/placeholder_art.py` then the `PlaceholderArt` commandlet). ~~**A2** terrain materials~~ is done (PC; free CC0 Poly Haven textures instead of Megascans, so nobody had to download anything: grass, sand, gravel and rock blended by terrain type and slope, placed by world position; `docs/design/terrain.md`, `python tools/terrain_textures.py` then the `TerrainMaterials` commandlet; swapping in Megascans later is a change in `assets/terrain_textures.json`). ~~**A6** placeholder art 2~~ is done (PC; 30 more free Poly Haven meshes on crops, work tables, power, climate, lamps and furniture, same list and commandlet as A1; walls, floors, solar panel, wind turbine and a few small things stay shapes). ~~**A5** clothes art~~ is done (PC; worn meshes for all 12 apparel defs by layer, made from the morphed hoodie and trousers plus a free CC0 Poly Haven hat, no downloads by sneed; `docs/design/looks.md`, `python tools/clothes_art.py` then the `ClothesArt` commandlet; not yet seen in game, U16 draws them). **G1** is what is left on the PC.

## Waiting on sneed

- Look pass: add Epic's free **Electric Dreams Environment** on Fab and create it in `C:\Dev\Samples` (steps in
  `docs/plans/art-stage.md`, "What sneed does for the look pass"), needed before L2.
- Nothing else now. (Megascans for A2 are no longer needed: the free textures are in; Megascans can replace them
  later through `assets/terrain_textures.json`.)

**Biome and animal numbers checked on the wiki** (after PR #160): all 12 biomes now have the wiki's plant and animal density, disease days, weather commonalities, and animal and plant commonalities (plants we have no def for are folded into a similar tree or left out, listed in each biome's `ours`). 12 of the 14 new animals have the wiki's speed, value, size, health, life span, meat, leather, wildness, food, gestation and litter. Still `unverified`: biome `climate` and `terrain` (the wiki only gives a minimum or maximum temperature), animal `tools`, and the lion and monkey (their wiki pages could not be fetched).
- Update window shows `Step N of M (x%), names, elapsed` every 15 s plus compile `[n/m]` percent; creator-bodies and garments-fit build their morph variants in parallel Blender runs (workers = cores/4, RAM-bound, RIM3D_BLENDER_WORKERS overrides). Same outputs.
