# Thalassa · build 1

Open the [city](previews/city.png), [six aerials](previews/tiles_side_by_side.jpg), [concept pairs](previews/concept_vs_render.jpg) and [edit proof](previews/edit_proof.jpg).
The [owner guide](DESIGN.md) explains how to ask for a change and preserve an approved district.

* C++20 generator and CLI, editable survey, rule tables, three example edits and a resolved Palatine lock.
* Seed 6650 resolves 3,522 plots, 428 local streets, 50 routes, 52 landmarks, seven Lattice towers and 17,683 light anchors.
* All [25 tile exports](tiles) are supplied. The three playable tiles include 619 structures counting services.
* The [remaining library](jobs/README.md) has 116 unique meshes in 19 ordered batches. Existing UR, SR and six CT assignments remain separate.

| Tile | Structures | Lamp and sign anchors | Layout time |
|---|---:|---:|---:|
| B3 | 199 | 1,043 | 13.66 ms |
| C3 | 186 | 1,203 | 11.06 ms |
| C4 | 234 | 1,138 | 11.90 ms |

[Timed run](build/timings) on the shared CPU after loading the files. All 25 layouts took 225 ms combined, excluding export and lazy mesh expansion. Slowest tile took 16.70 ms.
GCC 13 and Clang 18 compiled with fatal warnings, exceptions and RTTI off. [All 25 outputs matched byte for byte](build/clang/byte_checks). MSVC was unavailable.
[Tests](code/tests.cpp) cover stable neighbours, ordered edits, district and tile snapshots after changes, seams, oriented footprints, curb paths, ramp heights, the 300 limit and damage replay.
The CLI proof changes one address. With seed 9001 and zero Harbourside fill, 207 C4 plots and 38 streets stay identical until unlock.

[Commons Square](previews/B3_street.png), [the spire entrance](previews/C3_street.png) and [the trading lane](previews/C4_street.png) show the pedestrian scale.
[The Night Market](previews/market.png) uses real ShopRow fronts and UR counters. Cycles reads the JSON into fresh scenes and instances the kit library.
The plates use stand-ins for commissioned pieces, grouped facade shaders at distance and an unpopulated street. See the [five comparisons and remaining differences](critique.md).
The layout and block recipes are ready for host integration. The Unreal renderer, gameplay services and lighting budgets are design targets and have not been profiled in UE 5.8.
Next, resolve the preset interiors and new meshes, test pedestrian routes after collision, then profile streaming, power loss and damage at the wet market.
