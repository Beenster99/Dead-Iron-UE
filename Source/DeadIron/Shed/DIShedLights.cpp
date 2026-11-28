#include "Shed/DIShedLights.h"

#include "Components/LightComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

const FName ADIShedLights::SwitchTag(TEXT("DILightSwitch"));
const FName ADIShedLights::LampTag(TEXT("DIShedLamp"));

ADIShedLights::ADIShedLights()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetHidden(true);
}

ADIShedLights* ADIShedLights::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIShedLights> It(W); It; ++It) return *It;
	return nullptr;
}

void ADIShedLights::BeginPlay()
{
	Super::BeginPlay();
	Apply();
}

void ADIShedLights::HostSet(bool bNewOn)
{
	if (!HasAuthority() || bOn == bNewOn) return;
	bOn = bNewOn;
	Apply();
}

void ADIShedLights::OnRep_On() { Apply(); }

void ADIShedLights::Apply()
{
	int32 N = 0;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(LampTag)) continue;
		TArray<ULightComponent*> Lights;
		It->GetComponents<ULightComponent>(Lights);
		for (ULightComponent* L : Lights)
		{
			L->SetVisibility(bOn);
			++N;
		}
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shed: the lights %s (%d lamps)"), bOn ? TEXT("on") : TEXT("off"), N);
}

void ADIShedLights::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIShedLights, bOn);
}
