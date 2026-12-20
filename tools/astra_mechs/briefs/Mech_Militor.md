# This machine: Mech_Militor (remnant trooper; game def Mech_Militor)

- Size: about 1.25 m tall, stocky and small. Mass 110 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 35k-60k. Texture size 2048.

## Look
A small stocky biped (ref.png, scene4.jpg centre): a big domed armour shell head-body (white/ivory worn paint
over dark metal, scuffed) with a single large red sensor eye, a short stubby gun (mini shotgun) slung under the front of
the dome, two short thick reverse-jointed legs with blocky feet.

## Movement character
Busy, quick, slightly comical-but-dangerous little soldier: short quick steps, bobbing dome, scuttles to cover.

## Attacks, specials and extra clips
Keep the contract clips (Attack = dome headbutt, Shoot, Hit). Add `Shoot_Burst` (2 quick shots with pump
cycle, 1.0 s), `Reload` (1.4 s), `Dodge_L`, `Dodge_R` (quick hop 1 m, 0.5 s), `Knockdown`, `GetUp`. Aim: dome yaw +-120,
gun pitch -20..+35.

## Special
Cheap swarm unit: make its idle 'talk' (scan) clearly so groups chatter.

## Machine-specific sound cues (on top of the common list)
`ShotgunShot` (4 punchy mini-shotgun blasts), `Pump` (3), `Reload` (2), `Headbutt` (2), `Hop` (2). Its Aggro
and Alert chirps are higher and quicker than the big machines'.

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Militor.

## Bone names the game uses (keep them all)
- `Torso`: yaw
- `Gun`: pitch
- `Muzzle`: muzzle
- `UpperCylL`: shed: knocked off below 80% health
- `DrumR`: shed: knocked off below 62% health
- `UpperCylR`: shed: knocked off below 45% health
- `FingerL3`: shed: knocked off below 45% health
- `LowerCylL`: shed: knocked off below 28% health
- `LowerCylR`: shed: knocked off below 14% health
- `FingerL2`: shed: knocked off below 14% health

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.33 of the clip
- `Hit` (game role Hit)
- `Shoot` (game role Shoot)

## Numbers
- Walk ground speed 150 cm/s (Walk clip), run 380 cm/s (Run clip).
- Yaw bone `Torso`: up to +-120 degrees at 180 deg/s.
- Pitch bone `Gun`: -15 to 40 degrees.

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Militor",
 "file": "assets/raw/codex/Mech_Militor/Mech_Militor.glb",
 "credit": "Codex (our own model, GPT 6.2 Sol; tools/codex_assets/Mech_Militor.md)",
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
 "walkCm": 150,
 "gallopCm": 380,
 "rig": {
  "yaw": "Torso",
  "pitch": "Gun",
  "muzzle": "Muzzle",
  "yawLimit": 120,
  "yawRate": 180,
  "pitchMin": -15,
  "pitchMax": 40,
  "pitchRate": 90,
  "shed": [
   {
    "below": 0.8,
    "bones": [
     "UpperCylL"
    ]
   },
   {
    "below": 0.62,
    "bones": [
     "DrumR"
    ]
   },
   {
    "below": 0.45,
    "bones": [
     "UpperCylR",
     "FingerL3"
    ]
   },
   {
    "below": 0.28,
    "bones": [
     "LowerCylL"
    ]
   },
   {
    "below": 0.14,
    "bones": [
     "LowerCylR",
     "FingerL2"
    ]
   }
  ]
 }
}
```

The old model's clips listed here keep their names, lengths and strike fractions; their content is redone to the new standard. Bones the old model had that the contract does not list may change.
