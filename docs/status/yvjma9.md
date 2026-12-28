# First person with its own gun holds (2026-12-27)

sneed asked for first person back, as a switch on Caps Lock with any weapon, with **gun holds of its own** that third person
does not share, aiming down the sights, new reloads and small natural recoil. Design: `docs/design/first-person.md`, decision
0014. Base: the wilds pack; no PR of its own.

- **Rule** (`ColonySim/FirstPersonView`, plain C++, `Tests/FirstPersonViewTests.cpp`): gun before the eye first, then both arms
  on it; sway, steps, breath, landing, sprint, walls, recoil, reload.
- **Data** `data/defs/FirstPerson/`, one per gun and one per reload family (a new gun works without one). MADE by
  `tools/first_person/make.py` from `tools/first_person/holds/*.json` (posed by Astra); never edit the made files.
- **One grip rule for every gun and hand size** (sneed: "a universal rule to fit all shapes and sizes"): the front hand is placed
  just ahead of the magazine housing on the gun's real shape and closed finger by finger until it touches, for five hand sizes;
  the game takes the shape for the body's own hand. "The grip rule" in the design file.
- **Sights** close to the eye with the dot on the point of aim; magnified scopes narrow the view.
- **Game**: `WeaponDrawFirstPerson.cpp`, `FMakeHumanViewNode`, `ProtagonistPawn` (camera, switch, two settings sliders).
- **Powers and machines moved from Caps Lock to Insert** (a saved Caps Lock moves too).
- Checked in the cloud: every gun drawn from the eye by the same rule and measured (`tools/first_person/check.py --deep`).
- **Never compiled in Unreal and never run on the PC.** New smoke `firstperson` has never passed on the PC; `protagonist`
  (its first person part is new) and the scripted gun range were changed to match.
- Known: a grenade is thrown without an arm movement, as in third person. Melee uses the body's own swings.
- Merged with the frontier pack (4dda0a61, with "swing where you click" and the flight spell: while that holds the body up the view
  is from behind). All core tests passed on the merge before it, apart from the hospital and hangar ones the pack has fixed since.
- For the PC: smokes `firstperson` and `protagonist` first. If a gun looks wrong there but right in `tools/first_person/look.py`,
  look at `WeaponDrawFirstPerson.cpp` (where the gun is drawn), not at the holds.

## Second round (2026-12-28), on top of the frontier pack

- **Snugger hands**: the grip rule now closes the gap at the thumb, keeps the hand in line with the forearm and the fingers side by side
  (rifles, bolt action, charge rifle, charge blaster, incendiary and everything else with a front hand).
- **Pistols and the revolver**: a real two-handed grip by rule, held and aimed, for all five hand sizes.
- **Bows like Hanzo's**: flat across the lower right, middle of the view open; new field `aim.zoom` (a bow narrows the view by a fifth
  of the usual) read in `ProtagonistPawn.cpp` through `UWeaponDrawSubsystem::GetViewAimZoom`.
- `fit.py`'s inside test was fooled past sharp edges (a finger "2 cm inside" that wasn't): it now asks rays as well.
- Not compiled in Unreal and not run on the PC.
- **Third round (same day)**: every handgun is held like the revolver; bows tip their string side down and the arm lies over the string,
  0.7 cm or more clear in every pose on seven bodies (new check in `check.py --deep`).
- Known and left: at hands a third bigger than normal (nobody has them today) the Concord pistol's left little finger stands 3 cm off;
  a child's ring finger is 1.4 cm off the greatbow's string.
