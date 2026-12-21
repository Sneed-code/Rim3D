"""The 11 machines of the Astra remake (thread vd8uyh, sneed 2026-12-15): each machine's own brief part.
Used by make_mech_briefs.py (writes <Model>.md = this part + the game contract from assets/animal_art.json)."""

MECHS = {
"Mech_Reaper": dict(defs="Mech_Scyther", label="remnant reaper", tris="70k-110k", tex=2048, mass=240,
size="about 2.4 m tall standing (head crest top), very slim and long-limbed, 1.1 m across the shoulders",
look="""A tall, skeletal, insect-like blade biped (ref.png, scene4.jpg: the two large machines). A long narrow head
like a curved blade/crest sweeping back from a small sensor face with a single red eye; thin articulated neck; a narrow
armoured chest and exposed spine of stacked actuators; very long thin arms whose forearms end in long curved scythe
blades (about 1.1 m, single edge on the inside, polished bright edge, darker flat); long thin digitigrade legs of
exposed struts and pistons, small clawed feet. Dark graphite and gunmetal armour with bright worn steel edges, white
joint covers and bone-coloured struts as in the picture, mud on the feet.""",
moves="""Fast, deadly predator: fluid, crisp, with snapping accelerations and stillness between moves; blades held
ready, swaying slightly. Walk 1.2 m/s stalking, run 4.7 m/s (keep the contract speeds).""",
attacks="""Keep the contract clips (Attack, AttackL, AttackStab, Charge = the pounce leap that strikes as it lands).
Add: `Attack_Combo` (fast three-cut flurry, 1.6 s, strikes listed), `Attack_Heavy` (overhead double-blade chop, slow
wind-up, 1.6 s), `Execute_Downed` (stabs both blades down into a downed pawn lying on the ground 1.2 m in front, lifts
slightly, rips free; 2.2 s; strike frame listed; socket `Fx_BladeTip_L/R`), `Parry` (blades crossed to deflect a melee
blow, 0.6 s), `Dodge_L`, `Dodge_R` (quick sidestep 1.5 m, in place feet end where they started relative to root: the
game moves the actor; 0.5 s).""",
special="Pounce leap (Charge) is its signature; blade tips scrape sparks on the ground in the run.",
sounds="""`Swing` (4 fast blade whooshes), `BladeHit` (3 metal blade into armour/flesh-agnostic impact), `BladeScrape`
(2), `PounceLaunch` (2 hydraulic spring release), `PounceLand` (2), `Execute` (2 stab-and-rip), `Parry` (3 steel
clang)."""),

"Mech_Lancer": dict(defs="Mech_Lancer", label="remnant striker", tris="60k-90k", tex=2048, mass=240,
size="about 2.0 m tall, a slim humanoid soldier frame",
look="""A slim, upright humanoid combat robot (ref.png, scene1.jpg right): boxy small head with a sensor block, narrow
torso of white/ivory and grey armour over a dark exposed frame, slim jointed arms, reverse-jointed (digitigrade) legs
of struts and pistons, wading in water in the picture. It carries a long charge lance rifle in both hands with a glowing
blue charge strip along the barrel housing, boxy receiver, long barrel, muzzle shroud.""",
moves="Upright, soldierly, deliberate aim; light quick steps; rifle stays shouldered while moving in Idle_Alert.",
attacks="""Keep the contract clips (Attack = rifle butt strike, Shoot, Hit). Add `Aim` (rifle shouldered loop),
`Shoot_Charge` (0.8 s: blue strip brightens, shot, recoil), `Vent` (overheat: barrel shroud opens, steam, 1.5 s),
`Kick` (front kick, 0.9 s), `Stomp_Downed` (stamps on a downed pawn 0.8 m in front, 1.2 s). Arms aim with the torso: an
aim bone `Spine_Aim` (yaw +-60, pitch -35..+45) the game turns; the rifle is held by both hands and follows it.""",
special="The charge lance: a visible charge-up glow before each shot (sockets `Muzzle`, `Fx_Charge`).",
sounds="""`LanceCharge` (3 rising capacitor whine 0.6 s), `LanceShot` (4 sharp electric crack + boom), `LanceTail`
(2 distant echo), `Vent` (2 steam hiss), `ButtStrike` (3), `Kick` (2), `Stomp` (2)."""),

"Mech_Dragoon": dict(defs="Mech_Pikeman", label="remnant dragoon", tris="60k-90k", tex=2048, mass=260,
size="about 1.9 m to the top of the turret, 2.4 m across the legs, the gun barrel about 2.2 m long",
look="""A four-legged sniper walker (ref.png, scene1.jpg top left): a compact turret body with a boxy sensor head on
top (red lenses), a very long thin sniper barrel projecting forward with a muzzle brake, four long thin spider-like
legs with high knees, exposed pistons, white/ivory and grey armour over dark frame.""",
moves="Spidery, precise and stealthy; spreads and braces its legs before a shot; the barrel stays steady when aiming.",
attacks="""Keep the contract clips (Attack = front-leg stab, Shoot). Add `Deploy` (1.2 s: legs spread wide, body
lowers, braces: it must be deployed to fire), `Undeploy` (1.0 s), `Deployed_Idle` (loop), `Shoot_Deployed` (heavy
recoil on Recoil_Gun, body rocks back on the braced legs, 1.2 s), `Hop_Back` (jumps back 2 m to keep range, 0.9 s),
`Stomp_Downed` (front leg spears a downed pawn, 1.4 s). Aim: `Turret_Yaw` (+-160) and `Gun_Pitch` (-15..+30).""",
special="Long-range needle shot with a laser rangefinder line before firing (socket `Fx_Laser` on the sight).",
sounds="""`NeedleShot` (4 supersonic crack with long tail), `NeedleTail` (2 distant echo), `Rangefinder` (2 rising
lock-on tone), `Deploy` (2 legs bracing hydraulics), `Undeploy` (2), `LegStab` (3), `Hop` (2)."""),

"Mech_Centroid": dict(defs="Mech_Centipede", label="centroid", tris="100k-150k", tex=4096, mass=2400,
size="about 5.5 m long, 1.5 m high, 1.4 m wide, 8 armoured body segments",
look="""A huge armoured mechanical centipede (ref.png, scene1.jpg front): a heavy wedge head with two small red lenses
and a cluster of FOUR heavy gun barrels (rotary heavy blaster) below/forward of the head; 7-8 barrel-vaulted armoured
body segments of thick riveted dark gunmetal plate with bright worn edges, each with a pair of short multi-jointed legs
underneath on chain-like links; hoses and cables between the segments; wet, rain-beaded armour in the picture. (The
legs of the rifle robot also visible in the crop are NOT part of this machine.)""",
moves="""Sinuous, heavy, relentless: segments follow the head's path with a travelling wave, legs ripple in metachronal
waves (planted, no sliding), the body sways; turning makes the body bend along the curve (the game bends the segment
bones to steer: keep them).""",
attacks="""Keep the contract clips (Attack = head ram, Shoot, Hit). Add `Shoot_Spin` (gun cluster spin-up, sustained
fire loop 2 s, spin-down as separate clips `Spin_Up`, `Shoot_Loop`, `Spin_Down`: barrels spin on the `spin` bone),
`Rear_Up` (front three segments lift to fire over cover, 1.5 s, and `Rear_Down`), `Crush_Downed` (drives the head and
front legs over a downed pawn, grinding, 2 s), `Ram` (charging head-butt with a lunge, 1.4 s). Aim: head/gun mount yaw
+-70, pitch -10..+35.""",
special="Rotary heavy blaster: spin-up whine telegraphs the burst (sockets `Muzzle_1..4`).",
sounds="""`Step` heavy multi-leg patter (4) and `StepRun` (3), `SegmentClank` (3), `SpinUp` (2), `ShootLoop` (1 loop
stereo heavy rotary blaster), `SpinDown` (2), `BlasterShot` (4 single heavy shots), `Ram` (2), `Crush` (2 grinding
metal on body), `RearUp` (2)."""),

"Mech_Militor": dict(defs="Mech_Militor", label="remnant trooper", tris="35k-60k", tex=2048, mass=110,
size="about 1.25 m tall, stocky and small",
look="""A small stocky biped (ref.png, scene4.jpg centre): a big domed armour shell head-body (white/ivory worn paint
over dark metal, scuffed) with a single large red sensor eye, a short stubby gun (mini shotgun) slung under the front of
the dome, two short thick reverse-jointed legs with blocky feet.""",
moves="Busy, quick, slightly comical-but-dangerous little soldier: short quick steps, bobbing dome, scuttles to cover.",
attacks="""Keep the contract clips (Attack = dome headbutt, Shoot, Hit). Add `Shoot_Burst` (2 quick shots with pump
cycle, 1.0 s), `Reload` (1.4 s), `Dodge_L`, `Dodge_R` (quick hop 1 m, 0.5 s), `Knockdown`, `GetUp`. Aim: dome yaw +-120,
gun pitch -20..+35.""",
special="Cheap swarm unit: make its idle 'talk' (scan) clearly so groups chatter.",
sounds="""`ShotgunShot` (4 punchy mini-shotgun blasts), `Pump` (3), `Reload` (2), `Headbutt` (2), `Hop` (2). Its Aggro
and Alert chirps are higher and quicker than the big machines'."""),

"Mech_Scorcher": dict(defs="Mech_Scorcher", label="remnant scorcher", tris="45k-70k", tex=2048, mass=170,
size="about 1.1 m tall, 1.4 m long, 1.4 m across the legs",
look="""A small fast four-legged flamethrower walker (ref.png, scene2.jpg left): a flat low armoured body with a raised
small turret/sensor block on top, orange/amber small lights, a stubby flame nozzle under the front with a pilot light,
fuel tanks/cells on the back (pressurised cylinders with gauges and pipes), four thin spider legs with high knees and
pointed feet, dark worn armour.""",
moves="Skittering and twitchy, scuttles fast, crouches low before spraying.",
attacks="""Keep the contract clips (Attack = foreleg slash, Shoot, Hit). Add `Flame_Start` (0.4 s, body braces, nozzle
lowers), `Flame_Loop` (1.5 s loop, nozzle sweeps slightly), `Flame_End` (0.4 s), `Pounce` (short jump 3 m that lands on
the target, 1.0 s), `Knockdown`, `GetUp`, `Stomp_Downed` (front legs stab a downed pawn, 1.2 s). Aim: nozzle yaw +-60,
pitch -25..+20. Sockets `Fx_Nozzle`, `Fx_PilotLight`, `Fx_FuelLeak_<n>` (the tanks vent fire when it is badly hurt).""",
special="Fuel tanks: the game makes them rupture and burn when it is badly damaged (mark the tank sheds).",
sounds="""`FlameStart` (2 ignition whoomp), `FlameLoop` (1 loop roaring flamethrower jet), `FlameEnd` (2), `PilotLoop`
(1 loop small hiss), `TankHiss` (2 pressure leak), `LegSlash` (3), `Pounce` (2)."""),

"Mech_Termite": dict(defs="Mech_Termite", label="remnant borer", tris="60k-100k", tex=2048, mass=650,
size="about 1.4 m tall, 2.4 m long, 1.4 m wide, low and heavy",
look="""A squat, heavily armoured segmented siege crawler (ref.png, scene2.jpg right): a domed carapace of overlapping
thick armour bands (4-5 segments, round sensor ports/hatches on the sides), a short stubby heavy cannon (thump cannon)
mounted at the front of the head with a thick muzzle, a low armoured head with sensor lenses, short powerful legs or
wheel-like leg clusters under the segments, mud-caked. Keep the game's turret/gun bones from the contract but the look
follows ref.png.""",
moves="Slow, plodding, unstoppable; the cannon rocks the whole body back when it fires.",
attacks="""Keep the contract clips (Attack = head ram, Shoot = thump cannon lob, Hit). Add `Deploy` (braces, 1.0 s),
`Shoot_Heavy` (big lob with heavy recoil and dust, 1.6 s), `Bore` (grinder teeth chewing into a wall in front, loop
2 s), `Ram_Charge` (short charge and head ram, 1.6 s), `Crush_Downed` (rolls its front over a downed pawn, 1.8 s). Aim:
cannon yaw +-45, pitch 0..+55 (it lobs).""",
special="Wall breaker: Bore and the thump cannon smash walls.",
sounds="""`ThumpShot` (4 deep concussive mortar thump), `ShellWhistle` (2 incoming whistle), `Bore` (1 loop grinding
drill into stone), `Ram` (2), `Crush` (2), `Deploy` (2)."""),

"Mech_Juggernaut": dict(defs="Mech_Juggernaut", label="remnant juggernaut", tris="110k-160k", tex=4096, mass=2600,
size="about 3.6 m tall at the hunched shoulders, 2.8 m across the arms",
look="""A hulking gorilla-like super-heavy biped (ref.png, scene3.jpg left): a huge forward-leaning armoured torso
shell, a small sunken sensor head low in the front of it (visor with red lenses), massive layered pauldrons, very long
thick arms reaching the ground, each ending in a wrist block with three long, curved, hooked claws (the picture's big
clawed hands), short thick digitigrade legs with big blocky feet, exposed rams and cable bundles at every joint, a belly
reactor block. Dark gunmetal and graphite with worn blue-grey steel edges, rain-wet.""",
moves="""Ground-shaking, enormously heavy: knuckle-walks on the claws when moving, rears up to strike; every step
compresses the legs and shakes the pauldrons; momentum carries through turns.""",
attacks="""Keep the contract clips (Attack, AttackL, Charge = the bounding leap). Add `Slam` (both fists hammer the
ground: area shockwave, 2.0 s, strike listed, socket `Fx_SlamPoint`), `Grab_Throw` (grabs a pawn 1.5 m in front in the
right claw at the strike frame, lifts and hurls it to the right-front, 2.4 s, socket `Grab_R` = where the pawn's chest
is held), `Stomp_Downed` (THE signature: rears up and stamps a downed pawn lying 1.3 m in front with its right foot,
twice, 2.2 s, both strikes listed, socket `Fx_StompPoint`), `Claw_Sweep` (wide horizontal sweep hitting everything in
an arc, 1.8 s), `Roar` (the Aggro: rears up, chest plates flare, vents blast steam). Aim: head yaw +-50.""",
special="Shoulder vents and reactor: steam and heat shimmer after big moves (sockets `Fx_Vent_L/R`).",
sounds="""`Step` (4 huge ground-shaking thuds), `KnuckleStep` (3), `ClawSwing` (3 heavy whoosh), `ClawHit` (3), `Slam`
(2 massive ground impact with debris), `Leap` (2), `Land` (2), `Grab` (2), `Throw` (2), `Stomp` (3 crushing stamp),
`VentSteam` (2), `Roar` (2 its Aggro: a huge mechanical bellow of horns and servos)."""),

"Mech_Legionary": dict(defs="Mech_Legionary", label="remnant sentinel", tris="60k-90k", tex=2048, mass=220,
size="about 2.3 m tall, slim, the rifle about 1.9 m long",
look="""A slim tall marksman biped (ref.png, scene3.jpg centre): long thin reverse-jointed legs with three-toed clawed
feet, a compact armoured chest with small shoulder pods, slender arms, a small rounded head with orange-red eyes, and a
long heavy rifle held in both hands across the body: boxy receiver, long shrouded barrel with a muzzle brake, top rail,
short scope, side cooling fins, two glowing red-orange charge strips. On its back/left forearm a folded personal shield
emitter (a short pylon with an emitter head) that deploys a small curved energy barrier in front of it.""",
moves="Stalking, poised, sniper-like; slow deliberate aim, quick repositioning steps.",
attacks="""Keep the contract clips (Attack = barrel club, Shoot, Hit). Add `Aim` (loop), `Shoot_AP` (armour-piercing
needle shot with heavy recoil, 1.0 s), `Reload` (1.6 s), `Shield_Deploy` (1.0 s: the emitter unfolds and plants a
curved barrier 1 m in front, socket `Fx_Shield`), `Shield_Hold` (loop while sheltering behind it), `Shield_Retract`,
`Kick`, `Knockdown`, `GetUp`. Aim bone `Spine_Aim` (yaw +-60, pitch -35..+45).""",
special="Personal low shield: blocks incoming projectiles from the front while held.",
sounds="""`NeedleShot` (4 heavy AP rifle crack, distinct from the dragoon's), `Reload` (2), `BarrelClub` (2),
`ShieldDeploy` (2), `Kick` (2)."""),

"Mech_Centurion": dict(defs="Mech_Centurion", label="remnant bastion", tris="120k-170k", tex=4096, mass=3200,
size="about 2.6 m to the hull top (3.2 m to the stacks), 3.4 m across the legs",
look="""A heavy four-legged spider-tank (ref.png, scene3.jpg right): an angular armoured hull standing high on four
long thick armoured legs with big knees above the hull, wide multi-toed gripping feet; front: cluster of red sensor
eyes in armoured sockets and a twin-barrelled charge blaster turret under the hull front (cooling rings, heavy
shrouds); on top: two tall emitter stacks (they project the shield dome), sensor masts, a curved conduit loop and whip
antennas. Pistons and hydraulics at every leg joint. Dark gunmetal with blue-grey worn edges, wet.""",
moves="""Very slow, ponderous, every footfall placed and loaded; the hull stays level while the legs work; the turret
keeps tracking smoothly while walking.""",
attacks="""Keep the contract clips (Attack, Shoot, Hit). Add `Shoot_Burst` (twin blaster alternating 4 shots, 1.4 s,
shots listed per Muzzle_L/R), `Shield_Raise` (1.6 s: stacks extend and glow, the dome forms; socket `Fx_ShieldCenter`
at the dome centre and `Fx_Stack_L/R` emitter tips), `Shield_Hold` (loop), `Shield_Break` (overload: stacks spark and
jerk, smoke, 1.5 s), `Stomp_Downed` (a front leg lifts high and stamps a downed pawn 1.6 m in front, 2.0 s), `Leg_Swipe`
(front leg sweeps attackers away, 1.6 s). Aim: `Turret_Yaw` +-120, `Gun_Pitch` -10..+30.""",
special="""Shield dome (sneed: shields block projectiles and soak them until they fail): a 7 m radius dome around it,
shown by the game; the stacks are its emitters and are shed parts (destroying them drops the shield).""",
sounds="""`Step` (4 huge planted footfalls with hydraulic load), `BlasterShot` (4 heavy charge bolts), `BlasterCharge`
(2), `ShieldRaise` (2 deep rising energy hum), `ShieldLoop` (1 loop), `ShieldHit` (4 energy absorb thud), `ShieldBreak`
(2 overload crack and collapse), `Stomp` (2), `LegSwipe` (2)."""),

"Mech_Disruptor": dict(defs="Mech_Disruptor (NEW)", label="remnant disruptor", tris="120k-170k", tex=4096, mass=4200,
size="about 2.9 m tall at the sensor mast, 4.0 m long, 3.0 m wide, a massive four-legged (quadruped) heavy",
look="""A massive, bulky four-legged electronic-warfare heavy (ref.png, scene2.jpg centre): a huge armoured box-like
torso hunched between four thick column legs (front legs like a gorilla's arms with heavy elbow and wrist joints,
rear legs digitigrade), big blocky feet, layered dark armour with worn edges and red indicator lights; on top a sensor
turret with twin round red optics; on its back an electronic-warfare array: a folding antenna/emitter mast and a dish
that unfold to attack, cooling fins, and two arc emitter prongs at the front shoulders (short-range lightning arcs).""",
moves="""Heavy and deliberate like a bull gorilla; the EW array unfolds with a clear mechanical sequence; it plants its
feet and shudders when it pulses.""",
attacks="""(New machine: no old contract; use these names.) `Idle`, `Walk` (1.0 m/s), `Run` (2.4 m/s), `Death`, `Hit`,
`Attack` (front-leg smash, 1.6 s), `AttackL` (left front-leg smash, 1.6 s), `Charge` (short bull charge and shoulder
barge, 1.8 s), `Array_Deploy` (1.6 s: mast rises, dish unfolds), `Array_Retract` (1.2 s), `EMP_Pulse` (2.0 s: braces,
charge-up glow on the array, a huge pulse at the strike frame that disables electronics in an area: turrets, mechs,
shields, guns' optics, bionics; socket `Fx_EMP`), `Hack_Beam` (loop 2 s: dish locks on a target (turret, mech, drone,
vehicle) and streams a flickering data beam from socket `Fx_HackBeam`; the game takes the target over or shuts it down),
`Arc_Zap` (1.2 s: shoulder prongs fire short lightning arcs at a close target, sockets `Fx_Arc_L/R`), `Stomp_Downed`
(front leg lifts and smashes a downed pawn 1.6 m in front, 2.0 s), `Shield_Raise`/`Shield_Hold` are NOT needed. Aim:
`Sensor_Yaw` +-140 and `Dish_Yaw` +-180 / `Dish_Pitch` -10..+70. Shed: dish, mast, prongs, plates (stage list).""",
special="""Electronic warfare: EMP pulse, hack beam, arc zap. Its presence makes nearby screens, lights and radios
flicker (the game does that).""",
sounds="""`Step` (4 massive), `Smash` (3), `Barge` (2), `ArrayDeploy` (2 servo unfold), `ArrayRetract` (2), `EMPCharge` (2
rising electric whine with crackle), `EMPPulse` (3 huge electric thump and zap sweep), `HackLoop` (1 loop data-stream
warble and buzz), `HackLock` (2 lock-on tone), `ArcZap` (4 lightning crack), `Interference` (1 loop radio static and
stutter, played on nearby electronics), `Stomp` (2)."""),
}

DISRUPTOR_CONTRACT = """## Game contract (new machine, no old model)
- Bones the game uses: `Root`, `Sensor_Yaw`, `Dish_Yaw`, `Dish_Pitch`, `Muzzle` (= dish emitter tip, Y out), `Head`
  (sensor turret, sever for head), `FootFL/FR/BL/BR` legs: `UpperLegFL..`, `LowerLegFL..` (sever: the game takes legs),
  `Fx_*` sockets above, `Shed_*` parts.
- Clip roles: Idle=`Idle`, Walk=`Walk`, Gallop=`Run`, Death=`Death`, Attack=`Attack`, AttackL=`AttackL`, Hit=`Hit`,
  Charge=`Charge`, Shoot=`EMP_Pulse`. Walk 100 cm/s, run 240 cm/s. Forward axis: -Y in Blender (as the other machines).
- Strike fractions: put each in manifest.json (Attack/AttackL about 0.55, Charge 0.7, EMP_Pulse about 0.6)."""
