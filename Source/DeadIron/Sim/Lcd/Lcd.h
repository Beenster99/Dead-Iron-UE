// A hand tool's liquid-crystal display painted as a picture (the multimeter's and the torque wrench's), so
// the game draws it IN the tool's screen as a texture on one flat quad (Kit/DILcdScreen), not as floating
// 3D letters over it (the person, 0.13.0 playtest: "the display on the multimeter and the torque wrench
// look like 3D letters overlaid on the display area - they should be rendered in the screen rather than on
// it and be careful not to create lots of new triangles").
//
// The look of a real 1970s-80s reflective LCD: a grey-green panel, dark seven-segment figures with their
// unlit segments faintly showing ("ghosts"), and small annunciator words in a 5 x 7 dot matrix. Painted
// with 4 x 4 supersampling so the edges are soft at hand distance. Plain C++: SimTest/Lcd checks it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronLcd
{
struct Rgba
{
	uint8_t R = 0, G = 0, B = 0, A = 255;
};

// The panel's colours (sRGB): the liquid crystal, its dark figures, and the ghost of an unlit segment.
struct Look
{
	Rgba Panel{150, 162, 138, 255};
	Rgba Ink{22, 28, 24, 255};
	Rgba Ghost{138, 150, 127, 255};
};

// A line on the panel: its text, its middle (0..1 across, 0..1 down), its height (share of the panel's
// height), and whether it is the big seven-segment figures (digits, '.', '-', ' ') or small dot-matrix words.
struct Line
{
	std::string Text;
	double X = 0.5, Y = 0.5;
	double Height = 0.5;
	bool bSegments = true;
	// Right-aligned on X (a meter's figures sit to the right), else centred.
	bool bRight = false;
	// Seven-segment cells to lay out (ghost "8"s in the empty ones), 0: as many as the text needs.
	int Cells = 0;
};

// The panel painted W x H (rgba, rows top down, sRGB), every pixel opaque.
void Paint(const std::vector<Line>& Lines, int W, int H, std::vector<uint8_t>& Out, const Look& L = Look());

// Which segments a seven-segment cell lights for a character (bit 0 a top, 1 b top right, 2 c bottom right,
// 3 d bottom, 4 e bottom left, 5 f top left, 6 g middle); 0 for a blank or one it can't show.
unsigned SegmentsOf(char C);
// Whether the 5 x 7 font has a character (a space is always blank).
bool HasGlyph(char C);
} // namespace DeadIronLcd
