# The Ordo Historia: a scene, the quest that opens talents, data pads (2026-12-24)

sneed 2026-12-24: the quest after investigating the ship opens the talents and gives the first point even at level 1; the player
finds the Ordo Historia in the wreck and a scene plays that can be skipped; data pads to read on the ship. On top of
`mks6fz-progress`. Built and tested in the cloud, **never compiled in Unreal**. No PR until the line is clear.
Design: `docs/design/scenes.md`, `story.md`, `talents.md`, `explore-sites.md`.

- **Standing**: the player's character never speaks; a woman narrator says her thoughts. A gynoid with a character of her own.
- Sim: story chapter 3 `Story_OrdoHistoria` (the cold deck is now 4), step goal `Use`, `uses` of a site, `HandsOnKind::Use`, event
  `SiteThingUsed`, `talentPoints`, talents shut until the story opens them, `Film.h` (scenes read from data). Saves go on: an
  older one gets the machine in its wreck and the new chapter next.
- Unreal: `UFilmSubsystem` (new), and checks for `IsFilming` in the overseer, protagonist and fly cameras; talents page shows "Not yet".
- Models: `tools/story/`. **Before the PC test** unpack `9fzws3/ordo-models.tar.gz` (project files) into `Rim3D_Codex`; art steps
  codex-models and codex-art make the rest. Six new sounds are in Git (`Scene_*`), the sound step picks them up.
- Smokes: quests load. Look at: `Scene.Play OrdoHistoria` from start to end; does her moving copy stand exactly where the still one
  was; arms against the chair's arms; the camera near walls; hold Space; Esc in the middle; her hair from 5 m (thin threads may shimmer; the fallback mesh must not be bald); a save made just after.
- Voices: each line can name a sound with `voice`.
