#include "Shop/SDIShopBook.h"

#include "Loop/DIStoresSubsystem.h"
#include "Sim/Loop/Scarcity.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Contracts/DIContractSubsystem.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DIShedSubsystem.h"
#include "Shed/DINoticeboardHands.h"
#include "Sim/Shed/Orders.h"
#include "Sim/Shop/Trade.h"
#include "Shop/DIShopHands.h"
#include "Shop/DIShopPreview.h"
#include "Sim/Contracts/Contracts.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include <algorithm>

namespace
{
// A paper parts book: the noticeboard's ink and paper, in a dark cloth cover.
FSlateFontInfo Font(int32 Size, bool bBold = false) { return DIBoardPages::Font(Size, bBold); }
const FLinearColor& Ink = DIBoardPages::Ink;
const FLinearColor& Paper = DIBoardPages::Paper;
const FLinearColor& Faint = DIBoardPages::Faint;
const FLinearColor Cover(0.07f, 0.10f, 0.09f, 0.98f);
const FLinearColor Tab(0.80f, 0.76f, 0.66f);
const FLinearColor Row(0.89f, 0.86f, 0.79f);
const FLinearColor Rule(0.60f, 0.56f, 0.48f);

FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return TCHAR_TO_UTF8(*In); }
FString Money(int32 Pounds) { return S(DeadIronContracts::Pounds(Pounds)); }

const TCHAR* SortWords(DeadIronShop::ESort Sort)
{
	switch (Sort)
	{
	case DeadIronShop::ESort::Cheapest: return TEXT("Cheapest first");
	case DeadIronShop::ESort::Dearest: return TEXT("Dearest first");
	case DeadIronShop::ESort::Lightest: return TEXT("Lightest first");
	default: return TEXT("In the book's order");
	}
}
} // namespace

// ---- the picture ----

int32 SDIShopPicture::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// The studio's grey behind (what shows until the first frame is filmed), then the picture. The capture
	// writes no alpha worth having, so the texture's is ignored.
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None,
		FLinearColor(0.16f, 0.16f, 0.17f));
	ADIShopPreview* P = Preview.Get();
	UTextureRenderTarget2D* T = P ? P->Picture() : nullptr;
	if (T)
	{
		if (Brush.GetResourceObject() != T)
		{
			Brush.SetResourceObject(T);
			Brush.SetImageSize(FVector2D(T->SizeX, T->SizeY));
			Brush.DrawAs = ESlateBrushDrawType::Image;
			Brush.Tiling = ESlateBrushTileType::NoTile;
		}
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), &Brush, ESlateDrawEffect::IgnoreTextureAlpha, FLinearColor::White);
	}
	return LayerId + 1;
}

FReply SDIShopPicture::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	ADIShopPreview* P = Preview.Get();
	if (!P) return FReply::Unhandled();
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		P->ToggleSpin();
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDrag = true;
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SDIShopPicture::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bDrag) return FReply::Unhandled();
	bDrag = false;
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SDIShopPicture::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDrag || !HasMouseCapture()) return FReply::Unhandled();
	if (ADIShopPreview* P = Preview.Get()) P->Drag(MouseEvent.GetCursorDelta());
	return FReply::Handled();
}

FReply SDIShopPicture::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	ADIShopPreview* P = Preview.Get();
	if (!P) return FReply::Unhandled();
	P->Wheel(MouseEvent.GetWheelDelta());
	return FReply::Handled();
}

// ---- the book ----

UObject* SDIShopBook::World() const
{
	if (UDIShopHands* H = Hands.Get()) return H;
	return Context.Get();
}

UDIShopSubsystem* SDIShopBook::Sub() const { return UDIShopSubsystem::Get(World()); }

ADIPlayerController* SDIShopBook::PC() const
{
	if (const UDIShopHands* H = Hands.Get())
	{
		const APawn* P = Cast<APawn>(H->GetOwner());
		return P ? Cast<ADIPlayerController>(P->GetController()) : nullptr;
	}
	const UObject* C = Context.Get();
	const UWorld* W = C ? C->GetWorld() : nullptr;
	return W ? Cast<ADIPlayerController>(W->GetFirstPlayerController()) : nullptr;
}

ADIShopPreview* SDIShopBook::Preview() const { return ADIShopPreview::For(PC()); }

const DeadIronShop::Item* SDIShopBook::Picked() const { return PickedSku.IsEmpty() ? nullptr : UDIShopSubsystem::Catalogue().Find(U8(PickedSku)); }

int32 SDIShopBook::BasketTotal() const
{
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	int32 Total = 0;
	for (const FDIShopLine& L : Lines)
		if (const DeadIronShop::Item* I = C.Find(U8(L.Sku))) Total += C.Price(*I, DeadIronShop::EGrade(L.Grade)) * L.Count;
	return Total;
}

TSharedRef<SWidget> SDIShopBook::Chip(const FString& Label, bool bOn, FOnClicked Do, int32 Size)
{
	return SNew(SButton)
		.ButtonStyle(&DIBoardPages::ButtonStyle(bOn))
		.ContentPadding(FMargin(8.f, 3.f))
		.OnClicked(Do)
		[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(Size, true)).ColorAndOpacity(bOn ? Paper : Ink)];
}

// A printed rule across the page.
TSharedRef<SWidget> SDIShopBook::RuleLine(float Thick)
{
	return SNew(SBox).HeightOverride(Thick)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink)];
}

// One of the book's drop-downs: a button saying what is chosen, and a list of things to tick (several at once).
TSharedRef<SWidget> SDIShopBook::Drop(TAttribute<FText> Label, FOnGetContent Menu)
{
	return SNew(SComboButton)
		.ButtonStyle(&DIBoardPages::ButtonStyle(false))
		.ContentPadding(FMargin(8.f, 2.f))
		.OnGetMenuContent(Menu)
		.ButtonContent()[SNew(STextBlock).Text(Label).Font(Font(10, true)).ColorAndOpacity(Ink)];
}

// A line to tick in a drop-down.
TSharedRef<SWidget> SDIShopBook::TickLine(const FString& Label, TFunction<bool()> IsOn, TFunction<void()> Flip)
{
	return SNew(SCheckBox)
		.Padding(FMargin(6.f, 2.f))
		.IsChecked_Lambda([IsOn]() { return IsOn() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([Flip](ECheckBoxState) { Flip(); })
		[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(10)).ColorAndOpacity(Ink)];
}

TSharedRef<SWidget> SDIShopBook::MenuOf(TSharedRef<SVerticalBox> Rows)
{
	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(Paper)
		.Padding(FMargin(8.f, 6.f))
		[SNew(SBox).MinDesiredWidth(210.f).MaxDesiredHeight(520.f)[SNew(SScrollBox) + SScrollBox::Slot()[Rows]]];
}

TSharedRef<SWidget> SDIShopBook::KindsMenu()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	TWeakPtr<SDIShopBook> Weak = SharedThis(this);
	Box->AddSlot().AutoHeight()[TickLine(TEXT("Every vehicle"),
		[Weak]() { const TSharedPtr<SDIShopBook> B = Weak.Pin(); return B.IsValid() && B->Filter.Kinds.empty(); },
		[Weak]() { if (const TSharedPtr<SDIShopBook> B = Weak.Pin()) B->SetKind(FString()); })];
	for (const std::pair<std::string, std::string>& K : UDIShopSubsystem::Catalogue().ShownKinds())
	{
		const std::string Id = K.first;
		Box->AddSlot().AutoHeight()[TickLine(S(K.second),
			[Weak, Id]() { const TSharedPtr<SDIShopBook> B = Weak.Pin(); return B.IsValid() && std::find(B->Filter.Kinds.begin(), B->Filter.Kinds.end(), Id) != B->Filter.Kinds.end(); },
			[Weak, Id]() { if (const TSharedPtr<SDIShopBook> B = Weak.Pin()) B->ToggleKind(S(Id)); })];
	}
	return MenuOf(Box);
}

TSharedRef<SWidget> SDIShopBook::GroupsMenu()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	TWeakPtr<SDIShopBook> Weak = SharedThis(this);
	Box->AddSlot().AutoHeight()[TickLine(TEXT("Every section"),
		[Weak]() { const TSharedPtr<SDIShopBook> B = Weak.Pin(); return B.IsValid() && B->Filter.Groups.empty(); },
		[Weak]() { if (const TSharedPtr<SDIShopBook> B = Weak.Pin()) B->SetGroup(FString()); })];
	// (One vehicle open: its parts and its upgrades are a click apart, as they are in its chapter.)
	if (Filter.Kinds.size() == 1 && (Filter.Aisle == DeadIronShop::EAisle::Parts || Filter.Aisle == DeadIronShop::EAisle::Upgrades))
	{
		const bool bUp = Filter.Aisle == DeadIronShop::EAisle::Upgrades;
		const FString Kind = S(Filter.Kinds.front());
		Box->AddSlot().AutoHeight()[TickLine(bUp ? TEXT("Its own parts") : TEXT("Upgrades to fit it"),
			[]() { return false; },
			[Weak, Kind, bUp]() { if (const TSharedPtr<SDIShopBook> B = Weak.Pin()) B->OpenSection(bUp ? DeadIronShop::EAisle::Parts : DeadIronShop::EAisle::Upgrades, Kind, FString()); })];
	}
	// (Every section of the aisle: the count is over the vehicles ticked.)
	for (const DeadIronShop::Group& G : UDIShopSubsystem::Catalogue().Groups(Filter.Aisle))
	{
		const std::string Id = G.Id;
		Box->AddSlot().AutoHeight()[TickLine(S(G.Name),
			[Weak, Id]() { const TSharedPtr<SDIShopBook> B = Weak.Pin(); return B.IsValid() && std::find(B->Filter.Groups.begin(), B->Filter.Groups.end(), Id) != B->Filter.Groups.end(); },
			[Weak, Id]() { if (const TSharedPtr<SDIShopBook> B = Weak.Pin()) B->ToggleGroup(S(Id)); })];
	}
	return MenuOf(Box);
}

TSharedRef<SWidget> SDIShopBook::ShowMenu()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	TWeakPtr<SDIShopBook> Weak = SharedThis(this);
	auto Head = [](const TCHAR* T) { return SNew(STextBlock).Text(FText::FromString(T)).Font(Font(9, true)).ColorAndOpacity(Faint); };
	Box->AddSlot().AutoHeight()[Head(TEXT("WHICH SIDE OF IT"))];
	const TCHAR* Sides[] = {TEXT("Either side"), TEXT("Its left only"), TEXT("Its right only")};
	for (int32 Side = -1; Side <= 1; ++Side)
		Box->AddSlot().AutoHeight()[TickLine(Sides[Side + 1],
			[Weak, Side]() { const TSharedPtr<SDIShopBook> B = Weak.Pin(); return B.IsValid() && B->Filter.Side == Side; },
			[Weak, Side]() { if (const TSharedPtr<SDIShopBook> B = Weak.Pin()) B->SetSide(Side); })];
	Box->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Head(TEXT("IN WHAT ORDER"))];
	for (int32 K = 0; K < 4; ++K)
	{
		const DeadIronShop::ESort Sort = DeadIronShop::ESort(K);
		Box->AddSlot().AutoHeight()[TickLine(SortWords(Sort),
			[Weak, Sort]() { const TSharedPtr<SDIShopBook> B = Weak.Pin(); return B.IsValid() && B->Filter.Sort == Sort; },
			[Weak, Sort]() { if (const TSharedPtr<SDIShopBook> B = Weak.Pin()) B->SetSort(Sort); })];
	}
	Box->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Head(TEXT("WHAT IS LISTED"))];
	Box->AddSlot().AutoHeight()[TickLine(TEXT("Only what is sold"),
		[Weak]() { const TSharedPtr<SDIShopBook> B = Weak.Pin(); return B.IsValid() && B->Filter.bSoldOnly; },
		[Weak]() { if (const TSharedPtr<SDIShopBook> B = Weak.Pin()) B->OnSoldOnly(); })];
	return MenuOf(Box);
}

FText SDIShopBook::KindsWords() const
{
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	if (Filter.Kinds.empty()) return FText::FromString(TEXT("Vehicles: all"));
	if (Filter.Kinds.size() > 1) return FText::FromString(FString::Printf(TEXT("Vehicles: %d chosen"), int32(Filter.Kinds.size())));
	for (const std::pair<std::string, std::string>& K : C.ShownKinds())
		if (K.first == Filter.Kinds.front()) return FText::FromString(TEXT("Vehicle: ") + S(K.second));
	return FText::FromString(TEXT("Vehicles"));
}

FText SDIShopBook::GroupsWords() const
{
	if (Filter.Groups.empty()) return FText::FromString(TEXT("Sections: all"));
	if (Filter.Groups.size() > 1) return FText::FromString(FString::Printf(TEXT("Sections: %d chosen"), int32(Filter.Groups.size())));
	for (const DeadIronShop::Group& G : UDIShopSubsystem::Catalogue().Groups(Filter.Aisle))
		if (G.Id == Filter.Groups.front()) return FText::FromString(TEXT("Section: ") + S(G.Name));
	return FText::FromString(TEXT("Sections"));
}

FText SDIShopBook::ShowWords() const
{
	int32 N = (Filter.Side >= 0 ? 1 : 0) + (Filter.bSoldOnly ? 1 : 0) + (Filter.Sort != DeadIronShop::ESort::Shop ? 1 : 0);
	return FText::FromString(N == 0 ? FString(TEXT("Show: as printed")) : FString::Printf(TEXT("Show: %d set"), N));
}

void SDIShopBook::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	Context = InArgs._Context;
	// The book opens at its contents page.
	Filter.Aisle = DeadIronShop::EAisle::Parts;
	bContents = true;

	TSharedRef<SButton> ContentsButton = SNew(SButton)
		.ButtonStyle(&DIBoardPages::ButtonStyle(true))
		.ContentPadding(FMargin(10.f, 2.f))
		.OnClicked(this, &SDIShopBook::OnContents)
		[SNew(STextBlock).Text(FText::FromString(TEXT("Contents"))).Font(Font(10, true)).ColorAndOpacity(Paper)];
	First = ContentsButton;

	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		// As big as the screen takes (drawn for 1920 x 1080, scaled down on a smaller window).
		SNew(SScaleBox)
		.Stretch(EStretch::ScaleToFit)
		.StretchDirection(EStretchDirection::DownOnly)
		[
			SNew(SBox)
			.WidthOverride(BookWidth)
			.HeightOverride(BookHeight)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(Cover)
				.Padding(10.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(Paper)
						.Padding(FMargin(22.f, 12.f))
						[
							SNew(SHorizontalBox)
							// The left page: the contents, or a page of the parts list.
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBox).WidthOverride(LeftWidth)
								[
									SNew(SVerticalBox)
									// The running head, as printed at the top of every page.
									+ SVerticalBox::Slot().AutoHeight()
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom)
										[SNew(STextBlock).Text(FText::FromString(TEXT("ILLUSTRATED PARTS BOOK"))).Font(Font(9, true)).ColorAndOpacity(Faint)]
										+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
										[SAssignNew(Folio, STextBlock).Font(Font(9, true)).ColorAndOpacity(Faint)]
									]
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
									[SAssignNew(Heading, STextBlock).Font(Font(17, true)).ColorAndOpacity(Ink)]
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 1.f)[RuleLine(2.f)]
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 5.f)[RuleLine(1.f)]
									// Looking things up: the contents, three drop-downs and the index box.
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 5.f)
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[ContentsButton]
										+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
										[
											SNew(SBox)
											.Visibility_Lambda([this]() { return Filter.Aisle == DeadIronShop::EAisle::Parts || Filter.Aisle == DeadIronShop::EAisle::Upgrades ? EVisibility::Visible : EVisibility::Collapsed; })
											[Drop(TAttribute<FText>::CreateSP(this, &SDIShopBook::KindsWords), FOnGetContent::CreateSP(this, &SDIShopBook::KindsMenu))]
										]
										+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
										[
											SNew(SBox)
											.Visibility_Lambda([this]() { return Filter.Aisle == DeadIronShop::EAisle::Consumables ? EVisibility::Collapsed : EVisibility::Visible; })
											[Drop(TAttribute<FText>::CreateSP(this, &SDIShopBook::GroupsWords), FOnGetContent::CreateSP(this, &SDIShopBook::GroupsMenu))]
										]
										+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
										[Drop(TAttribute<FText>::CreateSP(this, &SDIShopBook::ShowWords), FOnGetContent::CreateSP(this, &SDIShopBook::ShowMenu))]
										+ SHorizontalBox::Slot().FillWidth(1.f)
										[
											SAssignNew(SearchBox, SEditableTextBox)
											.HintText(FText::FromString(TEXT("Index: a name or a part number")))
											.Font(Font(10))
											.OnTextChanged(this, &SDIShopBook::OnSearch)
										]
									]
									+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(ListBox, SVerticalBox)]]
									// The foot of the page: turning it.
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[RuleLine(1.f)]
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[SAssignNew(FootBox, SHorizontalBox)]
								]
							]
							// The gutter between the pages.
							+ SHorizontalBox::Slot().AutoWidth().Padding(18.f, 0.f)
							[SNew(SBox).WidthOverride(1.f)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Rule)]]
							// The right page: the plate, and what the book knows of the part.
							+ SHorizontalBox::Slot().FillWidth(1.f)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom)
									[SNew(STextBlock).Text(FText::FromString(TEXT("PLATE AND PARTICULARS"))).Font(Font(9, true)).ColorAndOpacity(Faint)]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
									[
										SNew(STextBlock)
										.Text_Lambda([this]() -> FText {
											const UDIShopSubsystem* Shop = Sub();
											return FText::FromString(Shop ? FString::Printf(TEXT("PURSE %s"), *Money(Shop->Purse())) : FString());
										})
										.Font(Font(11, true)).ColorAndOpacity(Ink)
									]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 6.f)[RuleLine(1.f)]
								+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
								[
									// (A thin black frame round the plate.)
									SNew(SBorder)
									.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
									.BorderBackgroundColor(Ink)
									.Padding(1.f)
									[
										SNew(SBox).WidthOverride(PlateWidth).HeightOverride(PlateHeight)
										[
											SNew(SOverlay)
											+ SOverlay::Slot()[SAssignNew(Picture, SDIShopPicture)]
											+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
											[
												SNew(STextBlock)
												.Visibility_Lambda([this]() -> EVisibility {
													const ADIShopPreview* P = Picture.IsValid() ? Picture->Preview.Get() : nullptr;
													return P && P->HasPicture() ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
												})
												.Text_Lambda([this]() -> FText { return FText::FromString(Picked() ? TEXT("No plate of this one yet") : TEXT("Pick a line from the list")); })
												.Font(Font(11)).ColorAndOpacity(Paper)
											]
											+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(8.f, 0.f, 0.f, 6.f)
											[
												SNew(STextBlock)
												.Visibility_Lambda([this]() -> EVisibility {
													const ADIShopPreview* P = Picture.IsValid() ? Picture->Preview.Get() : nullptr;
													return P && P->HasPicture() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
												})
												.Text(FText::FromString(TEXT("Drag to turn   |   wheel to zoom   |   right-click to stop the turntable")))
												.Font(Font(8)).ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f))
											]
										]
									]
								]
								+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 6.f, 0.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(DetailBox, SVerticalBox)]]
							]
						]
					]
					// The order slip, tucked in down the right-hand side of the book, the full height of it,
					// so every line added shows at once (the person, 16 Dec: at the foot it was too small to see).
					+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
					[
						SNew(SBox).WidthOverride(SlipWidth)
						[
							SNew(SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor(Row)
							.Padding(FMargin(12.f, 10.f))
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[SNew(STextBlock).Text(FText::FromString(TEXT("ORDER SLIP"))).Font(Font(13, true)).ColorAndOpacity(Ink)]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 1.f)[RuleLine(2.f)]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[RuleLine(1.f)]
								+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(SlipBox, SVerticalBox)]]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[RuleLine(1.f)]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[SAssignNew(SlipFoot, SVerticalBox)]
							]
						]
					]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[SAssignNew(Said, STextBlock).Font(Font(11, true)).ColorAndOpacity(Paper).AutoWrapText(true)]
				]
			]
		]
	];
	if (const UDIShopHands* H = Hands.Get()) SeenTaken = H->Taken;
	RebuildList();
	RebuildDetail();
	RebuildSlip();
}

void SDIShopBook::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The picture: whatever is picked, kept filming while the book is open.
	ADIShopPreview* P = Preview();
	if (Picture.IsValid()) Picture->Preview = P;
	if (P) P->Show(Picked(), PickedPlace, bOnHer);
	const UDIShopSubsystem* Shop = Sub();
	if (Shop && (Shop->Purse() != SeenPurse || Shop->ShelfSerial() != SeenShelf || Shop->Day() != SeenDay))
	{
		SeenPurse = Shop->Purse();
		SeenShelf = Shop->ShelfSerial();
		SeenDay = Shop->Day();
		RebuildDetail();
		RebuildSlip();
		if (bVehicles) RebuildList();
	}
	if (const UDIShopHands* H = Hands.Get())
	{
		// Mr Hughes's offer came, was taken, or ran out: the Sell button says which press this is.
		if (H->Offers != SeenOffers || H->OfferStands() != bOfferUp)
		{
			SeenOffers = H->Offers;
			bOfferUp = H->OfferStands();
			RebuildSlip();
		}
		// The host took the order: the slip is torn off.
		if (H->Taken != SeenTaken)
		{
			SeenTaken = H->Taken;
			Lines.Reset();
			RebuildSlip();
		}
		const UWorld* W = H->GetWorld();
		const bool bFresh = W && W->GetTimeSeconds() - H->LastSaidAt < 8.0;
		if (Said.IsValid()) Said->SetText(FText::FromString(bFresh ? H->LastSaid : FString()));
	}
}

FReply SDIShopBook::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// (Esc is the controller's own: it closes whatever is up.)
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Gamepad_FaceButton_Right) return OnClose();
	// Turning the page: Page Up and Page Down, or the pad's shoulders.
	if (Key == EKeys::PageDown || Key == EKeys::Gamepad_RightShoulder) return OnTurn(1);
	if (Key == EKeys::PageUp || Key == EKeys::Gamepad_LeftShoulder) return OnTurn(-1);
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

// ---- what the buttons do ----

void SDIShopBook::OpenVehicles()
{
	bContents = false;
	bVehicles = true;
	Sheet = 0;
	RebuildList();
}

int32 SDIShopBook::VehicleButtonOf(const FString& Kind, const FString& Condition) const
{
	for (int32 I = 0; I < VehicleButtons.Num(); ++I)
		if (VehicleButtons[I].Kind.Equals(Kind, ESearchCase::IgnoreCase) && VehicleButtons[I].Condition.Equals(Condition, ESearchCase::IgnoreCase)) return I;
	return INDEX_NONE;
}

bool SDIShopBook::PressVehicleButton(int32 Index)
{
	if (!VehicleButtons.IsValidIndex(Index) || !VehicleButtons[Index].bCan) return false;
	// (Copies: the press may rebuild the sheet.)
	const FString Kind = VehicleButtons[Index].Kind, Condition = VehicleButtons[Index].Condition;
	OnVehicle(Kind, Condition);
	return Hands.IsValid();
}

bool SDIShopBook::OrderVehicle(const FString& Kind, const FString& Condition)
{
	UDIShopHands* H = Hands.Get();
	if (!H || Kind.IsEmpty()) return false;
	H->OrderVehicle(FName(*Kind), FName(*Condition));
	return true;
}

void SDIShopBook::OpenContents()
{
	bVehicles = false;
	bContents = true;
	Sheet = 0;
	RebuildList();
}

void SDIShopBook::OpenSection(DeadIronShop::EAisle A, const FString& Kind, const FString& Group)
{
	Filter.Aisle = A;
	Filter.Kinds.clear();
	Filter.Groups.clear();
	// (A vehicle's own parts, or since 15 Dec 2026 the upgrades that fit it.)
	if ((A == DeadIronShop::EAisle::Parts || A == DeadIronShop::EAisle::Upgrades) && !Kind.IsEmpty()) Filter.Kinds.push_back(U8(Kind));
	if (!Group.IsEmpty()) Filter.Groups.push_back(U8(Group));
	bContents = false;
	bVehicles = false;
	Sheet = 0;
	RebuildList();
}

void SDIShopBook::SetAisle(DeadIronShop::EAisle A)
{
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	Filter.Side = -1;
	const std::vector<std::pair<std::string, std::string>> Shown = C.ShownKinds();
	OpenSection(A, A == DeadIronShop::EAisle::Parts && !Shown.empty() ? S(Shown.front().first) : FString(), FString());
}

void SDIShopBook::SetKind(const FString& Kind)
{
	Filter.Kinds.clear();
	if (!Kind.IsEmpty()) Filter.Kinds.push_back(U8(Kind));
	bContents = false;
	bVehicles = false;
	Sheet = 0;
	RebuildList();
}

void SDIShopBook::ToggleKind(const FString& Kind)
{
	const std::string Id = U8(Kind);
	const auto It = std::find(Filter.Kinds.begin(), Filter.Kinds.end(), Id);
	if (It == Filter.Kinds.end()) Filter.Kinds.push_back(Id);
	else Filter.Kinds.erase(It);
	bContents = false;
	bVehicles = false;
	Sheet = 0;
	RebuildList();
}

void SDIShopBook::SetGroup(const FString& Group)
{
	Filter.Groups.clear();
	if (!Group.IsEmpty()) Filter.Groups.push_back(U8(Group));
	bContents = false;
	bVehicles = false;
	Sheet = 0;
	RebuildList();
}

void SDIShopBook::ToggleGroup(const FString& Group)
{
	const std::string Id = U8(Group);
	const auto It = std::find(Filter.Groups.begin(), Filter.Groups.end(), Id);
	if (It == Filter.Groups.end()) Filter.Groups.push_back(Id);
	else Filter.Groups.erase(It);
	bContents = false;
	bVehicles = false;
	Sheet = 0;
	RebuildList();
}

void SDIShopBook::SetSide(int32 Side)
{
	Filter.Side = Side;
	bContents = false;
	bVehicles = false;
	Sheet = 0;
	RebuildList();
}

void SDIShopBook::SetSearch(const FString& Words)
{
	Filter.Search = U8(Words);
	// (Looking something up leaves the contents; an emptied box stays where it is.)
	if (!Words.IsEmpty())
	{
		bContents = false;
		bVehicles = false;
	}
	Sheet = 0;
	RebuildList();
}

void SDIShopBook::SetSort(DeadIronShop::ESort Sort)
{
	Filter.Sort = Sort;
	bContents = false;
	bVehicles = false;
	Sheet = 0;
	RebuildList();
}

void SDIShopBook::TurnPage(int32 By)
{
	if (bContents || bVehicles || SheetStart.Num() == 0) return;
	const int32 To = FMath::Clamp(Sheet + By, 0, SheetStart.Num() - 1);
	if (To == Sheet) return;
	Sheet = To;
	RebuildList();
}

bool SDIShopBook::Pick(const FString& Sku)
{
	const DeadIronShop::Item* I = UDIShopSubsystem::Catalogue().Find(U8(Sku));
	if (!I) return false;
	PickedSku = Sku;
	PickedPlace = I->Places.empty() ? FString() : S(I->Places.front());
	PickedGrade = DeadIronShop::EGrade::New;
	if (I->Aisle != DeadIronShop::EAisle::Parts && I->Aisle != DeadIronShop::EAisle::Upgrades) bOnHer = false;
	RebuildDetail();
	return true;
}

void SDIShopBook::SetPlace(const FString& Place)
{
	PickedPlace = Place;
	RebuildDetail();
}

void SDIShopBook::SetOnHer(bool bOn)
{
	bOnHer = bOn;
	RebuildDetail();
}

void SDIShopBook::SetGrade(DeadIronShop::EGrade G)
{
	const DeadIronShop::Item* I = Picked();
	PickedGrade = I && I->Aisle == DeadIronShop::EAisle::Parts ? G : DeadIronShop::EGrade::New;
	RebuildDetail();
}

void SDIShopBook::Sell()
{
	UDIShopHands* H = Hands.Get();
	if (!H) return;
	if (H->OfferStands()) H->TakeOffer();
	else H->AskOffer();
}

bool SDIShopBook::AddPicked()
{
	const DeadIronShop::Item* I = Picked();
	if (!I || !I->bSold || !UDIShopSubsystem::CanDeliver(*I)) return false;
	// No more on the slip than there are today (the makers out of it, Mr Hughes's one or two).
	const UDIShopSubsystem* Stock = Sub();
	const int32 Has = Stock ? Stock->StockNow(*I, PickedGrade) : DeadIronShop::Plenty;
	int32 OnSlip = 0;
	for (const FDIShopLine& L : Lines)
		if (L.Sku == PickedSku && L.Grade == uint8(PickedGrade)) OnSlip += L.Count;
	if (OnSlip >= Has) return false;
	for (FDIShopLine& L : Lines)
		if (L.Sku == PickedSku && L.Place == PickedPlace && L.Grade == uint8(PickedGrade))
		{
			L.Count = FMath::Min(L.Count + 1, 99);
			RebuildSlip();
			return true;
		}
	FDIShopLine L;
	L.Sku = PickedSku;
	L.Place = PickedPlace;
	L.Grade = uint8(PickedGrade);
	L.Count = 1;
	Lines.Add(L);
	RebuildSlip();
	return true;
}

void SDIShopBook::RemoveLine(int32 Index)
{
	if (!Lines.IsValidIndex(Index)) return;
	if (--Lines[Index].Count <= 0) Lines.RemoveAt(Index);
	RebuildSlip();
}

void SDIShopBook::SendOrder()
{
	if (Lines.Num() == 0) return;
	if (UDIShopHands* H = Hands.Get()) H->Order(Lines);
}

void SDIShopBook::SendBack()
{
	if (UDIShopHands* H = Hands.Get()) H->SendBack();
}

FReply SDIShopBook::OnContents() { OpenContents(); return FReply::Handled(); }
FReply SDIShopBook::OnBoardPage(FName Page)
{
	const UDIShopHands* H = Hands.Get();
	if (UDINoticeboardHands* NH = H && H->GetOwner() ? H->GetOwner()->FindComponentByClass<UDINoticeboardHands>() : nullptr) NH->OpenBook(Page);
	return FReply::Handled();
}

FReply SDIShopBook::OnVehicles() { OpenVehicles(); return FReply::Handled(); }
FReply SDIShopBook::OnVehicle(FString Kind, FString Condition) { OrderVehicle(Kind, Condition); return FReply::Handled(); }
FReply SDIShopBook::OnSection(DeadIronShop::EAisle A, FString Kind, FString Group) { OpenSection(A, Kind, Group); return FReply::Handled(); }
FReply SDIShopBook::OnTurn(int32 By) { TurnPage(By); return FReply::Handled(); }
void SDIShopBook::OnSoldOnly()
{
	Filter.bSoldOnly = !Filter.bSoldOnly;
	bContents = false;
	bVehicles = false;
	Sheet = 0;
	RebuildList();
}
FReply SDIShopBook::OnPick(FString Sku) { Pick(Sku); return FReply::Handled(); }
FReply SDIShopBook::OnPlace(FString Place) { SetPlace(Place); return FReply::Handled(); }
FReply SDIShopBook::OnOnHer() { SetOnHer(!bOnHer); return FReply::Handled(); }
FReply SDIShopBook::OnSpin()
{
	if (ADIShopPreview* P = Preview()) P->ToggleSpin();
	RebuildDetail();
	return FReply::Handled();
}
FReply SDIShopBook::OnResetView()
{
	if (ADIShopPreview* P = Preview()) P->ResetView();
	return FReply::Handled();
}
FReply SDIShopBook::OnAdd() { AddPicked(); return FReply::Handled(); }
FReply SDIShopBook::OnAddToOrder() { AddPickedToOrder(); return FReply::Handled(); }

bool SDIShopBook::AddPickedToOrder()
{
	const DeadIronShop::Item* I = Picked();
	const UDIShopSubsystem* Shop = Sub();
	if (!I || !Shop || PickedGrade != DeadIronShop::EGrade::New || !Shop->CanOrderIn(*I) || !UDIShopSubsystem::CanDeliver(*I)) return false;
	for (FDIShopLine& L : Lines)
		if (L.Sku == PickedSku && L.Place == PickedPlace && L.bToOrder)
		{
			L.Count = FMath::Min(L.Count + 1, 99);
			RebuildSlip();
			return true;
		}
	FDIShopLine L;
	L.Sku = PickedSku;
	L.Place = PickedPlace;
	L.Grade = 0;
	L.Count = 1;
	L.bToOrder = true;
	Lines.Add(L);
	RebuildSlip();
	return true;
}
FReply SDIShopBook::OnRemove(int32 Index) { RemoveLine(Index); return FReply::Handled(); }
FReply SDIShopBook::OnOrder() { SendOrder(); return FReply::Handled(); }
FReply SDIShopBook::OnSendBack() { SendBack(); return FReply::Handled(); }
FReply SDIShopBook::OnGrade(DeadIronShop::EGrade G) { SetGrade(G); return FReply::Handled(); }
FReply SDIShopBook::OnSell() { Sell(); return FReply::Handled(); }
FReply SDIShopBook::OnClose()
{
	if (ADIPlayerController* P = PC()) P->ClosePanel();
	return FReply::Handled();
}
void SDIShopBook::OnSearch(const FText& T) { SetSearch(T.ToString()); }

// ---- the pages ----

// The contents page: a chapter for each vehicle, her sections under her with their pages, then the kit
// and the consumables. Every line is a button that opens the book there.
void SDIShopBook::BuildContents()
{
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	const std::vector<DeadIronShop::Chapter> Book = C.Contents(LinesPerPage);
	ContentsCount = 0;
	// Three columns, filled down each in turn (the chapters are kept whole).
	int32 NumLines = 0;
	for (const DeadIronShop::Chapter& Ch : Book) NumLines += 2 + int32(Ch.Sections.size());
	TSharedRef<SVerticalBox> Columns[3] = {SNew(SVerticalBox), SNew(SVerticalBox), SNew(SVerticalBox)};
	int32 Col = 0, InCol = 0;
	auto Line = [](const FString& Name, const FString& Page, bool bChapter, FOnClicked Do)
	{
		return SNew(SButton)
			.ButtonStyle(FCoreStyle::Get(), "NoBorder")
			.ContentPadding(FMargin(0.f, bChapter ? 2.f : 0.f))
			.OnClicked(Do)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(bChapter ? 0.f : 12.f, 0.f, 0.f, 0.f)
				[SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(bChapter ? 11 : 9, bChapter)).ColorAndOpacity(Ink)]
				// (The printer's dotted leader out to the page number.)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom).Padding(4.f, 0.f)
				[SNew(STextBlock).Text(FText::FromString(FString::ChrN(120, TEXT('.')))).Font(Font(8)).ColorAndOpacity(Rule).Clipping(EWidgetClipping::ClipToBounds)]
				+ SHorizontalBox::Slot().AutoWidth()
				[SNew(STextBlock).Text(FText::FromString(Page)).Font(Font(bChapter ? 11 : 9, bChapter)).ColorAndOpacity(Ink)]
			];
	};
	// Before the parts: the vehicles themselves, ordered from the book (the noticeboard is for contracts).
	Columns[0]->AddSlot().AutoHeight()[Line(TEXT("VEHICLES, IN FOUR CONDITIONS"), TEXT("order sheet"), true, FOnClicked::CreateSP(this, &SDIShopBook::OnVehicles))];
	Columns[0]->AddSlot().AutoHeight()[RuleLine(1.f)];
	Columns[0]->AddSlot().AutoHeight().Padding(12.f, 0.f, 0.f, 10.f)
	[SNew(STextBlock).Text(FText::FromString(TEXT("Trucks, the trailer and the engine crane, brought to the yard"))).Font(Font(9)).ColorAndOpacity(Faint).AutoWrapText(true)];
	++ContentsCount;
	InCol = 3;
	// The pages that were in the old order book under the board: the shed's upgrades, the reports.
	for (const FDIBoardPage& P : DIBoardPages::All())
	{
		if (P.Id == DIBoardPages::ContractsPage) continue;
		const FString Words = P.Id == FName(TEXT("upgrades")) ? FString(TEXT("SHED UPGRADES")) : P.Title.ToString().ToUpper();
		Columns[0]->AddSlot().AutoHeight()[Line(Words, TEXT("page"), true, FOnClicked::CreateSP(this, &SDIShopBook::OnBoardPage, P.Id))];
		Columns[0]->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[RuleLine(1.f)];
		++ContentsCount;
		InCol += 2;
	}
	for (const DeadIronShop::Chapter& Ch : Book)
	{
		const int32 Takes = 2 + int32(Ch.Sections.size());
		if (Col < 2 && InCol > 0 && InCol + Takes > (NumLines + 2) / 3 + 2)
		{
			++Col;
			InCol = 0;
		}
		InCol += Takes;
		const DeadIronShop::EAisle A = Ch.Aisle;
		const FString Kind = S(Ch.Kind);
		Columns[Col]->AddSlot().AutoHeight().Padding(0.f, InCol == Takes ? 0.f : 10.f, 0.f, 0.f)
		[Line(S(Ch.Name).ToUpper(), FString::FromInt(Ch.Page), true, FOnClicked::CreateSP(this, &SDIShopBook::OnSection, A, Kind, FString()))];
		Columns[Col]->AddSlot().AutoHeight()[RuleLine(1.f)];
		++ContentsCount;
		for (const DeadIronShop::Section& Sec : Ch.Sections)
		{
			Columns[Col]->AddSlot().AutoHeight()
			[Line(S(Sec.Name), FString::FromInt(Sec.Page), false, Sec.Kind.empty() ? FOnClicked::CreateSP(this, &SDIShopBook::OnSection, A, Kind, S(Sec.Id))
				: FOnClicked::CreateSP(this, &SDIShopBook::OnSection, DeadIronShop::EAisle::Upgrades, S(Sec.Kind), FString()))];
			++ContentsCount;
		}
	}
	ListBox->AddSlot().AutoHeight()
	[
		SNew(STextBlock)
		.Text(FText::FromString(TEXT("Every part of every vehicle, the kit and the supplies. Pick a chapter or a section to open the book there, or look a name or a part number up in the index box above.")))
		.Font(Font(10)).ColorAndOpacity(Faint).AutoWrapText(true)
	];
	ListBox->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)[Columns[0]]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(22.f, 0.f)[Columns[1]]
		+ SHorizontalBox::Slot().FillWidth(1.f)[Columns[2]]
	];
}

// The vehicles' order sheet: every vehicle the truck sim drives, the trailer and the engine crane. A truck
// has a button for each condition she can be ordered in (UDIShopSubsystem::TradeRules().Conditions: new,
// rough runner, won't run, wreck), each with its price (the first truck is free in any of them). The host
// stands her out by the truck bay (UDIShopHands::OrderVehicle, UDIShedSubsystem::HostOrderIn).
void SDIShopBook::BuildVehicles()
{
	VehicleCount = 0;
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(World());
	const UDIShopSubsystem* Shop = Sub();
	const int32 Purse = Shop ? Shop->Purse() : 0;
	const std::vector<DeadIronShop::VehicleCondition>& Conditions = UDIShopSubsystem::TradeRules().Conditions;
	ListBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(TEXT("What you order is brought to the yard and stands out by the truck bay. Your first truck is free in any condition; after that the purse pays, and contracts fill the purse. Pick the condition it comes in:")))
		.Font(Font(10)).ColorAndOpacity(Faint).AutoWrapText(true)
	];
	for (const DeadIronShop::VehicleCondition& In : Conditions)
		ListBox->AddSlot().AutoHeight().Padding(12.f, 0.f, 0.f, 1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(120.f)[SNew(STextBlock).Text(FText::FromString(S(In.Name))).Font(Font(10, true)).ColorAndOpacity(Ink)]]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(S(In.About))).Font(Font(10)).ColorAndOpacity(Faint).AutoWrapText(true)]
		];
	ListBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Rule)]];
	if (!Shed)
	{
		ListBox->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("No vehicles are listed here."))).Font(Font(10)).ColorAndOpacity(Faint)];
		return;
	}
	// (Every button the same black with paper lettering: in 0.5.0 the three after New were a grey that
	// read as greyed out. One the purse can't cover is disabled, and Slate dims it.)
	VehicleButtons.Reset();
	auto Order = [this](const FString& Label, bool bCan, FName Kind, const FString& Condition)
	{
		VehicleButtons.Add({Kind.ToString().ToLower(), Condition, bCan});
		return SNew(SButton)
			.IsEnabled(bCan)
			.ButtonStyle(&DIBoardPages::ButtonStyle(true))
			.ContentPadding(FMargin(10.f, 3.f))
			.OnClicked(this, &SDIShopBook::OnVehicle, Kind.ToString().ToLower(), Condition)
			[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(10, true)).ColorAndOpacity(Paper)];
	};
	auto Priced = [](const FString& Name, int32 Price) { return Price <= 0 ? Name + TEXT("   free") : Name + TEXT("   ") + Money(Price); };
	for (const DeadIronShed::Offer& O : Shed->Offers())
	{
		const FName Kind(UTF8_TO_TCHAR(O.Kind.c_str()));
		const bool bTruck = !O.bCrane && !O.bTrailer;
		const FString What = O.bCrane ? TEXT("For the shed") : O.bTrailer ? TEXT("Trailer") : TEXT("Truck");
		TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		if (bTruck)
		{
			bool bFirst = true;
			for (const DeadIronShop::VehicleCondition& In : Conditions)
			{
				const FName Id(UTF8_TO_TCHAR(In.Id.c_str()));
				const int32 Price = Shed->PriceIn(Kind, Id);
				Buttons->AddSlot().AutoWidth().Padding(bFirst ? 0.f : 6.f, 0.f, 0.f, 0.f)[Order(Priced(S(In.Name), Price), Price <= Purse, Kind, S(In.Id))];
				bFirst = false;
			}
		}
		else
		{
			const int32 Price = Shed->PriceIn(Kind, FName());
			Buttons->AddSlot().AutoWidth()[Order(Priced(TEXT("Order"), Price), Price <= Purse, Kind, FString(TEXT("new")))];
		}
		ListBox->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[SNew(STextBlock).Text(FText::FromString(S(O.Name).ToUpper())).Font(Font(11, true)).ColorAndOpacity(Ink)];
		ListBox->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(What + TEXT(". ") + S(O.About))).Font(Font(9)).ColorAndOpacity(Faint).AutoWrapText(true)];
		ListBox->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 4.f)[Buttons];
		ListBox->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Rule)]];
		++VehicleCount;
	}
}

void SDIShopBook::RebuildList()
{
	if (!ListBox.IsValid()) return;
	ListBox->ClearChildren();
	if (FootBox.IsValid()) FootBox->ClearChildren();
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	if (bContents)
	{
		RowCount = 0;
		ShownCount = 0;
		SheetStart.Reset();
		if (Heading.IsValid()) Heading->SetText(FText::FromString(TEXT("CONTENTS")));
		if (Folio.IsValid()) Folio->SetText(FText::FromString(TEXT("PAGE 1")));
		BuildContents();
		if (FootBox.IsValid())
			FootBox->AddSlot().FillWidth(1.f)
			[SNew(STextBlock).Text(FText::FromString(TEXT("Page Down, or the pad's right shoulder, turns a page of the list."))).Font(Font(9)).ColorAndOpacity(Faint)];
		return;
	}
	if (bVehicles)
	{
		RowCount = 0;
		ShownCount = 0;
		PageShown = 0;
		SheetStart.Reset();
		if (Heading.IsValid()) Heading->SetText(FText::FromString(TEXT("VEHICLES")));
		if (Folio.IsValid()) Folio->SetText(FText::FromString(TEXT("ORDER SHEET")));
		BuildVehicles();
		return;
	}
	const std::vector<const DeadIronShop::Item*> List = C.List(Filter);
	RowCount = int32(List.size());
	const bool bLookup = !Filter.Search.empty();
	const bool bPrinted = !bLookup && Filter.Sort == DeadIronShop::ESort::Shop;
	// The sheets. In the book's own order: every chapter starts a new page, her sections follow down it
	// under a heading that takes a line (as Catalogue::Contents counts its pages). Otherwise so many lines each.
	auto NewChapter = [&](int32 K) { return K == 0 || List[K]->Aisle != List[K - 1]->Aisle || List[K]->Kind != List[K - 1]->Kind; };
	auto NewSection = [&](int32 K) { return NewChapter(K) || List[K]->Group != List[K - 1]->Group; };
	SheetStart.Reset();
	TArray<int32> InChapter;
	{
		std::vector<int> PageInChapter;
		for (const int K : DeadIronShop::Catalogue::Sheets(List, bPrinted, LinesPerPage, &PageInChapter)) SheetStart.Add(K);
		for (const int P : PageInChapter) InChapter.Add(P);
	}
	Sheet = FMath::Clamp(Sheet, 0, FMath::Max(0, SheetStart.Num() - 1));
	const int32 From = SheetStart.Num() > 0 ? SheetStart[Sheet] : 0;
	const int32 To = SheetStart.IsValidIndex(Sheet + 1) ? SheetStart[Sheet + 1] : RowCount;
	ShownCount = To - From;

	// The page's heading: whose chapter this sheet is.
	FString Title = bLookup ? FString::Printf(TEXT("INDEX: \"%s\""), *S(Filter.Search)) : S(DeadIronShop::AisleName(Filter.Aisle)).ToUpper();
	const DeadIronShop::Item* Top = RowCount > 0 ? List[From] : nullptr;
	if (bPrinted && Top && Top->Aisle == DeadIronShop::EAisle::Parts) Title = S(Top->KindName).ToUpper();
	if (bPrinted && Top && Top->Aisle == DeadIronShop::EAisle::Upgrades) Title = (TEXT("Upgrades for the ") + S(Top->KindName)).ToUpper();
	if (Heading.IsValid()) Heading->SetText(FText::FromString(Title));
	// The folio: the page the contents give when the sheet is as printed (a whole chapter, or one of her
	// sections by itself), else which sheet of the lookup this is.
	int32 Page = 0;
	if (bPrinted && Top && Filter.Side < 0 && !Filter.bSoldOnly && Filter.Groups.size() <= 1)
	{
		const std::string Kind = Top->Aisle == DeadIronShop::EAisle::Parts || Top->Aisle == DeadIronShop::EAisle::Upgrades ? Top->Kind : std::string();
		const int32 Base = C.PageOf(Top->Aisle, Kind, Filter.Groups.empty() ? std::string() : Filter.Groups.front(), LinesPerPage);
		if (Base > 0) Page = Base + InChapter[Sheet];
	}
	PageShown = Page;
	const FString FolioWords = RowCount == 0 ? FString() : Page > 0 ? FString::Printf(TEXT("PAGE %d"), Page) : FString::Printf(TEXT("SHEET %d OF %d"), Sheet + 1, SheetStart.Num());
	if (Folio.IsValid()) Folio->SetText(FText::FromString(FolioWords));

	if (RowCount == 0)
	{
		ListBox->AddSlot().AutoHeight().Padding(0.f, 12.f)[SNew(STextBlock).Text(FText::FromString(TEXT("Nothing in the book by that."))).Font(Font(10)).ColorAndOpacity(Faint)];
	}
	else
	{
		// The table's head, as a parts list is printed.
		auto Cell = [](const FString& T, float Width, bool bBold, const FLinearColor& Colour, bool bRight = false)
		{
			return SNew(SBox).WidthOverride(Width).HAlign(bRight ? HAlign_Right : HAlign_Left)
				[SNew(STextBlock).Text(FText::FromString(T)).Font(Font(9, bBold)).ColorAndOpacity(Colour)];
		};
		// (Several vehicles on one sheet: each line says whose it is.)
		const bool bWhose = bLookup || ((Filter.Aisle == DeadIronShop::EAisle::Parts || Filter.Aisle == DeadIronShop::EAisle::Upgrades) && Filter.Kinds.size() != 1 && !bPrinted);
		ListBox->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Cell(TEXT("PART No."), 70.f, true, Faint)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(TEXT("DESCRIPTION"))).Font(Font(9, true)).ColorAndOpacity(Faint)]
			+ SHorizontalBox::Slot().AutoWidth()[Cell(bWhose ? TEXT("FITS") : TEXT("PACK"), 150.f, true, Faint)]
			+ SHorizontalBox::Slot().AutoWidth()[Cell(TEXT("WEIGHT"), 70.f, true, Faint, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Cell(TEXT("PRICE"), 80.f, true, Faint, true)]
		];
		ListBox->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 2.f)[RuleLine(1.f)];
		const std::vector<DeadIronShop::Group> Names = C.Groups(Top->Aisle);
		for (int32 K = From; K < To; ++K)
		{
			const DeadIronShop::Item* I = List[K];
			if (bPrinted && I->Aisle != DeadIronShop::EAisle::Consumables && (K == From || NewSection(K)))
			{
				// Her section's heading, in capitals over a rule.
				FString Name = S(I->Group);
				for (const DeadIronShop::Group& G : Names)
					if (G.Id == I->Group) Name = S(G.Name);
				ListBox->AddSlot().AutoHeight().Padding(0.f, K == From ? 0.f : 3.f, 0.f, 0.f)
				[SNew(STextBlock).Text(FText::FromString(Name.ToUpper() + (K != From || NewSection(K) ? TEXT("") : TEXT(", continued")))).Font(Font(9, true)).ColorAndOpacity(Ink)];
			}
			const FString Sku = S(I->Sku);
			const FString Kg = I->Kg >= 10.0 ? FString::Printf(TEXT("%.0f kg"), I->Kg) : FString::Printf(TEXT("%.1f kg"), I->Kg);
			ListBox->AddSlot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor_Lambda([this, Sku]() -> FSlateColor { return FSlateColor(PickedSku == Sku ? Tab : Paper); })
				.Padding(0.f)
				[
					SNew(SButton)
					.ButtonStyle(FCoreStyle::Get(), "NoBorder")
					.ContentPadding(FMargin(0.f, 2.f))
					.OnClicked(this, &SDIShopBook::OnPick, Sku)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Cell(S(I->Number), 70.f, false, Faint)]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(S(I->Name))).Font(Font(10, true)).ColorAndOpacity(Ink)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Cell(bWhose ? S(I->KindName) : S(I->Pack), 150.f, false, Ink)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Cell(Kg, 70.f, false, Ink, true)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Cell(I->bSold ? Money(C.Price(*I)) : FString(TEXT("not yet")), 80.f, I->bSold, I->bSold ? Ink : Faint, true)]
					]
				]
			];
		}
	}
	// The foot: turn back, how much of the list this is, turn on.
	if (FootBox.IsValid())
	{
		const bool bBack = Sheet > 0, bOn = Sheet + 1 < SheetStart.Num();
		FootBox->AddSlot().AutoWidth()
		[SNew(SBox).Visibility(bBack ? EVisibility::Visible : EVisibility::Hidden)[Chip(TEXT("< Previous page"), true, FOnClicked::CreateSP(this, &SDIShopBook::OnTurn, -1), 10)]];
		FootBox->AddSlot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(RowCount == 0 ? FString() : FString::Printf(TEXT("Lines %d to %d of %d      %s"), From + 1, To, RowCount, *FolioWords)))
			.Font(Font(9)).ColorAndOpacity(Faint)
		];
		FootBox->AddSlot().AutoWidth()
		[SNew(SBox).Visibility(bOn ? EVisibility::Visible : EVisibility::Hidden)[Chip(TEXT("Next page >"), true, FOnClicked::CreateSP(this, &SDIShopBook::OnTurn, 1), 10)]];
	}
}

void SDIShopBook::RebuildDetail()
{
	if (!DetailBox.IsValid()) return;
	DetailBox->ClearChildren();
	DetailCount = 0;
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	const DeadIronShop::Item* I = Picked();
	if (!I)
	{
		DetailBox->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Pick a line of the parts list to see its plate here, with what it weighs, what holds it on and what it costs. What you order is laid on the delivery spot in the shed.")))
			.Font(Font(10)).ColorAndOpacity(Faint).AutoWrapText(true)
		];
		return;
	}
	const UDIShopSubsystem* Shop = Sub();
	const int32 Purse = Shop ? Shop->Purse() : 0;
	const bool bPart = I->Aisle == DeadIronShop::EAisle::Parts;
	if (!bPart) PickedGrade = DeadIronShop::EGrade::New;
	const int32 Price = C.Price(*I, PickedGrade);
	const int32 Has = Shop ? Shop->StockNow(*I, PickedGrade) : DeadIronShop::Plenty;
	const int32 Today = Shop ? Shop->Day() : 0;
	FString CantWhy;
	bool bDeliver = UDIShopSubsystem::CanDeliver(*I, &CantWhy);
	// (V6) A vehicle upgrade comes on sale with its contract tier (Docs/VehicleUpgrades.md "Balance and paths").
	if (bDeliver)
	{
		const UDIContractSubsystem* Con = Shop ? UDIContractSubsystem::Get(Shop) : nullptr;
		const FString TierWhy = S(DeadIronShop::TierWhy(*I, Con ? Con->TierOpen() : 1));
		if (!TierWhy.IsEmpty())
		{
			bDeliver = false;
			CantWhy = TierWhy;
		}
	}

	// Its name and number, and its price.
	DetailBox->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(S(I->Name))).Font(Font(14, true)).ColorAndOpacity(Ink).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("Fig. %s   %s"), *S(I->Number), *S(I->KindName.empty() ? std::string(DeadIronShop::AisleName(I->Aisle)) : I->KindName)))).Font(Font(9)).ColorAndOpacity(Faint)]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[SNew(STextBlock).Text(FText::FromString(I->bSold ? Money(Price) : FString(TEXT("Not sold yet")))).Font(Font(14, true)).ColorAndOpacity(I->bSold ? Ink : Faint)]
	];

	// The picture's buttons, the place it is for, and the order button.
	TSharedRef<SWrapBox> Buttons = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
	// (A part, or an upgrade fitted to the vehicle its line is for.)
	if (I->Aisle == DeadIronShop::EAisle::Parts || I->Aisle == DeadIronShop::EAisle::Upgrades)
	{
		Buttons->AddSlot()[Chip(TEXT("By itself"), !bOnHer, FOnClicked::CreateSP(this, &SDIShopBook::OnOnHer))];
		Buttons->AddSlot()[Chip(TEXT("On the vehicle"), bOnHer, FOnClicked::CreateSP(this, &SDIShopBook::OnOnHer))];
	}
	const ADIShopPreview* P = Picture.IsValid() ? Picture->Preview.Get() : nullptr;
	Buttons->AddSlot()[Chip(!P || P->IsTurning() ? TEXT("Stop turning") : TEXT("Turn it"), false, FOnClicked::CreateSP(this, &SDIShopBook::OnSpin))];
	Buttons->AddSlot()[Chip(TEXT("Start view"), false, FOnClicked::CreateSP(this, &SDIShopBook::OnResetView))];
	DetailBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Buttons];
	if (I->Places.size() > 1)
	{
		// (A road wheel is one line for every corner: which one this is for. "On the vehicle" shows it.)
		TSharedRef<SWrapBox> Places = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		Places->AddSlot().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(TEXT("For place  "))).Font(Font(9, true)).ColorAndOpacity(Faint)];
		int32 N = 0;
		for (const std::string& Pl : I->Places)
			Places->AddSlot()[Chip(FString::FromInt(++N), PickedPlace == S(Pl), FOnClicked::CreateSP(this, &SDIShopBook::OnPlace, S(Pl)))];
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Places];
	}
	if (bPart && I->bSold)
	{
		// New from the makers, reconditioned, or used from Mr Hughes's yard: each with its price and
		// whether there is one today.
		TSharedRef<SWrapBox> Grades = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		Grades->AddSlot().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(TEXT("Comes  "))).Font(Font(9, true)).ColorAndOpacity(Faint)];
		for (const DeadIronShop::EGrade G : {DeadIronShop::EGrade::New, DeadIronShop::EGrade::Recon, DeadIronShop::EGrade::Used})
		{
			const int32 N = Shop ? Shop->StockNow(*I, G) : (G == DeadIronShop::EGrade::New ? DeadIronShop::Plenty : 0);
			const FString In = N >= DeadIronShop::Plenty ? FString() : N == 0 ? FString(TEXT(", none today")) : FString::Printf(TEXT(", %d today"), N);
			Grades->AddSlot()[Chip(FString::Printf(TEXT("%s %s%s"), *S(DeadIronShop::GradeName(G)), *Money(C.Price(*I, G)), *In), PickedGrade == G, FOnClicked::CreateSP(this, &SDIShopBook::OnGrade, G))];
		}
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Grades];
	}
	// (Game loop L3) A big part the makers haven't got: refused, and the order offered (Docs/RestoreOrBreak.md).
	if (I->bSold && bDeliver && Has <= 0 && Shop && PickedGrade == DeadIronShop::EGrade::New && Shop->CanOrderIn(*I))
	{
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("The makers have none in: %s. It can be ordered in and comes on the van in %s."), *S(I->Supply), *S(DeadIronLoop::DaysWords(I->OrderDays)))))
			.Font(Font(10, true)).ColorAndOpacity(DIBoardPages::Bad).AutoWrapText(true)
		];
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f).HAlign(HAlign_Left)
		[
			SNew(SButton)
			.ButtonStyle(&DIBoardPages::ButtonStyle(true))
			.ContentPadding(FMargin(10.f, 3.f))
			.OnClicked(this, &SDIShopBook::OnAddToOrder)
			[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("Order it in   %s"), *Money(Price)))).Font(Font(10, true)).ColorAndOpacity(Paper)]
		];
	}
	else if (I->bSold && bDeliver && Has <= 0)
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(PickedGrade == DeadIronShop::EGrade::New ? TEXT("The makers are out of these today. They'll have them tomorrow.") : TEXT("Mr Hughes has none of these today. His yard changes every day.")))
			.Font(Font(10, true)).ColorAndOpacity(DIBoardPages::Bad).AutoWrapText(true)
		];
	else if (I->bSold && bDeliver)
	{
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f).HAlign(HAlign_Left)
		[
			SNew(SButton)
			.ButtonStyle(&DIBoardPages::ButtonStyle(true))
			.ContentPadding(FMargin(10.f, 3.f))
			.OnClicked(this, &SDIShopBook::OnAdd)
			[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("Add to the order   %s"), *Money(Price)))).Font(Font(10, true)).ColorAndOpacity(Paper)]
		];
		if (Price > Purse)
			DetailBox->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
			[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("The purse has %s: contracts fill it."), *Money(Purse)))).Font(Font(9)).ColorAndOpacity(DIBoardPages::Bad)];
	}
	else
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[SNew(STextBlock).Text(FText::FromString(!I->bSold ? S(I->Why) : CantWhy)).Font(Font(10, true)).ColorAndOpacity(DIBoardPages::Bad).AutoWrapText(true)];

	// Everything the book knows of it: a ruled line each, its label then its words.
	std::vector<std::string> Known = C.Details(*I);
	// What goes on the shelf of supplies: how much of it is there now.
	if (I->bShelf && Shop) Known.insert(Known.begin() + 1, "On the shelf now: " + DeadIronShop::SupplyAmount(I->Shelf, Shop->Supplies().Have(I->Shelf)));
	// A part: how the picked grade arrives, what is wrong with a used one and what puts it right, and
	// what Mr Hughes gives for a good one.
	if (bPart && I->bSold)
	{
		for (std::string& Line : Known)
			if (Line == "Comes: new") Line = std::string("Comes: ") + (PickedGrade == DeadIronShop::EGrade::New ? "new from the makers" : PickedGrade == DeadIronShop::EGrade::Recon ? "reconditioned" : "used, from Mr Hughes's yard");
		std::vector<std::string> More;
		if (PickedGrade != DeadIronShop::EGrade::New && Has > 0)
		{
			const DeadIronWorkshop::PartFinish F = DeadIronShop::Condition(*I, PickedGrade, Today);
			More.push_back("Condition: " + DeadIronShop::Note(F));
			for (const std::string& W : DeadIronShop::Wrong(F)) More.push_back("To put right: " + W + ": " + DeadIronShop::Mends(W));
		}
		// (Game loop L3) What the team holds of it in the yard's stores, and which of its trucks want one.
		if (const UDIStoresSubsystem* Stores = Shop ? UDIStoresSubsystem::Get(Shop) : nullptr)
			for (const std::string& Line : Stores->BookLines(I->Kind, I->Places.empty() ? std::string() : (PickedPlace.IsEmpty() ? I->Places.front() : std::string(TCHAR_TO_UTF8(*PickedPlace)))))
				More.push_back(Line);
		const int32 Sells = DeadIronShop::SellPrice(C, *I, DeadIronWorkshop::PartFinish(), UDIShopSubsystem::TradeRules());
		More.push_back(Sells > 0 ? "Sells for: up to " + DeadIronContracts::Pounds(Sells) + " to Mr Hughes, less for rust, holes, dents and bends" : "Sells for: nothing, Mr Hughes takes it away");
		Known.insert(Known.begin() + 1, More.begin(), More.end());
	}
	for (const std::string& Line : Known)
	{
		FString L = S(Line), Head, Tail;
		if (!L.Split(TEXT(": "), &Head, &Tail)) { Head = FString(); Tail = L; }
		DetailBox->AddSlot().AutoHeight().Padding(0.f, DetailCount == 0 ? 10.f : 0.f, 0.f, 0.f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Paper)
			.Padding(FMargin(0.f, 2.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(130.f)[SNew(STextBlock).Text(FText::FromString(Head)).Font(Font(9, true)).ColorAndOpacity(Faint)]]
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(Tail)).Font(Font(9)).ColorAndOpacity(Ink).AutoWrapText(true)]
			]
		];
		DetailBox->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Rule)]];
		++DetailCount;
	}
}

void SDIShopBook::RebuildSlip()
{
	if (!SlipBox.IsValid() || !SlipFoot.IsValid()) return;
	SlipBox->ClearChildren();
	SlipFoot->ClearChildren();
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	const UDIShopSubsystem* Shop = Sub();
	const int32 Purse = Shop ? Shop->Purse() : 0;
	const int32 Total = BasketTotal();
	for (int32 K = 0; K < Lines.Num(); ++K)
	{
		const FDIShopLine& L = Lines[K];
		const DeadIronShop::Item* I = C.Find(U8(L.Sku));
		if (!I) continue;
		FString Name = S(I->Name);
		if (!I->KindName.empty()) Name += TEXT(", ") + S(I->KindName);
		if (L.Grade != 0) Name += L.Grade == 1 ? TEXT(", reconditioned") : TEXT(", used");
		if (L.bToOrder) Name += FString::Printf(TEXT(", ordered in (%s)"), *S(DeadIronLoop::DaysWords(I->OrderDays)));
		if (I->Places.size() > 1)
			for (int32 N = 0; N < int32(I->Places.size()); ++N)
				if (S(I->Places[N]) == L.Place) Name += FString::Printf(TEXT(", place %d"), N + 1);
		// Two lines a row in the narrow slip: count, name and price, then the part number and "One fewer".
		SlipBox->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SBox).WidthOverride(34.f)[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d x"), L.Count))).Font(Font(10, true)).ColorAndOpacity(Ink)]]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top)[SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(10)).ColorAndOpacity(Ink).AutoWrapText(true)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(6.f, 0.f, 0.f, 0.f)[SNew(STextBlock).Text(FText::FromString(Money(C.Price(*I, DeadIronShop::EGrade(L.Grade)) * L.Count))).Font(Font(10, true)).ColorAndOpacity(Ink)]
		];
		SlipBox->AddSlot().AutoHeight().Padding(34.f, 1.f, 0.f, 3.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(S(I->Number))).Font(Font(9)).ColorAndOpacity(Faint)]
			+ SHorizontalBox::Slot().AutoWidth()[Chip(TEXT("One fewer"), false, FOnClicked::CreateSP(this, &SDIShopBook::OnRemove, K), 9)]
		];
		SlipBox->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Rule)]];
	}
	const bool bCan = Lines.Num() > 0 && Total <= Purse;
	FString Sum = Lines.Num() == 0 ? FString(TEXT("The order slip is empty: pick something and add it."))
		: Total <= Purse ? FString::Printf(TEXT("The order comes to %s."), *Money(Total))
		: FString::Printf(TEXT("The order comes to %s and the purse has %s."), *Money(Total), *Money(Purse));
	SlipFoot->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SNew(STextBlock).Text(FText::FromString(Sum)).Font(Font(11, true)).ColorAndOpacity(Lines.Num() > 0 && !bCan ? DIBoardPages::Bad : Ink).AutoWrapText(true)];
	SlipFoot->AddSlot().AutoHeight()
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.IsEnabled(bCan)
			.ButtonStyle(&DIBoardPages::ButtonStyle(true))
			.ContentPadding(FMargin(10.f, 3.f))
			.OnClicked(this, &SDIShopBook::OnOrder)
			[SNew(STextBlock).Text(FText::FromString(TEXT("Telephone the order"))).Font(Font(10, true)).ColorAndOpacity(Paper)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.ButtonStyle(&DIBoardPages::ButtonStyle(false))
			.ContentPadding(FMargin(10.f, 3.f))
			.ToolTipText(FText::FromString(TEXT("Anything delivered that still lies by the delivery spot as it came goes back, for all it cost.")))
			.OnClicked(this, &SDIShopBook::OnSendBack)
			[SNew(STextBlock).Text(FText::FromString(TEXT("Send back what's unused"))).Font(Font(10, true)).ColorAndOpacity(Ink)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.ButtonStyle(&DIBoardPages::ButtonStyle(false))
			.ContentPadding(FMargin(10.f, 3.f))
			.ToolTipText(FText::FromString(TEXT("Mr Hughes buys the loose parts lying by the delivery spot. The first press gets his offer, the second takes it.")))
			.OnClicked(this, &SDIShopBook::OnSell)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Hands.IsValid() && Hands->OfferStands() ? FString::Printf(TEXT("Sell: take %s for %d"), *Money(Hands->OfferPounds), Hands->OfferCount) : FString(TEXT("Sell parts on the delivery spot"))))
				.Font(Font(10, true)).ColorAndOpacity(Ink)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.ButtonStyle(&DIBoardPages::ButtonStyle(false))
			.ContentPadding(FMargin(10.f, 3.f))
			.OnClicked(this, &SDIShopBook::OnClose)
			[SNew(STextBlock).Text(FText::FromString(TEXT("Close"))).Font(Font(10, true)).ColorAndOpacity(Ink)]
		]
	];
}
