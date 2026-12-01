// What you see coming off the sandblaster and the guns, on every machine (it was the blast and paint rooms'
// until they went, 1 Dec 2026: blasting, priming and painting are done anywhere in the shed now). Every
// firing tool's jet is drawn (Jet/ADIJetFx: grit and its dust, paint droplets and their mist) from the
// replicated firing and colour (UDIWorkshopHands::FiringNow, JetColourNow) and the player's aim: the
// owner's own, the others' as their pawn's aim replicates. On the sprayer's machine the jet meets the
// job's own hit on the part; elsewhere a line trace finds where it lands (a part held up included).
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DISprayFx.generated.h"

class ADIJetFx;
class UDIWorkshopHands;

UCLASS()
class UDISprayFxSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDISprayFxSubsystem* Get(const UObject* WorldContext);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// The jet drawn for a player's tool now (null: none), for the checks.
	ADIJetFx* JetOf(const UDIWorkshopHands* H) const;
	// Where a player's nozzle is and where it points (world): the owner's own aim, or the pawn's as replicated.
	static bool NozzleOf(const UDIWorkshopHands* H, FVector& OutNozzle, FVector& OutDir);

private:
	// Each firing tool's jet (the actors are the world's; these only find them again).
	TMap<TWeakObjectPtr<UDIWorkshopHands>, TWeakObjectPtr<ADIJetFx>> Jets;
	void FeedJets(float Dt);
};
