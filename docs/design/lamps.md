# Lamps

One kit, one material and one rule for every lamp in the game: headlights, floodlights, street and wall lamps, tubes, bulbs,
lanterns, signals. Off by day you see glass, silver bowl and bulb. Lit, only the bulb or the cells are truly bright. Never a flat
glowing disc, ball or box.

## How it fits together

| Piece | Where | What it does |
|---|---|---|
| Finder | `tools/lamps/find.py` | Finds every glowing patch of a model (by slot, glow colour or glow picture), its shape, size, tone and facing |
| Rules | `tools/lamps/rules.json` | What is a lamp and what is not (screens, signs, vats, eyes), tones, people's styles, which kit piece goes with which shape |
| Fitter | `tools/lamps/fit.py` | Swaps those patches for a lens and the kit's rim, collar or housing. Everything else in the file stays as it was |
| Kit | `tools/lamps/heads.py`, `paint_kit.py`, `export_kit.py`, `kit.npz` | 27 pieces, whole and light versions, one 4K sheet of scanned metal, paint and rubber |
| Material | `game/Source/Rim3DEditor/LampShader.hlsl`, `LampArt*` | `M_RimLamp`, opaque, one slot `RimLamp`, for all of it |
| State | `game/Source/Rim3D/LampSubsystem`, `LampShared.h` | Night, power and damage to the material |
| Pictures | `tools/lamps/osl.py` | Turns the same shader text into a Blender shader, so previews show what the game will |

`tools/codex_prep.py` runs the fitter on every model by itself. An entry with `"lamps": false` opts out. Models that come in
another way: `python3 tools/lamps/fit.py <in.glb or folder> <out>`; running it twice changes nothing.

## Making a new lamp

1. Model the thing round the lamp. For the lamp itself put a plain glowing disc, box, ball or tube where the glass is, in a slot
   called `HEADLAMP`, `TAILLAMP`, `BULBGLASS`, `TUBEGLASS` or anything with an emissive colour. Real size. Lamps come in pairs: give both the slot.
2. Run `find.py <model>`: it says what it takes it for. Wrong? Add a line to `rules.json`, never a special case in code.
3. Run `fit.py`. A lamp sunk into its plate is brought out by itself; one behind a grille stays. A bulb under its own glass cover gets no extra holder.

Lamps already modelled with a bowl, a bulb and round glass (`lampPanes` in the rules, the starship's) keep their body: only the glass becomes
the kit's lens, so they know day, night and broken. The stadium's and garrison's own lamps (VN_MIRROR, VN_BULB, VN_LENS) are left alone.
Rooms inside a craft (`SS_In*`, `CS_Cabin*`) are left alone too, because their lamps burn by day.

A floodlight must look down or level. The fitter follows the face as modelled, it does not turn lamps.

## The lens

The first UVs carry everything, so one material and one slot serve all lamps:
`U = 3 * kind + 3 + x`, `V = 3 * tone + 3 + y`, x and y from -1 to 1 across the glass; 0 to 1 is the kit's metal sheet. UVs need full precision
(`LampArt::SetPrecision` sees to it).

- Kinds: 0 headlight (upright ribs), 1 floodlight (clear), 2 street (prisms), 3 light cells, 4 fluted half milky globe, 5 tube, 6 signal (always on), 7 tail lamp, 8 clear bulb with its wire.
- Tones: warm, white, cool, amber, red, green, blue, violet.

The bowl, bulb, wire and cells are worked out from the angle one looks from; nothing is modelled behind the glass. Fine parts fade
out as they get smaller than a pixel, so far lamps don't flicker.

## State

`LampSubsystem` writes `MPC_Lamps.LampNight` from the sun's height. Each lamp may carry its own state (instance data 8, primitive data 34):
0 by itself after dark, 1 off, 2 to 3 lit from dim to full, 4 broken.

- Buildings: under a roof on when powered; outdoors only after dark; no power is off; off and half wrecked is broken.
- Vehicles and craft: off when parked and empty, broken as a wreck.
- The number of real lights did not grow. Outdoor electric lamps' real light now also waits for dusk.
- Test switch: console `Lamps.Night 0..1` (-1 back to the sun).

## Cost

Detail level 0 has the whole pieces, level 1 the light ones (30 %), further away only the lens. More than five lamps on a model, or
small ones, use the light pieces from the start.

## Known limits

- Models whose mesh changes shape (morphs) keep their old lamps.
- In hard sun the glass washes slightly pale.
- Not yet compiled or seen in Unreal: check lamp by day, at dusk, unpowered and broken, and the fps with the stadium in view.
