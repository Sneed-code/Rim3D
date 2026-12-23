// How a cloth's point moves (docs/design/cloth.md), run for every point of every cloth the camera sees: the same sum as
// colony::cloth::drape (ColonySim/ClothPiece.h, ClothMotion.cpp). **Change one, change the other**: Tests/ClothTests.cpp
// compiles this very file as C++ and compares, so it keeps to what both languages read: no swizzles, no HLSL-only types.
//
// Read twice, because functions inside a material's node can only be a struct's own: with CLOTH_PART 1 the structs, with 2 the
// functions, inside a struct that already has (ClothText.h writes them) CLOTH_COLS, CLOTH_ROWS, CLOTH_FRAMES, CLOTH_PERIOD,
// CLOTH_STRONG0 to 3, CLOTH_LIVE_TOP, the tables ClothHang(i) -> float4 (width, height, kind, soak; kind 1 swivels, 2 mirrors, 4 lies
// out, 8 lies over, added up) and ClothDrop(i) -> float2 (drop, valance), ClothFilm(x, y), a film point (blended between points; x
// and y in points), ClothNear(x, y), a point of the live picture (not blended), and ClothRow, a float3 from three numbers.

#if CLOTH_PART == 1

struct FClothMove
{
	float3 Offset;  // metres, in the piece's own frame
	float3 Turn;    // how far its normal turned, in the same frame
	float3 Was;     // its normal at rest
};

// What is the same for every point of the piece.
struct FClothPiece
{
	int Hang;
	float Width;
	float Height;
	float Along;   // the wind along the piece and into its front, as a direction
	float Into;
	float Push;    // how hard it blows on it
	float Phase;
	int Slot;      // the live picture's slot that has it, or -1
	float Share;
};

#else

float ClothFrac(float x) { return x - floor(x); }
float ClothClamp(float x, float lo, float hi) { return min(max(x, lo), hi); }
float ClothEase(float lo, float hi, float x)
{
	float t = ClothClamp((x - lo) / (hi - lo), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

float3 ClothFrame(int hang, int level, float frame, float u, float v)
{
	return ClothFilm(frame * CLOTH_COLS + u * (CLOTH_COLS - 1.0f), (hang * 4 + level) * CLOTH_ROWS + v * (CLOTH_ROWS - 1.0f));
}

float ClothGust(float2 at, float4 windA, float4 windB)
{
	float along = (at.x * windA.x + at.y * windA.y) * windB.x;
	float across = (-at.x * windA.y + at.y * windA.x) * windB.x * 0.37f;
	float wave = ClothClamp(0.5f + 0.5f * sin(along - windA.w + 0.8f * sin(across)), 0.0f, 1.0f);
	return wave * wave * wave;
}

// How hard the wind works on it: `at` its model's place in metres, `open` how much sky is over it, `wet` 0 to 1.
float ClothPushOn(FClothPiece piece, float4 windA, float4 windB, float2 at, float open, float wet)
{
	float4 hang = ClothHang(piece.Hang);
	bool bSwivel = (int(hang.z + 0.5f) & 1) != 0;
	float edge = bSwivel ? 1.0f : 0.5f + 0.5f * max(piece.Into, -piece.Into);
	float heavy = 1.0f / sqrt(1.0f + hang.w * ClothClamp(wet, 0.0f, 1.0f));
	return windA.z * open * (1.0f + windB.y * ClothGust(at, windA, windB)) * edge * heavy;
}

// Its own moment in the film.
float ClothPhase(FClothPiece piece, float x, float y, float z)
{
	return ClothFrac(x * 0.3719f + y * 0.2347f + z * 0.1931f + piece.Width * 79.1f + piece.Height * 48.9f);
}

float3 ClothOff(FClothPiece piece, float clock, float u, float v)
{
	float4 hang = ClothHang(piece.Hang);
	int kind = int(hang.z + 0.5f);
	bool bSwivel = (kind & 1) != 0;
	bool bMirror = (kind & 2) != 0;
	int level = piece.Push > CLOTH_STRONG1 ? (piece.Push > CLOTH_STRONG2 ? 2 : 1) : 0;
	float lo = level == 0 ? CLOTH_STRONG0 : (level == 1 ? CLOTH_STRONG1 : CLOTH_STRONG2);
	float hi = level == 0 ? CLOTH_STRONG1 : (level == 1 ? CLOTH_STRONG2 : CLOTH_STRONG3);
	float t = ClothClamp((piece.Push - lo) / (hi - lo), 0.0f, 1.0f);
	float swing = ClothClamp(piece.Push / CLOTH_STRONG0, 0.0f, 1.0f);
	float time = ClothFrac(clock / CLOTH_PERIOD + piece.Phase) * CLOTH_FRAMES;
	float f0 = min(floor(time), CLOTH_FRAMES - 1.0f);
	float f1 = f0 + 1.0f < CLOTH_FRAMES ? f0 + 1.0f : 0.0f;
	float tf = time - f0;
	float3 lean = lerp(ClothFrame(piece.Hang, level, CLOTH_FRAMES, u, v), ClothFrame(piece.Hang, level + 1, CLOTH_FRAMES, u, v), t);
	float3 low = lerp(ClothFrame(piece.Hang, level, f0, u, v), ClothFrame(piece.Hang, level, f1, u, v), tf);
	float3 high = lerp(ClothFrame(piece.Hang, level + 1, f0, u, v), ClothFrame(piece.Hang, level + 1, f1, u, v), tf);
	float3 all = lerp(low, high, t);
	float3 off;
	if (bSwivel)
	{
		off = lean + (all - lean) * swing;
		float turn = atan2(piece.Into, piece.Along) * ClothEase(0.02f, 0.3f, piece.Push);
		float x = u * hang.x + off.x;
		float y = off.y;
		off.x = x * cos(turn) - y * sin(turn) - u * hang.x;
		off.y = x * sin(turn) + y * cos(turn);
	}
	else
	{
		float3 still = ClothFrame(piece.Hang, 0, CLOTH_FRAMES, u, v);
		float side = bMirror ? ClothClamp(piece.Into * 2.0f, -1.0f, 1.0f) : 0.35f + 0.65f * ClothClamp(piece.Into, 0.0f, 1.0f);
		float3 bent = lean - still;
		bent.y = bent.y * side;
		off = still + bent + (all - lean) * swing;
	}
	off.x = off.x * piece.Width / hang.x;
	off.y = off.y * piece.Height / hang.y;
	off.z = off.z * piece.Height / hang.y;
	if (piece.Slot >= 0)
	{
		float x = u * (CLOTH_COLS - 1.0f);
		float y = v * (CLOTH_ROWS - 1.0f);
		int i = int(min(x, CLOTH_COLS - 2.0f));
		int j = int(min(y, CLOTH_ROWS - 2.0f));
		float fx = x - i;
		float fy = y - j;
		int top = CLOTH_LIVE_TOP + piece.Slot * int(CLOTH_ROWS) + j;
		float3 a = lerp(ClothNear(i, top), ClothNear(i + 1, top), fx);
		float3 b = lerp(ClothNear(i, top + 1), ClothNear(i + 1, top + 1), fx);
		off = lerp(off, lerp(a, b, fy), piece.Share);
	}
	return off;
}

float3 ClothRest(FClothPiece piece, float u, float v)
{
	float4 hang = ClothHang(piece.Hang);
	float3 off = ClothFrame(piece.Hang, 0, CLOTH_FRAMES, u, v);
	off.x = off.x * piece.Width / hang.x;
	off.y = off.y * piece.Height / hang.y;
	off.z = off.z * piece.Height / hang.y;
	return off;
}

float3 ClothFlat(FClothPiece piece, float u, float v)
{
	float4 hang = ClothHang(piece.Hang);
	int kind = int(hang.z + 0.5f);
	float x = (u - 0.5f) * piece.Width;
	if ((kind & 4) != 0)
	{
		float2 fall = ClothDrop(piece.Hang);
		float drop = fall.x * piece.Height / hang.y;
		float body = 1.0f - fall.y;
		float slope = piece.Height * body;
		float s = min(v / body, 1.0f);
		return ClothRow(x, -s * sqrt(max(0.01f, slope * slope - drop * drop)), -s * drop - max(0.0f, v - body) * piece.Height);
	}
	if ((kind & 8) != 0)
	{
		return ClothRow(x, (0.5f - v) * piece.Height, 0.0f);
	}
	return ClothRow(x, 0.0f, -v * piece.Height);
}

FClothMove ClothMove(FClothPiece piece, float clock, float u, float v, float ahead, bool bFolded)
{
	float du = 1.0f / (CLOTH_COLS - 1.0f);
	float dv = 1.0f / (CLOTH_ROWS - 1.0f);
	float u0 = max(u - du, 0.0f);
	float u1 = min(u + du, 1.0f);
	float v0 = max(v - dv, 0.0f);
	float v1 = min(v + dv, 1.0f);
	float3 off = ClothOff(piece, clock, u, v);
	float3 flatX = ClothFlat(piece, u1, v) - ClothFlat(piece, u0, v);
	float3 flatY = ClothFlat(piece, u, v0) - ClothFlat(piece, u, v1);
	float3 nowX = flatX + ClothOff(piece, clock, u1, v) - ClothOff(piece, clock, u0, v);
	float3 nowY = flatY + ClothOff(piece, clock, u, v0) - ClothOff(piece, clock, u, v1);
	float3 rest = ClothRow(0.0f, 0.0f, 0.0f);
	if (bFolded)
	{
		rest = ClothRest(piece, u, v);
		flatX = flatX + ClothRest(piece, u1, v) - ClothRest(piece, u0, v);
		flatY = flatY + ClothRest(piece, u, v0) - ClothRest(piece, u, v1);
	}
	FClothMove move;
	move.Was = normalize(cross(flatX, flatY));
	move.Turn = normalize(cross(nowX, nowY)) - move.Was;
	move.Offset = off - rest + move.Turn * ahead;
	return move;
}

#endif
