# This machine: Mech_Dragoon (remnant dragoon; game def Mech_Pikeman)

- Size: about 1.9 m to the top of the turret, 2.4 m across the legs, the gun barrel about 2.2 m long. Mass 260 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 60k-90k. Texture size 2048.

## Look
A four-legged sniper walker (ref.png, scene1.jpg top left): a compact turret body with a boxy sensor head on
top (red lenses), a very long thin sniper barrel projecting forward with a muzzle brake, four long thin spider-like
legs with high knees, exposed pistons, white/ivory and grey armour over dark frame.

## Movement character
Spidery, precise and stealthy; spreads and braces its legs before a shot; the barrel stays steady when aiming.

## Attacks, specials and extra clips
Keep the contract clips (Attack = front-leg stab, Shoot). Add `Deploy` (1.2 s: legs spread wide, body
lowers, braces: it must be deployed to fire), `Undeploy` (1.0 s), `Deployed_Idle` (loop), `Shoot_Deployed` (heavy
recoil on Recoil_Gun, body rocks back on the braced legs, 1.2 s), `Hop_Back` (jumps back 2 m to keep range, 0.9 s),
`Stomp_Downed` (front leg spears a downed pawn, 1.4 s). Aim: `Turret_Yaw` (+-160) and `Gun_Pitch` (-15..+30).

## Special
Long-range needle shot with a laser rangefinder line before firing (socket `Fx_Laser` on the sight).

## Machine-specific sound cues (on top of the common list)
`NeedleShot` (4 supersonic crack with long tail), `NeedleTail` (2 distant echo), `Rangefinder` (2 rising
lock-on tone), `Deploy` (2 legs bracing hydraulics), `Undeploy` (2), `LegStab` (3), `Hop` (2).

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Pikeman.

## Bone names the game uses (keep them all)
- `TurretYaw`: yaw
- `GunPitch`: pitch
- `Muzzle`: muzzle
- `ShinFL`: sever: shot off when the sim takes the leftLeg
- `ShinFR`: sever: shot off when the sim takes the rightLeg
- `FootFL`: sever: shot off when the sim takes the leftLowerLeg
- `FootFR`: sever: shot off when the sim takes the rightLowerLeg
- `Magazine`: shed: knocked off below 80% health
- `FootFL`: shed: knocked off below 55% health
- `ShinBR`: shed: knocked off below 35% health
- `FootBL`: shed: knocked off below 15% health

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.20 of the clip
- `Hit` (game role Hit)
- `Shoot` (game role Shoot)

## Numbers
- Walk ground speed 130 cm/s (Walk clip), run 320 cm/s (Run clip).
- Yaw bone `TurretYaw`: up to +-180 degrees at 120 deg/s.
- Pitch bone `GunPitch`: -10 to 30 degrees.

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Dragoon",
 "file": "assets/raw/codex/Mech_Dragoon/Mech_Dragoon.glb",
 "credit": "Codex (our own model, GPT 6.2 Sol; tools/codex_assets/Mech_Dragoon.md)",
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
  "Attack": 0.2
 },
 "yaw": -90,
 "walkCm": 130,
 "gallopCm": 320,
 "rig": {
  "yaw": "TurretYaw",
  "pitch": "GunPitch",
  "muzzle": "Muzzle",
  "yawLimit": 180,
  "yawRate": 120,
  "pitchMin": -10,
  "pitchMax": 30,
  "pitchRate": 60,
  "shed": [
   {
    "below": 0.8,
    "bones": [
     "Magazine"
    ]
   },
   {
    "below": 0.55,
    "bones": [
     "FootFL"
    ]
   },
   {
    "below": 0.35,
    "bones": [
     "ShinBR"
    ]
   },
   {
    "below": 0.15,
    "bones": [
     "FootBL"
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
   ]
  }
 }
}
```

The old model's clips listed here keep their names, lengths and strike fractions; their content is redone to the new standard. Bones the old model had that the contract does not list may change.
