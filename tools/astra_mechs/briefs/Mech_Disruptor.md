# This machine: Mech_Disruptor (remnant disruptor; game def Mech_Disruptor (NEW))

- Size: about 2.9 m tall at the sensor mast, 4.0 m long, 3.0 m wide, a massive four-legged (quadruped) heavy. Mass 4200 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 120k-170k. Texture size 4096.

## Look
A massive, bulky four-legged electronic-warfare heavy (ref.png, scene2.jpg centre): a huge armoured box-like
torso hunched between four thick column legs (front legs like a gorilla's arms with heavy elbow and wrist joints,
rear legs digitigrade), big blocky feet, layered dark armour with worn edges and red indicator lights; on top a sensor
turret with twin round red optics; on its back an electronic-warfare array: a folding antenna/emitter mast and a dish
that unfold to attack, cooling fins, and two arc emitter prongs at the front shoulders (short-range lightning arcs).

## Movement character
Heavy and deliberate like a bull gorilla; the EW array unfolds with a clear mechanical sequence; it plants its
feet and shudders when it pulses.

## Attacks, specials and extra clips
(New machine: no old contract; use these names.) `Idle`, `Walk` (1.0 m/s), `Run` (2.4 m/s), `Death`, `Hit`,
`Attack` (front-leg smash, 1.6 s), `AttackL` (left front-leg smash, 1.6 s), `Charge` (short bull charge and shoulder
barge, 1.8 s), `Array_Deploy` (1.6 s: mast rises, dish unfolds), `Array_Retract` (1.2 s), `EMP_Pulse` (2.0 s: braces,
charge-up glow on the array, a huge pulse at the strike frame that disables electronics in an area: turrets, mechs,
shields, guns' optics, bionics; socket `Fx_EMP`), `Hack_Beam` (loop 2 s: dish locks on a target (turret, mech, drone,
vehicle) and streams a flickering data beam from socket `Fx_HackBeam`; the game takes the target over or shuts it down),
`Arc_Zap` (1.2 s: shoulder prongs fire short lightning arcs at a close target, sockets `Fx_Arc_L/R`), `Stomp_Downed`
(front leg lifts and smashes a downed pawn 1.6 m in front, 2.0 s), `Shield_Raise`/`Shield_Hold` are NOT needed. Aim:
`Sensor_Yaw` +-140 and `Dish_Yaw` +-180 / `Dish_Pitch` -10..+70. Shed: dish, mast, prongs, plates (stage list).

## Special
Electronic warfare: EMP pulse, hack beam, arc zap. Its presence makes nearby screens, lights and radios
flicker (the game does that).

## Machine-specific sound cues (on top of the common list)
`Step` (4 massive), `Smash` (3), `Barge` (2), `ArrayDeploy` (2 servo unfold), `ArrayRetract` (2), `EMPCharge` (2
rising electric whine with crackle), `EMPPulse` (3 huge electric thump and zap sweep), `HackLoop` (1 loop data-stream
warble and buzz), `HackLock` (2 lock-on tone), `ArcZap` (4 lightning crack), `Interference` (1 loop radio static and
stutter, played on nearby electronics), `Stomp` (2).

## Game contract (new machine, no old model)
- Bones the game uses: `Root`, `Sensor_Yaw`, `Dish_Yaw`, `Dish_Pitch`, `Muzzle` (= dish emitter tip, Y out), `Head`
  (sensor turret, sever for head), `FootFL/FR/BL/BR` legs: `UpperLegFL..`, `LowerLegFL..` (sever: the game takes legs),
  `Fx_*` sockets above, `Shed_*` parts.
- Clip roles: Idle=`Idle`, Walk=`Walk`, Gallop=`Run`, Death=`Death`, Attack=`Attack`, AttackL=`AttackL`, Hit=`Hit`,
  Charge=`Charge`, Shoot=`EMP_Pulse`. Walk 100 cm/s, run 240 cm/s. Forward axis: -Y in Blender (as the other machines).
- Strike fractions: put each in manifest.json (Attack/AttackL about 0.55, Charge 0.7, EMP_Pulse about 0.6).