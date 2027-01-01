"""Do the live gas's and the ice's shader files compile? Without Unreal: VK_DRIVER_FILES=/opt/lavapipe/lvp_icd.json python3 tools/spellfx/shaders.py
Needs pip install slangpy and any Vulkan driver (lavapipe will do). Every kernel of LiveGas.usf, then the looks (LiveGasLook.ush, IceLook.ush, SpellStreak.ush, CycloneLook.ush, SingularityLook.ush, TimeStopLook.ush, MeteorLook.ush, VolcanoLook.ush, VolcanoRock.ush, RootLook.ush, BlizzardLook.ush)."""
import os, re, sys
import slangpy as spy
D = os.path.dirname(os.path.abspath(__file__)) + '/../../game/Plugins/LiveGas/Shaders/Private/'
read = lambda f: open(D + f).read()
kernels, usf = read('LiveGasKernels.ush'), read('LiveGas.usf')
usf = usf.replace('#include "/Engine/Public/Platform.ush"', '').replace('#include "/Plugin/LiveGas/Private/LiveGasKernels.ush"', kernels)
device = spy.Device(type=spy.DeviceType.vulkan, enable_debug_layers=False)
bad = 0


def build(name, src):
    global bad
    try:
        m = device.load_module_from_source('m' + name, src); device.link_program([m], [m.entry_point('MainCS')]); print(name, 'ok')
    except Exception as e: bad += 1; print(name, 'FAILED', str(e)[:1500])


names = re.findall(r'#(?:el)?if LIVEGAS_WHICH == (\d+)\n#define LIVEGAS_KERNEL (\w+)', usf)
for i, n in names:
    if len(sys.argv) < 2 or n in sys.argv[1:]: build(n, f'#define LIVEGAS_WHICH {i}\n' + usf.replace('[numthreads', '[shader("compute")]\n[numthreads'))
look = read('LiveGasLook.ush').replace('#pragma once', ''); streak = re.sub(r'#include .*', '', read('SpellStreak.ush')); ice = re.sub(r'#include .*', '', read('IceLook.ush')).replace('#pragma once', '')
v = 'float3(id)'
build('looks', look + ice + streak + '''
RWTexture2D<float4> Out; Texture3D A; Texture3D B; SamplerState S; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	float3 v = float3(id) * 0.01 + P.xyz;
	float4 o = LiveCold(A, S, B, S, v, normalize(v), 10.0, P.xyz, 9.6, Q.xyz, P.w, Q.w, 0.08, P.w, 90.0, Q.xyz, Q.xyz, Q.xyz);
	o += LiveGas(A, S, B, S, v, normalize(v), 10.0, P.xyz, 9.6, P, 0.08, P.w, 90.0, 0.5, 3.0, Q.xyz, Q.xyz, Q.xyz, Q.xyz, Q.xyz);
	o += LiveInk(A, S, B, S, v, normalize(v), 10.0, P.xyz, 15.0, 0.1, P.w, 90.0, Q.w, P.x, Q.xyz, Q.xyz, Q.xyz);
	o += LiveMiasma(A, S, B, S, v, normalize(v), 10.0, P.xyz, 17.0, 2.2, P.x, P.y, 2.0, P.w, 0.05, P.w, 90.0, Q.xyz, Q.xyz, Q.xyz, Q.xyz);
	o += LiveGloom(A, S, B, S, v, normalize(v), 10.0, P.xyz, 4.1, Q.xyz, 1.6, P.w, 90.0, Q.xyz, Q.xyz, Q.xyz) + LiveNova(A, S, B, S, v, normalize(v), 10.0, P.xyz, 18.4, 2.3, P.x, P.y, 6.0, 0.5, P.w, P.x, 90.0, Q.xyz, Q.xyz, Q.xyz);
	o += SpellStreak(v, normalize(v), 10.0, normalize(Q.xyz), 9.0, P.x, P.y, 60.0, 0.5, P.z, P.w, 1.0, 40.0, Q.xyz, Q.xyz);
	o += IceBody(v, normalize(v), Q.xyz, P.x, P.y, P.z, P.w) + float4(IceBump(v, Q.xyz, P.x, P.y, P.z), IceRough(v, P.x, P.y)) + float4(IceGrow(v, P.x, P.y, P.z), 1.0);
	Out[id.xy] = o;
}''')
build('cyclone', read('CycloneLook.ush').replace('#pragma once', '') + '''
RWTexture2D<float4> Out; Texture3D A; SamplerState S; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	float3 v = float3(id) * 0.01 + P.xyz;
	Out[id.xy] = CycloneLook(A, S, v, normalize(v), 900.0, P.x, P.y, P.z, 1.0, P.w, Q.x, Q.y, Q.z, Q.w, 1.0, 72.0, 0.5, normalize(P.xyz), Q.xyz, Q.xyz, Q.xyz);
}''')
build('volcano', '#define Texture2DSample(t, s, uv) t.SampleLevel(s, uv, 0.0)\n' + read('VolcanoLook.ush').replace('#pragma once', '') + '''
RWTexture2D<float4> Out; Texture3D A; Texture2D B; SamplerState S; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	float3 v = float3(id) * 0.01 + P.xyz;
	VoSkin k = LavaSkin(A, S, B, S, v.xy, Q.xy, P.x, P.y, P.z, P.w);
	Out[id.xy] = float4(k.Hue + k.Glow + k.Height, k.Rough + k.Open) + float4(ClotGlow(A, S, v.xy, P.x), 1.0)
		+ VolcanoPlume(A, S, v, normalize(v), 900.0, P.x, P.y, P.z, 1.0, P.w, Q.xy, Q.z, 0.3, 0.0, 64.0, 0.5, normalize(P.xyz), Q.xyz, Q.xyz);
}''')
build('blizzard', read('CycloneLook.ush').replace('#pragma once', '') + re.sub(r'#include .*', '', read('BlizzardLook.ush')).replace('#pragma once', '') + '''
RWTexture2D<float4> Out; Texture3D A; Texture2D B; SamplerState S; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	float3 v = float3(id) * 0.01 + P.xyz;
	Out[id.xy] = BlizzardLook(A, S, B, S, Q.xyz, v, normalize(v), 90.0, 5.0, 7.0, P.x, P.y, P.z, P.w, 0.3, 40.0, 0.5, 0.001, normalize(P.xyz), Q.xyz, Q.xyz)
		+ BlRime(A, S, v, normalize(Q.xyz), BlGroundRime(A, S, v, 5.0, P.x, 0.3), BlDrift(A, S, v, 5.0, 0.3), Q.xyz) + BlRimeHigh(A, S, v, normalize(Q.xyz), P.x, P.y, P.z) + BlBodyRime(A, S, v, normalize(Q.xyz), P.x, P.y);
}''')
build('wave', read('CycloneLook.ush').replace('#pragma once', '') + re.sub(r'#include .*', '', read('WaveLook.ush')).replace('#pragma once', '') + '''
RWTexture2D<float4> Out; Texture3D A; Texture2D B; SamplerState S; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	float3 v = float3(id) * 0.01 + P.xyz; float4 shape = float4(3.0, 11.0, 36.0, 1.0 / 72.0); float2 up; float4 skin;
	float3 w = WvPoint(B, S, B, S, A, S, v.xy, shape, P.w, 0.3, up);
	float3 n = WvSkin(B, S, B, S, A, S, v.xy, WvNormal(B, S, B, S, A, S, v.xy, shape, P.w, 0.3), up, shape, P.w, 0.3, 0.01, skin);
	Out[id.xy] = float4(w + n, up.x) + skin + WvSpray(B, S, B, S, A, S, v, normalize(v), 90.0, P.xyz, Q.xyz, shape, P.w, 0.3, 40.0, 0.5, normalize(P.xyz), Q.xyz, Q.xyz);
}''')
build('roots', read('RootLook.ush').replace('#pragma once', '') + '''
RWTexture2D<float4> Out; Texture2D A; SamplerState ASampler; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	float3 v = float3(id) * 0.01 + P.xyz;
	RtLook k = RootBark(A, ASampler, A, ASampler, v.xy, P.xy, Q.xy, v, normalize(Q.xyz), P.xyz, Q.xyz, P.x, P.y, P.z);
	RtLook s = RootSoil(A, ASampler, A, ASampler, v, normalize(Q.xyz), P.xyz, Q.xyz);
	Out[id.xy] = float4(k.Hue + s.Hue, k.Height + s.Height + k.Rough + s.Rough + k.Hollow + s.Hollow);
}''')
build('volcano rock', read('VolcanoRock.ush').replace('#pragma once', '') + '''
RWTexture2D<float4> Out; Texture2DArray A; SamplerState S; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	VrRock k = VolcanoRock(A, S, float3(id) * 0.01 + P.xyz, normalize(Q.xyz), P.xyz * 0.001, Q.xyz * 0.001, P.w, Q.w);
	Out[id.xy] = float4(k.Hue + k.Bump, k.Rough + k.Shine + k.Hollow);
}''')
build('singularity', '''
float4 AtScreen(float3 p) { return float4(p, 1.0); }
#define SG_ARGS float4 SgEye,
#define SG_SCREEN(p) AtScreen((p) - SgEye.xyz).xyz
#define SG_DEPTH(uv) (uv.x * 9.0)
''' + read('SingularityLook.ush').replace('#pragma once', '') + '''
RWTexture2D<float4> Out; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	float3 v = float3(id) * 0.01 + P.xyz;
	SgSeen o = SingularityLook(float4(v, 1.0), v, normalize(v), normalize(Q.xyz), 900.0, P.x, P.y, P.w, 90.0, P.z, 0.5);
	Out[id.xy] = float4(o.Behind, o.Bent, o.Black);
}''')
build('timestop', read('TimeStopLook.ush').replace('#pragma once', '') + '''
RWTexture2D<float4> Out; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	TsSeen o = TimeStopSeen(P.xyz, normalize(Q.xyz), P.x * float(id.x), P.y, P.z, P.w);
	Out[id.xy] = float4(TsWithout(Q.xyz) + o.Out + o.Round, o.Split + o.Pale);
}''')
build('surge', '''
float4 AtScreen(float3 p) { return float4(p, 1.0); }
#define SU_ARGS Texture3D SuGrain, SamplerState SuGrainSampler, float4 SuEye,
#define SU_PASS SuGrain, SuGrainSampler, SuEye,
#define SU_NOISE(q) SuGrain.SampleLevel(SuGrainSampler, (q), 0.0).xy
#define SU_SCREEN(p) AtScreen((p) - SuEye.xyz).xyz
#define SU_DEPTH(uv) (uv.x * 9.0)
''' + read('SurgeLook.ush').replace('#pragma once', '') + '''
RWTexture2D<float4> Out; Texture3D A; SamplerState S; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	float3 v = float3(id) * 0.01 + P.xyz;
	SuSeen o = SurgeLook(A, S, float4(v, 1.0), v, normalize(v), normalize(Q.xyz), 900.0, normalize(P.xy), P.x, P.y, P.z, P.w, Q.x, 60.0, 0.5, normalize(P.xyz), Q.xyz, Q.xyz, Q.xyz, Q.w);
	Out[id.xy] = o.Look + float4(o.Behind, o.Bent, 0.0);
}''')
build('meteor', look + '#define MT_OUT(t) out t\n' + read('MeteorLook.ush').replace('#pragma once', '') + '''
RWTexture2D<float4> Out; float4 P; float4 Q;
[shader("compute")] [numthreads(8, 8, 1)] void MainCS(uint3 id : SV_DispatchThreadID)
{
	float3 v = float3(id) * 0.01 + P.xyz;
	float3 n = normalize(v);
	Out[id.xy] = MeteorTrail(v, n, 900.0, float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0), normalize(Q.xyz), P.x, P.y, P.z, P.w, Q.x, Q.y, Q.xyz, 48.0, 0.5, Q.w, n, Q.xyz, Q.xyz)
		+ MeteorEarth(v, n, 900.0, P.x, P.y, Q.xyz, P.z, 72.0, 0.5, n, Q.xyz, Q.xyz, Q.xyz, P.xyz, Q.w) + float4(MeteorGlow(v, P.w), 1.0)
		+ MeteorPall(v, n, 900.0, P.x, P.y, Q.xyz, P.z, Q.w, 56.0, 0.5, n, Q.xyz, Q.xyz, P.xyz)
		+ float4(MeteorSoil(Q.xyz, 0.2, v, n, P.x, P.y, P.z, Q.xyz, Q.w) + MeteorEmbers(v, P.x, P.y, P.w), 0.0);
}''')
sys.exit(bad > 0)
