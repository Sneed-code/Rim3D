# 100 against 100 of every race, flyers that fight like crows (2026-12-26)

Asked for by sneed 2026-12-26: "add in the battle scene pawns of all races and increase the size to 100 vs 100 ... fliers harpy etc also fly around
like crows with ranged weapon and even melee try to flank their target going behind sometimes but it has ai", and "make sure when dead etc too they
have weighted ragdoll physics etc and relaxed arms joints". Built on `claude/project-thread-mks6fz-more` (d549726f), which holds every race. **No PR
of its own**: the packing thread takes the branch `claude/project-thread-4binnb`.

- **Debug battle** (data, sim, Unreal): 100 a side, 16 peoples on both, about 19 winged a side with guns, bows and blades. `docs/design/battlefield.md`.
- **Flyers** (sim, one rule for every winged people): they move about like crows, not on a ring; blades go round to the side or the back before
  the dive; guns and bows only fire where the arms reach. `docs/design/flight.md` "Like crows", "Round behind them". Numbers in `FlightRules.json`.
- **Aiming in the air** (`FlightPose`, Unreal): arms, chest, head and weapon follow the target over the approved flight. Nothing changes while nobody aims.
- **Limp wings** (`WingLimp` in `RestPose.h`, Unreal `UpdateLimpWings`): the body was a weighed ragdoll already, the wings folded neatly shut; now they
  trail, flop and lie on the ground.
- **Cheaper crowds** (Unreal, `Pawns.BigCrowd`): with 100 people or more, those past 40 m are posed 8 times a second and left out of ray tracing.

**Never compiled in Unreal.** No new art, no art steps, no save changes. Smokes: `battle -BattleMinutes=1`, `flight`, `rest`, `crowd`.
On the PC look at: the weapon in the hands of an archer and a rifleman in the air (`GetFlightAim`), the wings of one shot down (they must lie behind the
back, not in front: the mirror in `UpdateLimpWings` is worked out by reading only), and the frame rate of the battle (`python tools\crowd_fps.py --only new far`).
