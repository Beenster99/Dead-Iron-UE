#include "Shop/SDIShopRadioPage.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Radio/DIRadioHands.h"
#include "Shed/DIBoardPages.h"
#include "Shop/DIShopRadio.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Loop/Scarcity.h"
#include "Sim/Shop/Trade.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
FString RS(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
FString RMoney(int32 Pounds) { return RS(DeadIronContracts::Pounds(Pounds)); }
} // namespace

UDIShopRadio* SDIShopRadioPage::Radio() const
{
	const UDIRadioHands* H = Hands.Get();
	return H ? UDIShopRadio::Of(Cast<APlayerController>(H->GetOwner())) : nullptr;
}

void SDIShopRadioPage::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	Filter.Aisle = DeadIronShop::EAisle::Parts;
	// (The first kind the book shows: only what the team has discovered is in it, Docs/Discovery.md.)
	{
		const std::vector<std::pair<std::string, std::string>> Shown = UDIShopSubsystem::Catalogue().ShownKinds();
		Filter.Kind = Shown.empty() ? std::string("scout") : Shown.front().first;
	}
	Filter.bSoldOnly = true;
	const int32 Wait = FMath::RoundToInt(float(UDIShopSubsystem::TradeRules().RadioWait / 60.0));
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("Order new parts, kit and supplies over the CB. The purse pays now, and the van leaves them on the shed's delivery spot in about %d minutes. Second-hand parts are ordered at the parts book, where you can see them."), Wait)))
			.Font(DIBoardPages::Font(11)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(ChipBox, SVerticalBox)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SEditableTextBox)
			.HintText(FText::FromString(TEXT("Look up a name or part number")))
			.Font(DIBoardPages::Font(12))
			.OnTextChanged(this, &SDIShopRadioPage::OnSearch)
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()[SAssignNew(ListBox, SVerticalBox)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[SAssignNew(Said, STextBlock).Font(DIBoardPages::Font(12, true)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)]
	];
	RebuildChips();
	RebuildList();
}

void SDIShopRadioPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const UDIRadioHands* H = Hands.Get();
	const UDIShopSubsystem* Shop = H ? UDIShopSubsystem::Get(H) : nullptr;
	// (The purse or the day's stock changed: what can be ordered has.)
	if (Shop && (Shop->Purse() != SeenPurse || Shop->Day() != SeenDay))
	{
		SeenPurse = Shop->Purse();
		SeenDay = Shop->Day();
		RebuildList();
	}
	if (const UDIShopRadio* R = Radio())
	{
		const UWorld* W = R->GetWorld();
		const bool bFresh = W && W->GetTimeSeconds() - R->LastSaidAt < 12.0;
		if (Said.IsValid()) Said->SetText(FText::FromString(bFresh ? R->LastSaid : (Shop ? FString::Printf(TEXT("Purse %s"), *RMoney(Shop->Purse())) : FString())));
	}
}

TSharedRef<SWidget> SDIShopRadioPage::Chip(const FString& Label, bool bOn, FOnClicked Do)
{
	return SNew(SButton)
		.ButtonColorAndOpacity(bOn ? DIBoardPages::Ink : DIBoardPages::Paper)
		.ContentPadding(FMargin(8.f, 3.f))
		.OnClicked(Do)
		[SNew(STextBlock).Text(FText::FromString(Label)).Font(DIBoardPages::Font(11, bOn)).ColorAndOpacity(bOn ? DIBoardPages::Paper : DIBoardPages::Ink)];
}

void SDIShopRadioPage::RebuildChips()
{
	if (!ChipBox.IsValid()) return;
	ChipBox->ClearChildren();
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	TSharedRef<SWrapBox> Aisles = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
	for (const DeadIronShop::EAisle A : {DeadIronShop::EAisle::Parts, DeadIronShop::EAisle::Upgrades, DeadIronShop::EAisle::Kit, DeadIronShop::EAisle::Consumables})
		Aisles->AddSlot()[Chip(RS(DeadIronShop::AisleName(A)), Filter.Aisle == A, FOnClicked::CreateSP(this, &SDIShopRadioPage::OnAisle, A))];
	ChipBox->AddSlot().AutoHeight()[Aisles];
	// (A vehicle's own parts, or the upgrades that fit it.)
	if (Filter.Aisle == DeadIronShop::EAisle::Parts || Filter.Aisle == DeadIronShop::EAisle::Upgrades)
	{
		TSharedRef<SWrapBox> Kinds = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		for (const std::pair<std::string, std::string>& K : C.ShownKinds())
			Kinds->AddSlot()[Chip(RS(K.second), Filter.Kind == K.first, FOnClicked::CreateSP(this, &SDIShopRadioPage::OnKind, RS(K.first)))];
		ChipBox->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Kinds];
	}
}

void SDIShopRadioPage::RebuildList()
{
	if (!ListBox.IsValid()) return;
	ListBox->ClearChildren();
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	const UDIRadioHands* H = Hands.Get();
	const UDIShopSubsystem* Shop = H ? UDIShopSubsystem::Get(H) : nullptr;
	const int32 Purse = Shop ? Shop->Purse() : 0;
	// (Looking something up goes through the whole book, as at the book itself.)
	DeadIronShop::Filter F = Filter;
	if (!F.Search.empty()) F.Kind.clear();
	const std::vector<const DeadIronShop::Item*> Items = C.List(F);
	int32 Rows = 0;
	for (const DeadIronShop::Item* I : Items)
	{
		if (Rows >= MostRows) break;
		++Rows;
		const int32 Price = C.Price(*I);
		const bool bIn = !Shop || Shop->StockNow(*I, DeadIronShop::EGrade::New) > 0;
		// (Game loop L3) A big part the makers haven't got can be ordered in: it comes after its kind's wait.
		const bool bOrderIn = !bIn && Shop && Shop->CanOrderIn(*I);
		const bool bCan = (bIn || bOrderIn) && Price <= Purse;
		FString Name = RS(I->Name);
		if (!I->KindName.empty() && F.Kind.empty()) Name += TEXT(", ") + RS(I->KindName);
		const FString PriceTag = bOrderIn ? FString::Printf(TEXT("%s, to order (%s)"), *RMoney(Price), *RS(DeadIronLoop::DaysWords(I->OrderDays))) : !bIn ? FString(TEXT("out today")) : RMoney(Price);
		ListBox->AddSlot().AutoHeight().Padding(0.f, 1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Name)).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[SNew(STextBlock).Text(FText::FromString(PriceTag)).Font(DIBoardPages::Font(12, true)).ColorAndOpacity(bCan ? DIBoardPages::Good : DIBoardPages::Bad)]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.IsEnabled(bCan)
				.ButtonColorAndOpacity(DIBoardPages::Paper)
				.ContentPadding(FMargin(10.f, 2.f))
				.OnClicked(this, &SDIShopRadioPage::OnOrder, RS(I->Sku), bOrderIn)
				[SNew(STextBlock).Text(FText::FromString(bOrderIn ? TEXT("Order in") : TEXT("Order"))).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(DIBoardPages::Ink)]
			]
		];
	}
	if (Rows == 0)
		ListBox->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Nothing by that name."))).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Faint)];
	else if (int32(Items.size()) > Rows)
		ListBox->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d more: look one up by name to narrow the list."), int32(Items.size()) - Rows))).Font(DIBoardPages::Font(11)).ColorAndOpacity(DIBoardPages::Faint)];
}

FReply SDIShopRadioPage::OnAisle(DeadIronShop::EAisle A)
{
	Filter.Aisle = A;
	RebuildChips();
	RebuildList();
	return FReply::Handled();
}

FReply SDIShopRadioPage::OnKind(FString Kind)
{
	Filter.Kind = TCHAR_TO_UTF8(*Kind);
	RebuildChips();
	RebuildList();
	return FReply::Handled();
}

FReply SDIShopRadioPage::OnOrder(FString Sku, bool bToOrder)
{
	if (UDIShopRadio* R = Radio())
	{
		FDIShopLine L;
		L.Sku = Sku;
		L.Count = 1;
		L.bToOrder = bToOrder;
		R->Order({L});
	}
	return FReply::Handled();
}

void SDIShopRadioPage::OnSearch(const FText& T)
{
	Filter.Search = TCHAR_TO_UTF8(*T.ToString());
	RebuildList();
}
