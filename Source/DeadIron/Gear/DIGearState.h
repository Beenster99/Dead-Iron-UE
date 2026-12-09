// The shed equipment that has been moved (Docs/Gear.md): one per level, spawned by the host's
// UDIGearSubsystem and replicated to everyone. Each entry is a piece of equipment (a level prop, by its
// actor's name, the same on every machine) that is carried, pushed, or lies somewhere other than where the
// level put it, or rides on a truck. Every machine's subsystem puts the props where these say.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIGearState.generated.h"

class APawn;

USTRUCT()
struct FDIGearSpot
{
	GENERATED_BODY()

	// The prop's actor name.
	UPROPERTY()
	FName Id;
	// Where it lies (its actor's location and yaw); pushed, where the host has it now.
	UPROPERTY()
	FVector_NetQuantize10 Loc;
	UPROPERTY()
	float Yaw = 0.f;
	// Lying as Chaos left it (Docs/Physics.md): tipped over, a drum on its side. 0 0 when put down by hand.
	UPROPERTY()
	float Pitch = 0.f;
	UPROPERTY()
	float Roll = 0.f;
	// Who carries or pushes it (null: it lies where Loc says).
	UPROPERTY()
	TObjectPtr<APawn> By;
	UPROPERTY()
	bool bPush = false;
	// Pushed: how much further than arm's length (the wheel). Both: how it's turned from its holder's yaw.
	UPROPERTY()
	float Reach = 0.f;
	UPROPERTY()
	float KeepYaw = 0.f;
	// Lying on a truck's load floor (put down on her bed or deck): it rides with her, at OnLoc / OnRot in
	// her own frame (Docs/Gear.md "Riding on a truck"). Null: it lies where Loc says.
	UPROPERTY()
	TObjectPtr<AActor> On;
	UPROPERTY()
	FVector_NetQuantize10 OnLoc;
	UPROPERTY()
	FRotator OnRot = FRotator::ZeroRotator;
	// An axle stand: how far its pin is wound up from its lowest (cm, Sim/Gear StandRaiseStep notches).
	UPROPERTY()
	float Raise = 0.f;
};

UCLASS(NotPlaceable)
class ADIGearState : public AActor
{
	GENERATED_BODY()

public:
	ADIGearState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	const TArray<FDIGearSpot>& Spots() const { return List; }
	const FDIGearSpot* Find(FName Id) const { return List.FindByPredicate([Id](const FDIGearSpot& S) { return S.Id == Id; }); }
	// Host.
	FDIGearSpot& HostSpot(FName Id);
	void HostChanged() { ForceNetUpdate(); }

private:
	UPROPERTY(Replicated)
	TArray<FDIGearSpot> List;
};
