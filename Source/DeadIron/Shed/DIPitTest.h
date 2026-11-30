// The inspection pit's and painted bays' hands-off check (Docs/Shed.md "Painted bays and the pit"), for
// Tools/shed/pit_test.ps1 on the PC: the game alone on a map whose shed has a pit (the estate), -DIPitTest.
// Each step logs "DI TEST PASS pit:<step>" or "DI TEST FAILED pit:<step>: why"; it ends "DI TEST PASS pit"
// and quits.
//
//   built    the pit's walls, floor and steps stand (actors tagged DIShedPit), its two spots (DIPitSteps,
//            DIPitWork) and its two lamps are there; the bay lines and the pit's edge are painted (decals
//            tagged DIFloorPaint, each with its paint)
//   open     a trace down the middle of the pit meets its concrete floor, not the map's ground (the estate's
//            tiles, or a baked map's ground, cut away under it) or anything else; and the rut patch (drawn
//            ground round the player, no collision) has a hole there too (0.5.0's pit was full of it)
//   truck    a truck stands on the truck bay over the pit (the Ranger a test run starts with, or one ordered
//            at the board), upright and level: her wheels are on the floor either side
//   down     the player, at the top of the steps, walks forward (crouched, to duck under her axles as a
//            person would) down the steps onto the pit's floor
//   under    standing in the pit under her, a look straight up meets her underside within reach
//   out      turned round, the player walks back up the steps onto the shed's floor
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIPitTest.generated.h"

class ADICharacter;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIPitTest : public AActor
{
	GENERATED_BODY()

public:
	ADIPitTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true;
	TWeakObjectPtr<AActor> Steps, Work;
	TWeakObjectPtr<ADITruck> Truck;
	float FloorZ = 0.f, PitZ = 0.f;

	ADICharacter* Player() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	void StandPlayer(const FVector& At, float Yaw);
	float FeetZ() const;
	// The truck nearest the pit within 4 m, if any.
	ADITruck* TruckOverPit() const;
};
