# This machine: Mech_Juggernaut (remnant juggernaut; game def Mech_Juggernaut)

- Size: about 3.6 m tall at the hunched shoulders, 2.8 m across the arms. Mass 2600 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 110k-160k. Texture size 4096.

## Look
A hulking gorilla-like super-heavy biped (ref.png, scene3.jpg left): a huge forward-leaning armoured torso
shell, a small sunken sensor head low in the front of it (visor with red lenses), massive layered pauldrons, very long
thick arms reaching the ground, each ending in a wrist block with three long, curved, hooked claws (the picture's big
clawed hands), short thick digitigrade legs with big blocky feet, exposed rams and cable bundles at every joint, a belly
reactor block. Dark gunmetal and graphite with worn blue-grey steel edges, rain-wet.

## Movement character
Ground-shaking, enormously heavy: knuckle-walks on the claws when moving, rears up to strike; every step
compresses the legs and shakes the pauldrons; momentum carries through turns.

## Attacks, specials and extra clips
Keep the contract clips (Attack, AttackL, Charge = the bounding leap). Add `Slam` (both fists hammer the
ground: area shockwave, 2.0 s, strike listed, socket `Fx_SlamPoint`), `Grab_Throw` (grabs a pawn 1.5 m in front in the
right claw at the strike frame, lifts and hurls it to the right-front, 2.4 s, socket `Grab_R` = where the pawn's chest
is held), `Stomp_Downed` (THE signature: rears up and stamps a downed pawn lying 1.3 m in front with its right foot,
twice, 2.2 s, both strikes listed, socket `Fx_StompPoint`), `Claw_Sweep` (wide horizontal sweep hitting everything in
an arc, 1.8 s), `Roar` (the Aggro: rears up, chest plates flare, vents blast steam). Aim: head yaw +-50.

## Special
Shoulder vents and reactor: steam and heat shimmer after big moves (sockets `Fx_Vent_L/R`).

## Machine-specific sound cues (on top of the common list)
`Step` (4 huge ground-shaking thuds), `KnuckleStep` (3), `ClawSwing` (3 heavy whoosh), `ClawHit` (3), `Slam`
(2 massive ground impact with debris), `Leap` (2), `Land` (2), `Grab` (2), `Throw` (2), `Stomp` (3 crushing stamp),
`VentSteam` (2), `Roar` (2 its Aggro: a huge mechanical bellow of horns and servos).

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Juggernaut.

## Bone names the game uses (keep them all)
- `HandL`: sever: shot off when the sim takes the leftForearm
- `ForearmL`: sever: shot off when the sim takes the leftArm
- `HandR`: sever: shot off when the sim takes the rightForearm
- `ForearmR`: sever: shot off when the sim takes the rightArm
- `FootL`: sever: shot off when the sim takes the leftLowerLeg
- `ShinL`: sever: shot off when the sim takes the leftLeg
- `FootR`: sever: shot off when the sim takes the rightLowerLeg
- `ShinR`: sever: shot off when the sim takes the rightLeg
- `Head`: sever: shot off when the sim takes the head
- `PauldronL`: shed: knocked off below 80% health
- `ClawR3`: shed: knocked off below 62% health
- `PauldronR`: shed: knocked off below 45% health
- `ClawL3`: shed: knocked off below 28% health
- `ClawR2`: shed: knocked off below 15% health

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.66 of the clip
- `Hit` (game role Hit)
- `AttackL` (game role AttackL) strike at 0.45 of the clip
- `Charge` (game role Charge)
- melee strings use these clips in turn: AttackL, Attack

## Numbers
- Walk ground speed 120 cm/s (Walk clip), run 260 cm/s (Run clip).

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Juggernaut",
 "file": "assets/raw/codex/Mech_Juggernaut/Mech_Juggernaut.glb",
 "credit": "Neon (our own model, Gemini 4 Neon; tools/neon_assets/Mech_Juggernaut.md, from sneed's concept art)",
 "clips": {
  "Idle": "Idle",
  "Walk": "Walk",
  "Gallop": "Run",
  "Death": "Death",
  "Attack": "Attack",
  "Hit": "Hit",
  "AttackL": "AttackL",
  "Charge": "Charge"
 },
 "strikeAt": {
  "Attack": 0.66,
  "AttackL": 0.45
 },
 "strikes": [
  "AttackL",
  "Attack"
 ],
 "yaw": -90,
 "walkCm": 120,
 "gallopCm": 260,
 "rig": {
  "sever": {
   "leftForearm": [
    "HandL"
   ],
   "leftArm": [
    "ForearmL"
   ],
   "rightForearm": [
    "HandR"
   ],
   "rightArm": [
    "ForearmR"
   ],
   "leftLowerLeg": [
    "FootL"
   ],
   "leftLeg": [
    "ShinL"
   ],
   "rightLowerLeg": [
    "FootR"
   ],
   "rightLeg": [
    "ShinR"
   ],
   "head": [
    "Head"
   ]
  },
  "shed": [
   {
    "below": 0.8,
    "bones": [
     "PauldronL"
    ]
   },
   {
    "below": 0.62,
    "bones": [
     "ClawR3"
    ]
   },
   {
    "below": 0.45,
    "bones": [
     "PauldronR"
    ]
   },
   {
    "below": 0.28,
    "bones": [
     "ClawL3"
    ]
   },
   {
    "below": 0.15,
    "bones": [
     "ClawR2"
    ]
   }
  ]
 }
}
```

The old model's clips listed here keep their names, lengths and strike fractions; their content is redone to the new standard. Bones the old model had that the contract does not list may change.
