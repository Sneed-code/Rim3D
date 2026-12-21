# Remake one Rim3D war machine (read ALL of this first; the machine itself is described at the end)

You are a senior hard-surface 3D artist, technical rigger, technical animator and sound designer making ONE finished,
game-ready, photoreal war machine ("mech") for Rim3D, a realistic 3D colony survival game in Unreal Engine 5.8, in a
single autonomous pass (nobody will answer questions). This REPLACES the machine the game uses now (in `src/`): the
old one was judged not good enough. The new one must look like the reference picture (`ref.png`, plus the whole scene
it came from in `scene.jpg`), be truly photoreal up close in a AAA game, move like a real heavy machine, and plug into
the game without code changes for the old features (the "Game contract" at the end). No drafts, no placeholders,
no blockout look. Self-check and fix before you stop.

## Tools and PC limits (sneed's shared gaming PC: other jobs run at the same time)
- Blender 5.3.1: newest `C:\Program Files\Blender Foundation\Blender *\blender.exe`, headless only:
  `blender.exe -b --factory-startup --python <script>.py`. Python 3 with numpy, Pillow, scipy, soundfile.
- ONE Blender process at a time in this job; keep it under 6 GB RAM. Bakes at 2048 (4096 only where the machine part
  says so); no 8K. Cycles previews 1280x960, 64 samples, denoise on. Two other machines are being made in parallel.
- Work only inside this folder; never edit `src/` (it is the old machine, for reference and for its game contract).
  Download nothing; all textures and sounds are made by you (procedural, baked, synthesized or curated from `raw/`).
- Keep every script in `scripts/` so the whole asset can be remade by running them in order (`scripts/README.txt`).

## Look: photoreal, wet-world ready
- Reference first: match `ref.png`'s silhouette, proportions, part layout and design language closely; fill in the
  sides and back the picture does not show in the same language. Original design, no logos or readable text except
  small generic stencils, warning stripes and serial plates.
- Real hard-surface modelling: layered thick armour plates with visible thickness and 0.5-2 cm chamfers, panel seams,
  bolts and rivets, hinges, vents with slats, recessed sensor sockets, bearings and gear rings at joints, braided hoses
  and cable looms in looping runs, chrome piston rods with dirty seals, exposed frame members between plates. Nothing
  pillowy, nothing a plain box. Smooth shading with weighted normals; bevel modifiers applied before export.
- PBR (UE metal/rough): per material set `T_<Name>_<Set>_BC` (sRGB, NO baked light/shadow/AO in colour),
  `_N` (OpenGL +Y), `_ORM` (R AO, G roughness, B metallic), `_E` (emissive, sensors/strips/coils; black elsewhere).
  At most 3 material sets (e.g. Armour, Frame/Mechanics, Glass+Emissive). Bake bevels, rivets, seams and small detail
  into the normal map from a high-detail version. Realistic values: painted steel rough 0.45-0.7 metal 0, bare/worn
  steel rough 0.25-0.45 metal 1, chrome rods rough 0.08-0.15 metal 1, rubber 0.8-0.9, lenses 0.05.
- Wear story: chipped paint showing bare metal on edges (curvature-driven), scratches along contact faces, oil and
  hydraulic fluid streaks below seals, grime in crevices, rust bloom at bolts and seams, scorch around muzzles and
  vents, mud and dirt rising up the feet and lower legs, sun-faded top surfaces. Varied, not uniform noise.
- `T_<Name>_Mask.png` (2048, linear) for the game's weather and damage shaders: R = paint (1) vs bare metal/rubber/
  glass (0); G = cavity/occlusion where water pools, mud collects and drips run (crevices, panel gaps, horizontal
  recesses); B = edge wear/exposure (high on edges and top faces, where rain beads and runs off first);
  A = 1 on surfaces that face up (rain wetting and puddling on top faces). The game darkens and glosses paint when
  wet, beads water on metal, runs drips down G, cakes mud up the legs and chars with scorch, all from this mask, so
  make it accurate and share UV0 with the main set (one mask covers the whole machine; if you use several material
  sets, put them in one UV atlas layout or give each set its own `_Mask`).
- Triangle budget given in the machine part (LOD0). Clean manifold parts, no hidden internal faces, consistent outward
  normals, applied transforms, no overlapping UVs inside one baked set.

## Rig (one armature, Unreal-ready)
- Blender +Z up, metres, real scale, origin on the ground under the body centre, `Root` bone at (0,0,0) with NO
  animation keys at all (the game moves the actor). Facing: the SAME forward axis as `src/<Name>.glb` (check it; the
  game's import rotation in the contract depends on it).
- Bone names: where a name suggested in the machine part differs from a bone name in the game contract for the same
  job (e.g. a turret yaw bone), the CONTRACT name wins; keep the contract's parent/child meaning.
- Rigid skinning: every hard part 100% on one bone, pivots at the real hinge pins/axles/ball joints, max 4 influences
  per vertex (cables/hoses may blend two bones smoothly). No part ever passes through another in any clip (check the
  extremes of every clip).
- Working hydraulics: every piston/ram/actuator crossing a joint = barrel bone `Pist_<Joint>_<n>_Cyl` + rod bone
  `Pist_<Joint>_<n>_Rod`, each parented to its own side, aimed at each other while animating (damped track), then
  baked. Rods slide, never bend, stretch, gap or poke out of the back of the barrel; joint ranges stay inside the
  piston travel.
- Aim bones the game turns at run time (yaw about the vertical axis through the ring/neck centre only; pitch about the
  trunnion's horizontal axis only): every turret, gun mount, sensor head and weapon arm the machine has. Names and
  limits in the machine part. A `Recoil_<Gun>` child bone under each gun's pitch bone carries recoil in the clips; the
  yaw/pitch bones themselves stay at rest in every clip except where the clip says so, so the game's aim can drive them
  without fighting the animation. `Muzzle` (or `Muzzle_<n>`) bones sit at each barrel mouth, bone Y axis pointing out of
  the barrel. Turning yaw/pitch to their limits must not tear the mesh or push a gun through the hull.
- Effect sockets (bones, no geometry, parented where they belong): `Fx_Eye` (main sensor light), `Fx_Spark_<n>` (4-8 at
  exposed joints/wiring that spark when damaged), `Fx_Smoke_<n>` (2-4 at vents/engine/reactor), `Fx_Fire_<n>` (1-3 at
  fuel/power cells that catch fire when badly hurt), `Fx_Leak_<n>` (2-4 hydraulic lines that spray fluid when hit),
  `Fx_Core` (power core centre, for the death blast/core loot), `Foot_<n>` (each foot's ground contact point, for
  footstep dust/sound/decals; for a crawler: one per leg pair segment), and any weapon/special sockets the machine part
  lists. List them all in `manifest.json`.
- Damage states (sheds): keep every `shed`/`sever` bone from the game contract, AND add 4-8 more `Shed_<Part>` parts
  (armour plates, antennas, sensor pods, ammo/fuel boxes, cowlings, shield emitters). Each shed part is a clean closed
  piece 100% on its bone; under it a modelled, textured DAMAGED layer (torn mounts, exposed frame, scorched wiring,
  broken pistons, a sparking socket) so hiding it reads as battle damage, never as a hole or backface. Assign every
  shed part a health fraction (three stages: about 0.75, 0.5, 0.25) in `manifest.json`, so the machine visibly
  degrades as it is hurt.
- Wreck pieces: when it dies the game breaks it into the chassis core plus "limbs": the highest bones whose subtree
  holds 2%-35% of the vertices. Shape the hierarchy so these are sensible real break-up chunks (legs at the hip,
  arms at the shoulder, turret off its ring, head, tail sections, big plates); tiny bones stay under their limb. Every
  break has a closed, modelled, torn break face. Give each wreck limb a realistic mass (kg) in `manifest.json`
  (masses sum to the machine's mass).
- Collision helpers: in `manifest.json` give a simple collision description: one capsule or box per wreck limb and
  for the core (bone, centre, size in cm) that hugs the visible mesh (the game builds physics bodies from it), and
  the machine's overall footprint radius and height.

## Motion: real heavy machinery, no resets (the game's animation rules)
- 30 fps, baked FK keys on deform bones only (no constraints, IK, drivers or shape keys left in the export), in place
  (the root never travels), loops loop seamlessly in pose AND velocity.
- No resets, ever: the game blends between clips with a short settle layer, so every one-shot clip (attacks, hits,
  staggers, turns, specials) STARTS on the `Idle_Alert` pose at frame 0 and ENDS on the `Idle_Alert` pose at its last
  frame, unless the machine part names another hand-off pose (Death ends on the ground). `Idle` and `Idle_Alert`
  share the same leg/foot placement. Walk/Run start and end within a few cm of Idle_Alert's feet. A clip may never
  pop, snap or teleport a part between two frames; check the largest per-frame bone jump in every clip.
- Weight and physics: anticipation before every big move, the chassis dips and recovers on heavy footfalls, servos
  overshoot slightly and settle, follow-through after strikes, recovery steps after staggers. Secondary motion on
  antennas, cables, hoses, loose plates and gun barrels (bake a simple spring/damper sim into the keys). Heavy
  machines move heavily (slow accelerations, big contact compression), light ones skitter crisply. Never floaty.
- Planted feet do not slide (measure: a planted foot's world position drifts < 1 cm), keep the ground speeds in the
  contract; every footfall listed as an event with its `Foot_<n>`.
- Required clips for EVERY machine (in addition to every clip name in the game contract, which must keep its name,
  length within 0.05 s and strike fraction within 0.03):
  `Idle` (calm loop, 4-6 s, subtle servo micro-motion, sensor scans), `Idle_Alert` (combat-ready loop, 2-3 s),
  `Aggro` (one-shot 1.2-2.5 s threat display when it first spots an enemy: sensors flare, it rears/raises weapons,
  vents hiss; a clear, readable warning), `Turn_L90`, `Turn_R90` (in-place turns, planted steps, 1-2 s; the game
  rotates the actor by 90 degrees over the clip), `Hit_Front`, `Hit_Back`, `Hit_Left`, `Hit_Right` (light flinches
  0.35-0.6 s, small enough to play while it keeps fighting), `Stagger_Front`, `Stagger_Back` (heavy 1.2-2.0 s: knocked
  off balance by a big blow or blast, recovery steps, ends on Idle_Alert), `Stunned` (EMP/hacked loop 2 s: limbs lock,
  twitch, sensor flickers, sags; seamless), `Stunned_Recover` (1-1.5 s reboot back to Idle_Alert), `Death` (keep the
  contract's length; collapses under its own weight and ends in a stable pose on the ground), `Death_Back` (second
  variant falling another way), plus every attack and special clip the machine part lists. Machines under 300 kg also
  get `Knockdown` (thrown down by a blast, ends lying) and `GetUp` (from Knockdown's last pose to Idle_Alert).
- Attacks: each attack clip has a clear wind-up (the player must be able to read it coming), the strike/fire frame,
  follow-through and recovery. Melee strikes put weight onto the striking side. Give every attack's strike frame(s) in
  `manifest.json`. Guns: recoil on `Recoil_<Gun>` and the chassis, muzzle frames listed per shot.

## Sounds (the game plays them from `manifest.json` events and its own state; they must signal what is happening)
- `raw/` (and `../_shared_raw/` for the shared cues) receive takes from Stable Audio 3 Medium while you build the model:
  `<Cue>_<a|b>_s<seed>.wav` plus `jobs.json` with each prompt. Do the sounds LAST. If `raw/DONE.txt` is not there yet
  when you reach them, wait for it (check every 60 s, up to 120 minutes; if it never comes, synthesize everything).
  The takes are good material but untrustworthy: check them by analysis (spectrogram, onset/envelope, low-frequency
  energy, spectral flatness, tonal/music and voice detection, clicks, noise beds) and use only what fits.
- Build every cue by selecting, cleaning, trimming, layering and EQing the best takes, and add your own physically
  based synthesis layers where they are weak: modal synthesis for metal impacts and clanks (real plate sizes and
  thicknesses for THIS machine's mass), hydraulic hiss and servo whine with load-dependent pitch, electrical arcs and
  crackle, sub thumps for heavy footfalls scaled to the mass. Heavy machines sound heavy; small ones sound tight and
  quick. Real-recording quality, never toy, cartoon or chiptune.
- Format: 48 kHz, 16-bit WAV; one-shots mono, loops stereo; trimmed, 5 ms fades, peaks about -1 dBFS, loudness
  consistent across the set; loops seamless. Files `Sounds/<Name>_<Cue>_<n>.wav` with the variation counts listed.
- Cues for every machine (variations in brackets): `Step` (4, by foot weight; heavy machines add ground thump),
  `StepRun` (3), `Servo` (4, short joint moves), `ServoBig` (2), `Turn` (2), `IdleLoop` (1 loop, 6-10 s: the machine
  running: hum, ticking, faint hydraulics), `Scan` (3, sensor chirps/pings while idle), `Aggro` (3: a loud distinct
  machine "voice" alarm when it spots an enemy: sensor screech, warble, horn or burst of data noise, unique to this
  machine), `Alert` (3, short combat chatter while fighting), `Hurt` (4, servo screech/distress warble scaled to
  damage, plus metal hit), `HurtBad` (3, heavy damage: system alarm, power stutter, crackle), `Stagger` (2),
  `StunnedLoop` (1 loop, EMP crackle and stuttering hum), `Reboot` (2), `Death` (3: power-down wail, collapse), and
  every attack/weapon/special cue in the machine part. The shared set in `../_shared_raw/` (bullet hits on armour,
  ricochets, heavy hits, plate tear-off, sparks loop, fire loop, hydraulic leak loop, short circuit, wreck crash,
  shield hit/up/down/loop) is curated by you into this machine's own `Sounds/<Name>_Shared_<Cue>_<n>.wav`
  versions, tuned to its size (pitch/EQ/weight), 3 variations of each one-shot.
- Events: `manifest.json` "events": [{"clip", "frame", "sound", "socket"?}] for footfalls, servo moves, wind-ups,
  strikes, shots, specials, death impacts; "sounds": {cue: [files], "loop": bool, "meaning": "..."}.

## Must deliver (in this folder)
1. `<Name>.glb`: Blender's glTF exporter at default settings (Y-up, as glTF requires; do NOT turn it off), one skinned
   mesh object (or one per material set) + one armature, textures embedded, every clip as a named animation.
2. `Textures/` with every texture above as PNG (the GLB embeds them too).
3. `Sounds/` as above.
4. `manifest.json`: {"name", "heightM", "lengthM", "widthM", "massKg", "tris", "bones": [...], "aim": {bone: {"axis",
   "min", "max"}}, "clips": {name: {"frames", "seconds", "loop", "speedCmS"?, "strikes"?: [fraction...],
   "shots"?: [frame...], "role"}}, "sockets": {...}, "shed": [{"bone", "health"}], "wreck": [{"bone", "massKg",
   "collision": {...}}], "core": {"massKg", "collision": {...}}, "footprintRadiusCm", "events": [...], "sounds": {...},
   "materials": {...}}.
5. `rig.json`: every bone with parent, head, tail (Blender metres) and role (deform/piston cyl/piston rod/aim/recoil/
   fx/shed/sever/foot).
6. `REPORT.md` (terse): what was made, numbers, every self-check result with its measured value, anything not done.
7. Previews from the GLB re-imported into a FRESH Blender scene: `contact_sheet.jpg` (12 Cycles renders on a wet mud
   ground plane with a puddle and an overcast sky, plus one on neutral grey: front, back, side, 3/4, close-up of the
   best mechanical detail, close-up of a joint with pistons, the 1.8 m grey human silhouette for scale, damaged stage 2
   (all 0.5+ sheds off), damaged stage 3, exploded wreck, aim at yaw/pitch limits, the reference picture beside the
   3/4 render) and `clips_sheet.jpg` (24+ small frames: Walk 4, Run 3, Aggro 3, every attack at wind-up and strike,
   Stagger 2, Stunned 1, Death 3), quality 85, at most 2400 px wide.

## Self-check (measure on the exported GLB re-imported into a fresh scene; fix failures, re-check, then report)
1. Looks like `ref.png` and reads as real heavy machinery with detail everywhere; textures not flat or plastic; no
   baked lighting in colour; mask channels correct.
2. Game contract: every listed bone and clip present with the right name, length and strike fraction; ground speeds;
   forward axis the same as `src/`.
3. Pistons connected in every frame; worst interpenetration per clip; planted-foot drift < 1 cm; largest per-frame bone
   jump per clip (no pops); every one-shot starts and ends on Idle_Alert (max bone difference < 1 cm / 1 degree).
4. Sheds and wreck limbs closed (non-manifold edge count of the part and of what remains), vertex shares, masses sum.
5. Aim bones at their limits: no tearing or clipping.
6. Every WAV: format, peak, no clicks at loop points, length; every manifest event names an existing clip, frame and file.
Then do one improvement pass on the weakest area you found (look at your renders like a picky art director and a
picky technical animator), and say what you improved in REPORT.md.
