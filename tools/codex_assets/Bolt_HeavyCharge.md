# Bolt_HeavyCharge (budget 3k tris, 1024 textures, two materials)
Game use: the shot of the **heavy charge blaster** (a big spacer machine-gun that sprays heavy plasma blobs),
drawn flying. A **fat, heavy, unstable plasma blob**: a roughly egg-shaped ball ~0.3 m across of seething
**magenta-to-hot-orange plasma** (white-yellow core, Core: a lumpy white emissive nucleus ~10 cm), with a
turbulent, boiling outer layer (wispy flame-like tongues, bright cells), a **0.8 m** ragged, fiery comet tail
that breaks into a few separate glowing droplets/sparks, and a faint heat-haze shell. Heavier and wilder than the
charge rifle bolt; a different colour family so the two are told apart.
Separate parts: `Body` only (one mesh object holding both materials).

## Projectile rules (this is a projectile seen IN FLIGHT, these override the shared brief where they differ)
The game draws this model flying at 50 to 120 m/s in a realistic tropical daylight AND at night, seen from 2 to
40 m in third person, pointing along its flight. It replaces a plain yellow box tracer and must look much better:
like a hot, bright, filmic tracer / energy bolt from a modern AAA shooter.
- Exactly TWO materials, named exactly `Bolt_HeavyCharge_Core` and `Bolt_HeavyCharge_Glow`.
  - `Bolt_HeavyCharge_Core`: the solid, physical part (the bullet, slug, dart or shell body), normal PBR (BaseColor, Normal,
    ORM; an Emissive map too if part of it is red-hot). Energy bolts with no solid part still get a small Core: the
    dense white-hot nucleus, PBR white with an Emissive map.
  - `Bolt_HeavyCharge_Glow`: everything that is light (the tracer streak, the plasma envelope, the heat haze shell, the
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
