"""What the premade buildings' generators add by name to a kit piece's def (docs/design/light.md, doors.md): which glass lets
the day in, which roof tiles hold a lamp, which doors have a motor; and the lamps that go into a building as parts of their own.

Used by tools/workshop, tools/robotics and tools/starport make_preset.py."""

MOTOR = {"motor": True, "openSpeedFactor": 0.75, "closeDelayTicks": 180}
DOORS = {"WS_D_RollerBay", "WS_D_RollerSmall", "RF_D_Bay", "SP_D_Roller"}
DAYLIGHT = {"WS_F_Skylight": 0.8, "WS_W_OfficeGlazed": 0.8, "WS_W_Louvre": 0.35,
            "RF_W_Window": 0.8, "RF_W_Glass": 0.8, "RF_W_Louvre_A": 0.35, "RF_W_Louvre_B": 0.35,
            "SP_W_Window": 0.8, "SP_W_Louvre": 0.35}
LAMPS = {"WS_F_RoofLamp", "RF_R_S2_Lamp"}
LAMP = {"radius": 7.5, "color": [1.0, 0.93, 0.8]}

# Lamps stood in a finished building: (def, x, y) in the blueprint's cells.
HUNG = {"StarPort": [("StandingLamp", 22, 5), ("StandingLamp", 19, 11)]}


def with_extras(d):
    name = d["defName"]
    if name in DOORS:
        d["door"] = dict(MOTOR)
    if name in DAYLIGHT:
        d.setdefault("building", {})["daylight"] = DAYLIGHT[name]
    if name in LAMPS:
        d["glower"] = dict(LAMP)
    return d


def hung(building):
    return [{"def": n, "x": x, "y": y, "level": 0, "rot": "N", "sizeX": 1, "sizeY": 1} for n, x, y in HUNG.get(building, [])]
