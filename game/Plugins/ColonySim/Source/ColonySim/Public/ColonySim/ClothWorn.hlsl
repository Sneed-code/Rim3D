// The body of the garments' point node (MakeHumanArt and SuitArt commandlets; docs/design/cloth.md "Worn"): moves each point of a
// garment as far as the shell it lies on (ColonySim/ClothWorn.h: trunk, arms, legs) moved. **WornShell::where, wornShellAt and wornAt are
// the same sum.** CLOTH_COLS, CLOTH_ROWS, CLOTH_LIVE_TOP and the other defines go in front (ClothText.h).
// Inputs: Slot the garment's first place in the live picture and one, 0 none, plus 64 times its row of marks (custom primitive data);
// Rest this point unworn (cm); Near the live picture; Past 1 when asked for the frame before. Gives the move in the world, cm, and Turn
// of the normal.
Turn = float3(0.0f, 0.0f, 0.0f);
int first = int(fmod(Slot + 0.5f, 64.0f)) - 1;
if (first < 0)
{
	return float3(0.0f, 0.0f, 0.0f);
}
int count = int(fmod(Near.Load(int3(first, 0, 0)).y + 0.5f, 8.0f));  // its shells, limbs first, side by side
float3 p = Rest * 0.01f;
for (int s = first; s < first + min(count, 5); ++s)
{
	float4 head = Near.Load(int3(s, 0, 0));    // the widest, how many shells + 8 mm from fold to fold, columns + 64 rows, share
	float4 place = Near.Load(int3(s, 1, 0));   // a place on its axis, the top along it
	float4 up = Near.Load(int3(s, 2, 0));      // the axis, the bottom along it
	float4 ahead = Near.Load(int3(s, 3, 0));   // where its first column is, and past which x it begins; past 4: a cape, open there by so much of a turn each way (kWornCone)
	float3 off = p - place.xyz;
	float x = dot(off, ahead.xyz);
	float y = dot(off, cross(up.xyz, ahead.xyz));
	float v = (place.w - dot(off, up.xyz) + (ahead.w >= 4.0f ? 0.5f * sqrt(x * x + y * y) : 0.0f)) / max(place.w - up.w, 0.01f);
	if (head.w <= 0.0f || v <= 0.0f || x * x + y * y > head.x * head.x || (ahead.w > 0.0f && ahead.w < 4.0f && p.x < ahead.w) || (ahead.w < 0.0f && p.x > ahead.w))
	{
		continue;
	}
	int high = int(head.z + 0.5f) / 64;
	int wide = int(head.z + 0.5f) - 64 * high;
	float a = frac(atan2(y, x) / 6.2831853f) * float(wide);
	if (ahead.w >= 4.0f)
	{
		a = clamp((a / float(wide) - ahead.w + 4.0f) / (9.0f - 2.0f * ahead.w), 0.0f, 0.9999f) * (float(wide) - 1.0f);
	}
	float b = min(v, 1.0f) * (float(high) - 1.0f);
	int i = min(int(a), wide - 1);
	int j = min(int(b), high - 2);
	int back = Past > 0.5f ? int(CLOTH_COLS) : 0;
	int top = CLOTH_LIVE_TOP + s * int(CLOTH_ROWS) + j;
	float3 moved = float3(0.0f, 0.0f, 0.0f);
	for (int k = 0; k < 4; ++k)
	{
		int right = k & 1;
		int down = k >> 1;
		float4 at = Near.Load(int3(back + (i + right) % wide, top + down, 0));
		float share = (right == 1 ? a - i : 1.0f - (a - i)) * (down == 1 ? b - j : 1.0f - (b - j));
		moved += at.xyz * share;
		int bits = int(at.w + 0.5f);
		Turn += (float3(bits & 255, (bits >> 8) & 255, (bits >> 16) & 255) - 128.0f) / 63.5f * share;
	}
	Turn *= head.w;
	return moved * 100.0f * head.w;
}
return float3(0.0f, 0.0f, 0.0f);
