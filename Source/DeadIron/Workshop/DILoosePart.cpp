#include "Workshop/DILoosePart.h"

#include "Vehicle/DIPartIds.h"
#include "Engine/World.h"
#include "TimerManager.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Physics/DIPhysics.h"
#include "Physics/DILooseFate.h"
#include "Repair/DIRepairSubsystem.h"
#include "Sim/Condition/Condition.h"
#include "Sim/Repair/Repair.h"
#include "Vehicle/DIPartIds.h"
#include "Physics/DIRope.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Vehicle/DITruckPhysics.h"
#include "Sim/Workshop/Finish.h"
#include "Components/SceneComponent.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DIWorkshopLook.h"

ADILoosePart::ADILoosePart()
{
	bReplicates = true;
	SetReplicatingMovement(true);
	// (Ticks only while hung, on the host: its hook point carried along. Before physics, so the joint is where
	// the hook is this frame.)
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetSimulatePhysics(false);
	Mesh->BodyInstance.bUseCCD = true;   // (a thin panel dropped mustn't fall through the floor)
	// Lying, a Chaos body on every machine, the others' steered onto the host's by Unreal's physics replication
	// (Docs/Physics.md; until 2026-12-08 the others were teleported to the host's place, with no smoothing).
	SetPhysicsReplicationMode(EPhysicsReplicationMode::PredictiveInterpolation);
}

FName ADILoosePart::MaterialOf(FName Part)
{
	// What a part off a truck is made of, by its name: wheels and tyres rubber, glass glass, seats and tilts
	// canvas, the rest steel (Data/Physics/materials.json).
	const FString P = Part.ToString().ToLower();
	if (P.Contains(TEXT("wheel")) || P.Contains(TEXT("tyre")) || P.Contains(TEXT("tire"))) return TEXT("rubber");
	if (P.Contains(TEXT("glass")) || P.Contains(TEXT("windscreen")) || P.Contains(TEXT("lens"))) return TEXT("glass");
	if (P.Contains(TEXT("seat")) || P.Contains(TEXT("canvas")) || P.Contains(TEXT("tilt"))) return TEXT("canvas");
	return TEXT("steel");
}

void ADILoosePart::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADILoosePart, PartKind);
	DOREPLIFETIME(ADILoosePart, PartId);
	DOREPLIFETIME(ADILoosePart, PartMass);
	DOREPLIFETIME(ADILoosePart, TagText);
	DOREPLIFETIME(ADILoosePart, PartWear);
	DOREPLIFETIME(ADILoosePart, PartFaults);
	DOREPLIFETIME(ADILoosePart, MeshAsset);
	DOREPLIFETIME(ADILoosePart, PartFinish);
	DOREPLIFETIME(ADILoosePart, Work);
	DOREPLIFETIME(ADILoosePart, WorkPaint);
	DOREPLIFETIME(ADILoosePart, HeldBy);
	DOREPLIFETIME(ADILoosePart, OnHook);
	DOREPLIFETIME(ADILoosePart, OnLoad);
	DOREPLIFETIME(ADILoosePart, bLoadLoose);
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
	if (Mesh)
	{
		DIPhysics::FBody B;
		B.Kg = FMath::Max(1.f, InMass);
		B.Material = MaterialOf(InPart);
		DIPhysics::MakeBody(Mesh, B);
	}
}

void ADILoosePart::OnRep_Mesh()
{
	if (!Mesh || !MeshAsset || Mesh->GetStaticMesh() == MeshAsset) return;
	Mesh->SetStaticMesh(MeshAsset);
	OnRep_Finish();
}

void ADILoosePart::OnRep_Finish()
{
	// (Its mesh or wear map still loading: try again shortly, DIWorkshopLook::Apply.)
	if (!DIWorkshopLook::Apply(Mesh, PartKind, PartId, PartFinish, Maps.Draw(PartId)))
		if (UWorld* W = GetWorld())
		{
			FTimerHandle H;
			W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]() { OnRep_Finish(); }), 0.2f, false);
		}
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
	HostMarkWorked();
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

void ADILoosePart::HostSetTag(const DeadIronLoop::PartTag& T)
{
	LoopTag = T;
	TagText = UTF8_TO_TCHAR(T.Save().c_str());
}

void ADILoosePart::HostMarkWorked()
{
	if (LoopTag.bWorked) return;
	// (A part with no tag yet is still the part of its kind and place.)
	if (LoopTag.Kind.empty()) LoopTag.Kind = DIPartIds::Std(PartKind);
	if (LoopTag.Place.empty()) LoopTag.Place = DIPartIds::Std(PartId);
	LoopTag.bWorked = true;
	HostSetTag(LoopTag);
}

void ADILoosePart::OnRep_Tag()
{
	DeadIronLoop::PartTag T;
	if (TagText.IsEmpty()) LoopTag = T;
	else if (T.Load(std::string(TCHAR_TO_UTF8(*TagText)))) LoopTag = T;
}

FString ADILoosePart::TagWords() const
{
	return UTF8_TO_TCHAR(LoopTag.Words().c_str());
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
	// (Broken by a knock: Docs/Physics.md "Breakage".)
	if (IsSmashed()) L += TEXT(" (smashed)");
	else if (FaultOf(TEXT("cracked")) > 0.5f) L += TEXT(" (cracked)");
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
	if (bRestInTruck)
	{
		// (Moved on from resting in a truck: it meets trucks again.)
		bRestInTruck = false;
		Mesh->SetCollisionResponseToChannel(DITruckPhysics::TruckChannel, ECR_Block);
	}
	if (bLying)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		// (Simulated everywhere: the others' copy is steered onto the host's, FollowHost. Its weight on the others'
		// too, so it falls and tumbles as the host's does between corrections.)
		if (!HasAuthority() && PartMass > 0.f)
		{
			DIPhysics::FBody B;
			B.Kg = FMath::Max(1.f, PartMass);
			B.Material = MaterialOf(PartId);
			DIPhysics::MakeBody(Mesh, B);
		}
		Mesh->SetSimulatePhysics(true);
		// Knocks and water (Docs/Physics.md "Breakage", "Floating").
		if (UDILooseFateSubsystem* Fate = UDILooseFateSubsystem::Get(this))
		{
			FDILooseWhat What;
			What.Part = PartId;
			What.Material = MaterialOf(PartId);
			Fate->Watch(Mesh, What);
		}
	}
	else
	{
		if (UDILooseFateSubsystem* Fate = UDILooseFateSubsystem::Get(this)) Fate->Unwatch(Mesh);
		Mesh->SetSimulatePhysics(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
}

void ADILoosePart::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UDILooseFateSubsystem* Fate = UDILooseFateSubsystem::Get(this)) Fate->Unwatch(Mesh);
	Super::EndPlay(Reason);
}

FString ADILoosePart::HostKnocked(const DeadIronPhysics::BreakResult& R, const FVector& At, const FVector& Into)
{
	if (!HasAuthority() || R.What == DeadIronPhysics::EBreak::None) return FString();
	FString Did;
	auto SetFault = [this](FName Name, float Amount) {
		for (FDIPartFault& F : PartFaults)
			if (F.Name == Name)
			{
				F.Amount = FMath::Max(F.Amount, Amount);
				return;
			}
		FDIPartFault F;
		F.Name = Name;
		F.Amount = Amount;
		PartFaults.Add(F);
	};
	if (R.What == DeadIronPhysics::EBreak::Shatter)
	{
		SetFault(TEXT("smashed"), 1.f);
		PartWear = 1.f;
		return TEXT("smashed");
	}
	if (R.What == DeadIronPhysics::EBreak::Crack)
	{
		PartWear = FMath::Min(1.f, PartWear + float(R.Wear));
		SetFault(TEXT("cracked"), 1.f);
		// (A fault the truck sim and the fault board already know for that place: an oil leak.)
		if (!R.Fault.empty()) SetFault(FName(UTF8_TO_TCHAR(R.Fault.c_str())), 0.6f);
		Did = R.Fault.empty() ? TEXT("casing cracked") : FString::Printf(TEXT("casing cracked (%s)"), UTF8_TO_TCHAR(R.Fault.c_str()));
	}
	if (R.Depth > 0.0 && Mesh)
	{
		// A dent where it hit, in its own frame, its paint chipped round it (Sim/Condition), kept when it goes back on.
		DeadIronWorkshop::PartFinish F = PartFinish.ToSim();
		DeadIronCondition::PartDent D;
		D.At = DIRepair::PartPoint(PartKind, Mesh, At);
		const DeadIronSim::V3 In = DIRepair::PartPoint(PartKind, Mesh, At + Into * 10.0) - D.At;
		D.Into = In.Normalized();
		D.R = R.Radius;
		D.Depth = R.Depth;
		D.Seed = FMath::Rand();
		D.Since = 0;
		DeadIronCondition::AddDent(F, D);
		F.Bend = std::max(F.Bend, DeadIronRepair::BendFromKnock(DIPartIds::Std(PartId), D.Depth));
		HostSetFinish(FDIPartFinish::FromSim(PartFinish.Part, F));
		Did += FString::Printf(TEXT("%sdented %.0f mm"), Did.IsEmpty() ? TEXT("") : TEXT(", "), R.Depth * 1000.0);
	}
	return Did;
}

void ADILoosePart::HostHold(APawn* Who)
{
	if (!HasAuthority() || !Who) return;
	HostUnhang();
	OnHook = nullptr;
	OnLoad = nullptr;
	bLoadLoose = false;
	HeldBy = Who;
	SetLying(false);
	AttachToActor(Who, FAttachmentTransformRules::KeepWorldTransform);
	SetActorRelativeLocation(CarryOffset(PartMass));
	SetActorRelativeRotation(FRotator(0.f, 0.f, 0.f));
}

void ADILoosePart::SetHeldPose(const FVector& RelLocation, const FQuat& RelRotation)
{
	if (!HeldBy || GetAttachParentActor() != HeldBy) return;
	SetActorRelativeLocation(RelLocation);
	SetActorRelativeRotation(RelRotation);
}

void ADILoosePart::MeshBox(FVector& OutMid, FVector& OutSize) const
{
	const FBox Box = Mesh && Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-10.0), FVector(10.0));
	OutMid = Box.GetCenter();
	OutSize = Box.GetSize();
}

void ADILoosePart::HostDrop()
{
	if (!HasAuthority()) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	HostUnhang(true);
	OnHook = nullptr;
	OnLoad = nullptr;
	bLoadLoose = false;
	SetLying(true);
}

void ADILoosePart::HostPutDown(const FTransform& Where)
{
	if (!HasAuthority()) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	HostUnhang();
	OnHook = nullptr;
	OnLoad = nullptr;
	bLoadLoose = false;
	// Its mesh's box: the bottom's middle onto the spot (a centimetre up, to settle).
	const FBox Box = Mesh && Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetBoundingBox() : FBox(FVector::ZeroVector, FVector::ZeroVector);
	const FVector Foot(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
	const FQuat Q = Where.GetRotation();
	SetActorLocationAndRotation(Where.GetLocation() - Q.RotateVector(Foot) + FVector(0.0, 0.0, 1.0), Q, false, nullptr, ETeleportType::TeleportPhysics);
	SetLying(true);
	// Put down where it meets a truck's body (a roll cage set down in her cab, round her seats and under her roof):
	// simulated there, Chaos throws it out of her (the person, 15 Dec 2026: "whenever I try to tighten it in place
	// it jumps away from the vehicle"). It rests where it was put instead, still and passing through her, so it
	// can be offered up to its place and bolted; picked up, it meets trucks again (SetLying).
	if (Mesh && GetWorld())
	{
		TArray<FOverlapResult> Hits;
		FComponentQueryParams Qp(SCENE_QUERY_STAT(DILoosePartPutDown), this);
		FCollisionObjectQueryParams Obj;
		Obj.AddObjectTypesToQuery(DITruckPhysics::TruckChannel);
		if (GetWorld()->ComponentOverlapMulti(Hits, Mesh, Mesh->GetComponentLocation(), Mesh->GetComponentQuat(), Qp, Obj))
		{
			Mesh->SetSimulatePhysics(false);
			Mesh->SetCollisionResponseToChannel(DITruckPhysics::TruckChannel, ECR_Ignore);
			bRestInTruck = true;
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] put down: %s meets a truck where it was put, so it rests there still"), *GetName());
		}
	}
}

void ADILoosePart::HostHook(AActor* By, USceneComponent* HookPoint, const FVector& EyeLocal, bool bSnap)
{
	if (!HasAuthority() || !By || !HookPoint) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HostUnhang();
	HeldBy = nullptr;
	OnHook = By;
	OnLoad = nullptr;
	bLoadLoose = false;
	// Hung by its eye, as it sat: the eye at the hook (bSnap), or on a sling to it as long as they are apart.
	const FVector HookAt = HookPoint->GetComponentLocation();
	FVector EyeWorld = GetActorTransform().TransformPosition(EyeLocal);
	if (bSnap)
	{
		SetActorLocation(GetActorLocation() + HookAt - EyeWorld, false, nullptr, ETeleportType::TeleportPhysics);
		EyeWorld = HookAt;
	}
	const float SlingCm = bSnap ? 1.f : float(FVector::Dist(HookAt, EyeWorld));
	SetLying(true);
	Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	// (Taken off a truck, it starts inside her: it passes through trucks until it is clear of them, or Chaos
	// would throw her and it apart.)
	bHangThroughTrucks = true;
	Mesh->SetCollisionResponseToChannel(DITruckPhysics::TruckChannel, ECR_Ignore);
	if (Mesh->IsSimulatingPhysics())
	{
		Mesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
	// A joint to the world at the hook point (moved there each frame, Tick): the hook's own shapes don't simulate.
	if (!HangAnchor)
	{
		HangAnchor = NewObject<USphereComponent>(this, TEXT("HangAnchor"));
		HangAnchor->SetUsingAbsoluteLocation(true);
		HangAnchor->SetUsingAbsoluteRotation(true);
		HangAnchor->InitSphereRadius(2.f);
		HangAnchor->SetCollisionObjectType(ECC_WorldDynamic);
		HangAnchor->SetCollisionResponseToAllChannels(ECR_Ignore);
		HangAnchor->SetHiddenInGame(true);
		HangAnchor->SetGenerateOverlapEvents(false);
		HangAnchor->RegisterComponent();
	}
	HangAnchor->SetWorldLocation(HookAt, false, nullptr, ETeleportType::TeleportPhysics);
	HangAnchor->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	HangAnchor->SetSimulatePhysics(false);
	HangJoint = UDIRopeComponent::Hang(this, HangAnchor, HookAt, Mesh, EyeWorld, SlingCm, TEXT("liftChain"));
	Mesh->WakeAllRigidBodies();
	HangFrom = HookPoint;
	SetActorTickEnabled(HangJoint != nullptr);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] hang: %s hung on %s's hook on a Chaos joint (sling %.0f cm, simulating %d)%s"), *GetName(),
		   *GetNameSafe(By), SlingCm, Mesh->IsSimulatingPhysics() ? 1 : 0, HangJoint ? TEXT("") : TEXT(": NO JOINT MADE"));
	ForceNetUpdate();
}

void ADILoosePart::HostUnhang(bool bFallClear)
{
	if (HangJoint) HangJoint->DestroyComponent();
	HangJoint = nullptr;
	HangFrom = nullptr;
	if (HangAnchor) HangAnchor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// (Let go still inside a truck it was lifted out of: it goes on passing through trucks until it is clear of
	// them, or Chaos shoves it up out of her, 9 Dec hoist:hang, a door let go rose 10 cm. Put down, held or
	// stowed, it meets trucks at once: on a bed it touches her.)
	if (bFallClear && bHangThroughTrucks && Mesh && Mesh->IsSimulatingPhysics())
	{
		SetActorTickEnabled(true);
		return;
	}
	SetActorTickEnabled(false);
	if (bHangThroughTrucks && Mesh) Mesh->SetCollisionResponseToChannel(DITruckPhysics::TruckChannel, ECR_Block);
	bHangThroughTrucks = false;
}

void ADILoosePart::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority()) return;
	if (HangJoint && !OnHook) HostUnhang(true);
	// The hook point carried along (the crane pushed, the boom raised, the hoist's trolley run, her crane's truck
	// driving): the load follows it on its joint, swinging behind.
	if (HangJoint && HangFrom.IsValid() && HangAnchor)
	{
		const FVector HookAt = HangFrom->GetComponentLocation();
		if (!HangAnchor->GetComponentLocation().Equals(HookAt, 0.05))
		{
			// (Moved as a kinematic body, not teleported, so Chaos carries the joint along; the load woken.)
			HangAnchor->SetWorldLocation(HookAt);
			if (Mesh && !Mesh->RigidBodyIsAwake()) Mesh->WakeAllRigidBodies();
		}
	}
	// Clear of every truck now: it meets them again (a hung engine knocks her bay's sides).
	if (bHangThroughTrucks && Mesh)
	{
		TArray<FOverlapResult> Hits;
		FComponentQueryParams Q(SCENE_QUERY_STAT(DILoosePartHangClear), this);
		FCollisionObjectQueryParams Obj;
		Obj.AddObjectTypesToQuery(DITruckPhysics::TruckChannel);
		if (!GetWorld()->ComponentOverlapMulti(Hits, Mesh, Mesh->GetComponentLocation(), Mesh->GetComponentQuat(), Q, Obj))
		{
			bHangThroughTrucks = false;
			Mesh->SetCollisionResponseToChannel(DITruckPhysics::TruckChannel, ECR_Block);
		}
	}
	if (!HangJoint && !bHangThroughTrucks) SetActorTickEnabled(false);
}

void ADILoosePart::HostStow(AActor* Truck, const FTransform& World)
{
	if (!HasAuthority() || !Truck) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	HostUnhang();
	OnHook = nullptr;
	OnLoad = Truck;
	bLoadLoose = false;
	SetLying(false);
	SetActorTransform(World, false, nullptr, ETeleportType::TeleportPhysics);
	AttachToActor(Truck, FAttachmentTransformRules::KeepWorldTransform);
	ForceNetUpdate();
}

void ADILoosePart::HostStowLoose(AActor* Truck, const FTransform& World)
{
	if (!HasAuthority() || !Truck) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	HostUnhang();
	OnHook = nullptr;
	OnLoad = Truck;
	bLoadLoose = true;
	// (A centimetre up, so it isn't started in her bed's shapes: Chaos would throw it out.)
	FTransform At = World;
	At.AddToTranslation(FVector(0, 0, 1.0));
	SetActorTransform(At, false, nullptr, ETeleportType::TeleportPhysics);
	SetLying(true);
	// Going as fast as her bed under it, so a part put on a truck that is rolling doesn't start by sliding.
	if (Mesh && Mesh->IsSimulatingPhysics())
		if (const UPrimitiveComponent* Bed = Cast<UPrimitiveComponent>(Truck->GetRootComponent()))
			if (Bed->IsSimulatingPhysics()) Mesh->SetPhysicsLinearVelocity(Bed->GetPhysicsLinearVelocityAtPoint(At.GetLocation()));
	ForceNetUpdate();
}

void ADILoosePart::HostOffLoad()
{
	if (!HasAuthority() || !bLoadLoose) return;
	OnLoad = nullptr;
	bLoadLoose = false;
	ForceNetUpdate();
}

void ADILoosePart::OnRep_Held()
{
	SetLying(!HeldBy && !OnHook && (!OnLoad || bLoadLoose));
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
	// Now the guest simulates it too, and Unreal's physics replication (PredictiveInterpolation) steers it.
	if (HasAuthority() || !Mesh || HeldBy || OnHook || (OnLoad && !bLoadLoose) || GetAttachParentActor()) return;
	if (!Mesh->IsSimulatingPhysics()) Mesh->SetSimulatePhysics(true);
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
	HostMarkWorked();
	OutText = UTF8_TO_TCHAR(Said.c_str());
	return true;
}

void ADILoosePart::HostSetFinish(const FDIPartFinish& F)
{
	PartFinish = F;
	OnRep_Finish();
}
