// The body of the cloth materials' surface node (UClothArtCommandlet; docs/design/cloth.md): what cloth has that its picture does not.
// Small creases that catch the light, dye rubbed pale on the sharp ones, soft uneven tone, and the stitched line of the hem.
// Nothing here is dirt: that comes with the weather and the wear, from a cause. Off anything that is not cloth.
// Inputs: Base the colour and Nrm the normal the material had; Turn out of the point node; C1, C2, C3 the cloth numbers; P the
// world point (cm); Crease the crumpled tile (ClothPiece.h creaseTile). CLOTH_WORLD 1 when the material's normals are in the world.
OutNormal = Nrm;
#if defined(LUMEN_CARD_CAPTURE) && LUMEN_CARD_CAPTURE
return Base;  // as in ClothVertex.hlsl: its creases are finer than Lumen's photographs
#endif
if (C2.x < 1023.5f)
{
	return Base;
}
float side = Parameters.TwoSidedSign;
#if CLOTH_WORLD
float3 n = normalize(Nrm + Turn * side);
#else
float3 n = normalize(mul(Nrm, Parameters.TangentToWorld) + Turn) * side;
#endif
// Metres along the cloth, another start on every piece.
float2 q = C1 * C3 + frac(C3 * float2(7.31f, 3.77f)) * 5.0f;
float2 qx = ddx(C1 * C3);
float2 qy = ddy(C1 * C3);
float2 size = float2(0.85f, 0.31f);
float2 deep = float2(1.5f, 0.35f);  // cm from the lowest to the highest
float2 slope = float2(0.0f, 0.0f);
float sharp = 0.0f;
for (int k = 0; k < 2; ++k)
{
	float2 uv = q / size[k] + k * float2(0.37f, 0.11f);
	float2 gx = qx / size[k];
	float2 gy = qy / size[k];
	float reach = max(1.0f / 512.0f, 0.7f * max(length(gx), length(gy)));
	float here = Crease.SampleGrad(CreaseSampler, uv, gx, gy).r;
	float2 next = float2(Crease.SampleGrad(CreaseSampler, uv + float2(reach, 0.0f), gx, gy).r, Crease.SampleGrad(CreaseSampler, uv + float2(0.0f, reach), gx, gy).r);
	slope += (next - here) * deep[k] / (reach * size[k]);
	sharp += k == 0 ? smoothstep(0.62f, 0.9f, here) : 0.0f;
}
float3 colour = Base;
float soft = Crease.SampleLevel(CreaseSampler, q / 5.3f, 5.0f).r;
colour = lerp(colour, min(colour * 1.35f + 0.02f, 1.0f), 0.22f * smoothstep(0.35f, 0.7f, soft));
colour = lerp(colour, min(colour * 1.6f + 0.05f, 1.0f), 0.16f * sharp);
if (C2.y < 1.5f)
{
	// A new sheet has its hem sewn 2 cm from the edge; drawn while a stitch is bigger than a pixel.
	float2 rim = min(C1, 1.0f - C1) * C3;
	float edge = min(rim.x, rim.y);
	float run = (rim.x < rim.y ? C1.y * C3.y : C1.x * C3.x) * 140.0f;
	float wide = max(length(qx), length(qy));
	float stitch = (1.0f - smoothstep(0.0007f, 0.0014f + wide, abs(edge - 0.0195f))) * step(0.36f, frac(run)) * saturate(1.5f - wide * 700.0f);
	colour = lerp(colour, min(colour * 0.5f + 0.18f, 1.0f), 0.75f * stitch);
}
// The slope of the creases on the surface as it faces (after Mikkelsen).
float3 px = ddx(P);
float3 py = ddy(P);
float3 rx = cross(py, n);
float3 ry = cross(n, px);
float det = dot(px, rx);
float3 grad = (dot(slope, qx) * rx + dot(slope, qy) * ry) * (det < 0.0f ? -1.0f : 1.0f);
n = normalize(max(abs(det), 0.000001f) * n - grad);
#if CLOTH_WORLD
OutNormal = n;
#else
OutNormal = normalize(mul(Parameters.TangentToWorld, n * side));
#endif
return colour;
