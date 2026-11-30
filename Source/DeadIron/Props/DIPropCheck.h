// The packaged game's check that nothing ships as a placeholder (Docs/Shed.md "The placeholder check"):
//
//   DeadIron.exe /Game/Maps/Yard -DIPropCheck[=<seconds>]
//
// After the level has settled (default 15 s: the trucks, the bench's things and the jobs are out), it
// looks at every visible static mesh in the world and logs one line:
//   DI TEST PASS props:<map>: <n> meshes, no placeholders (<k> known: ...)
//   DI TEST FAILED props:<map>: <what>, ...
// then quits. A mesh fails when it has no mesh, when a slot draws the engine's checker (no material, or
// the engine's default), or when it is an engine basic shape (/Engine/BasicShapes) still in grey-box
// clothes (the basic shape material, an engine material, or the Stage 0 M_GreyBox). Basic shapes with a
// real material (rain shafts, spray, the star dome) are fine. Things only others see (your own body,
// owner-no-see) and hidden things are skipped, but for what is hidden only until it is bought or stocked
// (a shed upgrade's props, DIUpgrade_<id>; the supplies shelves' stock, DIShopStock_<class>), judged as if
// shown. Before the sweep it makes one of everything the shop sells (parts, upgrades, kit and consumables,
// UDIShopSubsystem::HostMakeSample), as the van would bring it, and judges each with no allow-list: a
// delivery that is an engine box, invisible, or can't be made fails the release. Every shed prop tagged DIStands (stood on the floor or on a
// top, by Tools/shed/ue_shed.py) must have something within 3 cm under the middle of its bottom, or it
// fails as floating. Data/Shed/placeholder_allow.json lists the actor classes
// whose placeholders are known and being replaced, with the thread that owns each: those are counted
// and named, not failed. Tools/shed/props_test.ps1 runs it on every cooked map after packaging.
//
// UDIPropCheckSubsystem starts it when the command line asks (in a game, not the editor), so no other
// area's code calls it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIPropCheck.generated.h"

class UStaticMeshComponent;

UCLASS(NotPlaceable, Transient)
class ADIPropCheck : public AActor
{
	GENERATED_BODY()

public:
	ADIPropCheck();
	virtual void Tick(float DeltaSeconds) override;

	float WaitSeconds = 15.f;

	// Why this component is a placeholder, or empty when it's fine. Public for the editor check.
	static FString Verdict(const UStaticMeshComponent* C);

private:
	double Age = 0.0;
	bool bDone = false;
	void Run();
	// Makes one of everything the shop sells, as the van brings it, and adds any that isn't its real model
	// to Bad. How many were made.
	int32 CheckShop(TArray<FString>& Bad);
};

UCLASS()
class UDIPropCheckSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
