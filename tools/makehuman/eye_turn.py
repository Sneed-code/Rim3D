"""How an eye turns inside its lids (docs/design/eyes.md). The same maths as EyeTurn.h (Unreal's eye material): change both.

MakeHuman's eye is a ball with a hollow for the iris and, round it, a clear shell. Turning that ball by its face shapes pushes it
through the lids (up to 6 mm). So the ball never turns: the shell, drawn in to the ball's size, is the eye one sees, and each spot
on it works out which spot of a turned eye is there now. Nothing moves, so nothing can come through a lid, at any angle, on any
head.

The eye's own frame: x to the person's left, y forwards, z up. Texture v runs down, as in Unreal."""
import numpy as np

SHELL = np.array([0.9353, 0.9332])          # the shell's middle in the texture; both eyes share the disc, mirrored
SHELL_R = np.array([0, .0029, .0070, .0127, .0190, .0269, .0362, .0452, .0520, .0564])  # rings of the shell: how far out in the texture,
SHELL_AT = np.radians([0, 3.15, 7.5, 12.6, 19.5, 39.2, 62.0, 85.0, 102.0, 113.7])       # how far round the ball,
SHELL_TILT = np.radians([0, 3.2, 8.5, 15.0, 16.5, .5, 1.0, -.4, -1.7, -9.3])            # how its normal leans out there,
SHELL_OVER = np.array([.150, .149, .136, .102, .039, .045, .031, .028, .032, .051])     # and how far it stands off the ball (cm)
BALL_AT = np.radians([0, 5.2, 10.2, 17.2, 22.7, 33.6, 45.2, 61.0, 87.3, 112.5])         # the painted ball: round it,
BALL_R = np.array([0, .020, .041, .076, .106, .161, .199, .233, .254, .280])            # and in the texture (iris edge .111)
LEAN = 0.128                                # the painted eyes are turned in the texture, each the other way
IRIS_R = 0.111
CENTRE = {1: np.array([.293, .713]), -1: np.array([.707, .297])}  # by side: 1 the person's left


def turned_back(v, yaw, pitch):
    """From the eye's own frame into the turned iris's. yaw to the person's right, pitch up (radians)."""
    cy, sy, cp, sp = np.cos(yaw), np.sin(yaw), np.cos(pitch), np.sin(pitch)
    x, f, z = v[..., 0], v[..., 1], v[..., 2]
    a, b = x * cy + f * sy, f * cy - x * sy
    return np.stack([a, b * cp + z * sp, z * cp - b * sp], -1)


def turned(v, yaw, pitch):
    cy, sy, cp, sp = np.cos(yaw), np.sin(yaw), np.cos(pitch), np.sin(pitch)
    x, f, z = v[..., 0], v[..., 1], v[..., 2]
    b, c = f * cp - z * sp, z * cp + f * sp
    return np.stack([x * cy - b * sy, b * cy + x * sy, c], -1)


def shell_frame(uv, side):
    """(direction from the eye's middle, tangent, bitangent, normal) of a spot on the shell, in the eye's own frame."""
    q = uv - SHELL
    r = np.maximum(np.hypot(q[..., 0], q[..., 1]), 1e-6)
    d = q / r[..., None]
    at, tilt = np.interp(r, SHELL_R, SHELL_AT), np.interp(r, SHELL_R, SHELL_TILT)
    k = np.clip(np.searchsorted(SHELL_R, r, "right") - 1, 0, len(SHELL_R) - 2)
    slope = (SHELL_AT[k + 1] - SHELL_AT[k]) / (SHELL_R[k + 1] - SHELL_R[k])
    h = np.sqrt(0.5)
    out = np.stack([(d[..., 0] + d[..., 1]) * h * side, (d[..., 0] - d[..., 1]) * h], -1)       # which way out, x and z
    turn = np.stack([(-d[..., 1] + d[..., 0]) * h * side, (-d[..., 1] - d[..., 0]) * h], -1)    # and a quarter turn on
    s, c = np.sin(at), np.cos(at)
    n = np.stack([out[..., 0] * s, c, out[..., 1] * s], -1)
    e = np.stack([out[..., 0] * c, -s, out[..., 1] * c], -1)
    ct, st = np.cos(tilt)[..., None], np.sin(tilt)[..., None]
    normal, along = n * ct + e * st, e * ct - n * st
    across = np.stack([turn[..., 0], np.zeros_like(s), turn[..., 1]], -1)
    t = along * (d[..., 0] * slope)[..., None] + across * (-d[..., 1] * s / r)[..., None]
    b = along * (d[..., 1] * slope)[..., None] + across * (d[..., 0] * s / r)[..., None]
    t /= np.linalg.norm(t, axis=-1, keepdims=True)
    b -= t * (t * b).sum(-1, keepdims=True)
    b /= np.linalg.norm(b, axis=-1, keepdims=True)
    return n, t, b, normal


def paint(m, side):
    """Where a direction (in the iris's frame) is on the painted eye: offset from the iris's middle, in texture units."""
    s = np.maximum(np.hypot(m[..., 0], m[..., 2]), 1e-6)
    r = np.interp(np.arccos(np.clip(m[..., 1], -1, 1)), BALL_AT, BALL_R)
    return lean(m[..., 0] / s, m[..., 2] / s, side) * r[..., None]


def lean(x, z, side):
    c, s = np.cos(LEAN), np.sin(LEAN) * side
    return np.stack([x * c - z * s, -x * s - z * c], -1)


def look(uv, side, yaw, pitch):
    """The painted eye's texture spot now at the shell's spot uv."""
    return CENTRE[side] + paint(turned_back(shell_frame(uv, side)[0], yaw, pitch), side)
