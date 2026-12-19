# This machine: Mech_Legionary (remnant sentinel; game def Mech_Legionary)

- Size: about 2.3 m tall, slim, the rifle about 1.9 m long. Mass 220 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 60k-90k. Texture size 2048.

## Look
A slim tall marksman biped (ref.png, scene3.jpg centre): long thin reverse-jointed legs with three-toed clawed
feet, a compact armoured chest with small shoulder pods, slender arms, a small rounded head with orange-red eyes, and a
long heavy rifle held in both hands across the body: boxy receiver, long shrouded barrel with a muzzle brake, top rail,
short scope, side cooling fins, two glowing red-orange charge strips. On its back/left forearm a folded personal shield
emitter (a short pylon with an emitter head) that deploys a small curved energy barrier in front of it.

## Movement character
Stalking, poised, sniper-like; slow deliberate aim, quick repositioning steps.

## Attacks, specials and extra clips
Keep the contract clips (Attack = barrel club, Shoot, Hit). Add `Aim` (loop), `Shoot_AP` (armour-piercing
needle shot with heavy recoil, 1.0 s), `Reload` (1.6 s), `Shield_Deploy` (1.0 s: the emitter unfolds and plants a
curved barrier 1 m in front, socket `Fx_Shield`), `Shield_Hold` (loop while sheltering behind it), `Shield_Retract`,
`Kick`, `Knockdown`, `GetUp`. Aim bone `Spine_Aim` (yaw +-60, pitch -35..+45).

## Special
Personal low shield: blocks incoming projectiles from the front while held.

## Machine-specific sound cues (on top of the common list)
`NeedleShot` (4 heavy AP rifle crack, distinct from the dragoon's), `Reload` (2), `BarrelClub` (2),
`ShieldDeploy` (2), `Kick` (2).

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Legionary.

## Bone names the game uses (keep them all)
- `Muzzle`: muzzle
- `HandL`: sever: shot off when the sim takes the leftForearm
- `ForearmL`: sever: shot off when the sim takes the leftArm
- `HandR`: sever: shot off when the sim takes the rightForearm
- `ForearmR`: sever: shot off when the sim takes the rightArm
- `AnkleL`: sever: shot off when the sim takes the leftLowerLeg
- `ShinL`: sever: shot off when the sim takes the leftLeg
- `AnkleR`: sever: shot off when the sim takes the rightLowerLeg
- `ShinR`: sever: shot off when the sim takes the rightLeg
- `Head`: sever: shot off when the sim takes the head

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.45 of the clip
- `Hit` (game role Hit)
- `Shoot` (game role Shoot)

## Numbers
- Walk ground speed 140 cm/s (Walk clip), run 360 cm/s (Run clip).

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Legionary",
 "file": "assets/raw/codex/Mech_Legionary/Mech_Legionary.glb",
 "credit": "Neon (our own model, Gemini 4 Neon; tools/neon_assets/Mech_Legionary.md, from sneed's concept art)",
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
  "Attack": 0.45
 },
 "yaw": -90,
 "walkCm": 140,
 "gallopCm": 360,
 "rig": {
  "muzzle": "Muzzle",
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
  }
 }
}
```

The old model's clips listed here keep their names, lengths and strike fractions; their content is redone to the new standard. Bones the old model had that the contract does not list may change.
