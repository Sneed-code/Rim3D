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
Texture2D<float4> Pic; Texture2D<float2> Deep; SamplerState S; RWTexture2D<float4> Out; float4 Size; float3 Mid; float3 Eye; float3 Fwd; float3 Rgt; float3 Up; float4 P; float2 Centre;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= uint(Size.x) || id.y >= uint(Size.y)) return;
	float2 vp = (float2(id.xy) + 0.5) / Size.xy; float2 dz = Deep[id.xy]; float mine = dz.y;
	float3 at = Eye + (Fwd + Rgt * ((vp.x - 0.5) * Size.z) + Up * ((0.5 - vp.y) * Size.w)) * dz.x;
	TsSeen seen = TimeStopSeen(length(at - Mid), P.x, P.y, P.z);
	float wide = Size.x / Size.y; float2 away = (vp - Centre) * float2(wide, 1.0); away = away / max(length(away), 0.02) / float2(wide, 1.0);
	float still = 1.0 - mine; float2 off = away * seen.Push * still; float2 part = away * seen.Split * still; float3 col;
	col.r = Pic.SampleLevel(S, clamp(vp + off + part, 0.002, 0.998), 0).r; col.g = Pic.SampleLevel(S, clamp(vp + off, 0.002, 0.998), 0).g; col.b = Pic.SampleLevel(S, clamp(vp + off - part, 0.002, 0.998), 0).b;
	col = lerp(col, TsWithout(col), seen.Grey * still); Out[id.xy] = float4(col + seen.Pale * still * (0.35 + 0.65 * col), 1.0);
}'''
dev = spy.Device(type=spy.DeviceType.vulkan, enable_debug_layers=False); mod = dev.load_module_from_source('ts', SRC); K = dev.create_compute_kernel(dev.link_program([mod], [mod.entry_point('MainCS')])); smp = dev.create_sampler(address_u=spy.TextureAddressingMode.clamp_to_edge, address_v=spy.TextureAddressingMode.clamp_to_edge)
eye, to = np.array(J['cam'], float), np.array(J['to'], float); fwd = to - eye; fwd /= np.linalg.norm(fwd); rgt = np.cross(fwd, [0, 0, 1.]); rgt /= np.linalg.norm(rgt); up = np.cross(rgt, fwd); front = lambda s: max(.02, 26 * s + 520 * s ** 3); f3 = lambda q: spy.float3(*[float(x) for x in q])
for f in sorted(os.listdir(WK + '/plates')):
    n = int(f[:4])
    if ONLY and n not in ONLY: continue
    ch = {q: c.pixels for p in OpenEXR.File(f'{WK}/plates/{f}').parts for q, c in p.channels.items()}; c = next(v for q, v in ch.items() if q.endswith('Combined'))[..., :3].astype('f4'); one = lambda e: next(v if v.ndim == 2 else v[..., 0] for q, v in ch.items() if any(x in q for x in e)).astype('f4')
    z = np.minimum(one(('Depth', '.Z')), 3000); idx = one(('IndexOB', 'Object Index')); h, w = z.shape; mine = gaussian_filter((np.abs(idx - 49) < .5).astype('f4'), .45); c = np.clip(c * EXP, 0, None); hot = np.clip(np.minimum(c, 12) - 1., 0, None); s = w / 1280
    c = c + sum(q * np.stack([gaussian_filter(hot[..., i], r * s) for i in range(3)], -1) for q, r in ((.10, 4), (.06, 14))); c = np.clip(c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14), 0, 1) ** (1 / 2.2)
    t = n / J['fps']; off = t - J['stop']; on = t - J['runs']
    if 0 <= off and on < 1.1:
        mid = np.array(J['back'] if on >= 0 else J['frm'], float); q = mid - eye; tw = 36 / J['lens']; th = tw * h / w; cen = (.5 + q @ rgt / (q @ fwd) / tw, .5 - q @ up / (q @ fwd) / th)
        T = spy.TextureUsage; pic = dev.create_texture(width=w, height=h, format=spy.Format.rgba32_float, usage=T.shader_resource, data=np.dstack([c, np.ones((h, w))]).astype('f4')); dz = dev.create_texture(width=w, height=h, format=spy.Format.rg32_float, usage=T.shader_resource, data=np.ascontiguousarray(np.dstack([z, mine]).astype('f4'))); out = dev.create_texture(width=w, height=h, format=spy.Format.rgba32_float, usage=T.unordered_access)
        K.dispatch(thread_count=[w, h, 1], vars=dict(Pic=pic, Deep=dz, S=smp, Out=out, Size=spy.float4(w, h, tw, th), Mid=f3(mid), Eye=f3(eye), Fwd=f3(fwd), Rgt=f3(rgt), Up=f3(up), P=spy.float4(front(10 if on >= 0 else off), front(on) if on >= 0 else 0, GREY, 0), Centre=spy.float2(*cen))); c = out.to_numpy()[..., :3]
    Image.fromarray((np.clip(c, 0, 1) * 255 + .5).astype('u1')).save(f'{OUT}/{n:04d}.jpg', quality=94)
