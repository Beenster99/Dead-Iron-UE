#include "Kit/DIKitItem.h"
#include "Fix/Charger.h"

#include "Avatar/ToolGrip.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitTable.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Physics/DIPhysics.h"
#include "Physics/DILooseFate.h"
#include "UObject/ConstructorHelpers.h"

ADIKitItem::ADIKitItem()
{
	bReplicates = true;
	SetReplicatingMovement(true);
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	// (The floor's painted bay lines are decals: they stay on the floor, not on a plank lying over one.)
	Mesh->bReceivesDecals = false;
	SetRootComponent(Mesh);
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetSimulatePhysics(false);
	Mesh->BodyInstance.bUseCCD = true;
	Mesh->SetCastShadow(true);
	// Lying, it is a Chaos body on every machine, the host's corrected onto the others by Unreal's own physics
	// replication (Docs/Physics.md; quality plan Q5, 2026-12-08: until then the others were teleported to the
	// host's place each update, with no smoothing). The trucks use the same mode (one mode for things that touch).
	SetPhysicsReplicationMode(EPhysicsReplicationMode::PredictiveInterpolation);
}

void ADIKitItem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIKitItem, KindId);
	DOREPLIFETIME(ADIKitItem, ItemAmount);
	DOREPLIFETIME(ADIKitItem, HeldBy);
	DOREPLIFETIME(ADIKitItem, FitTo);
	DOREPLIFETIME(ADIKitItem, FitSpot);
	DOREPLIFETIME(ADIKitItem, bRest);
}

void ADIKitItem::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Kind();
	OnRep_Place();
}

ADIKitItem* ADIKitItem::SpawnKind(UWorld* World, FName Kind, const FTransform& At, float Amount)
{
	const DeadIronKit::ItemKind* K = DIKit::Kind(Kind);
	if (!World || !K) return nullptr;
	UClass* Class = ADIKitItem::StaticClass();
	if (!K->Actor.empty())
		if (UClass* C = LoadClass<ADIKitItem>(nullptr, UTF8_TO_TCHAR(K->Actor.c_str()))) Class = C;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ADIKitItem* I = World->SpawnActor<ADIKitItem>(Class, At, SP);
	// (Full unless said: a can comes full, a drain tub or the waste drum empty.)
	if (I) I->HostInit(Kind, Amount < 0.f ? (K->bEmpty ? 0.f : float(K->Capacity)) : Amount);
	return I;
}

const DeadIronKit::ItemKind* ADIKitItem::Info() const { return DIKit::Kind(KindId); }

float ADIKitItem::Mass() const
{
	const DeadIronKit::ItemKind* K = Info();
	return K ? float(DIKit::Table().MassOf(*K, ItemAmount)) : 1.f;
}

FString ADIKitItem::Label() const
{
	const DeadIronKit::ItemKind* K = Info();
	// (A pair of batteries is named by its charge: its amount is how flat it is, Sim/Fix/Charger.h.)
	if (KindId == FName(TEXT("batteries"))) return UTF8_TO_TCHAR(DeadIronFix::PairName(DeadIronFix::PairCharge(ItemAmount)).c_str());
	FString S = DIKit::Name(KindId);
	if (K && K->Capacity > 0) S += FString::Printf(TEXT(" (%.0f l)"), FMath::Max(0.f, ItemAmount));
	return S;
}

void ADIKitItem::HostInit(FName InKind, float InAmount)
{
	KindId = InKind;
	ItemAmount = InAmount;
	OnRep_Kind();
	SetLying(true);
}

void ADIKitItem::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UDILooseFateSubsystem* Fate = UDILooseFateSubsystem::Get(this)) Fate->Unwatch(Mesh);
	Super::EndPlay(Reason);
}

FString ADIKitItem::HostKnocked(const DeadIronPhysics::BreakResult& R, const FVector& At)
{
	(void)At;
	if (!HasAuthority()) return FString();
	if (R.What == DeadIronPhysics::EBreak::Crack && R.ChargeLost > 0.0 && KindId == FName(TEXT("batteries")))
	{
		// A cell's plates shaken loose in a cracked case: a share of the pair's charge gone (the multimeter shows it).
		const double Was = DeadIronFix::PairCharge(ItemAmount);
		HostSetAmount(float(DeadIronFix::PairAmount(Was * (1.0 - R.ChargeLost))));
		return FString::Printf(TEXT("case cracked, charge %.0f%% to %.0f%%"), Was, DeadIronFix::PairCharge(ItemAmount));
	}
	if (R.What == DeadIronPhysics::EBreak::Split && ItemAmount > 0.f)
	{
		if (UDILooseFateSubsystem* Fate = UDILooseFateSubsystem::Get(this)) Fate->HostLeak(this, float(R.LeakPerSec));
		return FString::Printf(TEXT("seam split, %.1f litres running out"), ItemAmount);
	}
	return FString();
}

void ADIKitItem::HostSetAmount(float A)
{
	ItemAmount = FMath::Max(0.f, A);
	if (Mesh && Mesh->IsSimulatingPhysics()) Mesh->SetMassOverrideInKg(NAME_None, FMath::Max(0.5f, Mass()), true);
}

FVector ADIKitItem::CarryOffset(float InMass)
{
	// Light things held up in front, heavy ones low at your side.
	return InMass > 15.f ? FVector(45.f, 32.f, -55.f) : FVector(55.f, 24.f, 5.f);
}

void ADIKitItem::ShapeOf(FName Kind, FString& OutMesh, FVector& OutSize, FLinearColor& OutColour)
{
	static const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	static const TCHAR* Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	OutMesh = Cube;
	OutSize = FVector(20.f, 20.f, 20.f);
	OutColour = FLinearColor(0.3f, 0.3f, 0.3f);
	const FString K = Kind.ToString();
	// (Sizes are the real things', near enough; the colours as they'd be in a yard.)
	if (K == TEXT("jerry")) { OutSize = FVector(46.f, 16.f, 34.f); OutColour = FLinearColor(0.08f, 0.12f, 0.05f); }
	else if (K == TEXT("petrol")) { OutSize = FVector(46.f, 16.f, 34.f); OutColour = FLinearColor(0.5f, 0.04f, 0.03f); }
	else if (K == TEXT("water")) { OutMesh = Cyl; OutSize = FVector(24.f, 24.f, 36.f); OutColour = FLinearColor(0.25f, 0.35f, 0.45f); }
	else if (K == TEXT("engineOil")) { OutSize = FVector(20.f, 11.f, 28.f); OutColour = FLinearColor(0.75f, 0.6f, 0.08f); }
	else if (K == TEXT("gearOil")) { OutSize = FVector(15.f, 9.f, 22.f); OutColour = FLinearColor(0.45f, 0.06f, 0.04f); }
	else if (K == TEXT("brakeFluid")) { OutSize = FVector(9.f, 6.f, 14.f); OutColour = FLinearColor(0.9f, 0.9f, 0.88f); }
	else if (K == TEXT("booster")) { OutSize = FVector(32.f, 22.f, 30.f); OutColour = FLinearColor(0.85f, 0.65f, 0.05f); }
	else if (K == TEXT("batteries")) { OutSize = FVector(52.f, 50.f, 24.f); OutColour = FLinearColor(0.03f, 0.03f, 0.03f); }
	else if (K == TEXT("multimeter")) { OutSize = FVector(8.f, 4.f, 15.f); OutColour = FLinearColor(0.9f, 0.7f, 0.05f); }
	else if (K == TEXT("oilcan")) { OutMesh = Cyl; OutSize = FVector(7.f, 7.f, 20.f); OutColour = FLinearColor(0.6f, 0.08f, 0.05f); }
	else if (K == TEXT("dispersant")) { OutMesh = Cyl; OutSize = FVector(6.5f, 6.5f, 21.f); OutColour = FLinearColor(0.1f, 0.3f, 0.6f); }
	else if (K == TEXT("pump")) { OutSize = FVector(28.f, 14.f, 9.f); OutColour = FLinearColor(0.05f, 0.05f, 0.05f); }
	else if (K == TEXT("torch")) { OutMesh = Cyl; OutSize = FVector(4.f, 4.f, 20.f); OutColour = FLinearColor(0.2f, 0.2f, 0.22f); }
	else if (K == TEXT("compass")) { OutMesh = Cyl; OutSize = FVector(6.f, 6.f, 2.f); OutColour = FLinearColor(0.35f, 0.3f, 0.12f); }
	else if (K == TEXT("spanner")) { OutMesh = Cyl; OutSize = FVector(4.5f, 4.5f, 52.f); OutColour = FLinearColor(0.6f, 0.04f, 0.03f); }
	else if (K == TEXT("screwdriver")) { OutMesh = Cyl; OutSize = FVector(2.5f, 2.5f, 22.f); OutColour = FLinearColor(0.6f, 0.1f, 0.05f); }
	else if (K == TEXT("jack")) { OutSize = FVector(30.f, 14.f, 20.f); OutColour = FLinearColor(0.6f, 0.05f, 0.03f); }
	else if (K == TEXT("blaster") || K == TEXT("primerGun") || K == TEXT("sprayGun")) { OutSize = FVector(6.f, 16.f, 18.f); OutColour = FLinearColor(0.15f, 0.25f, 0.4f); }
	else if (K == TEXT("filler")) { OutMesh = Cyl; OutSize = FVector(11.f, 11.f, 9.f); OutColour = FLinearColor(0.8f, 0.78f, 0.7f); }
	else if (K == TEXT("sander")) { OutMesh = Cyl; OutSize = FVector(15.f, 15.f, 12.f); OutColour = FLinearColor(0.6f, 0.6f, 0.62f); }
	else if (K == TEXT("hammer")) { OutSize = FVector(4.f, 13.f, 32.f); OutColour = FLinearColor(0.55f, 0.56f, 0.58f); }
	else if (K == TEXT("ram")) { OutSize = FVector(40.f, 20.f, 18.f); OutColour = FLinearColor(0.85f, 0.35f, 0.05f); }
	// (A steel plate as bought: a 30 cm square of 1.5 mm sheet, cut to the hole it goes over: Weld/, Docs/Weld.md.)
	else if (K == TEXT("plate")) { OutSize = FVector(30.f, 30.f, 0.15f); OutColour = FLinearColor(0.36f, 0.37f, 0.38f); }
}

UStaticMesh* ADIKitItem::ModelOf(FName Kind)
{
	// (Looked up once a kind: a kind with no model is not looked for again.)
	static TMap<FName, TWeakObjectPtr<UStaticMesh>> Found;
	static TSet<FName> Missing;
	if (Kind.IsNone() || Missing.Contains(Kind)) return nullptr;
	if (const TWeakObjectPtr<UStaticMesh>* F = Found.Find(Kind))
		if (F->IsValid()) return F->Get();
	FString Id = Kind.ToString();
	Id[0] = FChar::ToUpper(Id[0]);
	const FString Path = FString::Printf(TEXT("/Game/Tools/SM_%s.SM_%s"), *Id, *Id);
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (M) Found.Add(Kind, M);
	else Missing.Add(Kind);
	return M;
}

FTransform ADIKitItem::ViewOf(FName Kind, bool bFirstPerson)
{
	// The models' frame: the Grip is where the hand closes, X its working end, Z its top. Seen from your
	// own eyes a tool is held low and right, pointing ahead and a touch in; the others see it in his hand at
	// his side. Each tool's place is Sim/Avatar/ToolGrip's, where his hand reaches round its handle
	// (SimTest/Avatar/grip_test checks it on every tool's model).
	const DeadIronAvatar::FToolView V = DeadIronAvatar::ToolView(TCHAR_TO_UTF8(*Kind.ToString()), bFirstPerson);
	return FTransform(FRotator(V.Pitch, V.Yaw, V.Roll), FVector(V.At.x, V.At.y, V.At.z));
}

FTransform ADIKitItem::GripAt(const UStaticMesh* Model, const FTransform& Target)
{
	FTransform Grip = FTransform::Identity;
	if (const UStaticMeshSocket* S = Model ? Model->FindSocket(TEXT("Grip")) : nullptr)
		Grip = FTransform(S->RelativeRotation, S->RelativeLocation, S->RelativeScale);
	// Socket in the mesh, then the mesh in its parent: Grip * Result == Target.
	return Grip.Inverse() * Target;
}

void ADIKitItem::BuildShape()
{
	if (!Mesh || KindId.IsNone() || BuiltFor == KindId) return;
	BuiltFor = KindId;
	if (UStaticMesh* Model = ModelOf(KindId))
	{
		// A real model: its own baked material, its real size, its own collision.
		Mesh->SetStaticMesh(Model);
		Mesh->EmptyOverrideMaterials();
		Mesh->SetWorldScale3D(FVector::OneVector);
		Look = nullptr;
		return;
	}
	FString MeshPath;
	FVector Size;
	FLinearColor Colour;
	ShapeOf(KindId, MeshPath, Size, Colour);
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *MeshPath)) Mesh->SetStaticMesh(M);
	// (The basic shapes are 100 cm across.)
	Mesh->SetWorldScale3D(Size / 100.f);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		Look = UMaterialInstanceDynamic::Create(Base, this);
		Look->SetVectorParameterValue(TEXT("Color"), Colour);
		Mesh->SetMaterial(0, Look);
	}
}

void ADIKitItem::OnRep_Kind() { BuildShape(); }

void ADIKitItem::SetLying(bool bLying)
{
	if (!Mesh) return;
	if (bLying)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		// Its weight and what it is made of (Data/Kit/items.json mat), simulated everywhere (the engine steers the
		// others' copy onto the host's), unless it lies at rest.
		DIPhysics::FBody B;
		B.Kg = FMath::Max(0.5f, Mass());
		const DeadIronKit::ItemKind* K = Info();
		B.Material = K ? FName(UTF8_TO_TCHAR(K->Mat.c_str())) : FName(TEXT("steel"));
		B.bCCD = true;
		DIPhysics::MakeBody(Mesh, B);
		Mesh->SetSimulatePhysics(!bRest);
		// Knocks and water (Docs/Physics.md "Breakage", "Floating"): only while it is a body that moves.
		if (UDILooseFateSubsystem* Fate = UDILooseFateSubsystem::Get(this))
		{
			if (bRest) Fate->Unwatch(Mesh);
			else
			{
				FDILooseWhat What;
				What.Kit = KindId;
				What.Material = B.Material;
				What.Litres = K ? float(K->Capacity) : 0.f;
				Fate->Watch(Mesh, What);
			}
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

void ADIKitItem::OnRep_Place()
{
	SetLying(!HeldBy && !FitTo);
	FollowHost();
}

void ADIKitItem::OnRep_ReplicatedMovement()
{
	Super::OnRep_ReplicatedMovement();
	FollowHost();
}

void ADIKitItem::OnRep_AttachmentReplication()
{
	// (Let go of on the host: the movement may have come while it was still in the hands here.)
	Super::OnRep_AttachmentReplication();
	FollowHost();
}

void ADIKitItem::FollowHost()
{
	// Lying, on the others' machines: simulated, and Unreal's physics replication steers it onto the host's
	// (0.5.2: a thing put down hung in the air for a guest, because the guest didn't simulate it; now it does).
	// At rest (a shelf), it isn't simulated anywhere: put where the host has it.
	if (HasAuthority() || !Mesh || HeldBy || FitTo || GetAttachParentActor()) return;
	if (!bRest)
	{
		if (!Mesh->IsSimulatingPhysics()) Mesh->SetSimulatePhysics(true);
		return;
	}
	Mesh->SetSimulatePhysics(false);
	const FRepMovement& RM = GetReplicatedMovement();
	SetActorLocationAndRotation(FRepMovement::RebaseOntoLocalOrigin(RM.Location, this), RM.Rotation, false, nullptr, ETeleportType::TeleportPhysics);
}

void ADIKitItem::HostHold(APawn* Who)
{
	if (!HasAuthority() || !Who) return;
	FitTo = nullptr;
	FitSpot = NAME_None;
	HeldBy = Who;
	bRest = false;
	SetLying(false);
	AttachToActor(Who, FAttachmentTransformRules::KeepWorldTransform);
	SetActorRelativeLocation(CarryOffset(Mass()));
	SetActorRelativeRotation(FRotator::ZeroRotator);
	OnTaken(Who);
}

void ADIKitItem::HostDrop()
{
	if (!HasAuthority()) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	FitTo = nullptr;
	FitSpot = NAME_None;
	bRest = false;
	SetLying(true);
	OnLaid(GetActorTransform());
}

void ADIKitItem::HostLay(const FTransform& At)
{
	if (!HasAuthority()) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	FitTo = nullptr;
	FitSpot = NAME_None;
	SetActorTransform(At, false, nullptr, ETeleportType::TeleportPhysics);
	bRest = OnShelf();
	SetLying(true);
	// On a shelf's board it lies at rest where it was put, not simulated (0.10.0 and 0.11.0's gates: a can
	// laid on a rack's bottom board was 57 cm out in front of the rack half a second on and ended on the
	// floor, whatever its turn or place on the board). It is solid still, and taken again as ever. However
	// it comes to lie there (carried, delivered, loaded from a save), this is where that is decided.
	if (Mesh && bRest)
	{
		Mesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		Mesh->SetSimulatePhysics(false);
	}
	OnLaid(At);
}

void ADIKitItem::HostStandAt(const FVector& Foot, float Yaw)
{
	if (!HasAuthority() || !Mesh) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	FitTo = nullptr;
	FitSpot = NAME_None;
	bRest = true;
	SetLying(true);
	Mesh->SetSimulatePhysics(false);
	SetActorLocationAndRotation(Foot, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	// Its own box's bottom middle on the foot, a few millimetres clear of the floor.
	const FBox Box = GetComponentsBoundingBox();
	if (Box.IsValid) AddActorWorldOffset(FVector(Foot.X - Box.GetCenter().X, Foot.Y - Box.GetCenter().Y, Foot.Z + 0.3 - Box.Min.Z), false, nullptr, ETeleportType::TeleportPhysics);
}

bool ADIKitItem::OnShelf() const
{
	const UWorld* W = GetWorld();
	if (!W) return false;
	// What is just under it: a shed prop tagged DIShelf (the carry rule's FDICarryPlace::ShelfTag).
	static const FName ShelfTag(TEXT("DIShelf"));
	const FBox Box = GetComponentsBoundingBox();
	const FVector Mid = Box.GetCenter();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIKitOnShelf), false, this);
	return W->LineTraceSingleByChannel(Hit, Mid, FVector(Mid.X, Mid.Y, Box.Min.Z - 8.0), ECC_Visibility, Q) && Hit.GetActor() && Hit.GetActor()->ActorHasTag(ShelfTag);
}

bool ADIKitItem::AtRest() const { return Mesh && !HeldBy && !FitTo && !Mesh->IsSimulatingPhysics(); }

void ADIKitItem::HostFit(AActor* To, FName Spot, const FTransform& World)
{
	if (!HasAuthority() || !To) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	FitTo = To;
	FitSpot = Spot;
	bRest = false;
	SetLying(false);
	// (Fitted, it is solid to people again but moves with what it is on.)
	if (Mesh) Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	SetActorTransform(World, false, nullptr, ETeleportType::TeleportPhysics);
	AttachToActor(To, FAttachmentTransformRules::KeepWorldTransform);
	OnFitted(To, Spot);
}
