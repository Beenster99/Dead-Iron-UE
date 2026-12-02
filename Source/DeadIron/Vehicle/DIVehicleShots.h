// The vehicle rebuild's pictures and its side-by-side game (Docs/VehicleRebuild.md, stage B0c). The person
// judges each rebuilt truck by how it looks in the game's own light and close up, not by checks, so this
// takes the same pictures of a kind every time, before (today's model) and after (the rebuild):
//
//   -DIVehicleShots=scout[,ranger]   the kinds to take (Tools/capture/vehicle_shots.ps1 runs it)
//   -DIShotLooks=old,rebuild         which models (default: today's, and the rebuild if any of it is imported)
//   -DIShotConditions=new,rough,dead,wreck   as ordered at the board (default all four); also blasted,
//                                    primed, painted: a wreck with every part blasted, then primed, then
//                                    painted (green, gloss) as the workshop does it, for the surfaces

//   -DIShotPlaces=shed,outdoors      the truck bay, and a clear open place near the shed (default both)
//   -DIShotWait=2.5                  seconds the view settles before each picture
//
// For each kind, look, place and condition it stands the truck there as the board would (her body at the
// condition's age: rust, wear, a wreck's dents), lets her settle, and stands a camera round her: both
// sides, front, back, top, four three-quarter views, arm's-length close-ups of her panels, two under her,
// and four from her seats. Each is written to Saved/VehicleShots/<kind>/<look>/<place>-<condition>-<view>.png
// and logs "DI TEST PASS vehicleshot:..." or "DI TEST FAILED vehicleshot:...: why". Then it quits.
//
//   -DISideBySide=scout[,ranger]     a playable game (not a test run): soon after the level opens, the host
//                                    stands each kind in every condition, today's model on the left of each
//                                    pair and the rebuild on its right, in a row on open ground near the shed.
//
// UDIVehicleShotsSubsystem starts either when the command line asks (in a game, not the editor).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIVehicleShots.generated.h"

class ACameraActor;
class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADIVehicleShots : public AActor
{
	GENERATED_BODY()

public:
	ADIVehicleShots();
	virtual void Tick(float DeltaSeconds) override;

	struct FSetup
	{
		FName Kind, Look, Condition;
		FString Place;
		float Age = 0.f;
		int32 Work = 0;   // 0 as she came; 1 blasted, 2 then primed, 3 then painted (all her parts)
	};
	TArray<FSetup> Setups;
	float ShotWait = 2.5f;

	// Where a kind stands in the open near the shed (host): on ground about the bay's height, clear of
	// everything for a truck's length and width round her and open to the sky; Count of them in a row
	// Step cm apart along her right. False if there's no such place within 80 m.
	static bool FindOpenRow(UWorld* World, FName Kind, int32 Count, float Step, FVector& OutAt, float& OutYaw);
	// The truck bay (the actor tagged DITruckBay): false if the level has none.
	static bool FindBay(UWorld* World, FVector& OutAt, float& OutYaw);
	// Stands a kind there in a condition of the board's, wearing a look (host). Null if it couldn't.
	static ADITruck* Stand(UWorld* World, FName Kind, FName Look, FName Condition, const FVector& At, float Yaw);
	// Whether any of a kind's rebuilt meshes are in the game (/Game/VehiclesRebuild/<Title>/).
	static bool HasRebuild(FName Kind);

private:
	struct FView
	{
		FString Id;
		FVector From, To;   // her design frame (cm: x right, y back, z up)
		float Fov = 50.f;
	};

	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;
	UPROPERTY()
	TObjectPtr<ADITruck> Truck;

	enum class EPhase : uint8 { Settle, Stand, Standing, Shoot, Waiting, Done } Phase = EPhase::Settle;
	double Age = 0.0, PhaseAt = 0.0;
	int32 NextSetup = 0, NextView = 0, Passed = 0, Failed = 0;
	bool bWorked = false;   // this setup's workshop work done (Work)
	TArray<FView> Views;
	FString Pending, Dir, LastPlace;

	void ClearTrucks();
	void Light(const FString& Place);
	bool MakeViews(ADITruck* T, const FString& Place);
	// Blasts, primes and paints every part of hers as far as Work says (host). How many parts took it.
	static int32 DoWork(ADITruck* T, int32 Work);
	void Quit();
};

UCLASS()
class UDIVehicleShotsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	// -DISideBySide: the kinds still to stand, and when (the level's own trucks and shed settle first).
	TArray<FName> SideBySide;
	double SideBySideAt = -1.0;
	void StandSideBySide();
};
