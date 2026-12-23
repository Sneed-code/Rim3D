# This machine: Mech_Lancer (remnant striker; game def Mech_Lancer)

- Size: about 2.0 m tall, a slim humanoid soldier frame. Mass 240 kg (real, used by the game's physics; wreck limb masses sum to it).
- Triangles LOD0 60k-90k. Texture size 2048.

## Look
A slim, upright humanoid combat robot (ref.png, scene1.jpg right): boxy small head with a sensor block, narrow
torso of white/ivory and grey armour over a dark exposed frame, slim jointed arms, reverse-jointed (digitigrade) legs
of struts and pistons, wading in water in the picture. It carries a long charge lance rifle in both hands with a glowing
blue charge strip along the barrel housing, boxy receiver, long barrel, muzzle shroud.

## Movement character
Upright, soldierly, deliberate aim; light quick steps; rifle stays shouldered while moving in Idle_Alert.

## Attacks, specials and extra clips
Keep the contract clips (Attack = rifle butt strike, Shoot, Hit). Add `Aim` (rifle shouldered loop),
`Shoot_Charge` (0.8 s: blue strip brightens, shot, recoil), `Vent` (overheat: barrel shroud opens, steam, 1.5 s),
`Kick` (front kick, 0.9 s), `Stomp_Downed` (stamps on a downed pawn 0.8 m in front, 1.2 s). Arms aim with the torso: an
aim bone `Spine_Aim` (yaw +-60, pitch -35..+45) the game turns; the rifle is held by both hands and follows it.

## Special
The charge lance: a visible charge-up glow before each shot (sockets `Muzzle`, `Fx_Charge`).

## Machine-specific sound cues (on top of the common list)
`LanceCharge` (3 rising capacitor whine 0.6 s), `LanceShot` (4 sharp electric crack + boom), `LanceTail`
(2 distant echo), `Vent` (2 steam hiss), `ButtStrike` (3), `Kick` (2), `Stomp` (2).

## Game contract (from the old model in src/)

Game def(s) using it: Mech_Lancer.

## Bone names the game uses (keep them all)
- (none beyond `Root`; keep the existing names anyway so later wiring can use them)

## Clips (glTF action names; keep all, same names and lengths)
- `Idle` (game role Idle)
- `Walk` (game role Walk)
- `Run` (game role Gallop)
- `Death` (game role Death)
- `Attack` (game role Attack) strike at 0.50 of the clip
- `Hit` (game role Hit)
- `Shoot` (game role Shoot)

## Numbers
- Walk ground speed 150 cm/s (Walk clip), run 400 cm/s (Run clip).

The game wiring for reference (assets/animal_art.json):
```json
{
 "model": "Mech_Lancer",
 "file": "assets/raw/codex/Mech_Lancer/Mech_Lancer.glb",
 "credit": "Neon (our own model, Gemini 4 Neon; tools/neon_assets)",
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
 "walkCm": 150,
 "gallopCm": 400
}
```

The old model's clips listed here keep their names, lengths and strike fractions; their content is redone to the new standard. Bones the old model had that the contract does not list may change.
