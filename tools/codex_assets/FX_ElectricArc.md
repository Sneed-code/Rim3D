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

# FX_ElectricArc (fps 30, loopable 64 frames)
Use: **electricity and lightning** at small and medium scale: EMP hits, a machine shorting out and its exposed cables
arcing, the seraph's magnetic field crackling, power conduits zapping, stun weapons. **Branching electric arcs**: 2 to 4
main jagged bolts at a time jumping between the frame's left middle and right middle (where the game anchors the two
ends), with forked side branches, each bolt alive for 2 to 4 frames then re-striking in a new random path, a
**searing blue-white core** with a violet-blue glow falloff and faint ionised haze, flickering brightness, tiny sparks
spitting where bolts touch the ends. Arcs must look like real high-voltage discharge (fractal, sharp kinks, thin hot
core, wide soft glow), never like zig-zag cartoon lightning. It must loop (frame 63 flows into 0).
World size: the bolts span the frame width, which the game stretches between two points 0.3 to 3 m apart.
Extra: `T_<Name>_Strike.png` (4096 x 4096, 4 x 4 = 16 frames of 1024 x 1024, fps 30, one-shot): one big **lightning
strike** from the top edge (centre) to the bottom (centre): a main channel with branches, a blinding first frame, the
channel re-strokes 2 to 3 times (bright, dim, bright) and fades with a glowing afterimage; a blue-white flash. For
lightning from storms and big discharges (the game stretches it to 30 m tall).
