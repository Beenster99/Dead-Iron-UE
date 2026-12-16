// OIL YOU SPRAY (Docs/OilLeaks.md "Oil you spray"). One per game world, on every machine that draws (not a
// dedicated server): where the penetrating oil can's jet meets a part (Kit/DIOilSquirt, for every player's
// can as this machine sees it), the part is wetted there: a spot that grows with the oil, runs down a steep
// face, soaks in (Sim/Leak/OilSpots.h). Drawn on the part's own surface through its materials' OilSpot
// parameters (Tools/oil/oil.hlsl: wet rust far darker and deeper in colour, mirror-glossy fresh, satin as it
// soaks in), on every truck and workshop material (Tools/oil/oil_nodes.py): nothing laid over it, so no
// z-fighting and it moves with the part. Looks only: nothing in the game's rules reads it, so it isn't sent.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Leak/OilSpots.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIOilSpots.generated.h"

class UMeshComponent;
class UPrimitiveComponent;

UCLASS()
class UDIOilSpots : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIOilSpots* Get(const UObject* WorldContext);

	// Oil landed on C at At (world, cm) on a face with the world normal Normal, Ml millilitres of it. False if
	// C's materials can't show it (no OilSpot parameters: the ground, glass).
	bool Land(UPrimitiveComponent* C, const FVector& At, const FVector& Normal, double Ml);
	// What C has on it now (the checks): the spots in its own frame.
	const DeadIronLeak::OilSpotSet* On(const UPrimitiveComponent* C) const;
	// Whether a material shows sprayed oil (has the OilSpot parameters from Tools/oil/oil_nodes.py).
	static bool Shows(const UMaterialInterface* M);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type T) const override { return T == EWorldType::Game || T == EWorldType::PIE; }

private:
	struct FWetted
	{
		DeadIronLeak::OilSpotSet Set;
		double SinceSet = 1e9;   // since its materials were last set (s)
		bool bChanged = true;
	};
	TMap<TWeakObjectPtr<UMeshComponent>, FWetted> Wetted;
	void SetOn(UMeshComponent* C, const FWetted& W, bool bClear) const;
};
