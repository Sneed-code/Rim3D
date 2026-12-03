# Free hand mode

sneed (2026-11-17, BACKLOG): "the protagonist reaches out with one hand that follows the mouse (arm IK, reach limited),
clicks to open and close the grip, and touches the world: skin squishes under it, e.g. a hand on someone's cheek;
grabbing light things." Asked again 2026-12-03 ("a hand grabbing feature with physics"): only the keys had been set aside
in the controls rework (2026-11-17); the mode itself was never built. Built 2026-12-03 (`UFreeHandSubsystem`).

## Using it

Walking in third person, **J** turns it on and off.

- **The mouse moves the hand**, not the view; a small ring shows where it points. **Right mouse held** turns the view
  as usual (the ring stays where it was on screen).
- The hand reaches **where the mouse points**: onto whatever is there within the arm's reach (a wall, a crate, the
  ground, someone's face or shoulder: the palm lands on it and **skin squishes under it**, the soft-contact probe of
  `soft-body.md`), else out along the mouse's ray as far as the **wheel** sets (35% to 100% of the arm's length).
- **Left mouse closes the hand** (a fist, or round what it holds); letting go opens it.
- **Closing the hand next to something loose takes hold of it with physics** (`UPhysicsHandleComponent`): a severed
  limb, a gib, an organ, a spent case, a ragdolled body's hand or foot, any simulated prop up to `FreeHand.MaxGrabKg`
  (40 kg; a ragdoll is held by one bone, so a whole corpse can be dragged by the wrist). It hangs from the hand, swings
  and drags; letting go drops it, and a quick swing first throws it.
- The **right hand** reaches when both are empty; with a weapon in the right, the **left**.
- Attack, aim, block and thrust are off while it is on (the mouse buttons are the hand's). Overseer view, the build
  screen, the inventory or the menu turn it off.

Pure looks: nothing reaches the sim. Things held are the game's cosmetic physics objects; items the sim owns (steel on
the ground, a dropped rifle) are not grabbed.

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
- Smoke test `freehand`: three reaches (the hand bone within 10 cm of each goal), then a 2 kg box on the ground is
  gripped, lifted 40 cm or more, carried to the side and dropped.

## Later

Finger collision on what it holds, the other person reacting to a touch, items the sim owns.
