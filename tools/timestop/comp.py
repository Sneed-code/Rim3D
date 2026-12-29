"""Lays the time stop over film.py's plates with the game's own shader text (TimeStopLook.ush), on the finished picture as the game does:
VK_DRIVER_FILES=/opt/lavapipe/lvp_icd.json python3 comp.py <work> <out folder> [frame,frame..]     GREY=0: with the option off"""
import json, os, sys
import numpy as np, OpenEXR, slangpy as spy
from PIL import Image
from scipy.ndimage import gaussian_filter
HERE = os.path.dirname(os.path.abspath(__file__)); WK, OUT = sys.argv[1:3]; ONLY = {int(x) for x in sys.argv[3].split(',')} if len(sys.argv) > 3 else None; J = json.load(open(WK + '/film.json')); os.makedirs(OUT, exist_ok=True); GREY = float(os.environ.get('GREY', '1')); EXP = float(os.environ.get('EXP', '1'))
look = open(HERE + '/../../game/Plugins/LiveGas/Shaders/Private/TimeStopLook.ush').read().replace('#pragma once', '')
# the lines after TimeStopSeen are those of SpellArtTimeStopCode (SpellArtCommandlet.cpp)
SRC = look + '''
Texture2D<float4> Pic; Texture2D<float2> Deep; SamplerState S; RWTexture2D<float4> Out;
#define MINE(p) Deep.SampleLevel(S, TsOn(p), 0).y
#define SEEN(p) Pic.SampleLevel(S, TsOn(p), 0)
 float4 Size; float3 Mid; float3 Eye; float3 Fwd; float3 Rgt; float3 Up; float4 P; float2 Centre;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= uint(Size.x) || id.y >= uint(Size.y)) return;
	float2 vp = (float2(id.xy) + 0.5) / Size.xy; float2 dz = Deep[id.xy]; float mine = dz.y;
	float3 at = Eye + (Fwd + Rgt * ((vp.x - 0.5) * Size.z) + Up * ((0.5 - vp.y) * Size.w)) * dz.x;
	float3 look1 = at - Eye; float far1 = length(look1); TsSeen seen = TimeStopSeen(Eye - Mid, look1 / far1, far1, P.x, P.y, P.z);
	float wide = Size.x / Size.y; float2 away = (vp - Centre) * float2(wide, 1.0); away = away / max(length(away), 0.05); float2 round1 = float2(-away.y, away.x) / float2(wide, 1.0); away = away / float2(wide, 1.0);
	float2 off = away * seen.Out + round1 * seen.Round; float2 part = away * seen.Split; float3 col = Pic[id.xy].rgb;
	if (mine < 0.99 && MINE(vp + off) > 0.02)
	{
		float2 best = off; bool found = false;
		for (int k = 1; k <= 20 && !found; ++k) for (int d = 0; d < 4 && !found; ++d)
		{
			float2 q = off + float2(d == 0 ? 1.0 : d == 1 ? -1.0 : 0.0, d == 2 ? wide : d == 3 ? -wide : 0.0) * 0.004 * float(k);
			if (MINE(vp + q) <= 0.02) { best = q; found = true; }
		}
		off = best;
	}
	float3 bent; bent.r = SEEN(vp + off + part).r; bent.g = SEEN(vp + off).g; bent.b = SEEN(vp + off - part).b;
	bent = lerp(bent, TsWithout(bent), P.w); bent += seen.Pale * (0.35 + 0.65 * bent);
	Out[id.xy] = float4(lerp(bent, col, mine), 1.0);
}'''
dev = spy.Device(type=spy.DeviceType.vulkan, enable_debug_layers=False); mod = dev.load_module_from_source('ts', SRC); K = dev.create_compute_kernel(dev.link_program([mod], [mod.entry_point('MainCS')])); smp = dev.create_sampler(address_u=spy.TextureAddressingMode.clamp_to_edge, address_v=spy.TextureAddressingMode.clamp_to_edge)
eye, to = np.array(J['cam'], float), np.array(J['to'], float); fwd = to - eye; fwd /= np.linalg.norm(fwd); rgt = np.cross(fwd, [0, 0, 1.]); rgt /= np.linalg.norm(rgt); up = np.cross(rgt, fwd); f3 = lambda q: spy.float3(*[float(x) for x in q])
ss = lambda a, b, x: (lambda u: u * u * (3 - 2 * u))(min(1, max(0, (x - a) / (b - a))))


def field_at(t):  # as UTimeStopSubsystem has it: metres, how hard, grey
    MOST, TREMBLES, EASES, AGAIN = 16., .55, .40, .6; b, s0, r0 = J['begin'], J['stop'], J['runs']
    if t < b: return 0, 0, 0
    if t < s0: p = (t - b) / (s0 - b); return 1.2 + (MOST - 1.2) * ss(0, 1, min(1, max(0, (p - .08) / .92))) ** 1.4, ss(.05, .85, p), 0
    if t >= r0: return MOST + 34 * (t - r0), AGAIN * max(0, 1 - (t - r0) / EASES) ** 2, 0
    k = max(0, 1 - (t - s0) / TREMBLES) ** 2
    return (MOST + 34 * (t - s0), k, 1) if k > 0 else (MOST, AGAIN * ss(0, 1, 1 - (r0 - t) / EASES), 1)


for f in sorted(os.listdir(WK + '/plates')):
    n = int(f[:4])
    if ONLY and n not in ONLY: continue
    ch = {q: c.pixels for p in OpenEXR.File(f'{WK}/plates/{f}').parts for q, c in p.channels.items()}; c = next(v for q, v in ch.items() if q.endswith('Combined'))[..., :3].astype('f4'); one = lambda e: next(v if v.ndim == 2 else v[..., 0] for q, v in ch.items() if any(x in q for x in e)).astype('f4')
    z = np.minimum(one(('Depth', '.Z')), 3000); idx = one(('IndexOB', 'Object Index')); h, w = z.shape; mine = gaussian_filter((np.abs(idx - 49) < .5).astype('f4'), .45); c = np.clip(c * EXP, 0, None); hot = np.clip(np.minimum(c, 12) - 1., 0, None); s = w / 1280
    c = c + sum(q * np.stack([gaussian_filter(hot[..., i], r * s) for i in range(3)], -1) for q, r in ((.10, 4), (.06, 14))); c = np.clip(c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14), 0, 1) ** (1 / 2.2)
    t = n / J['fps']; field, strong, grey = field_at(t)
    if strong > 0 or grey:
        mid = np.array(J['back'] if t > J['stop'] + 2 else J['frm'], float); q = mid - eye; tw = 36 / J['lens']; th = tw * h / w; cen = (.5 + q @ rgt / (q @ fwd) / tw, .5 - q @ up / (q @ fwd) / th)
        T = spy.TextureUsage; pic = dev.create_texture(width=w, height=h, format=spy.Format.rgba32_float, usage=T.shader_resource, data=np.dstack([c, np.ones((h, w))]).astype('f4')); dz = dev.create_texture(width=w, height=h, format=spy.Format.rg32_float, usage=T.shader_resource, data=np.ascontiguousarray(np.dstack([z, mine]).astype('f4'))); out = dev.create_texture(width=w, height=h, format=spy.Format.rgba32_float, usage=T.unordered_access)
        K.dispatch(thread_count=[w, h, 1], vars=dict(Pic=pic, Deep=dz, S=smp, Out=out, Size=spy.float4(w, h, tw, th), Mid=f3(mid), Eye=f3(eye), Fwd=f3(fwd), Rgt=f3(rgt), Up=f3(up), P=spy.float4(max(field, .5), strong, t, grey * GREY), Centre=spy.float2(*cen))); c = out.to_numpy()[..., :3]
    Image.fromarray((np.clip(c, 0, 1) * 255 + .5).astype('u1')).save(f'{OUT}/{n:04d}.jpg', quality=94)
