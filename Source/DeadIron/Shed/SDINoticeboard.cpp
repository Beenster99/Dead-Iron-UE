#include "Shed/SDINoticeboard.h"

#include "Contracts/DIContractSubsystem.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DINoticeboardHands.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Contracts/Contracts.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"


const FName SDINoticeboard::VehiclesPage(TEXT("vehicles"));

void SDINoticeboard::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	Offers = InArgs._Offers;

	// The board shows the contracts and nothing else; the order book under it holds every other page
	// (Shed/DIBoardPages.h). In a level with no order book the board still carries them all, the
	// contracts first.
	UDIShedSubsystem* ShedNow = Hands.IsValid() ? UDIShedSubsystem::Get(Hands.Get()) : nullptr;
	const bool bBook = InArgs._Book;
	const bool bHasBook = ShedNow && ShedNow->Books().Num() > 0;
	// (15 Dec 2026: the board is contracts only in every level; the rest open from the parts book.)
	(void)bHasBook;
	const bool bWantContracts = !bBook, bWantRest = bBook;
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	int32 TabCount = 0;
	FName FirstPage;
	auto AddTab = [this, &Tabs, &TabCount, &FirstPage](FName Id, const FText& Title) {
		TSharedRef<SButton> B = SNew(SButton)
			.ButtonStyle(&DIBoardPages::ButtonStyle(false))
			.ButtonColorAndOpacity_Lambda([this, Id]() -> FSlateColor { return FSlateColor(Shown == Id ? DIBoardPages::Paper : FLinearColor(0.78f, 0.74f, 0.66f)); })
			.ContentPadding(FMargin(16.f, 6.f))
			.OnClicked(this, &SDINoticeboard::Show, Id)
			[SNew(STextBlock).Text(Title).Font(DIBoardPages::Font(14, true)).ColorAndOpacity(DIBoardPages::Ink)];
		if (!First.IsValid()) First = B;
		if (FirstPage.IsNone()) FirstPage = Id;
		Tabs->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[B];
		++TabCount;
	};
	if (bWantContracts)
		for (const FDIBoardPage& P : DIBoardPages::All())
			if (P.Id == DIBoardPages::ContractsPage) AddTab(P.Id, P.Title);
	if (bWantRest)
	{
		if (!DIBoardPages::IsUnpinned(VehiclesPage)) AddTab(VehiclesPage, FText::FromString(TEXT("Vehicles")));
		for (const FDIBoardPage& P : DIBoardPages::All())
			if (P.Id != DIBoardPages::ContractsPage) AddTab(P.Id, P.Title);
	}
	// (With one page there is no row of tabs; the button still takes the focus for a pad.)
	const FName Opening = !InArgs._Page.IsNone() ? InArgs._Page : FirstPage;
	const FString Heading = bBook ? TEXT("THE PARTS BOOK: SHED AND REPORTS") : TEXT("THE NOTICEBOARD");

	TSharedRef<SButton> CloseButton = SNew(SButton)
		.ButtonStyle(&DIBoardPages::ButtonStyle(false))
		.HAlign(HAlign_Center)
		.ContentPadding(FMargin(14.f, 6.f))
		.OnClicked(this, &SDINoticeboard::Close)
		[SNew(STextBlock).Text(FText::FromString(TEXT("Close"))).Font(DIBoardPages::Font(14, true)).ColorAndOpacity(DIBoardPages::Ink)];

	if (!First.IsValid()) First = CloseButton;

	// (A fixed size, so the board doesn't jump as pages change.)
	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.WidthOverride(1040.f)
		.HeightOverride(800.f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(DIBoardPages::Cork)
			.Padding(22.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(Heading)).Font(DIBoardPages::Font(22, true)).ColorAndOpacity(DIBoardPages::Paper)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(this, &SDINoticeboard::PurseText).Font(DIBoardPages::Font(16, true)).ColorAndOpacity(DIBoardPages::Paper)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 10.f)[SNew(SBox).Visibility(TabCount > 1 ? EVisibility::Visible : EVisibility::Collapsed)[Tabs]]
				+ SVerticalBox::Slot().FillHeight(1.f)[SAssignNew(Body, SBox)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[CloseButton]
			]
		]
	];
	Show(Opening);
}

FText SDINoticeboard::PurseText() const
{
	const UDIContractSubsystem* C = Hands.IsValid() ? UDIContractSubsystem::Get(Hands.Get()) : nullptr;
	if (!C) return FText::GetEmpty();
	return FText::FromString(FString::Printf(TEXT("Purse %s"), UTF8_TO_TCHAR(DeadIronContracts::Pounds(C->Purse()).c_str())));
}

TSharedRef<SWidget> SDINoticeboard::Vehicles()
{
	const UDIContractSubsystem* C = Hands.IsValid() ? UDIContractSubsystem::Get(Hands.Get()) : nullptr;
	const int32 Purse = C ? C->Purse() : 0;
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(TEXT("Pick what you want brought to the yard. The purse pays, and the purse is filled by contracts. Vehicles stand out by the truck bay, in the state the Gameplay settings find them.")))
		.Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)
	];
	for (const DeadIronShed::Offer& O : Offers)
	{
		const FName Kind(UTF8_TO_TCHAR(O.Kind.c_str()));
		const FString Title = UTF8_TO_TCHAR(O.Name.c_str());
		const FString About = UTF8_TO_TCHAR(O.About.c_str());
		const int32 Price = C ? C->PriceOf(FName(UTF8_TO_TCHAR(O.Stands().c_str())), !O.bCrane && !O.bTrailer) : 0; // (V3: a variant is priced as its base kind)
		const bool bCan = Price <= Purse;
		const FString What = O.bCrane ? TEXT("for the shed") : O.bTrailer ? TEXT("trailer") : TEXT("truck");
		const FString Cost = Price <= 0 ? FString(TEXT("free")) : FString(UTF8_TO_TCHAR(DeadIronContracts::Pounds(Price).c_str()));
		const FString PriceTag = bCan ? FString::Printf(TEXT("%s   %s"), *What, *Cost) : FString::Printf(TEXT("%s   %s (not enough in the purse)"), *What, *Cost);
		List->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SButton)
			.ButtonStyle(&DIBoardPages::ButtonStyle(false))
			.ContentPadding(FMargin(14.f, 8.f))
			.OnClicked(this, &SDINoticeboard::Choose, Kind)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(Title)).Font(DIBoardPages::Font(16, true)).ColorAndOpacity(DIBoardPages::Ink)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(PriceTag)).Font(DIBoardPages::Font(12, true)).ColorAndOpacity(bCan ? DIBoardPages::Good : DIBoardPages::Bad)]
				]
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(About)).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Faint).AutoWrapText(true)]
			]
		];
		// A truck the board charges for can be had second-hand from Mr Hughes's yard (Docs/Shop.md, S5).
		UDIShedSubsystem* Shed = Hands.IsValid() ? UDIShedSubsystem::Get(Hands.Get()) : nullptr;
		const int32 Used = Shed ? Shed->UsedPriceOf(Kind) : 0;
		if (Used > 0)
		{
			const bool bCanUsed = Used <= Purse;
			List->AddSlot().AutoHeight().Padding(28.f, 0.f, 0.f, 6.f)
			[
				SNew(SButton)
				.ButtonStyle(&DIBoardPages::ButtonStyle(false))
				.ContentPadding(FMargin(14.f, 5.f))
				.OnClicked(this, &SDINoticeboard::ChooseUsed, Kind)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%s, second-hand from Mr Hughes: older and rustier, with something wrong to find"), *Title)))
						.Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Ink).AutoWrapText(true)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%s%s"), UTF8_TO_TCHAR(DeadIronContracts::Pounds(Used).c_str()), bCanUsed ? TEXT("") : TEXT(" (not enough in the purse)"))))
						.Font(DIBoardPages::Font(12, true)).ColorAndOpacity(bCanUsed ? DIBoardPages::Good : DIBoardPages::Bad)
					]
				]
			];
		}
	}
	return SNew(SScrollBox) + SScrollBox::Slot()[List];
}

FReply SDINoticeboard::Show(FName Page)
{
	if (!Body.IsValid()) return FReply::Handled();
	Shown = VehiclesPage;
	TSharedPtr<SWidget> Content;
	for (const FDIBoardPage& P : DIBoardPages::All())
		if (P.Id == Page && P.Make)
		{
			Content = P.Make(Hands.Get());
			Shown = Page;
		}
	if (!Content.IsValid())
	{
		if (Page == VehiclesPage && !DIBoardPages::IsUnpinned(VehiclesPage)) Content = Vehicles();
		else Content = SNew(STextBlock).Text(FText::FromString(TEXT("Nothing is kept here just now."))).Font(DIBoardPages::Font(13)).ColorAndOpacity(DIBoardPages::Paper);
	}
	Body->SetContent(Content.ToSharedRef());
	return FReply::Handled();
}

FReply SDINoticeboard::Choose(FName Kind)
{
	if (UDINoticeboardHands* H = Hands.Get()) H->Order(Kind);
	return FReply::Handled();
}

FReply SDINoticeboard::ChooseUsed(FName Kind)
{
	if (UDINoticeboardHands* H = Hands.Get()) H->Order(Kind, true);
	return FReply::Handled();
}

FReply SDINoticeboard::Close()
{
	if (UDINoticeboardHands* H = Hands.Get())
		if (APawn* P = Cast<APawn>(H->GetOwner()))
			if (ADIPlayerController* PC = Cast<ADIPlayerController>(P->GetController())) PC->ClosePanel();
	return FReply::Handled();
}

FReply SDINoticeboard::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// (Esc is the controller's own: it closes whatever is up.)
	if (InKeyEvent.GetKey() == EKeys::Gamepad_FaceButton_Right) return Close();
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}
