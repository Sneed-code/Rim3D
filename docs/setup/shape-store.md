# Only what a change touches is made again (bodies, clothes, stumps, hair)

sneed 2027-01-02: "if we do just breasts only it only touches breasts, not the whole body". This is how the steps
`creator-bodies`, `garments-fit`, `stumps-fit`, `hair-grow` and `hair-life` do that. Rule for all of it: **redo when in doubt**.
A kept result is used only when everything it was made from is the same today; damaged, unclear or new means it is made again.

## Kept shapes: `tools/makehuman/shape_store.py`

Each slider, race or build of a base is one Blender run that answers where every point lies with that shape on. The runs share
nothing, so each answer is kept with a record written by the run itself (`fit_trace.py`):

- the settings it asked for (not those it never looked at), and any setting at all when it walked through all of them;
- every file it read, every file it looked for and didn't find, every folder it listed (by content, not by date);
- the functions of our Python that ran, by what they say (a comment, or a function that never ran, changes nothing);
- the environment variables those functions read, Blender's and MakeHuman's own version.

They lie in `Rim3D-artcache/_shapes`, one store for all copies of the game on the PC. `RIM3D_SHAPES=<folder>` puts it elsewhere,
`RIM3D_SHAPES=off` turns it off. Six answers per shape are kept, those nobody used for 45 days go by themselves.
The log says what happened: `shapes of CreatorFemale: 120 used again, 1 built: 1 for setting macro (BreastsLarge)`.

Raise `VERSION` in `shape_store.py` to forget everything.

## Finished sums: `tools/makehuman/mh_work.py`

After the shapes, all clothes are put together in one Blender run. Its slow parts are kept per garment (and per shape where
one sum is one shape): lifting cloth off the big bodies in every pose, moving it at bent joints, lifting the near level off
the rounder skin, giving skin back where cloth hangs open. Each of these gets all its numbers handed to it, so its name is a
fingerprint of exactly those numbers, the Python files that do it, numpy and Blender. Loading, moving the shapes onto the clothes
and writing the files is done every time.

A new shared helper that one of these sums calls must be in that sum's list of files (`SUM_FILES`).

Two things keep a change where it is made: a spot of cloth over the line between two faces of skin always takes the same one of them,
and a shape only counts for the near level's net where it moves the skin (`MOVED` in `mh_smooth.py`). Without them a bigger
breast moved the trousers by a millionth of a millimetre, and every garment was done again.

## Hair

- `hair-grow` keys each style on the part of the body it was grown on (head, to the waist, to the hips, whole), the collision
  shapes if it moves, its own settings and the functions that ran for it. A style that asks for skin below its part stops and
  takes more of the body (`grow_hair.UpperSkin`). A change to the braid code grows only braids.
- `hair-life` used to key on the body's whole file, which is another file after any change, so every style was done again after
  every body change. Now: the body from the hips up, the cast of people it is measured on, the grown file, the functions that ran.
- Sliders and races don't change the plain body, so they regrow nothing.

## What can't be split, and why

- **Kept per garment inside one shape:** tops are stretched to the highest waistband among all clothes, so a garment's shape depends
  on the others. One shape of one base is the smallest safe piece.
- **The near level of a garment the changed shape moves:** where its net is made finer depends on all its shapes together.
- **`kin-parts` and `kin-art`:** ears, tails and fur follow the body's own shapes, and the slow half, `kin-art`, runs in Unreal: it empties
  the kin's folder and reads every mesh again. Skipping the meshes whose files are the same would save about an hour after most body
  changes, but needs changed Unreal code and a trial on the PC, so it is not in here.
- **`makehuman-bodies`:** a body is one file with all shapes in it, and Unreal reads it whole. One changed shape is a new file.
- **Moving old hair to a changed scalp** isn't done: after the above nothing regrows for sliders, and for a changed plain head it
  couldn't be shown to look the same.

## Checks

`tools/tests/test_shape_store.py`, `test_mh_work.py`, `test_hair_keys.py`. What was compared with full runs: `docs/status/dptve9.md`.
