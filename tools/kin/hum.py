"""Helpers the shaping scripts share: a mesh's faces from a dump, and a quick clay picture."""
import numpy as np
def faces(D,k):
    s=np.r_[0,np.cumsum(D[k+'_ls'])]; v=D[k+'_lv']; return [tuple(map(int,v[a:b])) for a,b in zip(s[:-1],s[1:])]
def scene(*a,**k): pass
