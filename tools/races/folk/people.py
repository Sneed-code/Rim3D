"""Who the elves and dwarves are: numbers only (folk.py puts them on). Places of 'bones' in centimetres on the average man's head from between the eyes:
x to the side, y back, z up (mh_races.push). All of them grown people: a dwarf's age is at least a human's of forty."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "makehuman"))
from mh_races import both, push

RACES = {
    # Tall, light-boned, ageless. Long oval skull, high cheekbones over flat cheeks, large eyes a little aslant set under a clean brow, a narrow straight nose,
    # a fine firm jaw, a long neck, long hands. Ears a hand's breadth long: up, back and a little out.
    "elf": {
        "real": 0.85, "age": {"f": 0.0, "m": 0.04}, "size": {"f": 0.985, "m": 0.985}, "form": 1.0,
        "head": {"head-oval": 0.35, "head-fat-decr": 0.25, "head-scale-vert-incr": 0.10, "nose-width1-decr": 0.3, "nose-width2-decr": 0.35, "nose-point-width-decr": 0.35, "nose-flaring-decr": 0.35,
                 "nose-hump-decr": 0.2, "chin-width-decr": 0.25, "chin-prominent-incr": 0.15,
                 **both("cheek-bones-incr", 0.35), **both("cheek-trans-up", 0.45), **both("eye-scale-incr", 0.45), **both("eye-corner1-up", 0.55), **both("eye-corner2-down", 0.10)},
        "head_f": {"chin-triangle": 0.25, "mouth-lowerlip-volume-incr": 0.2, "mouth-upperlip-volume-incr": 0.15, "nose-point-up": 0.2, **both("eye-scale-incr", 0.65)},
        "head_m": {"chin-bones-incr": 0.25, "chin-height-incr": 0.15, "head-rectangular": 0.15},
        "bones": [push((4.5, 1.4, 2.3), (1.5, 1.8, 0.8), (0.05, -0.20, 0.25)),      # the brow's outer end flies up
                  push((5.7, 3.2, -1.7), (1.8, 2.4, 1.1), (0.10, -0.22, 0.18)),      # cheekbones high and clear
                  push((4.7, 3.0, -5.0), (1.6, 2.4, 1.7), (-0.18, 0.12, 0.0)),       # the cheek under them flat, not starved
                  push((6.0, 7.2, -7.0), (2.0, 3.0, 2.2), (-0.12, 0, 0.12))],        # a light jaw
        "lids": {"hood": 0.5},
        "ears": {"point": 1.55, "wing": 0.55, "scale": 0.25, "long": 0.030, "up": 0.62, "back": 0.66, "out": 0.34, "slim": 0.18, "nolobe": 0.6},
        "body": {"neck-scale-horiz-decr": 0.35, "neck-scale-vert-incr": 0.0, "torso-scale-depth-decr": 0.2, "measure-waist-circ-decr": 0.25, **both("lowerarm-scale-horiz-decr", 0.2), **both("lowerleg-scale-horiz-decr", 0.2)},
        "body_f": {"neck-scale-horiz-decr": 0.5, "neck-scale-depth-decr": 0.25},
        "hands": {**both("hand-fingers-length-incr", 0.55), **both("hand-fingers-diameter-decr", 0.45)},
        "feet": {**both("foot-scale-horiz-decr", 0.35)},
        "builds": {"f": {"Thin": 0.50, "Muscular": 0.15}, "m": {"Thin": 0.35, "Muscular": 0.35}}, "height": {"f": 1.07, "m": 1.06}, "legLength": 0.05,
        "f": [
            dict(name="Liriel", seed=62, head={"head-diamond": 0.2, "nose-scale-vert-incr": 0.15, **both("eye-trans-out", 0.2)}, bones=[], ears={"long": 0.032}),
            dict(name="Anvethe", seed=610, head={"head-rectangular": 0.25, "chin-height-incr": 0.25, "nose-scale-vert-incr": 0.4, "nose-hump-incr": 0.35, "mouth-scale-horiz-incr": 0.25, **both("eye-height2-decr", 0.35), **both("cheek-volume-decr", 0.25)}, bones=[push((6.0, 7.2, -7.2), (1.8, 2.8, 1.8), (0.18, 0, -0.1))], ears={"long": 0.040, "up": 0.45, "back": 0.80}),
            dict(name="Sabrae", seed=647, head={"nose-width3-incr": 0.5, "nose-flaring-incr": 0.45, "nose-point-width-incr": 0.35, "mouth-upperlip-volume-incr": 0.45, "mouth-lowerlip-volume-incr": 0.45, "mouth-upperlip-height-incr": 0.35, **both("cheek-volume-incr", 0.2)}, bones=[], ears={"long": 0.026, "up": 0.70, "back": 0.60}),
            dict(name="Ysolde", seed=21, head={"head-invertedtriangular": 0.45, "chin-height-decr": 0.05, "nose-point-up": 0.2, "mouth-scale-horiz-decr": 0.1, **both("cheek-bones-incr", 0.3)}, bones=[], age=0.18, ears={"long": 0.022, "out": 0.5, "up": 0.66}),
        ],
        "m": [
            dict(name="Corvane", seed=531, head={"head-rectangular": 0.25, "nose-scale-vert-incr": 0.1, "chin-prominent-incr": 0.2, "eyebrows-trans-down": 0.35}, bones=[push((6.0, 7.2, -7.2), (1.8, 2.8, 1.8), (0.25, 0, -0.15)), push((3.0, 0.3, 2.2), (2.4, 1.8, 0.9), (0, -0.25, -0.08))], ears={"long": 0.034}),
            dict(name="Ithren", seed=684, head={"head-diamond": 0.35, "nose-hump-incr": 0.5, "nose-scale-vert-incr": 0.35, "chin-height-incr": 0.2, "mouth-upperlip-height-decr": 0.2, **both("cheek-volume-decr", 0.4), **both("eye-height2-decr", 0.35)}, bones=[push((4.7, 3.0, -5.0), (1.6, 2.4, 1.7), (-0.15, 0.15, 0.0))], ears={"long": 0.044, "up": 0.42, "back": 0.82}),
            dict(name="Oduran", seed=33, head={"nose-width3-incr": 0.55, "nose-flaring-incr": 0.5, "nose-point-width-incr": 0.4, "mouth-upperlip-volume-incr": 0.45, "mouth-lowerlip-volume-incr": 0.4, "head-square": 0.2}, bones=[push((3.0, 0.3, 2.2), (2.4, 1.8, 0.9), (0, -0.15, -0.05))], ears={"long": 0.028, "up": 0.70, "back": 0.58}),
            dict(name="Faelun", seed=57, age=0.14, head={"nose-point-up": 0.3, "nose-scale-vert-decr": 0.1, "mouth-lowerlip-volume-incr": 0.2, "eyebrows-trans-down": 0.25, **both("eye-scale-incr", 0.2)}, bones=[push((6.0, 7.2, -7.2), (1.8, 2.8, 1.8), (0.12, 0, -0.05))], ears={"long": 0.024, "out": 0.48}),
        ],
    },
    # Short, broad and heavy-boned, never childlike: a big low skull, a heavy brow with a frown in it, a strong broad nose, cheekbones like knuckles, a square
    # jaw under a wide mouth, lined skin, thick neck, barrel chest, forearms and hands of people who lift.
    "dwarf": {
        "real": 0.65, "age": {"f": 0.40, "m": 0.40}, "size": {"f": 1.03, "m": 1.12}, "form": 1.0,
        "head": {"head-round": 0.45, "head-scale-horiz-incr": 0.7, "head-scale-vert-decr": 0.25, "forehead-scale-vert-decr": 0.35, "nose-volume-incr": 0.9, "nose-width1-incr": 0.5, "nose-width2-incr": 0.9, "nose-width3-incr": 0.9, "nose-point-width-incr": 1.1, "nose-flaring-incr": 0.8,
                 "chin-width-incr": 0.7, "chin-bones-incr": 0.5, "chin-height-decr": 0.2, "mouth-scale-horiz-incr": 0.45, "mouth-laugh-lines-in": 0.25, **both("cheek-bones-incr", 0.5), **both("ear-scale-incr", 0.35), **both("eye-scale-decr", 0.10)},
        "head_f": {"head-round": 0.10, "head-scale-horiz-incr": 0.35, "forehead-scale-vert-decr": 0.10, "head-scale-vert-decr": 0.0, "nose-width1-incr": 0.0, "nose-width2-incr": 0.5, "nose-width3-incr": 0.7, "nose-point-width-incr": 0.8, "nose-flaring-incr": 0.5, "nose-volume-incr": 0.35, "nose-scale-depth-incr": 0.35, "nose-greek-incr": 0.2,
                   "chin-width-incr": 0.45, "chin-bones-incr": 0.35, "chin-height-decr": 0.0, "chin-prominent-incr": 0.35, "mouth-scale-horiz-incr": 0.3, "mouth-lowerlip-volume-incr": 0.35, "mouth-upperlip-volume-incr": 0.3, "mouth-laugh-lines-in": 0.0, "mouth-angles-up": 0.25, **both("cheek-bones-incr", 0.6), **both("cheek-trans-up", 0.3), **both("cheek-volume-decr", 0.25), **both("eye-scale-incr", 0.35), **both("eye-scale-decr", 0.0), **both("eye-corner1-up", 0.25)},
        "head_m": {"chin-prominent-incr": 0.6, "nose-scale-depth-incr": 0.10, "nose-scale-horiz-incr": 0.8, "nose-curve-convex": 0.3, "head-scale-vert-decr": 0.10, **both("ear-scale-incr", 0.6)},
        "bones": [push((5.9, 3.0, -2.2), (1.9, 2.4, 1.3), (0.60, -0.65, 0.05)),       # cheekbones
                  push((6.1, 7.4, -7.2), (2.3, 3.2, 2.6), (0.65, 0, -0.10))],        # the jaw's corner
        "bones_m": [push((2.9, 0.4, 2.3), (2.4, 2.0, 1.35), (0.15, -1.10, -0.35)),    # the ridge over the eyes
                    push((0, 0.0, 2.1), (1.9, 2.0, 1.5), (0, -0.38, -0.05)), push((0, -2.6, -3.7), (1.7, 1.8, 1.4), (0, -0.15, -0.10))],
        "bones_f": [push((6.3, 5.6, -3.6), (1.8, 2.4, 2.6), (0.60, 0, 0)),             # the side of the face full behind the cheekbone: a hollow there shows as a seam
                    push((2.9, 0.4, 2.3), (2.3, 2.0, 1.0), (0.05, -0.30, 0.0)), push((5.0, 2.6, -5.0), (1.7, 2.4, 1.7), (-0.18, 0.16, 0)), push((0, -1.0, 0.2), (1.0, 1.6, 1.3), (0, -0.25, 0))],
        "lids": {"hood": 0.9},
        # broader and deeper everywhere by one rule (folk.stocky): the trunk at hip, waist, chest, shoulder; then each limb's thickness
        "stock": {"m": dict(wide=(1.36, 1.68, 1.45, 1.27), deep=(1.34, 1.66, 1.48, 1.34), neck=(1.80, 1.42), lift=.028, drop=.022, traps=.050, arm=(1.28, 1.62, 1.54, 1.80, 1.72), fore=(1.72, 1.74, 1.68, 1.56), hand=1.28, thigh=(1.56, 1.66, 1.72, 2.02), shin=(2.02, 2.00, 2.20, 2.85), foot=1.64),
                  "f": dict(wide=(1.36, 1.42, 1.32, 1.24), deep=(1.28, 1.32, 1.26, 1.22), neck=(1.48, 1.24), lift=.014, drop=.012, traps=.022, arm=(1.24, 1.48, 1.44, 1.56, 1.52), fore=(1.52, 1.54, 1.50, 1.43), hand=1.18, thigh=(1.50, 1.60, 1.66, 1.88), shin=(1.88, 1.84, 2.00, 2.55), foot=1.50)},
        "body": {"neck-scale-horiz-incr": 0.6, "neck-scale-depth-incr": 0.45, "torso-scale-depth-incr": 0.75, "torso-scale-horiz-incr": 0.85, **both("upperarm-scale-horiz-incr", 0.25), **both("upperarm-scale-depth-incr", 0.25), **both("lowerarm-muscle-incr", 0.6), **both("lowerarm-scale-horiz-incr", 0.55), **both("lowerarm-scale-depth-incr", 0.4), **both("lowerleg-scale-horiz-incr", 0.4), **both("lowerleg-scale-depth-incr", 0.3)},
        "body_f": {"neck-scale-horiz-incr": 0.35, "neck-scale-depth-incr": 0.25, "torso-scale-depth-incr": 0.6, "torso-scale-horiz-incr": 0.8, **both("lowerarm-muscle-incr", 0.35)},
        "hands": {**both("hand-scale-incr", 0.55), **both("hand-fingers-diameter-incr", 0.8), "measure-wrist-circ-incr": 0.5},
        "feet": {**both("foot-scale-incr", 0.3), **both("foot-scale-horiz-incr", 0.6)},
        "builds": {"f": {"BigBoned": 1.0, "Muscular": 0.8, "Heavy": 0.45, "Muscle_Arms": 0.5, "Muscle_Legs": 0.6, "Muscle_Torso": 0.4}, "m": {"BigBoned": 1.0, "Muscular": 1.0, "Heavy": 0.30, "Massive": 0.35, "Muscle_Arms": 1.0, "Muscle_Legs": 0.55, "Muscle_Torso": 1.0}}, "height": {"f": 0.96, "m": 0.93}, "legLength": -0.27, "armLength": -0.12, "hang": {"m": 5, "f": 6},
        "f": [
            dict(name="Hildra", seed=62, head={"head-square": 0.35, "nose-point-up": 0.15, "mouth-lowerlip-volume-incr": 0.2, **both("eye-scale-incr", 0.15)}, lids={"at": 3.0, "hood": 0.8}, bones=[push((0, -2.4, -3.8), (1.3, 1.5, 1.1), (0, -0.20, 0.10))], age=0.36),
            dict(name="Brynja", seed=610, head={"nose-point-down": 0.25, "head-rectangular": 0.45, "nose-hump-incr": 0.6, "nose-scale-vert-incr": 0.35, "chin-height-incr": 0.25, "mouth-scale-horiz-incr": 0.25, "chin-cleft-incr": 0.3}, lids={"hood": 1.15, "at": 2.6}, bones=[push((5.9, 3.0, -2.2), (1.9, 2.4, 1.3), (0.05, -0.20, 0.15))], age=0.62),
            dict(name="Marrow", seed=647, head={"head-oval": 0.3, "nose-width3-incr": 0.45, "nose-flaring-incr": 0.5, "nose-width2-incr": 0.2, "mouth-upperlip-volume-incr": 0.55, "mouth-lowerlip-volume-incr": 0.5, "mouth-upperlip-height-incr": 0.3}, lids={"at": 4.0, "hood": 0.45}, bones=[push((5.9, 3.0, -2.2), (1.9, 2.4, 1.3), (0.10, -0.15, 0.25))], age=0.42),
            dict(name="Torvi", seed=330, head={"nose-scale-horiz-incr": 0.45, "nose-hump-decr": 0.5, "nose-width1-incr": 0.5, "nose-flaring-incr": 0.35, "mouth-lowerlip-volume-incr": 0.5, "mouth-upperlip-volume-incr": 0.3, "mouth-angles-up": 0.35, "chin-height-decr": 0.25, "eyebrows-trans-down": 0.3, "mouth-scale-horiz-incr": 0.3, "head-diamond": 0.3, "nose-point-up": 0.35, "nose-scale-vert-decr": 0.2, "nose-point-width-incr": 0.2, **both("cheek-bones-incr", 0.3), **both("eye-corner1-up", 0.3)}, lids={"at": 3.2, "hood": 1.0, "peak": 0.5}, bones=[], age=0.34),
        ],
        "m": [
            dict(name="Dorrik", seed=531, head={"nose-scale-vert-incr": 0.2, "nose-point-width-incr": 0.25, "nose-hump-incr": 0.4, "chin-cleft-incr": 0.4}, lids={"hood": 1.1}, bones=[push((6.1, 7.4, -7.2), (2.3, 3.2, 2.6), (0.15, 0, -0.1))], age=0.52),
            dict(name="Haldrun", seed=684, head={"head-rectangular": 0.2, "nose-hump-incr": 0.9, "nose-scale-vert-incr": 0.35, "nose-point-down": 0.1, "nose-volume-decr": 0.3, **both("cheek-volume-decr", 0.35), **both("eye-height2-decr", 0.1)}, lids={"hood": 0.55, "at": 3.0}, bones=[], age=0.72),
            dict(name="Obrek", seed=33, head={"nose-scale-horiz-incr": 0.3, "forehead-nubian-incr": 0.3, "nose-width3-incr": 0.5, "nose-flaring-incr": 0.5, "nose-width1-incr": 0.3, "mouth-upperlip-volume-incr": 0.4, "mouth-lowerlip-volume-incr": 0.4, "head-round": 0.5, "nose-scale-vert-decr": 0.15}, lids={"hood": 1.0, "at": 3.4}, bones=[push((5.9, 3.0, -2.2), (1.9, 2.4, 1.3), (0.10, -0.20, 0.15))], age=0.44),
            dict(name="Stenn", seed=57, head={"nose-scale-vert-decr": 0.35, "mouth-angles-up": 0.4, "head-round": 0.25, "head-fat-incr": 0.2, "nose-point-up": 0.25, "nose-point-width-incr": 0.5, "nose-volume-incr": 0.3, **both("cheek-volume-incr", 0.6)}, lids={"hood": 0.7}, bones=[push((2.9, 0.4, 2.3), (2.4, 2.0, 1.35), (0, 0.35, 0.1))], age=0.34),
        ],
    },
}

# How each one looks. skin, lip: sRGB; iris, hair: linear; style: a hair style of the game's; brow: shape, thickness, fullness, arch (BrowHairs.cpp); beard: beard.STYLES;
# wear: what the pictures dress them in (the game's own garments; cloth, dye), never part of the race.
def look(skin, lip, iris, hair, style, brow, beard=None, wear=(), **more): return dict(skin=skin, lip=lip, iris=iris, hair=hair, style=style, brow=brow, beard=beard, wear=wear, **more)
ELF_COAT, DWARF_COAT = "CardiganLong", "VikingTunic"
LOOKS = {
    "Liriel": look((.845, .715, .650), (.72, .45, .42), (.13, .20, .17), (.52, .42, .28), "SweptLong", ("Soft arch", .8, .9, .4), wear=(("VikingTunic", "Linen", (.20, .26, .20)), ("PantsWool", "Twill", (.10, .09, .07)))),
    "Anvethe": look((.660, .490, .375), (.56, .34, .29), (.16, .11, .035), (.020, .012, .008), "Ponytail", ("High arch", .9, 1.1, .3), wear=(("VikingTunic", "Linen", (.24, .075, .04)), ("PantsWool", "Twill", (.055, .065, .06)))),
    "Sabrae": look((.385, .260, .195), (.37, .20, .175), (.075, .045, .018), (.012, .009, .008), "SweptCurls", ("Rounded", .95, 1.1, .1), wear=(("VikingTunic", "Cotton", (.25, .17, .085)), ("PantsWool", "Twill", (.06, .05, .045)))),
    "Ysolde": look((.860, .695, .625), (.74, .43, .40), (.10, .17, .24), (.26, .085, .022), "SweptWavy", ("Soft arch", .85, .9, .2), wear=(("VikingTunic", "Linen", (.13, .19, .27)), ("PantsWool", "Wool", (.05, .09, .11)))),
    "Corvane": look((.770, .625, .545), (.62, .41, .37), (.12, .17, .22), (.030, .018, .011), "SweptLong", ("Angled", 1.0, 1.1, 0.), wear=(("VikingTunic", "Linen", (.05, .075, .055)), ("PantsWool", "Twill", (.05, .045, .04)))),
    "Ithren": look((.755, .640, .575), (.58, .42, .39), (.20, .17, .09), (.62, .58, .52), "HalfTied", ("Straight", .9, 1.0, 0.), wear=(("ShirtUntucked", "Linen", (.10, .115, .17)), ("PantsWool", "Twill", (.05, .05, .055)))),
    "Oduran": look((.335, .220, .160), (.33, .19, .165), (.060, .036, .016), (.010, .008, .007), "Braid", ("Natural", 1.0, 1.1, 0.), wear=(("VikingTunic", "Cotton", (.16, .085, .05)), ("PantsWool", "Twill", (.045, .04, .04)))),
    "Faelun": look((.800, .635, .530), (.66, .42, .37), (.15, .16, .06), (.21, .12, .050), "Messy", ("Natural", .9, 1.0, .1), wear=(("ShirtUntucked", "Linen", (.40, .38, .30)), ("PantsWool", "Wool", (.075, .07, .05)))),
    "Hildra": look((.800, .590, .505), (.66, .38, .35), (.10, .16, .20), (.24, .075, .018), "SweptShort", ("Soft arch", 1.15, 1.35, .35), plaits="thick", layers=dict(age=.40, freckles=.9, ruddy=.35, weathered=.5, pattern=0), wear=(("VikingTunic", "Wool", (.15, .045, .03)), ("PantsWool", "Twill", (.075, .06, .045)))),
    "Brynja": look((.725, .545, .445), (.58, .37, .33), (.13, .12, .05), (.055, .028, .014), "Braid", ("Angled", 1.2, 1.35, .25), layers=dict(age=.85, freckles=.25, ruddy=.25, weathered=.8, pattern=1, scars={"cheek_r": 1.0}), wear=(("SweaterFisherman", "Knit", (.30, .26, .19)), ("PantsWool", "Wool", (.05, .055, .06)))),
    "Marrow": look((.425, .285, .210), (.40, .215, .185), (.070, .042, .018), (.012, .009, .008), "Afro", ("High arch", 1.1, 1.3, .3), layers=dict(age=.45, freckles=0, ruddy=.1, weathered=.55, pattern=2), wear=(("VikingTunic", "Cotton", (.075, .115, .115)), ("PantsWool", "Twill", (.06, .05, .04)))),
    "Torvi": look((.840, .665, .575), (.70, .42, .39), (.13, .19, .15), (.42, .29, .14), "ShoulderWavy", ("Natural", 1.1, 1.3, .35), layers=dict(age=.45, freckles=.6, ruddy=.22, weathered=.5, pattern=3, scars={"chin_l": 1.0}), wear=(("VikingTunic", "Wool", (.28, .17, .045)), ("PantsWool", "Wool", (.10, .06, .035)))),
    "Dorrik": look((.745, .540, .450), (.58, .36, .32), (.09, .14, .18), (.17, .055, .016), "HalfTied", ("Bushy", 1.5, 1.5, 0.), "Full", layers=dict(age=.65, freckles=.55, ruddy=.7, weathered=.8, pattern=4, scars={"brow_r": 1.0}), wear=(("Tank", "Linen", (.055, .085, .13)), ("PantsWool", "Twill", (.07, .055, .04)))),
    "Haldrun": look((.715, .550, .470), (.55, .38, .34), (.14, .16, .15), (.42, .40, .37), "SweptShort", ("Bushy", 1.6, 1.5, 0.), "Forked", layers=dict(age=1.0, freckles=.35, ruddy=.22, weathered=.9, pattern=5), wear=(("VikingTunic", "Wool", (.17, .04, .03)), ("PantsWool", "Twill", (.06, .055, .05)))),
    "Obrek": look((.455, .310, .230), (.42, .26, .22), (.065, .038, .016), (.014, .010, .008), "NaturalCurls", ("Bushy", 1.3, 1.4, 0.), "Round", layers=dict(age=.6, freckles=0, ruddy=.1, weathered=.8, pattern=6, scars={"nose_r": 1.0}), wear=(("Tank", "Linen", (.20, .17, .12)), ("PantsWool", "Wool", (.055, .05, .045)))),
    "Stenn": look((.790, .595, .505), (.63, .38, .34), (.13, .14, .05), (.40, .24, .095), "Ponytail", ("Bushy", 1.25, 1.3, 0.), "Plaited", layers=dict(age=.45, freckles=.4, ruddy=.35, weathered=.6, pattern=7), wear=(("VikingTunic", "Cotton", (.09, .12, .06)), ("PantsWool", "Twill", (.08, .06, .04)))),
}
