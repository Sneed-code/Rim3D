# Muzzle flashes and their light

sneed 2026-12-25: "fire arms dont create muzzle flash / light in dark area etc fix that too".

They did have both; nobody could see them, for two reasons:

- **The light was fixed at 2,500 candelas** (a rifle), true to life. The game's camera is exposed like a real one: in a
  room by day it stands at about EV 10, where that light on a wall 2.5 m away is a sixth of mid grey for one frame.
- **It could be over before it was drawn.** The picture lived 0.04 to 0.05 s and the light 0.09 s, both counted before the
  first frame showed them (and faster at 2x and 3x speed). Under about 20 fps the picture was never on screen, under
  about 11 fps neither was the light.

## One rule for every gun

`ColonySim/GunFlash.h` (no Unreal, tested in `Tests/GunFlashTests.cpp`) says what a gun's flash is; `UGunFlashSubsystem::Fire`
draws it. Hands, turrets, war machines, guard robots, aircraft and vehicle guns come through the sim's `ShotFired`
(`UFightSubsystem::OnShotFired`, by the gun def in the event); the starship's and the cruiser's batteries call `Fire` themselves.
Nothing else makes a muzzle light.

| What | Rule |
| --- | --- |
| Size | from the round: damage x speed, a little more for its stopping power; an explosive shell's from its blast. Machine pistol about 20 cm, assault rifle 31, bolt-action 45, shotgun 47, sniper 60, uranium slug 88. `visual.muzzleFlashCm` on the gun overrides it |
| Powder | tongues of burning gas out of the barrel (`M_BlastPlume`), more to the sides the bigger the gun, a hot ball, a thin wisp of smoke; warm light |
| Energy | a burst in the weapon's colour: charge, pulse, plasma and magnet blue, lasers green (ours) or red (theirs), hot beams orange |
| Suppressed | `visual.suppressed: true` on a gun: a third of the size, 6% of the light (no gun has one yet) |
| None | bows and thrown spears |
| Direction | along the shot itself |

**The light follows the camera** (`flashCandelas`, from the exposure the renderer really used). On a grey wall 2.5 m away a rifle
gives a little over mid grey in a dim room, up to four times that at night, a third of it in full sun. The lights that ride
bullets and lasers, and the short light of sparks on metal, are scaled the same way.

**At least two frames** at full or near full strength, however slow the frames come; then it fades within 0.06 s of real time.

## Cost

Eight real lights in all. A gun has at most one, used again for its next shot; when all are lit the farthest from the camera
gives way, and past 140 m a shot has only its picture. At most two, within 20 m, cast shadows (`GunFlash.Shadows`), so a shot
next door doesn't light your room through the wall; a steady gun's light stays put so its shadows needn't be redrawn. No
bounced light: it is gathered over many frames and would glow on after the shot.

Console: `GunFlash.Enable`, `GunFlash.Light` (times the light), `GunFlash.Shadows`.

Smoke test: `gunflash` (rifle shots at midnight, then six guns in a row held still at midnight and at noon).
