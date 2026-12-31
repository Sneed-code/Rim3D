"""tools/mocap/pair/rule.py (the pair rule) beside this folder's own rule.py."""
import importlib.util, os
from paths import REPO
_s=importlib.util.spec_from_file_location('pair_rule',REPO+'/tools/mocap/pair/rule.py'); _m=importlib.util.module_from_spec(_s); _s.loader.exec_module(_m)
Two,MOT,clip,pair=_m.Two,_m.MOT,_m.clip,_m.pair
