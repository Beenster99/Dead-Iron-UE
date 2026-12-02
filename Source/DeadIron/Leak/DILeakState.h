// What the host sends of leaks (Docs/Leaks.md): every puddle on the ground (a few bytes each) and how
// fast each truck is leaking each fluid. One per game, spawned by UDILeakSubsystem on the host, always
// relevant. Every machine draws the puddles and the drops from these (UDILeakSubsystem::Draw), so a
// guest sees the same puddles in the same places as the host.
#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "DILeakState.generated.h"

class ADITruck;

USTRUCT()
struct FDILeakPuddleNet
{
	GENERATED_BODY()

	// Where it lies (world, cm, to a tenth).
	UPROPERTY() FVector_NetQuantize10 At = FVector::ZeroVector;
	// The ground's normal there, X and Y times 127 (Z is the rest, always up).
	UPROPERTY() int8 Nx = 0;
	UPROPERTY() int8 Ny = 0;
	// DeadIronLeak::EFluid; 1 when it lies on earth (it soaks in faster).
	UPROPERTY() uint8 Fluid = 0;
	UPROPERTY() uint8 Soft = 0;
	// How much (ml).
	UPROPERTY() uint32 Ml = 0;
	// Its shape's seed (how out of round, which way).
	UPROPERTY() uint16 Seed = 1;

	bool operator==(const FDILeakPuddleNet& O) const
	{
		return At == O.At && Nx == O.Nx && Ny == O.Ny && Fluid == O.Fluid && Soft == O.Soft && Ml == O.Ml && Seed == O.Seed;
	}
};

USTRUCT()
struct FDILeakTruckNet
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ADITruck> Truck = nullptr;
	// Each fluid's leak (DeadIronLeak::EFluid order), tenths of a millilitre a second.
	UPROPERTY() uint16 Rate[4] = {0, 0, 0, 0};
	// The oil on her engine (Docs/OilLeaks.md): each of her six oil leaks' fresh and grime, 0..255 of its
	// run (Sim/Leak/OilRuns.h Pack), and the leak dripping hardest + 1 (0: none), where her oil drops fall from.
	UPROPERTY() uint8 Oil[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
	UPROPERTY() uint8 OilFrom = 0;

	bool operator==(const FDILeakTruckNet& O) const
	{
		if (Truck != O.Truck || OilFrom != O.OilFrom) return false;
		for (int32 i = 0; i < 4; ++i)
			if (Rate[i] != O.Rate[i]) return false;
		for (int32 i = 0; i < 12; ++i)
			if (Oil[i] != O.Oil[i]) return false;
		return true;
	}
};

UCLASS(NotPlaceable)
class ADILeakState : public AActor
{
	GENERATED_BODY()

public:
	ADILeakState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_Puddles) TArray<FDILeakPuddleNet> Puddles;
	UPROPERTY(Replicated) TArray<FDILeakTruckNet> Trucks;

	// Counts each new set of puddles (on the host as it writes them, on a guest as they arrive): the
	// drawing redraws when it moves.
	uint32 Revision = 0;

	UFUNCTION()
	void OnRep_Puddles() { ++Revision; }
};
