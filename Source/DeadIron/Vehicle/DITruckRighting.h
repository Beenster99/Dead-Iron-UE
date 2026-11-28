// Standing a rolled truck back on her wheels (Dead Iron UE's own: Dead Iron has none). On every
// ADICharacter. Near a truck lying on her side or her roof, the hands' prompt says "L: stand the truck
// back on her wheels", and L (Settings > Controller: "Stand a truck ... back on her wheels") asks the host
// to do it (ADITruck::RightHer). In her seat the truck takes the same key itself (ADITruck::OnRight).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DITruckRighting.generated.h"

class ADITruck;

UCLASS(ClassGroup = (DeadIron))
class UDITruckRighting : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITruckRighting();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How near her middle (cm) you stand to right her; the host allows a little more (lag).
	static constexpr float Reach = 900.f;

private:
	UFUNCTION(Server, Reliable)
	void ServerRight(ADITruck* Truck);
};
