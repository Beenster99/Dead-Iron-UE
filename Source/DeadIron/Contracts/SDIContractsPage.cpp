#include "Contracts/SDIContractsPage.h"

#include "Contracts/DIContractState.h"
#include "Contracts/DIContractSubsystem.h"
#include "Loop/DIEarnSubsystem.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DINoticeboardHands.h"
#include "Sim/Contracts/Contracts.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"


namespace DIContractsPageDetail
{
FString PageStr(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }
const TCHAR* PageSourceWord(uint8 S)
{
	switch (DeadIronContracts::Source(S))
	{
	case DeadIronContracts::Source::CB: return TEXT("over the CB");
	case DeadIronContracts::Source::Chance: return TEXT("called to a cab");
	default: return TEXT("on the board");
	}
}
// A steady small tilt for a note, from its contract's id, so each hangs a little askew and stays so.
float PageTilt(int32 Id)
{
	uint32 H = uint32(Id) * 2654435761u;
	H ^= H >> 15;
	return (float(H % 2001u) / 1000.f - 1.f) * 1.4f;
}

// A note pinned to the cork: a sheet (or a message slip) a touch askew, a red pin at its head.
TSharedRef<SWidget> PageNote(int32 Id, const TSharedRef<SWidget>& Sheet)
{
	return SNew(SBox)
		.WidthOverride(312.f)
		.Padding(FMargin(8.f, 6.f, 8.f, 12.f))
		.RenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(PageTilt(Id)))))
		.RenderTransformPivot(FVector2D(0.5f, 0.f))
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[Sheet]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 3.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(11.f).HeightOverride(11.f).Visibility(EVisibility::HitTestInvisible)
				[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(DIBoardPages::Stamp)]
			]
		];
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
	// (Closing the game loop L1) What a job needs, and what none of the team's trucks has for it: the card
	// shows what is missing instead of being hidden, so you know what to go and find.
	const UDIEarnSubsystem* Earn = Hands.IsValid() ? UDIEarnSubsystem::Get(Hands.Get()) : nullptr;
	auto NeedsOf = [Earn](const FDIContractView& V, FLinearColor& Colour) -> FString {
		Colour = DIBoardPages::Faint;
		if (V.NeedsLine.IsEmpty()) return FString();
		const FString Miss = Earn ? Earn->Missing(V.Needs) : FString();
		if (Miss.IsEmpty()) return V.NeedsLine + TEXT(" One of your trucks can.");
		Colour = DIBoardPages::Bad;
		return V.NeedsLine + TEXT(" No truck of yours can yet: ") + Miss + TEXT(".");
	};
	auto Card = [&NeedsOf](const FDIContractView& V, const FString& Clocks, const FLinearColor& ClockColour) -> TSharedRef<SWidget> {
		FLinearColor NeedsColour;
		const FString Needs = NeedsOf(V, NeedsColour);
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
					.Text(FText::FromString((V.Parts > 0 ? FString::Printf(TEXT("tier %d   %s + parts %s"), int32(V.Tier), *PageStr(DeadIronContracts::Pounds(V.Pay)), *PageStr(DeadIronContracts::Pounds(V.Parts)))
								: FString::Printf(TEXT("tier %d   %s"), int32(V.Tier), *PageStr(DeadIronContracts::Pounds(V.Pay))))))
					.Font(DIBoardPages::Font(13, true)).ColorAndOpacity(DIBoardPages::Good)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(From)).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(DIBoardPages::Faint).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[SNew(STextBlock).Text(FText::FromString(V.Brief)).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Ink).AutoWrapText(true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
			[
				SNew(STextBlock).Text(FText::FromString(Needs)).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(NeedsColour).AutoWrapText(true)
				.Visibility(Needs.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
			]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Clocks)).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(ClockColour).AutoWrapText(true)]
			// [Bikes M6] The recce's job sheet, pinned under the card: what to bring, which truck, the way in.
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Join(V.JobSheet, TEXT("\n"))))
				.Font(DIBoardPages::Font(11)).ColorAndOpacity(DIBoardPages::Ink).AutoWrapText(true)
				.Visibility(V.JobSheet.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed)
			];
	};

	// The cork: a note for each contract on offer and each the team has on, as they hang on the board
	// in the shed (Contracts/DIContractPinboard). Printed sheets came to the board; yellow slips are
	// messages taken down from the CB or jobs come upon.
	auto PaperOf = [](const FDIContractView& V) { return V.Source == uint8(DeadIronContracts::Source::Board) ? DIBoardPages::Paper : DIBoardPages::Slip; };
	int32 Offered = 0, Taken = 0;
	Heading(TEXT("Pinned up: take one and it is the whole team's"));
	TSharedRef<SWrapBox> OnOffer = SNew(SWrapBox).UseAllottedSize(true);
	for (const FDIContractView& V : S->Contracts)
	{
		if (V.Stage != uint8(DeadIronContracts::Stage::Offered)) continue;
		++Offered;
		const double Left = V.BoardLeft(S->Now);
		FString Clocks = V.WorkSeconds > 0.0 ? FString::Printf(TEXT("%s to do it once taken."), *PageStr(DeadIronContracts::TimeLeft(V.WorkSeconds))) : FString(TEXT("No hurry once taken."));
		Clocks += V.BoardSeconds > 0.0 ? FString::Printf(TEXT("  Up for %s more."), *PageStr(DeadIronContracts::TimeLeft(FMath::Max(0.0, Left)))) : FString(TEXT("  Up until taken."));
		Clocks += FString::Printf(TEXT("  (%s)"), PageSourceWord(V.Source));
		OnOffer->AddSlot()
		[
			PageNote(V.Id, SNew(SButton)
				.ButtonStyle(&DIBoardPages::ButtonStyle(false))
				.ButtonColorAndOpacity(PaperOf(V))
				.ContentPadding(FMargin(14.f, 18.f, 14.f, 10.f))
				.OnClicked(this, &SDIContractsPage::Take, V.Id)
				[Card(V, Clocks, DIBoardPages::Faint)])
		];
	}
	List->AddSlot().AutoHeight()[OnOffer];
	if (Offered == 0)
		List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("The cork is bare just now. Work comes and goes: look again later."))).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)];

	Heading(TEXT("The team has on"));
	TSharedRef<SWrapBox> Ours = SNew(SWrapBox).UseAllottedSize(true);
	for (const FDIContractView& V : S->Contracts)
	{
		if (V.Stage != uint8(DeadIronContracts::Stage::Taken)) continue;
		++Taken;
		const double Left = V.WorkLeft(S->Now);
		const bool bLate = V.WorkSeconds > 0.0 && Left < 0.0;
		const FString Clocks = V.WorkSeconds <= 0.0 ? FString(TEXT("No hurry.")) : bLate ? FString(TEXT("LATE: it pays less by the minute.")) : FString::Printf(TEXT("%s left."), *PageStr(DeadIronContracts::TimeLeft(Left)));
		const FString Stamped = V.TakenBy.IsEmpty() ? FString(TEXT("TAKEN")) : FString::Printf(TEXT("TAKEN: %s"), *V.TakenBy);
		Ours->AddSlot()
		[
			PageNote(V.Id, SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(PaperOf(V)).Padding(FMargin(14.f, 18.f, 14.f, 10.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Card(V, Clocks, bLate ? DIBoardPages::Bad : DIBoardPages::Faint)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 4.f, 0.f, 0.f)
					[SNew(STextBlock).Text(FText::FromString(Stamped)).Font(DIBoardPages::Font(15, true)).ColorAndOpacity(DIBoardPages::Stamp)]
				])
		];
	}
	List->AddSlot().AutoHeight()[Ours];
	if (Taken == 0) List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Nothing yet."))).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper)];

	bool bAnyEnded = false;
	for (int32 I = S->Contracts.Num() - 1; I >= 0; --I)
	{
		const FDIContractView& V = S->Contracts[I];
		const DeadIronContracts::Stage St = DeadIronContracts::Stage(V.Stage);
		if (St != DeadIronContracts::Stage::Done && St != DeadIronContracts::Stage::Late && St != DeadIronContracts::Stage::Lost) continue;
		if (!bAnyEnded) Heading(TEXT("Lately"));
		bAnyEnded = true;
		FString Line = St == DeadIronContracts::Stage::Lost ? FString::Printf(TEXT("%s: lost, nothing paid"), *V.Title)
					   : FString::Printf(TEXT("%s: paid %s%s"), *V.Title, *PageStr(DeadIronContracts::Pounds(V.Paid)), St == DeadIronContracts::Stage::Late ? TEXT(" (late)") : TEXT(""));
		// (L1) The truck it was done with, and the own-restoration bonus.
		if (!V.WorkedWith.IsEmpty() && St != DeadIronContracts::Stage::Lost) Line += TEXT(", done with ") + V.WorkedWith;
		if (V.Bonus > 0) Line += FString::Printf(TEXT(", and %s more for your own restoration"), *PageStr(DeadIronContracts::Pounds(V.Bonus)));
		List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Line)).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper)];
	}
}

FReply SDIContractsPage::Take(int32 Id)
{
	if (UDINoticeboardHands* H = Hands.Get()) H->TakeContract(Id);
	return FReply::Handled();
}
