// The body of the cloth materials' point node (UClothArtCommandlet; docs/design/cloth.md). Round it (ClothText.h, vertexCode): the
// defines, ClothShader.hlsl's structs, and FClothSums with its functions and the pictures as members.
// Inputs: C1, C2, C3 the model's cloth numbers (ClothPiece.h); P this point and Pivot its model, in the world (cm); AxisX, AxisY, AxisZ
// the model's axes there (their length is its scale); WindA and WindB of MPC_Wind; Wet, Map and Cover of the weather; Go, ClothGo of MPC_Wind
// (clock, the clock a frame ago, 2 moving or 1 hanging still, live slots); Past 1 when asked for the frame before; the pictures Film and Near.
// Gives the move in cm, and Turn: how far the normal turned, in the world.
Turn = float3(0.0f, 0.0f, 0.0f);
#if defined(LUMEN_CARD_CAPTURE) && LUMEN_CARD_CAPTURE
// Lumen's small photographs of each model, for the light that bounces: cloth stands still in them, and its sum is left out.
// With it the city's shaders crashed the graphics card in that pass (PC, 2027-01-02; docs/design/cloth.md).
return float3(0.0f, 0.0f, 0.0f);
#endif
if (C2.x < 1023.5f || Go.z < 0.5f)
{
	return float3(0.0f, 0.0f, 0.0f);
}
FClothSums Sums;
Sums.Film = Film;
Sums.FilmSampler = FilmSampler;
Sums.Near = Near;
Sums.Back = Past > 0.5f ? int(CLOTH_COLS) : 0;

int code = int(C2.x + 0.5f) - 1024;
float turned = float(code % 64) * 0.0981747704f;
float3 right = AxisX * cos(turned) + AxisY * sin(turned);
float3 back = AxisY * cos(turned) - AxisX * sin(turned);
FClothPiece piece;
piece.Hang = code / 64;
piece.Width = C3.x;
piece.Height = C3.y;
piece.Along = dot(WindA.xy, normalize(right).xy);
piece.Into = dot(WindA.xy, normalize(back).xy);
piece.Slot = -1;
piece.Share = 0.0f;
bool bFolded = C2.y > 1.5f;

if (Go.z < 1.5f)
{
	// Cloth that moves is turned off: it hangs as it does in still air.
	if (bFolded)
	{
		return float3(0.0f, 0.0f, 0.0f);
	}
	float3 rest = Sums.ClothRest(piece, C1.x, C1.y);
	float2 aside = 1.0f / float2(CLOTH_COLS - 1.0f, CLOTH_ROWS - 1.0f);
	float2 from = max(C1 - aside, 0.0f);
	float2 to = min(C1 + aside, 1.0f);
	float3 flatX = Sums.ClothFlat(piece, to.x, C1.y) - Sums.ClothFlat(piece, from.x, C1.y);
	float3 flatY = Sums.ClothFlat(piece, C1.x, from.y) - Sums.ClothFlat(piece, C1.x, to.y);
	float3 hangX = flatX + Sums.ClothRest(piece, to.x, C1.y) - Sums.ClothRest(piece, from.x, C1.y);
	float3 hangY = flatY + Sums.ClothRest(piece, C1.x, from.y) - Sums.ClothRest(piece, C1.x, to.y);
	float3 bent = normalize(cross(hangX, hangY)) - normalize(cross(flatX, flatY));
	rest += bent * 0.1f * C2.y;
	Turn = normalize(right) * bent.x + normalize(back) * bent.y + normalize(AxisZ) * bent.z;
	return (right * rest.x + back * rest.y + AxisZ * rest.z) * 100.0f;
}

// How open to the sky it is: the four cells about a point a little out of its front, blended, so nothing jumps from cell to cell.
float3 lies = Sums.ClothFlat(piece, C1.x, C1.y);
float3 top = P - (right * lies.x + back * lies.y + AxisZ * lies.z) * 100.0f;
float2 cell = (top.xy - Map.xy) * 0.01f - normalize(back).xy * 0.7f - 0.5f;
float2 low = floor(cell);
float2 part = cell - low;
float open = 0.0f;
for (int k = 0; k < 4; ++k)
{
	float2 corner = float2(k & 1, k >> 1);
	float2 uv = (low + corner + 0.5f) * Map.w;
	float roof = all(uv > 0.0f) && all(uv < 1.0f) ? Texture2DSampleLevel(Cover, CoverSampler, uv, 0).r : -1000.0f;
	float2 share = lerp(1.0f - part, part, corner);
	open += (top.z - Map.z) * 0.01f < roof - 0.15f ? 0.0f : share.x * share.y;
}

float4 waves = float4(WindB.x * 100.0f, WindB.yzw);
float3 at = Pivot * 0.01f;
piece.Push = Sums.ClothPushOn(piece, WindA, waves, at.xy, open, Wet * open);
piece.Phase = Sums.ClothPhase(piece, at.x, at.y, at.z);
// Is it one of the few that are simulated as they hang?
int slots = int(Go.w + 0.5f);
for (int s = 0; s < slots; ++s)
{
	float4 where = Near.Load(int3(s, 0, 0));
	if (where.w > 0.0f && all(abs(where.xyz - Pivot) < 1.0f))
	{
		float4 size = Near.Load(int3(s, 1, 0));
		if (abs(size.x - C3.x) < 0.004f && abs(size.y - C3.y) < 0.004f)
		{
			piece.Slot = s;
			piece.Share = where.w;
		}
	}
}
FClothMove move = Sums.ClothMove(piece, Past > 0.5f ? Go.y : Go.x, C1.x, C1.y, bFolded ? 0.0f : 0.1f * C2.y, bFolded);
Turn = normalize(right) * move.Turn.x + normalize(back) * move.Turn.y + normalize(AxisZ) * move.Turn.z;
return (right * move.Offset.x + back * move.Offset.y + AxisZ * move.Offset.z) * 100.0f;
