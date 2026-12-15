// Offline preview of a grain bank (Docs/EngineSound.md): the granular engine driven through idle, a slow rev up pulling,
// a hold at the top, a fall coasting and back to idle, written as a 48 kHz mono 16-bit WAV for listening.
//   g++ -std=c++17 -O2 -I Source/DeadIron/Sim Tools/sound/granular_preview/granular_preview.cpp \
//       Source/DeadIron/Sim/TruckSound/Granular.cpp Source/DeadIron/Sim/Vehicle/SimJson.cpp -o build/granular_preview
//   build/granular_preview scout out.wav
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "TruckSound/Granular.h"

using namespace DeadIronSim;

int main(int argc, char** argv)
{
	if (argc < 3)
	{
		std::fprintf(stderr, "usage: granular_preview <bank> <out.wav>\n");
		return 2;
	}
	const std::string Dir = "Data/Sounds/Engines/";
	GrainBank B;
	std::string Err;
	if (!LoadGrainBank(Dir + argv[1] + "_grains.json", Dir + argv[1] + "_grains.wav", B, &Err))
	{
		std::fprintf(stderr, "bank: %s\n", Err.c_str());
		return 1;
	}
	const double Lo = B.IdleRpm > 0 ? B.IdleRpm : B.Lowest(), Hi = B.TopRpm > 0 ? B.TopRpm : B.Highest();
	GranularEngine G;
	G.SetBank(&B, 7);
	const int Rate = 48000, Block = 480;
	// (seconds, rpm at its end, load): idle, up pulling, top, down coasting, idle.
	struct Leg { double S, To, Load; } Legs[] = {{3, Lo, 0.1}, {6, Hi, 1.0}, {2, Hi, 0.9}, {5, Lo, 0.0}, {3, Lo, 0.1}};
	std::vector<float> Raw;
	double Rpm = Lo;
	std::vector<float> Buf(Block);
	for (const Leg& L : Legs)
	{
		const int N = int(L.S * Rate / Block);
		const double From = Rpm;
		for (int k = 0; k < N; k++)
		{
			const double U = (k + 1.0) / N;
			Rpm = From * std::pow(L.To / From, U);
			G.Set(Rpm, L.Load);
			G.Render(Buf.data(), Block, Rate);
			// (As the game plays it, Fix/DIEngineAudio: a little louder with the fuel on, Light 0.75 at none.)
			for (float& V : Buf) V *= float(0.75 + 0.25 * L.Load);
			Raw.insert(Raw.end(), Buf.begin(), Buf.end());
		}
	}
	// (The whole file scaled to peak at -1 dBFS: the game's own mix sets the level; this is for listening.)
	float Peak = 1e-6f;
	for (float V : Raw) Peak = std::fmax(Peak, std::fabs(V));
	std::vector<int16_t> Out;
	for (float V : Raw) Out.push_back(int16_t(std::lround(V / Peak * 0.891f * 32767)));
	FILE* F = std::fopen(argv[2], "wb");
	if (!F) return 1;
	auto U32 = [&](uint32_t V) { std::fwrite(&V, 4, 1, F); };
	auto U16 = [&](uint16_t V) { std::fwrite(&V, 2, 1, F); };
	std::fwrite("RIFF", 1, 4, F); U32(36 + uint32_t(Out.size() * 2)); std::fwrite("WAVEfmt ", 1, 8, F);
	U32(16); U16(1); U16(1); U32(Rate); U32(Rate * 2); U16(2); U16(16);
	std::fwrite("data", 1, 4, F); U32(uint32_t(Out.size() * 2)); std::fwrite(Out.data(), 2, Out.size(), F);
	std::fclose(F);
	std::printf("%s: %.0f-%.0f rpm, %llu cycles played, %llu moves\n", argv[2], Lo, Hi, (unsigned long long)G.GrainsPlayed(), (unsigned long long)G.Moves());
	return 0;
}
