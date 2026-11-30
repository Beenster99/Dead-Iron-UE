// The noticeboard's pages (Docs/Shed.md "The noticeboard", Docs/Contracts.md). The board is for
// contracts: it opens on the pinned jobs, and that is all it is meant to show (the person, 30 Nov:
// "only contracts are available on the noticeboard"). The other pages that grew on it (Vehicles, the
// board's own; Reports; Upgrades; the shop's) are each moving to the shop catalogue or a book beside it.
// Until a page has its new home it stays as a tab behind the contracts, so nothing is ever out of
// reach; when it has moved, its owner stops calling Register (or, for Vehicles, calls
// Unpin("vehicles")), and when the last has gone the board has no tabs at all.
//
//   DIBoardPages::Register({TEXT("upgrades"), FText::FromString(TEXT("Upgrades")), 30,
//       [](UDINoticeboardHands* Hands) { return SNew(SMyPage).Hands(Hands); }});
//
// Register from your world subsystem's OnWorldBeginPlay on every machine (the same id again replaces it).
// Make is called each time the tab is opened, on the machine of the player at the board; send what is
// picked to the host through a server call of your own, as the board's own pages do.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

class UDINoticeboardHands;

struct FDIBoardPage
{
	FName Id;
	FText Title;
	// Left to right by this: vehicles 10, contracts 20, upgrades 30, parts 40.
	int32 Order = 100;
	TFunction<TSharedRef<SWidget>(UDINoticeboardHands*)> Make;
};

namespace DIBoardPages
{
void Register(const FDIBoardPage& Page);
// Takes a page off the board for good (it has a home elsewhere now): "vehicles" for the board's own
// vehicles page, or a registered page's id. Call it on every machine, as Register.
void Unpin(FName Id);
bool IsUnpinned(FName Id);
// In tab order, without the unpinned.
const TArray<FDIBoardPage>& All();
// The id of the contract core's page, the one the board opens on.
extern const FName ContractsPage;
// A sheet of paper for a page to write on, and the red of a pin or a stamp.
extern const FLinearColor Slip, Stamp;
// The board's colours and lettering, so every page looks pinned to the same cork.
FSlateFontInfo Font(int32 Size, bool bBold = false);
extern const FLinearColor Ink, Cork, Paper, Faint, Good, Bad;
} // namespace DIBoardPages
