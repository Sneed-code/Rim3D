# Job: shared gun sounds (casings, mags, rounds, impacts, near misses)

Make these shared cues (see the sound rules: real recordings layered, 48 kHz 16-bit mono, 4 variations each unless
said). Everything is recorded close and dry; the game adds distance and room.
- **Casings landing** (`Casing_<Kind>_<Surface>`): kinds Pistol, Rifle, Magnum, Shell (plastic shotgun hull), Large
  (launcher case), Link (belt link); surfaces Concrete, Wood, Metal, Dirt, Grass, Sand, Water, Tile, Mud. One case
  bounce-and-roll each; plus `CasingRain_<Surface>` (a full-auto shower, 2 s).
- **Mags dropped** (`MagDrop_<Kind>_<Surface>`): kinds Polymer, Steel, Drum, Cell, Box; surfaces as above minus Water,
  Mud plus `Splash` for water.
- **Handling**: `Gun_Pickup_<Size>` (Small, Rifle, Heavy), `Gun_Holster`, `Gun_Draw`, `Gun_Shoulder`, `Gun_Rattle`
  (running with a rifle, loop), `Round_Single` (loose round clicks), `Ammo_Box` open/close, `Mag_Pouch` (velcro and
  pouch flap), `Mag_Tap` (palm tap on a mag), `Safety_Click`.
- **Bullet impacts** (`Impact_Bullet_<Surface>`): Flesh, Armour, Steel, Stone, Concrete, Brick, Wood, Dirt, Sand,
  Mud, Water, Glass (crack), GlassBreak, Foliage, Plastic, Sandbag, Mech (heavy plate). Make each three layers in one
  file: hit, material response (debris, splinters, ring) and a short tail. Plus `Ricochet_<Size>` (Small, Large: a
  whine away) and `Impact_Shot_<Surface>` (shotgun pellet clusters) for Flesh, Wood, Dirt, Steel, Stone.
- **Near misses**: `Flyby_Supersonic` (sharp crack and snap past), `Flyby_Subsonic` (whizz), `Flyby_Pellets`,
  `Flyby_Energy` (sizzling crackle), `Flyby_Rocket` (roaring pass).
- **Energy impacts**: `Impact_Charge_<Surface>` (Flesh, Armour, Stone, Steel, Dirt: a hissing burn plus pop),
  `Impact_Needle_<Surface>` (same surfaces), `Impact_Laser_<Surface>`.
