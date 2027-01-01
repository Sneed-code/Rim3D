// The fine wrinkles of worn cloth (docs/design/cloth.md "Wrinkles"), smaller than the points it is simulated on. Where the simulated cloth is
// shorter than it was cut, the length that is left over stands up in folds across the way it was pushed together: round a bent elbow, slanting
// from a twisted waist, stacked over a boot. Read by the garments' surface node (ClothText.h) and as C++ (ClothDamageSum.h): keep to what
// both languages read.

float FoldNoise(float x, float y, float seed)
{
	float i = floor(x);
	float j = floor(y);
	float u = x - i;
	float v = y - j;
	u = u * u * (3.0f - 2.0f * u);
	v = v * v * (3.0f - 2.0f * v);
	return lerp(lerp(DmgHash(i, j, seed), DmgHash(i + 1.0f, j, seed), u), lerp(DmgHash(i, j + 1.0f, seed), DmgHash(i + 1.0f, j + 1.0f, seed), u), v);
}

// How high the cloth stands at a place, metres. `x` round the limb and `y` down it, metres on the cloth; `shortU`, `shortV` how much shorter it is
// each way than it was cut (0.05: 5 %), `skew` how far it is pushed askew; `wave` from one fold to the next, metres: stiff cloth folds wide.
float ClothFoldHeight(float x, float y, float shortU, float shortV, float skew, float wave)
{
	float sum = 0.0f;
	float all = 0.00001f;
	float most = 0.0f;
	// Folds never run straight or even.
	float bendX = (FoldNoise(x / (3.1f * wave), y / (3.1f * wave), 1.0f) - 0.5f) * 1.5f * wave + (FoldNoise(x / (1.2f * wave), y / (1.2f * wave), 2.0f) - 0.5f) * 0.45f * wave;
	float bendY = (FoldNoise(x / (3.1f * wave), y / (3.1f * wave), 3.0f) - 0.5f) * 1.5f * wave + (FoldNoise(x / (1.2f * wave), y / (1.2f * wave), 4.0f) - 0.5f) * 0.45f * wave;
	for (int n = 0; n < 6; ++n)
	{
		float turn = float(n) * 0.5235988f;
		float c = cos(turn);
		float s = sin(turn);
		float pushed = shortU * c * c + shortV * s * s + skew * s * c - 0.008f;
		if (pushed <= 0.0f)
		{
			continue;
		}
		float across = (x + bendX) * c + (y + bendY) * s;
		float along = (y + bendY) * c - (x + bendX) * s;
		float own = float(n) * 7.3f;
		// Each fold is of its own strength and ends somewhere, where the next takes over.
		float strong = DmgEase(0.24f, 0.72f, FoldNoise(across / (2.3f * wave) + own, along / (4.4f * wave), 5.0f + own));
		float h = 0.5f + 0.5f * sin(across / wave * 6.2831853f + 3.0f * FoldNoise(along / (2.6f * wave), across / (5.0f * wave), 6.0f + own));
		h = h * h * (3.0f - 2.0f * h);
		float part = pushed * pushed;
		sum += part * strong * h;
		all += part;
		most = max(most, pushed);
	}
	return sum / all * wave * 0.68f * sqrt(min(most, 0.20f));
}
