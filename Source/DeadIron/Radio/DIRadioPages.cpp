#include "Radio/DIRadioPages.h"

namespace DIRadioPages
{
namespace
{
TArray<FDIRadioPage>& Pages()
{
	static TArray<FDIRadioPage> P;
	return P;
}
} // namespace

void Register(const FDIRadioPage& Page)
{
	TArray<FDIRadioPage>& P = Pages();
	P.RemoveAll([&Page](const FDIRadioPage& O) { return O.Id == Page.Id; });
	P.Add(Page);
	P.StableSort([](const FDIRadioPage& A, const FDIRadioPage& B) { return A.Order < B.Order; });
}

const TArray<FDIRadioPage>& All() { return Pages(); }

const FDIRadioPage* Find(FName Id)
{
	for (const FDIRadioPage& P : Pages())
		if (P.Id == Id) return &P;
	return nullptr;
}
} // namespace DIRadioPages
