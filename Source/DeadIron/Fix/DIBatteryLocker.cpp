#include "Fix/DIBatteryLocker.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "Sim/Fix/Locker.h"
#include "Sim/Workshop/DoorSounds.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DISoundReach.h"
#include "Sound/SoundBase.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"

namespace DIBatteryLockerDetail
{
// A model's "Grip" socket (Tools/tools/ue_import_tools.py: Blender's origin, X its +x, Z its +z) in the mesh.
FTransform GripOf(const UStaticMesh* M)
{
	const UStaticMeshSocket* S = M ? M->FindSocket(TEXT("Grip")) : nullptr;
	return S ? FTransform(S->RelativeRotation, S->RelativeLocation) : FTransform::Identity;
}

// The component's transform (relative to her root) that puts its model's grip frame at Want, stretched by
// Stretch along the grip's own x, y and z (each model's frame lies along the mesh's axes, so the stretch is
// the mesh's own scale, its axes permuted).
FTransform ByGrip(const UStaticMesh* M, const FTransform& Want, const FVector& Stretch)
{
	const FTransform G = GripOf(M);
	FTransform C = G.Inverse() * Want;
	FVector MeshScale(1.0);
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector A = G.GetRotation().RotateVector(i == 0 ? FVector::XAxisVector : (i == 1 ? FVector::YAxisVector : FVector::ZAxisVector));
		const int32 K = FMath::Abs(A.X) >= FMath::Abs(A.Y) && FMath::Abs(A.X) >= FMath::Abs(A.Z) ? 0 : (FMath::Abs(A.Y) >= FMath::Abs(A.Z) ? 1 : 2);
		MeshScale[K] = Stretch[i];
	}
	C.SetScale3D(MeshScale);
	return C;
}

FVector ToUE(const DeadIronSim::V3& P) { return DITruckFrame::ToUnreal(P); }
} // namespace DIBatteryLockerDetail
using namespace DIBatteryLockerDetail;

UDIBatteryLocker::UDIBatteryLocker()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.f;
}

void UDIBatteryLocker::BeginPlay()
{
	Super::BeginPlay();
	// (Nothing to draw on a dedicated server.)
	if (GetNetMode() == NM_DedicatedServer) SetComponentTickEnabled(false);
}

UDIFixComponent* UDIBatteryLocker::Fix() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UDIFixComponent>() : nullptr;
}

UStaticMeshComponent* UDIBatteryLocker::Piece(const TCHAR* Asset, const TCHAR* Name)
{
	const FString Path = FString::Printf(TEXT("/Game/Tools/%s.%s"), Asset, Asset);
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!M)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("Battery locker: %s isn't imported (Tools/tools/ue_import_tools.py)"), Asset);
		return nullptr;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner(), Name);
	C->SetStaticMesh(M);
	C->SetMobility(EComponentMobility::Movable);
	// (Seen, not touched: the hands find the locker by its place, and the truck's own body is her collision.)
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetupAttachment(GetOwner()->GetRootComponent());
	C->RegisterComponent();
	return C;
}

bool UDIBatteryLocker::Build()
{
	// (Placed from her centre of mass, which her sim gives: not until she has one.)
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	if (!T || !T->Sim()) return false;
	bTried = true;
	if (!GetOwner() || !GetOwner()->GetRootComponent() || !Fix() || !Fix()->KindFix()) return false;
	Box = Piece(TEXT("SM_LockerBox"), TEXT("LockerBox"));
	Door = Piece(TEXT("SM_LockerDoor"), TEXT("LockerDoor"));
	Batteries = Piece(TEXT("SM_LockerBatteries"), TEXT("LockerBatteries"));
	ProbeRed = Piece(TEXT("SM_MeterProbeRed"), TEXT("MeterProbeRed"));
	ProbeBlack = Piece(TEXT("SM_MeterProbeBlack"), TEXT("MeterProbeBlack"));
	for (UStaticMeshComponent* P : {ProbeRed.Get(), ProbeBlack.Get()})
		if (P)
		{
			P->SetVisibility(false);
			P->SetCastShadow(false);
		}
	Place();
	return Box && Door && Batteries;
}

void UDIBatteryLocker::Place()
{
	using namespace DeadIronFix;
	const FDIKindFix* K = Fix()->KindFix();
	// Her works are in her design frame; her root is at her centre of mass (as every part of hers is placed:
	// Vehicle/DITruck). Without taking it off, 0.8.0 drew the locker floating above and behind her.
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	const DeadIronSim::V3 Com = T && T->Sim() ? T->Sim()->Kit().Com : DeadIronSim::V3();
	const LockerLayout L = LayoutOf(K->Works.LockerMin - Com, K->Works.LockerMax - Com);
	Side = L.Side;
	const FVector Out(L.Side, 0.0, 0.0), Up(0.0, 0.0, 1.0);
	const FTransform AtHinge(FRotationMatrix::MakeFromXZ(Out, Up).ToQuat(), ToUE(L.Hinge));
	const V3 Size = L.BoxMax - L.BoxMin;
	const FVector Stretch(Size.x / LockerModel::BoxX, Size.z / LockerModel::BoxZ, Size.y / LockerModel::BoxY);
	if (Box) Box->SetRelativeTransform(ByGrip(Box->GetStaticMesh(), AtHinge, Stretch));
	DoorShut = AtHinge;
	DoorScale = FVector(1.0, Stretch.Y, Stretch.Z);
	if (Batteries)
	{
		const FTransform AtFoot(FRotationMatrix::MakeFromXZ(Out, Up).ToQuat(), ToUE(L.PairFoot));
		FVector S(L.Scale);
		Batteries->SetRelativeTransform(ByGrip(Batteries->GetStaticMesh(), AtFoot, S));
		// (The pair's free posts are at one end of it: which way the importer laid its length is checked on
		// the model itself, and the pair turned end for end along her if they came out at the other.)
		if (const UStaticMeshSocket* P = Batteries->GetStaticMesh()->FindSocket(TEXT("Plus")))
		{
			const FTransform Rel = Batteries->GetRelativeTransform();
			const FVector Got = Rel.TransformPosition(P->RelativeLocation);
			if (FVector::Dist(Got, ToUE(L.Plus)) > 3.0)
			{
				S.Y = -S.Y;
				Batteries->SetRelativeTransform(ByGrip(Batteries->GetStaticMesh(), AtFoot, S));
			}
		}
	}
	Plus = ToUE(L.Plus);
	Minus = ToUE(L.Minus);
}

float UDIBatteryLocker::DoorDegrees() const { return float(DeadIronFix::DoorDegrees(Open)); }

bool UDIBatteryLocker::Drawn() const
{
	return Box && Door && Batteries && Box->IsVisible() && Door->IsVisible() && Batteries->IsVisible();
}

bool UDIBatteryLocker::ProbesShown() const { return ProbeRed && ProbeBlack && ProbeRed->IsVisible() && ProbeBlack->IsVisible(); }

double UDIBatteryLocker::OffFromWorks() const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	const UDIFixComponent* F = Fix();
	if (!Box || !Box->IsVisible() || !T || !T->Sim() || !F || !F->KindFix()) return -1.0;
	const FDIKindFix* K = F->KindFix();
	const DeadIronSim::V3 Mid = (K->Works.LockerMin + K->Works.LockerMax) * 0.5 - T->Sim()->Kit().Com;
	const FVector Want = T->GetActorTransform().TransformPosition(ToUE(Mid));
	return FVector::Dist(Box->Bounds.Origin, Want);
}

bool UDIBatteryLocker::PlusAt(FVector& Out) const
{
	if (!GetOwner() || !bBuilt) return false;
	Out = GetOwner()->GetActorTransform().TransformPosition(Plus);
	return true;
}

void UDIBatteryLocker::DoorSound(bool bSlam)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	int32& Last = bSlam ? LastSlam : LastCreak;
	Last = DeadIronWorkshop::NextDoorTake(Last, FMath::RandRange(0, DeadIronWorkshop::DoorTakes - 2));
	const FString Name = UTF8_TO_TCHAR(DeadIronWorkshop::DoorSoundName(bSlam, DeadIronWorkshop::EDoorVoice::Locker, Last).c_str());
	if (USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), Name))
	{
		S->Priority = FMath::Max(S->Priority, 3.f);
		DISoundReach::PlayAt(this, S, Door->Bounds.Origin, bSlam ? DeadIronSim::EReach::Tool : DeadIronSim::EReach::Hand, bSlam ? 0.8f : 0.65f,
							 FMath::FRandRange(0.96f, 1.04f));
	}
}

void UDIBatteryLocker::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bBuilt && !bTried) bBuilt = Build();
	if (!bBuilt) return;
	const UDIFixComponent* F = Fix();
	if (!F) return;
	// The door: toward her locker as her view says (the host's, replicated), swinging down and out.
	const bool bOpen = F->View().bLocker;
	const float Was = Open;
	Open = float(DeadIronFix::StepDoor(Open, bOpen, DeltaTime));
	// Its creak on the click, its slam when it gets shut (Sim/Workshop/DoorSounds.h: every door, 15 Dec 2026).
	if (Door && WantedWas >= 0 && WantedWas != int8(bOpen)) DoorSound(false);
	WantedWas = int8(bOpen);
	if (Door && DeadIronWorkshop::DoorSlams(Was, Open)) DoorSound(true);
	if (Door && (Open != Was || !bDoorPlaced))
	{
		const double A = FMath::DegreesToRadians(double(DoorDegrees()));
		// (The door's up tips out past level: its top goes out and down about the hinge line.)
		const FVector OutD(Side, 0.0, 0.0), UpD(0.0, 0.0, 1.0);
		const FVector X = OutD * FMath::Cos(A) - UpD * FMath::Sin(A);
		const FVector Z = UpD * FMath::Cos(A) + OutD * FMath::Sin(A);
		const FTransform Want(FRotationMatrix::MakeFromXZ(X, Z).ToQuat(), DoorShut.GetLocation());
		Door->SetRelativeTransform(ByGrip(Door->GetStaticMesh(), Want, DoorScale));
		bDoorPlaced = true;
	}
	// Her pair lifted out: the locker stands empty.
	if (Batteries && Batteries->IsVisible() == F->View().bBatteriesOut) Batteries->SetVisibility(!F->View().bBatteriesOut);
	// The probes on her terminals while this machine's player reads them (and her door's open).
	ProbedFor = FMath::Max(0.f, ProbedFor - DeltaTime);
	const bool bProbes = (ProbedFor > 0.f || (ProbedFrame > 0 && GFrameCounter - ProbedFrame <= 1)) && Open > 0.9f;
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* P = i == 0 ? ProbeRed.Get() : ProbeBlack.Get();
		if (!P) continue;
		if (P->IsVisible() != bProbes) P->SetVisibility(bProbes);
		if (!bProbes) continue;
		// Held from outside the door: up and out from the post, leaning a little apart.
		const FVector Post = i == 0 ? Plus : Minus;
		const FVector Lean = (FVector(Side * 0.55, (i == 0 ? 0.15 : -0.15), 0.82)).GetSafeNormal();
		const FTransform Want(FRotationMatrix::MakeFromXZ(Lean, FVector(0, 0, 1)).ToQuat(), Post);
		P->SetRelativeTransform(ByGrip(P->GetStaticMesh(), Want, FVector::OneVector));
	}
}
