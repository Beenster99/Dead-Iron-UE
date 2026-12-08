#include "UI/DIMenus.h"

#include "DeadIron.h"
#include "Contracts/DIContractSubsystem.h"
#include "Sim/Contracts/Contracts.h"
#include "Front/FrontRules.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "Game/DIPlayerState.h"
#include "Game/DISaveGames.h"
#include "Game/DISettings.h"
#include "Map/DIMaps.h"
#include "MapBaker/DIMapBakeJob.h"
#include "Net/DINetVersion.h"
#include "Net/DISession.h"
#include "Weather/DIWeather.h"
#include "Weather/Snow.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "UI/SDIMapPicker.h"
#include "Sim/Map/MapPicker.h"
#include "Sim/Map/BakeProgress.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace DIMenusDetail
{
using EKind = SDIFrontMenu::FRow::EKind;
using EPage = SDIFrontMenu::EPage;

FSlateFontInfo Font(int32 Size, bool bBold = false)
{
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
}

const FLinearColor Panel(0.02f, 0.02f, 0.018f, 0.86f);
const FLinearColor RowOn(0.95f, 0.62f, 0.18f, 0.22f);
const FLinearColor RowOff(0.f, 0.f, 0.f, 0.f);
const FLinearColor Ink(0.92f, 0.90f, 0.84f);
const FLinearColor Dim(0.62f, 0.60f, 0.55f);
const FLinearColor Off(0.40f, 0.39f, 0.36f);
const FLinearColor Warn(1.0f, 0.62f, 0.25f);
// The bake's bars: an empty bar's groove, a filling bar, a finished stage's.
const FLinearColor Groove(1.f, 1.f, 1.f, 0.10f);
const FLinearColor Fill(0.95f, 0.62f, 0.18f, 1.f);
const FLinearColor FillDone(0.55f, 0.70f, 0.38f, 1.f);

FString Pct(float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100.0f)); }
FString OnOff(bool B) { return B ? TEXT("On") : TEXT("Off"); }
int32 Wrap(int32 V, int32 N) { return N <= 0 ? 0 : ((V % N) + N) % N; }
float StepF(float V, int32 Dir, float By, float Lo, float Hi) { return FMath::Clamp(FMath::RoundToFloat(V / By + Dir) * By, Lo, Hi); }
const int32 FrameCaps[] = {0, 30, 60, 90, 120, 144, 165, 240};
const float MouseSpeeds[] = {0.1f, 0.2f, 0.3f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 3.0f, 5.0f, 7.5f, 10.0f};
FString Utf8(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }

// The menu up now, for the hands-off check.
TWeakPtr<SDIFrontMenu>& Current()
{
	static TWeakPtr<SDIFrontMenu> C;
	return C;
}

// Whether this run is the menus' hands-off check (its settings and games are never the player's).
bool IsMenuTest() { return FDISettings::IsMenuTest(); }

ADIWeather* WeatherOf(UWorld* World) { return World ? ADIWeather::Get(World) : nullptr; }

// ---- The hands-off check: a ticker that outlives the maps, each step done by the menu up then ----
struct FMenuTest
{
	TArray<FString> Steps;
	double Wait = 3.0;        // the title up and settled first
	double Trying = 0.0;      // how long the step now has waited for a menu
	int32 Failures = 0, Done = 0;
	bool bQuit = false;
	FTSTicker::FDelegateHandle Handle;

	static FMenuTest& Get()
	{
		static FMenuTest T;
		return T;
	}
	static ADIPlayerController* PC()
	{
		if (!GEngine) return nullptr;
		for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
			if (UWorld* W = Ctx.World())
				if (W->IsGameWorld())
					if (ADIPlayerController* P = Cast<ADIPlayerController>(W->GetFirstPlayerController())) return P;
		return nullptr;
	}
	void Fail(const FString& Step, const FString& Why)
	{
		++Failures;
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED title %s: %s"), *Step, *Why);
	}
	void Start()
	{
		FString Text;
		if (!FParse::Value(FCommandLine::Get(), TEXT("DITitleTest="), Text, false) || Handle.IsValid()) return;
		Text.ParseIntoArray(Steps, TEXT(","), true);
		for (FString& S : Steps) S.TrimStartAndEndInline();
		bQuit = Steps.Contains(TEXT("quit"));
		UE_LOG(LogDeadIron, Display, TEXT("title: test steps: %s (games in slots %s_N)"), *FString::Join(Steps, TEXT(", ")), *UDISaveGames::SlotBase());
		Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float Dt) { return Tick(Dt); }));
	}
	bool Tick(float Dt)
	{
		Wait -= Dt;
		if (Wait > 0.0) return true;
		if (Steps.IsEmpty())
		{
			if (Failures == 0) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS title (%d steps)"), Done); }
			else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED title: %d of %d steps failed"), Failures, Done); }
			return false;
		}
		const FString Step = Steps[0];
		const FString Why = Run(Step);
		if (Why == TEXT("wait")) return true;   // (it set its own wait)
		if (!Why.IsEmpty() && Trying < 15.0)
		{
			Trying += Dt;   // no menu yet (a map loading): again next frame
			return true;
		}
		if (!Why.IsEmpty()) Fail(Step, Why);
		else { UE_LOG(LogDeadIron, Display, TEXT("title: step %s done"), *Step); }
		if (!Steps.IsEmpty()) Steps.RemoveAt(0);   // (the quit step empties the list itself)
		++Done;
		Trying = 0.0;
		Wait = 1.5;
		return true;
	}
	FString Run(const FString& Step)
	{
		ADIPlayerController* P = PC();
		UWorld* W = P ? P->GetWorld() : nullptr;
		FString Key, Value;
		if (!Step.Split(TEXT(":"), &Key, &Value)) Key = Step;
		if (Key == TEXT("quit"))
		{
			UE_LOG(LogDeadIron, Display, TEXT("title: test done (%d failed), quitting"), Failures);
			if (Failures == 0) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS title (%d steps)"), Done); }
			else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED title: %d of %d steps failed"), Failures, Done); }
			Steps.Reset();
			FPlatformMisc::RequestExit(false, TEXT("DITitleTest"));
			return FString();
		}
		if (Key == TEXT("wait"))
		{
			Steps[0] = TEXT("waited");
			Wait = FCString::Atof(*Value);
			return TEXT("wait");
		}
		if (Key == TEXT("waited")) return FString();
		if (Key == TEXT("wipe"))
		{
			for (const UDISaveGames::FSaved& S : UDISaveGames::SavedGames()) UDISaveGames::Delete(S.Slot);
			return FString();
		}
		if (Key == TEXT("pause"))
		{
			if (!P || P->IsTitleUp()) return TEXT("no game to pause");
			if (!P->IsMenuUp()) P->TogglePause();
			return P->IsMenuUp() ? FString() : FString(TEXT("the Esc menu didn't come up"));
		}
		if (Key == TEXT("resume"))
		{
			if (P && P->IsMenuUp() && !P->IsTitleUp()) P->ClosePause();
			return FString();
		}
		if (Key == TEXT("closehelp"))
		{
			if (!P || !P->IsHelpUp()) return TEXT("help isn't up");
			P->CloseHelp();
			return FString();
		}
		if (Key == TEXT("bind"))
		{
			FString Id, KeyName;
			if (!Value.Split(TEXT("="), &Id, &KeyName)) return TEXT("bind:<action>=<key>");
			if (KeyName.StartsWith(TEXT("pad:")))
			{
				// bind:<action>=pad:[LB+]<Gamepad key>: its controller button (on foot, or its only place).
				FString K = KeyName.RightChop(4);
				FDIPadKey Pad;
				Pad.bLB = K.RemoveFromStart(TEXT("LB+"));
				Pad.Key = FKey(FName(*K));
				for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
					if (Id == FDIKeys::Action((EDIKey)I).Id)
					{
						FDIKeys::SetPad((EDIKey)I, false, Pad);
						UE_LOG(LogDeadIron, Display, TEXT("title: %s's controller button now %s%s"), *Id, *FDIKeys::PadText((EDIKey)I),
							FDIKeys::Clash((EDIKey)I).IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (shares a button with %s)"), *FDIKeys::Clash((EDIKey)I)));
						return FDIKeys::GetPad((EDIKey)I) == Pad ? FString() : FString(TEXT("the button didn't take"));
					}
				return TEXT("no such action");
			}
			for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
				if (Id == FDIKeys::Action((EDIKey)I).Id)
				{
					FDIKeys::Set((EDIKey)I, 0, FKey(FName(*KeyName)));
					const FString Now = FDIKeys::Text((EDIKey)I);
					UE_LOG(LogDeadIron, Display, TEXT("title: %s now %s%s"), *Id, *Now,
						FDIKeys::Clash((EDIKey)I).IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (shares a key with %s)"), *FDIKeys::Clash((EDIKey)I)));
					return FDIKeys::Get((EDIKey)I, 0) == FKey(FName(*KeyName)) ? FString() : FString(TEXT("the key didn't take"));
				}
			return TEXT("no such action");
		}
		if (Key == TEXT("expect")) return Expect(W, Value);
		TSharedPtr<SDIFrontMenu> M = Current().Pin();
		if (!M.IsValid() || !P || !P->IsMenuUp()) return TEXT("no menu up");
		return M->RunTestStep(Step);
	}
	FString Expect(UWorld* W, const FString& What)
	{
		FString Name, Want;
		What.Split(TEXT("="), &Name, &Want);
		ADIWeather* Wx = WeatherOf(W);
		FString Have;
		bool bOk = false;
		if (Name == TEXT("saves"))
		{
			Have = FString::FromInt(UDISaveGames::SavedGames().Num());
			bOk = Have == Want;
		}
		else if (Name == TEXT("weather"))
		{
			if (!Wx) return TEXT("no weather in this level");
			Have = UTF8_TO_TCHAR(DeadIronSim::WeatherKey(Wx->GetNow().Kind));
			bOk = Have == Want;
		}
		else if (Name == TEXT("timescale"))
		{
			if (!Wx) return TEXT("no weather in this level");
			Have = FString::Printf(TEXT("%.3f"), Wx->GetTimeScale());
			bOk = FMath::Abs(Wx->GetTimeScale() - FCString::Atof(*Want)) < 0.01f;
		}
		else if (Name == TEXT("clock"))
		{
			if (!Wx) return TEXT("no weather in this level");
			Have = Utf8(DeadIronFront::ClockText(Wx->ClockHour()));
			bOk = FMath::Abs(FMath::Fmod(Wx->ClockHour() - FCString::Atof(*Want) + 36.0, 24.0) - 12.0) < 0.5;
		}
		else if (Name == TEXT("date"))
		{
			if (!Wx) return TEXT("no weather in this level");
			const DeadIronSim::FEstateCalendar& C = DeadIronSim::EstateCalendar();
			const DeadIronSim::FEstateClock Clock = Wx->GetClock();
			Have = Utf8(DeadIronFront::DateText(Clock.Year(C), Clock.DayOfYear(C)));
			bOk = Have == Want.Replace(TEXT("_"), TEXT(" "));
		}
		else if (Name == TEXT("key"))
		{
			FString Id, KeyName;
			Want.Split(TEXT("/"), &Id, &KeyName);
			for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
				if (Id == FDIKeys::Action((EDIKey)I).Id) Have = FDIKeys::Get((EDIKey)I, 0).ToString();
			bOk = Have == KeyName;
		}
		else if (Name == TEXT("pad"))
		{
			// expect:pad=<action>/<its button's name, _ for spaces> ("Starter/LB_+_X").
			FString Id, Want2;
			Want.Split(TEXT("/"), &Id, &Want2);
			for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
				if (Id == FDIKeys::Action((EDIKey)I).Id) Have = FDIKeys::PadText((EDIKey)I);
			bOk = Have == Want2.Replace(TEXT("_"), TEXT(" "));
		}
		else if (Name == TEXT("purse") || Name == TEXT("tier"))
		{
			const UDIContractSubsystem* Con = UDIContractSubsystem::Get(W);
			if (!Con) return TEXT("no contracts in this level");
			Have = FString::FromInt(Name == TEXT("purse") ? Con->Purse() : Con->TierOpen());
			bOk = Have == Want;
		}
		else if (Name == TEXT("cvar"))
		{
			// expect:cvar=<console variable>/<number>: a setting reached the engine (to 0.01).
			FString Var, Num;
			Want.Split(TEXT("/"), &Var, &Num);
			const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*Var);
			Have = V ? FString::Printf(TEXT("%.2f"), V->GetFloat()) : FString(TEXT("(no such variable)"));
			bOk = V && FMath::Abs(V->GetFloat() - FCString::Atof(*Num)) < 0.01f;
		}
		else if (Name == TEXT("page"))
		{
			TSharedPtr<SDIFrontMenu> M = Current().Pin();
			Have = M.IsValid() ? M->PageTitle() : FString(TEXT("(no menu)"));
			bOk = Have.Equals(Want.Replace(TEXT("_"), TEXT(" ")), ESearchCase::IgnoreCase);
		}
		else if (Name == TEXT("playing"))
		{
			ADIPlayerController* P = PC();
			Have = P && P->GetPawn() && !P->IsTitleUp() ? FString(TEXT("yes")) : FString(TEXT("no"));
			bOk = Have == Want;
		}
		else return TEXT("unknown expectation");
		UE_LOG(LogDeadIron, Display, TEXT("title: expect %s = %s: have %s, %s"), *Name, *Want, *Have, bOk ? TEXT("ok") : TEXT("WRONG"));
		if (!bOk) Fail(TEXT("expect:") + What, FString::Printf(TEXT("have %s"), *Have));
		return FString();
	}
};
} // namespace DIMenusDetail

using namespace DIMenusDetail;

// ---- The widget ----

UDISession* SDIFrontMenu::Session() const
{
	return Owner.IsValid() ? UDISession::Get(Owner.Get()) : nullptr;
}

UWorld* SDIFrontMenu::World() const
{
	return Owner.IsValid() ? Owner->GetWorld() : nullptr;
}

bool SDIFrontMenu::IsClient() const
{
	const UWorld* W = World();
	return W && W->GetNetMode() == NM_Client;
}

bool SDIFrontMenu::IsHostOrSolo() const
{
	const UWorld* W = World();
	return W && W->GetNetMode() != NM_Client && InGame();
}

void SDIFrontMenu::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	bTitle = InArgs._Title;
	Page = bTitle ? EPage::Main : EPage::Pause;
	if (UDISession* S = Session())
	{
		Address = S->LastAddress;
		if (bTitle)
		{
			S->LeaveSession();   // back from a game: we're not in it any more
			S->StartMap.Reset();
			if (UDISaveGames* Saves = UDISaveGames::Get(Owner.Get())) Saves->EndGame();
		}
	}
	NameEdit = FDISettings::Get().Name;
	if (bTitle) ReadGames();   // (for Continue)

	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	Col->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(Font(40, true)).ColorAndOpacity(Ink)
			.Text_Lambda([this]() { return FText::FromString(Page == EPage::Main || Page == EPage::Pause ? FString(TEXT("DEAD IRON")) : PageTitle()); })
		];
	Col->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
		[
			SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Dim)
			.Text_Lambda([this]() {
				return FText::FromString(Page == EPage::Main || Page == EPage::Pause ? DINetVersion::BuildName() : FString(TEXT("DEAD IRON")));
			})
		];
	Col->AddSlot().AutoHeight()
		[
			SNew(SBox).MaxDesiredHeight(660.f).WidthOverride(PanelWidth)
			[
				SAssignNew(Scroll, SScrollBox)
				+ SScrollBox::Slot()[SAssignNew(List, SVerticalBox)]
			]
		];
	// The picked row's hint, then any note or problem, then the keys. The hint changes as the mouse moves
	// over the rows, so its box has a fixed size: the menu never moves on hover (wrapped text sized by
	// its own width made the panel, centred on the screen, grow and shift).
	Col->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(PanelWidth).HeightOverride(64.f).Clipping(EWidgetClipping::ClipToBounds)
			[
				SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Ink).AutoWrapText(true)
				.Text_Lambda([this]() {
					if (ListenAction >= 0)
					{
						if (ListenSlot >= FDIKeys::Slots)
							return FText::FromString(FString::Printf(TEXT("Press the controller's new button for \"%s\"%s (hold LB first for an LB combo). Esc or Delete on the keyboard, or wait ten seconds, to stop."),
								FDIKeys::Action((EDIKey)ListenAction).Label, FDIKeys::PadSlots((EDIKey)ListenAction) == 2 ? (ListenSlot == FDIKeys::Slots ? TEXT(" on foot") : TEXT(" driving")) : TEXT("")));
						return FText::FromString(FString::Printf(TEXT("Press the new key or mouse button for \"%s\" (slot %d). Esc cancels, Delete clears it."),
							FDIKeys::Action((EDIKey)ListenAction).Label, ListenSlot + 1));
					}
					return FText::FromString(Rows.IsValidIndex(Selected) ? Rows[Selected].Hint : FString());
				})
			]
		];
	Col->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(PanelWidth)
			[
				SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Warn).AutoWrapText(true)
				.Text_Lambda([this]() {
					TArray<FString> Lines;
					if (!Busy.IsEmpty()) Lines.Add(Busy);
					if (!Note.IsEmpty()) Lines.Add(Note);
					if (const UDISession* S = Session())
						if (!S->Status.IsEmpty()) Lines.Add(S->Status);
					return FText::FromString(FString::Join(Lines, TEXT("\n")));
				})
			]
		];
	Col->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Dim)
			.Text_Lambda([this]() {
				const FString Help = FDIKeys::Text(EDIKey::Help);
				const bool bTop = Page == EPage::Main || Page == EPage::Pause;
				return FText::FromString(FString::Printf(TEXT("Up / Down  pick     Left / Right  change     Enter  choose     Esc  %s     %s  help"),
					bTop ? (bTitle ? TEXT("-") : TEXT("resume")) : TEXT("back"), *Help));
			})
		];

	// Make a Map > Pick on a map: OpenStreetMap's Britain to the right of the panel (UI/SDIMapPicker).
	SAssignNew(Picker, SDIMapPicker)
		.SizeM([this]() { return BakeSize; })
		.Shorten([this]() { return BakeShorten; })
		.OnPick([this]() { Refresh(); });
	ChildSlot
		[
			SNew(SBox).HAlign(HAlign_Fill).VAlign(VAlign_Center).Padding(FMargin(80.f, 40.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(PanelBox, SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(Panel)
					.Padding(FMargin(32.f, 26.f))
					[
						Col
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(24.f, 0.f, 0.f, 0.f))
				[
					SNew(SBox).HeightOverride(760.f).Visibility_Lambda([this]() { return Page == EPage::PickPlace ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						Picker.ToSharedRef()
					]
				]
			]
		];
	Refresh();
	LogPage();
	if (IsMenuTest()) FMenuTest::Get().Start();
}

FString SDIFrontMenu::PageTitle() const
{
	switch (Page)
	{
	case EPage::Main: return TEXT("DEAD IRON");
	case EPage::Pause: return TEXT("PAUSED");
	case EPage::Solo: return TEXT("START SOLO");
	case EPage::Host: return TEXT("HOST GAME");
	case EPage::Join: return TEXT("JOIN GAME");
	case EPage::Load: return bHosting ? TEXT("HOST GAME  ·  LOAD GAME") : TEXT("START SOLO  ·  LOAD GAME");
	case EPage::Delete: return TEXT("START SOLO  ·  DELETE GAME");
	case EPage::Confirm: return Games.IsValidIndex(DeleteIndex) ? FString::Printf(TEXT("DELETE %s?"), *Games[DeleteIndex].Name.ToUpper()) : FString(TEXT("DELETE?"));
	case EPage::Settings: return TEXT("SETTINGS");
	case EPage::Graphics: return TEXT("SETTINGS  ·  GRAPHICS");
	case EPage::Sound: return TEXT("SETTINGS  ·  SOUND");
	case EPage::Gameplay: return TEXT("SETTINGS  ·  GAMEPLAY");
	case EPage::Controller: return TEXT("SETTINGS  ·  CONTROLLER");
	case EPage::Keys: return TEXT("KEY BINDINGS");
	case EPage::PadCheck: return TEXT("CONTROLLER CHECK");
	case EPage::Profile: return TEXT("SETTINGS  ·  PROFILE");
	case EPage::Debug: return TEXT("SETTINGS  ·  DEBUG");
	case EPage::MakeMap: return TEXT("MAKE A MAP");
	case EPage::MyMaps: return TEXT("MAKE A MAP  ·  MY MAPS");
	case EPage::PickPlace: return TEXT("MAKE A MAP  ·  PICK THE PLACE");
	case EPage::MapOne:
	{
		const FDIMapInfo* M = FDIMaps::Find(MapId);
		return M ? M->Name.ToUpper() : FString(TEXT("MY MAPS"));
	}
	case EPage::ImportMap: return TEXT("MAKE A MAP  ·  IMPORT");
	}
	return FString();
}

void SDIFrontMenu::LogPage() const
{
	TArray<FString> Labels;
	for (const FRow& R : Rows)
		if (R.Kind != EKind::Note) Labels.Add(R.Value.IsEmpty() ? R.Label : FString::Printf(TEXT("%s [%s]"), *R.Label, *R.Value));
	UE_LOG(LogDeadIron, Display, TEXT("title: page %s: %s"), *PageTitle(), *FString::Join(Labels, TEXT(" | ")));
}

void SDIFrontMenu::GoTo(EPage To)
{
	SelectedOn.Add((uint8)Page, Selected);
	if (To != Page) Stack.Add(Page);
	Page = To;
	Note.Reset();
	ListenAction = -1;
	if (To == EPage::Load || To == EPage::Delete)
	{
		ReadGames();
		if (Games.IsEmpty()) Note = TEXT("No saved games yet: start a New Game");
		Selected = 0;
	}
	else if (To == EPage::Confirm) Selected = 1;   // on "Keep it"
	if (To == EPage::PickPlace && Picker && !Picker->HasPick())
	{
		// (A place picked before, as a grid reference: start there.)
		double E, N;
		if (DeadIronSim::MapPicker::ParseGridRef(TCHAR_TO_UTF8(*BakePlace), E, N)) Picker->LookAtPick(E, N);
	}
	else Selected = SelectedOn.FindRef((uint8)To);
	if (UDISession* S = Session()) S->Status.Reset();
	Refresh();
	Move(0);
	LogPage();
}

void SDIFrontMenu::Back()
{
	if (ListenAction >= 0)
	{
		ListenAction = -1;
		Refresh();
		return;
	}
	if (Page == EPage::Profile) Changed();   // leaving the name keeps it
	if (Stack.IsEmpty())
	{
		if (!bTitle)
			if (ADIPlayerController* PC = Owner.Get()) PC->ClosePause();
		return;
	}
	const EPage To = Stack.Pop();
	SelectedOn.Add((uint8)Page, Selected);
	Page = To;
	Note.Reset();
	Selected = SelectedOn.FindRef((uint8)To);
	if (To == EPage::Load || To == EPage::Delete) ReadGames();
	Refresh();
	Move(0);
	LogPage();
}

void SDIFrontMenu::ReadGames()
{
	Games.Reset();
	const FTimespan ToLocal = FDateTime::Now() - FDateTime::UtcNow();
	const TArray<UDISession::FMapChoice> Maps = UDISession::Maps();
	for (const UDISaveGames::FSaved& G : UDISaveGames::SavedGames())
	{
		FGame R;
		R.Slot = G.Slot;
		R.Name = FString::Printf(TEXT("Game %d"), G.Number);
		R.When = (G.SavedUtc + ToLocal).ToString(TEXT("%d %b %Y, %H:%M"));
		FString MapName = FPackageName::GetShortName(G.Map);
		for (const UDISession::FMapChoice& M : Maps)
			if (M.Path == G.Map) MapName = M.Name;
		const int32 Minutes = FMath::RoundToInt(G.PlayedSeconds / 60.0);
		R.Hint = G.bReadable ? FString::Printf(TEXT("%s: %s, %s in the game, played %dh %02dm"), *R.Name, *MapName, *G.InGameWhen, Minutes / 60, Minutes % 60)
							 : FString::Printf(TEXT("%s couldn't be read"), *R.Name);
		Games.Add(R);
	}
}

void SDIFrontMenu::StartGame(const FString& Slot, bool bNew)
{
	UDISession* S = Session();
	UDISaveGames* Saves = UDISaveGames::Get(Owner.Get());
	if (!S || !Saves) return;
	if (bNew) Saves->UseNewGame();
	else Saves->UseSaved(Slot);
	S->StartMap = S->ChosenMap();
	if (!bNew)
	{
		const FString Map = Saves->MapOf(Slot);
		for (const UDISession::FMapChoice& M : UDISession::Maps())
			if (M.Path == Map) S->StartMap = Map;
	}
	UE_LOG(LogDeadIron, Display, TEXT("title: %s %s game (slot %s) on %s"), bHosting ? TEXT("hosting") : TEXT("solo,"), bNew ? TEXT("a new") : TEXT("a loaded"),
		*Saves->CurrentSlot(), *S->StartMap);
	if (bHosting)
	{
		Busy = TEXT("Loading, then waiting for friends...");
		S->Host();
	}
	else
	{
		Busy = TEXT("Loading...");
		S->PlaySolo();
	}
}

void SDIFrontMenu::OpenHelp(const TCHAR* Topic)
{
	// (Next frame: the help takes this menu down, so not from inside its own click.)
	TWeakObjectPtr<ADIPlayerController> PC = Owner;
	const FString T = Topic;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([PC, T](float) {
		if (ADIPlayerController* P = PC.Get()) P->OpenHelp(T);
		return false;
	}));
}

void SDIFrontMenu::Changed()
{
	FDISettings& S = FDISettings::Get();
	if (Page == EPage::Profile)
	{
		S.Name = NameEdit.TrimStartAndEnd().Left(20);
		if (UDISession* Sess = Session()) Sess->SetPlayerName(S.Name);
	}
	if (!IsMenuTest()) S.Save();
	S.Apply(World());
	// The look speeds, the steering and the field of view are in the controls' mappings: remade.
	FDIKeys::OnChanged().Broadcast();
	Refresh();
}

TArray<SDIFrontMenu::FRow> SDIFrontMenu::BuildRows()
{
	TArray<FRow> R;
	FDISettings& S = FDISettings::Get();
	UDISession* Sess = Session();
	UWorld* W = World();
	ADIWeather* Wx = InGame() ? WeatherOf(W) : nullptr;
	const bool bClient = IsClient();

	auto Add = [&R](EKind Kind, const FString& Label, const FString& Value, const FString& Hint) -> FRow& {
		FRow Row;
		Row.Kind = Kind;
		Row.Label = Label;
		Row.Value = Value;
		Row.Hint = Hint;
		return R.Add_GetRef(MoveTemp(Row));
	};
	auto Action = [&Add](const FString& Label, const FString& Hint, TFunction<void()> Choose) -> FRow& {
		FRow& Row = Add(EKind::Action, Label, FString(), Hint);
		Row.Choose = MoveTemp(Choose);
		return Row;
	};
	auto Heading = [&Add](const FString& Words) { Add(EKind::Heading, Words, FString(), FString()); };
	auto Info = [&Add](const FString& Words) { Add(EKind::Note, Words, FString(), FString()); };
	// A choice of several: Left / Right (or Enter, or its arrows) steps it; then it's saved and put on the game.
	auto Setting = [this, &Add](const FString& Label, const FString& Value, const FString& Hint, TFunction<void(int32)> Step) -> FRow& {
		FRow& Row = Add(EKind::Choice, Label, Value, Hint);
		Row.Step = [this, Step](int32 D) { Step(D); Changed(); };
		Row.Choose = [this, Step]() { Step(1); Changed(); };
		return Row;
	};
	auto Toggle = [this, &Add](const FString& Label, bool& V, const FString& Hint, TFunction<void()> Then = nullptr) -> FRow& {
		bool* Ptr = &V;
		FRow& Row = Add(EKind::Toggle, Label, OnOff(V), Hint);
		Row.bOn = V;
		Row.Choose = [this, Ptr, Then]() { *Ptr = !*Ptr; if (Then) Then(); Changed(); };
		Row.Step = [this, Ptr, Then](int32) { *Ptr = !*Ptr; if (Then) Then(); Changed(); };
		return Row;
	};
	// A slider: dragged (saved when let go), or stepped with Left / Right.
	auto Slide = [this, &Add](const FString& Label, const FString& Value, const FString& Hint, float Frac, TFunction<void(int32)> StepBy,
					 TFunction<void(float)> SetTo) -> FRow& {
		FRow& Row = Add(EKind::Slider, Label, Value, Hint);
		Row.Frac = FMath::Clamp(Frac, 0.0f, 1.0f);
		Row.Step = [this, StepBy](int32 D) { StepBy(D); Changed(); };
		Row.SetFrac = MoveTemp(SetTo);
		return Row;
	};
	auto SettingF = [&Slide](const FString& Label, const FString& Value, const FString& Hint, float& V, float Lo, float Hi, float By) -> FRow& {
		float* Ptr = &V;
		return Slide(Label, Value, Hint, (V - Lo) / (Hi - Lo), [Ptr, Lo, Hi, By](int32 D) { *Ptr = StepF(*Ptr, D, By, Lo, Hi); },
			[Ptr, Lo, Hi, By](float F) { *Ptr = FMath::Clamp(FMath::RoundToFloat(FMath::Lerp(Lo, Hi, F) / By) * By, Lo, Hi); });
	};
	auto Disable = [&R](const FString& Why) {
		FRow& Last = R.Last();
		Last.bDisabled = true;
		Last.Choose = nullptr;
		Last.Step = nullptr;
		Last.SetFrac = nullptr;
		for (FRow::FCell& C : Last.Cells) C.Step = nullptr;
		if (!Why.IsEmpty()) Last.Hint += Why;
	};
	auto Back = [this, &Action]() { Action(TEXT("Back"), FString(), [this]() { this->Back(); }); };
	auto MapRow = [this, &Setting, &Add, &Disable, Sess]() {
		TArray<UDISession::FMapChoice> Maps = UDISession::Maps();
		// (A map you made can be hosted: friends' games fetch it from yours when they join, MapBaker/DIMapTransfer.)
		if (!Sess || Maps.Num() == 0) return;
		if (Maps.Num() < 2)
		{
			// (Shown even with one, so you can see where you'll be.)
			Add(EKind::Choice, TEXT("Map"), Maps[0].Name, Maps[0].Hint + TEXT(". The other maps appear here once they're built into the game"));
			Disable(FString());
			return;
		}
		int32 At = 0;
		for (int32 I = 0; I < Maps.Num(); ++I)
			if (Maps[I].Path == Sess->ChosenMap()) At = I;
		Setting(TEXT("Map"), Maps[At].Name, Maps[At].Hint + TEXT(". A loaded game goes back to its own map"), [Sess, Maps, At](int32 D) {
			Sess->ChooseMap(Maps[Wrap(At + D, Maps.Num())].Path);
		});
	};

	switch (Page)
	{
	case EPage::Main:
		if (Games.Num() > 0)
		{
			// Straight back in: the newest saved game, alone.
			FRow& Row = Action(TEXT("Continue"), FString::Printf(TEXT("Carry on with %s, on your own: %s"), *Games[0].Name, *Games[0].Hint), [this]() {
				bHosting = false;
				if (Games.Num() > 0) StartGame(Games[0].Slot, false);
			});
			Row.Side = Games[0].Name;
		}
		Action(TEXT("Start Solo"), TEXT("Out on your own: pick the map, then a new game, or carry on with a saved one"), [this]() { bHosting = false; GoTo(EPage::Solo); });
		Action(TEXT("Host Game"), FString::Printf(TEXT("Open your game to friends: they join with your address%s or a friend code. The game asks your router to open the port itself, and Esc in the game shows what to tell them"),
			Sess && !Sess->LocalAddress().IsEmpty() ? *FString::Printf(TEXT(" (%s at home)"), *Sess->LocalAddress()) : TEXT("")),
			[this]() { bHosting = true; GoTo(EPage::Host); });
		Action(TEXT("Join Game"), TEXT("Join a friend's game by their address, their friend code, or from the games on this network"), [this]() { GoTo(EPage::Join); });
		Action(TEXT("Make a Map"), TEXT("Bake a map of a real place in Britain: type a place, pick the size, and the game makes it from the land's survey and the map of it"),
			[this]() { GoTo(EPage::MakeMap); });
		Action(TEXT("Settings"), TEXT("Graphics, sound, gameplay (the date, time and weather), controller and key bindings, and your name and colour"), [this]() { GoTo(EPage::Settings); });
		Action(TEXT("Help"), FString::Printf(TEXT("The game's manual: how to play, every key, the menus (%s anywhere)"), *FDIKeys::Text(EDIKey::Help)), [this]() { OpenHelp(TEXT("menus")); });
		Action(TEXT("Exit"), FString(), [this]() { UKismetSystemLibrary::QuitGame(Owner.Get(), Owner.Get(), EQuitPreference::Quit, false); });
		break;
	case EPage::Solo:
	case EPage::Host:
	{
		const bool bHost = Page == EPage::Host;
		MapRow();
		Action(TEXT("New Game"), bHost ? TEXT("A new game open to friends, starting on the date, at the time and in the weather Settings > Gameplay has")
									   : TEXT("A new game, starting on the date, at the time and in the weather Settings > Gameplay has. Your other games are kept"),
			[this]() { StartGame(FString(), true); });
		Action(TEXT("Load Game"), bHost ? TEXT("Carry on with a saved game, open to friends") : TEXT("Carry on with a saved game"), [this]() { GoTo(EPage::Load); });
		if (!bHost) Action(TEXT("Delete Game"), TEXT("Remove a saved game for good (it asks first)"), [this]() { GoTo(EPage::Delete); });
		if (bHost && Sess)
		{
			FRow& Row = Add(EKind::Toggle, TEXT("Open my router"), OnOff(Sess->bOpenRouter),
				TEXT("Asks your router to open the game's port (UPnP) so friends on the internet can join by your address. Not needed for friend codes or games on this network"));
			Row.bOn = Sess->bOpenRouter;
			Row.Choose = [this, Sess]() { if (!IsMenuTest()) Sess->SetOpenRouter(!Sess->bOpenRouter); Refresh(); };
			Row.Step = [this, Sess](int32) { if (!IsMenuTest()) Sess->SetOpenRouter(!Sess->bOpenRouter); Refresh(); };
		}
		Back();
		break;
	}
	case EPage::Join:
	{
		{
			FRow& Row = Add(EKind::Text, TEXT("IP address"), FString(),
				TEXT("The host's address: 192.168.1.20 at home, 81.2.3.4:7777, or a name like myyard.ddns.net. Enter joins"));
			Row.Text = &Address;
			Row.Commit = [this, Sess]() { if (Sess && !Address.TrimStartAndEnd().IsEmpty()) Sess->JoinAddress(Address); };
		}
		Action(TEXT("Join"), Address.TrimStartAndEnd().IsEmpty() ? FString(TEXT("Type the address first")) : FString::Printf(TEXT("Join %s"), *Address),
			[this, Sess]() { if (Sess) Sess->JoinAddress(Address); });
		if (Sess && Sess->HasEos())
		{
			FRow& Row = Add(EKind::Text, TEXT("Friend code"), FString(), TEXT("The six letters the host's Esc menu shows: works from anywhere, no router setup. Enter joins"));
			Row.Text = &Code;
			Row.MaxLen = 8;
			Row.Commit = [this, Sess]() { if (Sess && !Code.TrimStartAndEnd().IsEmpty()) Sess->JoinByCode(Code); };
			Action(TEXT("Join with the code"), Code.IsEmpty() ? FString(TEXT("Type the code first")) : FString::Printf(TEXT("Join the game with code %s"), *Code.ToUpper()),
				[this, Sess]() { if (Sess) Sess->JoinByCode(Code); });
		}
		Heading(TEXT("GAMES ON THIS NETWORK"));
		const TArray<UDISession::FLanGame> Lan = Sess ? Sess->GetLanGames() : TArray<UDISession::FLanGame>();
		if (Lan.IsEmpty()) Info(Sess && Sess->IsSearching() ? TEXT("Looking...") : TEXT("None found yet (it looks every few seconds)"));
		for (int32 I = 0; I < Lan.Num(); ++I)
		{
			FRow& Row = Action(FString::Printf(TEXT("%s's game"), *Lan[I].Host), FString::Printf(TEXT("Join %s's game on this network"), *Lan[I].Host),
				[Sess, I]() { if (Sess) Sess->JoinLan(I); });
			Row.Side = FString::Printf(TEXT("%d of %d, %d ms"), Lan[I].Players, Lan[I].MaxPlayers, Lan[I].PingMs);
		}
		Back();
		break;
	}
	case EPage::Load:
	case EPage::Delete:
		for (int32 I = 0; I < Games.Num(); ++I)
		{
			const bool bDelete = Page == EPage::Delete;
			FRow& Row = Action(Games[I].Name, Games[I].Hint + (bDelete ? TEXT(". Choose it to delete it (it asks first)") : TEXT("")), [this, I, bDelete]() {
				if (!Games.IsValidIndex(I)) return;
				if (bDelete)
				{
					DeleteIndex = I;
					GoTo(EPage::Confirm);
				}
				else StartGame(Games[I].Slot, false);
			});
			Row.Side = Games[I].When;
		}
		Back();
		break;
	case EPage::Confirm:
		Action(TEXT("Delete it"), TEXT("Gone for good: this can't be undone"), [this]() {
			if (Games.IsValidIndex(DeleteIndex))
			{
				const FString Name = Games[DeleteIndex].Name;
				UDISaveGames::Delete(Games[DeleteIndex].Slot);
				this->Back();
				ReadGames();
				Note = Name + TEXT(" deleted");
				Refresh();
			}
		});
		Action(TEXT("Keep it"), FString(), [this]() { this->Back(); });
		break;
	case EPage::Pause:
	{
		Action(TEXT("Continue"), FString(), [this]() { if (ADIPlayerController* PC = Owner.Get()) PC->ClosePause(); });
		UDISaveGames* Saves = UDISaveGames::Get(Owner.Get());
		if (!bClient && Saves && !Saves->CurrentSlot().IsEmpty())
		{
			FRow& Row = Action(TEXT("Save game"), TEXT("Saves now (it saves by itself every five minutes and when you leave)"), [this, Saves]() {
				Saves->SaveNow(TEXT("Esc > Save game"));
				Note = Saves->LastSaveNote;
				Refresh();
			});
			Row.Side = Saves->LastSaveNote;
		}
		Action(TEXT("Settings"), TEXT("Graphics, sound, gameplay, controller and key bindings, profile"), [this]() { GoTo(EPage::Settings); });
		Action(TEXT("Help"), FString::Printf(TEXT("The game's manual (%s anywhere)"), *FDIKeys::Text(EDIKey::Help)), [this]() { OpenHelp(TEXT("")); });
		// How friends join (hosting) or who's here.
		if (W && Sess)
		{
			TArray<FString> Lines;
			if (W->GetNetMode() == NM_ListenServer)
			{
				Lines.Add(FString::Printf(TEXT("Hosting on port %d."), UDISession::GamePort()));
				Lines.Append(Sess->JoinInstructions());
			}
			else if (bClient) Lines.Add(TEXT("Connected to a co-op game."));
			else Lines.Add(TEXT("Playing solo (the game is paused)."));
			if (const AGameStateBase* GS = W->GetGameState())
			{
				TArray<FString> Names;
				for (const APlayerState* P : GS->PlayerArray)
					if (P) Names.Add(P->GetPlayerName() + (P->GetPingInMilliseconds() > 0 ? FString::Printf(TEXT(" (%.0f ms)"), P->GetPingInMilliseconds()) : FString()));
				if (Names.Num() > 1) Lines.Add(FString(TEXT("Here: ")) + FString::Join(Names, TEXT(", ")));
			}
			if (Wx)
			{
				const DeadIronSim::FEstateCalendar& C = DeadIronSim::EstateCalendar();
				const DeadIronSim::FEstateClock Clock = Wx->GetClock();
				Lines.Add(FString::Printf(TEXT("%s, %s: %s."), *Utf8(DeadIronFront::DateText(Clock.Year(C), Clock.DayOfYear(C))),
					*Utf8(DeadIronFront::ClockText(Clock.Clock(C))), UTF8_TO_TCHAR(DeadIronSim::WeatherLabel(Wx->GetNow().Kind))));
			}
			for (const FString& L : Lines) Info(L);
		}
		const FText Leave = W && W->GetNetMode() == NM_ListenServer ? FText::FromString(TEXT("End the co-op game and return to title"))
						  : bClient ? FText::FromString(TEXT("Leave the game and return to title")) : FText::FromString(TEXT("Return to title"));
		Action(Leave.ToString(), bClient ? FString(TEXT("The host keeps the game")) : FString(TEXT("Saves the game first")), [this, Sess, Saves]() {
			if (Saves) Saves->SaveNow(TEXT("back to the title"));
			if (Saves) Saves->EndGame();
			if (Sess) Sess->BackToTitle();
		});
		Action(TEXT("Exit game"), bClient ? FString() : FString(TEXT("Saves the game first")), [this, Saves]() {
			if (Saves) Saves->SaveNow(TEXT("exit"));
			UKismetSystemLibrary::QuitGame(Owner.Get(), Owner.Get(), EQuitPreference::Quit, false);
		});
		break;
	}
	case EPage::Settings:
		// Torque Shed's Settings tabs.
		Action(TEXT("Graphics"), TEXT("Quality, screen, field of view, upscaling, holding 60 fps, anti-aliasing, shadows, lighting, fog, clouds, bloom"), [this]() { GoTo(EPage::Graphics); });
		Action(TEXT("Sound"), TEXT("Everything, the engines, the tools and the world around"), [this]() { GoTo(EPage::Sound); });
		Action(TEXT("Gameplay"), TEXT("The date and time of day, the day's length and the weather"), [this]() { GoTo(EPage::Gameplay); });
		Action(TEXT("Controller"), TEXT("Look speeds, invert, the steering stick, key bindings and a controller check"), [this]() { GoTo(EPage::Controller); });
		Action(TEXT("Profile"), TEXT("Your name and colour, as everyone in co-op sees them"), [this]() { GoTo(EPage::Profile); });
		Action(TEXT("Debug"), TEXT("For testing: max my money, max my reputation"), [this]() { GoTo(EPage::Debug); });
		Action(TEXT("Help"), TEXT("What each setting does"), [this]() { OpenHelp(TEXT("settings")); });
		Back();
		break;
	case EPage::Graphics:
	{
		static const TCHAR* Qualities[] = {TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic")};
		static const TCHAR* Modes[] = {TEXT("Fullscreen"), TEXT("Borderless window"), TEXT("Window")};
		static const TCHAR* Scales[] = {TEXT("Native (100%)"), TEXT("Quality (67%)"), TEXT("Balanced (58%)"), TEXT("Performance (50%)"), TEXT("Ultra performance (33%)")};
		auto Level = [&Setting, &S](const FString& Label, int32& V, const FString& Hint) {
			int32* Ptr = &V;
			Setting(Label, V < 0 ? FString::Printf(TEXT("Preset (%s)"), Qualities[S.Quality]) : FString(Qualities[FMath::Clamp(V, 0, 4)]), Hint,
				[Ptr](int32 D) { *Ptr = FMath::Clamp(*Ptr + D, -1, 4); });
		};
		auto Times = [](float V) { return V < 0.005f ? FString(TEXT("Off")) : Pct(V); };
		const bool bCustom = S.Shadows >= 0 || S.Textures >= 0 || S.GlobalIllumination >= 0 || S.Reflections >= 0 || S.Effects >= 0 || S.RainSnow >= 0 || S.Foliage >= 0 ||
							 S.Fog >= 0 || S.Clouds >= 0 || S.PostProcess >= 0 || S.Shading >= 0 || S.Anisotropy >= 0 || !FMath::IsNearlyEqual(S.DrawDistance, 1.0f);
		Heading(TEXT("DISPLAY"));
		Setting(TEXT("Window mode"), Modes[S.WindowMode], TEXT("Borderless (the default) switches away from the game quickest; fullscreen takes the screen to itself"),
			[&S](int32 D) { S.WindowMode = Wrap(S.WindowMode + D, 3); });
		if (Resolutions.IsEmpty())
		{
			TArray<FIntPoint> Found;
			UKismetSystemLibrary::GetSupportedFullscreenResolutions(Found);
			for (const FIntPoint& P : Found)
				if (P.X >= 1280) Resolutions.AddUnique(P);
		}
		{
			const int32 ResAt = Resolutions.IndexOfByKey(S.Resolution);
			Setting(TEXT("Resolution"), ResAt < 0 ? FString(TEXT("Desktop")) : FString::Printf(TEXT("%d x %d"), S.Resolution.X, S.Resolution.Y),
				TEXT("The screen's size in pixels. Desktop is your screen's own. To draw fewer pixels and keep the screen sharp, lower Render resolution instead"),
				[this, &S, ResAt](int32 D) {
					const int32 Next = Wrap(ResAt + 1 + D, Resolutions.Num() + 1) - 1;
					S.Resolution = Next < 0 ? FIntPoint(0, 0) : Resolutions[Next];
				});
		}
		{
			const int32 Screens = FMath::Max(FDISettings::MonitorCount(), 1);
			Setting(TEXT("Monitor"), FDISettings::MonitorName(S.Monitor), TEXT("Which screen the game is on"),
				[&S, Screens](int32 D) { S.Monitor = Wrap(S.Monitor + 1 + D, Screens + 1) - 1; });
		}
		Toggle(TEXT("VSync"), S.bVSync, TEXT("No tearing, but each frame waits for the screen"));
		{
			int32 CapAt = 0;
			for (int32 I = 0; I < (int32)UE_ARRAY_COUNT(FrameCaps); ++I)
				if (FrameCaps[I] == S.FrameCap) CapAt = I;
			Setting(TEXT("Frame rate limit"), S.FrameCap == 0 ? FString(TEXT("Unlimited")) : FString::Printf(TEXT("%d fps"), S.FrameCap),
				TEXT("The most frames a second the game draws: lower keeps the card cooler and quieter. The game aims for 60 or more"),
				[&S, CapAt](int32 D) { S.FrameCap = FrameCaps[Wrap(CapAt + D, (int32)UE_ARRAY_COUNT(FrameCaps))]; });
		}
		if (FDISettings::HdrAvailable()) Toggle(TEXT("HDR"), S.bHdr, TEXT("High dynamic range output, for an HDR screen with HDR turned on in Windows"));
		else
		{
			Add(EKind::Choice, TEXT("HDR"), TEXT("Not available"), TEXT("This screen (or Windows) has no HDR"));
			Disable(FString());
		}
		SettingF(TEXT("Brightness"), Pct(S.Brightness), TEXT("50% to 150%. Set it so the darkest corner of the workshop at night is only just visible"), S.Brightness, 0.5f, 1.5f, 0.05f);
		SettingF(TEXT("Field of view"), FString::Printf(TEXT("%.0f degrees"), S.Fov), TEXT("How wide you see, on foot (60 to 120); the cab's view moves by as much"), S.Fov, 60.0f, 120.0f, 5.0f);
		SettingF(TEXT("Head motion"), Pct(S.HeadMotion), TEXT("Your head moving as you walk, thrown about in the cab, the view widening at speed. 0% holds the view still"), S.HeadMotion, 0.0f, 1.0f, 0.1f);
		SettingF(TEXT("Camera shake"), Pct(S.CameraShake), TEXT("The engine's shudder and the road's jolts through the cab. 0% turns it off"), S.CameraShake, 0.0f, 1.0f, 0.1f);
		Toggle(TEXT("Show frame rate"), S.bFpsCounter, TEXT("Frames a second and the worst frame, at the top left"));

		Heading(TEXT("UPSCALING AND ANTI-ALIASING"));
		const bool bDlss = FDISettings::HasDlss();
		Setting(TEXT("Upscaler"), S.Upscaler == 1 && bDlss ? FString(TEXT("NVIDIA DLSS")) : FString(TEXT("Unreal TSR")),
			bDlss ? TEXT("DLSS on an RTX card: a sharper picture for the same frame rate. TSR works on every card")
				  : TEXT("Unreal's Temporal Super Resolution. DLSS appears here once NVIDIA's DLSS plugin is in the build"),
			[&S, bDlss](int32 D) { S.Upscaler = bDlss ? Wrap(S.Upscaler + D, 2) : 0; });
		const bool bDlssOn = S.Upscaler == 1 && bDlss;
		Setting(TEXT("Render resolution"), bDlssOn && S.UpscaleMode == 0 ? FString(TEXT("DLAA (100%)")) : FString(Scales[S.UpscaleMode]),
			TEXT("How many pixels are drawn before upscaling to the screen: lower gives more frames, Native the sharpest picture"),
			[&S](int32 D) { S.UpscaleMode = FMath::Clamp(S.UpscaleMode + D, 0, 4); });
		Toggle(TEXT("Hold 60 fps"), S.bHold60, TEXT("Dynamic resolution: where the game would drop below 60 frames a second (deep forest, heavy rain), it draws fewer pixels for a moment rather than slow down"));
		{
			static const TCHAR* Aa[] = {TEXT("TSR"), TEXT("TAA"), TEXT("FXAA"), TEXT("Off")};
			Setting(TEXT("Anti-aliasing"), bDlssOn ? FString(TEXT("DLSS")) : FString(Aa[FMath::Clamp(S.AntiAliasing, 0, 3)]),
				TEXT("Smooths jagged edges. TSR looks best, TAA is lighter, FXAA is fastest. With DLSS on, DLSS does it"),
				[&S](int32 D) { S.AntiAliasing = Wrap(S.AntiAliasing + D, 4); });
		}
		SettingF(TEXT("Sharpening"), Times(S.Sharpness), TEXT("Sharpens the picture after upscaling"), S.Sharpness, 0.0f, 1.0f, 0.05f);
		if (FDISettings::HasFrameGen())
			Toggle(TEXT("Frame generation"), S.bFrameGen, TEXT("NVIDIA DLSS frame generation on an RTX 40 or 50 card: about twice the frames on screen, with Reflex keeping the controls quick"));
		else
		{
			Add(EKind::Choice, TEXT("Frame generation"), TEXT("Needs NVIDIA's DLSS plugin"), TEXT("NVIDIA's plugin isn't in this build"));
			Disable(FString());
		}
		if (FDISettings::HasReflex()) Toggle(TEXT("NVIDIA Reflex"), S.bReflex, TEXT("Cuts the delay between the controls and the screen (always on with frame generation)"));

		Heading(TEXT("QUALITY"));
		Setting(TEXT("Quality preset"), bCustom ? FString(TEXT("Custom")) : S.bPerformance ? FString(TEXT("Performance")) : FString(Qualities[S.Quality]),
			TEXT("Sets every quality option below at once. Performance is High without Lumen's lighting, for the most frames. Changing one of them afterwards makes it Custom"),
			[&S](int32 D) {
				const int32 At = FMath::Clamp((S.bPerformance ? 5 : S.Quality) + D, 0, 5);
				S.bPerformance = At == 5;
				S.Quality = At == 5 ? 2 : At;
				S.Shadows = S.Textures = S.GlobalIllumination = S.Reflections = S.Effects = S.RainSnow = S.Foliage = S.Fog = S.Clouds = -1;
				S.PostProcess = S.Shading = S.Anisotropy = -1;
				S.DrawDistance = 1.0f;
			});
		Level(TEXT("Shadows"), S.Shadows, TEXT("Shadow detail, softness and how far away they're drawn"));
		Level(TEXT("Textures"), S.Textures, TEXT("Texture detail. Lower it if the card runs short of memory"));
		{
			static const TCHAR* Filters[] = {TEXT("Bilinear"), TEXT("2x anisotropic"), TEXT("4x anisotropic"), TEXT("8x anisotropic"), TEXT("16x anisotropic")};
			Setting(TEXT("Texture filtering"), S.Anisotropy < 0 ? FString(TEXT("Preset")) : FString(Filters[S.Anisotropy]),
				TEXT("Keeps tracks and the yard's floor sharp at a slant"), [&S](int32 D) { S.Anisotropy = FMath::Clamp(S.Anisotropy + D, -1, 4); });
		}
		SettingF(TEXT("Draw distance"), Pct(S.DrawDistance),
			TEXT("50% to 150% of the preset's: how far away plants, props and the trees' full detail are drawn. Above 100% costs frames in the forest"),
			S.DrawDistance, 0.5f, 1.5f, 0.05f);
		Level(TEXT("Shading"), S.Shading, TEXT("How finely materials are lit: paint, rust, rubber, mud"));
		Level(TEXT("Global illumination"), S.GlobalIllumination, TEXT("Lumen's bounce light, the light that fills the workshop and the forest"));
		Level(TEXT("Reflections"), S.Reflections, TEXT("Lumen's reflections: paint, glass, puddles, the burns"));
		Level(TEXT("Post-processing"), S.PostProcess, TEXT("Depth of field, bloom and motion blur quality"));
		Level(TEXT("Effects"), S.Effects, TEXT("Rain, spray, mud, exhaust smoke and dust"));
		Level(TEXT("Rain and snow"), S.RainSnow, TEXT("How many raindrops and snowflakes fall round you: Low draws a quarter of them, Epic all. Preset follows Effects"));
		Level(TEXT("Foliage"), S.Foliage, TEXT("How thick the grass, bracken and heather are, and how far away"));
		{
			static const TCHAR* Fogs[] = {TEXT("Off"), TEXT("Low"), TEXT("High")};
			Setting(TEXT("Volumetric fog"), S.Fog < 0 ? FString(TEXT("Preset")) : FString(Fogs[S.Fog]), TEXT("Light shafts and the haze you can see"),
				[&S](int32 D) { S.Fog = FMath::Clamp(S.Fog + D, -1, 2); });
			static const TCHAR* CloudLevels[] = {TEXT("Off"), TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra")};
			Setting(TEXT("Volumetric clouds"), S.Clouds < 0 ? FString(TEXT("Preset")) : FString(CloudLevels[S.Clouds]), TEXT("The sky's clouds: off, or finer the higher"),
				[&S](int32 D) { S.Clouds = FMath::Clamp(S.Clouds + D, -1, 4); });
		}
		Toggle(TEXT("Ambient occlusion"), S.bAmbientOcclusion, TEXT("Soft shade in corners and under things"));
		Toggle(TEXT("Character shadows"), S.bCharacterShadows, TEXT("Players on foot cast shadows"));

		Heading(TEXT("POST-PROCESSING"));
		SettingF(TEXT("Bloom"), Times(S.Bloom), TEXT("The glow round bright lights: off, up to twice the usual"), S.Bloom, 0.0f, 2.0f, 0.1f);
		Toggle(TEXT("Motion blur"), S.bMotionBlur, TEXT("Blurs fast movement, as a camera does"));
		Toggle(TEXT("Depth of field"), S.bDepthOfField, TEXT("Things out of focus go soft"));
		Toggle(TEXT("Lens flares"), S.bLensFlares, TEXT("Streaks and rings from the sun and bright lamps"));
		Toggle(TEXT("Chromatic aberration"), S.bChromaticAberration, TEXT("Colour fringes towards the edges, as a real lens has"));
		SettingF(TEXT("Film grain"), Times(S.FilmGrain), TEXT("A fine noise over the picture, as film has"), S.FilmGrain, 0.0f, 2.0f, 0.1f);
		SettingF(TEXT("Vignette"), Times(S.Vignette), TEXT("Darkening towards the corners of the screen"), S.Vignette, 0.0f, 2.0f, 0.1f);

		Heading(TEXT("ADVANCED"));
		Add(EKind::Choice, TEXT("Graphics API"), TEXT("DirectX 12"), TEXT("Lumen and Nanite need DirectX 12"));
		Disable(FString());
		Back();
		break;
	}
	case EPage::Sound:
		Heading(TEXT("VOLUME"));
		SettingF(TEXT("Master"), Pct(S.Master), TEXT("Everything"), S.Master, 0.0f, 1.0f, 0.05f);
		SettingF(TEXT("Engines"), Pct(S.Engine), TEXT("Your truck's engine and everyone else's: the idle, the load, the starter"), S.Engine, 0.0f, 1.0f, 0.05f);
		SettingF(TEXT("Sound effects"), Pct(S.Sfx), TEXT("Tools, knocks, the blaster and spray gun, the winch, doors and parts"), S.Sfx, 0.0f, 1.0f, 0.05f);
		SettingF(TEXT("World"), Pct(S.Ambience), TEXT("The weather and the world round you: rain, wind, thunder"), S.Ambience, 0.0f, 1.0f, 0.05f);
		SettingF(TEXT("Radio"), Pct(S.Radio), TEXT("The workshop radio's music and the forecast"), S.Radio, 0.0f, 1.0f, 0.05f);
		Back();
		break;
	case EPage::Gameplay:
	{
		using namespace DeadIronFront;
		const DeadIronSim::FEstateCalendar& C = DeadIronSim::EstateCalendar();
		const FString HostOnly = TEXT(" (set by the host)");
		Heading(TEXT("TIME AND WEATHER"));
		if (!InGame()) Info(TEXT("For new games (a loaded game keeps its own). In a game, the host changes them as it goes, for everyone."));
		// The date and hour: a running game's own, else the new game's.
		int32 Year = S.StartYear > 0 ? S.StartYear : C.StartYear;
		int32 Doy = S.StartYear > 0 && S.StartDay > 0 ? S.StartDay : C.StartDay;
		double Hour = S.StartHour >= 0.0f ? S.StartHour : C.StartHour;
		if (Wx)
		{
			const DeadIronSim::FEstateClock Clock = Wx->GetClock();
			Year = Clock.Year(C);
			Doy = Clock.DayOfYear(C);
			Hour = Clock.Clock(C);
		}
		int32 Month = 1, Day = 1;
		DateOf(Year, Doy, Month, Day);
		// Puts a date and hour on: the settings (the next new game's), and the running game's weather.
		auto SetWhen = [this, &S, Wx](int32 Y, int32 M, int32 D, double H) {
			Y = FMath::Clamp(Y, 1950, 2100);
			M = FMath::Clamp(M, 1, 12);
			D = FMath::Clamp(D, 1, DaysInMonth(Y, M));
			S.StartYear = Y;
			S.StartDay = DeadIronFront::DayOfYear(Y, M, D);
			S.StartHour = (float)H;
			if (Wx) Wx->SetDateTime(Y, S.StartDay, H);
		};
		{
			FRow& Row = Add(EKind::Date, InGame() ? TEXT("Date") : TEXT("Start date"), Utf8(DateText(Year, Doy)),
				TEXT("The day the sun, the moon, the season and the leaves are for: step the day, month or year. Enter goes back to Dead Iron's own, 7 September 2026"));
			static const TCHAR* Months[] = {TEXT("January"), TEXT("February"), TEXT("March"), TEXT("April"), TEXT("May"), TEXT("June"), TEXT("July"),
				TEXT("August"), TEXT("September"), TEXT("October"), TEXT("November"), TEXT("December")};
			Row.Cells.Add({FString::FromInt(Day), [this, SetWhen, Year, Month, Day, Hour](int32 Dir) {
				int32 Y = Year, Doy2 = DeadIronFront::DayOfYear(Year, Month, Day) + Dir, M = 1, D = 1;
				if (Doy2 < 1) { --Y; Doy2 += IsLeap(Y) ? 366 : 365; }
				if (Doy2 > (IsLeap(Y) ? 366 : 365)) { Doy2 -= IsLeap(Y) ? 366 : 365; ++Y; }
				DateOf(Y, Doy2, M, D);
				SetWhen(Y, M, D, Hour);
				Changed();
			}});
			Row.Cells.Add({Months[Month - 1], [this, SetWhen, Year, Month, Day, Hour](int32 Dir) { SetWhen(Year, Wrap(Month - 1 + Dir, 12) + 1, Day, Hour); Changed(); }});
			Row.Cells.Add({FString::FromInt(Year), [this, SetWhen, Year, Month, Day, Hour](int32 Dir) { SetWhen(Year + Dir, Month, Day, Hour); Changed(); }});
			Row.Step = Row.Cells[0].Step;
			Row.Choose = [this, &S, Wx, &C]() {
				S.StartYear = S.StartDay = 0;
				S.StartHour = -1.0f;
				if (Wx) Wx->SetDateTime(C.StartYear, C.StartDay, C.StartHour);
				Changed();
			};
			if (bClient) Disable(HostOnly);
		}
		{
			// A slider (Torque Shed's): dragged, the sun moves as you go; Left / Right half an hour.
			Slide(InGame() ? TEXT("Time of day") : TEXT("Start time"), Utf8(ClockText(Hour)), TEXT("Drag for any hour; Left / Right, half an hour a step"), (float)(Hour / 24.0),
				[SetWhen, Year, Month, Day, Hour](int32 D) { SetWhen(Year, Month, Day, FMath::Fmod(FMath::RoundToDouble(Hour * 2.0) / 2.0 + 0.5 * D + 24.0, 24.0)); },
				[SetWhen, Year, Month, Day](float F) { SetWhen(Year, Month, Day, FMath::Clamp(FMath::RoundToDouble(F * 96.0), 0.0, 95.0) / 4.0); });
			if (bClient) Disable(HostOnly);
		}
		{
			// [snow] The season: a start date for each (the date row above, set for you), or your own.
			const std::vector<DeadIronSim::FSeason>& Ss = DeadIronSim::Seasons();
			int32 At = INDEX_NONE;
			for (int32 I = 0; I < (int32)Ss.size(); ++I)
			{
				const int32 Sm = Ss[I].Month > 0 ? Ss[I].Month : 9, Sd = Ss[I].Month > 0 ? Ss[I].Day : 7;
				if (Sm == Month && Sd == Day) At = I;
			}
			Setting(TEXT("Season"), At == INDEX_NONE ? FString(TEXT("Your own date")) : FString(UTF8_TO_TCHAR(Ss[At].Label)),
				TEXT("Start in autumn (Dead Iron's own), winter, deep winter, spring or summer. Snow comes in the winter months, and on the high ground whenever it is cold enough"),
				[this, SetWhen, Year, Hour, At](int32 D) {
					const std::vector<DeadIronSim::FSeason>& S2 = DeadIronSim::Seasons();
					const DeadIronSim::FSeason& Pick = S2[Wrap((At == INDEX_NONE ? 0 : At) + D, (int32)S2.size())];
					SetWhen(Year, Pick.Month > 0 ? Pick.Month : 9, Pick.Month > 0 ? Pick.Day : 7, Hour);
					Changed();
				});
			if (bClient) Disable(HostOnly);
		}
		Toggle(TEXT("Day/night cycle"), S.bDayNight, TEXT("The clock runs, the sun crosses the sky and night falls. Off: the sun stays where it is"),
			[&S, Wx]() { if (Wx) S.ApplyGameplay(Wx, FDISettings::Clock); });
		if (bClient) Disable(HostOnly);
		{
			const std::vector<int>& L = DayLengths();
			int32 At = 0;
			for (int32 I = 0; I < (int32)L.size(); ++I)
				if (L[I] == S.DayLength) At = I;
			const int32 M = L[At];
			const FString Len = M < 60 ? FString::Printf(TEXT("%d minutes"), M) : M == 60 ? FString(TEXT("1 hour")) : M == 1440 ? FString(TEXT("24 hours (real time)"))
							  : M % 60 == 0 ? FString::Printf(TEXT("%d hours"), M / 60) : FString::Printf(TEXT("%.1f hours"), M / 60.0);
			Slide(TEXT("Day length"), M == DeadIronDayMinutes ? Len + TEXT(" (Dead Iron's)") : Len,
				TEXT("Real time for a whole game day, with the cycle on. Dead Iron's own is 30 minutes"), L.size() > 1 ? float(At) / float(L.size() - 1) : 0.0f,
				[&S, Wx, At](int32 D) {
					const std::vector<int>& L2 = DayLengths();
					S.DayLength = L2[FMath::Clamp(At + D, 0, (int32)L2.size() - 1)];
					if (Wx) S.ApplyGameplay(Wx, FDISettings::Clock);
				},
				[&S, Wx](float F) {
					const std::vector<int>& L2 = DayLengths();
					S.DayLength = L2[FMath::Clamp(FMath::RoundToInt(F * float(L2.size() - 1)), 0, (int32)L2.size() - 1)];
					if (Wx) S.ApplyGameplay(Wx, FDISettings::Clock);
				});
			if (bClient || !S.bDayNight) Disable(bClient ? HostOnly : FString(TEXT(" (off while the cycle is off)")));
		}
		{
			const std::vector<FWeatherPreset>& P = WeatherPresets();
			const int32 At = WeatherPresetIndex(TCHAR_TO_UTF8(*S.Weather));
			const FString NowText = Wx ? FString::Printf(TEXT(" Now: %s. %s"), UTF8_TO_TCHAR(DeadIronSim::WeatherLabel(Wx->GetNow().Kind)), *Wx->ForecastText()) : FString();
			Setting(TEXT("Weather"), UTF8_TO_TCHAR(P[At].Label), FString(UTF8_TO_TCHAR(P[At].Hint)) + NowText, [&S, Wx, At](int32 D) {
				const std::vector<FWeatherPreset>& P2 = WeatherPresets();
				S.Weather = UTF8_TO_TCHAR(P2[Wrap(At + D, (int32)P2.size())].Key);
				if (Wx) S.ApplyGameplay(Wx, FDISettings::WeatherKind);
			});
			if (bClient) Disable(HostOnly);
		}
		Heading(TEXT("ON SCREEN"));
		Toggle(TEXT("Hints and prompts"), S.bShowPrompts,
			TEXT("The box above the tools that says which key or button does what, in the keys of whatever you touched last (keyboard, Xbox or PlayStation pad). Off: hidden"));
		Back();
		break;
	}
	case EPage::Controller:
	{
		Heading(TEXT("LOOKING"));
		{
			const int32 N = (int32)UE_ARRAY_COUNT(MouseSpeeds);
			int32 Near = 0;
			for (int32 I = 1; I < N; ++I)
				if (FMath::Abs(MouseSpeeds[I] - S.MouseLook) < FMath::Abs(MouseSpeeds[Near] - S.MouseLook)) Near = I;
			float* Ptr = &S.MouseLook;
			Slide(TEXT("Mouse sensitivity"), FString::Printf(TEXT("%.2fx"), S.MouseLook), TEXT("0.1x to 10x the default, on foot and in the cab"), (float)Near / (N - 1),
				[Ptr, Near, N](int32 D) { *Ptr = MouseSpeeds[FMath::Clamp(Near + D, 0, N - 1)]; },
				[Ptr, N](float F) { *Ptr = MouseSpeeds[FMath::Clamp(FMath::RoundToInt(F * (N - 1)), 0, N - 1)]; });
		}
		SettingF(TEXT("Stick sensitivity"), FString::Printf(TEXT("%.2fx"), S.PadLook), TEXT("The right stick, on foot and in the cab"), S.PadLook, 0.25f, 3.0f, 0.25f);
		Toggle(TEXT("Invert look"), S.bInvertLook, TEXT("Up on the mouse or stick looks down"));
		Heading(TEXT("DRIVING"));
		SettingF(TEXT("Steering dead zone"), Pct(S.SteerDeadZone), TEXT("How far the left stick moves before the wheel turns"), S.SteerDeadZone, 0.02f, 0.4f, 0.01f);
		SettingF(TEXT("Steering response"), FString::Printf(TEXT("%.1fx"), S.SteerResponse), TEXT("How far the stick turns the wheel"), S.SteerResponse, 0.5f, 2.0f, 0.1f);
		Setting(TEXT("Driving view"), S.DrivingView == 1 ? FString(TEXT("From behind")) : FString(TEXT("In the cab")),
			FString::Printf(TEXT("Where you see from in a truck's seat: her driver's own eyes in the cab, where her switches and levers are clicked, or from behind her. %s (%s on a controller) switches it while driving"),
				*FDIKeys::Text(EDIKey::View), *FDIKeys::PadText(EDIKey::View)),
			[&S](int32 D) { S.DrivingView = Wrap(S.DrivingView + D, 2); });
		Heading(TEXT("CONTROLS"));
		Action(TEXT("Key bindings"), TEXT("Every action and its keys: pick one and press the new key"), [this]() { KeySlot = 0; GoTo(EPage::Keys); });
		Action(TEXT("Controller check"), TEXT("The sticks, triggers and buttons as the game reads them"), [this]() { GoTo(EPage::PadCheck); });
		Heading(TEXT("PAD"));
		Info(FString::Printf(TEXT("On foot: left stick walks, right stick looks; %s works and opens, %s jumps, %s gets in at a driver's door, %s puts away, %s crouches."),
			*FDIKeys::PadText(EDIKey::Work), *FDIKeys::PadText(EDIKey::Jump), *FDIKeys::PadText(EDIKey::Board), *FDIKeys::PadText(EDIKey::Pack), *FDIKeys::PadText(EDIKey::Crouch)));
		Info(FString::Printf(TEXT("Driving: left stick steers, %s accelerates, %s brakes, %s handbrake, %s / %s gears, %s starter, %s gets out."),
			*FDIKeys::PadText(EDIKey::Throttle), *FDIKeys::PadText(EDIKey::Brake), *FDIKeys::PadText(EDIKey::Handbrake), *FDIKeys::PadText(EDIKey::GearUp),
			*FDIKeys::PadText(EDIKey::GearDown), *FDIKeys::PadText(EDIKey::Starter), *FDIKeys::PadText(EDIKey::Leave)));
		Info(TEXT("LB held turns the other buttons into a second set (LB + A the starter), as in Dead Iron; a quick tap of LB on its own is gear down, or the last tool. Every button is in Key bindings."));
		Back();
		break;
	}
	case EPage::Keys:
	{
		Action(TEXT("Reset to defaults"), TEXT("Every key and controller button back as it came (the controller's are Dead Iron's layout)"), [this]() {
			FDIKeys::ResetAll();
			ListenAction = -1;
			Refresh();
		});
		FString Group;
		for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
		{
			const FDIKeys::FAction& Act = FDIKeys::Action((EDIKey)I);
			if (Group != Act.Group)
			{
				Group = Act.Group;
				Heading(Group);
			}
			const EDIKey A = (EDIKey)I;
			const int32 Pads = FDIKeys::PadSlots(A);
			FRow& Row = Add(EKind::Keys, Act.Label, ListenAction == I ? FString(TEXT("Press a key...")) : FDIKeys::Text(A),
				Pads == 2 ? TEXT("Two keyboard keys, then the controller's button on foot and its button driving. Pick one and press Enter (or click it), then press the new key or button; hold LB with a button for an LB combo. Esc cancels, Delete clears it")
						  : TEXT("Two keyboard keys, then the controller's button. Pick one and press Enter (or click it), then press the new key or button; hold LB with a button for an LB combo. Esc cancels, Delete clears it"));
			for (int32 Slot = 0; Slot < FDIKeys::Slots; ++Slot)
			{
				const FKey K = FDIKeys::Get(A, Slot);
				Row.Caps.Add(ListenAction == I && ListenSlot == Slot ? FString(TEXT("...")) : K.IsValid() ? FDIKeys::KeyName(K) : FString(TEXT("-")));
			}
			for (int32 P = 0; P < Pads; ++P)
			{
				const FString Name = FDIKeys::PadText(A, P == 1);
				const bool bHere = ListenAction == I && ListenSlot == FDIKeys::Slots + P;
				const FString Place = Pads == 2 ? FString(P == 0 ? TEXT("Foot: ") : TEXT("Drive: ")) : FString();
				Row.Caps.Add(bHere ? FString(ListenLB ? TEXT("LB + ...") : TEXT("...")) : Name.IsEmpty() ? Place + TEXT("-") : Place + Name);
			}
			Row.CapOn = FMath::Min(KeySlot, Row.Caps.Num() - 1);
			const int32 CapCount = Row.Caps.Num();
			Row.Choose = [this, I, CapCount]() {
				ListenAction = I;
				ListenSlot = FMath::Min(KeySlot, CapCount - 1);
				ListenLB = false;
				ListenSince = FPlatformTime::Seconds();
				Refresh();
			};
			Row.Step = [this, CapCount](int32 D) { KeySlot = Wrap(FMath::Min(KeySlot, CapCount - 1) + D, CapCount); Refresh(); };
			const FString Clash = FDIKeys::Clash((EDIKey)I);
			if (!Clash.IsEmpty()) Row.Warning = FString::Printf(TEXT("Shares a key with \"%s\""), *Clash);
		}
		Info(TEXT("Columns: two keyboard keys, then the controller (on foot and driving where an action is both). The controller's sticks walk, look and steer, and LB held makes the other buttons a second set, as in Dead Iron. Esc on the keyboard is always the menu."));
		Back();
		break;
	}
	case EPage::PadCheck:
	{
		const APlayerController* PC = Owner.Get();
		Info(TEXT("Move the sticks and press buttons: the numbers should follow. If a stick shows a value while you're not touching it, raise Steering dead zone."));
		if (PC)
		{
			Info(FString::Printf(TEXT("Left stick %+.2f, %+.2f     right stick %+.2f, %+.2f     triggers %.2f, %.2f"),
				PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX), PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY), PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX),
				PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY), PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis), PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis)));
			static const FKey Buttons[] = {EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top,
				EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_RightShoulder, EKeys::Gamepad_Special_Left, EKeys::Gamepad_Special_Right, EKeys::Gamepad_LeftThumbstick,
				EKeys::Gamepad_RightThumbstick, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right};
			static const TCHAR* Names[] = {TEXT("A"), TEXT("B"), TEXT("X"), TEXT("Y"), TEXT("LB"), TEXT("RB"), TEXT("View"), TEXT("Menu"), TEXT("L3"), TEXT("R3"),
				TEXT("Up"), TEXT("Down"), TEXT("Left"), TEXT("Right")};
			TArray<FString> Held;
			for (int32 B = 0; B < (int32)UE_ARRAY_COUNT(Buttons); ++B)
				if (PC->IsInputKeyDown(Buttons[B])) Held.Add(Names[B]);
			Info(TEXT("Buttons held: ") + (Held.IsEmpty() ? FString(TEXT("none")) : FString::Join(Held, TEXT(", "))));
		}
		Back();
		break;
	}
	case EPage::MakeMap:
	{
		FDIMapBakeJob& Job = FDIMapBakeJob::Get();
		const bool bBusy = Job.IsRunning();
		if (bBusy && Job.Kind == FDIMapBakeJob::EKind::Bake)
		{
			// Baking: the bars (one row, drawn from the job itself as it changes, never remade while the bake
			// runs: Sim/Map/BakeProgress), then Stop baking and the ways out. The settings come back after.
			Add(EKind::Bake, FString::Printf(TEXT("Baking %d"), (int32)Job.Progress.Stages().size()), FString(), FString());
			Action(TEXT("Stop baking"), TEXT("Stops the bake; what it downloaded is kept for next time"), [this]() { FDIMapBakeJob::Get().Cancel(); JobNote = TEXT("Stopped."); Refresh(); });
			Action(TEXT("My maps"), TEXT("The maps you've made or been sent: play one, export it to send to a friend, or delete it"), [this]() { GoTo(EPage::MyMaps); });
			Action(TEXT("Help"), TEXT("How map baking works"), [this]() { OpenHelp(TEXT("baked-maps")); });
			Back();
			break;
		}
		{
			FRow& Row = Add(EKind::Text, TEXT("Name"), FString(), TEXT("What the map is called in the lists (\"My Grampians\")"));
			Row.Text = &BakeName;
			Row.MaxLen = 40;
			Row.Commit = [this]() { Refresh(); };
		}
		{
			FRow& Row = Add(EKind::Text, TEXT("Place"), FString(),
				TEXT("Where in Britain: a village or hill (Braemar), a grid reference (NO 150 910) or latitude, longitude (57.0, -3.4). The map is centred there"));
			Row.Text = &BakePlace;
			Row.MaxLen = 60;
			Row.Commit = [this]() { Refresh(); };
		}
		Action(TEXT("Pick on a map"), TEXT("Find the place on OpenStreetMap's map of Britain, click where the middle goes and see how much each size covers"),
			[this]() { GoTo(EPage::PickPlace); });
		{
			static const int32 Sizes[] = {4000, 6000, 8000, 10000};
			int32 At = 1;
			for (int32 I = 0; I < 4; ++I)
				if (Sizes[I] == BakeSize) At = I;
			Setting(TEXT("Size"), FString::Printf(TEXT("%d km across"), BakeSize / 1000),
				TEXT("How much of the land: bigger takes longer to bake and to drive across (the estate is 10 km)"),
				[this, At](int32 D) { BakeSize = Sizes[Wrap(At + D, 4)]; });
		}
		{
			static const double Shortens[] = {1.0, 0.75, 0.5};
			static const TCHAR* Names[] = {TEXT("Real distances"), TEXT("Three quarters"), TEXT("Half")};
			int32 At = 0;
			for (int32 I = 0; I < 3; ++I)
				if (FMath::IsNearlyEqual(Shortens[I], BakeShorten)) At = I;
			Setting(TEXT("Distances"), Names[At],
				TEXT("Draws everything closer together so there's less empty driving between jobs; the hills keep their real height"),
				[this, At](int32 D) { BakeShorten = Shortens[Wrap(At + D, 3)]; });
		}
		{
			FRow& Row = Add(EKind::Text, TEXT("Seed"), FString(),
				TEXT("A number for the detail the survey can't see and where the jobs turn up. Empty picks one; the same seed bakes the same map"));
			Row.Text = &BakeSeed;
			Row.MaxLen = 9;
			Row.Commit = [this]() { Refresh(); };
		}
		const bool bReady = !BakeName.TrimStartAndEnd().IsEmpty() && !BakePlace.TrimStartAndEnd().IsEmpty();
		{
			Action(TEXT("Bake"), !FDIMapBakeJob::HasPython() ? FString(TEXT("This copy of the game has no map baker in it"))
								 : bReady ? FString::Printf(TEXT("Bake %s round %s. Takes a few minutes and needs the internet"), *BakeName.TrimStartAndEnd(), *BakePlace.TrimStartAndEnd())
										  : FString(TEXT("Type a name and a place first")),
				[this]() {
					FDIMapBakeJob::FBake B;
					B.Name = BakeName.TrimStartAndEnd();
					B.Place = BakePlace.TrimStartAndEnd();
					B.SizeM = BakeSize;
					B.Shorten = BakeShorten;
					B.Seed = FCString::Atoi(*BakeSeed);
					JobNote = FDIMapBakeJob::Get().StartBake(B) ? FString() : FDIMapBakeJob::Get().Result;
					Refresh();
				});
			if (bBusy || !bReady || !FDIMapBakeJob::HasPython()) Disable(bBusy ? TEXT(". The map baker is busy") : TEXT(""));
		}
		if (!JobNote.IsEmpty()) Info(JobNote);
		Action(TEXT("My maps"), TEXT("The maps you've made or been sent: play one, export it to send to a friend, or delete it"), [this]() { GoTo(EPage::MyMaps); });
		Action(TEXT("Import a map"), FString::Printf(TEXT("A map a friend sent you: put its .dimap file in %s"), *FDIMapBakeJob::MapFilesDir()), [this]() { GoTo(EPage::ImportMap); });
		Action(TEXT("Help"), TEXT("How map baking works"), [this]() { OpenHelp(TEXT("baked-maps")); });
		Back();
		break;
	}
	case EPage::PickPlace:
	{
		SDIMapPicker* P = Picker.Get();
		Info(P && P->HasPick() ? FString::Printf(TEXT("The middle: %s"), *P->PickText())
							   : FString(TEXT("Drag the map about and zoom in, then click where the middle of your map goes")));
		if (P && !P->Problem().IsEmpty()) Info(P->Problem());
		{
			static const int32 Sizes[] = {4000, 6000, 8000, 10000};
			int32 At = 1;
			for (int32 I = 0; I < 4; ++I)
				if (Sizes[I] == BakeSize) At = I;
			Setting(TEXT("Size"), FString::Printf(TEXT("%d km across"), BakeSize / 1000),
				TEXT("The bold square on the map is what this size covers; the faint ones are the other sizes"),
				[this, At](int32 D) { BakeSize = Sizes[Wrap(At + D, 4)]; });
		}
		{
			static const double Shortens[] = {1.0, 0.75, 0.5};
			static const TCHAR* Names[] = {TEXT("Real distances"), TEXT("Three quarters"), TEXT("Half")};
			int32 At = 0;
			for (int32 I = 0; I < 3; ++I)
				if (FMath::IsNearlyEqual(Shortens[I], BakeShorten)) At = I;
			Setting(TEXT("Distances"), Names[At],
				TEXT("Closer together covers more of the real land in the same size of map: the squares grow to show it"),
				[this, At](int32 D) { BakeShorten = Shortens[Wrap(At + D, 3)]; });
		}
		Setting(TEXT("Zoom"), FString::Printf(TEXT("%d"), P ? P->GetZoom() : 6),
			TEXT("Left and right zoom out and in (or the mouse wheel over the map). W A S D or the left stick move the map"),
			[this](int32 D) { if (Picker) Picker->ZoomBy(D); });
		Action(TEXT("Pick the middle of the view"), TEXT("Puts the middle of your map at the small cross in the middle of the view"),
			[this]() { if (Picker) Picker->PickMiddle(); Refresh(); });
		Action(TEXT("Use this place"), P && P->HasPick() ? FString::Printf(TEXT("Back to Make a Map with the place set to %s"), *P->GridRef())
														 : FString(TEXT("Pick the middle on the map first")),
			[this]() {
				if (!Picker || !Picker->HasPick()) return;
				BakePlace = Picker->GridRef();
				this->Back();
			});
		if (!(P && P->HasPick())) Disable(TEXT(""));
		Back();
		break;
	}
	case EPage::MyMaps:
	{
		int32 N = 0;
		for (const FDIMapInfo& M : FDIMaps::All())
		{
			if (!M.bBaked) continue;
			++N;
			const FString Id = M.Id;
			FRow& Row = Action(M.Name, M.About, [this, Id]() { MapId = Id; bDeleteArmed = false; GoTo(EPage::MapOne); });
			Row.Side = M.Id;
		}
		if (N == 0) Info(TEXT("None yet: Bake one, or import one a friend sent"));
		Back();
		break;
	}
	case EPage::MapOne:
	{
		const FDIMapInfo* M = FDIMaps::Find(MapId);
		if (!M)
		{
			Info(TEXT("That map isn't here any more"));
			Back();
			break;
		}
		Info(M->About);
		const FString Choice = FDIMaps::ChoicePath(*M), Id = M->Id, Dir = M->Dir;
		Action(TEXT("Play it solo"), TEXT("Start Solo on this map"), [this, Sess, Choice]() { if (Sess) Sess->ChooseMap(Choice); bHosting = false; GoTo(EPage::Solo); });
		FDIMapBakeJob& Job = FDIMapBakeJob::Get();
		Action(TEXT("Export"), FString::Printf(TEXT("Saves it as one file, %s.dimap, in %s, to send to a friend (they choose Import a map)"), *Id, *FDIMapBakeJob::MapFilesDir()),
			[this, Dir, Id]() {
				const FString File = FDIMapBakeJob::MapFilesDir() / (Id + TEXT(".dimap"));
				JobNote = FDIMapBakeJob::Get().StartExport(Dir, File) ? FString(TEXT("Exporting...")) : FDIMapBakeJob::Get().Result;
				Refresh();
			});
		if (Job.IsRunning()) Disable(TEXT(". The map baker is busy"));
		Action(TEXT("Open the maps folder"), FDIMapBakeJob::MapFilesDir(), []() {
			IFileManager::Get().MakeDirectory(*FDIMapBakeJob::MapFilesDir(), true);
			FPlatformProcess::ExploreFolder(*FDIMapBakeJob::MapFilesDir());
		});
		Action(bDeleteArmed ? TEXT("Delete it: choose again") : TEXT("Delete"), TEXT("Removes the map from this PC for good (saved games on it can't be loaded after)"), [this, Id]() {
			if (!bDeleteArmed) { bDeleteArmed = true; Refresh(); return; }
			bDeleteArmed = false;
			JobNote = FDIMaps::DeleteBaked(Id) ? FString(TEXT("Deleted.")) : FString(TEXT("Couldn't delete it."));
			this->Back();
		});
		if (!JobNote.IsEmpty()) Info(JobNote);
		Back();
		break;
	}
	case EPage::ImportMap:
	{
		const FString Folder = FDIMapBakeJob::MapFilesDir();
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.dimap")), true, false);
		Files.Sort();
		Info(FString::Printf(TEXT("Map files in %s:"), *Folder));
		const bool bBusy = FDIMapBakeJob::Get().IsRunning();
		for (const FString& F : Files)
		{
			const FString Path = Folder / F;
			Action(FPaths::GetBaseFilename(F), TEXT("Adds this map to My maps"), [this, Path]() {
				JobNote = FDIMapBakeJob::Get().StartImport(Path) ? FString(TEXT("Importing...")) : FDIMapBakeJob::Get().Result;
				Refresh();
			});
			if (bBusy) Disable(TEXT(". The map baker is busy"));
		}
		if (Files.IsEmpty()) Info(TEXT("None: put a friend's .dimap file in that folder"));
		Action(TEXT("Open the maps folder"), Folder, [Folder]() {
			IFileManager::Get().MakeDirectory(*Folder, true);
			FPlatformProcess::ExploreFolder(*Folder);
		});
		if (!JobNote.IsEmpty()) Info(JobNote);
		Back();
		break;
	}
	case EPage::Debug:
	{
		// For testing (the person's ask, 2026-11-30): buttons, never switches. The host's purse and
		// reputation (Contracts/DIContractSubsystem), so in a game you host or play solo.
		UDIContractSubsystem* Con = InGame() ? UDIContractSubsystem::Get(W) : nullptr;
		const bool bCan = Con && IsHostOrSolo();
		const FString Why = !InGame() ? FString(TEXT(". Start or load a game first"))
			: bClient ? FString(TEXT(". Only the host can: it's the team's purse")) : FString();
		Heading(TEXT("FOR TESTING"));
		if (Con)
			Info(FString::Printf(TEXT("Purse %s, reputation %d (tier %d of 5 open)"), UTF8_TO_TCHAR(DeadIronContracts::Pounds(Con->Purse()).c_str()),
				Con->Reputation(), Con->TierOpen()));
		Action(TEXT("Max my money"), FString::Printf(TEXT("Puts %s in the team's purse, for buying vehicles, parts and upgrades"),
			UTF8_TO_TCHAR(DeadIronContracts::Pounds(UDIContractSubsystem::DebugPurse).c_str())), [this, Con]() {
			if (!Con) return;
			Con->HostMaxPurse();
			Note = FString::Printf(TEXT("Purse now %s"), UTF8_TO_TCHAR(DeadIronContracts::Pounds(Con->Purse()).c_str()));
		});
		if (!bCan) Disable(Why);
		Action(TEXT("Max my rep"), TEXT("Raises the team's reputation so every tier of work is open"), [this, Con]() {
			if (!Con) return;
			Con->HostMaxReputation();
			Note = FString::Printf(TEXT("Reputation now %d: all %d tiers open"), Con->Reputation(), Con->TierOpen());
		});
		if (!bCan) Disable(Why);
		Back();
		break;
	}
	case EPage::Profile:
	{
		Heading(TEXT("YOU"));
		{
			FRow& Row = Add(EKind::Text, TEXT("Name"), FString(), NameEdit.IsEmpty()
				? FString::Printf(TEXT("Type a name (empty: %s)"), Sess ? *Sess->PlayerName() : TEXT("your Windows name"))
				: FString(TEXT("Shown over you in co-op; Enter keeps it")));
			Row.Text = &NameEdit;
			Row.MaxLen = 20;
			Row.Commit = [this]() { Changed(); };
		}
		Setting(TEXT("Colour"), S.Colour < 0 ? FString(TEXT("The host's pick")) : FDISettings::ColourNames()[S.Colour],
			TEXT("Your overalls, and your name over you, as everyone sees them (from your next game)"),
			[&S](int32 D) { S.Colour = Wrap(S.Colour + 1 + D, FDISettings::ColourNames().Num() + 1) - 1; });
		Back();
		break;
	}
	}
	return R;
}

void SDIFrontMenu::Refresh()
{
	Rows = BuildRows();
	FString Shape = FString::FromInt((int32)Page) + TEXT(":");
	// (A note's words are read as it's drawn, so new words don't remake the rows: a bake's numbers change
	// four times a second, and remaking every row that often flickered and drew them on top of each other.)
	for (const FRow& R : Rows)
		Shape += FString::Printf(TEXT("%d%s%d%d;"), (int32)R.Kind, R.Kind == EKind::Note ? TEXT("") : *R.Label, R.Cells.Num(), R.Caps.Num());
	if (Shape != BuiltShape)
	{
		BuiltShape = Shape;
		MakeWidgets();
	}
	if (!Rows.IsValidIndex(Selected) || !Rows[Selected].Works()) Move(0);
}

void SDIFrontMenu::MakeWidgets()
{
	if (!List.IsValid()) return;
	List->ClearChildren();
	RowWidgets.Reset();
	BakeBoxes.Reset();
	++Remade;
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		TSharedRef<SWidget> Row = MakeRow(I);
		RowWidgets.Add(Row);
		List->AddSlot().AutoHeight()[Row];
	}
	if (Scroll.IsValid() && Selected == 0) Scroll->ScrollToStart();
	// Laid out now, before the next frame draws them (new rows otherwise can draw once all at the top).
	List->Invalidate(EInvalidateWidgetReason::Layout);
	if (PanelBox.IsValid()) PanelBox->SlatePrepass(FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetApplicationScale() : 1.f);
}

TSharedRef<SWidget> SDIFrontMenu::MakeRow(int32 I)
{
	const FRow& Made = Rows[I];
	auto RowOf = [this, I]() -> const FRow* { return Rows.IsValidIndex(I) ? &Rows[I] : nullptr; };
	auto LabelColour = [RowOf]() {
		const FRow* R = RowOf();
		return FSlateColor(!R || R->bDisabled ? Off : Ink);
	};
	auto Arrow = [this, I](const TCHAR* Glyph, int32 Dir, int32 Cell) {
		return SNew(SButton).ContentPadding(FMargin(8.f, 2.f)).IsEnabled_Lambda([this, I]() { return Rows.IsValidIndex(I) && !Rows[I].bDisabled; })
			.OnClicked_Lambda([this, I, Dir, Cell]() {
				Selected = I;
				if (Rows.IsValidIndex(I))
				{
					if (Cell >= 0 && Rows[I].Cells.IsValidIndex(Cell) && Rows[I].Cells[Cell].Step) Rows[I].Cells[Cell].Step(Dir);
					else StepRow(I, Dir);
				}
				return FReply::Handled();
			})
			[SNew(STextBlock).Text(FText::FromString(Glyph)).Font(Font(15, true))];
	};
	auto ValueText = [this, I](int32 Size) {
		return SNew(STextBlock).Font(Font(Size)).ColorAndOpacity_Lambda([this, I]() { return FSlateColor(Rows.IsValidIndex(I) && Rows[I].bDisabled ? Off : Ink); })
			.Text_Lambda([this, I]() { return FText::FromString(Rows.IsValidIndex(I) ? Rows[I].Value : FString()); });
	};

	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox);
	switch (Made.Kind)
	{
	case EKind::Bake:
		return MakeBakeBars();
	case EKind::Heading:
		return SNew(SBox).Padding(FMargin(4.f, 14.f, 4.f, 4.f))[SNew(STextBlock).Text(FText::FromString(Made.Label)).Font(Font(13, true)).ColorAndOpacity(Dim)];
	case EKind::Note:
		return SNew(SBox).Padding(FMargin(4.f, 3.f))
			[
				SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Dim).AutoWrapText(true)
				.Text_Lambda([this, I]() { return FText::FromString(Rows.IsValidIndex(I) ? Rows[I].Label : FString()); })
			];
	case EKind::Action:
		Line->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SButton).ContentPadding(FMargin(12.f, 6.f))
				.IsEnabled_Lambda([this, I]() { return Rows.IsValidIndex(I) && Rows[I].Works(); })
				.OnClicked_Lambda([this, I]() { Selected = I; ChooseRow(I); return FReply::Handled(); })
				[SNew(STextBlock).Text(FText::FromString(Made.Label)).Font(Font(17))]
			];
		Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 4.f, 0.f)
			[
				SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Dim)
				.Text_Lambda([this, I]() { return FText::FromString(Rows.IsValidIndex(I) ? Rows[I].Side : FString()); })
			];
		break;
	default:
	{
		Line->AddSlot().FillWidth(0.45f).VAlign(VAlign_Center).Padding(8.f, 0.f)
			[SNew(STextBlock).Text(FText::FromString(Made.Label)).Font(Font(16)).ColorAndOpacity_Lambda(LabelColour)];
		TSharedRef<SHorizontalBox> Right = SNew(SHorizontalBox);
		switch (Made.Kind)
		{
		case EKind::Choice:
			Right->AddSlot().AutoWidth()[Arrow(TEXT("<"), -1, -1)];
			Right->AddSlot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(8.f, 0.f)[ValueText(16)];
			Right->AddSlot().AutoWidth()[Arrow(TEXT(">"), 1, -1)];
			break;
		case EKind::Toggle:
			Right->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SCheckBox)
					.IsEnabled_Lambda([this, I]() { return Rows.IsValidIndex(I) && !Rows[I].bDisabled; })
					.IsChecked_Lambda([this, I]() { return Rows.IsValidIndex(I) && Rows[I].bOn ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this, I](ECheckBoxState) { Selected = I; ChooseRow(I); })
				];
			Right->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(10.f, 0.f)[ValueText(16)];
			break;
		case EKind::Slider:
			Right->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SSlider)
					.IsEnabled_Lambda([this, I]() { return Rows.IsValidIndex(I) && !Rows[I].bDisabled; })
					.Value_Lambda([this, I]() { return Rows.IsValidIndex(I) ? Rows[I].Frac : 0.f; })
					.OnValueChanged_Lambda([this, I](float F) {
						Selected = I;
						if (Rows.IsValidIndex(I) && Rows[I].SetFrac)
						{
							Rows[I].SetFrac(F);
							Rows = BuildRows();   // the words follow the drag; saved when it's let go
						}
					})
					.OnMouseCaptureEnd_Lambda([this]() { Changed(); })
				];
			Right->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[SNew(SBox).MinDesiredWidth(150.f)[ValueText(15)]];
			break;
		case EKind::Keys:
			for (int32 Slot = 0; Slot < Made.Caps.Num(); ++Slot)
				Right->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
					[
						SNew(SBox).MinDesiredWidth(130.f)
						[
							SNew(SButton).ContentPadding(FMargin(8.f, 3.f)).HAlign(HAlign_Center)
							.ButtonColorAndOpacity_Lambda([this, I, Slot]() {
								return Selected == I && KeySlot == Slot ? FLinearColor(1.f, 0.75f, 0.4f) : FLinearColor::White;
							})
							.OnClicked_Lambda([this, I, Slot]() {
								Selected = I;
								KeySlot = Slot;
								ChooseRow(I);
								return FReply::Handled();
							})
							[
								SNew(STextBlock).Font(Font(14))
								.Text_Lambda([this, I, Slot]() { return FText::FromString(Rows.IsValidIndex(I) && Rows[I].Caps.IsValidIndex(Slot) ? Rows[I].Caps[Slot] : FString()); })
							]
						]
					];
			Right->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(6.f, 0.f)
				[
					SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Warn).AutoWrapText(true)
					.Text_Lambda([this, I]() { return FText::FromString(Rows.IsValidIndex(I) ? Rows[I].Warning : FString()); })
				];
			break;
		case EKind::Text:
		{
			FString* Ptr = Made.Text;
			const int32 Max = Made.MaxLen;
			Right->AddSlot().FillWidth(1.f)
				[
					SNew(SEditableTextBox).Font(Font(16))
					.Text_Lambda([Ptr]() { return FText::FromString(Ptr ? *Ptr : FString()); })
					.OnTextChanged_Lambda([this, Ptr, Max](const FText& T) {
						if (Ptr) *Ptr = T.ToString().Left(Max);
						Rows = BuildRows();   // (the Join row's words follow; no new widgets while typing)
					})
					.OnTextCommitted_Lambda([this, I](const FText&, ETextCommit::Type How) {
						if (Rows.IsValidIndex(I) && Rows[I].Commit && How != ETextCommit::OnCleared) Rows[I].Commit();
					})
				];
			break;
		}
		case EKind::Date:
			for (int32 Cell = 0; Cell < Made.Cells.Num(); ++Cell)
			{
				Right->AddSlot().AutoWidth()[Arrow(TEXT("<"), -1, Cell)];
				Right->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)
					[
						SNew(SBox).MinDesiredWidth(Cell == 1 ? 110.f : 50.f)
						[
							SNew(STextBlock).Font(Font(16)).Justification(ETextJustify::Center).ColorAndOpacity_Lambda(LabelColour)
							.Text_Lambda([this, I, Cell]() { return FText::FromString(Rows.IsValidIndex(I) && Rows[I].Cells.IsValidIndex(Cell) ? Rows[I].Cells[Cell].Text : FString()); })
						]
					];
				Right->AddSlot().AutoWidth().Padding(0.f, 0.f, 10.f, 0.f)[Arrow(TEXT(">"), 1, Cell)];
			}
			Right->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SButton).ContentPadding(FMargin(8.f, 2.f)).IsEnabled_Lambda([this, I]() { return Rows.IsValidIndex(I) && !Rows[I].bDisabled; })
					.OnClicked_Lambda([this, I]() { Selected = I; ChooseRow(I); return FReply::Handled(); })
					[SNew(STextBlock).Text(FText::FromString(TEXT("Reset"))).Font(Font(13))]
				];
			break;
		default: break;
		}
		Line->AddSlot().FillWidth(0.55f).VAlign(VAlign_Center)[Right];
		break;
	}
	}
	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor_Lambda([this, I]() { return Selected == I ? RowOn : RowOff; })
		.Padding(FMargin(4.f, 3.f))
		.OnMouseMove_Lambda([this, I](const FGeometry&, const FPointerEvent&) {
			if (Rows.IsValidIndex(I) && Rows[I].Works() && ListenAction < 0) Selected = I;
			return FReply::Unhandled();
		})
		[Line];
}

void SDIFrontMenu::Move(int32 Dir)
{
	if (Rows.IsEmpty()) return;
	const int32 N = Rows.Num();
	int32 At = FMath::Clamp(Selected, 0, N - 1);
	if (Dir == 0)
	{
		if (Rows[At].Works()) { Selected = At; return; }
		Dir = 1;
	}
	for (int32 Tries = 0; Tries < N; ++Tries)
	{
		At = Wrap(At + Dir, N);
		if (Rows[At].Works())
		{
			Selected = At;
			if (Scroll.IsValid() && RowWidgets.IsValidIndex(At)) Scroll->ScrollDescendantIntoView(RowWidgets[At], true, EDescendantScrollDestination::IntoView);
			return;
		}
	}
}

void SDIFrontMenu::StepRow(int32 Index, int32 Dir)
{
	if (!Rows.IsValidIndex(Index) || Rows[Index].bDisabled) return;
	if (Rows[Index].Step) Rows[Index].Step(Dir);
	Refresh();
}

void SDIFrontMenu::ChooseRow(int32 Index)
{
	if (!Rows.IsValidIndex(Index) || Rows[Index].bDisabled) return;
	if (Rows[Index].Kind == EKind::Text)
	{
		if (Rows[Index].Commit) Rows[Index].Commit();
		return;
	}
	// (copied: choosing can rebuild the rows)
	TFunction<void()> Choose = Rows[Index].Choose;
	if (Choose) Choose();
	Refresh();
}

bool SDIFrontMenu::KeyToBind(const FKey& Key)
{
	if (ListenAction < 0) return false;
	// (the click or Enter that started listening doesn't count)
	if (FPlatformTime::Seconds() - ListenSince < 0.15) return true;
	const EDIKey A = (EDIKey)ListenAction;
	const bool bPad = ListenSlot >= FDIKeys::Slots;
	const bool bDriving = ListenSlot == FDIKeys::Slots + 1;
	auto Done = [this]() {
		ListenAction = -1;
		ListenLB = false;
		Refresh();
		return true;
	};
	if (Key == EKeys::Escape) return Done();
	if (Key == EKeys::Delete || (!bPad && Key == EKeys::BackSpace))
	{
		if (bPad) FDIKeys::SetPad(A, bDriving, FDIPadKey());
		else FDIKeys::Set(A, ListenSlot, FKey());
		return Done();
	}
	if (bPad)
	{
		if (!FDIKeys::PadBindable(Key)) return true;   // a keyboard key: still listening for a button
		// LB: held, it makes the next button a combo; let go alone, LB is the binding (OnKeyUp).
		if (Key == EKeys::Gamepad_LeftShoulder)
		{
			ListenLB = true;
			Refresh();
			return true;
		}
		FDIPadKey P;
		P.Key = Key;
		P.bLB = ListenLB;
		FDIKeys::SetPad(A, bDriving, P);
		UE_LOG(LogDeadIron, Display, TEXT("title: %s's controller button now %s"), FDIKeys::Action(A).Id, *FDIKeys::PadText(A, bDriving));
		return Done();
	}
	if (FDIKeys::Bindable(Key))
	{
		FDIKeys::Set(A, ListenSlot, Key);
		UE_LOG(LogDeadIron, Display, TEXT("title: %s now %s"), FDIKeys::Action(A).Id, *FDIKeys::Text(A));
		return Done();
	}
	return true;   // a pad button: still listening for a key
}

FReply SDIFrontMenu::OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// LB let go with no button after it: LB itself is the binding.
	if (ListenAction >= 0 && ListenLB && InKeyEvent.GetKey() == EKeys::Gamepad_LeftShoulder)
	{
		FDIPadKey P;
		P.Key = EKeys::Gamepad_LeftShoulder;
		FDIKeys::SetPad((EDIKey)ListenAction, ListenSlot == FDIKeys::Slots + 1, P);
		ListenAction = -1;
		ListenLB = false;
		Refresh();
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyUp(MyGeometry, InKeyEvent);
}

FReply SDIFrontMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey K = InKeyEvent.GetKey();
	if (KeyToBind(K)) return FReply::Handled();
	// Help is never the menu's: F1 (or its binding) goes on to the controller, which opens it.
	if (K == FDIKeys::Get(EDIKey::Help, 0) || K == FDIKeys::Get(EDIKey::Help, 1))
	{
		OpenHelp(Page == EPage::Main || Page == EPage::Pause ? TEXT("menus") : TEXT("settings"));
		return FReply::Handled();
	}
	if (Page == EPage::PickPlace && Picker)
	{
		// (The left stick moves the map, in Tick; W A S D a step at a time.)
		if (K == EKeys::Gamepad_LeftStick_Up || K == EKeys::Gamepad_LeftStick_Down || K == EKeys::Gamepad_LeftStick_Left || K == EKeys::Gamepad_LeftStick_Right) return FReply::Handled();
		if (K == EKeys::W) { Picker->PanBy(FVector2D(0, -160)); return FReply::Handled(); }
		if (K == EKeys::S) { Picker->PanBy(FVector2D(0, 160)); return FReply::Handled(); }
		if (K == EKeys::A) { Picker->PanBy(FVector2D(-160, 0)); return FReply::Handled(); }
		if (K == EKeys::D) { Picker->PanBy(FVector2D(160, 0)); return FReply::Handled(); }
		if (K == EKeys::Gamepad_LeftShoulder || K == EKeys::Gamepad_RightShoulder) { Picker->ZoomBy(K == EKeys::Gamepad_RightShoulder ? 1 : -1); Refresh(); return FReply::Handled(); }
	}
	if (K == EKeys::Up || K == EKeys::Gamepad_DPad_Up || K == EKeys::Gamepad_LeftStick_Up) { Move(-1); return FReply::Handled(); }
	if (K == EKeys::Down || K == EKeys::Gamepad_DPad_Down || K == EKeys::Gamepad_LeftStick_Down || K == EKeys::Tab) { Move(1); return FReply::Handled(); }
	if (K == EKeys::Left || K == EKeys::Gamepad_DPad_Left || K == EKeys::Gamepad_LeftStick_Left) { StepRow(Selected, -1); return FReply::Handled(); }
	if (K == EKeys::Right || K == EKeys::Gamepad_DPad_Right || K == EKeys::Gamepad_LeftStick_Right) { StepRow(Selected, 1); return FReply::Handled(); }
	if (K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::Gamepad_FaceButton_Bottom) { ChooseRow(Selected); return FReply::Handled(); }
	if (K == EKeys::Escape || K == EKeys::Gamepad_FaceButton_Right || K == EKeys::Gamepad_Special_Right || K == EKeys::BackSpace)
	{
		if (bTitle && Stack.IsEmpty()) return FReply::Handled();   // the title has no "back"
		Back();
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

FReply SDIFrontMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (ListenAction >= 0 && KeyToBind(MouseEvent.GetEffectingButton())) return FReply::Handled();
	return FReply::Handled();   // (nothing under the menu takes a click)
}

FReply SDIFrontMenu::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (ListenAction >= 0) return KeyToBind(MouseEvent.GetWheelDelta() > 0.f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown) ? FReply::Handled() : FReply::Unhandled();
	return FReply::Unhandled();
}

void SDIFrontMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	Current() = SharedThis(this);
	UDISession* S = Session();
	// Waiting for a key: given up after ten seconds (a controller has no Esc).
	if (ListenAction >= 0 && FPlatformTime::Seconds() - ListenSince > 10.0)
	{
		ListenAction = -1;
		ListenLB = false;
		Refresh();
	}
	// The Join page looks for games on the network every few seconds.
	if (Page == EPage::Join && S && InCurrentTime >= NextLanSearch && !S->IsSearching())
	{
		S->FindLanGames();
		NextLanSearch = InCurrentTime + 4.0;
	}
	// The map baker: its progress and outcome read a few times a second, whichever page is up.
	if (InCurrentTime >= NextJobPoll)
	{
		NextJobPoll = InCurrentTime + 0.25;
		FDIMapBakeJob& Job = FDIMapBakeJob::Get();
		if (Job.IsRunning())
		{
			if (!Job.Poll())
			{
				using EJob = FDIMapBakeJob::EKind;
				const TCHAR* Did = Job.Kind == EJob::Bake ? TEXT("Baked") : Job.Kind == EJob::Export ? TEXT("Exported to") : TEXT("Imported");
				JobNote = Job.bDone ? FString::Printf(TEXT("%s %s"), Did, *Job.Result) : FString::Printf(TEXT("Didn't work: %s"), *Job.Result);
				if (Job.bDone && Job.Kind == EJob::Bake) { BakeName.Reset(); BakeSeed.Reset(); }
			}
			if (Page == EPage::MakeMap || Page == EPage::MyMaps || Page == EPage::MapOne || Page == EPage::ImportMap) Refresh();
		}
	}
	// Make a Map > Pick on a map: the left stick moves the map; its zoom and any problem shown on the page.
	if (Page == EPage::PickPlace && Picker)
	{
		if (const APlayerController* PC = Owner.Get())
		{
			const float SX = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX), SY = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
			if (FMath::Abs(SX) > 0.2f || FMath::Abs(SY) > 0.2f) Picker->PanBy(FVector2D(SX, -SY) * 700.0 * InDeltaTime);
		}
		if (InCurrentTime >= NextRefresh)
		{
			NextRefresh = InCurrentTime + 0.5;
			Refresh();
		}
	}
	// Pages that show live numbers (the pad, the network's games, the clock) read again a few times a second.
	if (InCurrentTime >= NextRefresh && (Page == EPage::PadCheck || Page == EPage::Join || Page == EPage::Gameplay || Page == EPage::Pause))
	{
		NextRefresh = InCurrentTime + 0.25;
		if (!FSlateApplication::Get().HasAnyMouseCaptor()) Refresh();
	}
}

int32 SDIFrontMenu::FindRow(const FString& InLabel) const
{
	// (the test's labels have _ for spaces: a command line splits at spaces)
	const FString Label = InLabel.Replace(TEXT("_"), TEXT(" "));
	for (int32 I = 0; I < Rows.Num(); ++I)
		if (Rows[I].Label.Equals(Label, ESearchCase::IgnoreCase)) return I;
	for (int32 I = 0; I < Rows.Num(); ++I)
		if (Rows[I].Label.StartsWith(Label, ESearchCase::IgnoreCase)) return I;
	return INDEX_NONE;
}

FString SDIFrontMenu::RunTestStep(const FString& Step)
{
	FString Key, Value;
	if (!Step.Split(TEXT(":"), &Key, &Value)) Key = Step;
	Key = Key.ToLower();
	auto Choose = [this](const FString& Label) -> FString {
		const int32 I = FindRow(Label);
		if (I == INDEX_NONE) return FString::Printf(TEXT("no \"%s\" on %s"), *Label, *PageTitle());
		if (!Rows[I].Works()) return FString::Printf(TEXT("\"%s\" can't be chosen on %s"), *Label, *PageTitle());
		Selected = I;
		ChooseRow(I);
		return FString();
	};
	static const TMap<FString, FString> Labels = {
		{TEXT("solo"), TEXT("Start Solo")}, {TEXT("host"), TEXT("Host Game")}, {TEXT("join"), TEXT("Join Game")}, {TEXT("settings"), TEXT("Settings")},
		{TEXT("graphics"), TEXT("Graphics")}, {TEXT("sound"), TEXT("Sound")}, {TEXT("gameplay"), TEXT("Gameplay")}, {TEXT("controller"), TEXT("Controller")},
		{TEXT("keys"), TEXT("Key bindings")}, {TEXT("padcheck"), TEXT("Controller check")}, {TEXT("profile"), TEXT("Profile")}, {TEXT("debug"), TEXT("Debug")},
		{TEXT("maxmoney"), TEXT("Max my money")}, {TEXT("maxrep"), TEXT("Max my rep")}, {TEXT("help"), TEXT("Help")},
		{TEXT("new"), TEXT("New Game")}, {TEXT("yes"), TEXT("Delete it")}, {TEXT("keep"), TEXT("Keep it")}, {TEXT("save"), TEXT("Save game")},
		{TEXT("continue"), TEXT("Continue")}, {TEXT("totitle"), TEXT("Return to title")}, {TEXT("makemap"), TEXT("Make a Map")},
		{TEXT("mymaps"), TEXT("My maps")}, {TEXT("importmap"), TEXT("Import a map")}, {TEXT("pickplace"), TEXT("Pick on a map")},
		{TEXT("pickmiddle"), TEXT("Pick the middle of the view")}, {TEXT("useplace"), TEXT("Use this place")}};
	if (const FString* Label = Labels.Find(Key)) return Choose(*Label);
	if (Key == TEXT("back")) { Back(); return FString(); }
	if (Key == TEXT("bakestart") || Key == TEXT("bakefeed") || Key == TEXT("bakedone"))
	{
		// A bake with no Python: bake.py's own lines (as test_bake.py's whole bake prints them) fed in a few at
		// a time, so the bake screen is checked in the game without the internet or the baker.
		static const TCHAR* Lines[] = {
			TEXT("BAKE STEPS Finding the place|OpenStreetMap|Heights|The yard|Shaping the ground|Places|Trees|Ground plants|Writing the map"),
			TEXT("BAKE 0.0 [1/9 0] Finding the place: looking up the place"),
			TEXT("BAKE 1.0 [1/9 50] Finding the place: the square: 6 km across"),
			TEXT("BAKE 2.0 [2/9 0] OpenStreetMap: the square's roads, tracks, burns and woods"),
			TEXT("BAKE 6.0 [2/9 50] OpenStreetMap: 17 ways (0:12)"),
			TEXT("BAKE 10.0 [3/9 0] Heights: LiDAR tile 1 of 12"),
			TEXT("BAKE 22.5 [3/9 25] Heights: LiDAR tile 4 of 12: 3.2 MB in (0:41)"),
			TEXT("BAKE 35.0 [3/9 50] Heights: LiDAR tile 7 of 12 (1:10)"),
			TEXT("BAKE 60.0 [4/9 0] The yard: level ground beside a track"),
			TEXT("BAKE 64.0 [5/9 0] Shaping the ground: tracks and burns"),
			TEXT("BAKE 75.0 [5/9 50] Shaping the ground: chunk 40 of 80"),
			TEXT("BAKE 86.0 [6/9 0] Places: ruins and fanks"),
			TEXT("BAKE 88.0 [7/9 0] Trees: canopy"),
			TEXT("BAKE 94.0 [8/9 0] Ground plants"),
			TEXT("BAKE 97.0 [9/9 0] Writing the map: the credits"),
			TEXT("BAKE 100.0 [9/9 100] Writing the map: done")};
		static int32 Fed = 0;
		FDIMapBakeJob& Job = FDIMapBakeJob::Get();
		if (Key == TEXT("bakestart"))
		{
			if (Page != EPage::MakeMap) GoTo(EPage::MakeMap);
			FDIMapBakeJob::FBake B;
			B.Name = TEXT("Screen check");
			B.Place = TEXT("NO 150 910");
			Job.StartTest(B);
			JobNote.Reset();
			Fed = 0;
			for (; Fed < 3; ++Fed) Job.TestLine(Lines[Fed]);
		}
		else if (Key == TEXT("bakefeed"))
			for (int32 N = 0; N < 5 && Fed < (int32)UE_ARRAY_COUNT(Lines); ++N, ++Fed) Job.TestLine(Lines[Fed]);
		else
		{
			for (; Fed < (int32)UE_ARRAY_COUNT(Lines); ++Fed) Job.TestLine(Lines[Fed]);
			Job.TestLine(TEXT("BAKE DONE (the screen check: nothing written)"));
		}
		Refresh();
		UE_LOG(LogDeadIron, Display, TEXT("title: bake screen fed %d lines: %.0f%%, step %d of %d (%s)"), Fed, Job.Percent, Job.Step, Job.Steps, *Job.StepName);
		return FString();
	}
	if (Key == TEXT("bakecheck"))
	{
		const FString Why = BakeScreenCheck();
		if (!Why.IsEmpty()) FMenuTest::Get().Fail(TEXT("bakecheck"), Why);   // (recorded once, not retried)
		return FString();
	}
	if (Key == TEXT("still"))
	{
		// The mouse over each row in turn (as OnMouseMove picks it): the panel's size must not change.
		if (!PanelBox.IsValid()) return TEXT("no panel");
		const float Scale = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetApplicationScale() : 1.f;
		const int32 Was = Selected;
		PanelBox->SlatePrepass(Scale);
		const FVector2D First = PanelBox->GetDesiredSize();
		FString Moved;
		int32 Tried = 0;
		for (int32 I = 0; I < Rows.Num() && Moved.IsEmpty(); ++I)
		{
			if (!Rows[I].Works()) continue;
			Selected = I;
			++Tried;
			PanelBox->SlatePrepass(Scale);
			const FVector2D D = PanelBox->GetDesiredSize();
			if (!D.Equals(First, 0.5))
				Moved = FString::Printf(TEXT("the menu changed size on \"%s\": %.0f x %.0f, was %.0f x %.0f"), *Rows[I].Label, D.X, D.Y, First.X, First.Y);
		}
		Selected = Was;
		PanelBox->SlatePrepass(Scale);
		UE_LOG(LogDeadIron, Display, TEXT("title: still on %s: %d rows hovered, %s"), *PageTitle(), Tried,
			Moved.IsEmpty() ? *FString::Printf(TEXT("%.0f x %.0f throughout, ok"), First.X, First.Y) : *Moved);
		if (!Moved.IsEmpty()) FMenuTest::Get().Fail(TEXT("still"), Moved);   // (recorded once, not retried)
		return FString();
	}
	if (Key == TEXT("load") || Key == TEXT("delete"))
	{
		if (Page != EPage::Load && Page != EPage::Delete)
		{
			const FString Why = Choose(Key == TEXT("load") ? TEXT("Load Game") : TEXT("Delete Game"));
			if (!Why.IsEmpty()) return Why;
		}
		return Value.IsEmpty() ? FString() : Choose(TEXT("Game ") + Value);
	}
	if (Key == TEXT("map"))
	{
		for (const UDISession::FMapChoice& M : UDISession::Maps())
			if (M.Name.Equals(Value, ESearchCase::IgnoreCase) || FPackageName::GetShortName(M.Path).Equals(Value, ESearchCase::IgnoreCase))
			{
				if (UDISession* S = Session()) S->ChooseMap(M.Path);
				Refresh();
				return FString();
			}
		return FString::Printf(TEXT("no map %s built"), *Value);
	}
	if (Key == TEXT("set"))
	{
		FString Label, By;
		if (!Value.Split(TEXT("="), &Label, &By)) return TEXT("set:<row>=<+n|-n>");
		const int32 I = FindRow(Label);
		if (I == INDEX_NONE || !Rows[I].Step) return FString::Printf(TEXT("no row \"%s\" to change on %s"), *Label, *PageTitle());
		const int32 N = FCString::Atoi(*By);
		for (int32 K = 0; K < FMath::Abs(N); ++K) StepRow(I, N > 0 ? 1 : -1);
		const int32 J = FindRow(Label);
		UE_LOG(LogDeadIron, Display, TEXT("title: %s now %s"), *Label, J != INDEX_NONE ? *Rows[J].Value : TEXT("?"));
		return FString();
	}
	if (Key == TEXT("sweep"))
	{
		// Every row that can change, one step on and one back (the window's own rows aside: they remake
		// the window, which a test needn't), so every setting's apply runs once.
		int32 Swept = 0;
		static const TSet<FString> Skip = {TEXT("Window mode"), TEXT("Resolution"), TEXT("Monitor"), TEXT("HDR"), TEXT("VSync")};
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			if (!Rows[I].Step || Rows[I].bDisabled || Rows[I].Kind == EKind::Action || Rows[I].Kind == EKind::Keys || Skip.Contains(Rows[I].Label)) continue;
			const FString Label = Rows[I].Label, Was = Rows[I].Value;
			StepRow(I, 1);
			const int32 J = FindRow(Label);
			if (J != INDEX_NONE) StepRow(J, -1);
			const int32 K = FindRow(Label);
			UE_LOG(LogDeadIron, Display, TEXT("title: swept %s: %s -> back to %s"), *Label, *Was, K != INDEX_NONE ? *Rows[K].Value : TEXT("?"));
			++Swept;
		}
		UE_LOG(LogDeadIron, Display, TEXT("title: swept %d rows on %s (settings applied %d times)"), Swept, *PageTitle(), FDISettings::Applied);
		return FString();
	}
	return FString::Printf(TEXT("unknown step %s"), *Step);
}

// Make a Map while baking (Docs/MapBaker.md "Baking"): what's being baked and the time so far, the whole bake's
// bar with its percent, then one bar per stage (its name, the bar, its percent: done ones full and green,
// this one filling, the rest empty), what it's doing now, and a warning if the baker goes quiet. The rows
// and their sizes are fixed (Sim/Map/BakeProgress BakeScreen, checked by SimTest bake_progress_test); only
// the bars' fills and the words change, read from the job as each frame is drawn.
TSharedRef<SWidget> SDIFrontMenu::MakeBakeBars()
{
	using DeadIronSim::FBakeStage;
	namespace BS = DeadIronSim::BakeScreen;
	const int32 N = (int32)FDIMapBakeJob::Get().Progress.Stages().size();
	const float BarW = BS::Width - BS::NameWidth - BS::PercentWidth - 2.f * BS::BarGap;
	const float OverallW = BS::Width - BS::PercentWidth - BS::BarGap;
	auto Keep = [this](const FString& Name, TSharedRef<SWidget> W) { BakeBoxes.Emplace(Name, W); return W; };
	// A bar: its groove, and the fill from the left by Frac() of its width.
	auto Bar = [](float W, float H, TFunction<float()> Frac, TFunction<FLinearColor()> Colour) -> TSharedRef<SWidget> {
		return SNew(SBox).WidthOverride(W).HeightOverride(H)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Groove)).Padding(0.f).HAlign(HAlign_Left)
				[
					SNew(SBox).HeightOverride(H).WidthOverride_Lambda([W, Frac]() { return FOptionalSize(FMath::Clamp(Frac(), 0.f, 1.f) * W); })
					[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor_Lambda([Colour]() { return FSlateColor(Colour()); })]
				]
			];
	};
	auto Stage = [](int32 I) {
		const std::vector<FBakeStage> S = FDIMapBakeJob::Get().Progress.Stages();
		return I < (int32)S.size() ? S[I] : FBakeStage();
	};
	auto Fixed = [](float W, float H, TSharedRef<SWidget> In) { return SNew(SBox).WidthOverride(W).HeightOverride(H).VAlign(VAlign_Center)[In]; };

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	// What's being baked, and the time so far.
	Box->AddSlot().AutoHeight()
		[
			Keep(TEXT("head"), Fixed(BS::Width, BS::HeadHeight,
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Font(17, true)).ColorAndOpacity(Ink)
					.Text_Lambda([]() {
						const FDIMapBakeJob& J = FDIMapBakeJob::Get();
						const FString Name = J.Baking.Name.IsEmpty() ? FString(TEXT("your map")) : J.Baking.Name;
						return FText::FromString(J.Step > 0 ? FString::Printf(TEXT("Baking %s: %s"), *Name, *J.StepName) : FString::Printf(TEXT("Baking %s"), *Name));
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Dim)
					.Text_Lambda([]() {
						const int32 Took = int32(FPlatformTime::Seconds() - FDIMapBakeJob::Get().StartedAt);
						return FText::FromString(FString::Printf(TEXT("%d:%02d so far"), Took / 60, Took % 60));
					})
				]))
		];
	// The whole bake.
	Box->AddSlot().AutoHeight().Padding(0.f, BS::Gap, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, BS::BarGap, 0.f)
			[
				Fixed(OverallW, BS::OverallHeight,
					Keep(TEXT("overall"), Bar(OverallW, BS::OverallBar, []() { return FDIMapBakeJob::Get().Progress.Overall(); }, []() { return Fill; })))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				Keep(TEXT("overall percent"), Fixed(BS::PercentWidth, BS::OverallHeight,
					SNew(STextBlock).Font(Font(18, true)).ColorAndOpacity(Ink).Justification(ETextJustify::Right)
					.Text_Lambda([]() { const FDIMapBakeJob& J = FDIMapBakeJob::Get(); return FText::FromString(UTF8_TO_TCHAR(DeadIronSim::PercentText(J.Progress.Percent, J.Progress.bDone).c_str())); })))
			]
		];
	// One row per stage.
	TSharedRef<SVerticalBox> Stages = SNew(SVerticalBox);
	for (int32 I = 0; I < N; ++I)
	{
		const FString StageTag = FString::Printf(TEXT("stage %d"), I + 1);
		auto Colour = [Stage, I]() {
			const FBakeStage S = Stage(I);
			return S.State == FBakeStage::EState::Now ? Ink : Dim;
		};
		Stages->AddSlot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, BS::BarGap, 0.f)
				[
					Keep(StageTag + TEXT(" name"), Fixed(BS::NameWidth, BS::StageHeight,
						SNew(STextBlock).Font(Font(14)).ColorAndOpacity_Lambda([Colour]() { return FSlateColor(Colour()); })
						.Text_Lambda([Stage, I]() { return FText::FromString(UTF8_TO_TCHAR(Stage(I).Name.c_str())); })))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, BS::BarGap, 0.f)
				[
					Fixed(BarW, BS::StageHeight,
						Keep(StageTag + TEXT(" bar"), Bar(BarW, BS::StageBar, [Stage, I]() { return Stage(I).Frac; },
							[Stage, I]() { return Stage(I).State == FBakeStage::EState::Done ? FillDone : Fill; })))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					Keep(StageTag + TEXT(" percent"), Fixed(BS::PercentWidth, BS::StageHeight,
						SNew(STextBlock).Font(Font(14)).Justification(ETextJustify::Right).ColorAndOpacity_Lambda([Colour]() { return FSlateColor(Colour()); })
						.Text_Lambda([Stage, I]() {
							const FBakeStage S = Stage(I);
							return FText::FromString(S.State == FBakeStage::EState::ToCome ? FString(TEXT("-")) : FString::Printf(TEXT("%d%%"), FMath::FloorToInt(S.Frac * 100.f + 0.001f)));
						})))
				]
			];
	}
	Box->AddSlot().AutoHeight().Padding(0.f, BS::Gap, 0.f, 0.f)[Stages];
	// What it's doing now, and a warning if the baker's gone quiet.
	Box->AddSlot().AutoHeight().Padding(0.f, BS::Gap, 0.f, 0.f)
		[
			Keep(TEXT("detail"), Fixed(BS::Width, BS::DetailHeight,
				SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Dim).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([]() { const FDIMapBakeJob& J = FDIMapBakeJob::Get(); return FText::FromString(J.Steps > 0 ? J.Detail : J.What); })))
		];
	Box->AddSlot().AutoHeight()
		[
			Keep(TEXT("warn"), Fixed(BS::Width, BS::WarnHeight,
				SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Warn).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([]() {
					const int32 Quiet = int32(FPlatformTime::Seconds() - FDIMapBakeJob::Get().LastNewsAt);
					return FText::FromString(Quiet >= 20 ? FString::Printf(TEXT("Nothing heard from the baker for %d s: it may be stuck (Stop baking, then Bake again carries on from what it downloaded)"), Quiet) : FString());
				})))
		];
	return SNew(SBox).Padding(FMargin(4.f, 6.f, 4.f, 10.f)).HAlign(HAlign_Left)[Box];
}

// The bake screen where it was drawn (the "bakecheck" step): every bar and word box apart from every other and
// inside the panel, every row of the page apart, the rows not remade since the last check, and the bars
// further on than at the last check (or as far, once full).
FString SDIFrontMenu::BakeScreenCheck()
{
	static float LastOverall = -1.f;
	static int32 LastRemade = -1;
	const FDIMapBakeJob& Job = FDIMapBakeJob::Get();
	if (Page != EPage::MakeMap) return TEXT("not on Make a Map");
	if (!Job.IsRunning()) return TEXT("no bake running");
	if (BakeBoxes.IsEmpty()) return TEXT("no bars on the page");
	if (!PanelBox.IsValid()) return TEXT("no panel");
	struct FR { FString What; FVector2D A, B; };
	auto RectOf = [](const FString& What, const TSharedPtr<SWidget>& W) {
		const FGeometry G = W->GetPaintSpaceGeometry();
		const FVector2D A = G.GetAbsolutePosition();
		return FR{What, A, A + G.GetAbsoluteSize()};
	};
	auto Overlap = [](const FR& X, const FR& Y) { return X.A.X < Y.B.X - 0.5 && Y.A.X < X.B.X - 0.5 && X.A.Y < Y.B.Y - 0.5 && Y.A.Y < X.B.Y - 0.5; };
	const FR PanelR = RectOf(TEXT("panel"), PanelBox);
	TArray<FR> Boxes;
	for (const TPair<FString, TSharedPtr<SWidget>>& P : BakeBoxes) Boxes.Add(RectOf(P.Key, P.Value));
	const int32 Stages = (int32)Job.Progress.Stages().size();
	if (Stages != Job.Steps || Stages < 1) return FString::Printf(TEXT("%d stage bars for a bake of %d steps"), Stages, Job.Steps);
	for (const FR& R : Boxes)
	{
		if ((R.B - R.A).X < 1.0 || (R.B - R.A).Y < 1.0) return R.What + TEXT(" has no size (not laid out)");
		if (R.A.X < PanelR.A.X - 0.5 || R.B.X > PanelR.B.X + 0.5 || R.A.Y < PanelR.A.Y - 0.5 || R.B.Y > PanelR.B.Y + 0.5)
			return FString::Printf(TEXT("%s is outside the panel (%.0f,%.0f to %.0f,%.0f; the panel %.0f,%.0f to %.0f,%.0f)"), *R.What, R.A.X, R.A.Y, R.B.X, R.B.Y, PanelR.A.X, PanelR.A.Y, PanelR.B.X, PanelR.B.Y);
	}
	for (int32 I = 0; I < Boxes.Num(); ++I)
		for (int32 J = I + 1; J < Boxes.Num(); ++J)
			if (Overlap(Boxes[I], Boxes[J]))
				return FString::Printf(TEXT("%s is drawn on top of %s"), *Boxes[I].What, *Boxes[J].What);
	TArray<FR> Lines;
	for (int32 I = 0; I < RowWidgets.Num(); ++I)
		if (RowWidgets[I].IsValid() && Rows.IsValidIndex(I)) Lines.Add(RectOf(Rows[I].Label, RowWidgets[I]));
	for (int32 I = 0; I < Lines.Num(); ++I)
	{
		if ((Lines[I].B - Lines[I].A).Y < 1.0) return Lines[I].What + TEXT(" has no height (not laid out)");
		for (int32 J = I + 1; J < Lines.Num(); ++J)
			if (Overlap(Lines[I], Lines[J])) return FString::Printf(TEXT("the rows \"%s\" and \"%s\" are drawn on top of each other"), *Lines[I].What, *Lines[J].What);
	}
	// Not remade (the flicker), and moving on.
	const float Overall = Job.Progress.Overall();
	FString Why;
	if (LastRemade >= 0 && Remade != LastRemade) Why = FString::Printf(TEXT("the rows were remade %d times during the bake (they flicker)"), Remade - LastRemade);
	else if (LastOverall >= 0.f && !(Overall > LastOverall || (Overall >= 1.f && LastOverall >= 1.f))) Why = FString::Printf(TEXT("the bar didn't move on: %.0f%%, was %.0f%%"), Overall * 100.f, LastOverall * 100.f);
	UE_LOG(LogDeadIron, Display, TEXT("title: bake screen: %d stage bars, %d rows, %.0f%% (step %d of %d), rows made %d times, %s"),
		Stages, Lines.Num(), Overall * 100.f, Job.Step, Job.Steps, Remade, Why.IsEmpty() ? TEXT("laid out cleanly, ok") : *Why);
	LastOverall = Overall;
	LastRemade = Remade;
	return Why;
}
