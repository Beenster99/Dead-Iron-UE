// The CB's "Parts order" page (Shed Shop stage S5, Docs/Shop.md): the parts book's list read out over
// the radio. Pick an aisle (for parts, a vehicle), look something up, and press Order on its line: the
// purse pays as at the book, and the van brings it to the shed's delivery spot after its wait. New only:
// second-hand parts want looking at, which is done at the book. Put on the radio by UDIShopSubsystem
// through Radio/DIRadioPages; the order goes to the host through the player's UDIShopRadio.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Shop/Catalogue.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class UDIRadioHands;
class UDIShopRadio;
class SVerticalBox;
class STextBlock;

class SDIShopRadioPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIShopRadioPage) : _Hands(nullptr) {}
	SLATE_ARGUMENT(UDIRadioHands*, Hands)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	// How many lines the list shows at most (look something up to narrow it).
	static constexpr int32 MostRows = 40;

private:
	TWeakObjectPtr<UDIRadioHands> Hands;
	UDIShopRadio* Radio() const;
	DeadIronShop::Filter Filter;
	TSharedPtr<SVerticalBox> ChipBox, ListBox;
	TSharedPtr<STextBlock> Said;
	int32 SeenPurse = -1, SeenDay = -1;

	void RebuildChips();
	void RebuildList();
	TSharedRef<SWidget> Chip(const FString& Label, bool bOn, FOnClicked Do);
	FReply OnAisle(DeadIronShop::EAisle A);
	FReply OnKind(FString Kind);
	FReply OnOrder(FString Sku, bool bToOrder);
	void OnSearch(const FText& T);
};
