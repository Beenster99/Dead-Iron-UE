// The noticeboard's Contracts page (Docs/Contracts.md): the cards on offer, each with who is asking,
// where, what it pays and its two clocks (how long the card stays up, how long there is to finish once
// taken), and a button to take it; then what the team has on. Made by UDIContractSubsystem's page in
// Shed/DIBoardPages; taking goes to the host through the board's hands (UDINoticeboardHands::TakeContract).
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UDINoticeboardHands;
class SVerticalBox;

class SDIContractsPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIContractsPage) {}
	SLATE_ARGUMENT(TWeakObjectPtr<UDINoticeboardHands>, Hands)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TWeakObjectPtr<UDINoticeboardHands> Hands;
	TSharedPtr<SVerticalBox> List;
	int32 BuiltFrom = -1;
	double BuiltAt = -1e9;
	void Rebuild();
	FReply Take(int32 Id);
};
