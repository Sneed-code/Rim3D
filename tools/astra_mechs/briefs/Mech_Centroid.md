# This machine: Mech_Centroid (centroid; game def Mech_Centipede)

- Size: about 5.5 m long, 1.5 m high, 1.4 m wide, 8 armoured body segments. Mass 2400 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 100k-150k. Texture size 4096.

## Look
A huge armoured mechanical centipede (ref.png, scene1.jpg front): a heavy wedge head with two small red lenses
and a cluster of FOUR heavy gun barrels (rotary heavy blaster) below/forward of the head; 7-8 barrel-vaulted armoured
body segments of thick riveted dark gunmetal plate with bright worn edges, each with a pair of short multi-jointed legs
underneath on chain-like links; hoses and cables between the segments; wet, rain-beaded armour in the picture. (The
legs of the rifle robot also visible in the crop are NOT part of this machine.)

## Movement character
Sinuous, heavy, relentless: segments follow the head's path with a travelling wave, legs ripple in metachronal
waves (planted, no sliding), the body sways; turning makes the body bend along the curve (the game bends the segment
bones to steer: keep them).

## Attacks, specials and extra clips
Keep the contract clips (Attack = head ram, Shoot, Hit). Add `Shoot_Spin` (gun cluster spin-up, sustained
fire loop 2 s, spin-down as separate clips `Spin_Up`, `Shoot_Loop`, `Spin_Down`: barrels spin on the `spin` bone),
`Rear_Up` (front three segments lift to fire over cover, 1.5 s, and `Rear_Down`), `Crush_Downed` (drives the head and
front legs over a downed pawn, grinding, 2 s), `Ram` (charging head-butt with a lunge, 1.4 s). Aim: head/gun mount yaw
+-70, pitch -10..+35.

## Special
Rotary heavy blaster: spin-up whine telegraphs the burst (sockets `Muzzle_1..4`).

## Machine-specific sound cues (on top of the common list)
`Step` heavy multi-leg patter (4) and `StepRun` (3), `SegmentClank` (3), `SpinUp` (2), `ShootLoop` (1 loop
stereo heavy rotary blaster), `SpinDown` (2), `BlasterShot` (4 single heavy shots), `Ram` (2), `Crush` (2 grinding
metal on body), `RearUp` (2).

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Centipede.

## Bone names the game uses (keep them all)
- `TurretYaw`: yaw
- `GunPitch`: pitch
- `Barrels`: spin
- `Muzzle`: muzzle
- `Seg01`: segment (body section the game bends to steer)
- `Seg02`: segment (body section the game bends to steer)
- `Seg03`: segment (body section the game bends to steer)
- `Seg04`: segment (body section the game bends to steer)
- `Seg05`: segment (body section the game bends to steer)
- `Seg06`: segment (body section the game bends to steer)
- `Seg07`: segment (body section the game bends to steer)
- `Seg08`: segment (body section the game bends to steer)
- `TurretYaw`: core (the part kept when the wreck breaks up)
- `Seg08_LegL`: shed: knocked off below 85% health
- `Seg05_LegR`: shed: knocked off below 72% health
- `Seg03_LegL`: shed: knocked off below 72% health
- `Seg07_LegR`: shed: knocked off below 60% health
- `Seg02_LegR`: shed: knocked off below 60% health
- `Seg06_LegL`: shed: knocked off below 45% health
- `Seg04_LegR`: shed: knocked off below 45% health
- `Seg08`: shed: knocked off below 30% health
- `Seg07_LegL`: shed: knocked off below 15% health
- `Seg05_LegL`: shed: knocked off below 15% health

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.30 of the clip
- `Hit` (game role Hit)
- `Shoot` (game role Shoot)

## Numbers
- Walk ground speed 80 cm/s (Walk clip), run 180 cm/s (Run clip).
- Yaw bone `TurretYaw`: up to +-180 degrees at 90 deg/s.
- Pitch bone `GunPitch`: -10 to 30 degrees.
- Spin bone `Barrels` spins about its own Y axis while firing.

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Centroid",
 "file": "assets/raw/codex/Mech_Centroid/Mech_Centroid.glb",
 "credit": "Codex (our own model, GPT 6.2 Sol; tools/codex_assets/Mech_Centroid.md, look from sneed's ChatGPT picture)",
 "clips": {
  "Idle": "Idle",
  "Walk": "Walk",
  "Gallop": "Run",
  "Death": "Death",
  "Attack": "Attack",
  "Hit": "Hit",
  "Shoot": "Shoot"
 },
 "strikeAt": {
  "Attack": 0.3
 },
 "yaw": -90,
 "walkCm": 80,
 "gallopCm": 180,
 "rig": {
  "segments": [
   "Seg01",
   "Seg02",
   "Seg03",
   "Seg04",
   "Seg05",
   "Seg06",
   "Seg07",
   "Seg08"
  ],
  "yaw": "TurretYaw",
  "pitch": "GunPitch",
  "spin": "Barrels",
  "muzzle": "Muzzle",
  "yawLimit": 180,
  "yawRate": 90,
  "pitchMin": -10,
  "pitchMax": 30,
  "bendYaw": 18,
  "bendPitch": 10,
  "shootClip": false,
  "core": {
   "keep": [
    "TurretYaw"
   ]
  },
  "shed": [
   {
    "below": 0.85,
    "bones": [
     "Seg08_LegL"
    ]
   },
   {
    "below": 0.72,
    "bones": [
     "Seg05_LegR",
     "Seg03_LegL"
    ]
   },
   {
    "below": 0.6,
    "bones": [
     "Seg07_LegR",
     "Seg02_LegR"
    ]
   },
   {
    "below": 0.45,
    "bones": [
     "Seg06_LegL",
     "Seg04_LegR"
    ]
   },
   {
    "below": 0.3,
    "bones": [
     "Seg08"
    ]
   },
   {
    "below": 0.15,
    "bones": [
     "Seg07_LegL",
     "Seg05_LegL"
    ]
   }
  ]
 }
}
```

The old model's clips listed here keep their names, lengths and strike fractions; their content is redone to the new standard. Bones the old model had that the contract does not list may change.
