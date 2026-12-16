// What people on foot bump into round her (Sim/Vehicle/BodyReach; Docs/VehicleSim.md "What you bump
// into"). Added to every ADITruck drawn with her model, by her Build (both sides).
//
// Each part that comes off gets a box of its own (its mesh's bounds), hung on the part so it opens,
// swings and goes with it: a wing off, its box is gone and you stand nearer her engine. Her frame and
// fittings that never come off are her old body box cut back to start behind her engine bay
// (DeadIronSim::CutBodyAtBay), and stopped at an open bed or deck, with a box under its floor to stand on
// (DeadIronSim::CutBodyAtFloor). These block people on foot only (the Pawn channel); her Body box still
// answers every other trace as before, and nothing of a truck's own wheels or ground uses them.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DITruckReach.generated.h"

class ADITruck;
class UBoxComponent;
class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDITruckReach : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITruckReach();

	// Hangs the boxes (her model drawn, her body box known: ADITruck::Build). BodyLo/BodyHi: her body box
	// in her design frame (m). False if she has no model (she keeps her one box).
	bool Build(const FVector& BodyLoM, const FVector& BodyHiM);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// For the hands-off checks: the box of a part (null: none), and the cut body box.
	UBoxComponent* BoxOf(FName Part) const;
	UBoxComponent* BodyBox() const { return Body; }
	// Her parts' boxes as they are now (those of parts on her, with collision on): what a thing put down
	// under or beside her must keep clear of (Gear/DICarryPlace).
	void PartBoxes(TArray<const UBoxComponent*>& Out) const;
	bool IsCut() const { return bCut; }
	// On a box whose top is her open load floor (FClimb::MostOntoFloor).
	static const FName FloorTag;

private:
	ADITruck* Truck() const;
	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> Body;
	UPROPERTY(Transient)
	TObjectPtr<UBoxComponent> Under;   // (under her open load floor: CutBodyAtFloor)
	struct FPartBox
	{
		TWeakObjectPtr<UStaticMeshComponent> Part;
		TWeakObjectPtr<UBoxComponent> Box;
		FName Id;
	};
	TArray<FPartBox> Boxes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> Made;   // (kept alive)
	bool bCut = false;
	static UBoxComponent* NewBox(ADITruck* T, USceneComponent* Parent, const FName Name, const FBox& Local);
};
