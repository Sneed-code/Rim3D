# TitleShipInterior (budget 450k tris, textures 4096, up to 6 materials)

STYLE OVERRIDE: ignore the shared brief's "used, worn, tropical frontier" look for this asset. This is the
observation lounge of a GLITTERWORLD starship (a rich, high-tech world in the year 6650), seen on the game's
TITLE SCREEN behind the menu. Pristine, luxurious, beautifully lit, believable: think the best sci-fi film
sets (calm luxury yacht meets real spacecraft engineering). Soft white and warm-grey composite panels,
brushed titanium and dark gunmetal trim, a little warm wood or leather accent, thin glowing light lines,
satin and glossy surfaces with real roughness variation (fingerprint-free but not plastic). Original design,
no logos, no real words; screens may show invented glyph-like interface text.

## What it is
A room shell with everything built in, which the camera sits INSIDE. Real ship features: a wall of
structural ribs and bevelled panels with recessed seams, a panoramic viewport with a deep, thick, chamfered
armoured reveal (rounded corners, bolted pressure frame, a slim cyan or warm light line round the inside of
the reveal), wall consoles and terminals with layered holographic-style screens (star charts, an orbit plot
of a planet, ship systems schematics, life support graphs: drawn by you as emissive textures), a captain's
or pilot's seat and console at one side, handholds, vents, a ceiling with cove lighting and light panels,
floor with inset light strips and a subtle grille path, a pressure door or hatch outline on a side wall,
cable trays and conduits neatly behind grilles, a small indoor plant or two in a sleek planter, a drink or
data slate left on a console. Lots of believable detail at 1 to 10 m viewing distance.

## Exact frame (Blender metres, +Z up). The game places it by these numbers, so keep them exact.
- The whole model's bounding box is exactly X -4.5..+4.5, Y -4.0..+4.0, Z 0..3.4 (outer shell; add a thin
  outer skin box if needed so these are the extremes). The room is closed on every side (it is lit by ray
  traced global illumination, so it must be sealed), except the viewport opening.
- Walking floor surface at z = 0.10.
- The viewport is in the wall facing +X. Its inner wall face is at x = +4.0, the wall is 0.5 m thick
  (to x = +4.5). The clear opening goes right through the wall: y from -2.7 to +1.5 (4.2 m wide), z from
  0.80 to 2.70 (1.9 m tall), corner radius about 0.35. Leave it OPEN: no glass (the game draws space,
  the planet and floating wreckage through it). Nothing may stick into the opening.
- THE GAME CAMERA: at (-3.2, 0.0, 1.48), looking along +X, pitched 1.5 degrees down, horizontal field of
  view 55 degrees (sensor fit horizontal), 16:9. Everything inside that view is what the player sees; put
  the detail there (the window wall, the floor in front of it, the ceiling's front part, the console areas
  either side of the viewport, the last metre of each side wall). Areas behind the camera can be simple.
- A character stands at (0.3, -0.9, 0.10), 1.75 m tall, facing the camera. Keep the box x -0.6..1.4,
  y -1.9..0.1, z 0.1..2.2 completely empty, and keep the line from the camera to the viewport mostly clear
  (low furniture below z = 0.75 is fine).
- The left third of the screen (+Y side, y > about +1.2 at the window wall) sits behind the game's menu
  text: keep it a little darker and calmer there (a console at rest, soft glow), with the busiest and
  brightest screens on the right (-Y) side and the centre-right.

## Lights for the game
For every light fixture the game should turn into a real light, add an Empty at the fixture's centre named
`Lamp_<warm|cool|cyan>_<n>` (e.g. Lamp_warm_1). 6 to 14 of them: ceiling coves, the reveal's light line
(a few along it), console glow. The emissive surfaces themselves must be in the Emissive map. Empties are
read as sockets; they are not exported as meshes.

## Materials
One material per surface family (e.g. Panels, Metal, Screens, Floor, Accent, Glow), each with BaseColor,
Normal (OpenGL), ORM and, where it glows, an Emissive map (screens, light lines; black elsewhere). 4096
textures for the big panels, 2048 for the rest is fine. Join everything into ONE mesh object named
`TitleShipInterior` (no moving parts).

## Previews (instead of the shared brief's list)
Render with lights that match the fixtures plus a dim blue-white fill coming in through the viewport (a
planet below). `preview_game.png` from the GAME CAMERA exactly (1920x1080) with a plain 1.75 m grey human
at the character spot and a dark blue gradient behind the opening; `preview_wide.png` from a corner
showing the whole room; `preview_close.png` a console close-up; `preview_reveal.png` the viewport reveal
close-up; `preview_ceiling.png`. contact_sheet.jpg of all five. Judge preview_game.png as the title screen
of a AAA game and improve it at least twice.
