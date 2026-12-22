// Runs the fire simulation (game/Source/Rim3DEditor/FireSim.h) without Unreal, so the cloud can look at it.
//   g++ -O2 -std=c++20 -pthread -I game/Source/Rim3DEditor tools/fire_sim_preview.cpp -o build/fire_sim_preview
//   ./build/fire_sim_preview out_dir [size]
// Writes flame.rgba, fireball.rgba and jet.rgba (raw 8-bit RGBA: Heat Light Depth Opacity) for tools/fire_sim_preview.py.

#include "FireSim.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace
{
	void writeRaw(const std::string& Path, const blastfx::Image& Image)
	{
		std::vector<unsigned char> Bytes(Image.Pixels.size() * 4);
		auto Q = [](float V) { return static_cast<unsigned char>(blastfx::Clamp01(V) * 255.0f + 0.5f); };
		for (size_t I = 0; I < Image.Pixels.size(); ++I)
		{
			Bytes[I * 4 + 0] = Q(Image.Pixels[I].Heat);
			Bytes[I * 4 + 1] = Q(Image.Pixels[I].Light);
			Bytes[I * 4 + 2] = Q(Image.Pixels[I].Depth);
			Bytes[I * 4 + 3] = Q(Image.Pixels[I].Opacity);
		}
		FILE* File = std::fopen(Path.c_str(), "wb");
		if (!File)
		{
			std::fprintf(stderr, "cannot write %s\n", Path.c_str());
			std::exit(1);
		}
		std::fwrite(Bytes.data(), 1, Bytes.size(), File);
		std::fclose(File);
		std::printf("%s %d\n", Path.c_str(), Image.Size);
	}
}

int main(int Argc, char** Argv)
{
	const std::string Dir = Argc > 1 ? Argv[1] : ".";
	const int Size = Argc > 2 ? std::atoi(Argv[2]) : 1024;
	const char* Only = Argc > 3 ? Argv[3] : "";
	for (int K = 0; K < 3; ++K)
	{
		const firesim::Scene What = K == 0 ? firesim::Scene::Flame : (K == 1 ? firesim::Scene::Fireball : firesim::Scene::Jet);
		const std::string Name = K == 0 ? "flame" : (K == 1 ? "fireball" : "jet");
		if (Only[0] && Name != Only)
		{
			continue;
		}
		const auto Start = std::chrono::steady_clock::now();
		const blastfx::Image Image = firesim::MakeFlipbook(Size, What);
		const double Secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
		std::printf("%s: %.1f s\n", Name.c_str(), Secs);
		writeRaw(Dir + "/" + Name + ".rgba", Image);
	}
	return 0;
}
