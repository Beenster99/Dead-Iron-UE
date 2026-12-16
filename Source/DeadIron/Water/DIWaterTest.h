// The water's hands-off check (Docs/Water.md "Tests"), on the estate, alone:
//   -DIWaterTest      a Ranger is stood 18 m short of the yard's ford on the ford track, started and
//                     driven through it in first gear, the player standing on the bank watching. Passes
//                     "water:ripples" when the ripples are on at the ford and a bow wave stands at her
//                     front wheels; takes Saved/Screenshots/water_ford_mid.png as she is mid-ford (and
//                     water_ford_wake.png after); then "water:perf <fps>" when 20 s watching the ford with
//                     the ripples running average 60 fps or better (worst frame logged). Then quits.
//   First, "water:clear": a plain burn near the yard seen from 2.5 m above at midday, its water hidden
//   and then shown (screenshots water_burn_bed.png, water_burn_clear.png): passes when the bed's pattern
//   shows through the water (their brightness correlates 0.45 or more) and the water tints it.
// Spawned by UDIWaterSubsystem when the command line asks. Tools/water_test.ps1 runs it and prints the lines.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWaterTest.generated.h"

class ADITruck;
class ADIWaterRipples;

UCLASS(NotPlaceable, Transient)
class ADIWaterTest : public AActor
{
	GENERATED_BODY()

public:
	ADIWaterTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

private:
	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
	bool FindWay();
	// water:match: the Water plugin's drawn surface over the yard's ford is the one the trucks wade in.
	void CheckMatch();
	double PastFord(const FVector& At) const;
	// The clear water check ("water:clear"): a plain burn seen from above, bare and then with its water.
	bool PickBurn(FVector& OutAt, FVector& OutAlong) const;
	void Capture();
	void Captured(int32 Width, int32 Height, const TArray<FColor>& Colors);
	FDelegateHandle CaptureHook;
	bool bAsked = false, bGot = false;
	TArray<FColor> Got;
	FIntPoint GotSize = FIntPoint::ZeroValue, ShotSize = FIntPoint::ZeroValue;
	bool Compare(const TArray<FColor>& A, const TArray<FColor>& B, double& OutR, double& OutChange, double& OutA, double& OutB, double& OutPixelR) const;
	// The water's own surface ("water:surface"): what the water adds over the bed has small waves in it
	// (not a flat sheet), and no pattern repeating across the view.
	bool Surface(const TArray<FColor>& Bed, const TArray<FColor>& Wet, double& OutDetail, double& OutRepeat) const;
	bool bClearDone = false;
	bool bMatchDone = false;
	TArray<FColor> BedShot;
	FVector ClearAt = FVector::ZeroVector, ClearAlong = FVector::XAxisVector;
	TWeakObjectPtr<AActor> ClearCam;
	TWeakObjectPtr<AActor> BeamCam;   // (-DIWaterTestBeamView) over and behind her, down the track
	void Watch();
	int32 Stage = 0;
	double Age = 0, StageAt = 0;
	FVector FordAt = FVector::ZeroVector, From = FVector::ZeroVector, To = FVector::ZeroVector;
	TWeakObjectPtr<ADITruck> Truck;
	bool bFlipped = false, bHealed = false, bShotMid = false, bShotWake = false, bPassedRipples = false;
	bool bLampsOn = false;   // (-DIWaterTestClock) her headlamps on through the run
	float BestBow = 0.f, MostBurn = 0.f;
	bool bRiverShows = false;   // the drawn river had the ripples on, over her, while she was in the ford
	FString RiverWhy = TEXT("she was never in the ford with the ripples on");
	// (16 Dec) The picture check: the view mid-ford with the ripples drawn, without them, and with them again
	// (Saved/Screenshots/water_ford_ripples_on.png, _off.png). The ripples must change the picture well past what
	// two frames apart change by themselves (the rain, her moving): a parameter set on a material that never
	// reaches the screen changes nothing.
	void RipplePictures(ADIWaterRipples* Ripples);
	bool RipplesSeen(FString& OutWhy) const;
	int32 PicStep = 0, PicWait = 0;
	double PicStartAt = 0;   // FPlatformTime::Seconds: the world is held still meanwhile (PicDilation was its own)
	float PicDilation = 1.0f;
	bool bHeld = false;
	static constexpr int32 PicDone = 20;   // the pictures' last step (taken, or given up)
	int32 PicSaid = -1;
	static constexpr int32 PicSettle = 12;   // frames between a change and its capture (the anti-aliasing settles)
	TArray<FColor> PicOn, PicOff, PicOn2;
	FIntPoint PicSize = FIntPoint::ZeroValue;
	FString PicWhy = TEXT("no pictures taken mid-ford");
	bool bPicSeen = false;
	double FordSpeed = 0.0, FordSlip = 0.0;   // her best speed (m/s) and wheel slip within 10 m of the ford's middle
	double MaxEnergy = 0.0, NextSay = 0.0;
	TArray<float> FrameTimes;   // s, mid-ford and watching it, in heavy rain
	void Frame(float Dt) { FrameTimes.Add(Dt); }
};
