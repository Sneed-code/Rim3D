# This machine: Mech_Scorcher (remnant scorcher; game def Mech_Scorcher)

- Size: about 1.1 m tall, 1.4 m long, 1.4 m across the legs. Mass 170 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 45k-70k. Texture size 2048.

## Look
A small fast four-legged flamethrower walker (ref.png, scene2.jpg left): a flat low armoured body with a raised
small turret/sensor block on top, orange/amber small lights, a stubby flame nozzle under the front with a pilot light,
fuel tanks/cells on the back (pressurised cylinders with gauges and pipes), four thin spider legs with high knees and
pointed feet, dark worn armour.

## Movement character
Skittering and twitchy, scuttles fast, crouches low before spraying.

## Attacks, specials and extra clips
Keep the contract clips (Attack = foreleg slash, Shoot, Hit). Add `Flame_Start` (0.4 s, body braces, nozzle
lowers), `Flame_Loop` (1.5 s loop, nozzle sweeps slightly), `Flame_End` (0.4 s), `Pounce` (short jump 3 m that lands on
the target, 1.0 s), `Knockdown`, `GetUp`, `Stomp_Downed` (front legs stab a downed pawn, 1.2 s). Aim: nozzle yaw +-60,
pitch -25..+20. Sockets `Fx_Nozzle`, `Fx_PilotLight`, `Fx_FuelLeak_<n>` (the tanks vent fire when it is badly hurt).

## Special
Fuel tanks: the game makes them rupture and burn when it is badly damaged (mark the tank sheds).

## Machine-specific sound cues (on top of the common list)
`FlameStart` (2 ignition whoomp), `FlameLoop` (1 loop roaring flamethrower jet), `FlameEnd` (2), `PilotLoop`
(1 loop small hiss), `TankHiss` (2 pressure leak), `LegSlash` (3), `Pounce` (2).

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Scorcher.

## Bone names the game uses (keep them all)
- `TurretYaw`: yaw
- `Flamer`: pitch
- `Muzzle`: muzzle
- `ShinFL`: sever: shot off when the sim takes the leftLeg
- `ShinFR`: sever: shot off when the sim takes the rightLeg
- `FootFL`: sever: shot off when the sim takes the leftLowerLeg
- `FootFR`: sever: shot off when the sim takes the rightLowerLeg
- `Head`: sever: shot off when the sim takes the head
- `TankL`: shed: knocked off below 60% health
- `TankR`: shed: knocked off below 35% health
- `FootBR`: shed: knocked off below 18% health

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.33 of the clip
- `Hit` (game role Hit)
- `Shoot` (game role Shoot)

## Numbers
- Walk ground speed 70 cm/s (Walk clip), run 120 cm/s (Run clip).
- Yaw bone `TurretYaw`: up to +-90 degrees at 150 deg/s.
- Pitch bone `Flamer`: -20 to 25 degrees.

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Scorcher",
 "file": "assets/raw/codex/Mech_Scorcher/Mech_Scorcher.glb",
 "credit": "Neon (our own model, Gemini 4 Neon; tools/neon_assets/Mech_Scorcher.md)",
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
  "Attack": 0.33
 },
 "yaw": -90,
 "walkCm": 70,
 "gallopCm": 120,
 "rig": {
  "yaw": "TurretYaw",
  "pitch": "Flamer",
  "muzzle": "Muzzle",
  "yawLimit": 90,
  "yawRate": 150,
  "pitchMin": -20,
  "pitchMax": 25,
  "pitchRate": 90,
  "shed": [
   {
    "below": 0.6,
    "bones": [
     "TankL"
    ]
   },
   {
    "below": 0.35,
    "bones": [
     "TankR"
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
