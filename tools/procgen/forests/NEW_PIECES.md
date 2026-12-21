# New Pieces & Meshes to Model Later (`colony::forest`)

Existing game meshes (`data/defs/Things/Plants.json`, `assets/terrain_props.json`, `assets/tree_art.json`), CC0 Poly Haven scans (`polyhaven_index.json`), and already-downloaded Quixel Megascans (`megascans_catalogue.json`) cover **65 of 78** forest dressing prop kinds (**83%**) and **4 of 8** new sim plants (`Plant_Alocasia`, `Plant_Fern`, `Plant_Chokevine`, `Plant_SwampReed`).

Only the **17 specialized tropical meshes** below need modelling or kit-assembly later. All origins are bottom-centre (`B`), Z up, facing `-Y`, in Blender metres. Bark and leaf atlases are already mapped in `out/data/forest_textures.json`.

---

## 1. New Sim Plant Tree Meshes (4 species × 2 variants = 8 meshes)

| Mesh Name | Size (X × Y × Z m) | Bark / Leaf Source (`forest_textures.json`) | 1-Line Look Brief |
|---|---:|---|---|
| `SM_Forest_TreeKapok_A/B` | `10.4 × 10.4 × 17.5` | `bark_platanus`, `fever_tree_bark` + `LeafSet004`/`qgokG2` | Towering rainforest emergent with pale columnar trunk, flared lower trunk base, wide spreading flat-topped umbrella crown rising cleanly above the teak canopy. |
| `SM_Forest_TreeMangrove_A/B` | `4.2 × 4.2 × 5.6` | `bark_willow`, `Bark013` + `LeafSet024` | Low multi-stemmed brackish mangrove with glossy elliptical dark-green foliage and root-collar forks ready for cosmetic stilt arches. |
| `SM_Forest_TreeCloudLaurel_A/B` | `4.6 × 4.6 × 6.4` | `Bark013` (mossy), `trident_maple_bark` + `LeafSet029` | Wind-gnarled montane cloud-forest broadleaf with twisted moss-coated boughs and dense dark-jade crown. |
| `SM_Forest_TreeFern_A/B` | `2.7 × 2.7 × 3.2` | `bark_brown_01` + Megascans `pjAh72`/`pjAhO2`/`pjAj12` | Dark fibrous-trunked tropical tree fern topped by a starburst crown of arching 1.4 m pinnate fronds. |

---

## 2. New Forest Dressing Props (13 pieces in `out/data/forest_props.json`)

| Prop Kind (`forest_props.json`) | Group | Size (X × Y × Z m) | Look & Material Brief |
|---|---|---:|---|
| `Forest_ButtressFlange_A` | `buttress_root` | `0.36 × 2.20 × 2.60` | Tall plank-like tropical buttress root fin sweeping outward from emergent kapok/teak trunks into the soil, moss-stained at base (`bark_platanus`). |
| `Forest_MangroveArch_A` | `mangrove_root` | `0.22 × 1.35 × 1.45` | Curved arching prop-root stilt descending from mangrove trunk into tidal mud/shallows, dark wet bark with algal waterline (`bark_willow`). |
| `Forest_MangrovePneumatophore_A` | `mangrove_root` | `0.55 × 0.55 × 0.38` | Cluster of 5–7 upright pencil-like breathing roots poking through coastal mudflats around mangroves. |
| `Forest_HollowStump_A` | `tree_stump` | `2.10 × 1.95 × 1.65` | Torn, moss-draped treefall root-plate & jagged splintered giant stump marking the origin of a rainforest treefall gap. |
| `Forest_LianaHang_A` | `liana_vine` | `0.16 × 0.16 × 4.50` | Twisted woody liana rope hanging nearly vertically from emergent/canopy boughs with sparse aerial leaves (`tfwoxsh`/`tfxmioh` vine atlas). |
| `Forest_LianaLoop_A` | `liana_vine` | `0.20 × 3.60 × 2.20` | Catenary draped woody liana swag looping between canopy branches, bark-wrapped with small epiphyte moss tufts. |
| `Forest_Bromeliad_A` | `epiphyte` | `0.62 × 0.62 × 0.48` | Tank bromeliad rosette with recurved lime-green strap leaves and crimson-orange central bract, perched on damp trunks. |
| `Forest_BirdNestFern_A` | `epiphyte` | `0.85 × 0.85 × 0.65` | Large epiphytic *Asplenium* funnel rosette of glossy bright-green wavy fronds gripping upper bark forks. |
| `Forest_OrchidClump_A` | `epiphyte` | `0.42 × 0.42 × 0.40` | Cloud-forest epiphytic orchid cluster with aerial roots, fleshy leaves, and small pale-amber flower spray. |
| `Forest_BracketFungi_A` | `bracket_fungi` | `0.36 × 0.24 × 0.28` | Tiered cluster of 4–6 overlapping cream-and-ochre shelf polypores growing horizontally off damp lower trunks. |
| `Forest_BracketFungi_B` | `bracket_fungi` | `0.44 × 0.30 × 0.16` | Large varnished mahogany-rimmed *Ganoderma* bracket conk protruding from old-growth bark or fallen logs. |
| `Forest_LogMushrooms_A` | `bracket_fungi` | `0.32 × 0.32 × 0.18` | Small cluster of 6–10 pale-capped saprophytic forest mushrooms sprouting along the top ridge of rotting fallen logs. |
| `Forest_LichenCrust_A` | `bracket_fungi` | `0.40 × 0.14 × 0.65` | Draped pale-sage bearded lichen (*Usnea*) hanging off gnarled montane cloud-forest trunks and branches. |

---

## 3. Procedural Texture Note

**Zero procedural textures are required.** All 45 forest floor surface layers across the 6 `variantGroups`, all 24 tree bark scans, and all 21 foliage/vine/litter atlases in `out/data/forest_textures.json` use verified photo-scanned CC0 Poly Haven, CC0 ambientCG, or already-downloaded Quixel Megascans assets.
