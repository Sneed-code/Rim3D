# Where a frame's time goes, and the colony view's frame rate

sneed, 2026-12-25: "when i made a premade thing fps took a dive", "my fps is better when im in control of my pawn, it dives
when i dont". On the screenshots the colony view took 62 ms a frame, near or far, with the graphics card at 15 %; the pawn's
view took 17.

## What it was

1. **The bottom bar was a Windows window of its own.** The ImGui plugin has "multi-viewports" on: a panel that reaches past
   the game's edge gets its own desktop window, shown on screen by itself every frame. Since 2026-12-07 the bar runs 4 pixels past
   the screen's bottom (so no sliver of the world shows under it). The pawn's view has no bar. Seen on the screenshots: the
   fps overlay is drawn a second time, inside the bar.
   Now `HudOneWindow` keeps every panel in the game's window; what is past the edge is simply cut off. Same picture.
2. **The interface's points were copied once per draw command.** The plugin's overlay hands the renderer everything from a
   command's first point to the list's end. The bar and the Build menu (126 commands, 4,652 points) copied 17 MB a frame; 13.5 ms in the
   cloud bench. `FHudDrawSplit` cuts the lists so each command has only its own points: 0.2 MB, 0.12 ms, every corner the same.
3. **The ghost of a premade building was worked out every frame**: over a thousand parts, each asked of the sim (2 to 3 ms in
   the cloud) and outlined again. Now its lines stand until it moves; the sim is asked again four times a second.

Ruled out by measuring in the cloud: the sim's step (0.6 to 1.1 ms, 2.2 while the workshop goes up) and loops over the
things on the map. A snapshot takes 2 to 4 ms and there may be two a frame; that is the same in both views.

The cost on sneed's PC, before and after, is **not measured yet**: that is what the smoke `colonyview` is for.

## Rules

- No panel may be a window of its own. `UI.OneWindow 0` and `UI.SplitDraws 0` bring the old ways back, for comparing only.
- With one window, ImGui's coordinates start at the game viewport's corner, not the desktop's.
- A ghost or an overlay of many parts is worked out when it changes and kept (`UOrdersSubsystem::AddCellRect` into a
  `ULineBatchComponent`), not drawn with `DrawDebugLine` every frame.

## The readout

`FrameCost.h`, always on: `RIM_FRAME_PART("name");` at the top of a block counts the rest of it. Parts inside others are taken
off the outer one, so the list adds up. Nearly every subsystem's `Tick` has one; those without (walls, wall holes, water,
blood, carried bodies) fall under "actors and animation" or "the rest".

- `Perf.FrameCost 1`: the dearest parts on screen, once a second.
- `Perf.FrameCostLog`: the last second in the log.
- By itself: when a second's frames average over `Perf.SlowFrameMs` (30), one line "Slow: ..." goes to the log, at most every 20 s.
  So after a slow spell in sneed's own game the log says what it was.

## The smoke

`colonyview`, about 90 s of phases: the vehicle workshop stands beside the start; a pawn's view as the yardstick, then the colony
view near, middle, far, with the Build menu, and with the workshop's ghost in hand; last the old way for comparison. It fails on a panel
with a window of its own, on points copied more than three times, on a ghost worked out every frame, and when the colony view's middle
frame takes more than twice the pawn view's plus 10 ms. Each phase's note has the whole split.
