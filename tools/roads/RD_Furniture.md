# RD_Furniture: benches, bins, shelters, hydrants, cabinets and street clutter  [Codex Astra 6.3]

Run name `RD_Furniture`. Material prefix `RD_F_`. Other runs make the road pieces and the lights/signals/signs; you
make the street furniture and clutter that make a pavement feel lived in. Placed props: origin at the centre of the
footprint at ground level (z = 0 = the pavement top), front (the side people use) toward **-Y**. Each breaks like the
real thing (see the shared rules: real separate parts: a bench's slats, frame and bolts; a shelter's glass panes as
separate panels). Glass is real thickness (6-10 mm toughened, its own material `RD_F_Glass`, clear with grime,
scratches and etched tags).

| piece | box (x, y, z) m | notes | tris max |
|---|---|---|---|
| `Bench_Steel` | 1.9 x 0.7 x 0.85 | heavy cast-steel frame with hardwood/recycled-plastic slats, anti-sleeper arm rests in the middle, bolted down through the feet, carved initials, gum under the seat | 25,000 |
| `Bench_Concrete` | 2.0 x 0.6 x 0.45 | brutalist precast concrete block bench with a timber top, skate-scuffed edges, tags | 8,000 |
| `Bin_Street` | 0.6 x 0.6 x 1.0 | steel litter bin with a domed rain hood, ash tray top, a door with a lock, bin liner visible, overflowing a little (separate `Litter` part: a crushed cup, a bag) | 15,000 |
| `Bin_Recycle` | 1.4 x 0.5 x 1.1 | a 3-compartment recycling station (colour-coded faded labels, fictional pictograms) | 15,000 |
| `Dumpster` | 1.9 x 1.1 x 1.3 | a wheeled steel commercial dumpster, two plastic lids (`LidL`, `LidR`, origins on the hinge line at the back top, rotate about X), dents, rust, tags, a business stencil, trash bags beside it as part `Bags` | 30,000 |
| `Hydrant` | 0.45 x 0.45 x 0.85 | cast-iron fire hydrant with chained caps and a pentagon operating nut, chipped red paint over older yellow, rust, a tag | 8,000 |
| `BusShelter` | 4.0 x 1.6 x 2.7 | steel-framed bus shelter: toughened glass back and side panes (each its own part), a flat roof with a gutter, a perch seat, a backlit advertising panel at one end (`AdLamp`, material `RD_F_AdPanel`: a fictional ad poster, emissive dimly), a route map frame, an LED arrival board (`Board`, amber dot-matrix text, material `RD_F_BoardLED`), stickers, one cracked pane | 60,000 |
| `Cabinet_Utility` | 1.0 x 0.4 x 1.3 | a traffic/telecom street cabinet on a concrete plinth: grey-green steel, louvres, a lock, warning label, fly-posters plastered over it, tags | 10,000 |
| `Transformer_Box` | 1.6 x 1.2 x 1.6 | a pad-mounted transformer: heavy steel with cooling fins, high-voltage warning signs (fictional utility), fenced with a low guard rail | 25,000 |
| `ParkingMeter` | 0.4 x 0.3 x 1.6 | a pay station on a post: small screen (`Screen`, material `RD_F_ScreenLED`, dim blue-white), keypad, card slot, solar panel cap, scratched sticker-covered | 10,000 |
| `Vending_Box` | 0.6 x 0.5 x 1.1 | a newspaper/flyer vending box on a pedestal: coin slot, scratched window showing papers (fictional masthead), dents | 8,000 |
| `Mailbox` | 0.6 x 0.6 x 1.3 | a city post box (your design: heavy steel, a slot, a collection times plate) | 8,000 |
| `Kiosk_Info` | 0.9 x 0.6 x 2.3 | a city info/phone kiosk: a cracked touchscreen (`Screen`), a hood, a handset on armoured cord, posters | 20,000 |
| `Planter_Concrete` | 1.5 x 1.5 x 0.6 | a precast concrete planter box with soil, a scraggly shrub (part `Plant`, modelled leaves, alpha-free), cigarette butts | 30,000 |
| `Tree_Guard` | 0.8 x 0.8 x 1.8 | a steel tree guard cage (the game puts a tree inside), bent bars, bike lock chained to it | 8,000 |
| `BikeRack` | 2.0 x 0.6 x 0.9 | five galvanised hoops on a rail, one with a stripped bike frame chained to it (part `Bike`) | 20,000 |
| `Pallet_Stack` | 1.2 x 1.0 x 0.8 | stacked wooden pallets with a torn plastic wrap | 10,000 |
| `Crates_Market` | 1.4 x 0.8 x 1.0 | a street vendor's stacked plastic crates and a folded tarp | 15,000 |
| `Trash_Bags` | 1.2 x 1.0 x 0.6 | a pile of 5-7 black and blue rubbish bags, one split with litter spilling | 15,000 |
| `Litter_Scatter` | 2.0 x 2.0 x 0.05 | one flat mesh of scattered litter (cans, cups, papers, butts, wrappers), decal-like | 15,000 |
| `Pipe_Steam` | 0.4 x 0.4 x 1.2 | a street steam vent stack: a striped steel pipe out of a grate with a rain cap (the game adds the steam) | 6,000 |
| `Payphone_Wall` | 0.5 x 0.35 x 0.8 | (wall-mounted, origin at the back centre, back face at y = +0.175 against the wall) an armoured payphone/comm unit with a small screen (`Screen`) | 8,000 |
| `AC_Unit_Wall` | 0.9 x 0.4 x 0.7 | (wall-mounted, origin at the back centre) a grimy outdoor AC condenser on brackets with a drip stain, fan `Fan` (origin on its axis, axis Y) | 12,000 |

Materials (at most 12): painted/powder-coated steel, galvanised steel, cast iron, concrete, wood/recycled plastic
slats, plastic, glass, the ad panel, LED board/screen (emissive), a shared decal/sticker atlas for posters and tags.

## Previews (fresh scene, from your GLBs)
- `preview_furniture.png` and `preview_furniture_34.png`: everything in rows, front and three-quarter, human silhouette.
- `preview_shelter.png`: the bus shelter at dusk with ad panel and board lit, rain-wet ground.
- `preview_close.png`: four 0.6 m close-ups: bench slats and bolts, hydrant, bin top, cabinet stickers.
- `preview_street.png`: a 15 m pavement mock-up (plain asphalt and grey pavement planes, a kerb line) dressed as a busy
  rundown city street with a sensible selection of everything, eye level 1.7 m, grey morning light.
