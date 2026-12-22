# Realistic atmospheric entry by rules (2026-12-21)

Re-entry redone as one rule for every shape and size (sneed 2026-12-21: "the atmosphere entry is just a basic low poly
fire thing ... trailing fumes are the same ... this has to be a rule too - that can be applied to other stuff of all
shapes and sizes"; sim header, Unreal, data, art step `fight-materials`; `docs/design/entry-fx.md`). New
`colony::entry` rules (`EntryHeat.h`: exponential air, Sutton-Graves nose heating, radiative-equilibrium skin, Billig bow
shock; numbers in `Rules/EntryRules.json`) and `UEntryFxSubsystem`, which draws them on any static or skeletal mesh: a
**plasma sheath shaped to the body's own hull** (its mesh pushed off by the shock standoff and streamed into a ragged
wake, `M_EntrySheath`), **the hull glowing at its temperature** (overlay `M_EntryHullHeat`, lags so pods still glow and
smoke lower down), an **ionised ribbon trail** (`M_EntryTrail`) and **smoke laid by distance flown** with the game's
photographed smoke (`AddEntrySmoke`), sparks and light by size. The crash landing film uses it for pods and chunks
(`Landings` `entry.rules`, `speedMps`, `debrisSpeedMps`); the old shells and Niagara fire box are only the fallback.
Cloud previews: `tools/entry_preview/`. **Never pictured in Unreal yet: the first PC capture sets the brightness
(`EntryRules.json` `look`, cvar `Entry.Bright`).**
