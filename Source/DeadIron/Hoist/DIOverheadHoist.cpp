#include "Hoist/DIOverheadHoist.h"
#include "Game/DISoundBank.h"

#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Hoist/DIHoistRemote.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Recovery/DIRecoverySound.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DISoundReach.h"
#include "TimerManager.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIHoist, Log, All);

namespace DIOverheadHoistDetail
{
using DeadIronHoist::ERig;
using DeadIronSim::V3;
constexpr double G = 9.81;
// The models' numbers (Tools/shed/make_shed_models.py): the chain's falls either side of the middle, a
// link's pitch (m).
constexpr double Fall = 0.06;
constexpr double LinkPitch = 0.034;
// A dropped remote stops the hoist: its buttons count only while it keeps saying so.
constexpr double InputHold = 0.35;

FString Std(const DeadIronHoist::ERig R) { return UTF8_TO_TCHAR(DeadIronHoist::RigName(R)); }

bool EyeOf(FName Kind, FName Part, const FTransform& T, FVector& Out)
{
	const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(Kind, Part);
	if (!P || !P->bEye) return false;
	Out = T.TransformPosition(DIPartShapes::ToMesh(Kind, P->Eye));
	return true;
}

// Her bumpers' and frame's eyes in the world (Unreal), from her drawn frame: the same on every machine.
void RigPointsWorld(const ADITruck* T, ERig R, TArray<FVector>& Out)
{
	Out.Reset();
	const DeadIronSim::TruckSim* Sim = T ? T->Sim() : nullptr;
	if (!Sim) return;
	const FTransform F = T->DesignFrame();
	for (const V3& P : DeadIronHoist::RigPoints(Sim->Spec(), R)) Out.Add(F.TransformPosition(DITruckFrame::ToUnreal(P)));
}

// Her front bumper is off her (taken off in the workshop): no bridle there.
bool FrontBumperOff(const ADITruck* T)
{
	const UDITeardownComponent* TD = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	static const FName Bumper(TEXT("bumper"));
	return TD && TD->IsGone(Bumper);
}

// Her bumpers' middles in the world (Unreal), from her drawn frame.
FVector BumperWorld(const ADITruck* T, bool bFront)
{
	return T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(DeadIronHoist::BumperMiddle(T->Sim()->Spec(), bFront)));
}

// Sim/Hoist's reach, for points in the world (Unreal cm).
bool InReachW(const FVector& Point, const FVector& Hook, const DeadIronHoist::Reach& R)
{
	return DeadIronHoist::InReach(DITruckFrame::FromUnreal(Point), DITruckFrame::FromUnreal(Hook), R);
}
double MissW(const FVector& Point, const FVector& Hook, const DeadIronHoist::Reach& R)
{
	return DeadIronHoist::ReachMiss(DITruckFrame::FromUnreal(Point), DITruckFrame::FromUnreal(Hook), R) * 100.0;
}

// Sim/Hoist's RigNear, worked out from her drawn frame so a client's prompt says what the host will do.
ERig RigNearDrawn(const ADITruck* T, const FVector& Hook)
{
	const DeadIronSim::TruckSim* Sim = T ? T->Sim() : nullptr;
	if (!Sim) return ERig::None;
	const DeadIronSim::VehicleSpec& S = Sim->Spec();
	const FTransform F = T->DesignFrame();
	const DeadIronHoist::Reach R = DeadIronHoist::BumperReach();
	const FVector Fb = BumperWorld(T, true), Bb = BumperWorld(T, false);
	const bool bF = !FrontBumperOff(T) && InReachW(Fb, Hook, R), bB = InReachW(Bb, Hook, R);
	if (bF && (!bB || FVector::Dist2D(Fb, Hook) <= FVector::Dist2D(Bb, Hook))) return ERig::Front;
	if (bB) return ERig::Rear;
	const double Front = FMath::Min(S.Body.RubEnds0, S.Body.RubEnds1), Back = FMath::Max(S.Body.RubEnds0, S.Body.RubEnds1);
	double Top = S.Body.RubY;
	for (const V3& P : S.Body.Points) Top = FMath::Max(Top, P.y);
	const FVector Roof = F.TransformPosition(DITruckFrame::ToUnreal(V3(0, Top, 0.5 * (Front + Back))));
	const FVector Com = F.TransformPosition(DITruckFrame::ToUnreal(S.Com));
	const double Above = Hook.Z - Roof.Z;
	if (FVector::Dist2D(Hook, Com) <= 120.0 && Above >= 10.0 && Above <= 260.0) return ERig::Whole;
	return ERig::None;
}
} // namespace DIOverheadHoistDetail
using namespace DIOverheadHoistDetail;

ADIOverheadHoist::ADIOverheadHoist()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(30.f);
	PrimaryActorTick.bCanEverTick = true;
	// (After the trucks' tick, so the legs are drawn to where she is this frame.)
	PrimaryActorTick.TickGroup = TG_PostPhysics;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Trolley = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Trolley"));
	Trolley->SetupAttachment(Root);
	BridgeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bridge"));
	BridgeMesh->SetupAttachment(Root);
	Block = CreateDefaultSubobject<USceneComponent>(TEXT("Block"));
	Block->SetupAttachment(Root);
	BlockMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BlockMesh"));
	BlockMesh->SetupAttachment(Block);
	Hook = CreateDefaultSubobject<USceneComponent>(TEXT("Hook"));
	Hook->SetupAttachment(Block);
	Links = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Links"));
	Links->SetupAttachment(Root);
	for (UPrimitiveComponent* C : {(UPrimitiveComponent*)Trolley, (UPrimitiveComponent*)BridgeMesh, (UPrimitiveComponent*)BlockMesh, (UPrimitiveComponent*)Links})
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetMobility(EComponentMobility::Movable);
	}
	Links->SetCastShadow(true);
}

void ADIOverheadHoist::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIOverheadHoist, West);
	DOREPLIFETIME(ADIOverheadHoist, East);
	DOREPLIFETIME(ADIOverheadHoist, ChainMost);
	DOREPLIFETIME(ADIOverheadHoist, BridgeLo);
	DOREPLIFETIME(ADIOverheadHoist, BridgeHi);
	DOREPLIFETIME(ADIOverheadHoist, Snap);
	DOREPLIFETIME(ADIOverheadHoist, RigTruck);
	DOREPLIFETIME(ADIOverheadHoist, RigKindNum);
	DOREPLIFETIME(ADIOverheadHoist, HungPart);
	DOREPLIFETIME(ADIOverheadHoist, RemoteActor);
}

UStaticMesh* ADIOverheadHoist::Model(const TCHAR* Id)
{
	// The shed's own models, imported by Tools/shed/ue_shed.py as /Game/Shed/Props/<id>/SM_<id>.
	const FString Path = FString::Printf(TEXT("/Game/Shed/Props/%s/SM_%s.SM_%s"), Id, Id, Id);
	return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
}

FTransform ADIOverheadHoist::ModelFix(const UStaticMesh* TrolleyMesh)
{
	if (!TrolleyMesh) return FTransform::Identity;
	// The trolley's model (its own frame: x along the runway, the lifting motor at +x, reaching further
	// than the gearbox at -x; y up, the chain bag hanging far below; z across, the travel motor at +z
	// reaching further than the panel at -z), as the importer laid it: find which of the mesh's axes each
	// went to, and turn them back.
	const FBox B = TrolleyMesh->GetBoundingBox();
	const FVector Lo = B.Min, Hi = B.Max, Ext = Hi - Lo;
	int32 Up = 0;
	for (int32 k = 1; k < 3; k++)
		if (Ext[k] > Ext[Up]) Up = k;
	int32 A = (Up + 1) % 3, C = (Up + 2) % 3;
	if (Ext[C] > Ext[A]) Swap(A, C);
	auto Dir = [&](int32 k) {
		FVector V = FVector::ZeroVector;
		V[k] = FMath::Abs(Hi[k]) >= FMath::Abs(Lo[k]) ? 1.0 : -1.0;
		return V;
	};
	const FVector X = Dir(A), Y = Dir(C);
	FVector Z = FVector::ZeroVector;
	// (Up: the chain bag hangs far below the origin, the trolley a little above.)
	Z[Up] = FMath::Abs(Lo[Up]) > FMath::Abs(Hi[Up]) ? 1.0 : -1.0;
	// Row k is where mesh axis k goes: mesh vector v ends at (v.X, v.Y, v.Z) in the hoist's frame.
	const FMatrix M(FPlane(X.X, Y.X, Z.X, 0), FPlane(X.Y, Y.Y, Z.Y, 0), FPlane(X.Z, Y.Z, Z.Z, 0), FPlane(0, 0, 0, 1));
	return FTransform(M);
}

void ADIOverheadHoist::BeginPlay()
{
	Super::BeginPlay();
	BuildLook();
	OnRep_Setup();
	// A shed upgrade (Docs/Upgrades.md): hidden, and not worked, until the team buys it.
	// (A truck's crane is hers: ADITruckCrane.)
	if (!IsCrane())
		if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this)) U->Adopt(this, TEXT("overhead_hoist"));
	if (HasAuthority())
		if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this)) T->AddPulls(this);
	if (GetNetMode() != NM_DedicatedServer)
	{
		Hum = UDIRecoverySound::NewWinch(this);
		HumPlayer = UGameplayStatics::SpawnSoundAttached(Hum, Trolley, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, false, 1.f, 1.f, 0.f,
			UDIRecoverySound::Outdoors(), nullptr, false);
		// The recorded layers over it (the person, 3 Dec 2026: "hoist sound improvement"), on the trolley.
		// (A truck's crane keeps the hum alone: its hydraulics are not a chain hoist.)
		if (!IsCrane())
		{
			auto Voice = [this](const TCHAR* Name) -> UAudioComponent* {
				USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), Name);
				if (!S || !Trolley) return nullptr;
				UAudioComponent* A = NewObject<UAudioComponent>(this);
				A->bAutoActivate = false;
				A->SetupAttachment(Trolley);
				A->SetSound(S);
				DISoundReach::Apply(A, DeadIronSim::EReach::Loud);
				A->RegisterComponent();
				return A;
			};
			LiftVoice = Voice(TEXT("hoist_lift_0"));
			TravelVoice = Voice(TEXT("hoist_travel_0"));
			if (!LiftVoice || !TravelVoice) { UE_LOG(LogDIHoist, Warning, TEXT("[DeadIron] hoist: its recorded sounds aren't imported (run Tools/ue_build_workshop.py)")); }
		}
	}
}

void ADIOverheadHoist::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this)) T->RemovePulls(this);
	Super::EndPlay(Reason);
}

void ADIOverheadHoist::BuildLook()
{
	if (bBuilt) return;
	bBuilt = true;
	UStaticMesh* T = Model(TEXT("hoist_trolley"));
	UStaticMesh* H = Model(TEXT("hoist_hook"));
	UStaticMesh* L = Model(TEXT("hoist_link"));
	Fix = ModelFix(T);
	if (T && H && L)
	{
		Trolley->SetStaticMesh(T);
		BlockMesh->SetStaticMesh(H);
		Links->SetStaticMesh(L);
		BlockMesh->SetRelativeTransform(Fix);
	}
	else
	{
		// The models aren't imported (Tools/shed/ue_shed.py not run): grey stand-ins, which the packaged
		// game's placeholder check (-DIPropCheck) fails, so it can't ship like this.
		UE_LOG(LogDIHoist, Warning, TEXT("[DeadIron] hoist: its models aren't in /Game/Shed/Props (run Tools/shed/ue_shed.py): drawn as boxes"));
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Trolley->SetStaticMesh(Cube);
		BlockMesh->SetStaticMesh(Cube);
		Links->SetStaticMesh(Cube);
		BlockMesh->SetRelativeTransform(FTransform(FQuat::Identity, FVector(0, 0, -15), FVector(0.2, 0.14, 0.3)));
		Fix = FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.01));
	}
	Hook->SetRelativeLocation(FVector(0, 0, -Sp.HookBelow * 100.0));
	// The bridge (a beam with its end carriages, on the shed's wall rails): only a shed hoist set up with
	// bridge travel draws one (OnRep_Setup shows it); a truck's crane never.
	if (!IsCrane())
	{
		UStaticMesh* B = Model(TEXT("hoist_bridge"));
		if (!B && T)
		{
			UE_LOG(LogDIHoist, Warning, TEXT("[DeadIron] hoist: its bridge model isn't in /Game/Shed/Props (run Tools/shed/ue_shed.py)"));
		}
		BridgeMesh->SetStaticMesh(B);
	}
	BridgeMesh->SetVisibility(false);
}

void ADIOverheadHoist::HostSetup(const FVector& InWest, const FVector& InEast, float FloorZ, float InBridgeLo, float InBridgeHi)
{
	if (!HasAuthority()) return;
	West = InWest;
	East = InEast;
	BridgeLo = FMath::Min(0.f, InBridgeLo);
	BridgeHi = FMath::Max(0.f, InBridgeHi);
	// The hook's lowest: a hand's breadth over the floor.
	ChainMost = FMath::Max(50.f, float(InWest.Z - FloorZ) - float((Sp.BodyDrop + Sp.HookBelow) * 100.0) - 15.f);
	OnRep_Setup();
	St.X = 0.5 * double(Length) / 100.0;
	St.Chain = FMath::Min(1.2, Sp.ChainMax);
	St.Z = 0.0;
	SpawnRemote();
}

void ADIOverheadHoist::OnRep_Setup()
{
	FVector D = East - West;
	D.Z = 0;
	Length = float(D.Size());
	SetActorLocationAndRotation(West, FRotator(0.f, float(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))), 0.f));
	Sp.RailMin = 0.0;
	Sp.RailMax = double(Length) / 100.0;
	Sp.ChainMax = double(ChainMost) / 100.0;
	Sp.BridgeMin = double(BridgeLo) / 100.0;
	Sp.BridgeMax = double(BridgeHi) / 100.0;
	if (BridgeMesh) BridgeMesh->SetVisibility(HasBridge() && BridgeMesh->GetStaticMesh() != nullptr);
	Place();
}

FVector ADIOverheadHoist::RailDir() const { return GetActorForwardVector(); }

FVector ADIOverheadHoist::BridgeDir() const { return GetActorRightVector(); }

FVector ADIOverheadHoist::LocalToWorld(const V3& L) const { return GetActorTransform().TransformPosition(FVector(L.x, L.z, L.y) * 100.0); }

FVector ADIOverheadHoist::HookWorld() const
{
	DeadIronHoist::State S;
	S.X = Snap.X / 100.0;
	S.Z = Snap.Z / 100.0;
	S.Chain = Snap.Chain / 100.0;
	S.Swing = Snap.Swing;
	S.SwingZ = Snap.SwingZ;
	return LocalToWorld(DeadIronHoist::HookLocal(Sp, S));
}

FVector ADIOverheadHoist::HookComponentWorld() const { return Hook ? Hook->GetComponentLocation() : HookWorld(); }

float ADIOverheadHoist::LoadKg() const
{
	if (!HasAuthority()) return Snap.Kg;
	return float(RigTension / G) + (HungPart ? HungPart->Mass() : 0.f);
}

void ADIOverheadHoist::SpawnRemote()
{
	if (!HasAuthority() || RemoteActor) return;
	// Its cradle: the shed prop tagged DIHoistCradle nearest the runway.
	AActor* Cradle = nullptr;
	double Best = 3000.0 * 3000.0;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		if (It->ActorHasTag(TEXT("DIHoistCradle")))
		{
			const double D = FVector::DistSquared(It->GetActorLocation(), West);
			if (D < Best)
			{
				Best = D;
				Cradle = *It;
			}
		}
	FTransform At(FRotator::ZeroRotator, West + FVector(0, 0, -300));
	if (Cradle) At = ADIHoistRemote::RestOn(Cradle);
	else { UE_LOG(LogDIHoist, Warning, TEXT("[DeadIron] hoist: no cradle (DIHoistCradle) in the shed: its remote hangs under the runway")); }
	ADIKitItem* I = ADIKitItem::SpawnKind(GetWorld(), ADIHoistRemote::KindId, At);
	ADIHoistRemote* R = Cast<ADIHoistRemote>(I);
	if (!R)
	{
		UE_LOG(LogDIHoist, Warning, TEXT("[DeadIron] hoist: couldn't make its remote (Data/Kit/items.json hoistRemote)"));
		if (I) I->Destroy();
		return;
	}
	R->HostPair(this, Cradle);
	if (Cradle) R->HostStow();
	RemoteActor = R;
}

void ADIOverheadHoist::HostControl(int8 Travel, int8 Lift, int8 Turn)
{
	if (!HasAuthority()) return;
	In.Travel = FMath::Clamp<int32>(Travel, -1, 1);
	In.Lift = FMath::Clamp<int32>(Lift, -1, 1);
	In.Bridge = HasBridge() ? FMath::Clamp<int32>(Turn, -1, 1) : 0;
	InputAge = 0.0;
}

void ADIOverheadHoist::HostLetGo()
{
	if (!HasAuthority()) return;
	if (HungPart)
	{
		HungPart->HostDrop();
		HungPart = nullptr;
	}
	RigTruck = nullptr;
	RigKindNum = 0;
	SimRig = DeadIronHoist::Rig();
	RigTension = RigTensionNow = 0.0;
	bTensionFresh = false;
}

void ADIOverheadHoist::AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out)
{
	if (!Truck || Truck != RigTruck || SimRig.Kind == ERig::None || !Truck->Sim()) return;
	// The hook where the hoist has it now, in the sim's frame; its speed from the trolley and chain.
	// (Physics thread with Chaos bodies: her transform as PrepareStep kept it.)
	const V3 L = DeadIronHoist::HookLocal(Sp, St);
	const FVector HookW = StepXf.TransformPosition(FVector(L.x, L.z, L.y) * 100.0);
	const V3 V = DeadIronHoist::HookVelLocal(St);
	const FVector VelW = StepXf.TransformVectorNoScale(FVector(V.x, V.z, V.y));
	const double T = DeadIronHoist::RigForces(Sp, *Truck->Sim(), S, SimRig, DITruckFrame::FromUnreal(HookW), V3(VelW.X, VelW.Z, VelW.Y), Out);
	RigTensionNow = FMath::Max(RigTensionNow, T);
	bTensionFresh = true;
}

void ADIOverheadHoist::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority())
	{
		InputAge += DeltaSeconds;
		if (InputAge > InputHold) In = DeadIronHoist::Input();
		// The legs' pull as the truck's last 60 Hz step had it. Above 60 fps some frames have no truck step:
		// those keep the last one (a 0 there read as nothing on the hook: 0.4.0's packaged hoist check).
		if (bTensionFresh || !RigTruck)
		{
			RigTension = RigTruck ? RigTensionNow : 0.0;
			RigTensionNow = 0.0;
			bTensionFresh = false;
		}
		if (RigTruck && (!IsValid(RigTruck) || !RigTruck->Sim())) HostLetGo();
		if (HungPart && (!IsValid(HungPart) || HungPart->Hook() != this)) HungPart = nullptr;
		St.LoadN = RigTension + (HungPart ? HungPart->Mass() * G : 0.0);
		DeadIronHoist::Step(Sp, St, In, DeltaSeconds, RigKind() == ERig::None);
		if (RigTruck && DeadIronHoist::TearsOff(Sp, RigTension))
		{
			UE_LOG(LogDIHoist, Display, TEXT("[DeadIron] hoist: the rig came off %s (%.0f kN)"), *RigTruck->GetName(), RigTension / 1000.0);
			HostLetGo();
		}
		Snap.X = float(St.X * 100.0);
		Snap.Z = float(St.Z * 100.0);
		Snap.Chain = float(St.Chain * 100.0);
		Snap.Swing = float(St.Swing);
		Snap.SwingZ = float(St.SwingZ);
		Snap.Kg = FMath::RoundToFloat(LoadKg() / 10.f) * 10.f;
		uint8 F = 0;
		if (FMath::Abs(St.Vx) > 0.005 || FMath::Abs(St.Vz) > 0.005) F |= 1;
		if (St.Vc < -0.002) F |= 2;
		if (St.Vc > 0.002) F |= 4;
		if (St.Overloaded) F |= 8;
		if (St.AtTop || St.AtBottom || St.AtEnd) F |= 16;
		Snap.Flags = F;
	}
	Place();
	if (GetNetMode() != NM_DedicatedServer) Sounds();
}

void ADIOverheadHoist::OnRep_Snap() {}

void ADIOverheadHoist::Place()
{
	if (!Trolley || !Block) return;
	DeadIronHoist::State S;
	S.X = Snap.X / 100.0;
	S.Z = Snap.Z / 100.0;
	S.Chain = Snap.Chain / 100.0;
	S.Swing = RigKind() == ERig::None ? Snap.Swing : 0.0;
	S.SwingZ = RigKind() == ERig::None ? Snap.SwingZ : 0.0;
	Trolley->SetRelativeTransform(Fix * FTransform(FVector(Snap.X, Snap.Z, 0)));
	// (The bridge's model has its origin on the beam's underside at its middle, between the trolley's stops.)
	if (BridgeMesh && BridgeMesh->IsVisible()) BridgeMesh->SetRelativeTransform(Fix * FTransform(FVector(Length * 0.5f, Snap.Z, 0)));
	const V3 End = DeadIronHoist::ChainEndLocal(Sp, S);
	Block->SetRelativeLocationAndRotation(FVector(End.x, End.z, End.y) * 100.0, FQuat(FVector::XAxisVector, S.SwingZ) * FQuat(FVector::YAxisVector, -S.Swing));
	DrawLinks();
}

void ADIOverheadHoist::DrawLinks()
{
	if (!Links || !Links->GetStaticMesh()) return;
	// The two falls from the body down to the block, and a rig's legs from the hook to her eyes.
	const FTransform ActorT = GetActorTransform();
	TArray<TPair<FVector, FVector>> Runs;
	const FVector BodyL(Snap.X, Snap.Z, -Sp.BodyDrop * 100.0);
	const FTransform BlockRel = Block->GetRelativeTransform();
	for (double s : {-1.0, 1.0})
		Runs.Add({BodyL + FVector(s * Fall * 100.0, 0, 0), BlockRel.TransformPosition(FVector(s * Fall * 100.0, 0, 0))});
	TArray<FVector> Eyes;
	if (RigTruck) RigPointsWorld(RigTruck, RigKind(), Eyes);
	const FVector HookL = ActorT.InverseTransformPosition(Hook->GetComponentLocation());
	// (A part on the hook hangs on a short sling from the hook to its eye.)
	FVector PartEye;
	if (HungPart && EyeOf(HungPart->Kind(), HungPart->Part(), HungPart->GetActorTransform(), PartEye)) Eyes.Add(PartEye);
	for (const FVector& E : Eyes)
		if (FVector::Dist(E, Hook->GetComponentLocation()) > 4.0) Runs.Add({HookL, ActorT.InverseTransformPosition(E)});
	// (Only redrawn when something moved.)
	uint32 H = 0;
	for (const TPair<FVector, FVector>& R : Runs) H = HashCombine(H, HashCombine(GetTypeHash(R.Key.GridSnap(0.2)), GetTypeHash(R.Value.GridSnap(0.2))));
	if (H == DrawnHash && Links->GetInstanceCount() > 0) return;
	DrawnHash = H;
	TArray<FTransform> All;
	for (const TPair<FVector, FVector>& R : Runs)
	{
		const FVector D = R.Value - R.Key;
		const double Len = D.Size();
		if (Len < 1.0) continue;
		const FVector Dir = D / Len;
		const FQuat Along = FQuat::FindBetweenNormals(FVector::UpVector, Dir);
		const int32 N = FMath::Min(400, int32(Len / (LinkPitch * 100.0)));
		for (int32 k = 0; k < N; k++)
		{
			const FQuat Turn = (k & 1) ? FQuat(Dir, HALF_PI) : FQuat::Identity;
			All.Add(Fix * FTransform(Turn * Along, R.Key + Dir * (LinkPitch * 100.0 * (k + 0.5))));
		}
	}
	Links->ClearInstances();
	Links->AddInstances(All, false, false, false);
}

FDIHoistOffer ADIOverheadHoist::Offer() const
{
	FDIHoistOffer O;
	const FVector HookW = Hook ? Hook->GetComponentLocation() : HookWorld();
	const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this);
	if (HungPart)
	{
		// On the hook: lowered onto its place in a truck, or let down where it is.
		FString Why;
		if (W)
			for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
			{
				UDITeardownComponent* T = WT.Get();
				// (Where its eye is now, hung on the sling, against where it would be in its place.)
				FVector Eye, Now;
				if (!T || !EyeOf(HungPart->Kind(), HungPart->Part(), T->PlaceTransform(HungPart->Part()), Eye) ||
					!EyeOf(HungPart->Kind(), HungPart->Part(), HungPart->GetActorTransform(), Now) || FVector::Dist(Eye, Now) > FitReach)
					continue;
				const FString R = T->FitRefusal(HungPart->Kind(), HungPart->Part());
				if (R.IsEmpty())
				{
					O.What = FDIHoistOffer::EWhat::FitPart;
					O.Teardown = T;
					O.Loose = HungPart;
					O.Text = FString::Printf(TEXT("lower the %s into her"), *HungPart->Label());
					return O;
				}
				Why = R;
			}
		O.What = FDIHoistOffer::EWhat::LowerPart;
		O.Loose = HungPart;
		O.Text = FString::Printf(TEXT("let the %s down here%s"), *HungPart->Label(), Why.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("   (%s)"), *Why));
		return O;
	}
	if (RigTruck)
	{
		O.Truck = RigTruck;
		O.Rig = RigKind();
		// (Let her down first: unhooked with her weight on it, she'd drop.)
		const DeadIronSim::TruckSim* Sim = RigTruck->Sim();
		const double Weight = Sim ? Sim->Spec().Mass * G : 1e9;
		if (HasAuthority() && RigTension > 0.05 * Weight)
		{
			O.What = FDIHoistOffer::EWhat::Nothing;
			O.Text = TEXT("let her down before you unhook her");
			return O;
		}
		O.What = FDIHoistOffer::EWhat::Unrig;
		O.Text = FString::Printf(TEXT("unhook %s"), *Std(RigKind()));
		return O;
	}
	// Nothing in reach yet: the nearest it could take, to say how to bring the hook to it.
	double Nearest = 400.0;
	auto Near = [&](const FVector& At, const DeadIronHoist::Reach& R, const FString& What) {
		const double M = MissW(At, HookW, R);
		if (M >= Nearest) return;
		Nearest = M;
		const DeadIronHoist::Miss X = DeadIronHoist::MissFor(DITruckFrame::FromUnreal(At), DITruckFrame::FromUnreal(HookW), R, DITruckFrame::FromUnreal(RailDir()));
		O.bMiss = true;
		O.Target = What;
		O.Miss = FVector(X.Along, X.Across, X.Up) * 100.0;
		O.Side = float(X.Side * 100.0);
		// (With a bridge, nothing under its run is too far off: the bridge takes the hook there.)
		if (HasBridge())
		{
			const float To = O.Side + Snap.Z;
			O.Miss.Y = To < BridgeLo ? BridgeLo - To : (To > BridgeHi ? To - BridgeHi : 0.f);
		}
	};
	const DeadIronHoist::Reach EyeR = DeadIronHoist::EyeReach();
	// An engine or gearbox in a truck, under the hook. Several eyes can be in reach at once (an engine's
	// block and its cylinder head sit one over the other, 0.7.0): the hook takes the nearest one that can
	// come out, and otherwise says what holds the nearest.
	FString Why;
	double TakeDist = TNumericLimits<double>::Max(), WhyDist = TNumericLimits<double>::Max();
	// Each truck's lifting eyes: over her engine bay the hook is for her engine, not her bumper
	// (EyeBeforeBumper).
	TMap<const ADITruck*, TArray<FVector>> TruckEyes;
	if (W)
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
		{
			UDITeardownComponent* T = WT.Get();
			const DeadIronWorkshop::Register* R = T ? T->Reg() : nullptr;
			if (!R) continue;
			for (const DeadIronWorkshop::Place& P : R->Places)
			{
				const FName N(UTF8_TO_TCHAR(P.Id.c_str()));
				UStaticMeshComponent* M = P.bEye && !T->IsGone(N) ? T->MeshOf(N) : nullptr;
				FVector Eye;
				if (!M || !EyeOf(T->Kind(), N, M->GetComponentTransform(), Eye)) continue;
				const bool bIn = InReachW(Eye, HookW, EyeR);
				if (const ADITruck* EyeTruck = T->Truck()) TruckEyes.FindOrAdd(EyeTruck).Add(Eye);
				if (!bIn)
				{
					Near(Eye, EyeR, FString::Printf(TEXT("her %s's lifting eye"), *DIPartShapes::Label(T->Kind(), N).ToLower()));
					continue;
				}
				const double D = FVector::Dist(Eye, HookW);
				const FString Refusal = T->TakeOffRefusal(N, true);
				if (Refusal.IsEmpty())
				{
					if (D >= TakeDist) continue;
					TakeDist = D;
					O.What = FDIHoistOffer::EWhat::TakePart;
					O.Teardown = T;
					O.Part = N;
					O.Text = FString::Printf(TEXT("hook the %s and lift it out"), *DIPartShapes::Label(T->Kind(), N));
					continue;
				}
				if (D >= WhyDist) continue;
				WhyDist = D;
				Why = FString::Printf(TEXT("the %s: %s"), *DIPartShapes::Label(T->Kind(), N), *Refusal);
			}
		}
	if (O.What == FDIHoistOffer::EWhat::TakePart)
	{
		O.bMiss = false;
		return O;
	}
	// A part lying loose.
	for (TActorIterator<ADILoosePart> It(GetWorld()); It; ++It)
	{
		FVector Eye;
		if (It->Holder() || It->Hook() || !EyeOf(It->Kind(), It->Part(), It->GetActorTransform(), Eye)) continue;
		if (!InReachW(Eye, HookW, EyeR))
		{
			Near(Eye, EyeR, FString::Printf(TEXT("the %s's lifting eye"), *It->Label().ToLower()));
			continue;
		}
		{
			O.What = FDIHoistOffer::EWhat::HookPart;
			O.Loose = *It;
			O.Text = FString::Printf(TEXT("hook the %s"), *It->Label());
			return O;
		}
	}
	// A truck: her bumper, or her whole frame from over her middle.
	if (const UDITruckSubsystem* TS = UDITruckSubsystem::Get(this))
		for (ADITruck* T : TS->AllTrucks())
		{
			if (!IsValid(T) || !T->Sim() || !CanRigTruck(T)) continue;
			const ERig R = RigNearDrawn(T, HookW);
			// (A bumper gives way to her lifting eye when the hook is over her engine bay: it's brought on
			// to the eye, or says what still holds it in.)
			const TArray<FVector>* Eyes = TruckEyes.Find(T);
			auto EyeFirst = [&](bool bFront) {
				if (!Eyes) return false;
				const DeadIronSim::V3 B = DITruckFrame::FromUnreal(BumperWorld(T, bFront)), K = DITruckFrame::FromUnreal(HookW);
				for (const FVector& E : *Eyes)
					if (DeadIronHoist::EyeBeforeBumper(DITruckFrame::FromUnreal(E), B, K)) return true;
				return false;
			};
			if (R == ERig::None || ((R == ERig::Front || R == ERig::Rear) && EyeFirst(R == ERig::Front)))
			{
				if (!FrontBumperOff(T) && !EyeFirst(true)) Near(BumperWorld(T, true), DeadIronHoist::BumperReach(), TEXT("her front bumper"));
				if (!EyeFirst(false)) Near(BumperWorld(T, false), DeadIronHoist::BumperReach(), TEXT("her back bumper"));
				continue;
			}
			O.What = FDIHoistOffer::EWhat::RigTruck;
			O.Truck = T;
			O.Rig = R;
			O.Text = R == ERig::Whole ? TEXT("sling her by her frame (four legs) to lift her whole") : FString::Printf(TEXT("hook %s"), *Std(R));
			return O;
		}
	O.Text = Why.IsEmpty() ? TEXT("bring the hook to an engine's lifting eye, a bumper, or over a truck's middle") : Why;
	// (A part in reach that won't come yet says why, rather than where something else is.)
	if (!Why.IsEmpty()) O.bMiss = false;
	return O;
}

FString ADIOverheadHoist::HostUse()
{
	if (!HasAuthority()) return FString();
	const FDIHoistOffer O = Offer();
	const FVector HookW = Hook->GetComponentLocation();
	switch (O.What)
	{
	case FDIHoistOffer::EWhat::TakePart:
	{
		UDITeardownComponent* T = O.Teardown.Get();
		const DeadIronWorkshop::Place* P = T ? DIPartShapes::PlaceOf(T->Kind(), O.Part) : nullptr;
		if (!P) return FString();
		ADILoosePart* Out = nullptr;
		const FString Why = T->HostTakeOff(O.Part, true, Out);
		if (!Why.IsEmpty() || !Out) return Why;
		Out->HostHook(this, Hook, DIPartShapes::ToMesh(T->Kind(), P->Eye), false);
		HungPart = Out;
		Thump(2600.f, 0.45f, 0.07f, HookW);
		return FString::Printf(TEXT("The %s is on the hook: lift it out"), *Out->Label());
	}
	case FDIHoistOffer::EWhat::HookPart:
	{
		ADILoosePart* L = O.Loose.Get();
		const DeadIronWorkshop::Place* P = L ? DIPartShapes::PlaceOf(L->Kind(), L->Part()) : nullptr;
		if (!P || L->Holder() || L->Hook()) return FString();
		L->HostHook(this, Hook, DIPartShapes::ToMesh(L->Kind(), P->Eye), false);
		HungPart = L;
		Thump(2600.f, 0.45f, 0.07f, HookW);
		return FString::Printf(TEXT("The %s is on the hook"), *L->Label());
	}
	case FDIHoistOffer::EWhat::FitPart:
	{
		UDITeardownComponent* T = O.Teardown.Get();
		ADILoosePart* L = HungPart;
		if (!T || !L) return FString();
		const FString Why = T->HostFit(L);
		if (!Why.IsEmpty()) return Why;
		HungPart = nullptr;
		Thump(2600.f, 0.3f, 0.07f, HookW);
		return TEXT("In her, loose: its bolts to go in");
	}
	case FDIHoistOffer::EWhat::LowerPart:
		if (HungPart)
		{
			HungPart->HostDrop();
			HungPart = nullptr;
			Thump(260.f, 0.5f, 0.2f, HookW);
		}
		return TEXT("Let down");
	case FDIHoistOffer::EWhat::RigTruck:
	{
		ADITruck* T = O.Truck.Get();
		DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
		if (!S || !T->Sim()) return FString();
		SimRig = DeadIronHoist::MakeRig(*T->Sim(), *S, O.Rig, DITruckFrame::FromUnreal(HookW));
		RigTruck = T;
		RigKindNum = uint8(O.Rig);
		Thump(2600.f, 0.45f, 0.07f, HookW);
		UE_LOG(LogDIHoist, Display, TEXT("[DeadIron] hoist: rigged %s by %s"), *T->GetName(), *Std(O.Rig));
		return FString::Printf(TEXT("Hooked to %s: take up the chain"), *Std(O.Rig));
	}
	case FDIHoistOffer::EWhat::Unrig:
		HostLetGo();
		Thump(2600.f, 0.45f, 0.07f, HookW);
		return TEXT("Unhooked");
	default:
		return O.Text;
	}
}

void ADIOverheadHoist::Thump(float Hz, float Gain, float Dur, const FVector& At)
{
	// (Heard by everyone: the host's, and each client's own when it sees the change: Sounds().)
	if (GetNetMode() == NM_DedicatedServer) return;
	// The soundscape's recordings (Game/DISoundBank): the high knock is the hook on or off, the low ones the load
	// and the hoist stopping. Computed where they aren't there.
	if (DISoundBank::Play(this, Hz > 1000.f ? TEXT("hook") : TEXT("heavy_clunk"), At, FMath::Clamp(Gain / 0.45f, 0.5f, 1.5f))) return;
	const UDIRecoverySound::FThump T{Hz, Gain, Dur};
	float Seconds = 0.f;
	UDIRecoverySound* S = UDIRecoverySound::NewBurst(this, MakeArrayView(&T, 1), Seconds);
	if (UAudioComponent* C = UGameplayStatics::SpawnSoundAtLocation(this, S, At, FRotator::ZeroRotator, 1.f, 1.f, 0.f, UDIRecoverySound::Outdoors(), nullptr, true))
	{
		TWeakObjectPtr<UAudioComponent> Weak(C);
		FTimerHandle Hd;
		GetWorldTimerManager().SetTimer(Hd, FTimerDelegate::CreateWeakLambda(this, [Weak]() {
			if (Weak.IsValid()) Weak->Stop();
		}), Seconds + 0.1f, false);
	}
}

void ADIOverheadHoist::Sounds()
{
	// The motors' hum: the travel motor higher, the lifting motor lower and straining with the load.
	if (Hum)
	{
		const bool bTravel = (Snap.Flags & 1) != 0, bLift = (Snap.Flags & 6) != 0;
		const float Strain = FMath::Clamp(LoadKg() / RatingKg(), 0.f, 1.f);
		float Hz = 0.f, Level = 0.f;
		if (bLift)
		{
			Hz = 95.f - 18.f * Strain;
			Level = 0.05f + 0.05f * Strain;
		}
		if (bTravel)
		{
			Hz = FMath::Max(Hz, 140.f);
			Level = FMath::Max(Level, 0.04f);
		}
		const bool bRecorded = LiftVoice && TravelVoice;
		Hum->SetWinch(Hz > 0.f ? Hz : 95.f, bRecorded ? Level * 0.3f : Level);
		if (HumPlayer && !HumPlayer->IsPlaying()) HumPlayer->Play();
		if (bRecorded)
		{
			// Lifting: the motor and the chain through it, lower and slower with the load; down, a touch higher.
			if (bLift)
			{
				const bool bUp = (Snap.Flags & 2) != 0;
				LiftVoice->SetPitchMultiplier((bUp ? 1.f - 0.12f * Strain : 1.05f));
				if (!LiftVoice->IsPlaying()) LiftVoice->FadeIn(0.12f, 0.9f);
			}
			else if (LiftVoice->IsPlaying()) LiftVoice->FadeOut(0.2f, 0.f);
			if (bTravel)
			{
				if (!TravelVoice->IsPlaying()) TravelVoice->FadeIn(0.2f, 0.8f);
			}
			else if (TravelVoice->IsPlaying()) TravelVoice->FadeOut(0.3f, 0.f);
			// Its brake catching as it stops.
			const bool bWasGoing = (WasFlags & 7) != 0, bGoing = (Snap.Flags & 7) != 0;
			if (bWasGoing && !bGoing && Trolley)
				if (USoundBase* B = UDIEngineAudio::SoundOf(TEXT("Workshop"), TEXT("hoist_brake_0")))
					DISoundReach::PlayAt(this, B, Trolley->GetComponentLocation(), DeadIronSim::EReach::Loud, 0.8f);
		}
	}
	// The overload limiter's buzz, the end stops' clunk; on clients, the hook going on or off.
	const uint8 F = Snap.Flags;
	const FVector At = Trolley->GetComponentLocation();
	if ((F & 8) && !(WasFlags & 8)) Thump(180.f, 0.6f, 0.35f, At);
	if ((F & 16) && !(WasFlags & 16)) Thump(320.f, 0.5f, 0.15f, At);
	WasFlags = F;
	AActor* On = HungPart ? (AActor*)HungPart : (AActor*)RigTruck;
	if (!HasAuthority() && On != WasOn.Get()) Thump(2600.f, 0.45f, 0.07f, Hook->GetComponentLocation());
	WasOn = On;
}
