// The tools' LCD pictures (Source/DeadIron/Sim/Lcd): the multimeter's and the torque wrench's readings
// painted into the screen's texture (0.13.0 playtest: "rendered in the screen rather than on it").
#include "simtest.h"

#include "Lcd/Lcd.h"

#include <cstdio>
#include <cstdlib>

using namespace DeadIronLcd;

namespace
{
// The share of the picture's pixels darker than the panel by a good margin (the figures' ink), in a box.
double InkShare(const std::vector<uint8_t>& P, int W, int X0, int Y0, int X1, int Y1)
{
	int N = 0, Dark = 0;
	for (int Y = Y0; Y < Y1; ++Y)
		for (int X = X0; X < X1; ++X)
		{
			++N;
			if (P[(size_t(Y) * W + X) * 4 + 1] < 90) ++Dark;
		}
	return N ? double(Dark) / N : 0.0;
}
} // namespace

int main(int argc, char** argv)
{
	SIMTEST_SECTION("Segments");
	SIMTEST_CHECK(SegmentsOf('8') == 0x7F, "8 lights all seven");
	SIMTEST_CHECK(SegmentsOf('1') == 0x06, "1 lights b and c");
	SIMTEST_CHECK(SegmentsOf(' ') == 0, "a blank lights nothing");
	for (char C : std::string("SET Nm V DC OL")) SIMTEST_CHECK(HasGlyph(C), "the dot matrix has every annunciator letter");

	SIMTEST_SECTION("The multimeter's panel");
	const int W = 256, H = 132;
	std::vector<uint8_t> P;
	Paint({{"12.6", 0.80, 0.42, 0.62, true, true, 3}, {"V DC", 0.94, 0.86, 0.14, false, true}}, W, H, P);
	SIMTEST_CHECK(P.size() == size_t(W) * H * 4, "one rgba pixel each");
	bool bOpaque = true;
	for (size_t I = 3; I < P.size(); I += 4) bOpaque = bOpaque && P[I] == 255;
	SIMTEST_CHECK(bOpaque, "every pixel opaque (the screen's quad covers the glass whole)");
	SIMTEST_CHECK(InkShare(P, W, 0, 0, W, H) > 0.05, "the figures are drawn in ink");
	SIMTEST_CHECK(InkShare(P, W, 0, 0, 20, 20) == 0.0, "the corner is bare panel");
	// A blank reading: only ghosts, no ink.
	std::vector<uint8_t> Blank;
	Paint({{"", 0.80, 0.42, 0.62, true, true, 3}}, W, H, Blank);
	SIMTEST_CHECK(InkShare(Blank, W, 0, 0, W, H) == 0.0, "an empty reading shows no figures (only faint ghosts)");
	bool bGhost = false;
	for (size_t I = 0; I < Blank.size(); I += 4) bGhost = bGhost || Blank[I + 1] < 160;
	SIMTEST_CHECK(bGhost, "the unlit segments faintly show");

	SIMTEST_SECTION("The torque wrench's panel");
	std::vector<uint8_t> Wr;
	Paint({{"450", 0.5, 0.40, 0.56, true, false, 3}, {"SET 450 Nm", 0.5, 0.85, 0.16, false, false}}, 256, 128, Wr);
	SIMTEST_CHECK(InkShare(Wr, 256, 0, 0, 256, 128) > 0.05, "the reading and the set line are drawn");

	// (A picture to look at: lcd_test <out.ppm>.)
	if (argc > 1)
		if (FILE* F = std::fopen(argv[1], "wb"))
		{
			std::fprintf(F, "P6 %d %d 255\n", W, H);
			for (size_t I = 0; I < P.size(); I += 4) std::fwrite(&P[I], 1, 3, F);
			std::fclose(F);
		}
	return SimTest::Finish("lcd_test");
}
