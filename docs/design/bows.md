# Bows

sneed 2026-12-02: "there's no pull, no draw, no separate arrow. The bows don't work at all, completely fix this."

The short bow, recurve bow and greatbow are guns to the sim (RimWorld's numbers: range, warmup, cooldown, the arrow
projectile and its damage). Everything here is how they look and how the player draws them. The code is
`game/Source/Rim3D/WeaponDrawBow.cpp` (`UWeaponDrawSubsystem::UpdateBow`).

## The models

The Codex bow models (`Rim3D_Codex/Gun_*Bow*/`) were always made as three objects: `Body` (stave and grip), `String` (the
straight resting string) and `Arrow` (the nocked arrow), plus empties at the string's ends. They used to be joined into
one mesh. Now `assets/codex_art.json` keeps `String` and `Arrow` as their own parts (codex_prep "parts", and
"splitParts" writes each to its own `<Name>_<part>_Game.fbx`, since importing one file joined them into the body) and
`assets/guns.json` imports those files ("partFbx", "clean") and lists them (`body`, `string`, `arrow`), so the game can
move them. The art steps `codex-models` and
`gun-art` remake them by themselves after an update.

Everything is measured from the parts' own boxes, so a new bow needs no numbers: the string's ends are the two ends of the
`String` box along X (the limbs lie along X after the bows' "xz-swap"), the nock is the arrow's middle on the string's
line, the arrow points +Z and passes the grip at Z = 0 (the arrow shelf).

## What is drawn

- **The string**: the model's straight string is hidden. Two pieces of it (the same mesh, stretched) run from the limb
  tips to the nock.
- **Nocked**: with an arrow ready the arrow sits on the string where the model has it.
- **The draw**: while the bow is drawn (the player aiming with the right mouse button or holding the left one; an AI
  aiming at its target) the stance plays the longbow pack's aim clip (`Hold_Bow` "aim",
  `A_ProLongbowStandingAimOverdraw`): bow arm out. Once the nock is within the string arm's reach, the string hand's
  fingers are brought onto it (the MakeHuman right-hand reach, the elbow back along the arrow and a little out), take it,
  and pull it back to the bow's full draw over 0.45 s (the arrow's point never comes back past 4 cm ahead of the grip).
  The arrow lies from the nock across the shelf. Let go without a shot and the string eases back.
- **Loosed**: on the sim's `ShotFired` the string is straight again at once and shivers for 0.35 s (7% of the draw, 11
  times a second); the nocked arrow is gone. The flying arrow is the arrow projectile's model (`visual.mesh`, drawn by
  `UFightSubsystem`'s tracers, stuck in the ground where it lands), and it now starts at the nocked arrow's point
  (it used to start at the top limb's tip, where a gun's muzzle would be). No muzzle flash.
- **The next arrow**: over the sim's wait for the next shot (its refill bar, else its cooldown or reload) the arrow is
  hidden for the first 40% (the hand goes back for it, the `Hold_Bow` "reload" clip `A_ProLongbowStandingDrawArrow`),
  then held in the string hand along the forearm, and laid onto the string from 78% to the end.
- Slung on the back, a bow shows no arrow (they are in the quiver; there is no quiver model yet).

## The player's controls

A bow has a `charge` block (`data/defs/Things/WeaponsMore.json`): hold the left mouse button to draw, let go to loose.
A bow lets go only once it is drawn: `charge.minSeconds` is the bow's RimWorld `warmupTime` (0.675 s short, 0.725 s
recurve, 1.0 s greatbow), so a quick click draws and then looses by itself. `maxDamageFactor` 1 means holding longer does
nothing to the damage. Right mouse aims over the shoulder as with any gun.

## Tests

`-SmokeTest=gunrange -GunRangeScript -GunRangeOnly=bows`: each bow ready, drawn (behind, side, front), loosed and
nocked again, pictures in `game/Saved/GunRange/`, numbers `bows_made`, `bow_draw_frames`, `bow_most_draw_cm`,
`arrows_from_bow`.

## Not done

- The limbs don't bend as the string is drawn (the stave is one rigid mesh).
- No quiver on the back.
- A short arrow with blue and white feathers shows through the archer's right hip in the gun range pictures; it is not
  one of the bow's parts (not found yet).
- The pila and other thrown weapons still reload like a gun.
