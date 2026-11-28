#include "Upgrades/SDIUpgradesPage.h"

#include "Engine/World.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DINoticeboardHands.h"
#include "Styling/CoreStyle.h"
#include "Upgrades/DIUpgradeHands.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
// The board's own colours and lettering (every page pinned to the same cork).
FSlateFontInfo Font(int32 Size, bool bBold = false) { return DIBoardPages::Font(Size, bBold); }
const FLinearColor& Ink = DIBoardPages::Ink;
const FLinearColor& Paper = DIBoardPages::Paper;
const FLinearColor& Faint = DIBoardPages::Faint;
const FLinearColor& Owned = DIBoardPages::Good;
const FLinearColor Dim(0.78f, 0.75f, 0.68f);
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
} // namespace

void SDIUpgradesPage::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	Context = InArgs._Context;
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("What the money is for. Each upgrade is the whole team's, stands in the shed the moment it's bought and is kept with the game.")))
			.Font(Font(12)).ColorAndOpacity(Paper).AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SAssignNew(Said, STextBlock).Font(Font(12, true)).ColorAndOpacity(Paper).AutoWrapText(true)]
		+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(List, SVerticalBox)]]
	];
	Rebuild();
}

UDIUpgradeSubsystem* SDIUpgradesPage::Sub() const
{
	if (const UDINoticeboardHands* H = Hands.Get()) return UDIUpgradeSubsystem::Get(H);
	return UDIUpgradeSubsystem::Get(Context.Get());
}

void SDIUpgradesPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const UDINoticeboardHands* H = Hands.Get();
	UDIUpgradeSubsystem* Up = Sub();
	if (!Up) return;
	if (Up->Version() != SeenVersion || Up->Purse() != SeenPurse) Rebuild();
	// What the host said to the last Buy, for a while.
	if (const UDIUpgradeHands* UH = H ? UDIUpgradeHands::Of(H->GetOwner()) : nullptr)
	{
		const UWorld* W = H->GetWorld();
		const bool bFresh = W && W->GetTimeSeconds() - UH->LastSaidAt < 8.0;
		Said->SetText(FText::FromString(bFresh ? UH->LastSaid : FString()));
	}
}

void SDIUpgradesPage::Rebuild()
{
	UDIUpgradeSubsystem* Up = Sub();
	List->ClearChildren();
	RowCount = BuyCount = 0;
	if (!Up) return;
	SeenVersion = Up->Version();
	SeenPurse = Up->Purse();
	const DeadIronUpgrades::FCatalogue& C = UDIUpgradeSubsystem::Catalogue();
	// On sale first (by group), then what's coming, so the buttons are at the top.
	for (int32 Pass = 0; Pass < 2; Pass++)
	{
		if (Pass == 1)
			List->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 4.f)[SNew(STextBlock).Text(FText::FromString(TEXT("COMING LATER"))).Font(Font(14, true)).ColorAndOpacity(Paper)];
		for (const std::string& G : C.Groups())
		{
			bool bHeader = false;
			for (const DeadIronUpgrades::FUpgrade& U : C.All())
			{
				if (U.Group != G || U.bBuilt != (Pass == 0)) continue;
				if (!bHeader && Pass == 0)
				{
					List->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 2.f)[SNew(STextBlock).Text(FText::FromString(S(G).ToUpper())).Font(Font(13, true)).ColorAndOpacity(Paper)];
					bHeader = true;
				}
				const FString Id = S(U.Id);
				FString Why;
				const DeadIronUpgrades::EWhy W = Up->CanBuy(Id, &Why);
				TSharedPtr<SWidget> Right;
				if (W == DeadIronUpgrades::EWhy::Owned)
					Right = SNew(STextBlock).Text(FText::FromString(TEXT("In the shed"))).Font(Font(13, true)).ColorAndOpacity(Owned);
				else if (W == DeadIronUpgrades::EWhy::Ok || W == DeadIronUpgrades::EWhy::Money)
				{
					const bool bCan = W == DeadIronUpgrades::EWhy::Ok;
					BuyCount += bCan ? 1 : 0;
					Right = SNew(SButton)
						.IsEnabled(bCan)
						.ButtonColorAndOpacity(Paper)
						.ContentPadding(FMargin(12.f, 4.f))
						.ToolTipText(FText::FromString(bCan ? FString() : Why))
						.OnClicked(this, &SDIUpgradesPage::Buy, Id)
						[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("Buy  %s"), *S(DeadIronUpgrades::Money(U.Price))))).Font(Font(13, true)).ColorAndOpacity(Ink)];
				}
				else
					Right = SNew(STextBlock).Text(FText::FromString(W == DeadIronUpgrades::EWhy::NotYet ? S(DeadIronUpgrades::Money(U.Price)) : Why)).Font(Font(11)).ColorAndOpacity(Faint).AutoWrapText(true);
				FString Sub2 = S(U.Gives);
				if (W == DeadIronUpgrades::EWhy::NotYet) Sub2 += TEXT("  (comes ") + S(C.StageWords(U.Stage)) + TEXT(")");
				List->AddSlot().AutoHeight().Padding(0.f, 3.f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(Pass == 0 ? Paper : Dim)
					.Padding(FMargin(12.f, 6.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 10.f, 0.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(S(U.Name))).Font(Font(15, true)).ColorAndOpacity(Ink)]
							+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Sub2)).Font(Font(11)).ColorAndOpacity(Faint).AutoWrapText(true)]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MaxDesiredWidth(200.f)[Right.ToSharedRef()]]
					]
				];
				++RowCount;
			}
		}
	}
}

FReply SDIUpgradesPage::Buy(FString Id)
{
	if (const UDINoticeboardHands* H = Hands.Get())
		if (UDIUpgradeHands* UH = UDIUpgradeHands::Of(H->GetOwner())) UH->Buy(Id);
	return FReply::Handled();
}
