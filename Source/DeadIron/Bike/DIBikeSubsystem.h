// Every bike in the world (Docs/Bikes.md): their Chaos hook (each substep, the host's sims on their bodies:
// Bike/DIBikePhysics), the lean-to's bikes (Data/Bikes/places.json: one of each bike kind, free, standing
// in the lean-to at the back of the shed), and sending a lost bike back to it (clicking in the lean-to).
#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIBikeSubsystem.generated.h"

class ADIBike;
class FDIBikeSimCallback;

UCLASS()
class UDIBikeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIBikeSubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	void Register(ADIBike* Bike);
	void Unregister(ADIBike* Bike);
	const TArray<TObjectPtr<ADIBike>>& All() const { return Bikes; }

	// Host: a bike of this kind stood at At facing Yaw (degrees, its nose's heading as an actor's +X would have).
	ADIBike* HostSpawn(FName Id, const FVector& At, float YawDeg);
	// Host: the bikes stood in the lean-to (one of each kind in places.json), once a level has a shed.
	void HostStandLeanTo();
	// Host: the lean-to's place for this bike kind (world), if the level has the lean-to.
	bool LeanToPlace(FName Id, FVector& At, float& YawDeg) const;
	// Host: a bike sent back to the lean-to (lost in the field: the person, 18 Dec 2026, "click somewhere in the
	// lean-to to have it respawned there"). Nobody on it. Whether it went.
	bool HostSendHome(ADIBike* Bike);
	// Every machine: the lean-to's box (world), for the click that sends a lost bike home.
	bool LeanToBox(FBox& Out) const;
	// Host: the bike nearest Where that the Board key reaches (to get on, or to stand up a fallen one).
	ADIBike* InReach(const FVector& Where) const;

	// (Physics thread) Each Chaos substep: the host's bikes stepped, a guest's held by the host's last push.
	void PhysicsSubstep(double Dt);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<ADIBike>> Bikes;
	FCriticalSection StepLock;
	TArray<TWeakObjectPtr<ADIBike>> Stepping;   // (under StepLock) the physics thread's list, made on the game thread
	FDIBikeSimCallback* Callback = nullptr;
	FDelegateHandle SpawnedHandle;
	TArray<TWeakObjectPtr<AActor>> Arrived;   // characters still to be given their bike hands
	bool bStood = false;
	float StandAt = -1.f;
	// The lean-to (shed-local cm, from places.json, put in the world by the shed's own place: UDIShedSubsystem).
	struct FPlace
	{
		FName Id;
		FVector Local = FVector::ZeroVector;
		float Yaw = 0.f;
	};
	TArray<FPlace> Places;
	FVector LeanToMin = FVector::ZeroVector, LeanToMax = FVector::ZeroVector;
	bool bPlaces = false;
	bool LoadPlaces();
	bool ShedFrame(FTransform& Out) const;
};
