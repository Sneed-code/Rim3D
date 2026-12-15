# PokerTableNeon

Photorealistic, game-ready colonial frontier poker table asset for **Rim3D** (Unreal Engine 5.8).  
Original design with lived-in rec-room wear: worn emerald woven felt with an organic spilled-drink stain and charred cigarette burn, stitched and creased aged saddle-leather armrest, satin mahogany/teak rail with a mitered honey-maple inlay strip, chipped outer edges and a sticky glass ring, recessed brushed stainless steel cup holders, recessed 4-slot hardwood chip trays, turned/tapered hardwood legs with an arched X-stretcher and aged brass feet, and a poker hand in progress (simple-pip face-up community cards with no letters, face-down hole hands, layered deck, 112 clay poker chips with edge spots including leaning stacks and tray chips, turned ivory/brass dealer button, cut-crystal whisky tumbler with amber liquid and ice cube, and an octagonal gunmetal ashtray with ash mound and cigarette stub).

---

## Asset Summary

- **Asset Name:** `PokerTableNeon`
- **Deliverable Mesh:** `PokerTableNeon.glb` (glTF 2.0 binary, textures embedded, Blender default `+Y` up export)
- **Final Size (metres, X × Y × Z):** `1.800 m × 1.800 m × 0.8425 m`
  - Footprint: `1.800 m × 1.800 m` (fits 2×2 1 m footprint cells)
  - Playing felt height: `0.770 m` (within `0.76–0.78 m` spec)
  - Padded leather armrest crest: `0.809 m`
  - Top of whisky tumbler rim: `0.8425 m`
  - Floor contact: `Z = 0.0000 m`
- **Triangle Count:** `49,488` triangles (`26,964` polygons, `0` n-gons; budget: `60,000` triangles)
- **UVs:** Clean, strictly non-overlapping `UV0` across all 3 materials (`U ∈ [0.010, 0.989]`, `V ∈ [0.010, 0.984]`)
- **Transforms:** Applied (`location = (0, 0, 0)`, `rotation = (0, 0, 0)`, `scale = (1, 1, 1)`)

---

## Parts and Pivots

| Object Name | Pivot (Blender World Space) | Description |
| :--- | :--- | :--- |
| `Body` | `(0.0, 0.0, 0.0)` | Complete static poker table assembly (rail, inlaid strip, recessed cup holders & chip trays, felt, padded leather armrest, paneled underside apron & cross-bearers, turned legs, X-stretcher, brass hardware/feet, and all tabletop game props). No separate moving parts per brief. |

---

## Axis Convention

- **Authoring / Blender Scene (`PokerTableNeon_scene.blend`):** Building / large-prop convention — `+Z` up, footprint centred on the origin `(0, 0, 0)`, bottom of rubber leveling feet resting cleanly at `Z = 0.0`, front (primary colonist seat) facing `-Y`.
- **Exported GLB (`PokerTableNeon.glb`):** Exported via Blender 5.3's glTF 2.0 exporter with default settings (`export_yup=True`, writing standard glTF `+Y` up, metres, tangents & normals included, all PBR textures embedded).

---

## Materials & Textures (3 Materials, 2048×2048 PBR)

All BaseColor maps are strictly unlit sRGB albedo (no baked lighting, shadows, or AO). Normal maps are OpenGL (`+Y` up). ORM maps pack Cycles-baked geometric Ambient Occlusion (`R`), Roughness (`G`), and Metallic (`B`).

1. **`M_PokerTable_WoodMetal`** (Mahogany rail, maple inlay strip, paneled apron, cross-bearers, turned legs, X-stretcher, recessed chip trays, stainless steel cup holders, rubber coasters, aged brass ferrules/hardware)
   - `PokerTableNeon_WoodMetal_BaseColor.png` — 2048×2048, sRGB
   - `PokerTableNeon_WoodMetal_Normal.png` — 2048×2048, Non-Color (OpenGL +Y)
   - `PokerTableNeon_WoodMetal_ORM.png` — 2048×2048, Non-Color (`R=AO`, `G=Roughness`, `B=Metallic`)

2. **`M_PokerTable_FeltLeather`** (Deep green woven baize felt playing field with betting border, stain & cigarette burn; padded 8-segment stitched & creased leather armrest with piped inner welt)
   - `PokerTableNeon_FeltLeather_BaseColor.png` — 2048×2048, sRGB
   - `PokerTableNeon_FeltLeather_Normal.png` — 2048×2048, Non-Color (OpenGL +Y)
   - `PokerTableNeon_FeltLeather_ORM.png` — 2048×2048, Non-Color (`R=AO`, `G=Roughness`, `B=Metallic`)

3. **`M_PokerTable_Props`** (5 face-up simple-pip playing cards, 10 face-down cards, layered dealer deck, 112 individual clay poker chips in 5 colors with edge spots, ivory/brass dealer button, cut-crystal whisky tumbler with amber whisky & ice cube, gunmetal ashtray with ash mound & cigarette stub)
   - `PokerTableNeon_Props_BaseColor.png` — 2048×2048, sRGB
   - `PokerTableNeon_Props_Normal.png` — 2048×2048, Non-Color (OpenGL +Y)
   - `PokerTableNeon_Props_ORM.png` — 2048×2048, Non-Color (`R=AO`, `G=Roughness`, `B=Metallic`)

---

## Previews & Media (Rendered from Re-Imported GLB)

- `preview_front.png` (1600×1200) — Front elevation (`-Y`)
- `preview_side.png` (1600×1200) — Side elevation (`+X`)
- `preview_34.png` (1600×1200) — Three-quarter hero view
- `preview_close.png` (1600×1200) — Detail close-up of tabletop game, felt wear, stitched leather, maple inlay, ashtray, and whisky tumbler
- `preview_scale.png` (1600×1200) — Scale check beside a 1.80 m grey human silhouette
- `contact_sheet.jpg` (2400×1200, JPEG quality 85) — 2×3 summary grid
- `preview_anim.gif` (720×540, 36 frames) — Smooth 360° studio turntable

---

## Reproducible Build Pipeline

All build scripts are included in this folder:

```powershell
$blender = "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe"
& $blender -b --factory-startup -P build_poker_table.py
python generate_textures.py
& $blender -b --factory-startup -P assemble_and_export.py
& $blender -b --factory-startup -P render_previews.py
python make_contact_and_gif.py
```

---

## Self-Critique Improvement Pass

After inspecting the first full render set, a targeted art-direction refinement pass was completed:
- Refined mahogany wood normal relief and edge nicks from overly corrugated/pillowy bumps to silky satin-varnished hardwood with crisp micro-pores and small chipped-lacquer dings.
- Upgraded the whisky tumbler from a dull grey metallic appearance to a glossy dielectric cut-crystal glass rim with warm amber-bourbon refraction behind the lower flutes, raising the amber liquid surface and ice cube for clear visibility.
- Doubled the leather armrest pebble grain frequency with softer height relief so it reads as fine upholstered saddle leather up close rather than coarse pebbled texture.
- Replaced the overly uniform circular felt drink stain with an organic, multi-frequency feathered spill blotch.
- Slimmed and weathered the 8 brass rail miter brackets from chunky bright blocks into flush aged-brass plates, and deepened card pip ink / satin linen roughness for clean legibility under grazing studio light.
- Reframed `preview_close.png` and `preview_top.png` to showcase every signature tabletop detail.

---

## Unfinished / Known Notes

- None. All geometry, non-overlapping UVs, 2048×2048 PBR texture maps, Cycles-baked geometric AO, embedded GLB export, studio previews from the re-imported GLB, turntable GIF, and contact sheet are complete.
