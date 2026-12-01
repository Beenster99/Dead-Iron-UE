#include "Diagnosis/SDIFlowChart.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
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

// The panel's rows (the board's fit its face).
const float FlowPanelRow = 84.f, FlowPanelTop = 10.f, FlowLegend = 26.f;

FString FlowUtf(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

// Headings in condensed capitals, body in the plain face (the manuals' Barlow Condensed and Plex Sans).
FSlateFontInfo FlowFont(float Size, bool bBold, bool bCondensed = false)
{
	return FCoreStyle::GetDefaultFontStyle(bCondensed ? "BoldCondensed" : bBold ? "Bold" : "Regular", FMath::Max(6, FMath::RoundToInt(Size)));
}

float FlowWidthOf(const FString& S, const FSlateFontInfo& F)
{
	if (!FSlateApplication::IsInitialized()) return S.Len() * F.Size * 0.62f;
	const FVector2D Sz = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, F);
	return float(Sz.X);
}

// Words broken into lines no wider than Most, at most Lines of them (the last cut with "...").
TArray<FString> FlowWrap(const FString& S, const FSlateFontInfo& F, float Most, int32 Lines)
{
	TArray<FString> Out, Words;
	S.ParseIntoArray(Words, TEXT(" "));
	FString Line;
	for (const FString& W : Words)
	{
		const FString Try = Line.IsEmpty() ? W : Line + TEXT(" ") + W;
		if (!Line.IsEmpty() && FlowWidthOf(Try, F) > Most)
		{
			Out.Add(Line);
			Line = W;
		}
		else Line = Try;
	}
	if (!Line.IsEmpty()) Out.Add(Line);
	if (Out.Num() > Lines)
	{
		Out.SetNum(Lines);
		FString& Last = Out.Last();
		while (Last.Len() > 1 && FlowWidthOf(Last + TEXT("..."), F) > Most) Last.LeftChopInline(1);
		Last += TEXT("...");
	}
	return Out;
}

// A box's place on the chart.
struct FFlowBox
{
	float X = 0.f, Y = 0.f, BW = 0.f, BH = 0.f;
	float Cx() const { return X + BW * 0.5f; }
	float Cy() const { return Y + BH * 0.5f; }
};

bool FlowDiamond(EFlowNode K) { return K == EFlowNode::Asked || K == EFlowNode::Ask; }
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
	Invalidate(EInvalidateWidgetReason::Layout);
}

FVector2D SDIFlowChart::ComputeDesiredSize(float) const
{
	if (Height > 0.f) return FVector2D(Width, Height);
	const int32 Rows = !Shown.Flow.Nodes.empty() ? Shown.Flow.Rows : 1;
	return FVector2D(Width, FlowPanelTop + Rows * FlowPanelRow + FlowLegend + 8.f);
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
	auto Box = [&](int32 Layer, const FSlateBrush* B, float X, float Y, float BW, float BH, const FLinearColor& C) {
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(BW, BH), FSlateLayoutTransform(FVector2f(X, Y))), B, ESlateDrawEffect::None, C);
	};
	auto Line = [&](const TArray<FVector2f>& Pts, const FLinearColor& C, float Thick) {
		if (Pts.Num() >= 2) FSlateDrawElement::MakeLines(Out, Lines, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, Thick);
	};
	auto Text = [&](const FString& S, float X, float Y, const FSlateFontInfo& F, const FLinearColor& C) {
		FSlateDrawElement::MakeText(Out, Words, G.ToPaintGeometry(FVector2f(FMath::Max(10.f, FlowWidthOf(S, F) + 4.f), F.Size * 1.6f), FSlateLayoutTransform(FVector2f(X, Y))), S, F,
			ESlateDrawEffect::None, C);
	};
	// Lines of words centred on (Cx, Cy).
	auto Centred = [&](const TArray<FString>& Ls, float Cx, float Cy, const FSlateFontInfo& F, const FLinearColor& C) {
		const float LH = F.Size * 1.45f;
		float Y = Cy - LH * Ls.Num() * 0.5f;
		for (const FString& S : Ls)
		{
			Text(S, Cx - FlowWidthOf(S, F) * 0.5f, Y, F, C);
			Y += LH;
		}
	};

	// The sheet.
	Box(Back, &Fill, 0.f, 0.f, W, H, FlowPaper);
	float Top = FlowPanelTop;
	if (bHeader)
	{
		// The header bar, as a manual's chapter head: cloth green, the words in foil, an orange rule under it.
		const float HB = H * 0.08f, HF = HB * 0.36f;
		Box(Back + 1, &Fill, 0.f, 0.f, W, HB, FlowCloth);
		Box(Back + 1, &Fill, 0.f, HB, W, FMath::Max(3.f, H * 0.006f), FlowOrange);
		const FSlateFontInfo HeadF = FlowFont(HF, true, true);
		Text(Shown.Head, W * 0.025f, HB * 0.5f - HF * 0.75f, HeadF, FlowFoil);
		if (!Shown.Bay.IsEmpty())
		{
			// The bay picker: a foil-edged tab at the right.
			const FSlateFontInfo BayF = FlowFont(HF * 0.8f, true, true);
			const FString S = Shown.Bay + TEXT("  v");
			const float BW = FlowWidthOf(S, BayF) + HB * 0.6f, BH = HB * 0.62f;
			Box(Boxes, &Cloth, W - W * 0.025f - BW, (HB - BH) * 0.5f, BW, BH, FlowCloth);
			Text(S, W - W * 0.025f - BW + HB * 0.3f, HB * 0.5f - HF * 0.6f, BayF, FlowFoil);
		}
		const float TF = H * 0.03f;
		Text(Shown.Title, W * 0.025f, HB + H * 0.018f, FlowFont(TF, true, true), FlowInk);
		Top = HB + H * 0.018f + TF * 1.7f;
	}
	const float Legend = bHeader ? H * 0.04f : FlowLegend;
	const float Left = W * 0.025f, Right = W * 0.975f, Bottom = H - Legend - (bHeader ? H * 0.012f : 4.f);

	if (!Shown.Message.IsEmpty() || Shown.Flow.Nodes.empty())
	{
		const FSlateFontInfo F = FlowFont(bHeader ? H * 0.032f : 15.f, true);
		Centred(FlowWrap(Shown.Message, F, (Right - Left) * 0.7f, 4), W * 0.5f, (Top + Bottom) * 0.5f, F, FlowInk2);
		return Words;
	}

	// The grid: rows down, columns across, as Sim/Diagnosis/Flow laid it out.
	const Flow& Fl = Shown.Flow;
	const int32 Rows = FMath::Max(1, Fl.Rows), Cols = FMath::Max(1, Fl.Cols);
	const float AreaW = (Right - Left) * 0.9f, AreaH = Bottom - Top;
	const float RowH = bHeader ? FMath::Min(AreaH / Rows, H * 0.15f) : FlowPanelRow;
	const float ColW = FMath::Min(AreaW / Cols, AreaW * 0.36f);
	const float X0 = Left + (Right - Left) * 0.1f, Y0 = Top;
	const float U = FMath::Clamp(RowH / 90.f, 0.5f, 1.8f);
	const FSlateFontInfo TitleF = FlowFont(13.f * U, true), CapsF = FlowFont(14.f * U, true, true), TextF = FlowFont(10.f * U, false), LabelF = FlowFont(9.5f * U, true, true);
	const float GapX = ColW * 0.06f, GapY = RowH * 0.27f;
	const float StepW = FMath::Max(ColW * Cols, FMath::Min(AreaW, ColW * 2.6f)) - 2.f * GapX;

	TArray<FFlowBox> R;
	for (const FlowNode& N : Fl.Nodes)
	{
		FFlowBox Rc{X0 + N.Col * ColW + GapX, Y0 + N.Row * RowH + GapY * 0.5f, ColW - 2.f * GapX, RowH - GapY};
		if (N.Kind == EFlowNode::Step) Rc.BW = StepW;
		if (N.Kind == EFlowNode::Struck || N.Kind == EFlowNode::Manual) Rc.BH = RowH - GapY * 1.6f, Rc.Y += GapY * 0.3f;
		R.Add(Rc);
	}

	// The arrows first (under the boxes), each answer's words on its arrow in a paper patch.
	for (const FlowEdge& E : Fl.Edges)
	{
		if (!R.IsValidIndex(E.From) || !R.IsValidIndex(E.To)) continue;
		const FFlowBox& A = R[E.From];
		const FFlowBox& B = R[E.To];
		const FlowNode& NA = Fl.Nodes[size_t(E.From)];
		const FlowNode& NB = Fl.Nodes[size_t(E.To)];
		const FLinearColor C = E.bTaken ? FlowInk : NB.Kind == EFlowNode::Struck ? FlowRule : FlowInk2;
		const float Thick = (E.bTaken ? 3.f : 2.f) * U;
		FVector2f End, Dir;
		float LabelY = 0.f, LabelX = 0.f;
		if (NB.Row == NA.Row)
		{
			// Beside it: a short arrow across.
			const FVector2f From(A.X + A.BW, A.Cy()), To(B.X, B.Cy());
			Line({From, To}, C, Thick);
			End = To;
			Dir = FVector2f(1.f, 0.f);
			LabelX = (From.X + To.X) * 0.5f;
			LabelY = From.Y;
		}
		else
		{
			// Down: straight, or down, across and down again to a box in another column.
			const float FromX = NA.Kind == EFlowNode::Step ? A.X + RowH * 0.3f : A.Cx();
			const float ToX = NB.Kind == EFlowNode::Step ? B.X + RowH * 0.3f : B.Cx();
			const FVector2f From(FromX, A.Y + A.BH), To(ToX, B.Y);
			if (FMath::IsNearlyEqual(From.X, To.X, 1.f)) Line({From, To}, C, Thick);
			else
			{
				const float MidY = From.Y + (To.Y - From.Y) * 0.22f;
				Line({From, FVector2f(From.X, MidY), FVector2f(To.X, MidY), To}, C, Thick);
			}
			End = To;
			Dir = FVector2f(0.f, 1.f);
			LabelX = To.X;
			LabelY = FMath::IsNearlyEqual(From.X, To.X, 1.f) ? (From.Y + To.Y) * 0.5f : From.Y + (To.Y - From.Y) * 0.7f;
		}
		const float AH = 9.f * U;
		const FVector2f Side(-Dir.Y, Dir.X);
		Line({End - Dir * AH + Side * AH * 0.6f, End, End - Dir * AH - Side * AH * 0.6f}, C, Thick);
		if (!E.Label.empty())
		{
			const FString S = FlowUtf(E.Label).ToUpper();
			// (Beside a down arrow, to its right; over an arrow across.)
			const float LW = FlowWidthOf(S, LabelF) + 10.f * U, LH = LabelF.Size * 1.6f;
			const float LX = Dir.Y > 0.f ? LabelX + 6.f * U : LabelX - LW * 0.5f;
			Box(Boxes, &Fill, LX, LabelY - LH * 0.5f, LW, LH, FlowPaper);
			Text(S, LX + 5.f * U, LabelY - LH * 0.5f + LabelF.Size * 0.05f, LabelF, E.bTaken ? FlowInk : FlowInk2);
		}
	}

	// The boxes.
	for (int32 I = 0; I < int32(Fl.Nodes.size()); ++I)
	{
		const FlowNode& N = Fl.Nodes[size_t(I)];
		const FFlowBox& Rc = R[I];
		FString Title = FlowUtf(N.Title);
		if (FlowCaps(N.Kind)) Title = Title.ToUpper();
		const FString Sub = FlowUtf(N.Text);
		if (FlowDiamond(N.Kind))
		{
			// A question: a diamond, the lit one in thick orange.
			const FLinearColor C = N.bLit ? FlowOrange : FlowInk;
			const float T = (N.bLit ? 4.f : 2.f) * U;
			auto Diamond = [&](float Grow, float Thick) {
				Line({FVector2f(Rc.Cx(), Rc.Y - Grow), FVector2f(Rc.X + Rc.BW + Grow, Rc.Cy()), FVector2f(Rc.Cx(), Rc.Y + Rc.BH + Grow), FVector2f(Rc.X - Grow, Rc.Cy()), FVector2f(Rc.Cx(), Rc.Y - Grow)}, C, Thick);
			};
			// (Paper under it, so the arrows behind don't show through its middle.)
			Box(Lines, &Fill, Rc.X + Rc.BW * 0.25f, Rc.Y + Rc.BH * 0.25f, Rc.BW * 0.5f, Rc.BH * 0.5f, FlowPaper);
			Diamond(0.f, T);
			TArray<FString> Ls = FlowWrap(Title, TitleF, Rc.BW * 0.62f, 2);
			Centred(Ls, Rc.Cx(), Rc.Cy() - (Sub.IsEmpty() ? 0.f : TextF.Size * 0.6f), TitleF, N.bLit ? FlowOrange : FlowInk);
			if (!Sub.IsEmpty()) Centred(FlowWrap(Sub, TextF, Rc.BW * 0.5f, 1), Rc.Cx(), Rc.Cy() + TitleF.Size * 0.75f * Ls.Num(), TextF, FlowInk2);
		}
		else if (N.Kind == EFlowNode::Step)
		{
			// A numbered step: an orange disc with its number, the words beside it.
			const float D = FMath::Min(Rc.BH * 0.8f, RowH * 0.6f);
			Box(Boxes, &Step, Rc.X, Rc.Y, Rc.BW, Rc.BH, FlowPaper);
			Box(Boxes, &Pill, Rc.X + Rc.BH * 0.12f, Rc.Cy() - D * 0.5f, D, D, FlowOrange);
			Centred({FString::FromInt(N.Number)}, Rc.X + Rc.BH * 0.12f + D * 0.5f, Rc.Cy(), CapsF, FlowPaper);
			const float TX = Rc.X + Rc.BH * 0.12f + D + 12.f * U;
			const TArray<FString> Ls = FlowWrap(Title, TitleF, Rc.X + Rc.BW - TX - 8.f * U, 2);
			const float LH = TitleF.Size * 1.45f;
			for (int32 L = 0; L < Ls.Num(); ++L) Text(Ls[L], TX, Rc.Cy() - LH * Ls.Num() * 0.5f + LH * L, TitleF, FlowInk);
		}
		else
		{
			const FSlateBrush* B = &Plain;
			FLinearColor FillC = FlowPaper, TitleC = FlowInk, SubC = FlowInk2;
			FSlateFontInfo TF = TitleF;
			switch (N.Kind)
			{
			case EFlowNode::Start:
			case EFlowNode::Manual:
				B = &Cloth;
				FillC = FlowCloth;
				TitleC = FlowFoil;
				SubC = FlowPaper;
				TF = CapsF;
				break;
			case EFlowNode::Struck:
				B = &Note;
				FillC = FlowNoteFill;
				TitleC = FlowRed;
				TF = LabelF;
				break;
			case EFlowNode::Found:
				B = &Lit;
				FillC = FlowLitFill;
				TF = CapsF;
				break;
			case EFlowNode::Stuck:
				B = N.bLit ? &Bad : &Plain;
				FillC = FlowBadFill;
				TitleC = FlowRed;
				TF = CapsF;
				break;
			case EFlowNode::Outcome:
				if (!N.Fault.empty()) B = &Good, FillC = FlowGoodFill, TitleC = FlowGreen;
				else if (N.Title.rfind("Nothing", 0) == 0) B = &Bad, FillC = FlowBadFill, TitleC = FlowRed;
				else B = &Amber;
				break;
			default:
				break;
			}
			if (N.Kind == EFlowNode::Manual) Title = TEXT("SEE THE MANUAL");
			Box(Boxes, B, Rc.X, Rc.Y, Rc.BW, Rc.BH, FillC);
			const TArray<FString> Ls = FlowWrap(Title, TF, Rc.BW - 16.f * U, Sub.IsEmpty() || Rc.BH > TF.Size * 4.6f ? 2 : 1);
			const FString SubShown = N.Kind == EFlowNode::Manual ? Sub.ToUpper() : Sub;
			const FSlateFontInfo SF = N.Kind == EFlowNode::Manual ? CapsF : TextF;
			const TArray<FString> Ss = SubShown.IsEmpty() ? TArray<FString>() : FlowWrap(SubShown, SF, Rc.BW - 16.f * U, N.Kind == EFlowNode::Struck ? 2 : 1);
			const float TH = TF.Size * 1.45f * Ls.Num(), SH = SF.Size * 1.45f * Ss.Num();
			const float Y = Rc.Cy() - (TH + SH) * 0.5f;
			Centred(Ls, Rc.Cx(), Y + TH * 0.5f, TF, TitleC);
			if (Ss.Num() > 0) Centred(Ss, Rc.Cx(), Y + TH + SH * 0.5f, SF, SubC);
			if (N.Kind == EFlowNode::Struck)
				for (int32 L = 0; L < Ss.Num(); ++L)
				{
					// (Struck through, as crossed off the list.)
					const float LY = Y + TH + SF.Size * 1.45f * (L + 0.55f), LW = FlowWidthOf(Ss[L], SF);
					Line({FVector2f(Rc.Cx() - LW * 0.5f, LY), FVector2f(Rc.Cx() + LW * 0.5f, LY)}, FlowRed, 1.5f * U);
				}
		}
		// Where the team is now: an orange tag at its left.
		if (N.bLit)
		{
			const FString S = TEXT("NOW");
			const float PW = FlowWidthOf(S, LabelF) + 16.f * U, PH = LabelF.Size * 1.8f;
			const float PX = FMath::Max(2.f, Rc.X - PW - 10.f * U);
			Box(Boxes, &Pill, PX, Rc.Cy() - PH * 0.5f, PW, PH, FlowOrange);
			Text(S, PX + 8.f * U, Rc.Cy() - PH * 0.5f + LabelF.Size * 0.2f, LabelF, FlowPaper);
		}
	}

	// The key along the foot, as a manual's figure key.
	{
		const FSlateFontInfo KF = FlowFont(bHeader ? H * 0.017f : 10.f, false);
		const float KY = H - Legend * 0.85f;
		Box(Back + 1, &Fill, Left, KY - 4.f, Right - Left, 1.5f, FlowRule);
		Text(TEXT("Diamond: a test, its answer on the arrow.   Orange: where you are now.   Grey: ruled out.   Green tab: the manual's page."), Left, KY, KF, FlowInk2);
	}
	return Words;
}
