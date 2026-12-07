#include "Diagnosis/SDIDiagnosisPanel.h"
#include "Sim/Diagnosis/Recorder.h"
#include "Sim/Prompts/PromptPick.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Diagnosis/DIDiagnosisHands.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Diagnosis/SDIFlowChart.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/DIPlayerController.h"
#include "Manuals/DIManualHands.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Shed/DIBoardPages.h"
#include "Sim/Diagnosis/Board.h"
#include "Sim/Diagnosis/Chart.h"
#include "Styling/CoreStyle.h"
#include "Vehicle/DITruck.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace DeadIronDiagnosis;

namespace DIDiagnosisPanelDetail
{
// The workshop manuals' look, as the board's flow chart has it (Diagnosis/SDIFlowChart, Docs/Manuals.md "The
// look"): paper, ink, the covers' cloth green and foil for the header, one spot orange.
const FLinearColor PanelEnamel(FColor(0xf1, 0xef, 0xe8)), PanelNavy(FColor(0x23, 0x37, 0x2d)), PanelMarker(FColor(0x1d, 0x1f, 0x1c)), PanelRed(FColor(0xb3, 0x26, 0x1e));
const FLinearColor PanelGrey(FColor(0x4b, 0x4f, 0x49)), PanelFoil(FColor(0xd8, 0xbd, 0x78)), PanelOrange(FColor(0xd9, 0x52, 0x1c));

// The buttons, solid so they read as buttons and not as greyed out (0.8.0's plain SButton, tinted near
// white, looked disabled): an answer or a choice in cloth green with paper lettering, the step that moves
// the job on (fixed it, open the manual) in the spot orange with white, the header's in foil with cloth
// lettering, and the minor ones (take back, can't do this now, new card, close) outlined in ink on paper.
// Each a shade lighter under the pointer, darker pressed.
const FButtonStyle& PanelStyle(EDIPanelButton Look)
{
	auto Make = [](const FLinearColor& Fill, const FLinearColor& Edge, float EdgeW, const FLinearColor& Over, const FLinearColor& Down) {
		FButtonStyle B = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder");
		B.SetNormal(FSlateRoundedBoxBrush(Fill, 6.f, Edge, EdgeW))
			.SetHovered(FSlateRoundedBoxBrush(Over, 6.f, Edge, EdgeW))
			.SetPressed(FSlateRoundedBoxBrush(Down, 6.f, Edge, EdgeW))
			.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.78f, 0.78f, 0.76f), 6.f, FLinearColor(0.6f, 0.6f, 0.58f), 1.f))
			.SetNormalPadding(FMargin(0.f))
			.SetPressedPadding(FMargin(0.f, 1.f, 0.f, -1.f));
		return B;
	};
	static const FButtonStyle Choice = Make(PanelNavy, PanelNavy, 0.f, FLinearColor(FColor(0x35, 0x52, 0x44)), FLinearColor(FColor(0x15, 0x22, 0x1b)));
	static const FButtonStyle Go = Make(PanelOrange, PanelOrange, 0.f, FLinearColor(FColor(0xec, 0x6a, 0x32)), FLinearColor(FColor(0xa8, 0x3c, 0x12)));
	static const FButtonStyle Foil = Make(PanelFoil, PanelFoil, 0.f, FLinearColor(FColor(0xec, 0xd5, 0x96)), FLinearColor(FColor(0xb8, 0x9c, 0x58)));
	static const FButtonStyle Minor = Make(FLinearColor(FColor(0xfb, 0xfa, 0xf6)), PanelMarker, 2.f, FLinearColor(FColor(0xff, 0xe6, 0xc8)), FLinearColor(FColor(0xe8, 0xcf, 0xae)));
	switch (Look)
	{
	case EDIPanelButton::Go: return Go;
	case EDIPanelButton::Foil: return Foil;
	case EDIPanelButton::Minor: return Minor;
	default: return Choice;
	}
}
FLinearColor PanelLettering(EDIPanelButton Look)
{
	switch (Look)
	{
	case EDIPanelButton::Go: return FLinearColor::White;
	case EDIPanelButton::Foil: return PanelNavy;
	case EDIPanelButton::Minor: return PanelMarker;
	default: return PanelEnamel;
	}
}

FString PanelUtf(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
// A truck is "it" on the board, never "she" or "her" (the person's rule): every line and label as drawn.
FString PanelIt(const FString& S) { return FString(UTF8_TO_TCHAR(DeadIronPrompts::ItNotHer(std::string(TCHAR_TO_UTF8(*S))).c_str())); }
std::string PanelU8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
} // namespace DIDiagnosisPanelDetail
using namespace DIDiagnosisPanelDetail;

void SDIDiagnosisPanel::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	FieldTruck = InArgs._Truck;
	bField = InArgs._Truck != nullptr;
	TSharedRef<SButton> CloseButton = SNew(SButton)
		.ButtonStyle(&PanelStyle(EDIPanelButton::Minor))
		.HAlign(HAlign_Center)
		.ContentPadding(FMargin(14.f, 6.f))
		.OnClicked(this, &SDIDiagnosisPanel::Close)
		[SNew(STextBlock).Text(FText::FromString(TEXT("Close"))).Font(DIBoardPages::Font(14, true)).ColorAndOpacity(DIBoardPages::Ink)];
	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.WidthOverride(1040.f)
		.HeightOverride(820.f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.62f, 0.63f, 0.64f))   // (the brushed aluminium frame)
			.Padding(10.f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(PanelEnamel)
				.Padding(0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Top, SBox)]
					+ SVerticalBox::Slot().FillHeight(1.f).Padding(20.f, 12.f)[SAssignNew(Body, SBox)]
					+ SVerticalBox::Slot().AutoHeight().Padding(20.f, 0.f, 20.f, 14.f)[CloseButton]
				]
			]
		]
	];
	Redraw();
	if (!First.IsValid()) First = CloseButton;
}

ADITruck* SDIDiagnosisPanel::Truck() const
{
	if (bField) return FieldTruck.Get();
	const UDIDiagnosisSubsystem* D = Hands.IsValid() ? UDIDiagnosisSubsystem::Get(Hands.Get()) : nullptr;
	return D ? D->TruckInBay(D->Board().Bay) : nullptr;
}

FString SDIDiagnosisPanel::Key() const
{
	const UDIDiagnosisSubsystem* D = Hands.IsValid() ? UDIDiagnosisSubsystem::Get(Hands.Get()) : nullptr;
	const ADITruck* T = Truck();
	return FString::Printf(TEXT("%u|%d|%s|%d|%d"), D ? D->Revision() : 0u, D ? D->Board().Bay : 0, T ? *T->GetName() : TEXT("-"), bDropOpen ? 1 : 0, bCasebook ? 1 : 0);
}

void SDIDiagnosisPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (Key() != DrawnKey) Redraw();
}

void SDIDiagnosisPanel::Redraw()
{
	DrawnKey = Key();
	const bool bHadFocus = FirstInBody.IsValid() && FirstInBody->HasAnyUserFocusOrFocusedDescendants();
	FirstInBody.Reset();
	if (Top.IsValid()) Top->SetContent(MakeTop());
	if (Body.IsValid()) Body->SetContent(SNew(SScrollBox) + SScrollBox::Slot()[bCasebook ? MakeCasebook() : MakeCard()]);
	if (!First.IsValid()) First = FirstInBody;
	// (A pad's focus stays on the card as it changes under it.)
	if (bHadFocus && FirstInBody.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocus(FirstInBody, EFocusCause::SetDirectly);
}

TSharedRef<SWidget> SDIDiagnosisPanel::Words(const FString& S, int32 Size, bool bBold, const FLinearColor* Colour)
{
	return SNew(STextBlock).Text(FText::FromString(PanelIt(S))).Font(DIBoardPages::Font(Size, bBold)).ColorAndOpacity(Colour ? *Colour : DIBoardPages::Ink).AutoWrapText(true);
}

TSharedRef<SWidget> SDIDiagnosisPanel::Button(const FString& Label, TFunction<void()> Do, EDIPanelButton Look, bool bFirst)
{
	const bool bBold = Look != EDIPanelButton::Minor;
	TSharedRef<SButton> B = SNew(SButton)
		.ButtonStyle(&PanelStyle(Look))
		.Cursor(EMouseCursor::Hand)
		.ContentPadding(FMargin(14.f, 7.f))
		.OnClicked_Lambda([Do]() {
			Do();
			return FReply::Handled();
		})
		[SNew(STextBlock).Text(FText::FromString(PanelIt(Label))).Font(DIBoardPages::Font(13, bBold)).ColorAndOpacity(PanelLettering(Look))];
	if (bFirst && !FirstInBody.IsValid()) FirstInBody = B;
	return B;
}

void SDIDiagnosisPanel::Send(const std::vector<std::string>& W)
{
	if (UDIDiagnosisHands* H = Hands.Get()) H->Send(PanelUtf(Command(W)));
}

TSharedRef<SWidget> SDIDiagnosisPanel::MakeTop()
{
	const UDIDiagnosisSubsystem* D = Hands.IsValid() ? UDIDiagnosisSubsystem::Get(Hands.Get()) : nullptr;
	const int32 Bay = D ? D->Board().Bay : 2;
	const bool bWhole = D && D->Board().bWhole;
	const ADITruck* T = Truck();
	auto HeadButton = [this](const FString& Label, TFunction<void()> Do) -> TSharedRef<SWidget> {
		TSharedRef<SButton> B = SNew(SButton)
			.ButtonStyle(&PanelStyle(EDIPanelButton::Foil))
			.Cursor(EMouseCursor::Hand)
			.ContentPadding(FMargin(12.f, 5.f))
			.OnClicked_Lambda([Do]() {
				Do();
				return FReply::Handled();
			})
			[SNew(STextBlock).Text(FText::FromString(PanelIt(Label))).Font(DIBoardPages::Font(13, true)).ColorAndOpacity(PanelNavy)];
		if (!First.IsValid()) First = B;
		return B;
	};
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
	[
		SNew(STextBlock).Text(FText::FromString(bField ? TEXT("JOB CARD") : TEXT("FAULT FINDING"))).Font(DIBoardPages::Font(22, true)).ColorAndOpacity(PanelFoil)
	];
	if (bField)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)
		[
			SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("On the clipboard: %s"), *UDIDiagnosisSubsystem::TitleOf(T)))).Font(DIBoardPages::Font(14, true)).ColorAndOpacity(PanelFoil)
		];
	}
	else
	{
		// The drop-down: which bay the board points at.
		const ADITruck* InBay = D ? D->TruckInBay(Bay) : nullptr;
		const FString Shows = InBay ? UDIDiagnosisSubsystem::TitleOf(InBay) : FString(TEXT("empty"));
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)[HeadButton(FString::Printf(TEXT("Bay %d: %s  %s"), Bay, *Shows, bDropOpen ? TEXT("^") : TEXT("v")), [this]() { bDropOpen = !bDropOpen; })];
	}
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f)
	[HeadButton(bWhole ? TEXT("Whole chart") : TEXT("One question at a time"), [this, bWhole]() { Send({"mode", bWhole ? "guided" : "whole"}); })];
	Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[HeadButton(bCasebook ? TEXT("Back to the card") : TEXT("Casebook"), [this]() { bCasebook = !bCasebook; })];

	TSharedRef<SVerticalBox> Out = SNew(SVerticalBox);
	Out->AddSlot().AutoHeight()
	[
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(PanelNavy).Padding(FMargin(20.f, 10.f))[Row]
	];
	if (bDropOpen && !bField)
	{
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		for (int32 B = 1; B <= Board::Bays; ++B)
		{
			const ADITruck* In = D ? D->TruckInBay(B) : nullptr;
			const FString Label = FString::Printf(TEXT("Bay %d: %s%s"), B, In ? *UDIDiagnosisSubsystem::TitleOf(In) : TEXT("empty"), B == 2 ? TEXT(" (over the pit)") : TEXT(""));
			List->AddSlot().AutoHeight().Padding(0.f, 2.f)[Button(Label, [this, B]() {
				bDropOpen = false;
				Send({"bay", std::to_string(B)});
			}, B == Bay ? EDIPanelButton::Go : EDIPanelButton::Choice, B == Bay)];
		}
		Out->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(20.f, 4.f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.80f, 0.82f, 0.86f)).Padding(6.f)[List]
		];
	}
	return Out;
}

TSharedRef<SWidget> SDIDiagnosisPanel::MakeCard()
{
	TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
	const UDIDiagnosisSubsystem* D = Hands.IsValid() ? UDIDiagnosisSubsystem::Get(Hands.Get()) : nullptr;
	ADITruck* T = Truck();
	if (!D) return L;
	const Charts& C = UDIDiagnosisSubsystem::Charts();
	auto Line = [&L](TSharedRef<SWidget> W, float Above = 4.f) { L->AddSlot().AutoHeight().Padding(0.f, Above, 0.f, 0.f)[W]; };
	if (!T)
	{
		Line(Words(bField ? FString(TEXT("The truck isn't here any more.")) : FString::Printf(TEXT("Bay %d is empty. Bring a truck into its painted lines, or pick another bay from the drop-down."), D->Board().Bay), 15, true));
		return L;
	}
	const FString TruckKey = D->KeyOf(T);
	const std::string TK = PanelU8(TruckKey), Kind = PanelU8(T->Kind.ToString().ToLower());
	const Vehicle V = UDIDiagnosisSubsystem::VehicleOf(T);
	const BoardCard* Card = D->CardOf(T);
	if (TruckKey.IsEmpty())
	{
		Line(Words(TEXT("The board is still reading this truck. A moment..."), 14));
		return L;
	}
	if (!Card || Card->K.Symptom.empty())
	{
		Line(Words(FString::Printf(TEXT("%s: what does she do?"), *UDIDiagnosisSubsystem::TitleOf(T)), 18, true, &PanelMarker));
		Line(Words(TEXT("Pick the trouble she has. The board asks the tests that tell its causes apart, one at a time."), 12, false, &PanelGrey));
		for (const Symptom* S : C.SymptomsFor(V))
		{
			const std::string Id = S->Id;
			L->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Button(PanelUtf(S->Title), [this, TK, Kind, Id]() { Send({"symptom", TK, Kind, Id}); })]
				+ SVerticalBox::Slot().AutoHeight().Padding(14.f, 2.f, 0.f, 0.f)[Words(PanelUtf(S->Say), 11, false, &PanelGrey)]
			];
		}
		return L;
	}
	const Symptom* Sy = C.SymptomById(Card->K.Symptom);
	const CardView View = Evaluate(C, Card->K, V);
	const bool bWhole = D->Board().bWhole;
	{
		TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
		Head->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Words(FString::Printf(TEXT("%s: %s"), *UDIDiagnosisSubsystem::TitleOf(T), Sy ? *PanelUtf(Sy->Title).ToLower() : *PanelUtf(Card->K.Symptom)), 18, true, &PanelMarker)];
		Head->AddSlot().AutoWidth()[Button(TEXT("New card"), [this, TK]() { Send({"drop", TK}); }, EDIPanelButton::Minor, false)];
		Line(Head);
		if (Card->K.Round > 0) Line(Words(FString::Printf(TEXT("Put right so far: %d. Tried her again %d time%s."), int32(Card->K.Fixed.size()), Card->K.Round, Card->K.Round == 1 ? TEXT("") : TEXT("s")), 12, false, &PanelGrey));
	}
	// The card as a flow chart, as the board draws it: where it started, each answer, where it is now.
	const FDIFlowSheet Sheet = D->SheetOf(T, !bField);
	{
		TSharedRef<SDIFlowChart> Chart = SNew(SDIFlowChart).Width(960.f).bHeader(false);
		Chart->SetSheet(Sheet);
		Line(Chart, 10.f);
	}
	// What to do once a fault is named: her manual's page, then the board's steps, numbered in orange.
	auto Steps = [&](const Suspect& S) {
		if (Sheet.Manual.Page > 0)
			Line(Words(FString::Printf(TEXT("Workshop manual: page %d%s. The manuals are on the shelf on the west wall, or open it here."), Sheet.Manual.Page,
				Sheet.Manual.Heading.empty() ? TEXT("") : *(TEXT(" (") + PanelUtf(Sheet.Manual.Heading) + TEXT(")"))), 14, true, &PanelMarker), 8.f);
		if (Sheet.Manual.Page > 0)
		{
			// Straight to the page in her book (Manuals/DIManualHands): this panel closes and the book opens there.
			const FName BookKind(*T->Kind.ToString().ToLower());
			const int32 Page = Sheet.Manual.Page;
			Line(Button(FString::Printf(TEXT("Open her manual at page %d"), Page), [this, BookKind, Page]() {
				if (UDIDiagnosisHands* H = Hands.Get())
					if (APawn* P = Cast<APawn>(H->GetOwner())) UDIManualHands::OpenAt(Cast<APlayerController>(P->GetController()), BookKind, Page);
			}, EDIPanelButton::Go, false));
		}
		int32 Num = 1;
		for (const std::string& St : FixSteps(S, Sheet.Manual.Page > 0 ? &Sheet.Manual : nullptr))
		{
			Line(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(PanelOrange).Padding(FMargin(8.f, 2.f))
					[SNew(STextBlock).Text(FText::AsNumber(Num++)).Font(DIBoardPages::Font(13, true)).ColorAndOpacity(PanelEnamel)]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Words(PanelUtf(St), 13)]);
		}
	};
	// A check: its question, why it's asked, where and with what, and a button for each answer.
	auto Ask = [&](const Check& Ch) {
		const std::string CheckId = Ch.Id;
		Line(Words(TEXT("Q: ") + PanelUtf(Ch.Ask), 16, true), 12.f);
		Line(Words(TEXT("Why we ask: ") + PanelUtf(Ch.Why), 12, false, &PanelGrey));
		FString Where = PanelUtf(WhereSay(Ch.Where));
		if (Where.Len() > 0) Where = Where.Left(1).ToUpper() + Where.Mid(1);
		if (!Ch.Tool.empty()) Where += (Where.IsEmpty() ? FString(TEXT("With the ")) : FString(TEXT(", with the "))) + PanelUtf(Ch.Tool);
		if (!Where.IsEmpty()) Line(Words(Where, 12, false, &PanelGrey));
		// (D2: a test done on her writes its own answer here.)
		if (const char* On = DeadIronDiagnosis::TestOnHer(Ch.Id)) Line(Words(TEXT("On her: ") + PanelUtf(On) + TEXT(" It writes itself in."), 12, true, &PanelGrey));
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true);
		for (const Answer& A : Ch.Answers)
		{
			const std::string AnswerId = A.Id;
			Row->AddSlot().Padding(0.f, 4.f, 8.f, 0.f)[Button(PanelUtf(A.Say), [this, TK, CheckId, AnswerId]() { Send({"answer", TK, CheckId, AnswerId}); })];
		}
		Row->AddSlot().Padding(0.f, 4.f, 8.f, 0.f)[Button(TEXT("Can't do this now"), [this, TK, CheckId]() { Send({"skip", TK, CheckId}); }, EDIPanelButton::Minor, false)];
		Line(Row);
	};
	switch (View.State)
	{
	case ECardState::Asking:
		if (bWhole)
		{
			Line(Words(TEXT("The whole chart: every test that could still rule something out, in any order."), 12, false, &PanelGrey));
			for (const Check* Ch : View.Useful) Ask(*Ch);
		}
		else if (View.Next) Ask(*View.Next);
		break;
	case ECardState::Found:
		if (View.Found)
		{
			const std::string Fault = View.Found->Fault;
			Line(Words(FString::Printf(TEXT("Found: %s"), *PanelUtf(View.Found->Name)), 18, true, &PanelRed), 12.f);
			Line(Words(PanelUtf(View.Found->Part), 13));
			Steps(*View.Found);
			Line(Button(TEXT("Fixed it: try her again"), [this, TK, Fault]() { Send({"fixed", TK, Fault}); }, EDIPanelButton::Go));
		}
		break;
	case ECardState::Nothing:
		if (View.Likely)
		{
			// (D6: more than one thing wrong with her at once.)
			const std::string Fault = View.Likely->Fault;
			Line(Words(TEXT("No one fault fits every answer: she may have more than one thing wrong."), 15, true, &PanelRed), 12.f);
			Line(Words(FString::Printf(TEXT("Likeliest first: %s (it explains %d of what was found wrong%s)."), *PanelUtf(View.Likely->Name), View.LikelyExplains,
				View.LikelyAgainst > 0 ? *FString::Printf(TEXT("; %d answer%s against it"), View.LikelyAgainst, View.LikelyAgainst == 1 ? TEXT(" is") : TEXT("s are")) : TEXT("")), 16, true, &PanelRed));
			Line(Words(PanelUtf(View.Likely->Part), 13));
			Line(Words(TEXT("Or take an answer back if one was a guess."), 12, false, &PanelGrey));
			Steps(*View.Likely);
			Line(Button(TEXT("Fixed it: try her again"), [this, TK, Fault]() { Send({"fixed", TK, Fault}); }, EDIPanelButton::Go));
		}
		else Line(Words(TEXT("Nothing on this chart fits those answers. Take an answer back if one was a guess, or start a new card for something else she does."), 15, true, &PanelRed), 12.f);
		break;
	case ECardState::Several:
		Line(Words(TEXT("The tests can't tell these apart. Look at each part in turn; put right the one that's wrong, then try her again."), 14, true, &PanelRed), 12.f);
		for (const Suspect* S : View.In)
		{
			const std::string Fault = S->Fault;
			Line(Button(FString::Printf(TEXT("Fixed the %s: try her again"), *PanelUtf(S->Name).ToLower()), [this, TK, Fault]() { Send({"fixed", TK, Fault}); }, EDIPanelButton::Go));
		}
		break;
	default:
		break;
	}
	// (D6: a suspect still in comes and goes: one sound reading doesn't clear it.)
	if (View.bComesAndGoes && View.State != ECardState::NoSymptom)
		Line(Words(TEXT("Something still suspected comes and goes: a test that reads sound may read otherwise later. Do it again when she's playing up, and change the answer."), 12, false, &PanelGrey), 8.f);
	// The answers so far, who gave them, and how; each can be taken back.
	if (!Card->K.Answers.empty() || !Card->K.Skipped.empty())
	{
		Line(Words(TEXT("Answers so far"), 14, true), 16.f);
		for (const Given& G : Card->K.Answers)
		{
			const Check* Ch = C.CheckById(G.Check);
			const Answer* A = Ch ? Ch->AnswerById(G.Answer) : nullptr;
			const std::string CheckId = G.Check;
			TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox);
			R->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Words(FString::Printf(TEXT("%s  %s  (%s%s)"), Ch ? *PanelUtf(Ch->Ask) : *PanelUtf(G.Check), A ? *PanelUtf(A->Say) : *PanelUtf(G.Answer), *PanelUtf(G.Who),
				G.bByTest ? TEXT(", the test wrote it") : TEXT("")), 12)];
			R->AddSlot().AutoWidth()[Button(TEXT("Take back"), [this, TK, CheckId]() { Send({"clear", TK, CheckId}); }, EDIPanelButton::Minor, false)];
			Line(R);
		}
		for (const std::string& S : Card->K.Skipped)
		{
			const Check* Ch = C.CheckById(S);
			TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox);
			R->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Words(FString::Printf(TEXT("%s  (left for now)"), Ch ? *PanelUtf(Ch->Ask) : *PanelUtf(S)), 12, false, &PanelGrey)];
			R->AddSlot().AutoWidth()[Button(TEXT("Ask it again"), [this, TK, S]() { Send({"clear", TK, S}); }, EDIPanelButton::Minor, false)];
			Line(R);
		}
	}
	// What's still suspected, and what each answer ruled out.
	FString In;
	for (const Suspect* S : View.In) In += (In.IsEmpty() ? TEXT("") : TEXT(", ")) + PanelUtf(S->Name);
	Line(Words(TEXT("Still suspected"), 14, true), 16.f);
	Line(Words(In.IsEmpty() ? FString(TEXT("nothing")) : In, 13, false, &PanelRed));
	if (!View.Out.empty())
	{
		Line(Words(TEXT("Ruled out"), 14, true), 12.f);
		for (size_t I = 0; I < View.Out.size(); ++I)
		{
			const Check* By = I < View.OutBy.size() ? C.CheckById(View.OutBy[I]) : nullptr;
			Line(Words(FString::Printf(TEXT("%s: by \"%s\""), *PanelUtf(View.Out[I]->Name), By ? *PanelUtf(By->Ask) : TEXT("its answer")), 12, false, &PanelGrey));
		}
	}
	return L;
}

TSharedRef<SWidget> SDIDiagnosisPanel::MakeCasebook()
{
	TSharedRef<SVerticalBox> L = SNew(SVerticalBox);
	const UDIDiagnosisSubsystem* D = Hands.IsValid() ? UDIDiagnosisSubsystem::Get(Hands.Get()) : nullptr;
	if (!D) return L;
	const Charts& C = UDIDiagnosisSubsystem::Charts();
	L->AddSlot().AutoHeight()[Words(TEXT("The casebook: every card the team has put right, newest first."), 14, true, &PanelMarker)];
	const std::vector<CaseEntry>& Book = D->Board().Casebook;
	if (Book.empty()) L->AddSlot().AutoHeight().Padding(0.f, 8.f)[Words(TEXT("Nothing yet. Each fault found and put right on a card is written here."), 13, false, &PanelGrey)];
	for (auto It = Book.rbegin(); It != Book.rend(); ++It)
	{
		const Symptom* Sy = C.SymptomById(It->Symptom);
		const Suspect* S = C.SuspectOf(It->Fault);
		FString Kind = PanelUtf(It->Kind);
		if (Kind.Len() > 0) Kind = Kind.Left(1).ToUpper() + Kind.Mid(1);
		L->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Words(FString::Printf(TEXT("The %s %s: %s"), *Kind, Sy ? *PanelUtf(Sy->Title).ToLower() : *PanelUtf(It->Symptom), S ? *PanelUtf(S->Name) : *PanelUtf(It->Fault)), 13, true)]
			+ SVerticalBox::Slot().AutoHeight()[Words(FString::Printf(TEXT("%d answer%s (%d by the tests themselves), worked by %s"), It->Asked, It->Asked == 1 ? TEXT("") : TEXT("s"), It->ByTest,
				It->Who.empty() ? TEXT("the team") : *PanelUtf(It->Who)), 11, false, &PanelGrey)]
		];
	}
	return L;
}

FReply SDIDiagnosisPanel::Close()
{
	if (UDIDiagnosisHands* H = Hands.Get())
		if (APawn* P = Cast<APawn>(H->GetOwner()))
			if (ADIPlayerController* PC = Cast<ADIPlayerController>(P->GetController())) PC->ClosePanel();
	return FReply::Handled();
}

FReply SDIDiagnosisPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Gamepad_FaceButton_Right) return Close();
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}
