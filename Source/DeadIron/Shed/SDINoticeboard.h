// The shed's noticeboard, read (Docs/Shed.md "The noticeboard"): a panel over the game with a tab for
// each page (Shed/DIBoardPages.h). Its own page, Vehicles, lists what can be ordered (Sim/Shed/Orders.h)
// with what each costs from the team's purse (Contracts/DIContractSubsystem: the first truck of a game
// is free); Contracts, Upgrades and Parts are other areas' pages. The purse shows at the top of every page.
// Mouse, keyboard (Up/Down, Left/Right along the tabs, Enter) or a pad (D-pad, A; B or Esc closes).
// Opened by UDINoticeboardHands through ADIPlayerController::OpenPanel.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Shed/Orders.h"
#include "Widgets/SCompoundWidget.h"

class UDINoticeboardHands;
class SBox;

class SDINoticeboard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDINoticeboard) {}
	SLATE_ARGUMENT(TWeakObjectPtr<UDINoticeboardHands>, Hands)
	SLATE_ARGUMENT(std::vector<DeadIronShed::Offer>, Offers)
	// The page to open at (none: the first).
	SLATE_ARGUMENT(FName, Page)
	// Whether this is the order book (every page but the contracts), not the board (the contracts).
	SLATE_ARGUMENT(bool, Book)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	// The first button (it takes the focus, so a pad or the keyboard works at once).
	TSharedPtr<SWidget> FirstButton() const { return First; }

	// The board's own page's id.
	static const FName VehiclesPage;

private:
	TWeakObjectPtr<UDINoticeboardHands> Hands;
	std::vector<DeadIronShed::Offer> Offers;
	TSharedPtr<SWidget> First;
	TSharedPtr<SBox> Body;
	FName Shown;
	TSharedRef<SWidget> Vehicles();
	FReply Show(FName Page);
	FReply Choose(FName Kind);
	FReply ChooseUsed(FName Kind);
	FReply Close();
	FText PurseText() const;
};
