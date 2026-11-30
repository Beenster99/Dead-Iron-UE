#include "Hoist/DIHoistRemote.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Hoist/DIOverheadHoist.h"
#include "Net/UnrealNetwork.h"
#include "Upgrades/DIUpgradeSubsystem.h"

const FName ADIHoistRemote::KindId(TEXT("hoistRemote"));

namespace DIHoistRemoteDetail
{
// Where it stands in its cradle, in the shed models' own frame turned to Unreal's axes (cm: x across the
// cradle, y out from the wall, z up): Tools/shed/make_shed_models.py hoist_cradle.
const FVector Rest(0.0, 4.2, 20.1);
// Held up in front of its owner's eyes (camera space, cm), its face to them, tipped back a little.
const FVector InViewAt(38.0, 13.0, -17.0);
} // namespace DIHoistRemoteDetail
using namespace DIHoistRemoteDetail;

ADIHoistRemote::ADIHoistRemote()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ADIHoistRemote::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIHoistRemote, PairedHoist);
	DOREPLIFETIME(ADIHoistRemote, CradleActor);
}

void ADIHoistRemote::BuildShape()
{
	UStaticMesh* M = ADIOverheadHoist::Model(TEXT("hoist_remote"));
	Fix = ADIOverheadHoist::ModelFix(ADIOverheadHoist::Model(TEXT("hoist_trolley")));
	if (!M || !Mesh)
	{
		Super::BuildShape();
		return;
	}
	Mesh->SetStaticMesh(M);
	Mesh->EmptyOverrideMaterials();
}

FTransform ADIHoistRemote::RestOn(const AActor* InCradle)
{
	if (!InCradle) return FTransform::Identity;
	// The cradle's model as the importer laid it (the same frame as every shed model: ModelFix), the
	// remote's likewise: its mesh's frame onto the cradle's at the rest spot.
	const FTransform F = ADIOverheadHoist::ModelFix(ADIOverheadHoist::Model(TEXT("hoist_trolley")));
	return F * FTransform(Rest) * F.Inverse() * InCradle->GetActorTransform();
}

void ADIHoistRemote::BeginPlay()
{
	Super::BeginPlay();
	// The hoist is a shed upgrade (Docs/Upgrades.md): its remote stands and is shown only once it's bought.
	if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this)) U->Adopt(this, TEXT("overhead_hoist"));
}

void ADIHoistRemote::HostPair(ADIOverheadHoist* InHoist, AActor* InCradle)
{
	if (!HasAuthority()) return;
	PairedHoist = InHoist;
	CradleActor = InCradle;
}

void ADIHoistRemote::HostStow()
{
	if (!HasAuthority() || !CradleActor) return;
	HostFit(CradleActor, TEXT("cradle"), RestOn(CradleActor));
}

void ADIHoistRemote::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Its holder sees it in front of their eyes; everyone else (and they, once it's put down) where it is.
	const APawn* H = Holder();
	UCameraComponent* Cam = H && H->IsLocallyControlled() ? H->FindComponentByClass<UCameraComponent>() : nullptr;
	if (Cam && Mesh && Mesh->GetStaticMesh())
	{
		if (!InView)
		{
			InView = NewObject<UStaticMeshComponent>(this, TEXT("InView"));
			InView->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			InView->SetCastShadow(false);
			InView->RegisterComponent();
		}
		if (InView->GetStaticMesh() != Mesh->GetStaticMesh()) InView->SetStaticMesh(Mesh->GetStaticMesh());
		if (InView->GetAttachParent() != Cam) InView->AttachToComponent(Cam, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		InView->SetRelativeTransform(Fix * FTransform(FRotator(0.f, 90.f, 0.f)) * FTransform(FRotator(-18.f, 0.f, 0.f)) * FTransform(InViewAt));
		InView->SetVisibility(true);
		Mesh->SetVisibility(false);
	}
	else
	{
		if (InView) InView->SetVisibility(false);
		if (Mesh) Mesh->SetVisibility(true);
	}
}
