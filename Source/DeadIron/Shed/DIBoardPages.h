// The noticeboard's pages (Docs/Shed.md "The noticeboard", Docs/Contracts.md). The board is for
// contracts: it shows the pinned jobs and nothing else (the person, 30 Nov: "only contracts are
// available on the noticeboard"). Every other page registered here (Reports, Upgrades, and the board's
// old Vehicles page until the shop catalogue orders vehicles) is kept in the order book, the ledger on
// the shelf under the board (a prop tagged DIOrderBook): the same panel, opened there. Registering is
// as it was, so nobody's page changed; a page that finds a home of its own stops calling Register (or,
// for Vehicles, calls Unpin("vehicles")). In a level dressed before the order book came in, the board
// still carries every page as a tab behind the contracts, so nothing is ever out of reach.
//
//   DIBoardPages::Register({TEXT("upgrades"), FText::FromString(TEXT("Upgrades")), 30,
//       [](UDINoticeboardHands* Hands) { return SNew(SMyPage).Hands(Hands); }});
//
// Register from your world subsystem's OnWorldBeginPlay on every machine (the same id again replaces it).
// Make is called each time the tab is opened, on the machine of the player at the board; send what is
// picked to the host through a server call of your own, as the board's own pages do.
#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"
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
// How many pages the order book holds now (the vehicles page, unless unpinned, and every registered
// page but the contracts).
int32 BookPages();
// The id of the contract core's page, the one the board shows.
extern const FName ContractsPage;
// A sheet of paper for a page to write on, and the red of a pin or a stamp.
extern const FLinearColor Slip, Stamp;
// The board's colours and lettering, so every page looks pinned to the same cork.
FSlateFontInfo Font(int32 Size, bool bBold = false);
extern const FLinearColor Ink, Cork, Paper, Faint, Good, Bad;
// The pages' buttons, so they read as buttons and not as greyed out (0.17.0: a plain SButton tinted the
// paper's colour came out a dull grey, and the parts book's Next page looked dead): solid ink with paper
// lettering (bSolid), or paper outlined in ink with ink lettering. A shade lighter under the pointer,
// darker pressed; grey only when it really can't be pressed.
const FButtonStyle& ButtonStyle(bool bSolid);
} // namespace DIBoardPages
