#pragma once

// The tropical clouds (M_TropicalSky, SkyArtCommandlet.cpp; docs/design/tropical-sky.md): cumulus, rain sheets and
// cumulonimbus with anvils and rain curtains from one rule, in three bands across the wind's path (what is leaving, here
// and coming: colony::SkyScene). The engine's volumetric cloud marches it. Two entry points: Coarse, cheap, run at every
// step (the engine skips the rest where x is 0), and Fine, which eats the edges away and gives the medium.
//
// Kilometres throughout; P is from the map's middle, x north and y east, z the height above the map's ground.
//   LookA (cover, base, top, extinction per metre), LookB (heap, anvil, cirrus, rain): SkyWeather.h's CloudLook.
//   Edge (leaving edge, its width, coming edge, its width); Travel (the wind's way x, y; detail 0 or 1; curtains 0 or 1);
//   Drift (the noise's own slow travel x, y, and its slow boil z).
//
// Written in the part of HLSL that is also C++ (float2/float3/float4 constructors, .x/.y/.z/.w, no swizzles), so
// tools/sky_preview/sky_preview.cpp renders the same code to a picture without Unreal. The CLOUD_NOISE words stand for the
// noise texture (CloudNoise.h): SkyArtCommandlet.cpp and the preview each put in their own way of reading it.

static const TCHAR* const CloudShaderCode = TEXT(R"HLSL(
struct CloudFns
{
	float Ramp(float a, float b, float x)
	{
		float t = saturate((x - a) / max(b - a, 0.0001));
		return t * t * (3.0 - 2.0 * t);
	}
	float4 Mix(float4 a, float4 b, float t)
	{
		return a + (b - a) * t;
	}
)HLSL")
TEXT(R"HLSL(
	// x: the cloud's density before its edges are eaten away, 0 to 1. y: the rain's. z: the ice cloud's. w: how heaped it is.
	float4 Coarse(CLOUD_NOISE_ARGS float3 P, float4 LeaveA, float4 LeaveB, float4 HereA, float4 HereB, float4 ComeA, float4 ComeB, float4 Edge, float4 Travel, float3 Drift)
	{
		float3 Q = float3(P.x - Drift.x, P.y - Drift.y, P.z);
		// The lie of the big cells, 30 km a repeat, and the edges' own wander.
		float4 Wide = CLOUD_NOISE(float3(Q.x / 41.0, Q.y / 41.0, 0.31 + Drift.z * 0.002));
		float4 Cell = CLOUD_NOISE(float3(Q.x / 67.0 + 0.37, Q.y / 67.0 + 0.11, 0.77));
		float Upwind = -(P.x * Travel.x + P.y * Travel.y) + (Wide.x - 0.45) * 9.0;
		float ToHere = Ramp(Edge.x - Edge.y, Edge.x + Edge.y, Upwind);
		float ToCome = Ramp(Edge.z - Edge.w, Edge.z + Edge.w, Upwind);
		float4 A = Mix(Mix(LeaveA, HereA, ToHere), ComeA, ToCome);
		float4 B = Mix(Mix(LeaveB, HereB, ToHere), ComeB, ToCome);

		// How high this spot's heap has grown: a sheet is level, heaps differ from cell to cell.
		float4 Tower = CLOUD_NOISE(float3(Q.x / 23.0 + 0.6, Q.y / 23.0, 0.12 + Drift.z * 0.004));
		float Grown = Ramp(0.4, 0.68, Cell.x * 0.3 + Wide.x * 0.3 + Tower.x * 0.4 + (A.x - 0.5) * 0.2);
		float Tall = A.y + (A.z - A.y) * (1.0 - B.x * 0.72 * (1.0 - Grown));
		float T = (P.z - A.y) / max(Tall - A.y, 0.05);
		float Ice = 0.0;
		// Thin cirrus, combed out along the wind.
		if (B.z > 0.01 && P.z > 10.2 && P.z < 11.8)
		{
			float Along = Q.x * Travel.x + Q.y * Travel.y;
			float Across = Q.y * Travel.x - Q.x * Travel.y;
			float4 Comb = CLOUD_NOISE(float3(Along / 61.0, Across / 17.0 + Wide.x * 0.35, 0.52));
			float4 Hair = CLOUD_NOISE(float3(Along / 29.0 + Comb.y * 0.12, Across / 2.3 + Comb.x * 0.9, 0.18));
			float Patch = Ramp(0.62 - 0.3 * B.z, 0.86 - 0.3 * B.z, Comb.x);
			Ice = Patch * (0.12 + 0.88 * Ramp(0.4, 0.8, Hair.x)) * (0.5 + 0.5 * Hair.y) * Ramp(10.2, 10.8, P.z) * (1.0 - Ramp(11.0, 11.8, P.z));
		}
		float Rain = 0.0;
		// Curtains of rain under the heaviest cells, streaked, leaning behind the wind that carries the cloud.
		if (B.w > 0.01 && Travel.w > 0.5 && P.z < A.y + 0.3)
		{
			float Lean = (A.y - P.z) * 0.35;
			float RX = Q.x + Travel.x * Lean;
			float RY = Q.y + Travel.y * Lean;
			float4 Shaft = CLOUD_NOISE(float3(RX / 23.0, RY / 23.0, 0.6));
			float4 Streak = CLOUD_NOISE(float3(RX / 5.0, RY / 5.0, 0.4 + P.z / 60.0));
			Rain = B.w * Ramp(0.36, 0.62, Shaft.x * 0.7 + Grown * 0.3) * (0.45 + 0.9 * Streak.x) * Ramp(-0.5, 0.05, P.z);
		}
		float Body = 0.0;
		if (T > 0.0 && T < 1.0)
		{
			// Flat bases; a heap's rounded crown, a sheet's soft top.
			float Foot = Ramp(0.0, 0.05 + 0.1 * (1.0 - B.x), T);
			float Crown = Mix(float4(1.0 - Ramp(0.6, 1.0, T), 0.0, 0.0, 0.0), float4(pow(saturate(1.0 - T), 0.45), 0.0, 0.0, 0.0), B.x).x;
			// Storm cloud is one mass from its towers' feet up; between the towers it thins out.
			float Cover = saturate(A.x * (0.55 + 0.7 * Grown));
			float3 At = float3(Q.x / 13.0, Q.y / 13.0, P.z / 13.0 + Drift.z * 0.01);
			float N = CLOUD_NOISE(At).x;
			// Taller clouds are carved more finely than they are wide, or a storm would be one smooth block.
			float N2 = CLOUD_NOISE(float3(Q.x / 4.1 + 0.3, Q.y / 4.1, P.z / 4.1 + 0.2)).x;
			N = N * 0.62 + N2 * 0.38;
			float Need = 1.0 - Cover * Crown;
			Body = saturate((N - Need * 0.82) / 0.2) * Foot;
		}
		// The anvil: one wide icy sheet at the storm's top, blown out ahead of it by the high wind, combed along it, so thin
		// that the sky shows through its rim.
		if (P.z > 8.0 && LeaveB.y + HereB.y + ComeB.y > 0.01)
		{
			float ThenHere = Ramp(Edge.x - 5.0, Edge.x + 5.0, Upwind + 13.0 * (HereB.y - LeaveB.y));
			float ThenCome = Ramp(Edge.z - 5.0, Edge.z + 5.0, Upwind + 13.0 * (ComeB.y - HereB.y));
			float Hold = LeaveB.y + (HereB.y - LeaveB.y) * ThenHere;
			Hold = Hold + (ComeB.y - Hold) * ThenCome;
			float Top = max(LeaveA.z * LeaveB.y, max(HereA.z * HereB.y, ComeA.z * ComeB.y));
			float Up = P.z / max(Top, 1.0);
			float Along = Q.x * Travel.x + Q.y * Travel.y;
			float Across = Q.y * Travel.x - Q.x * Travel.y;
			float4 Sheet = CLOUD_NOISE(float3(Along / 43.0, Across / 14.0, P.z / 23.0));
			float4 Wisp = CLOUD_NOISE(float3(Along / 19.0, Across / 3.7 + Sheet.x * 0.6, 0.64));
			float Thick = Ramp(0.84 - 0.1 * Hold, 0.93, Up) * (1.0 - Ramp(0.94, 1.0, Up));
			Ice = max(Ice, 8.0 * saturate((Sheet.x * 0.7 + Wisp.x * 0.3 + 0.62 * Hold - 0.72) / 0.5) * (0.4 + 0.6 * Wisp.x) * Thick * Hold);
		}
		return float4(Body, Rain, Ice, B.x);
	}
)HLSL")
TEXT(R"HLSL(
	// Extinction per metre at a spot, from what Coarse found there. Shade: over 0 on the way to the light (no fine detail).
	float Fine(CLOUD_NOISE_ARGS float3 P, float4 Found, float4 LeaveA, float4 HereA, float4 ComeA, float4 Edge, float4 Travel, float3 Drift, float Shade)
	{
		float D = Found.x;
		if (D > 0.001 && Travel.z > 0.5 && Shade <= 0.0)
		{
			float3 At = float3((P.x - Drift.x) / 1.7, (P.y - Drift.y) / 1.7, P.z / 1.7 + Drift.z * 0.05);
			float4 Puff = CLOUD_NOISE(At);
			float Eat = Puff.y * 0.5 + Puff.z * 0.3 + Puff.w * 0.2;
			// Far off, the steps are longer than the puffs: they fade to their middle, or distant cloud would crawl with specks.
			float Far = Ramp(5.0, 24.0, max(P.x, -P.x) + max(P.y, -P.y));
			Eat = Eat + (0.5 - Eat) * Far * 0.85;
			// Wisps at the foot, cauliflower at the crown.
			Eat = (1.0 - Eat) * (0.28 + 0.4 * Found.w);
			D = saturate((D - Eat) / max(1.0 - Eat, 0.1));
		}
		float Upwind = -(P.x * Travel.x + P.y * Travel.y);
		float ToHere = Ramp(Edge.x - Edge.y, Edge.x + Edge.y, Upwind);
		float ToCome = Ramp(Edge.z - Edge.w, Edge.z + Edge.w, Upwind);
		float Thick = LeaveA.w + (HereA.w - LeaveA.w) * ToHere;
		Thick = Thick + (ComeA.w - Thick) * ToCome;
		return D * Thick + Found.y * 0.0011 + Found.z * 0.0004;
	}
	// How much of the sky's own light reaches a spot, 0 to 1. Little gets deep into a storm: its foot is nearly black against
	// the bright sky under it, while a small cloud's is only a soft grey.
	float Open(CLOUD_NOISE_ARGS float3 P, float4 LeaveA, float4 HereA, float4 ComeA, float4 Edge, float4 Travel, float3 Drift)
	{
		float Upwind = -(P.x * Travel.x + P.y * Travel.y);
		float4 A = Mix(Mix(LeaveA, HereA, Ramp(Edge.x - Edge.y, Edge.x + Edge.y, Upwind)), ComeA, Ramp(Edge.z - Edge.w, Edge.z + Edge.w, Upwind));
		float Deep = Ramp(2.0, 10.0, A.z - A.y);
		float Up = (P.z - A.y) / max(A.z - A.y, 0.05);
		float Small = 0.55 + 0.45 * Ramp(0.0, 1.0, Up);
		// The underside is lumpy: rolls along the storm's front edge and pouches behind it, light where the cloud is thin; the
		// rain below catches the light from the open sky beside the storm.
		float Along = (P.x - Drift.x) * Travel.x + (P.y - Drift.y) * Travel.y;
		float Across = (P.y - Drift.y) * Travel.x - (P.x - Drift.x) * Travel.y;
		float4 Roll = CLOUD_NOISE(float3(Along / 9.0, Across / 21.0, 0.44));
		float4 Pouch = CLOUD_NOISE(float3(Along / 4.3, Across / 5.7, 0.83));
		float Thin = Ramp(0.3, 0.75, Roll.x * 0.65 + Pouch.x * 0.35);
		float Foot = 0.05 + 0.3 * Thin + 0.22 * (1.0 - Ramp(-0.05, 0.0, Up));
		float Storm = Foot + (1.0 - Foot) * Ramp(0.1, 1.0, Up);
		return Small + (Storm - Small) * Deep;
	}
	// How much of a flash inside the cloud lights this spot: hot in the middle, soft through the cloud round it.
	float Glow(float3 P, float4 Flash)
	{
		float3 To = float3(P.x - Flash.x, P.y - Flash.y, (P.z - Flash.z) * 0.8);
		float Far = dot(To, To) / max(Flash.w * Flash.w, 0.01);
		return exp(-Far * 2.2) + 0.05 * exp(-Far * 0.35);
	}
};
)HLSL");
