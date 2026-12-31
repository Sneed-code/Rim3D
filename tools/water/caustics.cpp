// The block of light of docs/design/water.md "Caustics" for the previews (tools/water/caustics.py):
//   g++ -O2 -std=c++20 -I game/Source/Rim3DEditor tools/water/caustics.cpp -o build/caustics && build/caustics <out.bin>
// Out: int32 cells, frames, depths, then a byte each (light * 255 / Most) as CausticBake::Light orders them. Prints how even it is.
#include "CausticBake.h"

#include <cstdio>

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "caustics <out.bin>\n");
		return 2;
	}
	const std::vector<float> light = CausticBake::Light();
	std::vector<uint8_t> bytes(light.size());
	for (int d = 0; d < CausticBake::Depths; ++d)
	{
		double sum = 0.0, square = 0.0, bright = 0.0;
		for (size_t i = static_cast<size_t>(d); i < light.size(); i += CausticBake::Depths)
		{
			bytes[i] = CausticBake::Byte(light[i]);
			sum += light[i];
			square += light[i] * light[i];
			bright += light[i] >= CausticBake::Most ? 1.0 : 0.0;
		}
		const double n = static_cast<double>(light.size() / CausticBake::Depths);
		std::printf("%.2f m deep: mean %.3f, spread %.3f, %.2f%% cut off\n", CausticBake::DepthM[d], sum / n, std::sqrt(square / n - sum * sum / n / n), 100.0 * bright / n);
	}
	std::FILE* out = std::fopen(argv[1], "wb");
	const int32_t head[3] = {CausticBake::Cells, CausticBake::Frames, CausticBake::Depths};
	if (out == nullptr || std::fwrite(head, 4, 3, out) != 3 || std::fwrite(bytes.data(), 1, bytes.size(), out) != bytes.size())
	{
		return 1;
	}
	std::fclose(out);
	return 0;
}
