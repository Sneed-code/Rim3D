# Shell_Thump (budget 2.5k tris, 1024 textures, two materials)
Game use: the shell of the **thump cannon**, the weapon of the remnant borer (a Remnant machine that lobs heavy
concussion shells to smash walls), drawn flying in a short arc. Solid part: a **squat, heavy concussion shell
~0.28 m long, 0.11 m across**: a blunt rounded nose of dark machined steel with a ring of small impact sensor
pins, a fat body in faded Remnant gunmetal with a single **hazard-orange band** and stencil-like geometric marks
(no text), a ribbed tail ring with four short stabiliser fins, a **glowing ochre-orange rocket-assist port** at the
base (Core emissive). Glow: a short **0.7 m** thick orange exhaust flare with a white-yellow centre, tapering and
reddening, plus a faint smoky-orange haze ribbon.
Separate parts: `Body` only (one mesh object holding both materials).

## Projectile rules (this is a projectile seen IN FLIGHT, these override the shared brief where they differ)
The game draws this model flying at 50 to 120 m/s in a realistic tropical daylight AND at night, seen from 2 to
40 m in third person, pointing along its flight. It replaces a plain yellow box tracer and must look much better:
like a hot, bright, filmic tracer / energy bolt from a modern AAA shooter.
- Exactly TWO materials, named exactly `Shell_Thump_Core` and `Shell_Thump_Glow`.
  - `Shell_Thump_Core`: the solid, physical part (the bullet, slug, dart or shell body), normal PBR (BaseColor, Normal,
    ORM; an Emissive map too if part of it is red-hot). Energy bolts with no solid part still get a small Core: the
    dense white-hot nucleus, PBR white with an Emissive map.
  - `Shell_Thump_Glow`: everything that is light (the tracer streak, the plasma envelope, the heat haze shell, the
    lightning, the sparks). The game draws this material UNLIT and ADDITIVE (black = invisible, brighter = more
    light, two-sided). So its BaseColor is pure black and ALL of its look is in its **Emissive map** (RGB, sRGB):
    the glow colour AND its brightness falloff (white-hot centre -> saturated colour -> dark -> black at every
    edge and at the tail end, so nothing has a hard visible border). Paint soft gradients, flicker/streak noise
    and fine filaments into it; 1024x512 or 1024x1024 is enough for Glow.
  - Build the glow as several **crossed ribbon planes** along the flight axis (at least 3, at 0, 60 and 120 degrees
    round X) plus a few nested tapered spindle shells, so it reads as a volume from every angle, not a flat card.
- Axis: flight along **+X**: the very front tip of the projectile (or of its glow) at the origin (0,0,0), the
  streak and everything else trailing towards **-X**, +Z up. Units metres.
- Give the README the length of the solid part, the length of the whole glow, and the colour of the glow (RGB).
- Previews: render each preview TWICE, once in the normal grey studio and once on a near-black background with the
  Glow material shown as pure emission (strength so the core clips to white); name the second set
  `preview_*_dark.png`. The contact sheet shows the three-quarter and close views of both sets plus the scale view.
- Triangle budget is small (the game may draw a few hundred at once); spend it on the silhouette of the solid part
  and enough ribbons for the glow.
