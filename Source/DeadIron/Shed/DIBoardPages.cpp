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
const FLinearColor Slip(0.95f, 0.86f, 0.45f);
const FLinearColor Stamp(0.72f, 0.08f, 0.06f);
const FName ContractsPage(TEXT("contracts"));

FSlateFontInfo Font(int32 Size, bool bBold) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }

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
