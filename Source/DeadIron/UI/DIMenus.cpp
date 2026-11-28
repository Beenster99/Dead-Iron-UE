#include "UI/DIMenus.h"

#include "Game/DIPlayerController.h"
#include "Net/DINetVersion.h"
#include "Net/DISession.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DeadIronMenus"

namespace
{
FSlateFontInfo Font(int32 Size, bool bBold = false)
{
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
}

const FLinearColor Panel(0.02f, 0.02f, 0.018f, 0.82f);
const FLinearColor Ink(0.92f, 0.90f, 0.84f);
const FLinearColor Dim(0.62f, 0.60f, 0.55f);
const FLinearColor Warn(1.0f, 0.62f, 0.25f);

TSharedRef<SWidget> Button(const FText& Label, TFunction<void()> OnClick)
{
	return SNew(SBox).MinDesiredWidth(420.f).Padding(FMargin(0.f, 4.f))
		[
			SNew(SButton)
			.ContentPadding(FMargin(14.f, 8.f))
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(Label).Font(Font(18))
			]
		];
}

TSharedRef<SWidget> Heading(const FText& Text, int32 Size)
{
	return SNew(STextBlock).Text(Text).Font(Font(Size, true)).ColorAndOpacity(Ink);
}

TSharedRef<SWidget> Framed(TSharedRef<SWidget> Content)
{
	return SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(FMargin(80.f, 40.f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Panel)
			.Padding(FMargin(32.f, 28.f))
			[
				Content
			]
		];
}
} // namespace

// ---- Title ----

UDISession* SDITitleMenu::Session() const
{
	return Owner.IsValid() ? UDISession::Get(Owner.Get()) : nullptr;
}

void SDITitleMenu::SaveName()
{
	if (UDISession* S = Session())
		if (NameBox.IsValid()) S->SetPlayerName(NameBox->GetText().ToString());
}

void SDITitleMenu::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	UDISession* S = Session();
	const bool bEos = S && S->HasEos();
	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	Col->AddSlot().AutoHeight()[Heading(LOCTEXT("Title", "DEAD IRON"), 44)];
	Col->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
		[SNew(STextBlock).Text(FText::FromString(DINetVersion::BuildName())).Font(Font(12)).ColorAndOpacity(Dim)];

	Col->AddSlot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("Name", "Your name")).Font(Font(14)).ColorAndOpacity(Dim)];
	Col->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 12.f)
		[
			SAssignNew(NameBox, SEditableTextBox)
			.Text(FText::FromString(S ? S->PlayerName() : FString()))
			.Font(Font(18))
			.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type) { SaveName(); })
		];

	Col->AddSlot().AutoHeight()[Button(LOCTEXT("Solo", "Play solo"), [this]() {
		SaveName();
		if (UDISession* X = Session()) X->PlaySolo();
	})];
	Col->AddSlot().AutoHeight()[Button(LOCTEXT("Host", "Host a co-op game"), [this]() {
		SaveName();
		if (UDISession* X = Session()) X->Host();
	})];

	Col->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 2.f)
		[SNew(STextBlock).Text(LOCTEXT("JoinHow", "Join a friend: their address (192.168.1.20, 81.2.3.4:7777 or a host name)")).Font(Font(14)).ColorAndOpacity(Dim)];
	Col->AddSlot().AutoHeight()
		[
			SAssignNew(AddressBox, SEditableTextBox)
			.Text(FText::FromString(S ? S->LastAddress : FString()))
			.Font(Font(18))
			.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type How) {
				if (How != ETextCommit::OnEnter) return;
				SaveName();
				if (UDISession* X = Session()) X->JoinAddress(Text.ToString());
			})
		];
	Col->AddSlot().AutoHeight()[Button(LOCTEXT("Join", "Join"), [this]() {
		SaveName();
		if (UDISession* X = Session()) X->JoinAddress(AddressBox->GetText().ToString());
	})];

	if (bEos)
	{
		Col->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 2.f)
			[SNew(STextBlock).Text(LOCTEXT("CodeHow", "Or their six-letter friend code")).Font(Font(14)).ColorAndOpacity(Dim)];
		Col->AddSlot().AutoHeight()
			[
				SAssignNew(CodeBox, SEditableTextBox).Font(Font(18))
				.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type How) {
					if (How != ETextCommit::OnEnter) return;
					SaveName();
					if (UDISession* X = Session()) X->JoinByCode(Text.ToString());
				})
			];
		Col->AddSlot().AutoHeight()[Button(LOCTEXT("JoinCode", "Join with the code"), [this]() {
			SaveName();
			if (UDISession* X = Session()) X->JoinByCode(CodeBox->GetText().ToString());
		})];
	}

	Col->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 2.f)
		[SNew(STextBlock).Text(LOCTEXT("Lan", "Co-op games on this network")).Font(Font(14)).ColorAndOpacity(Dim)];
	Col->AddSlot().AutoHeight()[SAssignNew(LanList, SVerticalBox)];

	Col->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([this]() { const UDISession* X = Session(); return X && X->bOpenRouter ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { if (UDISession* X = Session()) X->SetOpenRouter(State == ECheckBoxState::Checked); })
			[
				SNew(STextBlock).Text(LOCTEXT("Router", "Open my router for internet friends when I host")).Font(Font(14)).ColorAndOpacity(Ink)
			]
		];

	Col->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Warn).AutoWrapText(true)
			.Text_Lambda([this]() { const UDISession* X = Session(); return FText::FromString(X ? X->Status : FString()); })
		];
	Col->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[Button(LOCTEXT("Exit", "Exit game"), [this]() {
		UKismetSystemLibrary::QuitGame(Owner.Get(), Owner.Get(), EQuitPreference::Quit, false);
	})];

	ChildSlot[Framed(SNew(SBox).MaxDesiredWidth(560.f)[Col])];
	RebuildLanList();
}

void SDITitleMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	UDISession* S = Session();
	if (!S) return;
	// Look for games on the network every few seconds while the title is up.
	if (InCurrentTime >= NextSearch && !S->IsSearching())
	{
		S->FindLanGames();
		NextSearch = InCurrentTime + 4.0;
	}
	if (S->GetLanGames().Num() != ShownLanGames) RebuildLanList();
}

void SDITitleMenu::RebuildLanList()
{
	if (!LanList.IsValid()) return;
	LanList->ClearChildren();
	UDISession* S = Session();
	const TArray<UDISession::FLanGame> Games = S ? S->GetLanGames() : TArray<UDISession::FLanGame>();
	ShownLanGames = Games.Num();
	if (Games.IsEmpty())
	{
		LanList->AddSlot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("NoLan", "(none found yet)")).Font(Font(14)).ColorAndOpacity(Dim)];
		return;
	}
	for (int32 I = 0; I < Games.Num(); ++I)
	{
		const UDISession::FLanGame& G = Games[I];
		const FText Label = FText::FromString(FString::Printf(TEXT("%s's game  (%d of %d, %d ms)"), *G.Host, G.Players, G.MaxPlayers, G.PingMs));
		LanList->AddSlot().AutoHeight()[Button(Label, [this, I]() {
			SaveName();
			if (UDISession* X = Session()) X->JoinLan(I);
		})];
	}
}

// ---- Pause ----

UDISession* SDIPauseMenu::Session() const
{
	return Owner.IsValid() ? UDISession::Get(Owner.Get()) : nullptr;
}

FText SDIPauseMenu::InfoText() const
{
	const ADIPlayerController* PC = Owner.Get();
	const UDISession* S = Session();
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	if (!World || !S) return FText::GetEmpty();
	TArray<FString> Lines;
	switch (World->GetNetMode())
	{
	case NM_ListenServer:
		Lines.Add(FString::Printf(TEXT("Hosting on port %d."), UDISession::GamePort()));
		Lines.Append(S->JoinInstructions());
		break;
	case NM_Client:
		Lines.Add(TEXT("Connected to a co-op game."));
		break;
	default:
		Lines.Add(TEXT("Playing solo (the game is paused)."));
		break;
	}
	if (const AGameStateBase* GS = World->GetGameState())
	{
		TArray<FString> Names;
		for (const APlayerState* P : GS->PlayerArray)
			if (P) Names.Add(P->GetPlayerName() + (P->GetPingInMilliseconds() > 0 ? FString::Printf(TEXT(" (%.0f ms)"), P->GetPingInMilliseconds()) : FString()));
		if (Names.Num() > 1) Lines.Add(FString(TEXT("In the yard: ")) + FString::Join(Names, TEXT(", ")));
	}
	if (!S->Status.IsEmpty()) Lines.Add(S->Status);
	return FText::FromString(FString::Join(Lines, TEXT("\n")));
}

void SDIPauseMenu::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	const UWorld* World = Owner.IsValid() ? Owner->GetWorld() : nullptr;
	const bool bHost = World && World->GetNetMode() == NM_ListenServer;
	const bool bClient = World && World->GetNetMode() == NM_Client;
	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	Col->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Heading(LOCTEXT("Paused", "DEAD IRON"), 32)];
	Col->AddSlot().AutoHeight()[Button(LOCTEXT("Continue", "Continue"), [this]() {
		if (ADIPlayerController* PC = Owner.Get()) PC->ClosePause();
	})];
	Col->AddSlot().AutoHeight().Padding(0.f, 12.f)
		[
			SNew(SBox).MaxDesiredWidth(760.f)
			[
				SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Ink).AutoWrapText(true)
				.Text_Lambda([this]() { return InfoText(); })
			]
		];
	Col->AddSlot().AutoHeight()[Button(LOCTEXT("HelpP", "Help  (F1)"), [this]() {
		if (ADIPlayerController* PC = Owner.Get()) PC->OpenHelp();
	})];
	const FText Leave = bHost ? LOCTEXT("EndCoop", "End the co-op game and return to title")
		: bClient ? LOCTEXT("LeaveCoop", "Leave the game and return to title") : LOCTEXT("ToTitle", "Return to title");
	Col->AddSlot().AutoHeight()[Button(Leave, [this]() {
		if (UDISession* S = Session()) S->BackToTitle();
	})];
	Col->AddSlot().AutoHeight()[Button(LOCTEXT("ExitP", "Exit game"), [this]() {
		UKismetSystemLibrary::QuitGame(Owner.Get(), Owner.Get(), EQuitPreference::Quit, false);
	})];
	ChildSlot[Framed(Col)];
}

FReply SDIPauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::Gamepad_Special_Right)
	{
		if (ADIPlayerController* PC = Owner.Get()) PC->ClosePause();
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE
