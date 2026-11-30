#include "Gear/DIGearState.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"

ADIGearState::ADIGearState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(30.f);
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIGearState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIGearState, List);
}

FDIGearSpot& ADIGearState::HostSpot(FName Id)
{
	if (FDIGearSpot* S = List.FindByPredicate([Id](const FDIGearSpot& X) { return X.Id == Id; })) return *S;
	FDIGearSpot& S = List.AddDefaulted_GetRef();
	S.Id = Id;
	return S;
}
