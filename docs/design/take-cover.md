# Take cover

sneed, 2026-11-29: "anything that's cover you press it and you do it, and you can shoot around the sides. If you right
click you stand up and aim, release, until you break cover by forcibly moving out of it, holding for 2 s at the edge, or
roll or Ctrl. For now no firing over cover, just the sides."

## In the sim (`TakeCover.h`, `CoverTaker`, saved in section `cover`)

- `CoverCommand{pawn, take}` (Left Ctrl): takes the nearest cover within `reachM` (1.4 m) on the four sides, preferring
  the way it faces. Tall cover (a wall, rock, anything `obstacleDm` 255) or low cover (at least `lowMinDm`, 0.6 m:
  sandbags, barricades) counts. The body steps back to `wallGapM` off the face over `enterSeconds`, low cover crouches
  it, tall cover stands it; it faces out of the cover. The stance before comes back when it leaves.
- Moving in cover (the player's `DirectMoveCommand`): sideways slides along it at most `moveSpeed`, stopping `endM` short
  of either end of the run of cover of the same kind. A push away from it for `leaveSeconds` (2 s) breaks cover and the
  walk goes on as usual.
- `CoverAimCommand{pawn, aiming}` (right mouse held): at an end (`edgeM`) the body leans `peekM` out round the side and
  `peekOutM` off the face over `peekSeconds`, and back in when let go. No firing over the top yet.
- Leaving: Left Ctrl again, a roll, a jump, being knocked down, downed or stunned, or the cover being destroyed.
- Snapshot `ThingView::cover` (`CoverView`): on, low, the way out, which end it is at, peek side and share, the step in,
  and the slide speed.

## Everyone (`CoverTaker::viewToward`)

The AI already fights from cover (fighters.md: a spot behind cover, stepping out to a firing cell and back). Any pawn
standing still beside cover on the side of its fight target is drawn in it the same way as the player: its back to tall
cover, crouched behind low cover; its step out to shoot is the lean. Drawing only: nothing in the sim changes.

## On screen (Unreal, `ASimPawnActor::UpdateMoreMoves`)

Mixamo clips: stepping in is `StandToCover` (low) or Action Adventure `StandToCover` (tall) held at the step's share;
still against tall cover holds its last moment, behind low cover `CoverIdle`; edging along plays the Action Adventure
cover sneaks (tall) or crouched sneaks (low) as fast as the sim slides, with the hips' travel taken out. Leaning out
drops the loop so the usual aiming pose shows. The player's body follows the sim while in cover and sends the keys as
the way to go.
