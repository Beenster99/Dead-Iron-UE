#include "Shed/DIBoardPages.h"

#include "Styling/CoreStyle.h"

namespace DIBoardPages
{
const FLinearColor Ink(0.11f, 0.09f, 0.07f);
const FLinearColor Cork(0.55f, 0.40f, 0.25f, 0.97f);
const FLinearColor Paper(0.93f, 0.91f, 0.85f);
const FLinearColor Faint(0.30f, 0.27f, 0.23f);
const FLinearColor Good(0.10f, 0.33f, 0.12f);
const FLinearColor Bad(0.55f, 0.12f, 0.08f);

FSlateFontInfo Font(int32 Size, bool bBold) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }

namespace
{
TArray<FDIBoardPage>& Pages()
{
	static TArray<FDIBoardPage> P;
	return P;
}
} // namespace

void Register(const FDIBoardPage& Page)
{
	TArray<FDIBoardPage>& P = Pages();
	P.RemoveAll([&Page](const FDIBoardPage& O) { return O.Id == Page.Id; });
	P.Add(Page);
	P.StableSort([](const FDIBoardPage& A, const FDIBoardPage& B) { return A.Order < B.Order; });
}

const TArray<FDIBoardPage>& All() { return Pages(); }
} // namespace DIBoardPages
