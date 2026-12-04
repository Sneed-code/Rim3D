# THIS ASSET IS A VISUAL EFFECT, NOT A 3D MODEL (sneed 2026-12-04: "im not seeing good special effects in ue5 yet,
# like sparks, fire, lightning ... get sol 6.2 high to make 5 of these")
Ignore points 1 to 6 of "Must deliver" above (no GLB, no PBR maps, no UVs, no studio previews) and the axis rules;
the quality bar still applies, harder. You make **flipbook textures**: a sheet of frames the game plays on camera-facing
sprites (and for some, a texture laid on a mesh). The game already has good fire, smoke and explosions; these fill the
gaps. They must look like a **modern AAA game's VFX** (think high-end sci-fi shooters): crisp hot cores, soft falloff,
realistic motion blur, rich variation, NO cartoon shapes, NO hard sprite edges, NO visible repetition.

## How to make it
Simulate and render it yourself: Blender 5.x in background mode (Cycles with motion blur, emission shaders, particle
systems, geometry nodes, curves) and/or Python (numpy, Pillow, scipy if present) for procedural noise, physics and
compositing. Keep every script in the folder so it can be remade. Render frames on a **pure black background**,
straight to linear-ish colour, then pack them.

## Must deliver
1. `T_<Name>_Flipbook.png`: **4096 x 4096, 8 x 8 = 64 frames of 512 x 512**, frame 0 at top-left, row by row. RGBA
   8-bit: **RGB = the light it gives, already multiplied by its alpha** (black where nothing is, so the game can add it
   on top of the scene), **A = its coverage/opacity** (for the parts that should darken or hide the scene, like smoke or
   molten slag; for pure light A may equal its brightness). Keep the effect inside each frame with a 16 px empty margin
   (nothing may touch a frame's edge) and centred where the brief says. Brightest cores may clip to white; the colour
   must survive in the falloff.
2. Any extra textures the brief asks for, same rules.
3. `preview_anim.gif`: the flipbook playing at the brief's fps, twice: over black, and over a plain mid-grey daylight
   ground/steel test scene (composited additively/with alpha as the game will), 512 px, looped.
4. `contact_sheet.jpg`: the whole sheet small, 6 chosen frames large, and the over-scene composite; max 2400 px wide.
5. `README.md`: frames, fps, one-shot or loop, the size it should be drawn in the world (metres), the pivot/centre in
   the frame, blend mode (additive, or alpha-blend with premultiplied light), any extra textures and how to use them.
Look at your own frames as a picky VFX lead and do at least one improvement pass (silhouette variety, timing,
falloff, colour temperature over time, no frame-to-frame popping, the loop seam if it loops).

# FX_MagneticField (fps 30, loopable)
Use: the **remnant seraph's magnetic field** (it projects a field around itself; shots bend and slow, metal debris is
pulled) and later shield bubbles. Deliver:
1. `T_<Name>_Flipbook.png` (the standard 8 x 8 sheet, loop): a **sphere of magnetic field seen face-on**: curved **field
   lines** looping from top to bottom pole like iron filings round a magnet, drawn as thin bright cyan-violet lines that
   flow along their paths (energy pulses travelling pole to pole), a faint hexagonal interference shimmer on the
   sphere's surface strongest at the rim (fresnel-like), small arcs crackling at the rim now and then, a soft pale glow;
   the sphere centred, 90% of the frame wide. Must loop seamlessly.
2. `T_<Name>_Surface.png` (2048 x 1024, seamless in U, poles at top and bottom, an equirectangular map): the same field
   lines and hex shimmer as a **texture for a sphere mesh** (RGB light, A coverage); the game scrolls it.
3. `T_<Name>_Ripple.png` (2048 x 2048, 4 x 4 = 16 frames of 512, fps 30, one-shot): an **impact ripple** where a bullet
   hits the field: a bright point with rings of hex shimmer spreading out and fading.
World size: the sphere is 4 m across round the 1.3 m machine.
