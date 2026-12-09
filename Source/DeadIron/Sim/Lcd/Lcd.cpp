#include "Lcd/Lcd.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace DeadIronLcd
{
namespace
{
// The 5 x 7 font's rows, top first, bit 4 the leftmost column.
struct Glyph
{
	char C;
	uint8_t Rows[7];
};
const Glyph Font[] = {
	{'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
	{'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}}, {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
	{'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
	{'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
	{'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
	{'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}}, {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
	{'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}}, {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
	{'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}}, {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
	{'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}}, {'N', {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}},
	{'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
	{'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}}, {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
	{'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}}, {'m', {0x00, 0x00, 0x1A, 0x15, 0x15, 0x11, 0x11}},
	{'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}}, {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
	{'~', {0x00, 0x00, 0x08, 0x15, 0x02, 0x00, 0x00}},
};

const Glyph* GlyphOf(char C)
{
	for (const Glyph& G : Font)
		if (G.C == C) return &G;
	// (Upper case where the font has no lower case of it.)
	const char U = char(std::toupper((unsigned char)C));
	for (const Glyph& G : Font)
		if (G.C == U) return &G;
	return nullptr;
}

// Coverage of a supersampled canvas: Ink and Ghost layers, 0..1 each, Ss x the picture's size.
struct Cover
{
	int W = 0, H = 0;
	std::vector<float> Ink, Ghost;
	void Rect(std::vector<float>& L, double X0, double Y0, double X1, double Y1)
	{
		const int A = std::max(0, int(std::floor(X0))), B = std::min(W, int(std::ceil(X1)));
		const int C = std::max(0, int(std::floor(Y0))), D = std::min(H, int(std::ceil(Y1)));
		for (int Y = C; Y < D; ++Y)
			for (int X = A; X < B; ++X)
			{
				// (Inside the rectangle by the sample's middle.)
				const double Px = X + 0.5, Py = Y + 0.5;
				if (Px >= X0 && Px < X1 && Py >= Y0 && Py < Y1) L[size_t(Y) * W + X] = 1.f;
			}
	}
	// A segment: a long hexagon (pointed ends) from (X0, Y0) to (X1, Y1), horizontal or vertical, T thick.
	void Seg(std::vector<float>& L, double X0, double Y0, double X1, double Y1, double T)
	{
		const bool bH = std::fabs(Y1 - Y0) < 1e-9;
		const double Len = bH ? X1 - X0 : Y1 - Y0, Half = T * 0.5;
		const int A = std::max(0, int(std::floor(std::min(X0, X1) - Half))), B = std::min(W, int(std::ceil(std::max(X0, X1) + Half)));
		const int C = std::max(0, int(std::floor(std::min(Y0, Y1) - Half))), D = std::min(H, int(std::ceil(std::max(Y0, Y1) + Half)));
		for (int Y = C; Y < D; ++Y)
			for (int X = A; X < B; ++X)
			{
				const double Px = X + 0.5, Py = Y + 0.5;
				const double Along = bH ? Px - X0 : Py - Y0, Across = std::fabs(bH ? Py - Y0 : Px - X0);
				// (The ends taper to a point over Half, with a small gap between neighbours.)
				const double FromEnd = std::min(Along, Len - Along);
				if (FromEnd < 0.0) continue;
				if (Across <= std::min(Half, FromEnd)) L[size_t(Y) * W + X] = 1.f;
			}
	}
};

// One seven-segment cell, its box X0..X0+Cw, Y0..Y0+Ch, slanted a little, as real displays are.
void Cell(Cover& Cv, double X0, double Y0, double Cw, double Ch, unsigned Lit, bool bDot)
{
	const double T = Ch * 0.11, Gap = T * 0.35;
	const double L = X0 + T * 0.6, R = X0 + Cw - T * 0.6, Top = Y0 + T * 0.6, Bot = Y0 + Ch - T * 0.6, Mid = 0.5 * (Top + Bot);
	struct S
	{
		double X0, Y0, X1, Y1;
	};
	const S Segs[7] = {
		{L + Gap, Top, R - Gap, Top},   // a
		{R, Top + Gap, R, Mid - Gap},   // b
		{R, Mid + Gap, R, Bot - Gap},   // c
		{L + Gap, Bot, R - Gap, Bot},   // d
		{L, Mid + Gap, L, Bot - Gap},   // e
		{L, Top + Gap, L, Mid - Gap},   // f
		{L + Gap, Mid, R - Gap, Mid},   // g
	};
	for (int I = 0; I < 7; ++I) Cv.Seg((Lit & (1u << I)) ? Cv.Ink : Cv.Ghost, Segs[I].X0, Segs[I].Y0, Segs[I].X1, Segs[I].Y1, T);
	// The decimal point, after the cell at its foot.
	const double D = T * 1.1;
	Cv.Rect(bDot ? Cv.Ink : Cv.Ghost, R + T * 0.9, Bot - D * 0.5, R + T * 0.9 + D, Bot + D * 0.5);
}
} // namespace

unsigned SegmentsOf(char C)
{
	switch (C)
	{
	case '0': return 0x3F;
	case '1': return 0x06;
	case '2': return 0x5B;
	case '3': return 0x4F;
	case '4': return 0x66;
	case '5': return 0x6D;
	case '6': return 0x7D;
	case '7': return 0x07;
	case '8': return 0x7F;
	case '9': return 0x6F;
	case '-': return 0x40;
	case 'E': return 0x79;
	case 'L': return 0x38;
	case 'O': return 0x3F;
	default: return 0;
	}
}

bool HasGlyph(char C) { return C == ' ' || GlyphOf(C) != nullptr; }

void Paint(const std::vector<Line>& Lines, int W, int H, std::vector<uint8_t>& Out, const Look& Lk)
{
	constexpr int Ss = 4;
	Cover Cv;
	Cv.W = W * Ss;
	Cv.H = H * Ss;
	Cv.Ink.assign(size_t(Cv.W) * Cv.H, 0.f);
	Cv.Ghost.assign(size_t(Cv.W) * Cv.H, 0.f);
	for (const Line& Ln : Lines)
	{
		const double Ch = Ln.Height * Cv.H;
		const double Yc = Ln.Y * Cv.H;
		if (Ln.bSegments)
		{
			// Cells: one per figure, a decimal point riding on the figure before it.
			struct C
			{
				char Ch;
				bool bDot;
			};
			std::vector<C> Cells;
			for (char Ch2 : Ln.Text)
			{
				if (Ch2 == '.' && !Cells.empty()) Cells.back().bDot = true;
				else Cells.push_back({Ch2, false});
			}
			while (Ln.Cells > 0 && int(Cells.size()) < Ln.Cells) Cells.insert(Cells.begin(), C{' ', false});
			const double Cw = Ch * 0.56, Pitch = Cw * 1.28;
			const double Wide = Pitch * Cells.size();
			double X = Ln.bRight ? Ln.X * Cv.W - Wide : Ln.X * Cv.W - Wide * 0.5;
			for (const C& Cl : Cells)
			{
				Cell(Cv, X, Yc - Ch * 0.5, Cw, Ch, SegmentsOf(Cl.Ch), Cl.bDot);
				X += Pitch;
			}
		}
		else
		{
			// Dot-matrix words: each dot a square, a fifth of a gap round it.
			const double Dot = Ch / 7.0;
			const double Gw = Dot * 6.0;   // 5 dots and a space
			const double Wide = Gw * Ln.Text.size() - Dot;
			double X = Ln.bRight ? Ln.X * Cv.W - Wide : Ln.X * Cv.W - Wide * 0.5;
			const double Y0 = Yc - Ch * 0.5;
			for (char Ch2 : Ln.Text)
			{
				if (const Glyph* G = GlyphOf(Ch2))
					for (int Ry = 0; Ry < 7; ++Ry)
						for (int Rx = 0; Rx < 5; ++Rx)
							if (G->Rows[Ry] & (0x10 >> Rx))
							{
								const double Px = X + Rx * Dot, Py = Y0 + Ry * Dot, In = Dot * 0.1;
								Cv.Rect(Cv.Ink, Px + In, Py + In, Px + Dot - In, Py + Dot - In);
							}
				X += Gw;
			}
		}
	}
	// Down to the picture: each pixel the share of its samples in ink, ghost or bare panel.
	Out.assign(size_t(W) * H * 4, 0);
	for (int Y = 0; Y < H; ++Y)
		for (int X = 0; X < W; ++X)
		{
			double I = 0.0, G = 0.0;
			for (int Sy = 0; Sy < Ss; ++Sy)
				for (int Sx = 0; Sx < Ss; ++Sx)
				{
					const size_t K = size_t(Y * Ss + Sy) * Cv.W + (X * Ss + Sx);
					I += Cv.Ink[K];
					G += Cv.Ghost[K] * (1.0 - Cv.Ink[K]);
				}
			I /= Ss * Ss;
			G /= Ss * Ss;
			const double P = std::max(0.0, 1.0 - I - G);
			uint8_t* O = &Out[(size_t(Y) * W + X) * 4];
			O[0] = uint8_t(std::lround(Lk.Panel.R * P + Lk.Ink.R * I + Lk.Ghost.R * G));
			O[1] = uint8_t(std::lround(Lk.Panel.G * P + Lk.Ink.G * I + Lk.Ghost.G * G));
			O[2] = uint8_t(std::lround(Lk.Panel.B * P + Lk.Ink.B * I + Lk.Ghost.B * G));
			O[3] = 255;
		}
}
} // namespace DeadIronLcd
