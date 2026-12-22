# Python mirror of colony::entry (EntryHeat.h) and the sheath shaping used by M_EntrySheath, for cloud previews.
import math
RHO0, H = 1.225, 7200.0
def air_density(h): return RHO0 * math.exp(-max(0.0, h) / H)
def air_temp(h):
    h = min(max(h, 0.0), 86000.0)
    if h < 11000: return 288.15 - 0.0065 * h
    if h < 20000: return 216.65
    if h < 32000: return 216.65 + 0.001 * (h - 20000)
    if h < 47000: return 228.65 + 0.0028 * (h - 32000)
    if h < 51000: return 270.65
    if h < 71000: return 270.65 - 0.0028 * (h - 51000)
    return 214.65 - 0.002 * (h - 71000)
def sound(h): return math.sqrt(1.4 * 287.05 * air_temp(h))
def flux(rho, rn, v): return 1.7415e-4 * math.sqrt(rho / max(0.05, rn)) * v ** 3
def eq_k(q): return (q / (5.670374e-8 * 0.85) + 288.0 ** 4) ** 0.25
def standoff(rn, m): m = max(1.05, m); return rn * 0.143 * math.exp(3.24 / (m * m))
def curvature(rn, m): m = max(1.05, m); return rn * 1.143 * math.exp(0.54 / (m - 1) ** 1.2)
def shock_r(d, rc, cone):
    d = max(0.0, d); tb = math.tan(math.radians(min(max(cone, 1), 80))); rc = max(1e-3, rc)
    a = 1 + d * tb * tb / rc
    return rc / tb * math.sqrt(max(0.0, a * a - 1))
def smooth(e0, e1, x):
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0); return t * t * (3 - 2 * t)
R = dict(glowFluxOn=3e4, glowFluxFull=2e6, ionStartMps=1800, ionFullMps=4000, wakeWidthsMin=4, wakeWidthsMax=28,
         minConeDeg=9, hullMaxK=3200, hullGlowFromK=800, smokeFromK=650, smokeFullK=1700)
def evaluate(length, width, height, v, h, blunt=1.0):
    rn = max(0.05, 0.5 * min(width, height) * blunt)
    rho = air_density(h); mach = v / sound(h); q = flux(rho, rn, v)
    glow = 0.0
    if q > R['glowFluxOn']:
        glow = min(max(math.log(q / R['glowFluxOn']) / math.log(R['glowFluxFull'] / R['glowFluxOn']), 0), 1)
    plasma = glow * smooth(R['ionStartMps'], R['ionFullMps'], v)
    out = dict(rho=rho, mach=mach, flux=q, plasma=plasma, hullK=min(R['hullMaxK'], eq_k(q)), rn=rn)
    if mach > 1:
        out.update(standoff=standoff(rn, mach), rc=curvature(rn, mach), cone=max(R['minConeDeg'], math.degrees(math.asin(1 / mach))))
    else:
        out.update(standoff=0.0, rc=rn, cone=90.0)
    across = max(width, height)
    out['wake'] = across * (R['wakeWidthsMin'] + (R['wakeWidthsMax'] - R['wakeWidthsMin']) * plasma) if plasma > 0 else 0.0
    return out
def blackbody(k):
    t = min(max(k, 1000), 40000) / 100.0
    if t <= 66:
        r = 1.0; g = 0.3900816 * math.log(t) - 0.6318414; b = 0.0 if t <= 19 else 0.5432068 * math.log(t - 10) - 1.1962541
    else:
        r = 1.2929362 * (t - 60) ** -0.1332048; g = 1.1298909 * (t - 60) ** -0.0755148; b = 1.0
    c = [min(max(x, 0), 1) ** 2.2 for x in (r, g, b)]; m = max(max(c), 1e-4)
    return [x / m for x in c]

# The sheath shaping (M_EntrySheath's vertex offset): layer params (push, shock, share, pinch).
LAYERS = {
    'sheath': dict(push=1.0, shock=0.0, share=0.30, pinch=0.30),
    'shock':  dict(push=1.0, shock=1.0, share=0.12, pinch=1.0),
    'wake':   dict(push=1.3, shock=0.0, share=1.00, pinch=0.85),
}
def shape(p, centre, nose, F, radius, look, layer):
    """p, centre, nose: 3-tuples (m); F unit flight dir. Returns new point and t (0 nose .. 1 wake end)."""
    L = LAYERS[layer]
    rel = [p[i] - nose[i] for i in range(3)]
    s = -sum(rel[i] * F[i] for i in range(3))
    radial = [rel[i] + F[i] * s for i in range(3)]
    r = math.sqrt(sum(x * x for x in radial)); rd = [x / r for x in radial] if r > 1e-6 else [0, 0, 0]
    c = [p[i] - centre[i] for i in range(3)]; cl = math.sqrt(sum(x * x for x in c)) or 1.0
    cd = sum(c[i] * F[i] for i in range(3)) / cl
    wind = max(0.0, cd); lee = max(0.0, -cd) ** 1.5
    d = look['standoff'] + 0.03 * radius
    s2 = s - d * wind * L['push']
    r2 = r + d * (0.5 + 0.5 * wind) * L['push']
    s2 += look['wake'] * L['share'] * lee
    if L['shock'] > 0:
        r2 = max(r2, shock_r(s2 + d, look['rc'], look['cone']))
    r2 *= 1.0 + (L['pinch'] - 1.0) * lee
    q = [nose[i] - F[i] * s2 + rd[i] * r2 for i in range(3)]
    return q, s2
