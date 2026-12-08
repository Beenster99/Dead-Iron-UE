// The shed's air (Docs/Shed.md "The air"): a thin dusty haze indoors that the lamps' cones and the light through the
// open front show in, all of it Niagara's: /Game/Shed/NS_DIShedAir (Tools/shed/niagara_shed_air.hlsl), big soft
// volume-domain sprites (M_DIShedAir) the volumetric fog takes in: extinction 0.01-0.03 a metre, albedo about 0.6,
// drifting slowly, kept inside the shed's walls (Lights/ADIWorkPower::ShedSpace), so none of it shows outside.
// Cosmetic, every machine that draws its own: ADIShedLights spawns one at its BeginPlay; never replicated.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIShedAir.generated.h"

class UNiagaraComponent;

UCLASS(NotPlaceable, Transient)
class ADIShedAir : public AActor
{
	GENERATED_BODY()

public:
	ADIShedAir();
	virtual void Tick(float DeltaSeconds) override;
	// Lumps of haze it keeps in the shed (0 until it has found the shed and its system).
	int32 Lumps() const { return Target; }

	static constexpr double LifeS = 40.0;   // a lump's life (it fades in and out over it)

private:
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Fx;
	FVector Origin = FVector::ZeroVector, Across = FVector::ForwardVector;
	FVector4 Box = FVector4(0, 0, 0, 0);
	double Height = 0.0, Owed = 0.0, Looked = -100.0;
	int32 Target = 0;
	bool bStarted = false, bSaid = false;
};
