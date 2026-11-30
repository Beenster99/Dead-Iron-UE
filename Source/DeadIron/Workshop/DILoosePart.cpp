#include "Workshop/DILoosePart.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Workshop/Finish.h"
#include "Components/SceneComponent.h"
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
	DOREPLIFETIME(ADILoosePart, PartWear);
	DOREPLIFETIME(ADILoosePart, PartFaults);
	DOREPLIFETIME(ADILoosePart, MeshAsset);
	DOREPLIFETIME(ADILoosePart, PartFinish);
	DOREPLIFETIME(ADILoosePart, Work);
	DOREPLIFETIME(ADILoosePart, WorkPaint);
	DOREPLIFETIME(ADILoosePart, HeldBy);
	DOREPLIFETIME(ADILoosePart, OnHook);
	DOREPLIFETIME(ADILoosePart, OnLoad);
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
	DIWorkshopLook::Apply(Mesh, PartKind, PartId, PartFinish, Maps.Draw(PartId));
}

void ADILoosePart::OnRep_Work()
{
	Maps.FromRep(PartKind, Work, WorkPaint);
	ShowWork();
}

void ADILoosePart::ShowWork()
{
	TArray<FName> Parts;
	// (Drawn straight away: a loose part's map changes only while someone works on it.)
	if (Maps.TakeChanged(1.f, Parts)) OnRep_Finish();
}

bool ADILoosePart::HostWork(const DeadIronWorkshop::Job& J, const TArray<uint16>& Idx, const TArray<uint8>& Amt, FString& OutText)
{
	const std::string Bad = DeadIronWorkshop::Check(PartFinish.ToSim(), J);
	if (!Bad.empty() && J.Act != DeadIronWorkshop::EAct::Blast)
	{
		OutText = UTF8_TO_TCHAR(Bad.c_str());
		return false;
	}
	if (Maps.HostLay(PartKind, PartId, J, Idx, Amt, Work, WorkPaint)) ShowWork();
	return true;
}

void ADILoosePart::HostTakeWork(FName FromPart, TArray<FDIWorkChunk>& FromC, TArray<FDIWorkPaint>& FromP)
{
	FDIWorkMaps::Move(FromPart, FromC, FromP, Work, WorkPaint, PartId);
	Maps.FromRep(PartKind, Work, WorkPaint);
	ShowWork();
}

void ADILoosePart::HostGiveWork(TArray<FDIWorkChunk>& ToC, TArray<FDIWorkPaint>& ToP)
{
	FDIWorkMaps::Move(PartId, Work, WorkPaint, ToC, ToP, PartId);
	Maps.FromRep(PartKind, Work, WorkPaint);
}

FString ADILoosePart::Label() const
{
	FString L = DIPartShapes::Label(PartKind, PartId);
	// A plug goes in any of her holes for one (Docs/SparkPlugs.md): off her it is a spark plug, not "Spark plug 3".
	const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(PartKind, PartId);
	if (P && !P->Swap.empty())
	{
		int32 Sp = INDEX_NONE;
		if (L.FindLastChar(TEXT(' '), Sp) && L.Mid(Sp + 1).IsNumeric()) L = L.Left(Sp);
		if (FaultOf(TEXT("fouled")) > 0.5f) L += TEXT(" (fouled)");
		else if (FaultOf(TEXT("burnt")) > 0.5f) L += TEXT(" (burnt out)");
	}
	return L;
}

void ADILoosePart::HostSetRecord(float InWear, const TArray<FDIPartFault>& InFaults)
{
	PartWear = InWear;
	PartFaults = InFaults;
}

float ADILoosePart::FaultOf(FName Fault) const
{
	for (const FDIPartFault& F : PartFaults)
		if (F.Name == Fault) return F.Amount;
	return 0.f;
}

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
		// (Only the host simulates; the others are put where it says, FollowHost.)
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
	OnLoad = nullptr;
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
	OnLoad = nullptr;
	HangRoom = HangHook = -1;
	SetLying(true);
}

void ADILoosePart::HostPutDown(const FTransform& Where)
{
	if (!HasAuthority()) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	OnHook = nullptr;
	OnLoad = nullptr;
	// Its mesh's box: the bottom's middle onto the spot (a centimetre up, to settle).
	const FBox Box = Mesh && Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetBoundingBox() : FBox(FVector::ZeroVector, FVector::ZeroVector);
	const FVector Foot(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
	const FQuat Q = Where.GetRotation();
	SetActorLocationAndRotation(Where.GetLocation() - Q.RotateVector(Foot) + FVector(0.0, 0.0, 1.0), Q, false, nullptr, ETeleportType::TeleportPhysics);
	SetLying(true);
}

void ADILoosePart::HostHook(AActor* By, USceneComponent* HookPoint, const FVector& EyeLocal, bool bSnap)
{
	if (!HasAuthority() || !By || !HookPoint) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	OnHook = By;
	OnLoad = nullptr;
	HangRoom = HangHook = -1;
	SetLying(false);
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	// Hung by its eye, as it sat: the eye at the hook.
	const FVector EyeWorld = GetActorTransform().TransformPosition(EyeLocal);
	AttachToComponent(HookPoint, FAttachmentTransformRules::KeepWorldTransform);
	if (bSnap) AddActorWorldOffset(HookPoint->GetComponentLocation() - EyeWorld);
}

void ADILoosePart::HostHang(int32 Room, int32 InHook, uint8 Turn, const FTransform& Where)
{
	if (!HasAuthority()) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	OnHook = nullptr;
	OnLoad = nullptr;
	HangRoom = int8(Room);
	HangHook = int8(InHook);
	HangTurn = uint8(Turn % 8);
	SetLying(false);
	// Still on its hook, but solid: you walk round it, it stops the jet's trace.
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	SetActorTransform(Where, false, nullptr, ETeleportType::TeleportPhysics);
	ForceNetUpdate();
}

void ADILoosePart::HostStow(AActor* Truck, const FTransform& World)
{
	if (!HasAuthority() || !Truck) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	OnHook = nullptr;
	HangRoom = HangHook = -1;
	OnLoad = Truck;
	SetLying(false);
	SetActorTransform(World, false, nullptr, ETeleportType::TeleportPhysics);
	AttachToActor(Truck, FAttachmentTransformRules::KeepWorldTransform);
	ForceNetUpdate();
}

void ADILoosePart::OnRep_Held()
{
	SetLying(!HeldBy && !OnHook && !IsHung() && !OnLoad);
	if (IsHung() && Mesh) Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	FollowHost();
}

void ADILoosePart::OnRep_ReplicatedMovement()
{
	Super::OnRep_ReplicatedMovement();
	FollowHost();
}

void ADILoosePart::OnRep_AttachmentReplication()
{
	// (Let go of on the host: the movement may have come while it was still in the hands here.)
	Super::OnRep_AttachmentReplication();
	FollowHost();
}

void ADILoosePart::FollowHost()
{
	// Lying, on the others' machines: where the host's physics has it. The engine's physics replication
	// only steers a body the client simulates too, and a part simulates on the host alone, so without
	// this a part put down stayed for the guest where it left the hands, in the air (0.5.2).
	if (HasAuthority() || !Mesh || HeldBy || OnHook || IsHung() || OnLoad || GetAttachParentActor()) return;
	Mesh->SetSimulatePhysics(false);   // (the engine turns it on to match the host's; not here)
	const FRepMovement& RM = GetReplicatedMovement();
	SetActorLocationAndRotation(FRepMovement::RebaseOntoLocalOrigin(RM.Location, this), RM.Rotation, false, nullptr, ETeleportType::TeleportPhysics);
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
