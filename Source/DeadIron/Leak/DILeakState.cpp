#include "Leak/DILeakState.h"

#include "Net/UnrealNetwork.h"
#include "Vehicle/DITruck.h"

ADILeakState::ADILeakState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	PrimaryActorTick.bCanEverTick = false;
	// Puddles grow slowly; the host only writes when one has changed by a few millilitres.
	SetNetUpdateFrequency(4.f);
}

void ADILeakState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADILeakState, Puddles);
	DOREPLIFETIME(ADILeakState, Trucks);
}
