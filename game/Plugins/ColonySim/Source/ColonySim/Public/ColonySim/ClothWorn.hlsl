// The body of the garments' point node (MakeHumanArt and SuitArt commandlets; docs/design/cloth.md "Worn"): moves the loose part of a
// garment as far as its shell (ColonySim/ClothWorn.h) moved where it lies. **WornShell::where and wornAt are the same sum.**
// CLOTH_COLS, CLOTH_ROWS, CLOTH_LIVE_TOP and CLOTH_PERIOD's other defines go in front (ClothText.h).
// Inputs: Slot the wearer's place in the live picture and one, 0 none (custom primitive data); Rest this point unworn (cm);
// Near the live picture; Past 1 when asked for the frame before. Gives the move in the world, cm, and Turn of the normal.
Turn = float3(0.0f, 0.0f, 0.0f);
int slot = int(Slot + 0.5f) - 1;
if (slot < 0)
{
	return float3(0.0f, 0.0f, 0.0f);
}
float4 head = Near.Load(int3(slot, 0, 0));   // the widest, 0, 0, share
float4 shell = Near.Load(int3(slot, 1, 0));  // middle x and y, top, bottom
float3 p = Rest * 0.01f;
float2 out2 = p.xy - shell.xy;
float v = (shell.z - p.z) / max(shell.z - shell.w, 0.01f);
if (head.w <= 0.0f || v <= 0.0f || dot(out2, out2) > head.x * head.x)
{
	return float3(0.0f, 0.0f, 0.0f);
}
int wide = int(CLOTH_COLS);
float x = frac(atan2(out2.y, out2.x) / 6.2831853f) * CLOTH_COLS;
float y = min(v, 1.0f) * (CLOTH_ROWS - 1.0f);
int i = min(int(x), wide - 1);
int j = min(int(y), int(CLOTH_ROWS) - 2);
int back = Past > 0.5f ? wide : 0;
int top = CLOTH_LIVE_TOP + slot * int(CLOTH_ROWS) + j;
float3 off = float3(0.0f, 0.0f, 0.0f);
for (int k = 0; k < 4; ++k)
{
	int right = k & 1;
	int down = k >> 1;
	float4 at = Near.Load(int3(back + (i + right) % wide, top + down, 0));
	float share = (right == 1 ? x - i : 1.0f - (x - i)) * (down == 1 ? y - j : 1.0f - (y - j));
	off += at.xyz * share;
	int bits = int(at.w + 0.5f);
	Turn += (float3(bits & 255, (bits >> 8) & 255, (bits >> 16) & 255) - 128.0f) / 63.5f * share;
}
Turn *= head.w;
return off * 100.0f * head.w;
