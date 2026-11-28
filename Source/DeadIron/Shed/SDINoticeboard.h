// The shed's noticeboard, read (Docs/Shed.md "The noticeboard"): a panel over the game listing what can
// be ordered (Sim/Shed/Orders.h), one button each, and Close. Mouse, keyboard (Up/Down, Enter) or a pad
// (D-pad, A; B or Esc closes). Opened by UDINoticeboardHands through ADIPlayerController::OpenPanel.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Shed/Orders.h"
#include "Widgets/SCompoundWidget.h"

class UDINoticeboardHands;
class SButton;

class SDINoticeboard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDINoticeboard) {}
	SLATE_ARGUMENT(TWeakObjectPtr<UDINoticeboardHands>, Hands)
	SLATE_ARGUMENT(std::vector<DeadIronShed::Offer>, Offers)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	// The first button (it takes the focus, so a pad or the keyboard works at once).
	TSharedPtr<SWidget> FirstButton() const { return First; }

private:
	TWeakObjectPtr<UDINoticeboardHands> Hands;
	TSharedPtr<SWidget> First;
	FReply Choose(FName Kind);
	FReply Close();
};
