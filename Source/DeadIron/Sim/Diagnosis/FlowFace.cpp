#include "Diagnosis/FlowFace.h"

#include <algorithm>
#include <cmath>

namespace DeadIronDiagnosis
{
namespace FlowFaceDetail
{
// A run of words as lines, and how big the block is.
struct FlowBlock
{
	std::vector<std::string> Title, Text;
	float W = 0.f, H = 0.f;
};

// A UTF-8 letter's length in bytes from its first.
size_t FlowLetter(const std::string& S, size_t At)
{
	const unsigned char C = static_cast<unsigned char>(S[At]);
	const size_t N = C < 0x80 ? 1 : C >= 0xf0 ? 4 : C >= 0xe0 ? 3 : C >= 0xc0 ? 2 : 1;
	return std::min(N, S.size() - At);
}

std::vector<std::string> FlowSplit(const std::string& S)
{
	std::vector<std::string> Out;
	std::string W;
	for (char C : S)
	{
		if (C == ' ')
		{
			if (!W.empty()) Out.push_back(W);
			W.clear();
		}
		else W += C;
	}
	if (!W.empty()) Out.push_back(W);
	return Out;
}

float FlowWidest(const std::vector<std::string>& Ls, float Size, EFlowFace Face, const FlowMeasure& M)
{
	float Most = 0.f;
	for (const std::string& L : Ls) Most = std::max(Most, M.Width(L, Size, Face));
	return Most;
}

std::string FlowUpper(std::string S)
{
	for (char& C : S)
		if (C >= 'a' && C <= 'z') C = char(C - 'a' + 'A');
	return S;
}

// Sizes in whole points, as Slate draws them.
float FlowPoints(float Size) { return std::max(6.f, std::round(Size)); }

// Words fitted to a room: the title over the text, both brought down together from their sizes (a step of a
// point at a time, no smaller than Least of them) until they fit; a question's words tried at narrower and
// narrower widths at each size, for the one that sits inside its pointed ends.
FlowFit FlowFitIn(const std::string& Title, EFlowFace TF, float TitlePt, const std::string& Text, EFlowFace SF, float TextPt, const FlowRect& Room, bool bQuestion,
	const FlowMeasure& M, bool bTextMayGo)
{
	// (No smaller than 9 points for a title, 8 for the words under it: still read from a step back.)
	const float Least = 0.55f;
	FlowFit Out;
	Out.Room = Room;
	Out.TitleFace = TF;
	Out.TextFace = SF;
	const float Top = FlowPoints(TitlePt), Bottom = std::min(Top, std::max(9.f, FlowPoints(TitlePt * Least)));
	static const float Widths[] = {1.f, 0.88f, 0.76f, 0.64f, 0.52f, 0.4f};
	for (float TS = Top; TS >= Bottom; TS -= 1.f)
	{
		const float SS = std::max(8.f, FlowPoints(TextPt * TS / Top));
		const float TL = M.LineHeight(TS, TF), SL = M.LineHeight(SS, SF);
		const int Tries = bQuestion ? int(sizeof(Widths) / sizeof(Widths[0])) : 1;
		for (int I = 0; I < Tries; ++I)
		{
			const float Most = bQuestion ? Room.W * Widths[I] : Room.W;
			FlowBlock B;
			B.Title = WrapWords(Title, TS, TF, Most, M);
			B.Text = WrapWords(Text, SS, SF, Most, M);
			B.W = std::max(FlowWidest(B.Title, TS, TF, M), FlowWidest(B.Text, SS, SF, M));
			B.H = TL * float(B.Title.size()) + SL * float(B.Text.size());
			const bool bIn = bQuestion ? FlowInQuestion(B.W, B.H, Room) : (B.W <= Room.W + 0.01f && B.H <= Room.H + 0.01f);
			if (!bIn) continue;
			Out.Title = B.Title;
			Out.Text = B.Text;
			Out.TitleSize = TS;
			Out.TextSize = SS;
			Out.TitleLine = TL;
			Out.TextLine = SL;
			return Out;
		}
	}
	// Too many words for the box even at the smallest. The panel's chart leaves out the words under the title
	// (the panel says them in full under the chart); otherwise as many lines as it holds, the last cut "...".
	if (bTextMayGo && !Text.empty())
	{
		FlowFit Short = FlowFitIn(Title, TF, TitlePt, std::string(), SF, TextPt, Room, bQuestion, M, false);
		Short.bTextLeftOut = true;
		if (Short.bFits) return Short;
	}
	Out.bFits = false;
	Out.TitleSize = Bottom;
	Out.TextSize = std::max(8.f, FlowPoints(TextPt * Bottom / Top));
	Out.TitleLine = M.LineHeight(Out.TitleSize, TF);
	Out.TextLine = M.LineHeight(Out.TextSize, SF);
	const FlowRect In = bQuestion ? FlowRect{Room.X + Room.H * 0.5f, Room.Y, Room.W - Room.H, Room.H} : Room;
	std::vector<std::string> T = WrapWords(Title, Out.TitleSize, TF, In.W, M), X = WrapWords(Text, Out.TextSize, SF, In.W, M);
	const int Holds = std::max(1, int(std::floor((In.H + 0.01f) / Out.TitleLine)));
	auto Cut = [&](std::vector<std::string>& Ls, float Size, EFlowFace Face, size_t Keep) {
		if (Ls.size() <= Keep) return;
		Ls.resize(Keep);
		if (Keep == 0) return;
		std::string& L = Ls.back();
		while (L.size() > 1 && M.Width(L + "...", Size, Face) > In.W) L.pop_back();
		L += "...";
	};
	Cut(T, Out.TitleSize, TF, size_t(Holds));
	const float Left = In.H - Out.TitleLine * float(T.size());
	Cut(X, Out.TextSize, SF, size_t(std::max(0, int(std::floor((Left + 0.01f) / Out.TextLine)))));
	Out.Title = T;
	Out.Text = X;
	return Out;
}
} // namespace FlowFaceDetail
using namespace FlowFaceDetail;

float FlowMeasureWide::Width(const std::string& S, float Size, EFlowFace Face) const
{
	float Ems = 0.f;
	for (size_t I = 0; I < S.size(); I += FlowLetter(S, I))
	{
		const char C = S[I];
		float E = 0.6f;
		if (static_cast<unsigned char>(C) >= 0x80) E = 0.72f;
		else if (C == ' ') E = 0.27f;
		else if (C == 'M' || C == 'W') E = 0.92f;
		else if (C == 'I') E = 0.32f;
		else if (C >= 'A' && C <= 'Z') E = 0.71f;
		else if (C == 'm' || C == 'w') E = 0.9f;
		else if (C == 'i' || C == 'l' || C == 'j') E = 0.28f;
		else if (C == 'f' || C == 't' || C == 'r') E = 0.4f;
		else if (C >= 'a' && C <= 'z') E = 0.59f;
		else if (C >= '0' && C <= '9') E = 0.6f;
		else if (C == '.' || C == ',' || C == ':' || C == ';' || C == '\'' || C == '!') E = 0.28f;
		else if (C == '-' || C == '(' || C == ')') E = 0.38f;
		Ems += E;
	}
	const float K = Face == EFlowFace::Bold ? 1.06f : Face == EFlowFace::Caps ? 0.9f : 1.f;
	return Ems * K * Size * (96.f / 72.f);
}

float FlowMeasureWide::LineHeight(float Size, EFlowFace) const { return Size * (96.f / 72.f) * 1.25f; }

bool FlowInQuestion(float BlockW, float BlockH, const FlowRect& R)
{
	// Its sides close in at the points a box's height apart (half its height deep at each end), so a block
	// h high has W - h across at its top and foot; a margin all round so the words don't touch.
	return R.W > 0.f && R.H > 0.f && BlockH <= R.H * 0.86f && BlockW <= (R.W - BlockH) * 0.92f;
}

std::vector<std::string> WrapWords(const std::string& S, float Size, EFlowFace Face, float Most, const FlowMeasure& M)
{
	std::vector<std::string> Out;
	std::string Line;
	for (std::string W : FlowSplit(S))
	{
		const std::string Try = Line.empty() ? W : Line + " " + W;
		if (M.Width(Try, Size, Face) <= Most)
		{
			Line = Try;
			continue;
		}
		if (!Line.empty()) Out.push_back(Line);
		Line.clear();
		// A word too long for a line on its own: broken with a hyphen, as much on each line as goes.
		while (M.Width(W, Size, Face) > Most)
		{
			size_t Cut = FlowLetter(W, 0);
			for (size_t Next = Cut; Next < W.size(); Next += FlowLetter(W, Next))
			{
				if (M.Width(W.substr(0, Next) + "-", Size, Face) > Most) break;
				Cut = Next;
			}
			if (Cut >= W.size()) break;
			Out.push_back(W.substr(0, Cut) + "-");
			W = W.substr(Cut);
		}
		Line = W;
	}
	if (!Line.empty()) Out.push_back(Line);
	return Out;
}

float FitLine(const std::string& S, float Size, EFlowFace Face, float Most, float Least, const FlowMeasure& M)
{
	float At = FlowPoints(Size);
	while (At > FlowPoints(Least) && M.Width(S, At, Face) > Most) At -= 1.f;
	return At;
}

float PanelHeight(const Flow& F)
{
	const int Rows = !F.Nodes.empty() ? std::max(1, F.Rows) : 1;
	return FlowPanelTop + float(Rows) * FlowPanelRow + FlowPanelLegend + 8.f;
}

FlowPlaced PlaceFlow(const Flow& F, float W, float H, bool bHeader)
{
	FlowPlaced P;
	P.W = W;
	P.H = H > 0.f ? H : PanelHeight(F);
	P.bHeader = bHeader;
	const float Ht = P.H;
	P.Top = FlowPanelTop;
	if (bHeader)
	{
		// The header bar, then the truck's line under it (a full line's height of room for it).
		P.HeadBar = Ht * 0.08f;
		P.HeadSize = P.HeadBar * 0.36f;
		P.TitleSize = Ht * 0.03f;
		P.TitleY = P.HeadBar + Ht * 0.018f;
		P.Top = P.TitleY + P.TitleSize * 2.1f;
	}
	P.Legend = bHeader ? Ht * 0.04f : FlowPanelLegend;
	P.LegendSize = bHeader ? Ht * 0.017f : 10.f;
	P.Left = W * 0.025f;
	P.Right = W * 0.975f;
	P.Bottom = Ht - P.Legend - (bHeader ? Ht * 0.012f : 4.f);

	// The grid: rows down, columns across, as BuildFlow laid it out; a tenth on the left for the NOW tag.
	const int Rows = std::max(1, F.Rows), Cols = std::max(1, F.Cols);
	const float AreaW = (P.Right - P.Left) * 0.9f, AreaH = P.Bottom - P.Top;
	P.RowH = bHeader ? std::min(AreaH / float(Rows), Ht * 0.15f) : FlowPanelRow;
	P.ColW = std::min(AreaW / float(Cols), AreaW * 0.36f);
	P.U = std::min(1.8f, std::max(0.5f, P.RowH / 90.f));
	P.TitlePt = 13.f * P.U;
	P.CapsPt = 14.f * P.U;
	P.TextPt = 10.f * P.U;
	P.LabelPt = 9.5f * P.U;
	const float X0 = P.Left + (P.Right - P.Left) * 0.1f, Y0 = P.Top;
	const float GapX = P.ColW * 0.06f, GapY = P.RowH * 0.32f;
	const float StepW = std::max(P.ColW * float(Cols), std::min(AreaW, P.ColW * 2.6f)) - 2.f * GapX;
	for (const FlowNode& N : F.Nodes)
	{
		FlowRect R{X0 + float(N.Col) * P.ColW + GapX, Y0 + float(N.Row) * P.RowH + GapY * 0.5f, P.ColW - 2.f * GapX, P.RowH - GapY};
		if (N.Kind == EFlowNode::Step) R.W = StepW;
		P.Boxes.push_back(R);
	}
	return P;
}

std::string FlowTitleShown(const FlowNode& N)
{
	if (N.Kind == EFlowNode::Manual) return "SEE THE MANUAL";
	const bool bCaps = N.Kind == EFlowNode::Start || N.Kind == EFlowNode::Found || N.Kind == EFlowNode::Stuck || N.Kind == EFlowNode::Struck;
	return bCaps ? FlowUpper(N.Title) : N.Title;
}

std::string FlowTextShown(const FlowNode& N) { return N.Kind == EFlowNode::Manual ? FlowUpper(N.Text) : N.Text; }

FlowFit FitNode(const Flow& F, int I, const FlowPlaced& P, const FlowMeasure& M, float Most)
{
	const FlowNode& N = F.Nodes[size_t(I)];
	const FlowRect& R = P.Boxes[size_t(I)];
	const float U = P.U;
	const std::string Title = FlowTitleShown(N), Text = FlowTextShown(N);
	// (Most: the size a title starts from at most, the words under it in proportion.)
	const float Cap = Most > 0.f ? Most : 1e9f;
	auto Start = [&](float Pt) { return std::min(Pt, Cap); };
	auto Under = [&](float TitlePt, float TextPt) { return TextPt * Start(TitlePt) / TitlePt; };
	switch (N.Kind)
	{
	case EFlowNode::Asked:
	case EFlowNode::Ask:
		return FlowFitIn(Title, EFlowFace::Bold, Start(P.TitlePt), Text, EFlowFace::Regular, Under(P.TitlePt, P.TextPt), R, true, M, !P.bHeader);
	case EFlowNode::Step:
	{
		// Beside the orange disc with its number.
		const float D = std::min(R.H * 0.8f, P.RowH * 0.6f);
		const float TX = R.X + R.H * 0.12f + D + 12.f * U;
		return FlowFitIn(Title, EFlowFace::Bold, Start(P.TitlePt), std::string(), EFlowFace::Regular, P.TextPt, FlowRect{TX, R.Y + 3.f * U, R.X + R.W - TX - 8.f * U, R.H - 6.f * U}, false, M, false);
	}
	default:
		break;
	}
	EFlowFace TF = EFlowFace::Bold, SF = EFlowFace::Regular;
	float TP = P.TitlePt, SP = P.TextPt;
	switch (N.Kind)
	{
	case EFlowNode::Start:
	case EFlowNode::Found:
	case EFlowNode::Stuck:
		TF = EFlowFace::Caps;
		TP = P.CapsPt;
		break;
	case EFlowNode::Manual:
		TF = SF = EFlowFace::Caps;
		TP = SP = P.CapsPt;
		break;
	case EFlowNode::Struck:
		TF = EFlowFace::Caps;
		TP = P.LabelPt;
		break;
	default:
		break;
	}
	const float PadX = 8.f * U, PadY = 4.f * U;
	return FlowFitIn(Title, TF, Start(TP), Text, SF, Under(TP, SP), FlowRect{R.X + PadX, R.Y + PadY, R.W - 2.f * PadX, R.H - 2.f * PadY}, false, M, !P.bHeader && N.Kind != EFlowNode::Manual);
}

std::vector<FlowFit> FitAll(const Flow& F, const FlowPlaced& P, const FlowMeasure& M)
{
	std::vector<FlowFit> Out;
	for (int I = 0; I < int(F.Nodes.size()); ++I) Out.push_back(FitNode(F, I, P, M));
	// Boxes of a kind in one size, as a manual sets them: the questions, the notes, the steps, and the
	// outcomes along a row, each at the size the most crowded of them came down to.
	auto Same = [&](const FlowNode& A, const FlowNode& B) { return A.Kind == B.Kind && (A.Kind != EFlowNode::Outcome || A.Row == B.Row); };
	for (int I = 0; I < int(F.Nodes.size()); ++I)
	{
		float Least = Out[size_t(I)].TitleSize;
		for (int J = 0; J < int(F.Nodes.size()); ++J)
			if (Same(F.Nodes[size_t(I)], F.Nodes[size_t(J)])) Least = std::min(Least, Out[size_t(J)].TitleSize);
		if (Least < Out[size_t(I)].TitleSize)
		{
			const FlowFit Again = FitNode(F, I, P, M, Least);
			if (Again.bFits) Out[size_t(I)] = Again;
		}
	}
	return Out;
}
} // namespace DeadIronDiagnosis
