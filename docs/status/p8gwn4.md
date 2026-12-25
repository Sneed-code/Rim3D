# Fly anywhere, through everything, at any speed (2026-12-23)

sneed (2026-12-23) wants to move in 3D with no clipping at extreme speeds to explore. F4, or F10, Developer options, Fly anywhere.
Unreal side only (`FlyModeSubsystem.*`), on top of mks6fz-empire. Design and rules: `docs/design/fly-mode.md`.

**Never compiled or run in Unreal.** Only the PC can prove: that it compiles; how the land keeps up at full speed and how visible its
sharpening is; the frame rate high over the land. Smoke test `flymode`; the changed files also bring load, hud, horizon, orders, jump,
devtravel. The tile numbers in the design doc come from a copy of the tile rule run in the cloud, not from the game.

**Merge notes**
- `KeyBindings.h`: `FlyMode` is last in the list of actions; another branch adding one there keeps both.
- 7hxvjo changes `OverseerPawn`, `LevelsSubsystem` and `SkyRocksSubsystem`; none is touched here.
- `UProtagonistSubsystem::IsDirectMode` is false while flying; ask `HasBodyInHand` for "a colonist is under control".
