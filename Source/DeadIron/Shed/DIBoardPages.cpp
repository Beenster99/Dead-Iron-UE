#include "Shed/DIBoardPages.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"

namespace DIBoardPages
{
const FLinearColor Ink(0.11f, 0.09f, 0.07f);
const FLinearColor Cork(0.55f, 0.40f, 0.25f, 0.97f);
const FLinearColor Paper(0.93f, 0.91f, 0.85f);
const FLinearColor Faint(0.30f, 0.27f, 0.23f);
const FLinearColor Good(0.10f, 0.33f, 0.12f);
const FLinearColor Bad(0.55f, 0.12f, 0.08f);
const FLinearColor Slip(0.95f, 0.86f, 0.45f);
const FLinearColor Stamp(0.72f, 0.08f, 0.06f);
const FName ContractsPage(TEXT("contracts"));

FSlateFontInfo Font(int32 Size, bool bBold) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }

const FButtonStyle& ButtonStyle(bool bSolid)
{
	auto Make = [](const FLinearColor& Fill, const FLinearColor& Over, const FLinearColor& Down, float EdgeW)
	{
		FButtonStyle B = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder");
		B.SetNormal(FSlateRoundedBoxBrush(Fill, 3.f, Ink, EdgeW))
			.SetHovered(FSlateRoundedBoxBrush(Over, 3.f, Ink, EdgeW))
			.SetPressed(FSlateRoundedBoxBrush(Down, 3.f, Ink, EdgeW))
			.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.72f, 0.71f, 0.68f), 3.f, FLinearColor(0.58f, 0.57f, 0.54f), 1.f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, -1.f));
		return B;
	};
	static const FButtonStyle Solid = Make(Ink, FLinearColor(0.24f, 0.21f, 0.17f), FLinearColor(0.03f, 0.03f, 0.02f), 0.f);
	static const FButtonStyle Outlined = Make(FLinearColor(0.98f, 0.97f, 0.93f), FLinearColor(1.0f, 0.92f, 0.78f), FLinearColor(0.88f, 0.82f, 0.70f), 1.5f);
	return bSolid ? Solid : Outlined;
}

namespace
{
TArray<FDIBoardPage>& Pages()
{
	static TArray<FDIBoardPage> P;
	return P;
}
TSet<FName>& Gone()
{
	static TSet<FName> G;
	return G;
}
} // namespace

void Register(const FDIBoardPage& Page)
{
	if (Gone().Contains(Page.Id)) return;
	TArray<FDIBoardPage>& P = Pages();
	P.RemoveAll([&Page](const FDIBoardPage& O) { return O.Id == Page.Id; });
	P.Add(Page);
	P.StableSort([](const FDIBoardPage& A, const FDIBoardPage& B) { return A.Order < B.Order; });
}

void Unpin(FName Id)
{
	Gone().Add(Id);
	Pages().RemoveAll([Id](const FDIBoardPage& O) { return O.Id == Id; });
}

bool IsUnpinned(FName Id) { return Gone().Contains(Id); }

const TArray<FDIBoardPage>& All() { return Pages(); }

int32 BookPages()
{
	int32 N = Gone().Contains(FName(TEXT("vehicles"))) ? 0 : 1;
	for (const FDIBoardPage& P : Pages())
		if (P.Id != ContractsPage) ++N;
	return N;
}
} // namespace DIBoardPages
