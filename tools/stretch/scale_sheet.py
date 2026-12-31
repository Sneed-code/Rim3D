"""Makes the sheet that lets scales spread apart (docs/design/skin-stretch.md): for every texel of a kin's scale sheet, how far it is
from the middle of its own scale. The skin material moves a scale back to its true size with it when the skin is stretched.
    python3 tools/stretch/scale_sheet.py <T_Kin<Kin>Scales_<Body>.png> <out.png>
Out: R, G the way to the middle in texels (128 none, one step a texel), B 0 where there is no scale, 51 at a scale's rim to 255
up to four texels inside it, smoothed: read smoothly it gives a scale that has been let apart a clean edge."""
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

REACH = 126.5           # texels: a texel further than this from its scale's middle belongs to no scale (bare skin, one big plate)
SMALLEST = 12           # texels in a scale


def middles(number):
    """Each texel's scale and each scale's middle, from the sheet's number per scale."""
    h, w = number.shape
    at = np.arange(h * w).reshape(h, w)
    across, down = number[:, 1:] == number[:, :-1], number[1:] == number[:-1]
    a = np.r_[at[:, :-1][across], at[:-1][down]]
    b = np.r_[at[:, 1:][across], at[1:][down]]
    n, own = connected_components(coo_matrix((np.ones(len(a), bool), (a, b)), (h * w, h * w)), directed=False)
    count = np.bincount(own, minlength=n)
    y, x = np.divmod(np.arange(h * w), w)
    return own, count, np.bincount(own, x, n) / count, np.bincount(own, y, n) / count, x, y


def main():
    number = np.asarray(Image.open(sys.argv[1]))[..., 0]
    own, count, mx, my, x, y = middles(number)
    dx, dy = mx[own] - x, my[own] - y
    far = np.zeros(len(count))
    np.maximum.at(far, own, np.maximum(np.abs(dx), np.abs(dy)))
    scale = ((far < REACH) & (count >= SMALLEST))[own]
    out = np.full((*number.shape, 3), 128, "u1")
    out[..., 0] = np.where(scale, np.round(dx) + 128, 128).reshape(number.shape)
    out[..., 1] = np.where(scale, np.round(dy) + 128, 128).reshape(number.shape)
    rim = np.zeros(number.shape, bool)
    for shift in ((0, 1), (1, 0), (0, -1), (-1, 0)):
        rim |= number != np.roll(number, shift, (0, 1))
    inside = gaussian_filter(np.minimum(distance_transform_edt(~rim), 6).astype("f4"), 1.1)
    deep = np.zeros(len(count))
    np.maximum.at(deep, own, inside.ravel())
    deep = np.clip(1.2 * deep[own], 0.5, 4).reshape(number.shape)       # small scales reach their full height too
    out[..., 2] = np.where(scale.reshape(number.shape), 51 + np.clip(inside / deep, 0, 1) * 204, 0)
    Image.fromarray(out).save(sys.argv[2], compress_level=3)
    print("scales", int(((far < REACH) & (count >= SMALLEST)).sum()), "covered", round(float(scale.mean()), 3))


main()
