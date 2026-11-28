#include "Workshop/DILoosePart.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Workshop/Finish.h"
#include "Workshop/DIEngineCrane.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DIWorkshopLook.h"

ADILoosePart::ADILoosePart()
{
	bReplicates = true;
	SetReplicatingMovement(true);
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetSimulatePhysics(false);
	Mesh->BodyInstance.bUseCCD = true;   // (a thin panel dropped mustn't fall through the floor)
}

void ADILoosePart::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADILoosePart, PartKind);
	DOREPLIFETIME(ADILoosePart, PartId);
	DOREPLIFETIME(ADILoosePart, PartMass);
	DOREPLIFETIME(ADILoosePart, MeshAsset);
	DOREPLIFETIME(ADILoosePart, PartFinish);
	DOREPLIFETIME(ADILoosePart, HeldBy);
	DOREPLIFETIME(ADILoosePart, OnHook);
	DOREPLIFETIME(ADILoosePart, HangRoom);
	DOREPLIFETIME(ADILoosePart, HangHook);
	DOREPLIFETIME(ADILoosePart, HangTurn);
}

void ADILoosePart::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Mesh();
}

void ADILoosePart::HostInit(FName InKind, FName InPart, UStaticMesh* InMesh, float InMass, const FDIPartFinish& InFinish)
{
	PartKind = InKind;
	PartId = InPart;
	PartMass = InMass;
	MeshAsset = InMesh;
	PartFinish = InFinish;
	PartFinish.Part = NAME_None;
	OnRep_Mesh();
	if (Mesh) Mesh->SetMassOverrideInKg(NAME_None, FMath::Max(1.f, InMass), true);
}

void ADILoosePart::OnRep_Mesh()
{
	if (!Mesh || !MeshAsset || Mesh->GetStaticMesh() == MeshAsset) return;
	Mesh->SetStaticMesh(MeshAsset);
	OnRep_Finish();
}

void ADILoosePart::OnRep_Finish()
{
	DIWorkshopLook::Apply(Mesh, PartKind, PartId, PartFinish);
}

FString ADILoosePart::Label() const { return DIPartShapes::Label(PartKind, PartId); }

FVector ADILoosePart::CarryOffset(float InMass)
{
	// Light things held up in front, heavy ones low against you in both arms.
	return InMass > 20.f ? FVector(75.f, 0.f, -15.f) : FVector(60.f, 18.f, 15.f);
}

void ADILoosePart::SetLying(bool bLying)
{
	if (!Mesh) return;
	if (bLying)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		// (Only the host simulates; the others are moved by its replicated movement.)
		Mesh->SetSimulatePhysics(HasAuthority());
	}
	else
	{
		Mesh->SetSimulatePhysics(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
}

void ADILoosePart::HostHold(APawn* Who)
{
	if (!HasAuthority() || !Who) return;
	OnHook = nullptr;
	HangRoom = HangHook = -1;
	HeldBy = Who;
	SetLying(false);
	AttachToActor(Who, FAttachmentTransformRules::KeepWorldTransform);
	SetActorRelativeLocation(CarryOffset(PartMass));
	SetActorRelativeRotation(FRotator(0.f, 0.f, 0.f));
}

void ADILoosePart::HostDrop()
{
	if (!HasAuthority()) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	OnHook = nullptr;
	HangRoom = HangHook = -1;
	SetLying(true);
}

void ADILoosePart::HostHook(ADIEngineCrane* Crane, const FVector& EyeLocal)
{
	if (!HasAuthority() || !Crane) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	OnHook = Crane;
	HangRoom = HangHook = -1;
	SetLying(false);
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	// Hung by its eye, as it sat: the eye at the hook.
	const FVector EyeWorld = GetActorTransform().TransformPosition(EyeLocal);
	AttachToComponent(Crane->HookPoint(), FAttachmentTransformRules::KeepWorldTransform);
	AddActorWorldOffset(Crane->HookPoint()->GetComponentLocation() - EyeWorld);
}

void ADILoosePart::HostHang(int32 Room, int32 InHook, uint8 Turn, const FTransform& Where)
{
	if (!HasAuthority()) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	OnHook = nullptr;
	HangRoom = int8(Room);
	HangHook = int8(InHook);
	HangTurn = uint8(Turn % 8);
	SetLying(false);
	// Still on its hook, but solid: you walk round it, it stops the jet's trace.
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	SetActorTransform(Where, false, nullptr, ETeleportType::TeleportPhysics);
	ForceNetUpdate();
}

void ADILoosePart::OnRep_Held()
{
	SetLying(!HeldBy && !OnHook && !IsHung());
	if (IsHung() && Mesh) Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

bool ADILoosePart::HostApplyJob(const DeadIronWorkshop::Job& J, FString& OutText)
{
	DeadIronWorkshop::PartFinish F = PartFinish.ToSim();
	const std::string Why = DeadIronWorkshop::Check(F, J);
	if (!Why.empty())
	{
		OutText = UTF8_TO_TCHAR(Why.c_str());
		return false;
	}
	const std::string Said = DeadIronWorkshop::Apply(F, J, std::string(TCHAR_TO_UTF8(*Label())));
	HostSetFinish(FDIPartFinish::FromSim(NAME_None, F));
	OutText = UTF8_TO_TCHAR(Said.c_str());
	return true;
}

void ADILoosePart::HostSetFinish(const FDIPartFinish& F)
{
	PartFinish = F;
	OnRep_Finish();
}
