// The dark patch catcher (Docs/Lighting.md "Dark patches"). The person, 17 Dec 2026: "why do i sometimes get
// these dark patches as i drive along?" Their 4K picture had most of the near ground pure black (RGB 0, puddle
// glints still showing) under a lit far hillside, and Si-Beast couldn't make it happen in about 130 pictures.
// So the game watches for it while the person plays, and when it happens works out which system does it.
//
// Every 1.5 s (by day, out under the sky, playing, not paused) the picture about to go to the screen is copied
// back from the card (no stall: a GPU readback, looked at when it's ready) and the share of pure black pixels
// in its middle band (HUD and sky left out) is measured. When over di.DarkWatchShare (0.25) twice running,
// while the top of the picture is lit, it is caught: then, one at a time for about a second each, the suspects
// are switched off and the picture measured again:
//   water   the Water plugin's bodies and zones hidden (a sheet of water drawn too wide or too high)
//   fog     r.VolumetricFog 0, then ShowFlag.Fog 0 (all fog)
//   lumen   r.Lumen.DiffuseIndirect.Allow 0 (the bounce and sky light)
//   vsm     r.Shadow.Virtual.Enable 0 (the sun's shadows)
//   aa      r.AntiAliasingMethod 0 (the upscaler's history: NaNs spreading)
//   again   everything back on
// Each step's picture (960 x 540) goes to Saved/DarkPatches/<when>/<n>_<step>.png and a line to the log:
//   DI DARK caught ...      (where the camera is, the sky, the water under the view)
//   DI DARK <step>: black 0.62 -> 0.01   (the step that clears it is the culprit)
// At most once every 3 minutes, 4 times a game. di.DarkWatch 0 turns it off. The steps show on screen for those
// few seconds (the person chose this on 17 Dec, over typing console lines when it happens).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIDarkWatch.generated.h"

class SWindow;
struct FDIDarkShared;

UCLASS()
class UDIDarkWatch : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EPhase : uint8 { Watch, Settle, Measure };

	bool CanWatch() const;
	void AskPicture(bool bWithPicture);
	bool TakeResult(float& OutBlack, float& OutLitTop, TArray<FColor>* OutPic);
	void LogCaught();
	void ApplyStep(int32 Step, bool bOn);
	void SavePicture(int32 Step, const TArray<FColor>& Pic) const;
	void Unhook();

	TSharedPtr<FDIDarkShared, ESPMode::ThreadSafe> Shared;
	FDelegateHandle Hook;
	EPhase Phase = EPhase::Watch;
	double Clock = 0, NextLook = 0, PhaseAt = 0, LastCaught = -1e9;
	bool bAsked = false;
	int32 DarkRuns = 0;
	int32 Caught = 0;
	int32 Step = -1;        // -1: the picture as caught; 0.. the steps
	float BlackAsCaught = 0;
	FString Folder;
	TArray<FString> SavedCvars;
	TArray<TWeakObjectPtr<AActor>> HiddenWater;
};
