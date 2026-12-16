// The cab's engine balance check (-DICabPanTest=<kind>), in the packaged game or the editor as a game, on the estate.
// 16 Dec 2026, the 0.18.0 playtest: in the Ranger's cab her engine came only from the right speaker (her mono voice
// hangs on her root, beside the seat; DISoundReach::SetInCab now plays every voice of hers unpanned in the cab).
// The player sits in a healthy truck of that kind, in the cab view, and the main submix's left and right are
// measured three ways:
//   quiet    her engine off (the world's own sound, taken off the others)
//   in cab   running, her voices as the cab plays them
//   placed   running, her engine's voices put back to placed (as before the fix): for comparing
// Logs "DI TEST PASS cabpan:<kind>" when in cab her engine's left and right are within 3 dB, else "DI TEST FAILED".
// Started by UDIDashSubsystem.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DICabPanTest.generated.h"

class ADICharacter;
class ADITruck;
class FDICabPanMeter;

UCLASS(NotPlaceable, Transient)
class ADICabPanTest : public AActor
{
	GENERATED_BODY()

public:
	ADICabPanTest();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	static void StartIfAsked(UWorld* World);
	static constexpr double Timeout = 90.0;

private:
	enum class EStep : uint8 { Settle, Truck, Seat, Quiet, Start, InCab, Placed, Done };
	EStep Step = EStep::Settle;
	double Age = 0.0, StepAge = 0.0;
	bool bDone = false, bBoarded = false, bMeasuring = false;
	FName Kind;
	TWeakObjectPtr<ADICharacter> Me;
	TWeakObjectPtr<ADITruck> Truck;
	TSharedPtr<FDICabPanMeter, ESPMode::ThreadSafe> Meter;
	// Mean power of left and right over each measure.
	double QuietL = 0, QuietR = 0, CabL = 0, CabR = 0, PlacedL = 0, PlacedR = 0;
	int32 Channels = 0;

	void Next(EStep S);
	void Fail(const FString& Why);
	void Quit();
	// Measures for Hold seconds after Wait seconds in the step; true once done, with its left and right.
	bool Measure(double Wait, double Hold, double& L, double& R);
};
