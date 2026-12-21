// The CB's "Race" page (motorbikes plan M7, Docs/Race.md): set the start, the finish and points between with a
// click on the paper map, see the straight distance and climb, agree with a click (every player in the game must),
// call it off, and once it is over the results, the awards and the replay's slider (every rider's route growing on
// the map). Put on the radio by UDIRaceSubsystem through Radio/DIRadioPages; picks go to the host through the
// player's UDIRaceHands.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class UDIRadioHands;
class UDIRaceHands;
class ADIRaceState;
class SVerticalBox;
class SButton;

class SDIRacePage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIRacePage) : _Hands(nullptr) {}
	SLATE_ARGUMENT(UDIRadioHands*, Hands)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TWeakObjectPtr<UDIRadioHands> Hands;
	TSharedPtr<SVerticalBox> Lines;
	FString Seen;
	int32 SeenPlacing = -2;
	TSharedPtr<SButton> PickButtons[3];

	UDIRaceHands* Race() const;
	ADIRaceState* State() const;
	bool AmAgreed() const;
	FString Summary() const;
	void Rebuild();
	TSharedRef<SWidget> Button(const FString& Text, FOnClicked Do, TAttribute<bool> bCan, bool bOn = false);
	FReply OnPlace(int32 What);
	FReply OnClear();
	FReply OnAgree();
	FReply OnAbandon();
};
