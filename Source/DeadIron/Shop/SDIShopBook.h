// The parts book's page (Docs/Shop.md "The book"), after Torque Shed UE's parts computer but a paper
// parts book: three sections (Parts, Kit and tools, Consumables), a list with its vehicle, group, side,
// search and order, and the thing picked with its picture (Shop/DIShopPreview: drag to turn, wheel to
// zoom, right-click to stop the turntable; a part by itself or on her), everything the catalogue knows
// of it in plain words, and its price. "Add to the order" fills the order slip at the bottom; "Telephone
// the order" sends it to the host through the reader's hands (UDIShopHands), which charges the purse and
// lays the goods on the delivery spot. Everything is a button: mouse, keyboard or pad.
#pragma once

#include "CoreMinimal.h"
#include "Shop/DIShopSubsystem.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class ADIShopPreview;
class SBox;
class SEditableTextBox;
class STextBlock;
class SVerticalBox;
class SWrapBox;
class UDIShopHands;

// The picture: the preview's render target, worked with the mouse.
class SDIShopPicture : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDIShopPicture) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) {}
	TWeakObjectPtr<ADIShopPreview> Preview;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(544.0, 306.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	mutable FSlateBrush Brush;
	bool bDrag = false;
};

class SDIShopBook : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIShopBook) : _Hands(nullptr), _Context(nullptr) {}
	SLATE_ARGUMENT(UDIShopHands*, Hands)
	// (Without hands: any object in the world, for the hands-off check.)
	SLATE_ARGUMENT(UObject*, Context)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	TSharedPtr<SWidget> FirstButton() const { return First; }

	// What the buttons do (the hands-off check works the page through these).
	void SetAisle(DeadIronShop::EAisle A);
	void SetKind(const FString& Kind);          // "": every vehicle
	void SetGroup(const FString& Group);        // "": every group
	void SetSide(int32 Side);                   // -1 either, 0 her left, 1 her right
	void SetSearch(const FString& Words);
	void SetSort(DeadIronShop::ESort Sort);
	bool Pick(const FString& Sku);
	void SetPlace(const FString& Place);
	void SetOnHer(bool bOn);
	void SetGrade(DeadIronShop::EGrade G);     // parts: new, reconditioned or used
	DeadIronShop::EGrade Grade() const { return PickedGrade; }
	void Sell();                                // asks Mr Hughes's offer; pressed again while it stands, takes it
	bool AddPicked();                           // false: it isn't sold, or can't be delivered
	void RemoveLine(int32 Index);
	void SendOrder();
	void SendBack();

	int32 Rows() const { return RowCount; }
	const DeadIronShop::Item* Picked() const;
	int32 DetailLines() const { return DetailCount; }
	const TArray<FDIShopLine>& Basket() const { return Lines; }
	int32 BasketTotal() const;
	ADIShopPreview* Preview() const;

private:
	TWeakObjectPtr<UDIShopHands> Hands;
	TWeakObjectPtr<UObject> Context;
	UObject* World() const;
	class UDIShopSubsystem* Sub() const;
	class ADIPlayerController* PC() const;

	DeadIronShop::Filter Filter;
	FString PickedSku, PickedPlace;
	bool bOnHer = false;
	DeadIronShop::EGrade PickedGrade = DeadIronShop::EGrade::New;
	int32 SeenOffers = 0, SeenDay = -1;
	bool bOfferUp = false;
	TArray<FDIShopLine> Lines;
	int32 RowCount = 0, DetailCount = 0, SeenPurse = -1, SeenTaken = 0, SeenShelf = -1;

	TSharedPtr<SWidget> First;
	TSharedPtr<SVerticalBox> FilterBox, ListBox, DetailBox, SlipBox;
	TSharedPtr<SDIShopPicture> Picture;
	TSharedPtr<STextBlock> Said;
	TSharedPtr<SEditableTextBox> SearchBox;

	void RebuildFilters();
	void RebuildList();
	void RebuildDetail();
	void RebuildSlip();
	TSharedRef<SWidget> Chip(const FString& Label, bool bOn, FOnClicked Do, int32 Size = 11);

	FReply OnAisle(DeadIronShop::EAisle A);
	FReply OnKind(FString Kind);
	FReply OnGroup(FString Group);
	FReply OnSide(int32 Side);
	FReply OnSort();
	FReply OnSoldOnly();
	FReply OnPick(FString Sku);
	FReply OnPlace(FString Place);
	FReply OnOnHer();
	FReply OnSpin();
	FReply OnResetView();
	FReply OnAdd();
	FReply OnRemove(int32 Index);
	FReply OnOrder();
	FReply OnSendBack();
	FReply OnGrade(DeadIronShop::EGrade G);
	FReply OnSell();
	FReply OnClose();
	void OnSearch(const FText& T);
};
