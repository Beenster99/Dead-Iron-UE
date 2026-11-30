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

	// The tabs: the contracts first, then whatever else has not yet moved off the board (the board's own
	// Vehicles page among them). With only the contracts left there is no row of tabs at all.
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	int32 TabCount = 0;
	auto AddTab = [this, &Tabs, &TabCount](FName Id, const FText& Title) {
		TSharedRef<SButton> B = SNew(SButton)
			.ButtonColorAndOpacity_Lambda([this, Id]() -> FSlateColor { return FSlateColor(Shown == Id ? DIBoardPages::Paper : FLinearColor(0.78f, 0.74f, 0.66f)); })
			.ContentPadding(FMargin(16.f, 6.f))
			.OnClicked(this, &SDINoticeboard::Show, Id)
			[SNew(STextBlock).Text(Title).Font(DIBoardPages::Font(14, true)).ColorAndOpacity(DIBoardPages::Ink)];
		if (!First.IsValid()) First = B;
		Tabs->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[B];
		++TabCount;
	};
	const bool bVehicles = !DIBoardPages::IsUnpinned(VehiclesPage);
	bool bContracts = false;
	for (const FDIBoardPage& P : DIBoardPages::All())
		if (P.Id == DIBoardPages::ContractsPage)
		{
			AddTab(P.Id, P.Title);
			bContracts = true;
		}
	if (bVehicles) AddTab(VehiclesPage, FText::FromString(TEXT("Vehicles")));
	for (const FDIBoardPage& P : DIBoardPages::All())
		if (P.Id != DIBoardPages::ContractsPage) AddTab(P.Id, P.Title);
	const FName Opening = !InArgs._Page.IsNone() ? InArgs._Page : bContracts ? DIBoardPages::ContractsPage : VehiclesPage;

	TSharedRef<SButton> CloseButton = SNew(SButton)
		.ButtonColorAndOpacity(DIBoardPages::Paper)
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
					+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(TEXT("THE NOTICEBOARD"))).Font(DIBoardPages::Font(22, true)).ColorAndOpacity(DIBoardPages::Paper)]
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
		.Text(FText::FromString(TEXT("Pick what you want brought to the yard. Your first truck is free; after that the purse pays, and the purse is filled by contracts. Vehicles stand out by the truck bay, in the state the Gameplay settings find them.")))
		.Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)
	];
	for (const DeadIronShed::Offer& O : Offers)
	{
		const FName Kind(UTF8_TO_TCHAR(O.Kind.c_str()));
		const FString Title = UTF8_TO_TCHAR(O.Name.c_str());
		const FString About = UTF8_TO_TCHAR(O.About.c_str());
		const int32 Price = C ? C->PriceOf(Kind, !O.bCrane && !O.bTrailer) : 0;
		const bool bCan = Price <= Purse;
		const FString What = O.bCrane ? TEXT("for the shed") : O.bTrailer ? TEXT("trailer") : TEXT("truck");
		const FString Cost = Price <= 0 ? FString(TEXT("free")) : FString(UTF8_TO_TCHAR(DeadIronContracts::Pounds(Price).c_str()));
		const FString PriceTag = bCan ? FString::Printf(TEXT("%s   %s"), *What, *Cost) : FString::Printf(TEXT("%s   %s (not enough in the purse)"), *What, *Cost);
		List->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(DIBoardPages::Paper)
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
				.ButtonColorAndOpacity(DIBoardPages::Paper)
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
		if (DIBoardPages::IsUnpinned(VehiclesPage))
			Content = SNew(STextBlock).Text(FText::FromString(TEXT("Nothing is pinned here."))).Font(DIBoardPages::Font(13)).ColorAndOpacity(DIBoardPages::Paper);
		else Content = Vehicles();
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
