// The noticeboard's pages (Docs/Shed.md "The noticeboard", Docs/Contracts.md): the board is one panel
// with a tab for each page. "Vehicles" is the board's own; other areas add theirs here, so nobody edits
// anybody else's panel: Contracts (the contract core), Upgrades (the shed's upgrades), Parts (the shop).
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
// In tab order.
const TArray<FDIBoardPage>& All();
// The board's colours and lettering, so every page looks pinned to the same cork.
FSlateFontInfo Font(int32 Size, bool bBold = false);
extern const FLinearColor Ink, Cork, Paper, Faint, Good, Bad;
} // namespace DIBoardPages
