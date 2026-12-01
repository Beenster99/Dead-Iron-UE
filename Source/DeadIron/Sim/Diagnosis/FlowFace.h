// The board's flow chart placed on a face, its words fitted to each box (Docs/Diagnosis.md "The flow chart on
// the board"; the person, 2026-12-01, of 0.8.0: "the problem solving board is messy, please adjust the font to
// fit the flow diagram. make sure that text is wrapped properly"). Where each box goes on the board (1880 x 1150
// pixels, its header bar over it) or in the panel (rows of a fixed height), and each box's words: wrapped at
// spaces (a word too long for the box broken with a hyphen), every line's true height allowed for, and the size
// brought down a step at a time until they fit inside it (a question's inside its pointed ends). Only
// at the smallest size are they cut short, with "...". Plain C++: Diagnosis/SDIFlowChart draws by it with
// Slate's own font measure; SimTest/Diagnosis/flow_test checks every chart fits, with a measure that errs wide.
#pragma once

#include <string>
#include <vector>

#include "Diagnosis/Flow.h"

namespace DeadIronDiagnosis
{
// The faces the chart is written in: the body, bold, and the manuals' condensed capitals (headings).
enum class EFlowFace
{
	Regular,
	Bold,
	Caps,
};

// How wide a run of words is, and how tall a line, at a size in points (Slate's font sizes).
struct FlowMeasure
{
	virtual ~FlowMeasure() = default;
	virtual float Width(const std::string& S, float Size, EFlowFace Face) const = 0;
	virtual float LineHeight(float Size, EFlowFace Face) const = 0;
};

// A measure that errs wide and tall (each letter at about the widest of its kind in the game's face, Roboto,
// and a line its full ascent and descent): the tests', and the game's before Slate is up.
struct FlowMeasureWide : FlowMeasure
{
	float Width(const std::string& S, float Size, EFlowFace Face) const override;
	float LineHeight(float Size, EFlowFace Face) const override;
};

struct FlowRect
{
	float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
	float Cx() const { return X + W * 0.5f; }
	float Cy() const { return Y + H * 0.5f; }
};

// The chart on a face W x H: the header (the board's), the grid's boxes, and the sizes its words start at.
struct FlowPlaced
{
	float W = 0.f, H = 0.f;
	bool bHeader = false;
	float HeadBar = 0.f, HeadSize = 0.f;     // the cloth-green bar and FAULT FINDING in it
	float TitleY = 0.f, TitleSize = 0.f;     // the truck's line under it
	float Top = 0.f, Bottom = 0.f, Left = 0.f, Right = 0.f;
	float Legend = 0.f, LegendSize = 0.f;    // the key along the foot
	float RowH = 0.f, ColW = 0.f, U = 1.f;   // a row, a column, and the scale the lines and sizes go by
	float TitlePt = 13.f, CapsPt = 14.f, TextPt = 10.f, LabelPt = 9.5f;
	std::vector<FlowRect> Boxes;             // one for each of the flow's nodes
};

// The panel's rows (the board's fit its face).
constexpr float FlowPanelRow = 96.f, FlowPanelTop = 10.f, FlowPanelLegend = 26.f;

// Places the flow on a face W x H (H 0: the panel's, as tall as its rows need, PanelHeight).
FlowPlaced PlaceFlow(const Flow& F, float W, float H, bool bHeader);
float PanelHeight(const Flow& F);

// A box's words, fitted.
struct FlowFit
{
	FlowRect Room;                          // where the words may go (a step's beside its number)
	std::vector<std::string> Title, Text;   // the lines
	float TitleSize = 0.f, TextSize = 0.f;  // their sizes
	EFlowFace TitleFace = EFlowFace::Bold, TextFace = EFlowFace::Regular;
	float TitleLine = 0.f, TextLine = 0.f;  // their lines' heights
	bool bFits = true;                      // false: cut short at the smallest size
	bool bTextLeftOut = false;              // the panel's: the words under the title left out (said under the chart)
	float Height() const { return TitleLine * float(Title.size()) + TextLine * float(Text.size()); }
};

// The words a node shows: its title (in capitals for the start, the fault found, the manual, stuck and struck
// off), and the words under it.
std::string FlowTitleShown(const FlowNode& N);
std::string FlowTextShown(const FlowNode& N);

// Fits node I's words in its box. On the board every word must fit; the panel's chart (its columns narrower)
// may leave out the words under a title, which the panel says in full under it.
// Most: no bigger than this to start (0: its own size).
FlowFit FitNode(const Flow& F, int I, const FlowPlaced& P, const FlowMeasure& M, float Most = 0.f);
// Every node's, boxes of a kind (the questions, the notes, the steps, a row's outcomes) in one size: the size
// the most crowded of them came down to.
std::vector<FlowFit> FitAll(const Flow& F, const FlowPlaced& P, const FlowMeasure& M);

// Words in lines no wider than Most (a word wider than that broken with a hyphen).
std::vector<std::string> WrapWords(const std::string& S, float Size, EFlowFace Face, float Most, const FlowMeasure& M);

// One line of words at Size, brought down to fit Most (no smaller than Least): the size.
float FitLine(const std::string& S, float Size, EFlowFace Face, float Most, float Least, const FlowMeasure& M);

// A question's box (a flow chart's decision: pointed at both ends, the points half its height deep) holds a
// block of words BlockW x BlockH, set in its middle, when the block's corners are inside its sides.
bool FlowInQuestion(float BlockW, float BlockH, const FlowRect& R);
} // namespace DeadIronDiagnosis
