#include "Wreck/DIWreckLog.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "Recovery/DIRecoverySubsystem.h"

ADIWreckLog::ADIWreckLog()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	bAlwaysRelevant = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(true);
	RootComponent = Mesh;
}

void ADIWreckLog::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIWreckLog, Anchor);
	DOREPLIFETIME(ADIWreckLog, HookAt);
	DOREPLIFETIME(ADIWreckLog, Asset);
}

void ADIWreckLog::HostSet(int32 InAnchor, const FString& InAsset)
{
	Anchor = InAnchor;
	Asset = InAsset;
	OnRep_Asset();
}

void ADIWreckLog::OnRep_Asset()
{
	if (Asset.IsEmpty()) return;
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Asset, nullptr, LOAD_NoWarn | LOAD_Quiet)) Mesh->SetStaticMesh(M);
}

void ADIWreckLog::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Asset();
	Place();
}

void ADIWreckLog::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Place();
}

void ADIWreckLog::Place()
{
	if (Anchor < 0 || HookAt.IsZero()) return;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this)) R->PlaceAnchor(Anchor, HookAt.X, HookAt.Z, HookAt.Y);
}

void ADIWreckLog::EndPlay(const EEndPlayReason::Type Why)
{
	if (Anchor >= 0)
		if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this)) R->ParkAnchor(Anchor);
	Super::EndPlay(Why);
}
