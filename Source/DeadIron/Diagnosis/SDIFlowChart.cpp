#include "Diagnosis/SDIFlowChart.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Sim/Diagnosis/FlowFace.h"
#include "Sim/Prompts/PromptPick.h"
#include "Styling/CoreStyle.h"

using namespace DeadIronDiagnosis;

namespace DIFlowChartDetail
{
// The workshop manuals' look (Docs/Manuals.md "The look"): paper, ink, rules, one spot orange; the cloth and
// foil of the covers for the header and the manual's tab; green, amber and red only for found, open and stuck.
const FLinearColor FlowPaper(FColor(0xf1, 0xef, 0xe8)), FlowInk(FColor(0x1d, 0x1f, 0x1c)), FlowInk2(FColor(0x4b, 0x4f, 0x49));
const FLinearColor FlowRule(FColor(0xb9, 0xb6, 0xab)), FlowOrange(FColor(0xd9, 0x52, 0x1c)), FlowCloth(FColor(0x23, 0x37, 0x2d));
const FLinearColor FlowFoil(FColor(0xd8, 0xbd, 0x78)), FlowGreen(FColor(0x2f, 0x7d, 0x3b)), FlowAmber(FColor(0xb3, 0x74, 0x00));
const FLinearColor FlowRed(FColor(0xb3, 0x26, 0x1e)), FlowLitFill(FColor(0xfb, 0xe4, 0xd6)), FlowNoteFill(FColor(0xe6, 0xe3, 0xda));
const FLinearColor FlowGoodFill(FColor(0xe3, 0xee, 0xdf)), FlowBadFill(FColor(0xf6, 0xdf, 0xdc));

FString FlowUtf(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
std::string FlowU8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
// A size in whole points, as Slate draws it.
float FlowPointsOf(float Size) { return float(FMath::Max(6, FMath::RoundToInt(Size))); }

// Headings in condensed capitals, body in the plain face (the manuals' Barlow Condensed and Plex Sans).
FSlateFontInfo FlowFont(float Size, EFlowFace Face)
{
	return FCoreStyle::GetDefaultFontStyle(Face == EFlowFace::Caps ? "BoldCondensed" : Face == EFlowFace::Bold ? "Bold" : "Regular", FMath::Max(6, FMath::RoundToInt(Size)));
}

// The words measured as Slate draws them (Sim/Diagnosis/FlowFace fits each box's words by it); before Slate
// is up, the measure that errs wide.
struct FFlowSlateMeasure : FlowMeasure
{
	FlowMeasureWide Wide;
	float Width(const std::string& S, float Size, EFlowFace Face) const override
	{
		if (!FSlateApplication::IsInitialized()) return Wide.Width(S, Size, Face);
		return float(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(FlowUtf(S), FlowFont(Size, Face)).X);
	}
	float LineHeight(float Size, EFlowFace Face) const override
	{
		if (!FSlateApplication::IsInitialized()) return Wide.LineHeight(Size, Face);
		return float(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->GetMaxCharacterHeight(FlowFont(Size, Face)));
	}
};

bool FlowQuestion(EFlowNode K) { return K == EFlowNode::Asked || K == EFlowNode::Ask; }
bool FlowCaps(EFlowNode K) { return K == EFlowNode::Start || K == EFlowNode::Found || K == EFlowNode::Manual || K == EFlowNode::Stuck || K == EFlowNode::Struck; }
} // namespace DIFlowChartDetail
using namespace DIFlowChartDetail;

void SDIFlowChart::Construct(const FArguments& InArgs)
{
	Width = InArgs._Width;
	Height = InArgs._Height;
	bHeader = InArgs._bHeader;
	Plain = FSlateRoundedBoxBrush(FlowPaper, 8.f, FlowInk, 2.f);
	Lit = FSlateRoundedBoxBrush(FlowLitFill, 8.f, FlowOrange, 5.f);
	Good = FSlateRoundedBoxBrush(FlowGoodFill, 8.f, FlowGreen, 3.f);
	Amber = FSlateRoundedBoxBrush(FlowPaper, 8.f, FlowAmber, 2.f);
	Bad = FSlateRoundedBoxBrush(FlowBadFill, 8.f, FlowRed, 3.f);
	Cloth = FSlateRoundedBoxBrush(FlowCloth, 6.f, FlowFoil, 2.f);
	Note = FSlateRoundedBoxBrush(FlowNoteFill, 4.f, FlowRule, 1.f);
	Step = FSlateRoundedBoxBrush(FlowPaper, 4.f, FlowRule, 1.5f);
	Pill = FSlateRoundedBoxBrush(FlowOrange, 8.f, FlowOrange, 0.f);
	Pill.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	Fill = FSlateRoundedBoxBrush(FLinearColor::White, 0.f, FLinearColor::White, 0.f);
}

void SDIFlowChart::SetSheet(const FDIFlowSheet& InSheet)
{
	Shown = InSheet;
	// A truck is "it" on the board, never "she" or "her" (the person's rule, Docs/Manuals.md): the charts' own
	// words, and the card's, put that way as they are drawn.
	auto It = [](const FString& S) { return FlowUtf(DeadIronPrompts::ItNotHer(FlowU8(S))); };
	Shown.Title = It(Shown.Title);
	Shown.Message = It(Shown.Message);
	for (FlowNode& N : Shown.Flow.Nodes)
	{
		N.Title = DeadIronPrompts::ItNotHer(N.Title);
		N.Text = DeadIronPrompts::ItNotHer(N.Text);
	}
	for (FlowEdge& E : Shown.Flow.Edges) E.Label = DeadIronPrompts::ItNotHer(E.Label);
	Invalidate(EInvalidateWidgetReason::Layout);
}

FVector2D SDIFlowChart::ComputeDesiredSize(float) const
{
	if (Height > 0.f) return FVector2D(Width, Height);
	return FVector2D(Width, PanelHeight(Shown.Flow));
}

FString SDIFlowChart::Written() const
{
	TArray<FString> L;
	if (bHeader)
	{
		L.Add(Shown.Head);
		if (!Shown.Bay.IsEmpty()) L.Add(TEXT("[ ") + Shown.Bay + TEXT(" v ]"));
		L.Add(Shown.Title);
	}
	if (!Shown.Message.IsEmpty()) L.Add(Shown.Message);
	for (const FlowNode& N : Shown.Flow.Nodes)
	{
		FString T = FlowUtf(N.Title);
		if (FlowCaps(N.Kind)) T = T.ToUpper();
		if (N.Kind == EFlowNode::Step) T = FString::Printf(TEXT("%d. %s"), N.Number, *T);
		if (!N.Text.empty()) T += TEXT(" (") + FlowUtf(N.Text) + TEXT(")");
		L.Add((N.bLit ? TEXT("> ") : TEXT("")) + T);
	}
	return FString::Join(L, TEXT("\n"));
}

int32 SDIFlowChart::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2D Size = G.GetLocalSize();
	const float W = float(Size.X), H = float(Size.Y);
	const int32 Back = LayerId, Lines = LayerId + 1, Boxes = LayerId + 2, Words = LayerId + 3;
	const FFlowSlateMeasure M;
	auto Box = [&](int32 Layer, const FSlateBrush* B, float X, float Y, float BW, float BH, const FLinearColor& C) {
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(BW, BH), FSlateLayoutTransform(FVector2f(X, Y))), B, ESlateDrawEffect::None, C);
	};
	auto Line = [&](const TArray<FVector2f>& Pts, const FLinearColor& C, float Thick) {
		if (Pts.Num() >= 2) FSlateDrawElement::MakeLines(Out, Lines, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, Thick);
	};
	// A line of words, its top at Y (a line's full height under it).
	auto Text = [&](const std::string& S, float X, float Y, float Pt, EFlowFace Face, const FLinearColor& C) {
		const FString T = FlowUtf(S);
		FSlateDrawElement::MakeText(Out, Words, G.ToPaintGeometry(FVector2f(FMath::Max(10.f, M.Width(S, Pt, Face) + 4.f), M.LineHeight(Pt, Face)), FSlateLayoutTransform(FVector2f(X, Y))), T,
			FlowFont(Pt, Face), ESlateDrawEffect::None, C);
	};
	// Lines of words centred across on Cx, from Y down; where they end.
	auto Centred = [&](const std::vector<std::string>& Ls, float Cx, float Y, float Pt, EFlowFace Face, const FLinearColor& C) {
		const float LH = M.LineHeight(Pt, Face);
		for (const std::string& S : Ls)
		{
			Text(S, Cx - M.Width(S, Pt, Face) * 0.5f, Y, Pt, Face, C);
			Y += LH;
		}
		return Y;
	};

	// Where everything goes, and how big its words are (Sim/Diagnosis/FlowFace: the same the tests check fits).
	const Flow& Fl = Shown.Flow;
	const FlowPlaced P = PlaceFlow(Fl, W, H, bHeader);
	const float U = P.U;

	// The sheet.
	Box(Back, &Fill, 0.f, 0.f, W, H, FlowPaper);
	if (bHeader)
	{
		// The header bar, as a manual's chapter head: cloth green, the words in foil, an orange rule under it.
		const float HB = P.HeadBar;
		Box(Back + 1, &Fill, 0.f, 0.f, W, HB, FlowCloth);
		Box(Back + 1, &Fill, 0.f, HB, W, FMath::Max(3.f, H * 0.006f), FlowOrange);
		const std::string Head = FlowU8(Shown.Head);
		const float HeadPt = FlowPointsOf(P.HeadSize);
		float BayW = 0.f;
		if (!Shown.Bay.IsEmpty())
		{
			// The bay picker: a foil-edged tab at the right.
			const std::string S = FlowU8(Shown.Bay + TEXT("  v"));
			const float BayPt = FitLine(S, P.HeadSize * 0.8f, EFlowFace::Caps, W * 0.45f - HB * 0.6f, 9.f, M);
			BayW = M.Width(S, BayPt, EFlowFace::Caps) + HB * 0.6f;
			const float BH = HB * 0.62f;
			Box(Boxes, &Cloth, W - W * 0.025f - BayW, (HB - BH) * 0.5f, BayW, BH, FlowCloth);
			Text(S, W - W * 0.025f - BayW + HB * 0.3f, (HB - M.LineHeight(BayPt, EFlowFace::Caps)) * 0.5f, BayPt, EFlowFace::Caps, FlowFoil);
		}
		const float HeadFit = FitLine(Head, HeadPt, EFlowFace::Caps, W * 0.95f - BayW - W * 0.03f, 9.f, M);
		Text(Head, W * 0.025f, (HB - M.LineHeight(HeadFit, EFlowFace::Caps)) * 0.5f, HeadFit, EFlowFace::Caps, FlowFoil);
		// The truck's line, brought down to fit across.
		const std::string Title = FlowU8(Shown.Title);
		Text(Title, P.Left, P.TitleY, FitLine(Title, P.TitleSize, EFlowFace::Caps, P.Right - P.Left, 9.f, M), EFlowFace::Caps, FlowInk);
	}

	if (!Shown.Message.IsEmpty() || Fl.Nodes.empty())
	{
		const float Pt = FlowPointsOf(bHeader ? H * 0.032f : 15.f);
		const std::vector<std::string> Ls = WrapWords(FlowU8(Shown.Message), Pt, EFlowFace::Bold, (P.Right - P.Left) * 0.7f, M);
		Centred(Ls, W * 0.5f, (P.Top + P.Bottom) * 0.5f - M.LineHeight(Pt, EFlowFace::Bold) * float(Ls.size()) * 0.5f, Pt, EFlowFace::Bold, FlowInk2);
		return Words;
	}
	const std::vector<FlowRect>& R = P.Boxes;

	// The arrows first (under the boxes), each answer's words on its arrow in a paper patch, all in one size: the
	// size the longest needs to sit within its column.
	const float LabelPt = FlowPointsOf(P.LabelPt);
	float ArrowPt = LabelPt;
	for (const FlowEdge& E : Fl.Edges)
		if (!E.Label.empty()) ArrowPt = FMath::Min(ArrowPt, FitLine(FlowU8(FlowUtf(E.Label).ToUpper()), LabelPt, EFlowFace::Caps, P.ColW * 0.88f - 10.f * U, 8.f, M));
	for (const FlowEdge& E : Fl.Edges)
	{
		if (E.From < 0 || E.To < 0 || E.From >= int32(R.size()) || E.To >= int32(R.size())) continue;
		const FlowRect& A = R[size_t(E.From)];
		const FlowRect& B = R[size_t(E.To)];
		const FlowNode& NA = Fl.Nodes[size_t(E.From)];
		const FlowNode& NB = Fl.Nodes[size_t(E.To)];
		const FLinearColor C = E.bTaken ? FlowInk : NB.Kind == EFlowNode::Struck ? FlowRule : FlowInk2;
		const float Thick = (E.bTaken ? 3.f : 2.f) * U;
		FVector2f End, Dir;
		float LabelY = 0.f, LabelX = 0.f;
		const float AH = 9.f * U;
		if (NB.Row == NA.Row)
		{
			// Beside it: a short arrow across.
			const FVector2f From(A.X + A.W, A.Cy()), To(B.X, B.Cy());
			Line({From, To}, C, Thick);
			End = To;
			Dir = FVector2f(1.f, 0.f);
			LabelX = (From.X + To.X) * 0.5f;
			LabelY = From.Y;
		}
		else
		{
			// Down: straight, or down, across and down again to a box in another column.
			const float FromX = NA.Kind == EFlowNode::Step ? A.X + P.RowH * 0.3f : A.Cx();
			const float ToX = NB.Kind == EFlowNode::Step ? B.X + P.RowH * 0.3f : B.Cx();
			const FVector2f From(FromX, A.Y + A.H), To(ToX, B.Y);
			if (FMath::IsNearlyEqual(From.X, To.X, 1.f)) Line({From, To}, C, Thick);
			else
			{
				Line({From, FVector2f(From.X, From.Y + (To.Y - From.Y) * 0.15f), FVector2f(To.X, From.Y + (To.Y - From.Y) * 0.15f), To}, C, Thick);
			}
			End = To;
			Dir = FVector2f(0.f, 1.f);
			LabelX = To.X;
			// (Under where the arrows to a row turn down, above the head, so the head shows: a row's all level.)
			LabelY = (From.Y + (To.Y - From.Y) * 0.15f + To.Y - AH) * 0.5f;
		}
		const FVector2f Side(-Dir.Y, Dir.X);
		Line({End - Dir * AH + Side * AH * 0.6f, End, End - Dir * AH - Side * AH * 0.6f}, C, Thick);
		if (!E.Label.empty())
		{
			const std::string S = FlowU8(FlowUtf(E.Label).ToUpper());
			// (On the arrow, across it.)
			const float Pt = ArrowPt;
			const float LW = M.Width(S, Pt, EFlowFace::Caps) + 10.f * U, LH = M.LineHeight(Pt, EFlowFace::Caps);
			const float LX = LabelX - LW * 0.5f;
			Box(Boxes, &Fill, LX, LabelY - LH * 0.5f, LW, LH, FlowPaper);
			Text(S, LX + 5.f * U, LabelY - LH * 0.5f, Pt, EFlowFace::Caps, E.bTaken ? FlowInk : FlowInk2);
		}
	}

	// The boxes, and their words fitted to them.
	const std::vector<FlowFit> Fits = FitAll(Fl, P, M);
	for (int32 I = 0; I < int32(Fl.Nodes.size()); ++I)
	{
		const FlowNode& N = Fl.Nodes[size_t(I)];
		const FlowRect& Rc = R[size_t(I)];
		const FlowFit& Fit = Fits[size_t(I)];
		FLinearColor TitleC = FlowInk, SubC = FlowInk2;
		if (FlowQuestion(N.Kind))
		{
			// A question: a flow chart's decision box, pointed at both ends, the lit one in thick orange.
			const FLinearColor C = N.bLit ? FlowOrange : FlowInk;
			const float T = (N.bLit ? 4.f : 2.f) * U, D = Rc.H * 0.5f;
			// (Paper under it, so the arrows behind don't show through.)
			Box(Lines, &Fill, Rc.X + D, Rc.Y, Rc.W - 2.f * D, Rc.H, FlowPaper);
			Line({FVector2f(Rc.X, Rc.Cy()), FVector2f(Rc.X + D, Rc.Y), FVector2f(Rc.X + Rc.W - D, Rc.Y), FVector2f(Rc.X + Rc.W, Rc.Cy()), FVector2f(Rc.X + Rc.W - D, Rc.Y + Rc.H),
				FVector2f(Rc.X + D, Rc.Y + Rc.H), FVector2f(Rc.X, Rc.Cy())}, C, T);
			TitleC = N.bLit ? FlowOrange : FlowInk;
		}
		else if (N.Kind == EFlowNode::Step)
		{
			// A numbered step: an orange disc with its number, the words beside it, from the left.
			const float D = FMath::Min(Rc.H * 0.8f, P.RowH * 0.6f);
			Box(Boxes, &Step, Rc.X, Rc.Y, Rc.W, Rc.H, FlowPaper);
			Box(Boxes, &Pill, Rc.X + Rc.H * 0.12f, Rc.Cy() - D * 0.5f, D, D, FlowOrange);
			const std::string Num = std::to_string(N.Number);
			const float NumPt = FitLine(Num, P.CapsPt, EFlowFace::Caps, D * 0.8f, 8.f, M);
			Centred({Num}, Rc.X + Rc.H * 0.12f + D * 0.5f, Rc.Cy() - M.LineHeight(NumPt, EFlowFace::Caps) * 0.5f, NumPt, EFlowFace::Caps, FlowPaper);
			float Y = Fit.Room.Cy() - Fit.Height() * 0.5f;
			for (const std::string& L : Fit.Title)
			{
				Text(L, Fit.Room.X, Y, Fit.TitleSize, Fit.TitleFace, FlowInk);
				Y += Fit.TitleLine;
			}
		}
		else
		{
			const FSlateBrush* B = &Plain;
			FLinearColor FillC = FlowPaper;
			switch (N.Kind)
			{
			case EFlowNode::Start:
			case EFlowNode::Manual:
				B = &Cloth;
				FillC = FlowCloth;
				TitleC = FlowFoil;
				SubC = FlowPaper;
				break;
			case EFlowNode::Struck:
				B = &Note;
				FillC = FlowNoteFill;
				TitleC = FlowRed;
				break;
			case EFlowNode::Found:
				B = &Lit;
				FillC = FlowLitFill;
				break;
			case EFlowNode::Stuck:
				B = N.bLit ? &Bad : &Plain;
				FillC = FlowBadFill;
				TitleC = FlowRed;
				break;
			case EFlowNode::Outcome:
				if (!N.Fault.empty()) B = &Good, FillC = FlowGoodFill, TitleC = FlowGreen;
				else if (N.Title.rfind("Nothing", 0) == 0) B = &Bad, FillC = FlowBadFill, TitleC = FlowRed;
				else B = &Amber;
				break;
			default:
				break;
			}
			Box(Boxes, B, Rc.X, Rc.Y, Rc.W, Rc.H, FillC);
		}
		if (N.Kind != EFlowNode::Step)
		{
			// The title over the words under it, the block centred in the box.
			const float Y = Fit.Room.Cy() - Fit.Height() * 0.5f;
			const float TY = Centred(Fit.Title, Fit.Room.Cx(), Y, Fit.TitleSize, Fit.TitleFace, TitleC);
			Centred(Fit.Text, Fit.Room.Cx(), TY, Fit.TextSize, Fit.TextFace, SubC);
			if (N.Kind == EFlowNode::Struck)
				for (int32 L = 0; L < int32(Fit.Text.size()); ++L)
				{
					// (Struck through, as crossed off the list.)
					const float LY = TY + Fit.TextLine * (float(L) + 0.55f), LW = M.Width(Fit.Text[size_t(L)], Fit.TextSize, Fit.TextFace);
					Line({FVector2f(Fit.Room.Cx() - LW * 0.5f, LY), FVector2f(Fit.Room.Cx() + LW * 0.5f, LY)}, FlowRed, 1.5f * U);
				}
		}
		// Where the team is now: an orange tag at its left.
		if (N.bLit)
		{
			const std::string S = "NOW";
			const float PW = M.Width(S, LabelPt, EFlowFace::Caps) + 16.f * U, PH = M.LineHeight(LabelPt, EFlowFace::Caps) * 1.25f;
			const float PX = FMath::Max(2.f, Rc.X - PW - 10.f * U);
			Box(Boxes, &Pill, PX, Rc.Cy() - PH * 0.5f, PW, PH, FlowOrange);
			Text(S, PX + 8.f * U, Rc.Cy() - M.LineHeight(LabelPt, EFlowFace::Caps) * 0.5f, LabelPt, EFlowFace::Caps, FlowPaper);
		}
	}

	// The key along the foot, as a manual's figure key, brought down to fit across.
	{
		const std::string Key = "A pointed box: a test, its answer on the arrow.   Orange: where you are now.   Grey: ruled out.   Green tab: the manual's page.";
		const float KPt = FitLine(Key, P.LegendSize, EFlowFace::Regular, P.Right - P.Left, 7.f, M);
		const float KY = H - P.Legend * 0.85f;
		Box(Back + 1, &Fill, P.Left, KY - 4.f, P.Right - P.Left, 1.5f, FlowRule);
		Text(Key, P.Left, KY, KPt, EFlowFace::Regular, FlowInk2);
	}
	return Words;
}
