// The noticeboard's Upgrades page (Docs/Upgrades.md): every shed upgrade by group, with its price and
// what it gives, and a Buy button for those the team can have now; the ones owned are ticked, the ones
// that need another first say which, and the ones coming later say when. The purse is the board's
// header (the contract core's). Built again whenever the owned list or the purse changes.
// Registered with the board's pages (Shed/DIBoardPages, order 30) by UDIUpgradeSubsystem.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UDINoticeboardHands;
class SVerticalBox;
class STextBlock;

class SDIUpgradesPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIUpgradesPage) : _Hands(nullptr), _Context(nullptr) {}
	SLATE_ARGUMENT(UDINoticeboardHands*, Hands)
	// (Without hands: any object in the world, for the hands-off check.)
	SLATE_ARGUMENT(UObject*, Context)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	// For the hands-off check: how many rows, and how many with a Buy button that works now.
	int32 Rows() const { return RowCount; }
	int32 Buyable() const { return BuyCount; }
	void Rebuild();

private:
	TWeakObjectPtr<UDINoticeboardHands> Hands;
	TWeakObjectPtr<UObject> Context;
	class UDIUpgradeSubsystem* Sub() const;
	TSharedPtr<SVerticalBox> List;
	TSharedPtr<STextBlock> Said;
	int32 SeenVersion = -1, SeenPurse = -1, RowCount = 0, BuyCount = 0;
	FReply Buy(FString Id);
};
