// The Carrier's deck's hands-off check (Docs/Haul.md, Docs/VehicleUpgrades.md "Hauling and towing"),
// alone on the estate (Tools/haul_test.ps1):
//
//   -DIHaulTest
//
// A Carrier is stood on clear ground with a dead Ranger behind her, nose to her tail. Her hydraulic ramps
// are bolted on (her own deck: powered, longer ramps). Her engine is started; her ramps go down at a
// touch (well under the crank's 12 s); her winch hook is taken to the Ranger's front tow point and wound
// in: the rails take the Ranger at the ramps' foot and she goes up to the headboard and stands on the
// deck, above the ground. The ramps fold up with her home, and a picture is saved
// (Saved/Screenshots/.../haul_home.png). Then (V5 PR 3) a Cromarty Sixty is stood near by: a drawbar
// trailer with a deck and ramps, her winch still (no tug to wind it); her ramps are let down by hand and
// a picture is saved (haul_sixty.png). Then (V5 PR 4) the rear winch is bolted on the Carrier: a second
// hook at her tail is taken from its own rest by hand, as her front one, and put back on it. Then (0.13.0,
// the person: "I tried to drive the scout up the ramps of the carrier and it drove through them") a second
// Carrier is stood with her ramps down and a Scout driven at them in first: haul:drive-up passes when she
// is 2 m past their foot and 25 cm up, fails if she goes past their foot at ground height (through them). Then (9 Dec,
// the car transporter) a Scout is stood with a Carradale car transporter coupled to its towbar (haul:car-hitched);
// its bed is pumped down (car-tilt: its bed parts turned to the deck's tilt); a second Scout is driven up the skids
// and stopped on the bed with its handbrake on (car-drive-on: the deck has it); its four wheels strapped to the rings
// (car-straps: lashed); the bed pumped level with it on (car-level, a picture haul_car.png); and the first Scout
// tows the lot 8 m (car-tow). Each step logs "DI TEST PASS haul:<step>" or
// "DI TEST FAILED haul:<step>: why"; the run quits when done.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckPhysics.h"
#include "DIHaulTest.generated.h"

class ACameraActor;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIHaulTest : public AActor
{
	GENERATED_BODY()

public:
	ADIHaulTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	double Age = 0.0, StepAt = 0.0;
	int32 Step = 0;
	TWeakObjectPtr<ADITruck> Lorry, Dead, Sixty, Lorry2, Climber;
	// The car transporter (steps 60-69): a Scout towing it, the trailer, the Scout driven up its bed.
	TWeakObjectPtr<ADITruck> CarTug, CarTrailer, CarLoad;
	int32 CarSpots = 0;   // (spots tried for the car transporter's Scout)
	FVector CarFoot = FVector::ZeroVector, CarDir = FVector::ForwardVector, CarFrom = FVector::ZeroVector;
	double CarZ0 = 0, CarBestRise = 0;
	bool bCarStopping = false;
	int32 CarLogged = -1;
	FQuat CarBedLevel = FQuat::Identity;   // (its bed part's rotation in the trailer, level)
	// A truck made healthy (its condition as found may not start); false until its fix component is there.
	bool Heal(ADITruck* T);
	// Cranked in bursts until it runs, then driven at Throttle (low range, 4WD and diff locks if Climb).
	bool RunUp(ADITruck* T, double In, float Throttle, bool bClimb);
	// The drive-up: the second Carrier's ramps' foot, the way up them, the Scout's height before, best so far.
	FVector UpFoot = FVector::ZeroVector, UpDir = FVector::ForwardVector;
	double UpZ0 = 0, UpBestAlong = -1e9, UpBestRise = 0;
	bool bClimberHealed = false;
	double NextLean = 0;
	double NextWind = 0;
	bool bUpWatched = false;   // (drive-up: her Chaos contacts watched for the last 10 s)
	TMap<FString, DITruckPhysics::FContactSeen> UpSeenDiscard;   // (winding: when next to log where she is drawn and where her sim has her)
	void Drive(ADITruck* T, float Throttle, float Brake, bool bHandbrake, bool bStarter, bool bClimb = false);
	FDITruckControls LorryControls;
	// Where the Ranger was stood, and whether her handbrake has been let off for the winding.
	FVector DeadAt = FVector::ZeroVector;
	bool bDeadLetOff = false;
	bool bHookHeld = false;          // (step 5: her winch hook taken, held in hand a while before it goes on)
	FVector HeldFrom = FVector::ZeroVector; // (the Carrier where it stood as its hook was taken)
	bool bPreWatched = false;        // (step 5: a second watched before the take)
	bool bNoTake = false;            // (-DIHaulNoTake: the hook left on its rest, to see whether the rope matters)
	FVector PreFrom = FVector::ZeroVector;
	double HeldAt = 0.0, SaidAt = 0.0;
	// Why the rails hadn't taken her as the winding started, and the deck's last refusal (haul:taken's line).
	FString StartWhy, Refused;
	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Cam;
	void Pass(const FString& What);
	void Fail(const FString& What, const FString& Why);
	void Next() { ++Step; StepAt = Age; }
	void Quit();
	// The places tried for her (round the player), and the next one to try.
	int32 Tried = 0;
	bool StandLorry(const FVector& Around);
	bool StandKind(FName Kind, const FVector& Around, TWeakObjectPtr<ADITruck>& Out);
	bool StandDead();
};
