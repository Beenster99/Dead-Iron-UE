#include "Shed/DIShedLights.h"
#include "Shed/DIShedAir.h"

#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "DeadIron.h"
#include "Lights/DILightProfiles.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

const FName ADIShedLights::SwitchTag(TEXT("DILightSwitch"));
const FName ADIShedLights::LampTag(TEXT("DIShedLamp"));
const FName ADIShedLights::FittingTag(TEXT("DIShedLampFitting"));
const FName ADIShedLights::LensSlot(TEXT("led_white"));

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
	// Its air (every machine that draws: a haze indoors, Shed/ADIShedAir).
	if (GetNetMode() != NM_DedicatedServer)
	{
		FActorSpawnParameters P;
		P.ObjectFlags |= RF_Transient;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<ADIShedAir>(ADIShedAir::StaticClass(), FTransform::Identity, P);
	}
}

void ADIShedLights::HostSet(bool bNewOn)
{
	if (!HasAuthority() || bOn == bNewOn) return;
	bOn = bNewOn;
	Apply();
}

void ADIShedLights::OnRep_On() { Apply(); }

float ADIShedLights::LensNitsFor(const FString& Model)
{
	const FName Fixture = DILightProfiles::ForModel(Model);
	const float Nits = DILightProfiles::LensNits(Fixture.IsNone() ? FName(TEXT("dome_pendant")) : Fixture);
	return Nits > 0.f ? Nits : 30.f;
}

void ADIShedLights::Apply()
{
	int32 N = 0, Lenses = 0;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(FittingTag))
		{
			TArray<UStaticMeshComponent*> Meshes;
			It->GetComponents<UStaticMeshComponent>(Meshes);
			for (UStaticMeshComponent* M : Meshes)
			{
				const int32 Slot = M->GetMaterialIndex(LensSlot);
				if (Slot == INDEX_NONE) continue;
				if (UMaterialInstanceDynamic* Mid = M->CreateDynamicMaterialInstance(Slot))
				{
					Mid->SetScalarParameterValue(TEXT("Glow"), bOn ? LensNitsFor(TEXT("shed_pendant")) : LensGlowOff);
					++Lenses;
				}
			}
		}
		if (!It->ActorHasTag(LampTag)) continue;
		TArray<ULightComponent*> Lights;
		It->GetComponents<ULightComponent>(Lights);
		for (ULightComponent* L : Lights)
		{
			L->SetVisibility(bOn);
			++N;
		}
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shed: the lights %s (%d lamps, %d lenses)"), bOn ? TEXT("on") : TEXT("off"), N, Lenses);
}

void ADIShedLights::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIShedLights, bOn);
}
