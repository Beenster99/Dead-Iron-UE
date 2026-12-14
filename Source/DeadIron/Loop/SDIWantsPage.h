// The CB's "Parts wanted" page (game loop L3, Docs/RestoreOrBreak.md): other yards' wants, with Sell on each one
// your stores can fill (the buyer's lorry collects from the yard); the parts the team is listening out for, with
// Buy once someone has found one; and Ask around, a kind at a time, for any of its big parts. Put on the radio by
// UDIStoresSubsystem through Radio/DIRadioPages; what is picked goes to the host through the player's UDIWantsRadio.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class UDIRadioHands;
class UDIWantsRadio;
class SVerticalBox;
class STextBlock;

class SDIWantsPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIWantsPage) : _Hands(nullptr) {}
	SLATE_ARGUMENT(UDIRadioHands*, Hands)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TWeakObjectPtr<UDIRadioHands> Hands;
	UDIWantsRadio* Radio() const;
	TSharedPtr<SVerticalBox> ListBox;
	TSharedPtr<STextBlock> Said;
	FString Kind;
	int32 SeenSerial = -1, SeenStores = -1, SeenDay = -1;

	void Rebuild();
	TSharedRef<SWidget> Row(const FString& Text, const FString& Button, bool bCan, FOnClicked Do);
	TSharedRef<SWidget> Heading(const FString& Text);
	FReply OnSell(int32 Id);
	FReply OnBuy(int32 Id);
	FReply OnAsk(FString InKind, FString Place);
	FReply OnKind(FString InKind);
};
