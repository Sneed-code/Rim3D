# Executions: putting someone on the ground to death

sneed 2026-12-24. Rules in `data/defs/Rules/ExecutionRules.json`, code in `ColonySim/Executions.h`, drawing in
`ExecutionSubsystem`, moves made by `tools/executions/`.

## Fixed limits (sneed and the coordinator; never loosen)

- Adults only. Anyone under 18, or whose age isn't known, can never be executed or targeted, by the player or by AI.
- Nothing sexual in any move, clip, line or sound. The long spear move pins the back with a foot; the spear goes in at the
  side of the back, low under the ribs, up through the chest. There is no other way in.
- Previews show clothed bodies. The player's own character never speaks, and no AI executes it.

## Who and when

- Victims: people who are downed or unconscious, or knocked down or stunned with a body part at half its hit points or less. An
  enemy, never a friend, guest or prisoner (prisoners have their own system).
- Player: X beside them. A tap is the quick move, holding it (0.3 s) the long one. Elsewhere X puts down what is held, as before. X
  during the move breaks it off (before the killing blow) and gives the camera back.
- AI: enemies and allies, only with no danger near. Whoever was hurt by the victim nearly always takes the long way, others
  rarely (`aiRevengeSlow`, `aiSlow`). Your own people do it on their own only out of revenge, and not often
  (`aiOwnRevengeChance`; 0 turns it off). Revenge gives +8 mood for 3 days (`TookRevenge`), to player and AI alike.
- A hit that hurts the killer breaks it off; both are free again at once.

## Moves

A weapon gets its set by kind (`kinds`: words in its name, how it is held, how many hands), so new weapons need nothing.

| Kind | Quick | Long |
|---|---|---|
| One-handed blade | kneel, slash the throat | head pulled up by the hair, cut off, held up, tossed |
| Two-handed blade | thrust down through the back | hauled to the knees, head struck off |
| One-handed blunt | one strong sweep to the side of the head | bashed over and over |
| Two-handed blunt | overhead blow on the back of the head | thrown on the back, skull crushed through raised hands |
| Spear, pila, ikwa, polearm | plunged into the back | pinned under a foot, driven slowly up through the chest, pulled out |
| Axe | one chop to the neck | foot on the back, chops until the head is off |
| Two-handed axe, breach axe | two-handed chop | hauled to the knees, one overhead chop |
| Bare hands | neck snapped | kneels on them and punches until they lie still |
| Guns | one shot to the head | rolled over, begs, shot |

A plasma blade glows and burns the cut shut (little blood); the zeus hammer jolts.

## Placement: one rule

The killer's spot is known to be free, so the victim comes to the killer: taken by the wrists or ankles and dragged clear at walking
speed, turned by that pull alone. No body turns or slides by itself and nobody goes through a wall. If there is no room
within `dragMaxM` the order is refused. The killer walks to its place. While it lasts nobody crawls, is carried or rescued.

## Drawing

- Both bodies play one pair of clips to the sim's clock. The weapon and hands follow `ExecutionFit` from the victim's
  joints *as drawn*, for any body and weapon length; the same code runs in the previews.
- No clipping: `unclip::struggle` (Unclip.h): bodies count a little thicker, a thick body lies and kneels higher, a foot set on a back
  stands on top of it, the body steps back while its hands stay on what they hold.
- Shield and off-hand item are put away for the move and come back after it.
- The victim's face shows fear and its voice begs, defies or stays silent, by person (`begs`, `defies`: women, men). Cries are
  wordless and in the voice of its race; women louder on average, each person differently.
- Camera (player's own only): picks the clearest of 48 views, cuts to another if something gets in the way. `Execution.Camera 0` turns it off.

## Changing a move

Edit `tools/executions/moves.py`, then `python3 tools/executions/export.py`, `python3 tools/executions/check.py` (clipping, all body
sizes) and `blender -b -P tools/executions/film.py -- <Move> <folder>`. Last, `export.py` under Blender writes the clips.
All takes are captured motion (CMU, Mixamo, our own video mocap) cut together; hands and feet are placed on top.
