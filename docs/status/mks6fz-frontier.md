# Pack "frontier" (12-27), on mks6fz-wilds

The pack after wilds; at most about eight parts, then it is closed.

- **amxbhh f0837275c**: chain lightning and flight spells (docs/status/amxbhh.md). PC file amxbhh/Spell_Sounds_3.tar.gz into Rim3D_Codex\_backlog, then art step astra-gun-sounds.
  `spells` has three new phases that only record. The action bar has 17 slots (keys ' and Backspace). Joined by hand: KeyBindings.h (both slots before CallMount), pc_files.txt.
- **fkwbfi 20b65e33b**: the great temple, chapter 6 (docs/status/fkwbfi.md). Unzip fkwbfi/temple_raw.zip (158 MB) into assets/raw, then temple-kit-models and temple-kit-art.
  Joined with the wild fire kit: each bowl's flame has a number of its own (FireSubsystem.cpp), else all bowls would share one flame. Smokes `temple` (new, never on the PC) `aboard fire devtravel`.
- Coming: first person gun view (yvjma9; Caps Lock is for it, the powers window gets another key).

- **Smokes to add by hand:** `spells temple aboard fire devtravel`.
