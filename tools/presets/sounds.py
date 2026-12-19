"""Frontier Tropical sound cues (docs/design/preset-buildings.md "Sounds"): what each cue is, for Astra's FT_Sounds brief
and the SoundCues defs make_preset.py writes. Every cue gets a tone fallback so the game plays something before the WAVs
land; Astra's WAVs go to game/Content/Rim3D/Sounds/cues/<Cue>/astra_N.wav and are played one at random.

Rules: one cue per material per event (build, hit, break, debris) so a piece's sounds follow what it is made of; doors,
storage and machines get their own; steps by floor. Loops play only while the thing runs (power on, door moving, rain).
"""

# material: (what it sounds like when built, hit, broken, its debris falling), tone hz
MAT = {
    "Block": ("blocks laid, trowel scrape and tap", "hard dull knock on rendered block, grit trickle",
              "block wall cracking and caving, blocks tumbling, render slabs dropping", "block chunks and rubble thudding and settling, dust hiss", 180),
    "Concrete": ("concrete poured and trowelled, formwork knocks", "heavy thud on thick concrete, chip spray",
                 "concrete slab cracking through with a deep crunch, rebar groan", "concrete lumps landing, gravel skitter", 150),
    "Steel": ("steel bolted up, impact wrench, sheet clatter", "steel sheet and frame struck, ringing clang with rattle",
              "steel tearing and buckling, bolts shearing, sheet crash", "steel bits clattering and bouncing, sheet wobble", 600),
    "Timber": ("hardwood sawn and nailed, hammer blows", "hollow hardwood knock with splinter crack",
               "timber splitting and snapping, splintering crash", "wood pieces knocking down, splinters", 350),
    "Glass": ("glazing bead tapped in, pane set with a clunk", "glass thunk with ring (not yet broken)",
              "pane shattering and falling out of its frame", "glass shards tinkling and sliding", 2500),
    "Mesh": ("mesh panel lifted, tied and tensioned", "chain-link and weld-mesh rattle and twang",
             "mesh tearing from posts, wire snapping, frame crash", "wire and post bits clinking", 1200),
    "Panel": ("insulated panels slotted, rivets popped", "hollow drum thump on insulated sandwich panel",
              "panel skin ripping, foam core crunching, panel crash", "foam and thin sheet scraps landing softly", 250),
    "Fabric": ("canvas and cushions fitted, zips, staple gun", "soft thump in cushion or canvas",
               "fabric ripping, frame snapping under it", "soft scraps flopping down", 200),
    "Electronics": ("panel screwed shut, cable ties, power-up chirp", "metal case knock with an electrical buzz",
                    "electronics bursting: spark crackle, pop, glass and case crunch", "small plastic and circuit bits skittering", 900),
    "Ceramic": ("ceramic fitted, grout scrape, silicone", "hard ceramic tock",
                "porcelain cracking and smashing", "ceramic shards clattering", 1500),
}

OTHER = {
    "FT_Hit_Roof": ("corrugated roof sheet struck: big tinny boom and rattle along the sheets", False, 0.5, 60, 2, "noise", 500, 1.2),
    "FT_Break_Roof": ("corrugated roof tearing, sheets folding and crashing down with purlins", False, 0.7, 90, 3, "noise", 300, 3.0),
    "FT_Rain_Roof": ("tropical rain drumming on a corrugated steel roof, gutter overflow (heard under and near the roof)", True, 0.35, 30, 1, "noise", 1800, 6.0),
    "FT_Louvre_Wind": ("wind whistling softly through teak louvres and insect mesh", True, 0.15, 12, 0, "noise", 900, 6.0),
    "FT_Step_Deck": ("footstep on a hollow hardwood veranda deck", False, 0.25, 15, 1, "noise", 300, 0.25),
    "FT_Step_Grate": ("footstep on a steel grating deck or stair tread", False, 0.25, 15, 1, "noise", 800, 0.25),
    "FT_Step_Straw": ("footstep in straw bedding", False, 0.2, 10, 1, "noise", 2000, 0.3),
    "FT_Use_Fridge_Open": ("fridge door unsealing, light hum up", False, 0.25, 10, 1, "noise", 700, 0.6),
    "FT_Use_Fridge_Close": ("fridge door thump shut, seal suck, bottles clink", False, 0.25, 10, 1, "noise", 400, 0.5),
    "FT_Use_Locker_Open": ("steel locker or lid latch and door swing", False, 0.25, 12, 1, "noise", 900, 0.5),
    "FT_Use_Locker_Close": ("steel locker or lid slammed shut, latch click", False, 0.3, 14, 1, "noise", 700, 0.4),
    "FT_Use_Cupboard_Open": ("timber cupboard door creak open", False, 0.2, 10, 1, "noise", 500, 0.5),
    "FT_Use_Cupboard_Close": ("timber cupboard door closing with a knock", False, 0.2, 10, 1, "noise", 400, 0.4),
    "FT_Use_Shelf_Steel": ("goods put on or slid off a steel shelf", False, 0.2, 10, 1, "noise", 800, 0.4),
    "FT_Use_Shelf_Timber": ("goods put on or slid off a timber shelf", False, 0.2, 10, 1, "noise", 400, 0.4),
}
DOORS = {
    "Timber": ("teak louvre door: latch, hinge creak", "teak door closes with a wooden knock and latch"),
    "Screen": ("insect screen door: spring stretch and creak", "screen door slaps shut on its spring, double bounce"),
    "Steel": ("steel door: heavy lever latch, hinge groan", "steel door bangs shut, latch clack"),
    "Cold": ("cold room door: seal pops, heavy hinge, strip curtain rustle", "cold room door thuds shut and seals, strip curtain"),
    "Bars": ("barred gate slides on its track, rattle", "barred gate slams home, lock bolt shoots"),
    "Roller": ("roller door motor whine, chain and slats rolling up", "roller door rolling down, slats rattling, bottom bar thump"),
    "Gate": ("sliding vehicle gate: motor, wheels rumbling on the track", "vehicle gate rolls shut, clang into the catch"),
    "FenceGate": ("chain-link gate: drop-latch clink, hinge squeak", "chain-link gate swings shut, chain rattle, latch"),
    "RailGate": ("steel tube gate latch and swing", "steel tube gate clangs on its post"),
    "Paddock": ("timber paddock gate: wire loop lifted, gate drags", "timber gate knocks shut on its post"),
}
LOOPS = {
    "FT_Cooler_Loop": "cold room evaporator and outdoor condenser: compressor hum and fan",
    "FT_Fridge_Loop": "domestic fridge compressor hum, occasional click",
    "FT_Fan_Loop": "slow ceiling fan: soft whoosh and faint motor tick",
    "FT_Washer_Loop": "washing machine drum turning, water slosh",
    "FT_Forge_Loop": "gas forge roar and burner hiss",
    "FT_Lab_Loop": "lab analyser whirr, pumps and beeps",
    "FT_Server_Loop": "server rack fans and drive chatter",
    "FT_Generator_Loop": "chemfuel generator diesel-like chug and exhaust",
    "FT_Battery_Loop": "battery bank faint electrical hum",
    "FT_Hum_Loop": "switchboard transformer hum",
    "FT_Wind_Loop": "wind turbine blades swishing, gearbox whine",
    "FT_Hydro_Loop": "hydroponics pumps trickling and grow lights buzzing",
    "FT_Pump_Loop": "small water pump motor",
    "FT_Refinery_Loop": "refinery: burner, bubbling still, pipe ticks",
    "FT_Brew_Loop": "brew kettle bubbling and steam",
    "FT_Comms_Loop": "radio console static, faint chatter and beeps",
}
WORKS = {
    "FT_Smith_Work": "hammer on hot steel over an anvil",
    "FT_Machine_Work": "lathe and drill cutting steel",
    "FT_Fab_Work": "fabrication bench: servo whirr, soldering, small tool clicks",
    "FT_Sew_Work": "electric sewing machine bursts",
    "FT_Stone_Work": "stone saw cutting block, water spray",
    "FT_Lab_Work": "typing, glassware clinks, notes scribbled",
}


def cues():
    """{cue: dict(label, loop, volume, range, priority, tone, variants)}"""
    out = {}

    def add(n, label, loop, vol, rng, pri, wave, hz, sec, variants):
        out[n] = {"label": label, "loop": loop, "volume": vol, "range": rng, "priority": pri,
                  "tone": {"wave": wave, "hz": hz, "seconds": sec}, "variants": variants}
    for m, (build, hit, brk, debris, hz) in MAT.items():
        add(f"FT_Build_{m}", build, False, 0.4, 40, 3, "noise", hz, 1.5, 3)
        add(f"FT_Hit_{m}", hit, False, 0.5, 50, 2, "noise", hz, 0.4, 4)
        add(f"FT_Break_{m}", brk, False, 0.7, 80, 3, "noise", hz, 2.5, 3)
        add(f"FT_Debris_{m}", debris, False, 0.45, 40, 2, "noise", hz, 1.5, 3)
    for n, (label, loop, vol, rng, pri, wave, hz, sec) in OTHER.items():
        add(n, label, loop, vol, rng, pri, wave, hz, sec, 1 if loop else 3)
    for d, (o, c) in DOORS.items():
        add(f"FT_Door_{d}_Open", o, False, 0.35, 20, 1, "noise", 500, 1.0, 2)
        add(f"FT_Door_{d}_Close", c, False, 0.4, 22, 1, "noise", 400, 0.8, 2)
    for n, label in LOOPS.items():
        add(n, label, True, 0.25, 15, 1, "sine", 120, 6.0, 1)
    for n, label in WORKS.items():
        add(n, label, False, 0.35, 20, 1, "noise", 900, 2.0, 3)
    return out


def cue_defs(source):
    defs = []
    for n, c in sorted(cues().items()):
        defs.append({"defName": n, "label": f"{c['label']} (Frontier Tropical buildings; made for Rim3D by Codex Astra 6.3, "
                     f"{source}: game/Content/Rim3D/Sounds/cues/{n}, one at random)",
                     "loop": c["loop"], "volume": c["volume"], "range": c["range"], "priority": c["priority"], "tone": c["tone"]})
    return defs
