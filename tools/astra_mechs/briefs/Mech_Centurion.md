# This machine: Mech_Centurion (remnant bastion; game def Mech_Centurion)

- Size: about 2.6 m to the hull top (3.2 m to the stacks), 3.4 m across the legs. Mass 3200 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 120k-170k. Texture size 4096.

## Look
A heavy four-legged spider-tank (ref.png, scene3.jpg right): an angular armoured hull standing high on four
long thick armoured legs with big knees above the hull, wide multi-toed gripping feet; front: cluster of red sensor
eyes in armoured sockets and a twin-barrelled charge blaster turret under the hull front (cooling rings, heavy
shrouds); on top: two tall emitter stacks (they project the shield dome), sensor masts, a curved conduit loop and whip
antennas. Pistons and hydraulics at every leg joint. Dark gunmetal with blue-grey worn edges, wet.

## Movement character
Very slow, ponderous, every footfall placed and loaded; the hull stays level while the legs work; the turret
keeps tracking smoothly while walking.

## Attacks, specials and extra clips
Keep the contract clips (Attack, Shoot, Hit). Add `Shoot_Burst` (twin blaster alternating 4 shots, 1.4 s,
shots listed per Muzzle_L/R), `Shield_Raise` (1.6 s: stacks extend and glow, the dome forms; socket `Fx_ShieldCenter`
at the dome centre and `Fx_Stack_L/R` emitter tips), `Shield_Hold` (loop), `Shield_Break` (overload: stacks spark and
jerk, smoke, 1.5 s), `Stomp_Downed` (a front leg lifts high and stamps a downed pawn 1.6 m in front, 2.0 s), `Leg_Swipe`
(front leg sweeps attackers away, 1.6 s). Aim: `Turret_Yaw` +-120, `Gun_Pitch` -10..+30.

## Special
Shield dome (sneed: shields block projectiles and soak them until they fail): a 7 m radius dome around it,
shown by the game; the stacks are its emitters and are shed parts (destroying them drops the shield).

## Machine-specific sound cues (on top of the common list)
`Step` (4 huge planted footfalls with hydraulic load), `BlasterShot` (4 heavy charge bolts), `BlasterCharge`
(2), `ShieldRaise` (2 deep rising energy hum), `ShieldLoop` (1 loop), `ShieldHit` (4 energy absorb thud), `ShieldBreak`
(2 overload crack and collapse), `Stomp` (2), `LegSwipe` (2).

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Centurion.

## Bone names the game uses (keep them all)
- `TurretYaw`: yaw
- `Cannon`: pitch
- `Muzzle`: muzzle
- `ShinFL`: sever: shot off when the sim takes the leftLeg
- `ShinFR`: sever: shot off when the sim takes the rightLeg
- `FootFL`: sever: shot off when the sim takes the leftLowerLeg
- `FootFR`: sever: shot off when the sim takes the rightLowerLeg
- `Head`: sever: shot off when the sim takes the head
- `StackL`: shed: knocked off below 80% health
- `StackR`: shed: knocked off below 55% health
- `FootFL`: shed: knocked off below 35% health
- `FootBR`: shed: knocked off below 18% health

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.55 of the clip
- `Hit` (game role Hit)
- `Shoot` (game role Shoot)

## Numbers
- Walk ground speed 90 cm/s (Walk clip), run 160 cm/s (Run clip).
- Yaw bone `TurretYaw`: up to +-120 degrees at 60 deg/s.
- Pitch bone `Cannon`: -10 to 25 degrees.

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Centurion",
 "file": "assets/raw/codex/Mech_Centurion/Mech_Centurion.glb",
 "credit": "Neon (our own model, Gemini 4 Neon; tools/neon_assets/Mech_Centurion.md, from sneed's concept art)",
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
  "Attack": 0.55
 },
 "yaw": -90,
 "walkCm": 90,
 "gallopCm": 160,
 "rig": {
  "yaw": "TurretYaw",
  "pitch": "Cannon",
  "muzzle": "Muzzle",
  "yawLimit": 120,
  "yawRate": 60,
  "pitchMin": -10,
  "pitchMax": 25,
  "pitchRate": 40,
  "shed": [
   {
    "below": 0.8,
    "bones": [
     "StackL"
    ]
   },
   {
    "below": 0.55,
    "bones": [
     "StackR"
    ]
   },
   {
    "below": 0.35,
    "bones": [
     "FootFL"
    ]
   },
   {
    "below": 0.18,
    "bones": [
     "FootBR"
    ]
   }
  ],
  "sever": {
   "leftLeg": [
    "ShinFL"
   ],
   "rightLeg": [
    "ShinFR"
   ],
   "leftLowerLeg": [
    "FootFL"
   ],
   "rightLowerLeg": [
    "FootFR"
   ],
   "head": [
    "Head"
   ]
  }
 }
}
```

The old model's clips listed here keep their names, lengths and strike fractions; their content is redone to the new standard. Bones the old model had that the contract does not list may change.
