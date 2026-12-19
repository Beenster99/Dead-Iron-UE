// THE GROUND LOOK CHECK, hands off (-DIGroundTest; Tools/ground_test.ps1): does the rut patch sit in the
// ground as it should? Played straight into a map ("<map>?play"), it looks down at open terrain
// (25 to 70 m from the player, clear of buildings, trees and water) from a fixed camera, with the world paused (wind and clouds held still),
// and compares pictures of the same view:
//
//   ground:still    two frames of the same view, nothing changed: they match (no flicker, no z-fighting)
//   ground:patch    with ruts pressed into the dig map in view, the patch drawn and then hidden: away from
//                   the ruts the two pictures match (the patch is the base ground there, not blotches or
//                   a second surface showing through)
//   ground:ruts     and at the ruts they differ (the patch draws them at all)
//   ground:hole     (logged) with the patch hidden, opening the base ground's hole changes the picture
//                   inside the patch's square: whether MF_GroundPatchHole drops the terrain at all
//
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", with numbers; "DI TEST PASS ground"
// at the end, then it quits. On a map with no terrain of its own (the yard) it passes as skipped. The
// pictures (a scene capture's, 1280 x 720) are saved to Saved/GroundTest/*.png for a look by eye. Host or solo only (it presses the map).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIGroundLookTest.generated.h"

class ACameraActor;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

UCLASS(NotPlaceable, Transient)
class ADIGroundLookTest : public AActor
{
	GENERATED_BODY()

public:
	ADIGroundLookTest();
	virtual void Tick(float DeltaSeconds) override;

	/** Spawns one if -DIGroundTest is on the command line and this machine holds the map. */
	static void StartIfAsked(UWorld* World);

private:
	struct FShot
	{
		TArray<FColor> Px;
		int32 W = 0, H = 0;
	};
	struct FStep
	{
		FString Name;
		TFunction<bool(float)> Do;
	};
	TArray<FStep> Steps;
	double Age = 0.0, StepAge = 0.0;
	bool bDone = false, bFailed = false;
	double FrameSum = 0.0; // (deep mud views: the frame time while the truck settles in the ruts)
	int32 FrameN = 0;
	float OldTimeScale = 1.f; // (the puddles' rain: the weather's clock run fast, then put back)
	double BaseMs = 0.0; // (the same with the truck in view before the ruts are ploughed)

	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;
	// The pictures are drawn by a scene capture into a render target of our own, not read off the window:
	// a borderless packaged game's window read back plain black on Si-Beast (0.4.0). Captured every frame
	// while the test runs, so temporal upscaling has its history; the window shows the same camera.
	UPROPERTY()
	TObjectPtr<USceneCaptureComponent2D> Lens;
	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> Target;
	FVector Eye = FVector::ZeroVector;
	FRotator Look = FRotator::ZeroRotator;
	FVector Spot = FVector::ZeroVector;      // the middle of the view on the ground (cm)
	FVector Along = FVector::ForwardVector;  // the ruts' way (unit, level)
	TMap<FString, FShot> Shots;

	void Plan();
	/** Open terrain for the ruts (25 to 70 m from `From`): sets Spot and Along. */
	bool FindSpot(const FVector& From, const FVector& Ahead);
	void Add(const FString& Name, TFunction<bool(float)> Do) { Steps.Add({Name, MoveTemp(Do)}); }
	void Wait(float Seconds);
	void Capture(const FString& Name);
	bool Take(const FString& Name);
	/** Where a world point falls in the captured picture (false behind the lens). */
	bool ToPicture(const FVector& P, int32 W, int32 H, FVector2D& Px) const;
	/** Ruts' picture mask: true where a pixel is within `Margin` cm of a pressed rut (ground plane at the spot). */
	TArray<bool> RutMask(int32 W, int32 H, float Margin) const;
	void Compare();
	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Finish();
};
