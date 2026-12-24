// Draws the tropical sky without Unreal: the game's own cloud rule (CloudShader.h, CloudNoise.h) marched the way the
// engine's volumetric cloud marches it (same sample counts, two scattering orders), in a physical blue sky with the
// game's height fog. An estimate of the look, not a screenshot. Driven by make_previews.py, which builds it.
//
//   sky_preview out.raw width height key=value ...    (float32 RGB radiance in cd/m2, then the clouds' alpha)
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "../../game/Source/Rim3DEditor/CloudNoise.h"

struct float2 { float x, y; float2(float a, float b) : x(a), y(b) {} };
struct float3 { float x, y, z; float3() : x(0), y(0), z(0) {} float3(float a, float b, float c) : x(a), y(b), z(c) {} };
struct float4 { float x, y, z, w; float4() : x(0), y(0), z(0), w(0) {} float4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {} };
static float3 operator+(float3 a, float3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static float3 operator-(float3 a, float3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static float3 operator*(float3 a, float b) { return {a.x * b, a.y * b, a.z * b}; }
static float3 operator*(float3 a, float3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
static float4 operator+(float4 a, float4 b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
static float4 operator-(float4 a, float4 b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
static float4 operator*(float4 a, float b) { return {a.x * b, a.y * b, a.z * b, a.w * b}; }
static float saturate(double v) { return static_cast<float>(v < 0 ? 0 : v > 1 ? 1 : v); }
static float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float max(double a, double b) { return static_cast<float>(a > b ? a : b); }
static float exp3(float v) { return std::exp(v); }
static float3 expv(float3 v) { return {std::exp(v.x), std::exp(v.y), std::exp(v.z)}; }

static std::vector<float> gNoise;  // rgba, 0 to 1
static float4 sampleNoise(float3 uvw)
{
	constexpr int N = CloudNoise::Size;
	const auto part = [](float v, int& a, int& b, float& f)
	{
		float t = (v - std::floor(v)) * N - 0.5f;
		if (t < 0) { t += N; }
		a = static_cast<int>(t) % N;
		b = (a + 1) % N;
		f = t - std::floor(t);
	};
	int x0, x1, y0, y1, z0, z1;
	float fx, fy, fz;
	part(uvw.x, x0, x1, fx);
	part(uvw.y, y0, y1, fy);
	part(uvw.z, z0, z1, fz);
	float out[4] = {0, 0, 0, 0};
	const int xs[2] = {x0, x1}, ys[2] = {y0, y1}, zs[2] = {z0, z1};
	for (int c = 0; c < 8; ++c)
	{
		const float w = ((c & 1) ? fx : 1 - fx) * ((c & 2) ? fy : 1 - fy) * ((c & 4) ? fz : 1 - fz);
		const float* v = &gNoise[4 * ((static_cast<size_t>(zs[c >> 2]) * N + ys[(c >> 1) & 1]) * N + xs[c & 1])];
		for (int k = 0; k < 4; ++k) { out[k] += w * v[k]; }
	}
	return {out[0], out[1], out[2], out[3]};
}

#define CLOUD_NOISE(uvw) sampleNoise(uvw)
#define CLOUD_NOISE_ARGS
#define CLOUD_NOISE_PASS
#include "cloud_shader_body.inl"  // made by make_previews.py from CloudShader.h

static std::map<std::string, std::vector<float>> gArgs;
static float arg(const char* k, float d, int i = 0) { auto it = gArgs.find(k); return it != gArgs.end() && i < static_cast<int>(it->second.size()) ? it->second[i] : d; }
static float4 arg4(const char* k, float4 d) { return {arg(k, d.x, 0), arg(k, d.y, 1), arg(k, d.z, 2), arg(k, d.w, 3)}; }

// A physical sky: Rayleigh, Mie and ozone, the sun's light through them, and a share of light scattered twice.
static const float kEarth = 6360.0f, kTop = 60.0f;
static const float3 kRay(0.005802f, 0.013558f, 0.0331f), kOzone(0.00065f, 0.001881f, 0.000085f);
static float gMie = 0.006f;
static float3 opticalToSun(float h, float mu)
{
	// Chapman-like air mass from a height, for each scale height.
	const auto mass = [&](float scale)
	{
		const float x = (kEarth + h) / scale, c = std::sqrt(1.5707963f * x);
		const float up = std::max(mu, 0.0f);
		float ch = c / ((c - 1) * up + 1);
		if (mu < 0) { const float s = std::sqrt(std::max(0.0f, 1 - mu * mu)); ch = 2 * c * std::exp(std::min(60.0f, x - x * s)) * std::sqrt(s) - ch; }
		return std::min(ch, 1.0e5f) * scale * std::exp(-h / scale);
	};
	const float r = mass(8.0f), m = mass(1.2f), o = std::max(0.0f, 1 - std::abs(h - 25) / 40) * 15 / std::max(mu, 0.06f);
	return kRay * r + float3(1, 1, 1) * (gMie * 1.1f * m) + kOzone * o;
}
static float3 sunThrough(float h, float mu) { return expv(opticalToSun(h, mu) * -1.0f); }
static float hg(float g, float c) { return (1 - g * g) / (12.566371f * std::pow(1 + g * g - 2 * g * c, 1.5f)); }
static float3 skyAlong(float3 dir, float3 toSun, float lux, float from, float to, float3* through)
{
	const int steps = 28;
	float3 light, tau;
	const float c = dot(dir, toSun), pr = 0.0596831f * (1 + c * c), pm = hg(0.78f, c);
	float end = to;
	if (end < 0)
	{
		const float b = (kEarth)*dir.z;
		end = -b + std::sqrt(b * b + kTop * (2 * kEarth + kTop));
		if (dir.z < -0.001f) { end = std::min(end, 60.0f); }
	}
	float last = from;
	for (int i = 0; i < steps; ++i)
	{
		const float f = (i + 1.0f) / steps, t1 = from + (end - from) * f * f, dt = t1 - last, t = (last + t1) * 0.5f;
		last = t1;
		const float h = std::max(0.0f, std::sqrt(kEarth * kEarth + t * t + 2 * kEarth * t * dir.z) - kEarth);
		const float dr = std::exp(-h / 8), dm = std::exp(-h / 1.2f);
		const float3 sr = kRay * dr, sm = float3(1, 1, 1) * (gMie * dm);
		const float3 ext = sr + sm * 1.1f + kOzone * std::max(0.0f, 1 - std::abs(h - 25) / 15);
		tau = tau + ext * (dt * 0.5f);
		const float mu = (toSun.z * (kEarth) + t * dot(dir, toSun)) / (kEarth + h);
		const float3 sun = sunThrough(h, mu);
		const float3 soft = sunThrough(h, std::max(mu, 0.02f) * 0.6f + 0.25f) * (0.055f * saturate((toSun.z + 0.12f) / 0.3f));
		light = light + expv(tau * -1.0f) * (sr * (sun * pr + soft) + sm * (sun * pm + soft)) * dt;
		tau = tau + ext * (dt * 0.5f);
	}
	if (through) { *through = expv(tau * -1.0f); }
	return light * lux;
}

int main(int argc, char** argv)
{
	const char* out = argv[1];
	const int W = std::atoi(argv[2]), H = std::atoi(argv[3]);
	for (int i = 4; i < argc; ++i)
	{
		char* eq = std::strchr(argv[i], '=');
		if (!eq) { continue; }
		std::vector<float>& v = gArgs[std::string(argv[i], eq)];
		for (char* p = std::strtok(eq + 1, ","); p; p = std::strtok(nullptr, ",")) { v.push_back(static_cast<float>(std::atof(p))); }
	}
	constexpr int N = CloudNoise::Size;
	{
		gNoise.resize(4ull * N * N * N);
		std::vector<std::thread> pool;
		for (int k = 0; k < 4; ++k)
		{
			pool.emplace_back([k] { for (int z = k; z < N; z += 4) for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) { uint8_t v[4]; CloudNoise::Voxel(x, y, z, v); for (int c = 0; c < 4; ++c) gNoise[4 * ((static_cast<size_t>(z) * N + y) * N + x) + c] = v[c] / 255.0f; } });
		}
		for (auto& t : pool) { t.join(); }
		if (arg("noiseStats", 0) > 0) { float s[4] = {}, lo = 1, hi = 0; for (size_t i = 0; i < gNoise.size(); ++i) { s[i % 4] += gNoise[i]; if (i % 4 == 0) { lo = std::min(lo, gNoise[i]); hi = std::max(hi, gNoise[i]); } } std::printf("noise mean %.3f %.3f %.3f %.3f shape %.2f..%.2f\n", s[0] / N / N / N, s[1] / N / N / N, s[2] / N / N / N, s[3] / N / N / N, lo, hi); }
	}
	const float4 LA = arg4("leaveA", {0.2f, 0.8f, 2, 0.04f}), LB = arg4("leaveB", {1, 0, 0.3f, 0}), HA = arg4("hereA", LA), HB = arg4("hereB", LB), CA = arg4("comeA", HA), CB = arg4("comeB", HB);
	const float4 Edge = arg4("edge", {-1000, 8, 1000, 8}), Travel = arg4("travel", {0, 1, 1, 1}), Flash = arg4("flash", {0, 0, 5, 1});
	const float3 Drift(arg("drift", 0, 0), arg("drift", 0, 1), arg("drift", 0, 2));
	const float flashL = arg("flashLum", 0);
	const float el = arg("sun", 45, 0) * 0.0174533f, az = arg("sun", 180, 1) * 0.0174533f, lux = arg("sun", 110000, 2);
	const float3 toSun(std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el));
	gMie = arg("mie", 0.011f);
	const float yaw = arg("view", 0, 0) * 0.0174533f, pitch = arg("view", 12, 1) * 0.0174533f, fov = arg("view", 80, 2) * 0.0174533f;
	const float bottom = arg("layer", 0.0f, 0), top = arg("layer", 15.5f, 1), maxDist = arg("layer", 60, 2);
	const int maxSamples = static_cast<int>(96 * arg("samples", 1));
	const int frames = static_cast<int>(arg("frames", 4));
	const float fogD = arg("fog", 0.006f, 0) * 0.1f * 1000, fogFall = arg("fog", 0.08f, 1) * 0.1f * 1000;  // per km
	const float mistD = arg("mist", 0, 0) * 0.1f * 1000, mistFall = arg("mist", 1, 1) * 0.1f * 1000;
	const float eye = arg("eye", 0.004f);
	const float shade = arg("sunThroughCloud", 1);
	const float msC = arg("multi", 1.4f, 0), msO = arg("multi", 0.1f, 1), msE = arg("multi", 0.5f, 2);
	// The sky's light on the clouds from above and from the land below, and the fog's own colour.
	float3 ambient;
	for (int i = 0; i < 24; ++i) { const float a = i * 2.399963f, z = (i + 0.5f) / 24, r = std::sqrt(1 - z * z); ambient = ambient + skyAlong({r * std::cos(a), r * std::sin(a), z}, toSun, lux, 0, -1, nullptr) * (1.0f / 24); }
	const float3 night(arg("night", 0, 0), arg("night", 0, 1), arg("night", 0, 2));
	ambient = ambient + night;
	const float3 ground = (sunThrough(0, toSun.z) * (lux * std::max(0.0f, toSun.z) * 0.3183f * shade) + ambient) * 0.12f;
	const float3 fogTint(arg("veil", 0, 0), arg("veil", 0, 1), arg("veil", 0, 2));
	const float3 fogColour = ambient * arg("fogAmbient", 1.0f) + fogTint;
	std::vector<float> image(static_cast<size_t>(W) * H * 4);
	const float3 fwd(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)), right(-std::sin(yaw), std::cos(yaw), 0),
		up(-std::sin(pitch) * std::cos(yaw), -std::sin(pitch) * std::sin(yaw), std::cos(pitch));
	const auto medium = [&](float3 P, float shadeDistance, float4* found)
	{
		CloudFns F;
		const float4 c = F.Coarse(P, LA, LB, HA, HB, CA, CB, Edge, Travel, Drift);
		if (found) { *found = c; }
		if (c.x <= 0 && c.y <= 0 && c.z <= 0) { return 0.0f; }
		return F.Fine(P, c, LA, HA, CA, Edge, Travel, Drift, shadeDistance);
	};
	const auto drawRow = [&](int y)
	{
		for (int x = 0; x < W; ++x)
		{
			const float sx = (2 * (x + 0.5f) / W - 1) * std::tan(fov / 2), sy = (1 - 2 * (y + 0.5f) / H) * std::tan(fov / 2) * H / W;
			float3 dir = fwd + right * sx + up * sy;
			dir = dir * (1 / std::sqrt(dot(dir, dir)));
			const float3 sky = skyAlong({dir.x, dir.y, std::max(dir.z, 0.0f)}, toSun, lux, 0, -1, nullptr) + night;
			float3 colour;
			float alpha = 0;
			const auto shell = [&](float h) { const float b = kEarth * dir.z; const float q = b * b + h * (2 * kEarth + h); return -b + std::sqrt(std::max(q, 0.0f)); };
			if (dir.z > -0.002f)
			{
				const float enter = bottom > eye ? shell(bottom) : 0.0f, leave = std::min(shell(top), enter + maxDist);
				const float length = leave - enter;
				const int n = std::max(2, static_cast<int>(maxSamples * saturate(length / 15)));
				const float c = dot(dir, toSun);
				for (int f = 0; f < frames; ++f)
				{
					uint32_t seed = CloudNoise::Hash(x, y, f, 7);
					float3 light;
					float through = 1, depth = 0, weight = 0;
					const float dt = length / n, jitter = CloudNoise::Unit(seed);
					for (int i = 0; i < n && through > 0.005f; ++i)
					{
						const float t = enter + (i + jitter) * dt;
						const float h = std::sqrt(kEarth * kEarth + t * t + 2 * kEarth * t * dir.z) - kEarth;
						const float3 P(dir.x * t, dir.y * t, h);
						float4 found;
						const float ext = medium(P, 0, &found) * 1000;  // per km
						if (ext <= 1e-5f) { continue; }
						// Toward the sun: ten samples, closer near by, over 12 km.
						float tau = 0, before = 0;
						if (lux > 1)
						{
							for (int s = 0; s < 10; ++s)
							{
								const float q = (s + 1) / 10.0f, far = 12 * q * q, mid = before + (far - before) * 0.5f;
								const float3 S = P + toSun * mid;
								if (S.z > top || S.z < bottom) { break; }
								tau += medium(S, mid + 0.001f, nullptr) * 1000 * (far - before);
								before = far;
								if (tau > 60) { break; }
							}
						}
						const float3 sun = sunThrough(std::max(h, 0.0f), toSun.z) * lux;
						const float p0 = 0.6f * hg(0.6f, c) + 0.4f * hg(-0.2f, c), p1 = 0.6f * hg(0.6f * msE, c) + 0.4f * hg(-0.2f * msE, c);
						// The engine's own sum: single scattering, then one softer order (contribution, occlusion, eccentricity).
						const float direct = p0 * exp3(-tau) + msC * p1 * exp3(-tau * msO);
						const float aloft = saturate((h - 0.3f) / 6);
						const float3 around = ambient * (0.32f + 0.68f * aloft) * (0.9f) + ground * (1 - aloft);
						float3 source = (sun * direct + around * CloudFns().Open(P, LA, HA, CA, Edge, Travel, Drift)) * 0.98f;
						if (flashL > 0) { CloudFns F; source = source + float3(0.62f, 0.74f, 1.0f) * (flashL * F.Glow(P, Flash)); }
						const float stepT = exp3(-ext * dt);
						light = light + source * (through * (1 - stepT));
						depth += t * through * (1 - stepT);
						weight += through * (1 - stepT);
						through *= stepT;
					}
					float3 air(1, 1, 1);
					float3 result = sky * through + light;
					if (weight > 0.001f)
					{
						const float at = depth / weight;
						const float3 between = skyAlong({dir.x, dir.y, std::max(dir.z, 0.0f)}, toSun, lux, 0, at, &air);
						result = sky * through + light * air + between * (1 - through);
					}
					colour = colour + result * (1.0f / frames);
					alpha += (1 - through) / frames;
				}
			}
			else { colour = sky; }
			// The game's height fog, to the horizon.
			const auto fogAlong = [&](float d, float fall) { const float a = d * std::exp(-fall * 0.6931f * eye), k = fall * 0.6931f * std::max(dir.z, 0.0008f); return a * (1 - exp3(-k * 60)) / k; };
			const float cut = std::min(0.95f, 1 - exp3(-(fogAlong(fogD, fogFall) + (mistD > 0 ? fogAlong(mistD, mistFall) : 0))));
			colour = colour * (1 - cut) + fogColour * cut;
			float* px = &image[4 * (static_cast<size_t>(y) * W + x)];
			px[0] = colour.x; px[1] = colour.y; px[2] = colour.z; px[3] = alpha;
		}
	};
	std::vector<std::thread> pool;
	for (int k = 0; k < 4; ++k) { pool.emplace_back([&, k] { for (int y = k; y < H; y += 4) { drawRow(y); } }); }
	for (auto& t : pool) { t.join(); }
	std::printf("ambient %.0f %.0f %.0f ground %.0f\n", ambient.x, ambient.y, ambient.z, ground.y);
	if (FILE* file = std::fopen(out, "wb")) { std::fwrite(image.data(), 4, image.size(), file); std::fclose(file); return 0; }
	return 1;
}
