#include "Kit/DIKitItem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitTable.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ADIKitItem::ADIKitItem()
{
	bReplicates = true;
	SetReplicatingMovement(true);
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
	Mesh->SetSimulatePhysics(false);
	Mesh->BodyInstance.bUseCCD = true;
	Mesh->SetCastShadow(true);
}

void ADIKitItem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIKitItem, KindId);
	DOREPLIFETIME(ADIKitItem, ItemAmount);
	DOREPLIFETIME(ADIKitItem, HeldBy);
	DOREPLIFETIME(ADIKitItem, FitTo);
	DOREPLIFETIME(ADIKitItem, FitSpot);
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
	if (I) I->HostInit(Kind, Amount < 0.f ? float(K->Capacity) : Amount);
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
	else if (K == TEXT("water")) { OutMesh = Cyl; OutSize = FVector(24.f, 24.f, 36.f); OutColour = FLinearColor(0.25f, 0.35f, 0.45f); }
	else if (K == TEXT("engineOil")) { OutSize = FVector(20.f, 11.f, 28.f); OutColour = FLinearColor(0.75f, 0.6f, 0.08f); }
	else if (K == TEXT("booster")) { OutSize = FVector(32.f, 22.f, 30.f); OutColour = FLinearColor(0.85f, 0.65f, 0.05f); }
	else if (K == TEXT("batteries")) { OutSize = FVector(52.f, 50.f, 24.f); OutColour = FLinearColor(0.03f, 0.03f, 0.03f); }
	else if (K == TEXT("multimeter")) { OutSize = FVector(8.f, 4.f, 15.f); OutColour = FLinearColor(0.9f, 0.7f, 0.05f); }
	else if (K == TEXT("oilcan")) { OutMesh = Cyl; OutSize = FVector(7.f, 7.f, 20.f); OutColour = FLinearColor(0.6f, 0.08f, 0.05f); }
	else if (K == TEXT("dispersant")) { OutMesh = Cyl; OutSize = FVector(6.5f, 6.5f, 21.f); OutColour = FLinearColor(0.1f, 0.3f, 0.6f); }
	else if (K == TEXT("pump")) { OutSize = FVector(28.f, 14.f, 9.f); OutColour = FLinearColor(0.05f, 0.05f, 0.05f); }
	else if (K == TEXT("torch")) { OutMesh = Cyl; OutSize = FVector(4.f, 4.f, 20.f); OutColour = FLinearColor(0.2f, 0.2f, 0.22f); }
	else if (K == TEXT("spanner")) { OutMesh = Cyl; OutSize = FVector(4.5f, 4.5f, 52.f); OutColour = FLinearColor(0.6f, 0.04f, 0.03f); }
	else if (K == TEXT("screwdriver")) { OutMesh = Cyl; OutSize = FVector(2.5f, 2.5f, 22.f); OutColour = FLinearColor(0.6f, 0.1f, 0.05f); }
	else if (K == TEXT("jack")) { OutSize = FVector(30.f, 14.f, 20.f); OutColour = FLinearColor(0.6f, 0.05f, 0.03f); }
	else if (K == TEXT("blaster") || K == TEXT("primerGun") || K == TEXT("sprayGun")) { OutSize = FVector(6.f, 16.f, 18.f); OutColour = FLinearColor(0.15f, 0.25f, 0.4f); }
	else if (K == TEXT("filler")) { OutMesh = Cyl; OutSize = FVector(11.f, 11.f, 9.f); OutColour = FLinearColor(0.8f, 0.78f, 0.7f); }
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
	// own eyes a tool is held low and right, pointing ahead and a touch in; the big ones hang at your side.
	const FString K = Kind.ToString();
	if (!bFirstPerson)
	{
		if (K == TEXT("jack") || K == TEXT("pump") || K == TEXT("ram") || K == TEXT("booster") || K == TEXT("batteries")) return FTransform(FRotator(0.f, 0.f, 0.f), FVector(15.f, 32.f, -40.f));
		return FTransform(FRotator(-20.f, 0.f, 0.f), FVector(30.f, 30.f, 0.f));
	}
	// (The torque wrench held by its handle, pointing ahead and a touch in, its panel tipped toward your
	// eye so its LCD can be read: Tools/tools, Docs/Workshop.md "Torque".)
	if (K == TEXT("spanner")) return FTransform(FRotator(4.f, -12.f, -25.f), FVector(26.f, 16.f, -19.f));
	if (K == TEXT("screwdriver")) return FTransform(FRotator(8.f, -12.f, 0.f), FVector(36.f, 16.f, -16.f));
	if (K == TEXT("multimeter")) return FTransform(FRotator(55.f, -10.f, 0.f), FVector(32.f, 10.f, -19.f));
	if (K == TEXT("oilcan")) return FTransform(FRotator(0.f, -10.f, 0.f), FVector(36.f, 17.f, -15.f));
	if (K == TEXT("filler")) return FTransform(FRotator(-25.f, -10.f, 0.f), FVector(38.f, 16.f, -18.f));
	// (The body hammer up and ready, its face ahead; the ram carried like the pump.)
	if (K == TEXT("hammer")) return FTransform(FRotator(15.f, -14.f, 0.f), FVector(38.f, 18.f, -16.f));
	if (K == TEXT("ram")) return FTransform(FRotator(-10.f, -15.f, 0.f), FVector(50.f, 22.f, -26.f));
	// (The big ones carried in front, low and right, where you can see them: 0.2.0's hung 80 cm under the
	// eye, out of sight. A 90 degree view shows down to about 30 degrees under its middle.)
	if (K == TEXT("jack")) return FTransform(FRotator(-12.f, -18.f, 0.f), FVector(62.f, 24.f, -30.f));
	// (The shovel held by the middle of its shaft at your right side, its blade ahead and down.)
	if (K == TEXT("shovel")) return FTransform(FRotator(-28.f, -14.f, 0.f), FVector(40.f, 28.f, -38.f));
	if (K == TEXT("pump")) return FTransform(FRotator(-10.f, -15.f, 0.f), FVector(48.f, 20.f, -24.f));
	// (The supplies and equipment modelled 2026-11-30: the booster by its handle and the pair of batteries
	// by their rope handles carried low ahead, like the jack; the plate by an edge; the torch shining ahead.)
	if (K == TEXT("booster")) return FTransform(FRotator(0.f, -15.f, 0.f), FVector(55.f, 24.f, -34.f));
	if (K == TEXT("batteries")) return FTransform(FRotator(0.f, -10.f, 0.f), FVector(70.f, 18.f, -40.f));
	if (K == TEXT("plate")) return FTransform(FRotator(-15.f, -20.f, 70.f), FVector(32.f, 18.f, -20.f));
	if (K == TEXT("torch")) return FTransform(FRotator(-4.f, -8.f, 0.f), FVector(34.f, 16.f, -17.f));
	if (K == TEXT("dispersant")) return FTransform(FRotator(0.f, -10.f, 0.f), FVector(36.f, 17.f, -15.f));
	if (K == TEXT("blaster") || K == TEXT("primerGun") || K == TEXT("sprayGun")) return FTransform(FRotator(0.f, -6.f, 0.f), FVector(34.f, 18.f, -22.f));
	return FTransform(FRotator(-10.f, 0.f, 10.f), FVector(45.f, 20.f, -22.f));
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
		// (Only the host simulates; the others are put where it says, FollowHost.)
		Mesh->SetSimulatePhysics(HasAuthority());
		if (HasAuthority()) Mesh->SetMassOverrideInKg(NAME_None, FMath::Max(0.5f, Mass()), true);
	}
	else
	{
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
	// Lying, on the others' machines: where the host's physics has it (as ADILoosePart::FollowHost: the
	// engine only steers a body the client simulates too, so a thing put down hung in the air for a guest).
	if (HasAuthority() || !Mesh || HeldBy || FitTo || GetAttachParentActor()) return;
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
	SetLying(true);
	OnLaid(At);
}

void ADIKitItem::HostFit(AActor* To, FName Spot, const FTransform& World)
{
	if (!HasAuthority() || !To) return;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	HeldBy = nullptr;
	FitTo = To;
	FitSpot = Spot;
	SetLying(false);
	// (Fitted, it is solid to people again but moves with what it is on.)
	if (Mesh) Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	SetActorTransform(World, false, nullptr, ETeleportType::TeleportPhysics);
	AttachToActor(To, FAttachmentTransformRules::KeepWorldTransform);
	OnFitted(To, Spot);
}
