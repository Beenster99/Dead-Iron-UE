#include "UI/DILoadingScreen.h"
#include "UI/Front/DIStyle.h"
#include "Net/DINetVersion.h"

#include "DeadIron.h"
#include "Game/DIPlayerController.h"
#include "Net/DISession.h"
#include "ContentStreaming.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LevelStreaming.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "MoviePlayer.h"
#include "PipelineStateCache.h"
#include "RHI.h"
#include "ShaderPipelineCache.h"
#include "Styling/CoreStyle.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SWeakWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace DILoadingDetail
{
// How long each wait may hold the player at most (seconds): a slow PC still gets in.
constexpr double PlayerCap = 20.0;    // a joined game's character from the host
constexpr double WorldCap = 60.0;     // the cells around the player streamed and shown
// The shaders are waited for to the last one (the person, 15 Dec 2026: "this screen disappears when the game
// and all shaders have completed", so the menus and the first minute never stutter). The long limits below are
// only there so a count that never reaches nothing can't keep a player out for good: StallCap hands over if
// the count hasn't come down at all for that long.
constexpr double ShadersCap = 600.0;  // the PSOs compiled
constexpr double StallCap = 45.0;     // no PSO finished in this long: stuck, not slow
constexpr double TexturesCap = 15.0;  // textures up to the mips the view wants
// The frame rate steady: Lumen, distance fields, shadows built, AND the game's own start-up work done (0.18.0,
// 16 Dec: the estate's far recovery jobs spawn their wrecks and cut their rust holes over the first 30-60
// frames, 1-2 s a frame; the old 8 s limit handed the person a title menu at 4 fps). Waited for, not timed out.
constexpr double SettleCap = 120.0;
constexpr double TotalCap = 720.0;
constexpr bool bWarmOverlay = false;  // the splash over the running game (Begin): off since 18 Dec 2026
constexpr double MinShown = 1.0;      // never just a flicker
constexpr double FadeSeconds = 0.35;
// Settled: this many frames in a row faster than 50 fps, all else ready for a second.
constexpr int32 SettleFrames = 90;    // ~1.5 s of smooth frames in a row
constexpr float SettleMs = 20.f;
constexpr int32 MinFrames = 30;       // frames drawn before any wait can pass (the first ones run BeginPlay)
constexpr double PsosQuietFor = 2.0;  // no PSO waiting for this long (they come back as things spawn)

const FLinearColor Back(0.035f, 0.032f, 0.028f, 1.f);
const FLinearColor Ink(0.92f, 0.90f, 0.84f);
const FLinearColor Dim(0.62f, 0.60f, 0.55f);
const FLinearColor Rust(0.78f, 0.42f, 0.16f);
const FLinearColor Groove(0.12f, 0.11f, 0.10f);

FSlateFontInfo Font(int32 Size, bool bBold = false)
{
	// (The period type, UI/Front/DIStyle: the stencil for the title, Barlow Condensed for the rest.)
	return FDIStyle::Info(bBold ? EDIFace::Stencil : EDIFace::Value, Size + 3);
}
}

// The splash: the game's name, what it is waiting for and a bar. Drawn by the movie player's own thread
// during a blocking load (fixed text then), and over the viewport while the world warms (bound to the
// subsystem). Solid, so nothing half-loaded shows through. It takes the keyboard and pad while it's up.
class SDILoadingSplash : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDILoadingSplash) : _Progress(0.f), _Opacity(1.f), _ShowPercent(true) {}
		SLATE_ATTRIBUTE(FText, Status)
		SLATE_ATTRIBUTE(FText, Detail)
		SLATE_ATTRIBUTE(float, Progress)
		SLATE_ATTRIBUTE(float, Opacity)
		// The bar's figure ("42%"); off for the movie player's splash, where how far a blocking load has got
		// isn't known.
		SLATE_ARGUMENT(bool, ShowPercent)
	SLATE_END_ARGS()

	void Construct(const FArguments& In)
	{
		using namespace DILoadingDetail;
		Progress = In._Progress;
		Opacity = In._Opacity;
		const float Bar = 420.f;
		TAttribute<float> Op = Opacity;
		const bool bPercent = In._ShowPercent;
		// The build, bottom right, as on the title menu: "Version 0.18.0 (build 39)".
		const FText Version = FText::FromString(DINetVersion::BuildName());
		ChildSlot
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor_Lambda([Op]() { FLinearColor C = Back; C.A = Op.Get(); return FSlateColor(C); })
			.ColorAndOpacity_Lambda([Op]() { return FLinearColor(1.f, 1.f, 1.f, Op.Get()); })
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Fill)
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 28.f, 22.f)
				[
					SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Dim).Text(Version)
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 4.f)
				[
					SNew(STextBlock).Font(Font(54, true)).ColorAndOpacity(Ink).Text(FText::FromString(TEXT("DEAD IRON")))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 40.f)
				[
					SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Dim).Text(FText::FromString(TEXT("Saddell, Kintyre")))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 10.f)
				[
					SNew(STextBlock).Font(Font(16)).ColorAndOpacity(Ink).Text(In._Status)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
					SNew(SBox).WidthOverride(Bar).HeightOverride(6.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Groove)
						]
						+ SOverlay::Slot().HAlign(HAlign_Left)
						[
							SNew(SBox)
							.WidthOverride_Lambda([this, Bar]() { return FOptionalSize(Bar * FMath::Clamp(Progress.Get(), 0.f, 1.f)); })
							[
								SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Rust)
							]
						]
					]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)
					[
						SNew(SBox).WidthOverride(56.f)
						[
							SNew(STextBlock).Font(Font(16, false)).ColorAndOpacity(Ink)
							.Visibility(bPercent ? EVisibility::Visible : EVisibility::Collapsed)
							.Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::FloorToInt(100.f * FMath::Clamp(Progress.Get(), 0.f, 1.f)))); })
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Dim).Text(In._Detail)
				]
				]
			]
		];
	}

	// Frames the splash was really drawn in (Finish logs it; the load check fails on 0, as 0.18.0-0.19.0 would
	// have: the splash was freed unseen).
	static int32 Paints;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		++Paints;
		return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer, Style, bParentEnabled);
	}

	virtual bool SupportsKeyboardFocus() const override { return true; }
	// Keys and buttons go nowhere while it's up (not to the title under it, nor to the character).
	virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override { return FReply::Handled(); }
	virtual FReply OnKeyUp(const FGeometry&, const FKeyEvent&) override { return FReply::Handled(); }
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }

private:
	TAttribute<float> Progress;
	TAttribute<float> Opacity;
};

int32 SDILoadingSplash::Paints = 0;

void UDILoadingScreen::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bLoadTest = FParse::Param(FCommandLine::Get(), TEXT("DILoadTest"));
	PreLoadHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UDILoadingScreen::OnPreLoadMap);
	PostLoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UDILoadingScreen::OnPostLoadMap);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UDILoadingScreen::Tick));
	// The game's first map (the estate, under the title) loads right after this: the splash covers it.
	PrepareForLoad();
}

void UDILoadingScreen::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Hide();
	Super::Deinitialize();
}

UDILoadingScreen* UDILoadingScreen::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UDILoadingScreen>() : nullptr;
}

bool UDILoadingScreen::IsUp(const UObject* WorldContext)
{
	const UDILoadingScreen* L = Get(WorldContext);
	return L && L->bUp && L->FadeFrom < 0.0;
}

bool UDILoadingScreen::Wanted() const
{
	// Not in the editor, not for a dedicated server, and not in the other checks' runs (they time their own
	// steps); the load check is the exception.
	if (GIsEditor || IsRunningDedicatedServer() || (FApp::IsUnattended() && !bLoadTest)) return false;
	return bLoadTest || !UDISession::IsTestRun();
}

UWorld* UDILoadingScreen::GameWorld() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetWorld() : nullptr;
}

float UDILoadingScreen::Opacity() const
{
	if (FadeFrom < 0.0) return 1.f;
	return FMath::Clamp(1.f - float((FPlatformTime::Seconds() - FadeFrom) / DILoadingDetail::FadeSeconds), 0.f, 1.f);
}

void UDILoadingScreen::PrepareForLoad()
{
	if (!Wanted() || !IsMoviePlayerEnabled() || !GetMoviePlayer()) return;
	FLoadingScreenAttributes A;
	A.bAutoCompleteWhenLoadingCompletes = true;
	A.bMoviesAreSkippable = false;
	A.MinimumLoadingScreenDisplayTime = 0.f;
	// (Drawn on the movie player's thread: fixed text, nothing bound to the game.)
	A.WidgetLoadingScreen = SNew(SDILoadingSplash)
		.Status(FText::FromString(TEXT("Loading the game files")))
		.Detail(FText::GetEmpty())
		.Progress(0.03f)
		.ShowPercent(false);
	GetMoviePlayer()->SetupLoadingScreen(A);
}

void UDILoadingScreen::OnPreLoadMap(const FString& Map)
{
	PrepareForLoad();
}

void UDILoadingScreen::OnPostLoadMap(UWorld* World)
{
	if (!World || World != GameWorld()) return;
	// The viewport's widgets went with the old map: up again over the new one while it warms.
	bUp = false;
	Widget.Reset();
	SplashWidget.Reset();
	Begin(FText::FromString(TEXT("Loading the estate")));
}

void UDILoadingScreen::Begin(const FText& What)
{
	// The splash over the running game is OFF (the person, 18 Dec 2026, 0.20.1: "it sits there waiting for
	// stable frames - for a long time. Please remove it and just load the game"). Only the movie player's
	// splash during a blocking map load is left; once the map is in, the game goes straight to the title or
	// to play. The menus' files are still read now, so the first click doesn't stall. The rest of the warm-up
	// code stays for now, unused, in case a lighter version is wanted later.
	FDIStyle::Warm();
	if (!DILoadingDetail::bWarmOverlay || !Wanted()) return;
	const double Now = FPlatformTime::Seconds();
	Title = What;
	StatusText = What;
	DetailText = FText::GetEmpty();
	Began = Now;
	StageSince = Now;
	Stage = EStage::Player;
	FadeFrom = -1.0;
	GoodFrames = 0;
	AllReadySince = -1.0;
	MostPsos = 0;
	MostTextures = 0;
	Shown = 0.f;
	FramesSeen = 0;
	PsosSeenAt = Now;
	LastPsos = MAX_uint32;
	PsosFellAt = Now;
	// The menus' fonts, plate and card scans and click sounds, read now rather than on the first hover.
	FDIStyle::Warm();
	// The bundled PSO cache (if this build has one) compiles flat out while nobody is playing.
	FShaderPipelineCache::SetBatchMode(FShaderPipelineCache::BatchMode::Fast);
	Show();
	UE_LOG(LogDeadIron, Log, TEXT("Loading: %s"), *What.ToString());
}

void UDILoadingScreen::Show()
{
	UWorld* World = GameWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport) return;
	if (!bUp || !Widget.IsValid())
	{
		TWeakObjectPtr<UDILoadingScreen> Self(this);
		TSharedRef<SWidget> Splash = SNew(SDILoadingSplash)
			.Status_Lambda([Self]() { return Self.IsValid() ? Self->Status() : FText::GetEmpty(); })
			.Detail_Lambda([Self]() { return Self.IsValid() ? Self->Detail() : FText::GetEmpty(); })
			.Progress_Lambda([Self]() { return Self.IsValid() ? Self->Progress() : 1.f; })
			.Opacity_Lambda([Self]() { return Self.IsValid() ? Self->Opacity() : 0.f; });
		// (Kept here as well: the SWeakWidget holds it only weakly. Until 0.19.0 nothing else did, so the splash
		// was freed the moment it was made and never drawn: the person saw the title menu, usable, with the
		// estate still loading behind it.)
		SplashWidget = Splash;
		Widget = SNew(SWeakWidget).PossiblyNullContent(Splash);
		// Over everything, menus and help included.
		Viewport->AddViewportWidgetContent(Widget.ToSharedRef(), 1000);
		bUp = true;
		// Hold the controls: the splash has the keyboard, the pad and the mouse.
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			FInputModeUIOnly Mode;
			Mode.SetWidgetToFocus(Splash);
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
			PC->SetInputMode(Mode);
			PC->bShowMouseCursor = false;
			PC->SetIgnoreMoveInput(true);
			PC->SetIgnoreLookInput(true);
		}
		else if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetAllUserFocus(Splash, EFocusCause::SetDirectly);
		}
	}
}

void UDILoadingScreen::Finish()
{
	const double Now = FPlatformTime::Seconds();
	UE_LOG(LogDeadIron, Log, TEXT("Loading: ready after %.1f s, the splash drawn %d times"), Now - Began, SDILoadingSplash::Paints);
	if (bLoadTest && SDILoadingSplash::Paints == 0)
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED load: the loading splash was never drawn"));
	}
	SDILoadingSplash::Paints = 0;
	FadeFrom = Now;
	Shown = 1.f;
	FShaderPipelineCache::SetBatchMode(FShaderPipelineCache::BatchMode::Background);
	// The controls back as the fade starts: to the title's menu if it's up, else to the player.
	UWorld* World = GameWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (ADIPlayerController* DIPC = Cast<ADIPlayerController>(PC)) DIPC->AfterLoading();
	else if (PC)
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->ResetIgnoreMoveInput();
		PC->ResetIgnoreLookInput();
	}
}

void UDILoadingScreen::Hide()
{
	if (Widget.IsValid())
	{
		UWorld* World = GameWorld();
		if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
			Viewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
	Widget.Reset();
	SplashWidget.Reset();
	bUp = false;
	FadeFrom = -1.0;
}

bool UDILoadingScreen::Tick(float DeltaTime)
{
	using namespace DILoadingDetail;
	if (bLoadTest) TickLoadTest(DeltaTime);
	if (!bUp) return true;
	const double Now = FPlatformTime::Seconds();
	if (FadeFrom >= 0.0)
	{
		if (Now - FadeFrom >= FadeSeconds) Hide();
		return true;
	}
	UWorld* World = GameWorld();
	if (!World || !Widget.IsValid())
	{
		Hide();
		return true;
	}
	// What's ready.
	const APlayerController* PC = World->GetFirstPlayerController();
	const bool bPlayer = World->HasBegunPlay() && PC && PC->GetPawn();
	bool bWorld = !IsAsyncLoading() && Now - Began >= 0.5;
	if (bWorld && World->IsPartitionedWorld())
		if (const UWorldPartitionSubsystem* WP = World->GetSubsystem<UWorldPartitionSubsystem>())
			bWorld = WP->IsStreamingCompleted();
	if (bWorld)
		for (const ULevelStreaming* L : World->GetStreamingLevels())
			if (L && ((L->ShouldBeLoaded() && !L->IsLevelLoaded()) || (L->ShouldBeVisible() && !L->IsLevelVisible())))
			{
				bWorld = false;
				break;
			}
	const uint32 Psos = FShaderPipelineCache::NumPrecompilesRemaining() + uint32(PipelineStateCache::NumActivePrecacheRequests());
	const int32 Textures = IStreamingManager::Get().GetNumWantingResources();
	MostPsos = FMath::Max(MostPsos, Psos);
	if (Psos < LastPsos || Psos == 0) PsosFellAt = Now;
	LastPsos = Psos;
	// Stuck, not slow: the count hasn't come down at all for StallCap (some never reach nothing).
	const bool bPsosStuck = Psos > 0 && Now - PsosFellAt > StallCap;
	++FramesSeen;
	if (Psos > 0) PsosSeenAt = Now;
	// (The counts read nothing before the world's first frames have spawned its things, so nothing passes
	// before MinFrames, and the shaders only once none has been waiting for PsosQuietFor.)
	const bool bWarm = FramesSeen >= MinFrames;
	const bool bPsosDone = bWarm && ((Psos == 0 && Now - PsosSeenAt >= PsosQuietFor) || bPsosStuck);
	MostTextures = FMath::Max(MostTextures, Textures);

	// The first wait not yet done (one held past its limit counts as done).
	const double InStage = Now - StageSince;
	auto Done = [&](EStage S, bool bReady, double Cap) { return bReady || (Stage == S && InStage > Cap) || Stage > S; };
	EStage Want = EStage::Settle;
	if (!Done(EStage::Player, bPlayer, PlayerCap)) Want = EStage::Player;
	else if (!Done(EStage::World, bWorld && bWarm, WorldCap)) Want = EStage::World;
	else if (!Done(EStage::Shaders, bPsosDone, ShadersCap)) Want = EStage::Shaders;
	else if (!Done(EStage::Textures, Textures == 0, TexturesCap)) Want = EStage::Textures;
	// (Past a stage it isn't gone back to, so a limit holds; new work shows in the bar's detail.)
	if (Want > Stage)
	{
		UE_LOG(LogDeadIron, Log, TEXT("Loading: stage %d after %.1f s (%u PSOs, %d textures waiting)"), int32(Want), Now - Began, Psos, Textures);
		Stage = Want;
		StageSince = Now;
		AllReadySince = -1.0;
		GoodFrames = 0;
	}

	// Settle: everything in, and the frames fast for a moment (Lumen's cache, the shadows built).
	const float Ms = FApp::GetDeltaTime() * 1000.f;
	if (Stage == EStage::Settle)
	{
		if (AllReadySince < 0.0) AllReadySince = Now;
		GoodFrames = Ms < SettleMs ? GoodFrames + 1 : 0;
		const bool bSettled = GoodFrames >= SettleFrames && Now - AllReadySince >= 1.0 && bPsosDone;
		// (The settle limit never hands over with shaders still compiling: they'd stutter the menus.)
		const bool bShadersDone = bPsosDone;
		if ((bSettled || (Now - StageSince > SettleCap && bShadersDone) || Now - Began > TotalCap) && Now - Began >= MinShown)
		{
			if (!bSettled) { UE_LOG(LogDeadIron, Log, TEXT("Loading: handed over before the frame rate settled (%.1f ms)"), Ms); }
			Finish();
			return true;
		}
	}
	else if (Now - Began > TotalCap)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("Loading: gave up waiting after %.0f s (stage %d, %u PSOs, %d textures)"), Now - Began, int32(Stage), Psos, Textures);
		Finish();
		return true;
	}

	// The words and the bar.
	float Frac = 0.f;
	switch (Stage)
	{
	case EStage::Player:
		StatusText = FText::FromString(World->GetNetMode() == NM_Client ? TEXT("Step 1 of 5: joining the game") : TEXT("Step 1 of 5: getting the player ready"));
		DetailText = FText::GetEmpty();
		Frac = float(FMath::Min(1.0, InStage / 4.0));
		break;
	case EStage::World:
		StatusText = FText::FromString(TEXT("Step 2 of 5: loading the land around you"));
		DetailText = FText::GetEmpty();
		Frac = 1.f - FMath::Exp(-float(InStage) / 4.f);
		break;
	case EStage::Shaders:
		StatusText = FText::FromString(TEXT("Step 3 of 5: compiling shaders"));
		DetailText = FText::FromString(FString::Printf(TEXT("%u of %u left"), Psos, MostPsos));
		Frac = MostPsos ? 1.f - float(Psos) / float(MostPsos) : 1.f;
		break;
	case EStage::Textures:
		StatusText = FText::FromString(TEXT("Step 4 of 5: loading textures"));
		DetailText = FText::FromString(FString::Printf(TEXT("%d left"), Textures));
		Frac = MostTextures ? 1.f - float(Textures) / float(MostTextures) : 1.f;
		break;
	default:
		StatusText = FText::FromString(Psos > 0 ? TEXT("Step 5 of 5: finishing the last shaders") : TEXT("Step 5 of 5: setting out the estate"));
		DetailText = Psos > 0 ? FText::FromString(FString::Printf(TEXT("%u shaders left"), Psos))
							  : FText::FromString(FString::Printf(TEXT("waiting for a smooth frame rate (%.0f fps now)"), Ms > 0.f ? 1000.f / Ms : 0.f));
		Frac = FMath::Min(1.f, float(GoodFrames) / float(SettleFrames));
		break;
	}
	static const float Start[] = {0.f, 0.08f, 0.40f, 0.75f, 0.88f, 1.f};
	const int32 I = FMath::Clamp(int32(Stage), 0, 4);
	const float Target = Start[I] + (Start[I + 1] - Start[I]) * FMath::Clamp(Frac, 0.f, 1.f);
	if (Target > Shown) Shown += (Target - Shown) * FMath::Min(1.f, DeltaTime * 6.f);
	return true;
}

void UDILoadingScreen::TickLoadTest(float DeltaTime)
{
	// -DILoadTest (Tools/load_test.ps1): the game started as a player starts it, the title waited for, Start
	// Solo, the play splash waited for, then a minute of play with a slow look round, every frame timed.
	UWorld* World = GameWorld();
	if (!World || LoadTestStep >= 4) return;
	const double Now = FPlatformTime::Seconds();
	APlayerController* PC = World->GetFirstPlayerController();
	switch (LoadTestStep)
	{
	case 0:
		if (bUp || !PC || !World->HasBegunPlay()) return;
		TitleReadyAfter = Now - GStartTime;
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST load: the title is ready %.1f s after the game started"), TitleReadyAfter);
		LoadTestStep = 1;
		LoadTestAt = Now;
		return;
	case 1:
		if (Now - LoadTestAt < 2.0) return;
		if (UDISession* S = UDISession::Get(World)) S->PlaySolo();
		LoadTestStep = 2;
		LoadTestAt = Now;
		return;
	case 2:
		if (bUp && FadeFrom < 0.0) return;
		if (Now - LoadTestAt < 0.5) return;   // (the splash goes up within the frame Start Solo is pressed)
		PlayReadyAfter = Now - LoadTestAt;
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST load: play handed over %.1f s after Start Solo"), PlayReadyAfter);
		// The play check (Game/DIPlayTest.h) takes it from here: its own minutes of play, its own judging and quit.
		if (FParse::Param(FCommandLine::Get(), TEXT("DIPlayTest")))
		{
			LoadTestStep = 4;
			return;
		}
		LoadTestStep = 3;
		LoadTestAt = Now;
		FrameMs.Reset();
		WindowAt = Now;
		WindowFrame = WindowGame = WindowRender = WindowGpu = 0.0;
		WindowFrames = 0;
		return;
	default:
		break;
	}
	// Measuring: a turn every 18 s, so the whole yard comes into view.
	FrameMs.Add(FApp::GetDeltaTime() * 1000.f);
	WindowFrame += FApp::GetDeltaTime() * 1000.0;
	WindowGame += FPlatformTime::ToMilliseconds(GGameThreadTime);
	WindowRender += FPlatformTime::ToMilliseconds(GRenderThreadTime);
	WindowGpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	++WindowFrames;
	if (Now - WindowAt >= 10.0)
	{
		const double F = FMath::Max(1, WindowFrames);
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST load: %2.0f-%2.0f s: %.1f fps, frame %.1f ms, game %.1f ms, render %.1f ms, GPU %.1f ms, facing yaw %.0f, at %s"),
			WindowAt - LoadTestAt, Now - LoadTestAt, 1000.0 * F / FMath::Max(1.0, WindowFrame), WindowFrame / F, WindowGame / F, WindowRender / F, WindowGpu / F,
			PC ? PC->GetControlRotation().Yaw : 0.f, PC && PC->GetPawn() ? *PC->GetPawn()->GetActorLocation().ToCompactString() : TEXT("?"));
		WindowAt = Now;
		WindowFrame = WindowGame = WindowRender = WindowGpu = 0.0;
		WindowFrames = 0;
	}
	if (PC) PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.f, 20.f * DeltaTime, 0.f));
	if (Now - LoadTestAt < 60.0) return;
	LoadTestStep = 4;
	TArray<float> Sorted = FrameMs;
	Sorted.Sort();
	double Sum = 0.0;
	int32 Slow = 0, Hitches = 0;
	for (const float Ms : FrameMs)
	{
		Sum += Ms;
		if (Ms > 1000.f / 30.f) ++Slow;
		if (Ms > 50.f) ++Hitches;
	}
	const int32 N = FMath::Max(1, FrameMs.Num());
	const double Avg = Sum / N;
	const double Fps = Avg > 0.0 ? 1000.0 / Avg : 0.0;
	const float P99 = Sorted.Num() ? Sorted[FMath::Clamp(int32(Sorted.Num() * 0.99f), 0, Sorted.Num() - 1)] : 0.f;
	const float Worst = Sorted.Num() ? Sorted.Last() : 0.f;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST load: first minute %.1f fps average, 1%% low %.1f fps (%.1f ms), worst %.1f ms, %d frames under 30 fps, %d over 50 ms, %d frames"),
		Fps, P99 > 0.f ? 1000.f / P99 : 0.f, P99, Worst, Slow, Hitches, FrameMs.Num());
	TArray<FString> Why;
	if (TitleReadyAfter > 180.0) Why.Add(FString::Printf(TEXT("the title took %.0f s"), TitleReadyAfter));
	if (PlayReadyAfter > 60.0) Why.Add(FString::Printf(TEXT("Start Solo took %.0f s"), PlayReadyAfter));
	if (Fps < 59.5) Why.Add(FString::Printf(TEXT("%.1f fps average"), Fps));
	if (P99 > 1000.f / 50.f) Why.Add(FString::Printf(TEXT("1%% low %.1f fps"), 1000.f / P99));
	if (Hitches > 3) Why.Add(FString::Printf(TEXT("%d hitches over 50 ms"), Hitches));
	if (Why.IsEmpty()) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS load")); }
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED load: %s"), *FString::Join(Why, TEXT(", "))); }
	UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
}
