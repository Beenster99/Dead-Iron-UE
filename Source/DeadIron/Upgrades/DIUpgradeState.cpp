#include "Upgrades/DIUpgradeState.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Upgrades/DIUpgradeSubsystem.h"

ADIUpgradeState::ADIUpgradeState()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetHidden(true);
}

ADIUpgradeState* ADIUpgradeState::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIUpgradeState> It(W); It; ++It) return *It;
	return nullptr;
}

void ADIUpgradeState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIUpgradeState, Ids);
	DOREPLIFETIME(ADIUpgradeState, bYardLights);
	DOREPLIFETIME(ADIUpgradeState, bRadioOn);
	DOREPLIFETIME(ADIUpgradeState, Station);
}

void ADIUpgradeState::HostSet(const TArray<FString>& InIds)
{
	if (!HasAuthority()) return;
	Ids = InIds;
	ForceNetUpdate();
}

void ADIUpgradeState::HostSetYardLights(bool bOn)
{
	if (!HasAuthority() || bYardLights == bOn) return;
	bYardLights = bOn;
	ForceNetUpdate();
}

void ADIUpgradeState::HostSetRadio(bool bOn, int32 InStation)
{
	if (!HasAuthority() || (bRadioOn == bOn && Station == InStation)) return;
	bRadioOn = bOn;
	Station = InStation;
	ForceNetUpdate();
}

void ADIUpgradeState::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority()) OnRep_Ids();
}

void ADIUpgradeState::OnRep_Ids()
{
	if (UDIUpgradeSubsystem* S = UDIUpgradeSubsystem::Get(this)) S->FromHost(Ids);
}
