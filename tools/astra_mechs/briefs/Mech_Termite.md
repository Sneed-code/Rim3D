# This machine: Mech_Termite (remnant borer; game def Mech_Termite)

- Size: about 1.4 m tall, 2.4 m long, 1.4 m wide, low and heavy. Mass 650 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 60k-100k. Texture size 2048.

## Look
A squat, heavily armoured segmented siege crawler (ref.png, scene2.jpg right): a domed carapace of overlapping
thick armour bands (4-5 segments, round sensor ports/hatches on the sides), a short stubby heavy cannon (thump cannon)
mounted at the front of the head with a thick muzzle, a low armoured head with sensor lenses, short powerful legs or
wheel-like leg clusters under the segments, mud-caked. Keep the game's turret/gun bones from the contract but the look
follows ref.png.

## Movement character
Slow, plodding, unstoppable; the cannon rocks the whole body back when it fires.

## Attacks, specials and extra clips
Keep the contract clips (Attack = head ram, Shoot = thump cannon lob, Hit). Add `Deploy` (braces, 1.0 s),
`Shoot_Heavy` (big lob with heavy recoil and dust, 1.6 s), `Bore` (grinder teeth chewing into a wall in front, loop
2 s), `Ram_Charge` (short charge and head ram, 1.6 s), `Crush_Downed` (rolls its front over a downed pawn, 1.8 s). Aim:
cannon yaw +-45, pitch 0..+55 (it lobs).

## Special
Wall breaker: Bore and the thump cannon smash walls.

## Machine-specific sound cues (on top of the common list)
`ThumpShot` (4 deep concussive mortar thump), `ShellWhistle` (2 incoming whistle), `Bore` (1 loop grinding
drill into stone), `Ram` (2), `Crush` (2), `Deploy` (2).

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Termite.

## Bone names the game uses (keep them all)
- `TurretYaw`: yaw
- `Cannon`: pitch
- `Muzzle`: muzzle
- `ShinFL`: sever: shot off when the sim takes the leftLeg
- `ShinFR`: sever: shot off when the sim takes the rightLeg
- `FootFL`: sever: shot off when the sim takes the leftLowerLeg
- `FootFR`: sever: shot off when the sim takes the rightLowerLeg
- `Head`: sever: shot off when the sim takes the head
- `RamCylFL`: shed: knocked off below 82% health
- `Drum`: shed: knocked off below 70% health
- `PlateL`: shed: knocked off below 50% health
- `PlateR`: shed: knocked off below 30% health
- `RamCylBR`: shed: knocked off below 16% health

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.50 of the clip
- `Hit` (game role Hit)
- `Shoot` (game role Shoot)

## Numbers
- Walk ground speed 80 cm/s (Walk clip), run 112 cm/s (Run clip).
- Yaw bone `TurretYaw`: up to +-160 degrees at 70 deg/s.
- Pitch bone `Cannon`: -5 to 45 degrees.

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Termite",
 "file": "assets/raw/codex/Mech_Termite/Mech_Termite.glb",
 "credit": "Neon (our own model, Gemini 4 Neon; tools/neon_assets/Mech_Termite.md)",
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
  "Attack": 0.5
 },
 "yaw": -90,
 "walkCm": 80,
 "gallopCm": 112,
 "rig": {
  "yaw": "TurretYaw",
  "pitch": "Cannon",
  "muzzle": "Muzzle",
  "yawLimit": 160,
  "yawRate": 70,
  "pitchMin": -5,
  "pitchMax": 45,
  "pitchRate": 40,
  "shed": [
   {
    "below": 0.82,
    "bones": [
     "RamCylFL"
    ]
   },
   {
    "below": 0.7,
    "bones": [
     "Drum"
    ]
   },
   {
    "below": 0.5,
    "bones": [
     "PlateL"
    ]
   },
   {
    "below": 0.3,
    "bones": [
     "PlateR"
    ]
   },
   {
    "below": 0.16,
    "bones": [
     "RamCylBR"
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
