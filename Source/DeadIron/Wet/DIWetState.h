// What the host sends of water's marks and the floods (Docs/Wet.md): the two classes of watercourse's
// flood (Sim/Wet/Spate.h, 0..1 as the water query takes it) and each truck's marks (Sim/Wet/BodyWet.h,
// a dozen bytes). One per game, spawned by UDIWetSubsystem on the host, always relevant. Everything
// drawn from it (the marks on the paint, the floods in the water query, the fords' danger) is worked
// out on each machine from these few numbers.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Wet/BodyWet.h"
#include "DIWetState.generated.h"

class ADITruck;

static_assert(DeadIronSim::WetBands == 8, "FDIWetBodyNet::Dirt holds eight bands");

USTRUCT()
struct FDIWetBodyNet
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ADITruck> Truck = nullptr;
	UPROPERTY() uint16 LineCm = 0;
	UPROPERTY() uint8 Wet = 0;
	UPROPERTY() uint8 Rain = 0;
	// Each band's dirt, -127..127 sent as 1..255 (128 none).
	UPROPERTY() uint8 Dirt[8] = {128, 128, 128, 128, 128, 128, 128, 128};

	DeadIronSim::FBodyWetWire Wire() const
	{
		DeadIronSim::FBodyWetWire W;
		W.LineCm = LineCm;
		W.Wet = Wet;
		W.RainWet = Rain;
		for (int32 B = 0; B < DeadIronSim::WetBands; ++B) W.Dirt[B] = int8(int32(Dirt[B]) - 128);
		return W;
	}
	void SetWire(const DeadIronSim::FBodyWetWire& W)
	{
		LineCm = W.LineCm;
		Wet = W.Wet;
		Rain = W.RainWet;
		for (int32 B = 0; B < DeadIronSim::WetBands; ++B) Dirt[B] = uint8(int32(W.Dirt[B]) + 128);
	}
};

UCLASS(NotPlaceable)
class ADIWetState : public AActor
{
	GENERATED_BODY()

public:
	ADIWetState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// The flood of each class (EWaterClass), 0..65535 for 0..1.
	UPROPERTY(Replicated) uint16 FloodBurn = 0;
	UPROPERTY(Replicated) uint16 FloodRiver = 0;
	UPROPERTY(Replicated) TArray<FDIWetBodyNet> Bodies;
};
