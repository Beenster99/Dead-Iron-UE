// The parts book's page (Docs/Shop.md "The book"), after Torque Shed UE's parts computer but a printed
// parts book, open at two pages. It opens at its contents: a chapter for each vehicle with her sections
// (engine, drivetrain, suspension, chassis...) and their page numbers, then the kit and the consumables.
// Before the parts comes the vehicles' order sheet (trucks in four conditions, the trailer and the crane:
// the noticeboard is for contracts only). A contents line opens the book there: a printed parts list (number, description, weight, price), so
// many lines to a page, turned with the buttons at its foot. Three drop-downs tick several vehicles,
// several sections, and what is shown (side, order, only what is sold); the index box looks a name or a
// number up through the whole book. The right page is the thing picked with its picture (Shop/DIShopPreview: drag to turn, wheel to
// zoom, right-click to stop the turntable; a part by itself or on her), everything the catalogue knows
// of it in plain words, and its price. "Add to the order" fills the order slip at the bottom; "Telephone
// the order" sends it to the host through the reader's hands (UDIShopHands), which charges the purse and
// lays the goods on the delivery spot. Everything is a button: mouse, keyboard or pad.
#pragma once

#include "CoreMinimal.h"
#include "Shop/DIShopSubsystem.h"
#include "Widgets/SCompoundWidget.h"
#include "Framework/SlateDelegates.h"
#include "Widgets/SLeafWidget.h"

class ADIShopPreview;
class SBox;
class SHorizontalBox;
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

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(640.0, 360.0); }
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
	// Drawn for a 1920 x 1080 screen (scaled down on a smaller window): nearly all of it.
	static constexpr float BookWidth = 1840.f, BookHeight = 1040.f, LeftWidth = 800.f, PlateWidth = 560.f, PlateHeight = 315.f;
	// The order slip down the right-hand side, so the player sees it fill as they add things.
	static constexpr float SlipWidth = 380.f;
	// Lines of the parts list to a page (the contents' page numbers go by it).
	static constexpr int32 LinesPerPage = 32;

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
	void OpenContents();
	void OpenVehicles();                        // the vehicles' order sheet
	bool OrderVehicle(const FString& Kind, const FString& Condition);   // false: no hands to order with
	void OpenSection(DeadIronShop::EAisle A, const FString& Kind, const FString& Group);   // a contents line: "" her whole chapter
	void SetAisle(DeadIronShop::EAisle A);      // that aisle's first chapter
	void SetKind(const FString& Kind);          // that vehicle alone; "": every vehicle
	void ToggleKind(const FString& Kind);       // ticked or unticked in the drop-down
	void SetGroup(const FString& Group);        // that section alone; "": every section
	void ToggleGroup(const FString& Group);
	void TurnPage(int32 By);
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
	// (Game loop L3) The picked big part ordered in, none being in today (false: it is in, or isn't big).
	bool AddPickedToOrder();
	void RemoveLine(int32 Index);
	void SendOrder();
	void SendBack();

	// Rows: every line the list has; ShownRows: those on the sheet that is open.
	int32 Rows() const { return RowCount; }
	int32 ShownRows() const { return ShownCount; }
	bool AtContents() const { return bContents; }
	bool AtVehicles() const { return bVehicles; }
	int32 VehicleLines() const { return VehicleCount; }
	// The order sheet's buttons as built (a truck's, one a condition): which one orders that kind in
	// that condition (INDEX_NONE: none), and pressing it as a click does (false: disabled, or no hands).
	int32 VehicleButtons_Num() const { return VehicleButtons.Num(); }
	int32 VehicleButtonOf(const FString& Kind, const FString& Condition) const;
	bool PressVehicleButton(int32 Index);
	int32 ContentsLines() const { return ContentsCount; }
	int32 Sheets() const { return SheetStart.Num(); }
	int32 SheetOpen() const { return Sheet; }
	// The printed page number of the open sheet (0: a lookup, which has sheets and no page).
	int32 PageNumber() const { return PageShown; }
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
	bool bContents = true, bVehicles = false;
	int32 VehicleCount = 0;
	struct FVehicleButton
	{
		FString Kind, Condition;
		bool bCan = false;
	};
	TArray<FVehicleButton> VehicleButtons;
	int32 Sheet = 0, ShownCount = 0, ContentsCount = 0, PageShown = 0;
	TArray<int32> SheetStart;
	int32 RowCount = 0, DetailCount = 0, SeenPurse = -1, SeenTaken = 0, SeenShelf = -1;

	TSharedPtr<SWidget> First;
	TSharedPtr<SVerticalBox> ListBox, DetailBox, SlipBox, SlipFoot;
	TSharedPtr<SHorizontalBox> FootBox;
	TSharedPtr<STextBlock> Heading, Folio;
	TSharedPtr<SDIShopPicture> Picture;
	TSharedPtr<STextBlock> Said;
	TSharedPtr<SEditableTextBox> SearchBox;

	void BuildContents();
	void BuildVehicles();
	void RebuildList();
	void RebuildDetail();
	void RebuildSlip();
	TSharedRef<SWidget> Chip(const FString& Label, bool bOn, FOnClicked Do, int32 Size = 10);
	TSharedRef<SWidget> RuleLine(float Thick);
	TSharedRef<SWidget> Drop(TAttribute<FText> Label, FOnGetContent Menu);
	TSharedRef<SWidget> TickLine(const FString& Label, TFunction<bool()> IsOn, TFunction<void()> Flip);
	TSharedRef<SWidget> MenuOf(TSharedRef<SVerticalBox> Rows);
	TSharedRef<SWidget> KindsMenu();
	TSharedRef<SWidget> GroupsMenu();
	TSharedRef<SWidget> ShowMenu();
	FText KindsWords() const;
	FText GroupsWords() const;
	FText ShowWords() const;

	FReply OnContents();
	FReply OnVehicles();
	// A page that isn't a contract (Shed/DIBoardPages.h: shed upgrades, reports), kept in this book since the
	// order book under the board went (15 Dec 2026): the board's panel of those pages, opened at it.
	FReply OnBoardPage(FName Page);
	FReply OnVehicle(FString Kind, FString Condition);
	FReply OnSection(DeadIronShop::EAisle A, FString Kind, FString Group);
	FReply OnTurn(int32 By);
	void OnSoldOnly();
	FReply OnPick(FString Sku);
	FReply OnPlace(FString Place);
	FReply OnOnHer();
	FReply OnSpin();
	FReply OnResetView();
	FReply OnAdd();
	FReply OnAddToOrder();
	FReply OnRemove(int32 Index);
	FReply OnOrder();
	FReply OnSendBack();
	FReply OnGrade(DeadIronShop::EGrade G);
	FReply OnSell();
	FReply OnClose();
	void OnSearch(const FText& T);
};
