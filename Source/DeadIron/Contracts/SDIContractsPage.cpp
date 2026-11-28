#include "Contracts/SDIContractsPage.h"

#include "Contracts/DIContractState.h"
#include "Contracts/DIContractSubsystem.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DINoticeboardHands.h"
#include "Sim/Contracts/Contracts.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"


namespace DIContractsPageDetail
{
FString PageStr(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }
const TCHAR* PageSourceWord(uint8 S)
{
	switch (DeadIronContracts::Source(S))
	{
	case DeadIronContracts::Source::CB: return TEXT("over the CB");
	case DeadIronContracts::Source::Chance: return TEXT("come upon");
	default: return TEXT("on the board");
	}
}
} // namespace DIContractsPageDetail
using namespace DIContractsPageDetail;

void SDIContractsPage::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	ChildSlot[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(List, SVerticalBox)]];
	Rebuild();
}

void SDIContractsPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Drawn again when the list changes, and every half minute for the clocks.
	const ADIContractState* S = Hands.IsValid() ? ADIContractState::Find(Hands.Get()) : nullptr;
	if (S && (S->Seen != BuiltFrom || InCurrentTime - BuiltAt > 30.0))
	{
		BuiltAt = InCurrentTime;
		Rebuild();
	}
}

void SDIContractsPage::Rebuild()
{
	if (!List.IsValid()) return;
	List->ClearChildren();
	const ADIContractState* S = Hands.IsValid() ? ADIContractState::Find(Hands.Get()) : nullptr;
	if (!S)
	{
		List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("No work has come in yet."))).Font(DIBoardPages::Font(13)).ColorAndOpacity(DIBoardPages::Paper)];
		return;
	}
	BuiltFrom = S->Seen;

	FString Standing = FString::Printf(TEXT("Reputation %d. Work up to tier %d comes to you."), S->Reputation, S->TierOpen);
	if (S->NextTierAt > 0) Standing += FString::Printf(TEXT(" Tier %d opens at reputation %d."), S->TierOpen + 1, S->NextTierAt);
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[SNew(STextBlock).Text(FText::FromString(Standing)).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)];
	List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(TEXT("Take a card and the job is the whole team's. Done early pays a bonus; past its time it pays less by the minute, and far past it the work is lost.")))
		.Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)
	];

	auto Heading = [this](const FString& T) {
		List->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 2.f)[SNew(STextBlock).Text(FText::FromString(T)).Font(DIBoardPages::Font(15, true)).ColorAndOpacity(DIBoardPages::Paper)];
	};
	auto Card = [](const FDIContractView& V, const FString& Clocks, const FLinearColor& ClockColour) -> TSharedRef<SWidget> {
		FString Where = V.Place;
		if (V.bHasWedge)
		{
			DeadIronContracts::Wedge W;
			W.FromX = V.WedgeFromX;
			W.FromZ = V.WedgeFromZ;
			W.BearingMin = V.BearingMin;
			W.BearingMax = V.BearingMax;
			W.DistMin = V.DistMin;
			W.DistMax = V.DistMax;
			Where = PageStr(DeadIronContracts::Describe(W, V.Place.IsEmpty() ? std::string("the yard") : std::string(TCHAR_TO_UTF8(*V.Place))));
		}
		FString From = V.Caller;
		if (!Where.IsEmpty()) From += (From.IsEmpty() ? TEXT("") : TEXT("  |  ")) + Where;
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Text(FText::FromString(V.Title)).Font(DIBoardPages::Font(16, true)).ColorAndOpacity(DIBoardPages::Ink)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("tier %d   %s"), int32(V.Tier), *PageStr(DeadIronContracts::Pounds(V.Pay)))))
					.Font(DIBoardPages::Font(13, true)).ColorAndOpacity(DIBoardPages::Good)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(From)).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(DIBoardPages::Faint).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[SNew(STextBlock).Text(FText::FromString(V.Brief)).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Ink).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Clocks)).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(ClockColour).AutoWrapText(true)];
	};

	int32 Offered = 0, Taken = 0;
	Heading(TEXT("On offer"));
	for (const FDIContractView& V : S->Contracts)
	{
		if (V.Stage != uint8(DeadIronContracts::Stage::Offered)) continue;
		++Offered;
		const double Left = V.BoardLeft(S->Now);
		FString Clocks = V.BoardSeconds > 0.0 ? FString::Printf(TEXT("On the board for %s more."), *PageStr(DeadIronContracts::TimeLeft(FMath::Max(0.0, Left)))) : FString(TEXT("On the board until taken."));
		Clocks += V.WorkSeconds > 0.0 ? FString::Printf(TEXT("  %s to finish once taken."), *PageStr(DeadIronContracts::TimeLeft(V.WorkSeconds))) : FString(TEXT("  No hurry once taken."));
		Clocks += FString::Printf(TEXT("  (%s)"), PageSourceWord(V.Source));
		List->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(DIBoardPages::Paper)
			.ContentPadding(FMargin(14.f, 8.f))
			.OnClicked(this, &SDIContractsPage::Take, V.Id)
			[Card(V, Clocks, DIBoardPages::Faint)]
		];
	}
	if (Offered == 0)
		List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Nothing on the board just now. Work comes and goes: look again later."))).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)];

	Heading(TEXT("The team has on"));
	for (const FDIContractView& V : S->Contracts)
	{
		if (V.Stage != uint8(DeadIronContracts::Stage::Taken)) continue;
		++Taken;
		const double Left = V.WorkLeft(S->Now);
		const bool bLate = V.WorkSeconds > 0.0 && Left < 0.0;
		FString Clocks = V.WorkSeconds <= 0.0 ? FString(TEXT("No hurry.")) : bLate ? FString(TEXT("LATE: it pays less by the minute.")) : FString::Printf(TEXT("%s left."), *PageStr(DeadIronContracts::TimeLeft(Left)));
		if (!V.TakenBy.IsEmpty()) Clocks += FString::Printf(TEXT("  Taken by %s."), *V.TakenBy);
		List->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(DIBoardPages::Paper).Padding(FMargin(14.f, 8.f))[Card(V, Clocks, bLate ? DIBoardPages::Bad : DIBoardPages::Faint)]
		];
	}
	if (Taken == 0) List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Nothing yet."))).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper)];

	bool bAnyEnded = false;
	for (int32 I = S->Contracts.Num() - 1; I >= 0; --I)
	{
		const FDIContractView& V = S->Contracts[I];
		const DeadIronContracts::Stage St = DeadIronContracts::Stage(V.Stage);
		if (St != DeadIronContracts::Stage::Done && St != DeadIronContracts::Stage::Late && St != DeadIronContracts::Stage::Lost) continue;
		if (!bAnyEnded) Heading(TEXT("Lately"));
		bAnyEnded = true;
		const FString Line = St == DeadIronContracts::Stage::Lost ? FString::Printf(TEXT("%s: lost, nothing paid"), *V.Title)
							 : FString::Printf(TEXT("%s: paid %s%s"), *V.Title, *PageStr(DeadIronContracts::Pounds(V.Paid)), St == DeadIronContracts::Stage::Late ? TEXT(" (late)") : TEXT(""));
		List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Line)).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper)];
	}
}

FReply SDIContractsPage::Take(int32 Id)
{
	if (UDINoticeboardHands* H = Hands.Get()) H->TakeContract(Id);
	return FReply::Handled();
}
