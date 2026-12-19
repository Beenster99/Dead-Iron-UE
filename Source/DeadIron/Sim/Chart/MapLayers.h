// The paper map's top layers, plain C++ (Docs/Director.md "The paper map and compass"). The printed sheet
// (Sim/Chart/PaperMap) is the ground only: the height tint, the hill shading, the contours, the water, the woods
// and the wet. Everything a person follows is drawn over it as lines, the way an Ordnance Survey or
// OpenStreetMap sheet draws them, crisp at any zoom, from the same files the map's ground was made from (so every
// baked map gets them too):
//   - roads (orange B roads, yellow minor roads, white service roads, all edged in ink) and tracks (a pale
//     track between two ink edges), from features.json's ways (OpenStreetMap);
//   - the burns and rivers (blue, as wide as they are), from features.json's streams;
//   - the trails (Trails/trails.json, Docs/Trails.md): mapped footpaths in red-brown dashes, bridleways in
//     long dashes, cycle tracks in blue, and the sheep trails nobody maps in fine brown dots (grey where rocky);
//   - walls (a solid ink line) and fences (a dashed one), from Barriers/barriers.json, once you're close in;
//   - marks: bridges and footbridges (the OS's two brackets), fords, gates and stiles, and the built jumps
//     (a red arrowhead pointing the way you take off).
// Line widths are screen pixels that grow with the zoom (as on a web map), never thinner than a hair.
//
// Draw answers a list of strokes for one view in that view's pixels: the chart panel draws them as Slate
// lines; Ink draws them into a printed sheet (the shed's wall map, and the tests' pictures).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Chart/PaperMap.h"
#include "Director/Sites.h"

namespace DeadIronChart
{
enum class EStyle : uint8_t
{
	Sheep,
	SheepRocky,
	Fence,
	Wall,
	Stream,
	River,
	Path,
	PathRocky,
	Bridleway,
	Cycleway,
	Track,
	Service,
	Minor,
	Road,
	Count
};

// Which style a features.json way or a trails.json trail is drawn in.
EStyle WayStyle(const std::string& Kind);
EStyle TrailStyle(const std::string& Kind, bool bRocky);

struct LayerLine
{
	EStyle Style = EStyle::Track;
	double Width = 0;   // metres on the ground
	std::vector<DeadIronDirector::Point> Pts;
	double X0 = 0, Z0 = 0, X1 = 0, Z1 = 0;   // its box
};

struct LayerMark
{
	enum class EKind : uint8_t { Bridge, Footbridge, Ford, Gate, Stile, Jump };
	EKind Kind = EKind::Gate;
	double X = 0, Z = 0;
	double DX = 0, DZ = -1;   // along the way (a bridge, a ford) or the take-off (a jump); unit
	double Span = 0;          // a bridge's span, m
	EStyle On = EStyle::Track;   // the way a bridge or a ford is on
};

// One view: sim metres at its top left corner (north-west), metres a pixel across and down, its size in pixels.
struct View
{
	double X0 = 0, Z0 = 0;
	double Mx = 1, Mz = 1;
	double W = 0, H = 0;
	double PxPerM() const { return 2.0 / (Mx + Mz); }
};

struct Stroke
{
	std::vector<float> P;   // x, y pairs in the view's pixels
	uint8_t R = 0, G = 0, B = 0;
	float A = 1;
	float Thick = 1;   // pixels
};

struct KeyLabel
{
	std::string Text;
	float X = 0, Y = 0;   // the row's middle, left of the text
};

class Layers
{
public:
	// The ways and burns from the features; the trails, crossings and jumps from <PackDir>/Trails/trails.json and the
	// walls, fences and gates from <PackDir>/Barriers/barriers.json if the map has them (PackDir ends in a slash).
	void Build(const DeadIronDirector::Features& F, const std::string& PackDir);
	void Draw(const View& V, std::vector<Stroke>& Out) const;

	size_t Count(EStyle S) const;
	size_t CountMarks(LayerMark::EKind K) const;
	const std::vector<LayerLine>& Lines() const { return All; }
	const std::vector<LayerMark>& Marks() const { return Mks; }

private:
	friend void Key(int, float, float, float, float, std::vector<Stroke>&, std::vector<KeyLabel>&, float&, float&);
	std::vector<LayerLine> All;   // in drawing order
	std::vector<LayerMark> Mks;
};

// The map's key: a sample of every layer, drawn by Layers::Draw itself so it always matches, with the sheet's own
// colours (woods, wet ground, water, contours) as swatches. Rows top to bottom in Columns columns ColW px wide and
// RowH px apart; the sample takes the first Sample px of a row and its label starts at Label (both from the
// column's left). Strokes and labels in the key's own pixels, from its top left.
void Key(int Columns, float ColW, float RowH, float Sample, float Label, std::vector<Stroke>& Out, std::vector<KeyLabel>& Labels, float& W, float& H);

// Draws strokes (in the sheet's own pixels) into a printed sheet, smoothed at their edges.
void Ink(const std::vector<Stroke>& Strokes, Sheet& Out);
// The view that is a whole sheet (one pixel a sheet pixel).
View SheetView(const Sheet& S);
} // namespace DeadIronChart
