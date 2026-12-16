// The loading screen (Docs/Loading.md): a splash that covers the game while a map loads and while it warms
// up, so the first minute of play isn't spent compiling shaders and streaming the estate in.
//
// Why the start was slow (person, 2026-11-30: "why is the game so low fps at the start?"): the game opened
// straight onto the estate with nothing in front of it, and Start Solo handed the player a character the
// moment the title shut. Behind that, all at once and in play:
//  - every material's pipeline states (PSOs) compiled on first sight (r.PSOPrecaching only starts them
//    when a thing loads; r.PSOPrecache.ProxyCreationWhenPSOReady hides it until they are done, so the
//    world filled in piece by piece while the CPU compiled), and no bundled PSO cache was shipped;
//  - World Partition streamed the cells around the player in (the title's camera is high over the yard,
//    so the yard itself, the shed and the trucks only came in when the player stood there);
//  - textures and Nanite pages streamed up from their low mips;
//  - Lumen's surface cache, the distance fields and the virtual shadow maps built themselves from nothing,
//    which costs several heavy frames on any card.
//
// Now: while a map loads (blocking) Unreal's movie player shows this splash; once it is in, the same splash
// stays over the running game (which goes on drawing underneath, so it warms exactly what the player will
// see) until the world around the player has streamed, the PSOs are compiled, the textures are in and the
// frame rate has settled. Then it fades and hands over the controls. Start Solo does the same for the
// player's first look at the yard. Each wait has a time limit, so a slow PC is never stuck behind it.
//
// Test runs (-DI switches) skip it, so the other checks run as before, except -DILoadTest, which plays as a
// player does and measures the first minute (Tools/load_test.ps1).
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DILoadingScreen.generated.h"

class SWidget;
class UWorld;

UCLASS()
class UDILoadingScreen : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UDILoadingScreen* Get(const UObject* WorldContext);
	// Whether the splash is over the game (the controls are held while it is).
	static bool IsUp(const UObject* WorldContext);

	// Cover the game until the world around the player is ready (Start Solo, after a map loads).
	void Begin(const FText& What);
	// Ready the movie player's splash for the next blocking map load (a travel is coming).
	void PrepareForLoad();

	// For the widget: what it is waiting for, how far along (0..1), and its fade (1 = solid).
	FText Status() const { return StatusText; }
	FText Detail() const { return DetailText; }
	float Progress() const { return Shown; }
	float Opacity() const;

private:
	enum class EStage : uint8 { Player, World, Shaders, Textures, Settle, Done };

	bool Tick(float DeltaTime);
	void OnPreLoadMap(const FString& Map);
	void OnPostLoadMap(UWorld* World);
	void Show();
	void Hide();
	void Finish();
	bool Wanted() const;
	UWorld* GameWorld() const;

	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle PreLoadHandle, PostLoadHandle;

	TSharedPtr<SWidget> Widget;        // the SWeakWidget on the viewport
	TSharedPtr<SWidget> SplashWidget;  // the splash itself (the SWeakWidget doesn't keep it alive)
	FText Title, StatusText, DetailText;
	bool bUp = false;
	double Began = 0.0;         // this wait's start (FPlatformTime::Seconds)
	double StageSince = 0.0;    // when the current stage became the one waited on
	EStage Stage = EStage::Player;
	double FadeFrom = -1.0;     // fading out since, or < 0
	int32 GoodFrames = 0;       // frames in a row under the settle limit
	double AllReadySince = -1.0;
	uint32 MostPsos = 0;        // the most PSOs seen waiting this time (for the bar)
	uint32 LastPsos = MAX_uint32; // last tick's count, and when it last came down (a stuck count is let go)
	double PsosFellAt = 0.0;
	int32 FramesSeen = 0;       // frames drawn under the splash this time
	double PsosSeenAt = 0.0;    // when a PSO was last seen waiting
	int32 MostTextures = 0;
	float Shown = 0.f;          // the bar never goes backwards

	// -DILoadTest: the first minute measured as a player sees it (Tools/load_test.ps1).
	void TickLoadTest(float DeltaTime);
	bool bLoadTest = false;
	int32 LoadTestStep = 0;     // 0 title warming, 1 title up, 2 play warming, 3 measuring, 4 done
	double LoadTestAt = 0.0;
	double TitleReadyAfter = 0.0, PlayReadyAfter = 0.0;
	TArray<float> FrameMs;
	// Every 10 s of the minute: where the time goes (frame, game thread, render thread, GPU) and which way the
	// player faced, so a slow first minute says what it is bound by and where it looks.
	double WindowAt = 0.0, WindowFrame = 0.0, WindowGame = 0.0, WindowRender = 0.0, WindowGpu = 0.0;
	int32 WindowFrames = 0;
};
