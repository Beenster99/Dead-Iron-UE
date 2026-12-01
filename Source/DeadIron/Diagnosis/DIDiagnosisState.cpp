#include "Diagnosis/DIDiagnosisState.h"

#include "Net/UnrealNetwork.h"
#include "Vehicle/DITruck.h"

ADIDiagnosisState::ADIDiagnosisState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	PrimaryActorTick.bCanEverTick = false;
	SetNetUpdateFrequency(10.f);
}

void ADIDiagnosisState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIDiagnosisState, Text);
	DOREPLIFETIME(ADIDiagnosisState, Trucks);
}
