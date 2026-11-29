#include "Shop/SDIShopBook.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Shed/DIBoardPages.h"
#include "Shop/DIShopHands.h"
#include "Shop/DIShopPreview.h"
#include "Sim/Contracts/Contracts.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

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
		.ButtonColorAndOpacity(bOn ? Ink : Tab)
		.ContentPadding(FMargin(9.f, 3.f))
		.OnClicked(Do)
		[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(Size, true)).ColorAndOpacity(bOn ? Paper : Ink)];
}

void SDIShopBook::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	Context = InArgs._Context;
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	// Opens at the first vehicle's parts (the Ranger's).
	Filter.Aisle = DeadIronShop::EAisle::Parts;
	if (!C.Kinds().empty()) Filter.Kind = C.Kinds().front().first;

	// The three sections, as the book's thumb tabs.
	TSharedRef<SHorizontalBox> Aisles = SNew(SHorizontalBox);
	struct FSection { DeadIronShop::EAisle Aisle; const TCHAR* Title; };
	const FSection Sections[] = {
		{DeadIronShop::EAisle::Parts, TEXT("Parts")}, {DeadIronShop::EAisle::Kit, TEXT("Kit and tools")}, {DeadIronShop::EAisle::Consumables, TEXT("Consumables")}};
	for (const FSection& Sec : Sections)
	{
		const DeadIronShop::EAisle A = Sec.Aisle;
		TSharedRef<SButton> B = SNew(SButton)
			.ButtonColorAndOpacity_Lambda([this, A]() -> FSlateColor { return FSlateColor(Filter.Aisle == A ? Paper : Tab); })
			.ContentPadding(FMargin(16.f, 6.f))
			.OnClicked(this, &SDIShopBook::OnAisle, A)
			[SNew(STextBlock).Text(FText::FromString(Sec.Title)).Font(Font(14, true)).ColorAndOpacity(Ink)];
		if (!First.IsValid()) First = B;
		Aisles->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[B];
	}

	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.WidthOverride(1180.f)
		.HeightOverride(820.f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Cover)
			.Padding(16.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(TEXT("THE PARTS BOOK"))).Font(Font(22, true)).ColorAndOpacity(Paper)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([this]() -> FText {
							const UDIShopSubsystem* Shop = Sub();
							return FText::FromString(Shop ? FString::Printf(TEXT("Purse %s"), *Money(Shop->Purse())) : FString());
						})
						.Font(Font(16, true)).ColorAndOpacity(Paper)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[Aisles]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(Paper)
					.Padding(12.f)
					[
						SNew(SHorizontalBox)
						// The left page: what to look through, and the list.
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SBox).WidthOverride(540.f)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()[SAssignNew(FilterBox, SVerticalBox)]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 6.f)
								[
									SAssignNew(SearchBox, SEditableTextBox)
									.HintText(FText::FromString(TEXT("Look up a name or a part number")))
									.Font(Font(12))
									.OnTextChanged(this, &SDIShopBook::OnSearch)
								]
								+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(ListBox, SVerticalBox)]]
							]
						]
						// The right page: the picture, and what the book knows of it.
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(14.f, 0.f, 0.f, 0.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
							[
								SNew(SBox).WidthOverride(544.f).HeightOverride(306.f)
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
										.Text_Lambda([this]() -> FText { return FText::FromString(Picked() ? TEXT("No picture of this one yet") : TEXT("Pick something from the list")); })
										.Font(Font(13)).ColorAndOpacity(Paper)
									]
									+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(8.f, 0.f, 0.f, 6.f)
									[
										SNew(STextBlock)
										.Visibility_Lambda([this]() -> EVisibility {
											const ADIShopPreview* P = Picture.IsValid() ? Picture->Preview.Get() : nullptr;
											return P && P->HasPicture() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
										})
										.Text(FText::FromString(TEXT("Drag to turn   |   wheel to zoom   |   right-click to stop the turntable")))
										.Font(Font(9)).ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f))
									]
								]
							]
							+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 8.f, 0.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(DetailBox, SVerticalBox)]]
						]
					]
				]
				// The order slip.
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(Row)
					.Padding(FMargin(12.f, 8.f))
					[SNew(SBox).MaxDesiredHeight(170.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(SlipBox, SVerticalBox)]]]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[SAssignNew(Said, STextBlock).Font(Font(12, true)).ColorAndOpacity(Paper).AutoWrapText(true)]
			]
		]
	];
	if (const UDIShopHands* H = Hands.Get()) SeenTaken = H->Taken;
	RebuildFilters();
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
	if (InKeyEvent.GetKey() == EKeys::Gamepad_FaceButton_Right) return OnClose();
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

// ---- what the buttons do ----

void SDIShopBook::SetAisle(DeadIronShop::EAisle A)
{
	if (Filter.Aisle == A) return;
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	Filter.Aisle = A;
	Filter.Group.clear();
	Filter.Side = -1;
	Filter.Kind = A == DeadIronShop::EAisle::Parts && !C.Kinds().empty() ? C.Kinds().front().first : std::string();
	RebuildFilters();
	RebuildList();
}

void SDIShopBook::SetKind(const FString& Kind)
{
	Filter.Kind = U8(Kind);
	Filter.Group.clear();
	RebuildFilters();
	RebuildList();
}

void SDIShopBook::SetGroup(const FString& Group)
{
	Filter.Group = U8(Group);
	RebuildFilters();
	RebuildList();
}

void SDIShopBook::SetSide(int32 Side)
{
	Filter.Side = Side;
	RebuildFilters();
	RebuildList();
}

void SDIShopBook::SetSearch(const FString& Words)
{
	Filter.Search = U8(Words);
	RebuildList();
}

void SDIShopBook::SetSort(DeadIronShop::ESort Sort)
{
	Filter.Sort = Sort;
	RebuildFilters();
	RebuildList();
}

bool SDIShopBook::Pick(const FString& Sku)
{
	const DeadIronShop::Item* I = UDIShopSubsystem::Catalogue().Find(U8(Sku));
	if (!I) return false;
	PickedSku = Sku;
	PickedPlace = I->Places.empty() ? FString() : S(I->Places.front());
	PickedGrade = DeadIronShop::EGrade::New;
	if (I->Aisle != DeadIronShop::EAisle::Parts) bOnHer = false;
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

FReply SDIShopBook::OnAisle(DeadIronShop::EAisle A) { SetAisle(A); return FReply::Handled(); }
FReply SDIShopBook::OnKind(FString Kind) { SetKind(Kind); return FReply::Handled(); }
FReply SDIShopBook::OnGroup(FString Group) { SetGroup(Group); return FReply::Handled(); }
FReply SDIShopBook::OnSide(int32 Side) { SetSide(Side); return FReply::Handled(); }
FReply SDIShopBook::OnSort() { SetSort(DeadIronShop::ESort((int32(Filter.Sort) + 1) % 4)); return FReply::Handled(); }
FReply SDIShopBook::OnSoldOnly()
{
	Filter.bSoldOnly = !Filter.bSoldOnly;
	RebuildFilters();
	RebuildList();
	return FReply::Handled();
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

void SDIShopBook::RebuildFilters()
{
	if (!FilterBox.IsValid()) return;
	FilterBox->ClearChildren();
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	auto Label = [](const TCHAR* T) { return SNew(SBox).WidthOverride(64.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(T)).Font(Font(10, true)).ColorAndOpacity(Faint)]; };
	if (Filter.Aisle == DeadIronShop::EAisle::Parts)
	{
		// Which vehicle.
		TSharedRef<SWrapBox> Kinds = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		Kinds->AddSlot()[Chip(TEXT("All"), Filter.Kind.empty(), FOnClicked::CreateSP(this, &SDIShopBook::OnKind, FString()))];
		for (const std::pair<std::string, std::string>& K : C.Kinds())
			Kinds->AddSlot()[Chip(S(K.second), Filter.Kind == K.first, FOnClicked::CreateSP(this, &SDIShopBook::OnKind, S(K.first)))];
		FilterBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Label(TEXT("FITS"))] + SHorizontalBox::Slot().FillWidth(1.f)[Kinds]];
	}
	// Which group of the section.
	const std::vector<DeadIronShop::Group> Groups = C.Groups(Filter.Aisle, Filter.Kind);
	if (Groups.size() > 1)
	{
		TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		Box->AddSlot()[Chip(TEXT("All"), Filter.Group.empty(), FOnClicked::CreateSP(this, &SDIShopBook::OnGroup, FString()))];
		for (const DeadIronShop::Group& G : Groups)
			Box->AddSlot()[Chip(FString::Printf(TEXT("%s %d"), *S(G.Name), G.Count), Filter.Group == G.Id, FOnClicked::CreateSP(this, &SDIShopBook::OnGroup, S(G.Id)))];
		FilterBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Label(TEXT("GROUP"))] + SHorizontalBox::Slot().FillWidth(1.f)[Box]];
	}
	// Her side, the order of the list, and only what can be bought.
	TSharedRef<SWrapBox> Last = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
	if (Filter.Aisle == DeadIronShop::EAisle::Parts)
	{
		Last->AddSlot()[Chip(TEXT("Either side"), Filter.Side < 0, FOnClicked::CreateSP(this, &SDIShopBook::OnSide, -1))];
		Last->AddSlot()[Chip(TEXT("Her left"), Filter.Side == 0, FOnClicked::CreateSP(this, &SDIShopBook::OnSide, 0))];
		Last->AddSlot()[Chip(TEXT("Her right"), Filter.Side == 1, FOnClicked::CreateSP(this, &SDIShopBook::OnSide, 1))];
	}
	Last->AddSlot()[Chip(SortWords(Filter.Sort), false, FOnClicked::CreateSP(this, &SDIShopBook::OnSort))];
	Last->AddSlot()[Chip(Filter.bSoldOnly ? TEXT("Only what's sold") : TEXT("Everything listed"), Filter.bSoldOnly, FOnClicked::CreateSP(this, &SDIShopBook::OnSoldOnly))];
	FilterBox->AddSlot().AutoHeight()[SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Label(TEXT("SHOW"))] + SHorizontalBox::Slot().FillWidth(1.f)[Last]];
}

void SDIShopBook::RebuildList()
{
	if (!ListBox.IsValid()) return;
	ListBox->ClearChildren();
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	const std::vector<const DeadIronShop::Item*> List = C.List(Filter);
	RowCount = int32(List.size());
	if (RowCount == 0)
	{
		ListBox->AddSlot().AutoHeight().Padding(0.f, 12.f)[SNew(STextBlock).Text(FText::FromString(TEXT("Nothing in the book by that."))).Font(Font(12)).ColorAndOpacity(Faint)];
		return;
	}
	// (Looking something up goes through the whole book, so each row says whose it is.)
	const bool bAllKinds = (Filter.Aisle == DeadIronShop::EAisle::Parts && Filter.Kind.empty()) || !Filter.Search.empty();
	for (const DeadIronShop::Item* I : List)
	{
		const FString Sku = S(I->Sku);
		FString Name = S(I->Name);
		if (bAllKinds && !I->KindName.empty()) Name += TEXT("   ") + S(I->KindName);
		else if (!I->Pack.empty()) Name += TEXT("   ") + S(I->Pack);
		ListBox->AddSlot().AutoHeight().Padding(0.f, 1.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity_Lambda([this, Sku]() -> FSlateColor { return FSlateColor(PickedSku == Sku ? Tab : Row); })
			.ContentPadding(FMargin(8.f, 3.f))
			.OnClicked(this, &SDIShopBook::OnPick, Sku)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(62.f)[SNew(STextBlock).Text(FText::FromString(S(I->Number))).Font(Font(10)).ColorAndOpacity(Faint)]]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(12, true)).ColorAndOpacity(Ink)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(I->bSold ? Money(C.Price(*I)) : FString(TEXT("not yet"))))
					.Font(Font(12, I->bSold)).ColorAndOpacity(I->bSold ? Ink : Faint)
				]
			]
		];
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
			.Text(FText::FromString(TEXT("Every part of every vehicle is in here, with the kit and the supplies. Pick one to see it, what it weighs, what holds it on and what it costs. What you order is laid on the delivery spot in the shed.")))
			.Font(Font(12)).ColorAndOpacity(Faint).AutoWrapText(true)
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
	const bool bDeliver = UDIShopSubsystem::CanDeliver(*I, &CantWhy);

	// Its name and number, and its price.
	DetailBox->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(S(I->Name))).Font(Font(18, true)).ColorAndOpacity(Ink).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("No. %s"), *S(I->Number)))).Font(Font(11)).ColorAndOpacity(Faint)]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[SNew(STextBlock).Text(FText::FromString(I->bSold ? Money(Price) : FString(TEXT("Not sold yet")))).Font(Font(18, true)).ColorAndOpacity(I->bSold ? Ink : Faint)]
	];

	// The picture's buttons, the place it is for, and the order button.
	TSharedRef<SWrapBox> Buttons = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
	if (I->Aisle == DeadIronShop::EAisle::Parts)
	{
		Buttons->AddSlot()[Chip(TEXT("By itself"), !bOnHer, FOnClicked::CreateSP(this, &SDIShopBook::OnOnHer))];
		Buttons->AddSlot()[Chip(TEXT("On her"), bOnHer, FOnClicked::CreateSP(this, &SDIShopBook::OnOnHer))];
	}
	const ADIShopPreview* P = Picture.IsValid() ? Picture->Preview.Get() : nullptr;
	Buttons->AddSlot()[Chip(!P || P->IsTurning() ? TEXT("Stop turning") : TEXT("Turn it"), false, FOnClicked::CreateSP(this, &SDIShopBook::OnSpin))];
	Buttons->AddSlot()[Chip(TEXT("Start view"), false, FOnClicked::CreateSP(this, &SDIShopBook::OnResetView))];
	DetailBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Buttons];
	if (I->Places.size() > 1)
	{
		// (A road wheel is one line for every corner: which one this is for. "On her" shows it.)
		TSharedRef<SWrapBox> Places = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		Places->AddSlot().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(TEXT("For place  "))).Font(Font(11, true)).ColorAndOpacity(Faint)];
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
		Grades->AddSlot().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(TEXT("Comes  "))).Font(Font(11, true)).ColorAndOpacity(Faint)];
		for (const DeadIronShop::EGrade G : {DeadIronShop::EGrade::New, DeadIronShop::EGrade::Recon, DeadIronShop::EGrade::Used})
		{
			const int32 N = Shop ? Shop->StockNow(*I, G) : (G == DeadIronShop::EGrade::New ? DeadIronShop::Plenty : 0);
			const FString In = N >= DeadIronShop::Plenty ? FString() : N == 0 ? FString(TEXT(", none today")) : FString::Printf(TEXT(", %d today"), N);
			Grades->AddSlot()[Chip(FString::Printf(TEXT("%s %s%s"), *S(DeadIronShop::GradeName(G)), *Money(C.Price(*I, G)), *In), PickedGrade == G, FOnClicked::CreateSP(this, &SDIShopBook::OnGrade, G))];
		}
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Grades];
	}
	if (I->bSold && bDeliver && Has <= 0)
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(PickedGrade == DeadIronShop::EGrade::New ? TEXT("The makers are out of these today. They'll have them tomorrow.") : TEXT("Mr Hughes has none of these today. His yard changes every day.")))
			.Font(Font(12, true)).ColorAndOpacity(DIBoardPages::Bad).AutoWrapText(true)
		];
	else if (I->bSold && bDeliver)
	{
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f).HAlign(HAlign_Left)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(Ink)
			.ContentPadding(FMargin(14.f, 6.f))
			.OnClicked(this, &SDIShopBook::OnAdd)
			[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("Add to the order   %s"), *Money(Price)))).Font(Font(13, true)).ColorAndOpacity(Paper)]
		];
		if (Price > Purse)
			DetailBox->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
			[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("The purse has %s: contracts fill it."), *Money(Purse)))).Font(Font(11)).ColorAndOpacity(DIBoardPages::Bad)];
	}
	else
		DetailBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[SNew(STextBlock).Text(FText::FromString(!I->bSold ? S(I->Why) : CantWhy)).Font(Font(12, true)).ColorAndOpacity(DIBoardPages::Bad).AutoWrapText(true)];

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
			.BorderBackgroundColor(DetailCount % 2 == 0 ? Row : Paper)
			.Padding(FMargin(8.f, 3.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(150.f)[SNew(STextBlock).Text(FText::FromString(Head)).Font(Font(11, true)).ColorAndOpacity(Faint)]]
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(Tail)).Font(Font(11)).ColorAndOpacity(Ink).AutoWrapText(true)]
			]
		];
		++DetailCount;
	}
}

void SDIShopBook::RebuildSlip()
{
	if (!SlipBox.IsValid()) return;
	SlipBox->ClearChildren();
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
		if (I->Places.size() > 1)
			for (int32 N = 0; N < int32(I->Places.size()); ++N)
				if (S(I->Places[N]) == L.Place) Name += FString::Printf(TEXT(", place %d"), N + 1);
		SlipBox->AddSlot().AutoHeight().Padding(0.f, 1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(40.f)[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d x"), L.Count))).Font(Font(12, true)).ColorAndOpacity(Ink)]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(70.f)[SNew(STextBlock).Text(FText::FromString(S(I->Number))).Font(Font(10)).ColorAndOpacity(Faint)]]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(12)).ColorAndOpacity(Ink)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[SNew(STextBlock).Text(FText::FromString(Money(C.Price(*I, DeadIronShop::EGrade(L.Grade)) * L.Count))).Font(Font(12, true)).ColorAndOpacity(Ink)]
			+ SHorizontalBox::Slot().AutoWidth()[Chip(TEXT("One fewer"), false, FOnClicked::CreateSP(this, &SDIShopBook::OnRemove, K), 10)]
		];
	}
	const bool bCan = Lines.Num() > 0 && Total <= Purse;
	FString Sum = Lines.Num() == 0 ? FString(TEXT("The order slip is empty: pick something and add it."))
		: Total <= Purse ? FString::Printf(TEXT("The order comes to %s."), *Money(Total))
		: FString::Printf(TEXT("The order comes to %s and the purse has %s."), *Money(Total), *Money(Purse));
	SlipBox->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Sum)).Font(Font(13, true)).ColorAndOpacity(Lines.Num() > 0 && !bCan ? DIBoardPages::Bad : Ink)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
		[
			SNew(SButton)
			.IsEnabled(bCan)
			.ButtonColorAndOpacity(Ink)
			.ContentPadding(FMargin(14.f, 6.f))
			.OnClicked(this, &SDIShopBook::OnOrder)
			[SNew(STextBlock).Text(FText::FromString(TEXT("Telephone the order"))).Font(Font(13, true)).ColorAndOpacity(Paper)]
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(Tab)
			.ContentPadding(FMargin(14.f, 6.f))
			.ToolTipText(FText::FromString(TEXT("Anything delivered that still lies by the delivery spot as it came goes back, for all it cost.")))
			.OnClicked(this, &SDIShopBook::OnSendBack)
			[SNew(STextBlock).Text(FText::FromString(TEXT("Send back what's unused"))).Font(Font(13, true)).ColorAndOpacity(Ink)]
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(Tab)
			.ContentPadding(FMargin(14.f, 6.f))
			.ToolTipText(FText::FromString(TEXT("Mr Hughes buys the loose parts lying by the delivery spot. The first press gets his offer, the second takes it.")))
			.OnClicked(this, &SDIShopBook::OnSell)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Hands.IsValid() && Hands->OfferStands() ? FString::Printf(TEXT("Sell: take %s for %d"), *Money(Hands->OfferPounds), Hands->OfferCount) : FString(TEXT("Sell parts on the delivery spot"))))
				.Font(Font(13, true)).ColorAndOpacity(Ink)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(Tab)
			.ContentPadding(FMargin(14.f, 6.f))
			.OnClicked(this, &SDIShopBook::OnClose)
			[SNew(STextBlock).Text(FText::FromString(TEXT("Close"))).Font(Font(13, true)).ColorAndOpacity(Ink)]
		]
	];
}
