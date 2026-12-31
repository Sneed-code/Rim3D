# qimiaf: faces of their own for the animal races, wing colours (2026-12-25)

Branch `claude/project-thread-qimiaf` on `mks6fz-more`; no PR until the line is clear. Design: `docs/design/kin.md` "Faces of their own",
`docs/design/harpies.md` "Feathers and hair".

- **16 face sliders** for panther-, wolf-, fox-kin (14 for lizard-kin, both faces, and Serpentrix), in both character screens; people met get mixes.
  Not goblins (sneed). Harpies and Buteos have human faces and use the human sliders.
- **Feathers mostly follow the hair**, some have their own colours; five new markings (pointed bars, pale edges, mottled, eye marks, dark shoulders).
- **Serpentrix wings and the lizard-kin frill** keep to the skin's hue.
- Wing shape, folding and flight untouched. Wings already grow with the body's height.
- **Shared code touched**: `mh_kin.py` (Look shapes, worn things follow them), `tools/kin/build_parts.py`, `scalp_follow.py`; lids are
  multiplied by `KinLidReach` in `PawnActor.cpp`; wing primitive data 18 to 22 are taken.

Checked in the cloud: `uecheck.py`, `check_defs.py`, Blender with the real art scripts. No sim or data file changed. **Never compiled in Unreal.**
On the PC: art steps creator-bodies, garments-fit, stumps-fit, kin-parts, kin-art, harpy-art again. Smokes: creator, rest.
