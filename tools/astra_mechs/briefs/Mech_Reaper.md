# This machine: Mech_Reaper (remnant reaper; game def Mech_Scyther)

- Size: about 2.4 m tall standing (head crest top), very slim and long-limbed, 1.1 m across the shoulders. Mass 240 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 70k-110k. Texture size 2048.

## Look
A tall, skeletal, insect-like blade biped (ref.png, scene4.jpg: the two large machines). A long narrow head
like a curved blade/crest sweeping back from a small sensor face with a single red eye; thin articulated neck; a narrow
armoured chest and exposed spine of stacked actuators; very long thin arms whose forearms end in long curved scythe
blades (about 1.1 m, single edge on the inside, polished bright edge, darker flat); long thin digitigrade legs of
exposed struts and pistons, small clawed feet. Dark graphite and gunmetal armour with bright worn steel edges, white
joint covers and bone-coloured struts as in the picture, mud on the feet.

## Movement character
Fast, deadly predator: fluid, crisp, with snapping accelerations and stillness between moves; blades held
ready, swaying slightly. Walk 1.2 m/s stalking, run 4.7 m/s (keep the contract speeds).

## Attacks, specials and extra clips
Keep the contract clips (Attack, AttackL, AttackStab, Charge = the pounce leap that strikes as it lands).
Add: `Attack_Combo` (fast three-cut flurry, 1.6 s, strikes listed), `Attack_Heavy` (overhead double-blade chop, slow
wind-up, 1.6 s), `Execute_Downed` (stabs both blades down into a downed pawn lying on the ground 1.2 m in front, lifts
slightly, rips free; 2.2 s; strike frame listed; socket `Fx_BladeTip_L/R`), `Parry` (blades crossed to deflect a melee
blow, 0.6 s), `Dodge_L`, `Dodge_R` (quick sidestep 1.5 m, in place feet end where they started relative to root: the
game moves the actor; 0.5 s).

## Special
Pounce leap (Charge) is its signature; blade tips scrape sparks on the ground in the run.

## Machine-specific sound cues (on top of the common list)
`Swing` (4 fast blade whooshes), `BladeHit` (3 metal blade into armour/flesh-agnostic impact), `BladeScrape`
(2), `PounceLaunch` (2 hydraulic spring release), `PounceLand` (2), `Execute` (2 stab-and-rip), `Parry` (3 steel
clang).

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Scyther.

## Bone names the game uses (keep them all)
- `BladeL`: sever: shot off when the sim takes the leftForearm
- `ForearmL`: sever: shot off when the sim takes the leftArm
- `BladeR`: sever: shot off when the sim takes the rightForearm
- `ForearmR`: sever: shot off when the sim takes the rightArm
- `AnkleL`: sever: shot off when the sim takes the leftLowerLeg
- `ShinL`: sever: shot off when the sim takes the leftLeg
- `AnkleR`: sever: shot off when the sim takes the rightLowerLeg
- `ShinR`: sever: shot off when the sim takes the rightLeg
- `Head`: sever: shot off when the sim takes the head
- `ClawL`: shed: knocked off below 70% health
- `ClawR`: shed: knocked off below 45% health
- `BladeTipL`: shed: knocked off below 22% health

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.27 of the clip
- `Hit` (game role Hit)
- `AttackL` (game role AttackL) strike at 0.27 of the clip
- `AttackStab` (game role AttackStab) strike at 0.37 of the clip
- `Charge` (game role Charge)
- melee strings use these clips in turn: AttackL, AttackStab, Attack, AttackStab, Attack

## Numbers
- Walk ground speed 160 cm/s (Walk clip), run 470 cm/s (Run clip).

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Reaper",
 "file": "assets/raw/codex/Mech_Reaper/Mech_Reaper.glb",
 "credit": "Codex (our own model, GPT 6.2 Sol; tools/codex_assets/Mech_Reaper.md)",
 "clips": {
  "Idle": "Idle",
  "Walk": "Walk",
  "Gallop": "Run",
  "Death": "Death",
  "Attack": "Attack",
  "Hit": "Hit",
  "AttackL": "AttackL",
  "AttackStab": "AttackStab",
  "Charge": "Charge"
 },
 "strikeAt": {
  "Attack": 0.27,
  "AttackL": 0.27,
  "AttackStab": 0.37
 },
 "strikes": [
  "AttackL",
  "AttackStab",
  "Attack",
  "AttackStab",
  "Attack"
 ],
 "yaw": -90,
 "walkCm": 160,
 "gallopCm": 470,
 "rig": {
  "sever": {
   "leftForearm": [
    "BladeL"
   ],
   "leftArm": [
    "ForearmL"
   ],
   "rightForearm": [
    "BladeR"
   ],
   "rightArm": [
    "ForearmR"
   ],
   "leftLowerLeg": [
    "AnkleL"
   ],
   "leftLeg": [
    "ShinL"
   ],
   "rightLowerLeg": [
    "AnkleR"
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
    "below": 0.7,
    "bones": [
     "ClawL"
    ]
   },
   {
    "below": 0.45,
    "bones": [
     "ClawR"
    ]
   },
   {
    "below": 0.22,
    "bones": [
     "BladeTipL"
    ]
   }
  ]
 }
}
```

The old model's clips listed here keep their names, lengths and strike fractions; their content is redone to the new standard. Bones the old model had that the contract does not list may change.
