# Neon proc-gen rules (3divcl, 2026-12-21)

sneed: "try neon to do proc (with scanned patterns) for everything". Neon (agy, gemini-4-neon-high) now runs in the
cloud container (signed in to sneed's AI Pro; see memory neon-cloud-3divcl). Branch = btlxe6 (terrain rules) + gklgn0
(Thalassa citygen) merged. NO PR until the PC test line is clear.

Each system is a standalone `colony::<system>` C++20 module + rules JSON + doctest tests + Blender preview, in
`tools/procgen/<system>/` (the tribalvillage layout). Not yet wired into the sim; each `code/integration.md` says how.

| System | Neon passes | Tests | Notes |
| --- | --- | --- | --- |
| forests (jungle, mangrove, bamboo, cloud forest, gaps, edges) | 1 | 6/6 | PASS2.md queued |
| ruins (10 types + tenement shells; crash trenches, wrecks, battlefields; old MapFeatures style kept) | 2 (finishing) | 10/10 | textured previews |
| caves (worm tunnels, karst, cenotes, sea/river caves, mines, quarries) | 2 (finishing) | 9/9 | textured interior previews |
| interiors (20 building types, room grammar, wealth/state, clutter) | 1 | 7/7 | PASS2.md queued |
| highways (diamond, parclo, trumpet, stacked, ringway; reuses CT_20/CT_21 pieces; under-deck market) | 1 | 6/6 | PASS2.md queued |
| part kits (gun + vehicle variants from part slots, sockets, stat mods) | 1 | 8/8 | part meshes still to model (NEW_PIECES.md) |

Neon quota: 5-hour window ~4 job-passes; weekly limit shared with the city thread.

Neon weekly quota hit 14% on 12-21 (10% kept for the city thread): forests/interiors/highways pass 2 wait for the
weekly reset (12-26 23:37 UTC). Next: wire the modules into the sim (each code/integration.md) and the Unreal side.
