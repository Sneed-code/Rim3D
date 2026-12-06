# Free hand mode

sneed (2026-11-17, BACKLOG): "the protagonist reaches out with one hand that follows the mouse (arm IK, reach limited),
clicks to open and close the grip, and touches the world: skin squishes under it, e.g. a hand on someone's cheek;
grabbing light things." Asked again 2026-12-03 ("a hand grabbing feature with physics"): only the keys had been set aside
in the controls rework (2026-11-17); the mode itself was never built. Built 2026-12-03 (`UFreeHandSubsystem`).

## Using it

Walking, **J** turns it on and off. **The view goes first person** while it is on (sneed 2026-12-04, decision 0013): the
camera sits in the colonist's eyes and rides the head as the body bows or kneels, the head is folded away (strand hair and
headgear hidden, still casting shadows) and the body faces where you look. `FreeHand.FirstPerson 0` keeps the third-person
view.

- **The mouse moves the hand**, not the view; a small ring shows where it points. **Right mouse held** turns the view
  as usual (the ring stays where it was on screen).
- The hand reaches **where the mouse points**: onto whatever is there within the arm's reach (a wall, a crate, the
  ground, someone's face or shoulder: the palm lands on it and **skin squishes under it**, the soft-contact probe of
  `soft-body.md`), else out along the mouse's ray as far as the **wheel** sets (35% to 100% of the arm's length).
- **Left click closes the hand** (a fist, or round what it holds) and **the next click opens it** (sneed 2026-12-04: "grab
  loose objects and hold"), so what it holds stays held while you walk about.
- **Closing the hand next to something loose takes hold of it with physics** (`UPhysicsHandleComponent`): a severed
  limb, a gib, an organ, a spent case, a ragdolled body's hand or foot, any simulated prop up to `FreeHand.MaxGrabKg`
  (40 kg; a ragdoll is held by one bone, so a whole corpse can be dragged by the wrist). It hangs from the hand, swings
  and drags; letting go drops it, and a quick swing first throws it.
- The **right hand** reaches when both are empty; with a weapon in the right, the **left**.
- Attack, aim, block and thrust are off while it is on (the mouse buttons are the hand's). Overseer view, the build
  screen, the inventory or the menu turn it off.

- **Items the sim owns** (steel, a meal, a weapon part lying on the ground): closing the hand within 20 cm of one's drawn
  box, with nothing loose with physics there, asks the sim's own hands-on pick-up (`JobSystem::planHandsOn`, the same as
  F) and does it: the colonist carries the stack and its model is drawn in the palm. Opening the hand puts it down on the
  cell under the hand (`HandsOnMode::PutDown`; the sim puts it at the feet if that cell can't take it). With the hands
  already carrying something, or anything the sim refuses, the hint at the bottom says why. J off puts it down too.

The physics things held are the game's cosmetic objects; the sim's items go through its pick-up and put-down commands.

## How it works

- `UFreeHandSubsystem::Tick` deprojects the ring's screen point, traces along it, and sets a goal for the hand bone a
  palm's length short of the surface point (or on the reach sphere round the shoulder), eased in over 0.2 s and
  following at 16/s.
- The goal goes to `UMakeHumanAnimInstance::SetFreeHandGoal`, which **overrides** whatever else that hand was given
  (weapon off-hand grip, a carry) in the proxy's PreUpdate, so `FMakeHumanArmsNode` solves the arm with the human joint
  limits (no bent-back elbow, no stretch; a goal out of reach leaves the hand short). The elbow is pointed down and out.
- The grip curls the fingers with the arm solver's own grip curl (`bCurl`, wider wrap for a fist).
- `Rim3DKeys::SetSuppressed` keeps Attack, AimBlock, Thrust from reading the mouse buttons while it is on;
  `AProtagonistPawn` skips mouse look unless right mouse is held and gives the wheel to `HandleWheel`.
- Smoke test `freehand`: three reaches (the hand bone within 10 cm of each goal, the view first person: camera within
  30 cm of the head bone, head hidden), then a 2 kg box on the ground is gripped, lifted 40 cm or more, carried to the
  side and dropped; then a stack of 10 steel is taken off the ground, held up in front of the eyes and put down; last a
  third-person close-up of the reaching arm (the picture for checking the arm bends as one, see `makehuman.md` "Twist
  bones"), with the largest limb roll the twist bones shared in the notes.
- First person: `UFreeHandSubsystem::GetFirstPersonEye` (head bone + 10 cm up + 11 cm ahead, by body height) is used
  by `AProtagonistPawn::UpdateCamera`, eased at 25/s; `UMakeHumanAnimInstance::SetHeadHidden` folds the head in
  `FMakeHumanSeverNode` (`bHideHead`); `PawnAimingPlayer` turns the body with the view.

## Later

Finger collision on what it holds, the other person reacting to a touch, a carried item drawn in the hands outside
free hand mode (F's pick-up still carries unseen).
