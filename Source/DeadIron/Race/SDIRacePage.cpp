#include "Race/SDIRacePage.h"

#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Race/DIRaceSubsystem.h"
#include "Radio/DIRadioHands.h"
#include "Shed/DIBoardPages.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
TSharedRef<SWidget> Words(const FString& S, int32 Size = 12, bool bBold = false, const FLinearColor& C = DIBoardPages::Paper)
{
	return SNew(STextBlock).Text(FText::FromString(S)).Font(DIBoardPages::Font(Size, bBold)).ColorAndOpacity(C).AutoWrapText(true);
}
} // namespace

UDIRaceHands* SDIRacePage::Race() const
{
	const UDIRadioHands* H = Hands.Get();
	return H ? UDIRaceHands::Of(Cast<APlayerController>(H->GetOwner())) : nullptr;
}

ADIRaceState* SDIRacePage::State() const { return ADIRaceState::Find(Hands.Get()); }

bool SDIRacePage::AmAgreed() const
{
	const UDIRadioHands* H = Hands.Get();
	const APlayerController* PC = H ? Cast<APlayerController>(H->GetOwner()) : nullptr;
	const APlayerState* PS = PC ? PC->PlayerState.Get() : nullptr;
	const ADIRaceState* S = State();
	return PS && S && S->Agreed.Contains(PS->GetPlayerName());
}

TSharedRef<SWidget> SDIRacePage::Button(const FString& Text, FOnClicked Do, TAttribute<bool> bCan, bool bOn)
{
	return SNew(SButton)
		.IsEnabled(bCan)
		.ButtonStyle(&DIBoardPages::ButtonStyle(bOn))
		.ContentPadding(FMargin(10.f, 3.f))
		.OnClicked(Do)
		[SNew(STextBlock).Text(FText::FromString(Text)).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(bOn ? DIBoardPages::Paper : DIBoardPages::Ink)];
}

void SDIRacePage::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	const auto Designing = [this]() {
		const ADIRaceState* S = State();
		return !S || S->Phase == uint8(DeadIronRace::Phase::Design) || S->Phase == uint8(DeadIronRace::Phase::Done);
	};
	const auto Racing = [this]() {
		const ADIRaceState* S = State();
		return S && (S->Phase == uint8(DeadIronRace::Phase::Countdown) || S->Phase == uint8(DeadIronRace::Phase::Running));
	};
	const auto Placing = [this](int32 What) {
		const UDIRaceHands* R = Race();
		return R && R->Placing == What;
	};
	TSharedRef<SWrapBox> Picks = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
	const TCHAR* Names[] = {TEXT("Set the start"), TEXT("Set the finish"), TEXT("Add a point between")};
	for (int32 What = 0; What < 3; ++What)
		Picks->AddSlot()
		[
			SAssignNew(PickButtons[What], SButton)
			.IsEnabled_Lambda(Designing)
			.ButtonStyle(&DIBoardPages::ButtonStyle(false))
			.ContentPadding(FMargin(10.f, 3.f))
			.OnClicked(FOnClicked::CreateSP(this, &SDIRacePage::OnPlace, What))
			[SNew(STextBlock).Text(FText::FromString(Names[What])).Font(DIBoardPages::Font(11, true)).ColorAndOpacity_Lambda([Placing, What]() { return FSlateColor(Placing(What) ? DIBoardPages::Paper : DIBoardPages::Ink); })]
		];
	Picks->AddSlot()[Button(TEXT("Clear"), FOnClicked::CreateSP(this, &SDIRacePage::OnClear), TAttribute<bool>::CreateLambda(Designing))];

	TSharedRef<SWrapBox> Go = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
	Go->AddSlot()
	[
		SNew(SButton)
		.IsEnabled_Lambda([this, Designing]() { const ADIRaceState* S = State(); return Designing() && S && S->bStart && S->bFinish; })
		.ButtonStyle(&DIBoardPages::ButtonStyle(false))
		.ContentPadding(FMargin(10.f, 3.f))
		.OnClicked(FOnClicked::CreateSP(this, &SDIRacePage::OnAgree))
		[SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(AmAgreed() ? TEXT("Not ready") : TEXT("Ready")); }).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(DIBoardPages::Ink)]
	];
	Go->AddSlot()[Button(TEXT("Call it off"), FOnClicked::CreateSP(this, &SDIRacePage::OnAbandon), TAttribute<bool>::CreateLambda(Racing))];

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[Words(TEXT("A race on bikes from a start to a finish, through any points between in order, by any route. Pick what to set, then click on the map. When everyone in the game has said Ready, you are all put on bikes at the start; the clock starts after the countdown."), 11)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Picks]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
		[SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(Summary()); }).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Go]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()[SAssignNew(Lines, SVerticalBox)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[SNew(STextBlock).Text_Lambda([this]() {
				const ADIRaceState* S = State();
				return FText::FromString(S && S->ReplayEnd() > 0.f ? FString::Printf(TEXT("Replay %s"), *FString(UTF8_TO_TCHAR(DeadIronRace::Race::TimeText(S->ReplayT).c_str()))) : FString(TEXT("Replay")));
			}).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(DIBoardPages::Paper)]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.IsEnabled_Lambda([this]() { const ADIRaceState* S = State(); return S && S->Phase == uint8(DeadIronRace::Phase::Done) && S->ReplayEnd() > 0.f; })
				.Value_Lambda([this]() { const ADIRaceState* S = State(); const float E = S ? S->ReplayEnd() : 0.f; return E > 0.f ? FMath::Clamp(S->ReplayT / E, 0.f, 1.f) : 1.f; })
				.OnValueChanged_Lambda([this](float V) { if (ADIRaceState* S = State()) S->ReplayT = V * S->ReplayEnd(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[SNew(STextBlock).Text_Lambda([this]() { const UDIRaceHands* R = Race(); return FText::FromString(R ? R->LastSaid() : FString()); }).Font(DIBoardPages::Font(12, true)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)]
	];
	Rebuild();
}

FString SDIRacePage::Summary() const
{
	const ADIRaceState* S = State();
	if (!S) return FString();
	FString Out;
	if (const UDIRaceHands* R = Race(); R && R->Placing >= 0)
		Out = FString::Printf(TEXT("Click on the map for the %s. "), R->Placing == 0 ? TEXT("start") : R->Placing == 1 ? TEXT("finish") : TEXT("next point between"));
	if (!S->bStart || !S->bFinish)
		return Out + (S->bStart ? TEXT("Start set; no finish yet.") : S->bFinish ? TEXT("Finish set; no start yet.") : TEXT("No start or finish yet."));
	Out += FString::Printf(TEXT("%.1f km straight, %d point%s between, %d m of climb."), S->StraightM / 1000.f, S->Via.Num(), S->Via.Num() == 1 ? TEXT("") : TEXT("s"), FMath::RoundToInt(S->ClimbM));
	if (S->Phase == uint8(DeadIronRace::Phase::Design) || S->Phase == uint8(DeadIronRace::Phase::Done))
		Out += FString::Printf(TEXT(" Ready: %d of %d%s%s."), S->Agreed.Num(), S->Players, S->Agreed.Num() ? TEXT(" (") : TEXT(""), S->Agreed.Num() ? *(FString::Join(S->Agreed, TEXT(", ")) + TEXT(")")) : TEXT(""));
	else
		Out += TEXT(" The race is on.");
	if (!S->BestLine.IsEmpty()) Out += TEXT("\n") + S->BestLine;
	return Out;
}

void SDIRacePage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The pick being placed shows solid (a button's style is not an attribute: set it when it changes).
	const UDIRaceHands* R = Race();
	const int32 Placing = R ? R->Placing : -1;
	if (Placing != SeenPlacing)
	{
		SeenPlacing = Placing;
		for (int32 What = 0; What < 3; ++What)
			if (PickButtons[What].IsValid()) PickButtons[What]->SetButtonStyle(&DIBoardPages::ButtonStyle(Placing == What));
	}
	const ADIRaceState* S = State();
	const FString Now = S ? FString::Join(S->ResultLines, TEXT("|")) + TEXT("#") + FString::Join(S->AwardLines, TEXT("|")) : FString();
	if (Now != Seen)
	{
		Seen = Now;
		Rebuild();
	}
}

void SDIRacePage::Rebuild()
{
	if (!Lines.IsValid()) return;
	Lines->ClearChildren();
	const ADIRaceState* S = State();
	if (!S || S->ResultLines.Num() == 0) return;
	Lines->AddSlot().AutoHeight().Padding(0.f, 2.f)[Words(TEXT("Last race"), 13, true)];
	for (const FString& L : S->ResultLines) Lines->AddSlot().AutoHeight()[Words(L)];
	if (S->AwardLines.Num() > 0)
	{
		Lines->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 2.f)[Words(TEXT("Awards"), 13, true)];
		for (const FString& L : S->AwardLines) Lines->AddSlot().AutoHeight()[Words(L)];
	}
}

FReply SDIRacePage::OnPlace(int32 What)
{
	if (UDIRaceHands* R = Race()) R->Placing = R->Placing == What ? -1 : What;
	return FReply::Handled();
}

FReply SDIRacePage::OnClear()
{
	if (UDIRaceHands* R = Race()) R->Clear();
	return FReply::Handled();
}

FReply SDIRacePage::OnAgree()
{
	if (UDIRaceHands* R = Race()) R->Agree(!AmAgreed());
	return FReply::Handled();
}

FReply SDIRacePage::OnAbandon()
{
	if (UDIRaceHands* R = Race()) R->Abandon();
	return FReply::Handled();
}
