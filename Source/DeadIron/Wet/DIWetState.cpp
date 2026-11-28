#include "Wet/DIWetState.h"

#include "Net/UnrealNetwork.h"
#include "Vehicle/DITruck.h"

ADIWetState::ADIWetState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	PrimaryActorTick.bCanEverTick = false;
	// Marks change slowly; the subsystem only touches these when a byte changes.
	SetNetUpdateFrequency(4.f);
}

void ADIWetState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIWetState, FloodBurn);
	DOREPLIFETIME(ADIWetState, FloodRiver);
	DOREPLIFETIME(ADIWetState, Bodies);
}
