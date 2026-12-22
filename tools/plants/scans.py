"""
Plants that are complete photo scans (Quixel Megascans, each variant with its own four detail levels).
name: (scan id, where it grows, ages it can show). Small variants serve as young plants, the largest as old ones; dying and
dead ones are the same plants dried out by their material.
"""
ALL = "young grown old dying dead"
LIVE = "young grown old dying"
SCANS = {
    "SpiderPlant": ("sjskm", "Ground", LIVE), "FeatherPalmSeedling": ("ukgkcilia", "Ground", LIVE),
    "BeechFern": ("vmkpdbeia", "Ground", ALL), "BirdOfParadise": ("wfypeifha", "Ground", LIVE), "BrackenFern": ("seeow", "Ground", ALL),
    "CannaLily": ("ud0mcinia", "Ground", ALL), "PinkWaterLily": ("uc2jdibia", "Water", LIVE), "WhiteWaterLily": ("uc2kajgia", "Water", LIVE),
    "BroadBlade": ("shdmr", "Ground", LIVE), "CatPalm": ("tjejafeia", "Ground", ALL), "SlenderFanPalm": ("ud4geejja", "Ground", ALL),
    "SwordFern": ("rhdso", "Ground", ALL), "TiPlant": ("selns", "Ground", LIVE), "UnderstoreyFanPalm": ("sesmj", "Ground", ALL),
    "ArchingFern": ("rmasg", "Ground", ALL), "ShieldFern": ("sbsly", "Ground", ALL), "CreekReed": ("sjllx", "Ground", ALL),
    "GingerLily": ("ud5fffgja", "Ground", ALL), "TorchGinger": ("sgbmm", "Ground", ALL), "JungleGinger": ("sgbms", "Ground", ALL),
    "MatGrass": ("wiljearqx", "Ground", ALL), "LadyFern": ("wdvlditia", "Ground", ALL), "MangroveFern": ("tkytbjdia", "Ground", ALL),
    "CreepingVine": ("sfqns", "Ground", LIVE), "MoneyVine": ("uchmfdyia", "Ground", LIVE), "RubberBush": ("sklku", "Ground", LIVE),
    "FloweringRubberBush": ("xffhfekia", "Ground", LIVE), "Taro": ("sjli7", "Ground", ALL), "ToadRush": ("vdtmcbeia", "Ground", ALL),
    "ForestPalm": ("rkqjj", "Ground", ALL), "TuftGrass": ("vczndjqja", "Ground", ALL), "SeedGrass": ("vlkhcbxia", "Ground", ALL),
    "CutleafArum": ("siroz", "Ground", LIVE), "ZamiaPalm": ("ulrtcjsia", "Ground", ALL), "GroundIvy": ("xfcnebhqx", "Ground", LIVE),
    "WallIvy": ("rkeit", "TrunkSide", LIVE), "DeadBrush": ("vdknafgha", "Ground", "dead"), "DeadScrub": ("vdknbbuha", "Ground", "dead"),
    "LeafLitter": ("rbtpo", "Ground", "dead"), "BrownLitter": ("rbrka", "Ground", "dead"), "FineLitter": ("rbtnz", "Ground", "dead"),
}
# Solid scans with one detail level; the others are made by thinning the mesh.
SOLIDS = {
    "MossyTreeLog": ("rdkeg", "Ground", "dead"), "FallenDeadTree": ("qletl", "Ground", "dead"), "MossyBranch": ("tjrtcibda", "Ground", "dead"),
    "RottenChunk": ("ue4gfiuga", "Ground", "dead"), "FallenPalmTrunk": ("ue1ifg0fa", "Ground", "dead"), "FallenPalmTrunkPale": ("ufefdakga", "Ground", "dead"),
    "LogMushrooms": ("pdvv2", "LogTop", "grown"),
}
# Flat scans of wall climbers, wrapped round a trunk of this radius in metres so they hug it.
WRAP = {"WallIvy": 0.4}
# Strands scanned hanging, which can't lie on the ground: taller than this many metres is left out.
LOW = {"GroundIvy": 0.4}
