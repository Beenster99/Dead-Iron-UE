#include "Vehicle/DITruck.h"
#include "Cloth/DICloth.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Game/DISoundBank.h"
#include "Game/DICharacter.h"

#include "Avatar/CabHands.h"
#include "UI/DIPrompts.h"
#include "Condition/DIConditionLook.h"
#include "ProceduralMeshComponent.h"

#include "Game/DIKeys.h"
#include "Game/DISettings.h"
#include "Pad/DIPad.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Workshop/DIPartShapes.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Physics/PhysicsInterfaceCore.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Vehicle/DITruckPhysics.h"
#include "Vehicle/DIDugGround.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Dom/JsonObject.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "DeadIron.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Vehicle/RunningGear.h"
#include "Net/UnrealNetwork.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/ConstructorHelpers.h"
#include "Sim/Vehicle/Cab.h"
#include "Vehicle/DIPartIds.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Workshop/DITeardownComponent.h"
#include "Sim/VehicleLook/TyreSquash.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Vehicle/DITruckCab.h"
#include "Vehicle/DITruckLamps.h"
#include "Vehicle/DITruckReach.h"

// (Her own: LogDITruck is the subsystem's, file-static, and unity builds join the two files.)
DEFINE_LOG_CATEGORY_STATIC(LogDITruckModel, Log, All);

using DeadIronSim::Quat;
using DeadIronSim::V3;

namespace DITruckDetail
{
// The client draws the host's states this many ticks behind the newest it has (100 ms at 60 Hz:
// three snapshots at 30 a second, so one lost is not missed).
constexpr double ShowBehind = 6.0;
// The controls are sent when they change, and at least this often (s).
constexpr float SendEvery = 0.1f;
// How fast the keys move the pedals and the wheel (a share a second): a key is all or nothing, a foot is not.
constexpr float PedalUp = 3.f, PedalDown = 6.f, SteerRate = 2.5f;
// How near her door (m, from the door's spot) a player on foot may get in.
constexpr double DoorReach = 2.0;
constexpr int32 MostBuffered = 12;

// A part's place in vehicle.json is glTF's (x left, y up, z forward); Dead Iron's design frame is x
// right, y up, z back.
V3 DesignOfGltf(const TArray<TSharedPtr<FJsonValue>>& P)
{
	return P.Num() >= 3 ? V3(-P[0]->AsNumber(), P[1]->AsNumber(), -P[2]->AsNumber()) : V3();
}
V3 GltfOf(const TArray<TSharedPtr<FJsonValue>>& P)
{
	return P.Num() >= 3 ? V3(P[0]->AsNumber(), P[1]->AsNumber(), P[2]->AsNumber()) : V3();
}
// Every kind's driving seat (Data/Vehicles/cabs.json, Sim/Vehicle/Cab.h), read once.
const std::map<std::string, DeadIronSim::CabSeat>& Cabs()
{
	static std::map<std::string, DeadIronSim::CabSeat> Seats;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles/cabs.json"));
		std::string Error;
		if (!DeadIronSim::ReadCabsFile(TCHAR_TO_UTF8(*Path), Seats, &Error))
			{ UE_LOG(LogDITruckModel, Warning, TEXT("%s: %s (no cab view)"), *Path, UTF8_TO_TCHAR(Error.c_str())); }
		// The driver's eye where the player's body sits (Data/Avatar/seats.json "eyeUp", Docs/Avatar.md):
		// Dead Iron's eye had no body under it, and a man's on her seat is a little higher.
		const std::string SeatsPath = TCHAR_TO_UTF8(*FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Avatar/seats.json")));
		std::map<std::string, double> Ups, Forwards;
		if (DeadIronAvatar::ReadSeatEyeUps(SeatsPath, Ups))
		{
			DeadIronAvatar::AddLookSeats(Seats, Ups);   // ("scout@rebuild": a rebuilt look's own seat)
			DeadIronAvatar::RaiseSeatEyes(Seats, Ups);
		}
		if (DeadIronAvatar::ReadSeatEyeForwards(SeatsPath, Forwards)) DeadIronAvatar::MoveSeatEyesForward(Seats, Forwards);
	}
	return Seats;
}
// The cab view: her nose is along her local -Y, and you sit looking a little down at the road.
constexpr float NoseYaw = -90.f;
constexpr float CabPitch = -8.f;
// How far round and up or down you can turn your head in the seat (degrees).
constexpr float CabYawMost = 160.f, CabPitchUp = 70.f, CabPitchDown = -75.f;
// The meshes as imported face Unreal's +Y (DITruckFrame: her nose is along -Y), so each is turned
// half round onto her.
const FQuat HalfRound(FVector::UpVector, UE_PI);
// The mouse turns the view from behind (holding it there) once it has moved this much (its units, about
// pixels) within this many seconds.
constexpr float MouseLookTurn = 4.f;
constexpr double MouseLookWindow = 0.5;
} // namespace DITruckDetail
using namespace DITruckDetail;

ADITruck::ADITruck()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	// Her body is Chaos's on every machine: the host's simulates her, a guest's simulates too and is pulled
	// toward the host's by Unreal's physics replication (Docs/TruckPhysics.md). The snapshot carries the rest.
	SetReplicatingMovement(true);
	SetPhysicsReplicationMode(EPhysicsReplicationMode::PredictiveInterpolation);
	SetNetUpdateFrequency(30.f);
	SetNetCullDistanceSquared(FMath::Square(250000.f)); // seen 2.5 km off
	AutoPossessAI = EAutoPossessAI::Disabled;
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	Root = CreateDefaultSubobject<UBoxComponent>(TEXT("Chassis"));
	Root->SetMobility(EComponentMobility::Movable);
	Root->InitBoxExtent(FVector(5.f));
	// (No shape of its own that touches anything: her welded parts are her shape. Chaos needs one to hang the body on.)
	Root->SetCollisionObjectType(DITruckPhysics::TruckChannel);
	Root->SetCollisionResponseToAllChannels(ECR_Ignore);
	Root->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Root->SetGenerateOverlapEvents(false);
	Root->SetHiddenInGame(true);
	// (Her air drag is the sim's; she never sleeps, as her tyres' grip holds her standing.)
	Root->SetLinearDamping(0.f);
	Root->SetAngularDamping(0.f);
	Root->BodyInstance.bUseCCD = true;
	Root->BodyInstance.SleepFamily = ESleepFamily::Custom;
	Root->BodyInstance.CustomSleepThresholdMultiplier = 0.f;
	// (Her contacts with the terrain under her dug-ground patch are switched off: Vehicle/DIDugGround.h.)
	Root->BodyInstance.bContactModification = true;
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Shape(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	if (Cube.Succeeded()) Body->SetStaticMesh(Cube.Object);
	if (Shape.Succeeded()) Body->SetMaterial(0, Shape.Object);
	// Solid to people on foot and to other things' traces; not ground to any truck's wheels (WorldDynamic, FDITraceGround).
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_WorldDynamic);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Root);
	Arm->TargetArmLength = 900.f;
	Arm->SocketOffset = FVector(0.f, 0.f, 150.f);
	Arm->bUsePawnControlRotation = true;
	// (Her chase camera's lag is FollowChase's, worked out after she is drawn each frame: the arm's own
	// lag shook her in front of it at speed, Docs/Smooth.md.)
	Arm->bEnableCameraLag = false;
	Arm->PrimaryComponentTick.TickGroup = TG_PostPhysics;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm);
	Camera->SetFieldOfView(80.f);
}

void ADITruck::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// (Always told, even when it's the default kind: the client builds her on it, OnRep_Kind.)
	DOREPLIFETIME_CONDITION_NOTIFY(ADITruck, Kind, COND_InitialOnly, REPNOTIFY_Always);
	DOREPLIFETIME(ADITruck, Variant);
	DOREPLIFETIME(ADITruck, VoiceSeed);
	DOREPLIFETIME(ADITruck, Snap);
	DOREPLIFETIME(ADITruck, Riders);
}

void ADITruck::BeginPlay()
{
	Super::BeginPlay();
	// (Her chase camera's arm after her own tick: ChaseFrame's look and zoom, and where she is drawn.)
	if (Arm) Arm->AddTickPrerequisiteActor(this);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return;
	if (KindKnown(0.f)) Build();
	// (Listed on both sides, so whatever follows the trucks finds them; only the host steps them.)
	Trucks->Register(this);
	if (!HasAuthority() || !SimPtr) return;
	// Stood on the ground where she was placed, facing the way the actor faces.
	const V3 At = DITruckFrame::FromUnreal(GetActorLocation());
	const DeadIronSim::ITerrain& Ground = Trucks->GroundAround(At.y);
	State = MakeUnique<DeadIronSim::TruckState>(SimPtr->NewTruck(TCHAR_TO_UTF8(*GetName()), At.x, At.z, DITruckFrame::SimYawOf(GetActorRotation().Yaw), Ground));
	// (15 Dec 2026) A kind its variant replaced ("only": the Surveyor is the Surveyor III) carries it however
	// it came: ordered, found, a wreck, a career fleet's or an old save's.
	if (Variant.IsNone())
		if (const DeadIronV3::Variant* Only = DeadIronV3::OnlyFor(Variants(), TCHAR_TO_UTF8(*Kind.ToString())))
			Variant = FName(UTF8_TO_TCHAR(Only->Id.c_str()));
	if (!Variant.IsNone()) State->Variant = TCHAR_TO_UTF8(*Variant.ToString());
	if (const DeadIronV3::Variant* V = Pilot()) State->AirKit = V->bMech;   // (V3 M7b: plumbed for air)
	// (No ground found under her placing: stand her where she was put, to fall onto whatever is there.)
	if (Ground.Height(At.x, At.z) <= FDITraceGround::NoGround) State->Pos.y = At.y + SimPtr->Kit().Com.y;
	CurPos = PrevPos = DITruckFrame::ToUnreal(State->Pos);
	CurRot = PrevRot = DITruckFrame::ToUnreal(State->Rot);
	// (Her body stood where her state is, still.)
	SetActorLocationAndRotation(CurPos, CurRot, false, nullptr, ETeleportType::ResetPhysics);
	ApplyMass();
	Applied.bHandbrake = State->Handbrake;
	Applied.Gear = int8(State->Gear);
	Applied.Range = uint8(State->Range);
	Want = Sent = Applied;
	EndSimTick(0);
	ShowHost(0.f);
}

const FName ADITruck::OwnedTag(TEXT("DIOwned"));

void ADITruck::HostControlsFromState()
{
	if (!State) return;
	Applied.bHandbrake = State->Handbrake;
	Applied.Gear = int8(State->Gear);
	Applied.Range = uint8(State->Range);
	Applied.bLights = State->Lights;
	Applied.bWorkLights = State->WorkLights;
	Applied.bHeater = State->Heater;
	Applied.bBlade = State->Blade;
	Applied.bSpade = State->Spade;
	Applied.bFourWD = State->FourWD;
	Applied.bDiffLock = State->DiffLock;
	Applied.bMaster = State->Master;
	Applied.bStop = State->Stop;
	Want = Sent = Applied;
}

void ADITruck::EndPlay(const EEndPlayReason::Type Reason)
{
	// (Her passengers stood down at her door first: sent away, or the level going.)
	if (HasAuthority())
		for (int32 I = 0; I < Riders.Num(); ++I)
			if (APawn* P = Riders[I]) HostUnride(P);
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this)) Trucks->Unregister(this);
	if (Dug) Dug->Destroy();
	Dug = nullptr;
	RemoveMapping();
	Super::EndPlay(Reason);
}

void ADITruck::UseSim(const DeadIronSim::TruckSim* Own)
{
	if (!bBuilt) return;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const DeadIronSim::TruckSim* Kinds = Trucks ? Trucks->SimOf(Kind) : nullptr;
	SimPtr = Own ? Own : Kinds;
	bOwnSim = Own != nullptr && Own != Kinds;
	// (Her state reads her spec too, e.g. her tank's size for the fix rules: the one she is stepped with.)
	if (State && SimPtr) State->Spec = &SimPtr->Spec();
}

void ADITruck::Build()
{
	if (bBuilt) return;
	TRACE_CPUPROFILER_EVENT_SCOPE(DITruck_Build);
	const double BuildFrom = FPlatformTime::Seconds();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	SimPtr = Trucks ? Trucks->SimOf(Kind) : nullptr;
	if (!SimPtr) return;
	bBuilt = true;
	const DeadIronSim::VehicleSpec& T = SimPtr->Spec();
	const DeadIronSim::TruckKit& K = SimPtr->Kit();

	// Her body as a box round her body's touching points (design frame), about her centre of mass.
	V3 Lo(-T.Front.HalfTrack, T.Wheel.Radius, T.Front.Z - T.Wheel.Radius), Hi(T.Front.HalfTrack, T.Wheel.Radius + 1.2, T.Rear.Z + T.Wheel.Radius);
	if (!T.Body.Points.empty())
	{
		Lo = Hi = T.Body.Points[0];
		for (const V3& P : T.Body.Points)
		{
			Lo = V3(FMath::Min(Lo.x, P.x), FMath::Min(Lo.y, P.y), FMath::Min(Lo.z, P.z));
			Hi = V3(FMath::Max(Hi.x, P.x), FMath::Max(Hi.y, P.y), FMath::Max(Hi.z, P.z));
		}
		// (Her touching points are her underside's and corners': stand a cab's height on them.)
		Hi.y = FMath::Max(Hi.y, Lo.y + 1.4);
		Lo.y = FMath::Max(Lo.y, T.Wheel.Radius * 1.2);
	}
	const V3 Mid = (Lo + Hi) * 0.5 - K.Com;
	const V3 Size = Hi - Lo;
	Body->SetRelativeLocation(DITruckFrame::ToUnreal(Mid));
	// (The cube is 1 m a side; Unreal's axes are the sim's x, z, y.)
	Body->SetRelativeScale3D(FVector(Size.x, Size.z, Size.y));

	for (UStaticMeshComponent* W : WheelMeshes)
		if (W) W->DestroyComponent();
	WheelMeshes.Reset();
	WheelBase.Reset();
	WheelSquashes.Reset();
	// Her lamps (every machine draws them from her controls: Vehicle/DITruckLamps).
	if (!FindComponentByClass<UDITruckLamps>())
	{
		UDITruckLamps* Lamps = NewObject<UDITruckLamps>(this, TEXT("Lamps"));
		Lamps->RegisterComponent();
	}
	// Her cab light, its switch and her wipers' (every machine draws them from her controls: Vehicle/DITruckCab).
	if (!FindComponentByClass<UDITruckCab>())
	{
		UDITruckCab* Cab = NewObject<UDITruckCab>(this, TEXT("CabKit"));
		Cab->RegisterComponent();
	}
	const double ModelFrom = FPlatformTime::Seconds();
	const bool bModel = BuildModel();
	ModelMs = float((FPlatformTime::Seconds() - ModelFrom) * 1000.0);
	if (bModel)
	{
		Body->SetVisibility(false);
		// People on foot bump into her parts and her body behind her engine bay (Vehicle/DITruckReach), not one
		// box round all of her: her Body box stops answering to them.
		UDITruckReach* Reach = NewObject<UDITruckReach>(this, TEXT("Reach"));
		Reach->RegisterComponent();
		if (Reach->Build(FVector(Lo.x, Lo.y, Lo.z), FVector(Hi.x, Hi.y, Hi.z))) Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
	else
	{
		static UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UMaterialInterface* Mat = Body->GetMaterial(0);
		// The cylinder's axis (its Z) along her axles (Unreal's X, the sim's x).
		const FQuat AlongAxle(FVector(0.f, 1.f, 0.f), UE_HALF_PI);
		for (size_t i = 0; i < K.Mounts.size(); i++)
		{
			UStaticMeshComponent* W = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Wheel%d"), int32(i)));
			W->SetStaticMesh(Cylinder);
			if (Mat) W->SetMaterial(0, Mat);
			W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			W->SetupAttachment(Root);
			W->RegisterComponent();
			// (The cylinder is 1 m across and 1 m along its axis.)
			W->SetRelativeScale3D(FVector(2 * T.Wheel.Radius, 2 * T.Wheel.Radius, T.Wheel.Width));
			WheelMeshes.Add(W);
			WheelBase.Add(AlongAxle);
			WheelSquashes.Add(false);
		}
	}
	SpinAngle.Init(0.f, int32(K.Mounts.size()));

	// The chase camera's reach by her size; the cab view at her driver's eyes.
	ChaseLength = float(FMath::Max(700.0, (T.Rear.Z - T.Front.Z) * 200.0 + 400.0));
	if (!bCabView) Arm->TargetArmLength = ChaseLength;
	const double BodyFrom = FPlatformTime::Seconds();
	SetupBody();
	BodyMs = float((FPlatformTime::Seconds() - BodyFrom) * 1000.0);
	BuildMs = float((FPlatformTime::Seconds() - BuildFrom) * 1000.0);
}

// ---- her Chaos body (Docs/TruckPhysics.md) ----

bool ADITruck::UsesPhysicsBody() const { return Root && Root->IsSimulatingPhysics(); }

bool ADITruck::IsBodyPart(const UStaticMeshComponent* C) const
{
	// What moves on her every frame is not her body (her wheels and what rides them, axles, hubs, the fan,
	// a tank's road wheels and plates); nor her cab's fittings or her engine bay's insides, which never
	// meet anything outside her; nor a part hung on another (a door on its hinge).
	if (!C || C->GetAttachParent() != Root || C->IsA<UInstancedStaticMeshComponent>() || !C->GetStaticMesh()) return false;
	if (C == Fan || WheelMeshes.Contains(C)) return false;
	if (C->ComponentHasTag(FName(TEXT("DIMudCab"))) || C->ComponentHasTag(FName(TEXT("DIMudBay")))) return false;
	for (const FAxleDraw& A : Axles)
		if (A.Mesh == C) return false;
	for (const FCornerDraw& K : Corners)
		if (K.Mesh == C) return false;
	// Nor her dozer blade or recovery spade: let down into the ground they meet it through her sim (levelling,
	// dragging, holding: Sim/VehicleUpgrades/GroundKit), and welded, a lowered blade dug into the ground held
	// her still (9 Dec, role_kits test: one levelling stroke in ten seconds).
	for (const TCHAR* Kit : {TEXT("upg_dozerBlade"), TEXT("upg_recoverySpade")})
		if (const TObjectPtr<UStaticMeshComponent>* M = Parts.Find(FName(Kit)); M && *M == C) return false;
	// Nor a small fitting (under 30 cm every way: a lamp, a bolt head, a handle, a badge): it adds a hull for
	// Chaos to test every substep and nothing to how she meets the world (8 Dec, build 30: a Ranger's body was
	// 113 hulls, and the game thread went from 5.6 to 22 ms on load).
	if (C->GetStaticMesh()->GetBounds().BoxExtent.GetMax() * C->GetRelativeScale3D().GetAbsMax() < 15.0) return false;
	// Nor a part that swings open (a door, a bonnet panel, a locker lid, a tailgate): opened, it turned on its
	// hinge while welded, its shape left behind or swung through whoever stood there, and Chaos threw her
	// (9 Dec, fix test: a Ranger's battery locker door dropped open beside a player and she was flung 4 m up).
	for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& P : Parts)
		if (P.Value == C)
		{
			// (Nor her windscreen wipers: swinging, each rebuilt her whole body's shape every frame, 1.1 ms of the game
			// thread in rain with one truck's pair running, 14 Dec.)
			if (P.Key.ToString().StartsWith(TEXT("wiper"))) return false;
			// (Nor a tilt bed's plate and what rides it, which turns on its pivot: the bed's solid boxes are her
			// ramps' own, Haul/DITruckRamps, welded only while it stands still.)
			if (const DeadIronWorkshop::Place* Pl = DIPartShapes::PlaceOf(Kind, P.Key); Pl && (Pl->bHinged || Pl->bBed)) return false;
			break;
		}
	return true;
}

const FName ADITruck::PieceTag(TEXT("DIPiece"));

namespace
{
// Each kind's part boxes (Data/Vehicles/<kind>/collision.json): part id -> [centre, half size] in its glTF frame (m).
using FPieceRows = TMap<FName, TArray<TPair<DeadIronSim::V3, DeadIronSim::V3>>>;
const FPieceRows& PiecesOf(FName Kind)
{
	static TMap<FName, FPieceRows> Cache;
	if (const FPieceRows* Have = Cache.Find(Kind)) return *Have;
	FPieceRows& Out = Cache.Add(Kind);
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles") / Kind.ToString() / TEXT("collision.json"));
	if (!FPaths::FileExists(Path)) return Out;
	DeadIronSim::Json J;
	std::string Err;
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err))
	{
		UE_LOG(LogDITruckModel, Warning, TEXT("%s: collision.json unread (%hs): her parts keep their own hulls"), *Kind.ToString(), Err.c_str());
		return Out;
	}
	const DeadIronSim::Json* Ps = J.Get("parts");
	if (!Ps || !Ps->IsObject()) return Out;
	for (const auto& KV : Ps->O)
	{
		const DeadIronSim::Json* Bs = KV.second.Get("boxes");
		if (!Bs || !Bs->IsArray()) continue;
		TArray<TPair<DeadIronSim::V3, DeadIronSim::V3>>& Rows = Out.Add(FName(UTF8_TO_TCHAR(KV.first.c_str())));
		for (const DeadIronSim::Json& R : Bs->A)
			if (R.IsArray() && R.Size() == 6)
				Rows.Add({DeadIronSim::V3(R.At(0), R.At(1), R.At(2)), DeadIronSim::V3(R.At(3), R.At(4), R.At(5))});
	}
	return Out;
}
}

void ADITruck::BuildPieces(UStaticMeshComponent* C, FName PartId)
{
	TArray<UBoxComponent*> Have;
	PieceBoxes(C, Have);
	if (!C || Have.Num() > 0) return;
	const TArray<TPair<DeadIronSim::V3, DeadIronSim::V3>>* Rows = PiecesOf(Kind).Find(PartId);
	if (!Rows || Rows->IsEmpty()) return;
	// (Each box in the mesh's own frame: the glTF frame's axes swapped as her meshes were imported, cm.)
	int32 N = 0;
	for (const TPair<DeadIronSim::V3, DeadIronSim::V3>& R : *Rows)
	{
		UBoxComponent* B = NewObject<UBoxComponent>(this, MakeUniqueObjectName(this, UBoxComponent::StaticClass(), *FString::Printf(TEXT("Piece_%s_%d"), *PartId.ToString(), N++)));
		B->ComponentTags.Add(PieceTag);
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PartFilter(B);
		B->SetHiddenInGame(true);
		B->SetCanEverAffectNavigation(false);
		B->SetupAttachment(C);
		B->SetRelativeLocation(DIPartShapes::ToMesh(Kind, R.Key));
		const FVector E = DIPartShapes::ToMesh(Kind, R.Value).GetAbs();
		B->InitBoxExtent(E.ComponentMax(FVector(0.5)));
		B->RegisterComponent();
	}
	// Its mesh's own hull no longer meets anything: the boxes are its shape.
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UE_LOG(LogDITruckModel, Log, TEXT("%s %s: %d collision boxes from its pieces"), *Kind.ToString(), *PartId.ToString(), N);
}

void ADITruck::PieceBoxes(const UStaticMeshComponent* C, TArray<UBoxComponent*>& Out) const
{
	Out.Reset();
	if (!C) return;
	for (USceneComponent* K : C->GetAttachChildren())
		if (UBoxComponent* B = Cast<UBoxComponent>(K); B && B->ComponentHasTag(PieceTag)) Out.Add(B);
}

void ADITruck::PartBody(UStaticMeshComponent* C, bool bOn)
{
	if (!C) return;
	// (A part made of pieces: its boxes are welded or let go, never its mesh.)
	TArray<UBoxComponent*> Pieces;
	PieceBoxes(C, Pieces);
	if (Pieces.Num() > 0)
	{
		for (UBoxComponent* B : Pieces)
		{
			if (!bOn)
			{
				if (B->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
				B->UnWeldFromParent();
				B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				continue;
			}
			if (B->BodyInstance.WeldParent != nullptr) continue;
			B->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			if (Root && Root->IsSimulatingPhysics()) B->WeldTo(Root);
		}
		return;
	}
	if (!bOn)
	{
		if (C->GetCollisionEnabled() == ECollisionEnabled::NoCollision) return;
		C->UnWeldFromParent();
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return;
	}
	// (Already part of her body: nothing to do. Its channels set again while welded to her simulating root
	// crashed in Chaos, 8 Dec, build 30: the teardown's first publish shows every part.)
	if (C->BodyInstance.WeldParent != nullptr) return;
	// (Her channels were set once, before her root simulated: SetupBody, PartFilter. Set again here, on a part
	// shown again by the teardown, it crashed in Chaos even unwelded, 9 Dec, contract test.)
	if (C->GetCollisionObjectType() != DITruckPhysics::TruckChannel) PartFilter(C);
	C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	if (Root && Root->IsSimulatingPhysics()) C->WeldTo(Root);
}

void ADITruck::PartFilter(UPrimitiveComponent* C)
{
	// Her shape to the world, to other trucks and to loose things; nothing to traces for people's hands
	// and eyes (they aim with Visibility), nor to people on foot (Vehicle/DITruckReach). (All in one go: each
	// change of a response alone refreshes the part's physics filter.)
	FCollisionResponseContainer R(ECR_Ignore);
	for (const ECollisionChannel Ch : {ECC_WorldStatic, ECC_WorldDynamic, ECC_PhysicsBody, ECC_Vehicle, ECC_Destructible, DITruckPhysics::TruckChannel, DITruckPhysics::DugGroundChannel})
		R.SetResponse(Ch, ECR_Block);
	C->SetCollisionObjectType(DITruckPhysics::TruckChannel);
	C->SetCollisionResponseToChannels(R);
	C->SetGenerateOverlapEvents(false);
}

void ADITruck::SetupBody()
{
	if (!Root || !SimPtr) return;
	Welded.Reset();
	for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& P : Parts)
		if (IsBodyPart(P.Value)) Welded.Add(P.Value);
	// (Built with no model, she is her old box: her body's touching points' box, solid.)
	if (Welded.IsEmpty() && Body)
	{
		Body->SetCollisionObjectType(DITruckPhysics::TruckChannel);
		Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Welded.Add(Body);
	}
	// (-DITrucksNoChaos: the old way, her sim moving her itself, for comparing the two: Docs/TruckPhysics.md.)
	static const bool bNoChaos = FParse::Param(FCommandLine::Get(), TEXT("DITrucksNoChaos"));
	if (bNoChaos) return;
	// Every part's channels first, shown or not, while nothing is welded and she isn't simulating yet.
	for (UStaticMeshComponent* C : Welded)
		if (C != Body) PartFilter(C);
	// Parts whose one hull would fill her bed or roof are their pieces' boxes instead.
	for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& P : Parts)
		if (Welded.Contains(P.Value)) BuildPieces(P.Value, P.Key);
	// (Pushed out of anything she is found in (stood in a floor, a wall), at a walk, never thrown: 9 Dec, the
	// Ranger stood in the shed's bay was found 870 m away and 170 m up in the lie test.)
	Root->BodyInstance.SetOverrideMaxDepenetrationVelocity(true);
	Root->BodyInstance.SetMaxDepenetrationVelocity(100.f);
	Root->SetSimulatePhysics(true);
	for (UStaticMeshComponent* C : Welded) PartBody(C, C == Body || PartShown(C));
	AppliedMass = -1;
	ApplyMass();
	BuildAttachPoints();
	// The ground with its ruts in, under her wherever she goes (Vehicle/DIDugGround.h).
	if (!Dug && GetWorld())
	{
		FActorSpawnParameters P;
		P.Owner = this;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Dug = GetWorld()->SpawnActor<ADIDugGround>(ADIDugGround::StaticClass(), FTransform::Identity, P);
		if (Dug) Dug->Follow(this);
	}
	UE_LOG(LogDITruckModel, Log, TEXT("%s: a Chaos body of %d welded parts"), *Kind.ToString(), Welded.Num());
}

void ADITruck::BuildAttachPoints()
{
	for (const TPair<FName, TObjectPtr<USceneComponent>>& P : AttachPoints)
		if (P.Value) P.Value->DestroyComponent();
	AttachPoints.Reset();
	// Her kind's tuning (design frame: x right, y up from the ground, -z forward), Dead Iron's names.
	const FString Path = FPaths::ProjectDir() / TEXT("Data/Sim/Vehicles") / (Kind.ToString() + TEXT(".json"));
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (!SimPtr || !FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J) return;
	const V3 Com = SimPtr->Kit().Com;
	auto Add = [&](const TCHAR* Name, const TSharedPtr<FJsonObject>& O, const TCHAR* Field, const V3& Nudge) {
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O || !O->TryGetArrayField(Field, A) || A->Num() != 3) return;
		const V3 P((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		USceneComponent* C = NewObject<USceneComponent>(this, MakeUniqueObjectName(this, USceneComponent::StaticClass(), FName(*(FString(TEXT("AttachPoint_")) + Name))));
		C->SetupAttachment(Root);
		C->SetRelativeLocation(DITruckFrame::ToUnreal(P + Nudge - Com));
		C->RegisterComponent();
		AttachPoints.Add(FName(Name), C);
	};
	const TSharedPtr<FJsonObject>* Winch = nullptr;
	if (J->TryGetObjectField(TEXT("winch"), Winch))
	{
		Add(TEXT("Fairlead"), *Winch, TEXT("fairlead"), V3());
		// (Her drum sits just behind its fairlead.)
		Add(TEXT("WinchDrum"), *Winch, TEXT("fairlead"), V3(0, 0, 0.3));
	}
	const TSharedPtr<FJsonObject>* Rear = nullptr;
	if (J->TryGetObjectField(TEXT("rearWinch"), Rear)) Add(TEXT("RearFairlead"), *Rear, TEXT("fairlead"), V3());
	const TSharedPtr<FJsonObject>* Tow = nullptr;
	if (J->TryGetObjectField(TEXT("towPoints"), Tow))
	{
		Add(TEXT("TowFront"), *Tow, TEXT("front"), V3());
		Add(TEXT("TowFrontLeft"), *Tow, TEXT("frontLeft"), V3());
		Add(TEXT("TowRear"), *Tow, TEXT("rear"), V3());
		Add(TEXT("Hitch"), *Tow, TEXT("rear"), V3());
		Add(TEXT("Eye_Left"), *Tow, TEXT("left"), V3());
		Add(TEXT("Eye_Right"), *Tow, TEXT("right"), V3());
		Add(TEXT("Eye_RoofLeft"), *Tow, TEXT("roofLeft"), V3());
		Add(TEXT("Eye_RoofRight"), *Tow, TEXT("roofRight"), V3());
	}
}

USceneComponent* ADITruck::AttachPoint(FName Name) const
{
	const TObjectPtr<USceneComponent>* C = AttachPoints.Find(Name);
	return C ? C->Get() : nullptr;
}

float ADITruck::PtoPowerKw() const
{
	if (!State || !SimPtr || !State->Engine.Running) return 0.f;
	const double Rpm = State->Engine.Rpm;
	return float(SimPtr->FullTorque(Rpm) * DeadIronSim::RadPerSec(Rpm) / 1000.0);
}

void ADITruck::SetPtoLoadNm(float Nm)
{
	if (State) State->PtoLoad = FMath::Max(0.0, double(Nm));
}

void ADITruck::ApplyMass()
{
	if (!SimPtr || !Root || !Root->IsSimulatingPhysics()) return;
	const DeadIronSim::VehicleSpec& T = SimPtr->Spec();
	const double M = State ? SimPtr->BodyMass(*State) : (Snap.MassKg > 0.f ? double(Snap.MassKg) : T.Mass);
	FBodyInstance* BI = Root->GetBodyInstance();
	if (!BI || !BI->ActorHandle) return;
	// (Checked against the body itself, not only what was last set: any weld, hers or another system's
	// (an upgrade, a trailer's deck), makes Chaos work her mass out afresh from the shapes. 8 Dec: the Sixty
	// weighed 8124 kg in Chaos against her sim's 14000 after a later weld.)
	if (FMath::Abs(M - AppliedMass) < 0.5 && FMath::Abs(double(BI->GetBodyMass()) - M) < 0.5) return;
	AppliedMass = M;
	// Her own inertia (kg m^2, about her right, up and forward axes) on Unreal's axes (her right is +X,
	// her back +Y, up +Z), in kg cm^2; her centre of mass at her root's origin, where her model hangs from.
	const FVector Inertia(T.InertiaPitch * 1e4, T.InertiaRoll * 1e4, T.InertiaYaw * 1e4);
	FPhysicsCommand::ExecuteWrite(BI->ActorHandle, [&](const FPhysicsActorHandle& Actor) {
		FPhysicsInterface::SetMass_AssumesLocked(Actor, float(M));
		FPhysicsInterface::SetMassSpaceInertiaTensor_AssumesLocked(Actor, Inertia);
		FPhysicsInterface::SetComLocalPose_AssumesLocked(Actor, FTransform::Identity);
	});
}

UStaticMesh* ADITruck::PartMeshAsset(const FString& Title, const FString& Id, const TCHAR* Root)
{
	// Where the importer puts it (Tools/vehicles/ue_import_vehicles.py)...
	const FString Name = FString::Printf(TEXT("SM_%s_%s"), *Title, *Id);
	const FString Folder = FString(Root) / Title;
	const FString Asset = FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name);
	if (UStaticMesh* Mesh = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, *Asset, nullptr, LOAD_NoWarn | LOAD_Quiet))) return Mesh;
	// ...or wherever under her folder it was filed (UE 5.8's Interchange makes a subfolder per file, and
	// meshes imported by hand keep theirs): by its name, from the asset registry (cooked with the game).
	static TMap<FString, TMap<FString, FSoftObjectPath>> Found;
	TMap<FString, FSoftObjectPath>* Kind = Found.Find(Folder);
	if (!Kind)
	{
		Kind = &Found.Add(Folder);
		TArray<FAssetData> List;
		if (IAssetRegistry* Registry = IAssetRegistry::Get()) Registry->GetAssetsByPath(FName(*Folder), List, true);
		for (const FAssetData& A : List)
			if (A.AssetClassPath == UStaticMesh::StaticClass()->GetClassPathName()) Kind->Add(A.AssetName.ToString(), A.GetSoftObjectPath());
	}
	const FSoftObjectPath* At = Kind->Find(Name);
	return At ? Cast<UStaticMesh>(At->TryLoad()) : nullptr;
}

bool ADITruck::BuildModel()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(DITruck_BuildModel);
	const FString Path = FPaths::ProjectDir() / TEXT("Data/Vehicles") / Kind.ToString() / TEXT("vehicle.json");
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J) return false;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!J->TryGetArrayField(TEXT("parts"), List)) return false;
	FString Title = Kind.ToString();
	if (Title.Len() > 0) Title[0] = FChar::ToUpper(Title[0]);
	const DeadIronSim::TruckKit& K = SimPtr->Kit();
	const int32 NW = int32(K.Mounts.size());
	TArray<UStaticMeshComponent*> WheelModels;
	WheelModels.Init(nullptr, NW);
	WheelRest.Init(V3(), NW);
	struct FAxleSeen { UStaticMeshComponent* Mesh; V3 At; };
	TArray<FAxleSeen> AxlesSeen;
	struct FCornerSeen { UStaticMeshComponent* Mesh; int32 Wheel; V3 At; };
	TArray<FCornerSeen> CornersSeen;
	Corners.Reset();
	// (Upgrades that ride her wheels: put on their wheels once all her wheels are made.)
	struct FRideSeen { FName Id; TArray<TPair<int32, FString>> On; };
	TArray<FRideSeen> RidesSeen;
	WheelRiders.Reset();
	RidersOf.Reset();
	RideShown.Reset();
	bool bAny = false;
	TArray<FString> Missing;
	ComesWith.Reset();
	UpBeams.Reset();
	UpControls.Reset();
	UpRigs.Reset();
	UpGauges.Reset();
	UpPresses.Reset();
	UpGenerators.Reset();
	RoadWheelCopies = nullptr;
	PlateCopies = nullptr;
	PlateRiderL = PlateRiderR = nullptr;
	RoadWheelOf.Reset();
	RoadWheelRest.Reset();
	RoadWheelTurn.Reset();
	PlateSide.Reset();
	PlateAt.Reset();
	TrackTravel[0] = TrackTravel[1] = 0;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject> P = V->AsObject();
		if (!P) continue;
		const FString Id = P->GetStringField(TEXT("id"));
		bool bLeftOff = false, bAddon = false;
		P->TryGetBoolField(TEXT("leftOff"), bLeftOff); // (the Ranger's canopy hoops and old load: off every truck in Dead Iron)
		P->TryGetBoolField(TEXT("addon"), bAddon);     // (the snorkel: put on later)
		// (Her springs and prop shafts are drawn at rest for now: the axles move under them a little.)
		if (bLeftOff) continue;
		if (!bAddon) ComesWith.Add(FName(*Id));
		ReadUpgradeKit(Id, P);
		UStaticMesh* Mesh = LookMesh(Title, Id);
		if (!Mesh)
		{
			Missing.Add(Id);
			continue;
		}
		const TArray<TSharedPtr<FJsonValue>>* Pivot = nullptr;
		const V3 At = P->TryGetArrayField(TEXT("pivot"), Pivot) ? DesignOfGltf(*Pivot) - K.Com : -K.Com;
		// (A part drawn many times over, a tank's road wheels and track plates: one instanced mesh, its
		// copies laid where her model has them.)
		bool bOnPlates = false;
		P->TryGetBoolField(TEXT("onPlates"), bOnPlates);
		const bool bCopies = P->HasField(TEXT("instances")) || bOnPlates;
		UStaticMeshComponent* C = bCopies ? NewObject<UInstancedStaticMeshComponent>(this, FName(*Id)) : NewObject<UStaticMeshComponent>(this, FName(*Id));
		C->SetStaticMesh(Mesh);
		// (What people bump into is her body's box; the wheels stand on the sim's ground, not these.)
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(Root);
		if (bCopies) C->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
		else C->SetRelativeLocationAndRotation(DITruckFrame::ToUnreal(At), HalfRound);
		C->RegisterComponent();
		if (bCopies)
		{
			UInstancedStaticMeshComponent* Copies = Cast<UInstancedStaticMeshComponent>(C);
			BuildTrackGear(P, Id, Copies);
			if (Id == TEXT("roadWheel")) RoadWheelCopies = Copies;
			else if (Id == TEXT("trackPlate")) PlateCopies = Copies;
		}
		if (bOnPlates)
		{
			// (Its copies on her left track's plates; a child of it carries those on her right.)
			PlateRiderL = Cast<UInstancedStaticMeshComponent>(C);
			PlateRiderR = NewObject<UInstancedStaticMeshComponent>(this, FName(*(Id + TEXT("_r"))));
			PlateRiderR->SetStaticMesh(Mesh);
			PlateRiderR->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			PlateRiderR->SetupAttachment(C);
			PlateRiderR->RegisterComponent();
		}
		if (bAddon) C->SetVisibility(false, true);
		// (The mud's (Docs/Mud.md, "Where it can reach"): her cab's controls, dials and fittings get none; what is
		// reached with her bonnet open, her engine bay, only a little.)
		{
			FString Group;
			bool bOpen = false;
			P->TryGetStringField(TEXT("group"), Group);
			P->TryGetBoolField(TEXT("open"), bOpen);
			// (Her cab's fixtures take no decals: her mud streaks on her outside (Mud/DIMudStuck) project a cm or
			// two through her skin, and showed on her dash and floor. 0.17.0.)
			if (Group == TEXT("fixtures"))
			{
				C->ComponentTags.Add(FName(TEXT("DIMudCab")));
				C->bReceivesDecals = false;
			}
			else if (bOpen) C->ComponentTags.Add(FName(TEXT("DIMudBay")));
		}
		Parts.Add(FName(*Id), C);
		bAny = true;
		// (Its canvas as Chaos Cloth, if it has one: Cloth/DICloth.)
		if (!bCopies && DICloth::IsCloth(FName(*Id))) DICloth::Fit(this, C, FName(*Id), Title);
		int32 Wheel = -1;
		if (P->TryGetNumberField(TEXT("wheel"), Wheel) && Wheel >= 0 && Wheel < NW)
		{
			WheelModels[Wheel] = C;
			WheelRest[Wheel] = At;
		}
		else if (Id.StartsWith(TEXT("axle"))) AxlesSeen.Add({C, At});
		int32 Corner = -1;
		if (!bCopies && P->TryGetNumberField(TEXT("corner"), Corner) && Corner >= 0 && Corner < NW) CornersSeen.Add({C, Corner, At});
		const TArray<TSharedPtr<FJsonValue>>* Rides = nullptr;
		if (bAddon && P->TryGetArrayField(TEXT("onWheels"), Rides) && Rides->Num())
		{
			FRideSeen& R = RidesSeen.AddDefaulted_GetRef();
			R.Id = FName(*Id);
			for (const TSharedPtr<FJsonValue>& RV : *Rides)
			{
				const TSharedPtr<FJsonObject> RO = RV->AsObject();
				int32 W = -1;
				if (RO && RO->TryGetNumberField(TEXT("wheel"), W)) R.On.Add({W, RO->GetStringField(TEXT("mesh"))});
			}
		}
		else if (Id == TEXT("fan"))
		{
			Fan = C;
			FanRest = DITruckFrame::ToUnreal(At);
		}
	}
	if (!bAny)
	{
		UE_LOG(LogDITruckModel, Warning, TEXT("%s: none of her %d part meshes found under /Game/Vehicles/%s (imported? cooked?): drawn as a box"),
			*Kind.ToString(), Missing.Num(), *Title);
		return false;
	}
	if (Missing.IsEmpty()) { UE_LOG(LogDITruckModel, Log, TEXT("%s: her model, %d part meshes"), *Kind.ToString(), Parts.Num()); }
	else
		{ UE_LOG(LogDITruckModel, Warning, TEXT("%s: her model, %d part meshes; %d not found under /Game/Vehicles/%s: %s"), *Kind.ToString(), Parts.Num(),
			Missing.Num(), *Title, *FString::Join(Missing, TEXT(", "))); }
	BuildLevers(Title);
	// Her wheels: the models where there are, else nothing drawn there (a kind with no wheel parts is tracked).
	for (int32 i = 0; i < NW; i++)
	{
		WheelMeshes.Add(WheelModels[i]);
		WheelBase.Add(HalfRound);
		WheelSquashes.Add(WheelModels[i] != nullptr);
		// (A flat tyre's walls bulge a few cm past the mesh's own box: keep it from being culled early.)
		if (WheelModels[i]) WheelModels[i]->SetBoundsScale(1.4f);
		if (!WheelModels[i]) WheelRest[i] = K.Mounts[size_t(i)].P - V3(0.0, SimPtr->RestLengthOf(size_t(i)), 0.0);
	}
	// Upgrades on her wheels: each model is made about its wheel's hub, in the wheel's own frame, so it
	// turns, steers and rises with it. The place's own mesh (the one the hands aim at, bolt and paint)
	// rides the first; a copy of it, made for each other wheel, rides that one.
	for (const FRideSeen& R : RidesSeen)
	{
		UStaticMeshComponent* Own = Parts.FindRef(R.Id);
		for (int32 k = 0; k < R.On.Num(); k++)
		{
			const int32 W = R.On[k].Key;
			if (!WheelModels.IsValidIndex(W) || !WheelModels[W]) continue;
			UStaticMeshComponent* C = nullptr;
			if (k == 0) C = Own;
			else if (UStaticMesh* Mesh = LookMesh(Title, R.On[k].Value))
			{
				// (Named by its place and wheel: copies of one mesh ride several wheels.)
				C = NewObject<UStaticMeshComponent>(this, FName(*FString::Printf(TEXT("%s_on%d"), *R.Id.ToString(), W)));
				C->SetStaticMesh(Mesh);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetupAttachment(WheelModels[W]);
				C->RegisterComponent();
				C->SetVisibility(false);
				RidersOf.FindOrAdd(R.Id).Add(WheelRiders.Add(C));
			}
			if (!C) continue;
			C->AttachToComponent(WheelModels[W], FAttachmentTransformRules::KeepRelativeTransform);
			C->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
			C->SetBoundsScale(1.4f);
		}
		RideShown.Add(R.Id, false);
	}
	// A beam axle rides between the two wheels nearest its ends (its own place along her).
	for (const FAxleSeen& A : AxlesSeen)
	{
		FAxleDraw D;
		D.Mesh = A.Mesh;
		D.Rest = DITruckFrame::ToUnreal(A.At);
		double BestL = 1e9, BestR = 1e9;
		for (int32 i = 0; i < NW; i++)
		{
			const double Dz = FMath::Abs(K.Mounts[size_t(i)].P.z - A.At.z);
			if (Dz > 0.5) continue;
			const bool bLeft = K.Mounts[size_t(i)].P.x < 0; // (her left is the design frame's -x)
			double& Best = bLeft ? BestL : BestR;
			if (Dz < Best)
			{
				Best = Dz;
				(bLeft ? D.L : D.R) = i;
			}
		}
		if (D.L >= 0 && D.R >= 0)
		{
			// Its ends on her hubs. Every axle model is made as she stands on the ground in her design, its ends one
			// wheel radius up; her wheels' own models (and the drums, bearings and shoes about them) are placed at
			// their springs' full droop, a hand lower. Measured against those, the beam rode that much above the
			// drums at every wheel (the person, 0.13.0: "drum brakes still misalign to the base model on scout").
			// Laid so its ends' line is the hubs' line at rest, the beam and the drums stay together as she moves.
			const double Hub = SimPtr->Spec().Wheel.Radius - K.Com.y;
			const double Droop = (WheelRest[D.L].y + WheelRest[D.R].y) * 0.5;
			if (SimPtr->Spec().Wheel.Radius > 0.05) D.Rest = DITruckFrame::ToUnreal(A.At + V3(0.0, Droop - Hub, 0.0));
			Axles.Add(D);
		}
	}
	// Running gear on a wheel: kept where it is from that wheel's hub.
	for (const FCornerSeen& S : CornersSeen) Corners.Add({S.Mesh, S.Wheel, S.At - WheelRest[S.Wheel]});
	return true;
}

TArray<FString> ADITruck::PartsNotShown() const
{
	TArray<FString> Out;
	for (const FName& Id : ComesWith)
	{
		const UStaticMeshComponent* C = PartMesh(Id);
		if (!C || !C->GetStaticMesh()) Out.Add(Id.ToString() + TEXT(" (no mesh)"));
		else if (!PartShown(C)) Out.Add(Id.ToString() + TEXT(" (hidden)"));
		else if (C->bHiddenInGame)
		{
			// (Dented: its twin draws it. The twin must be there and shown.)
			const UProceduralMeshComponent* Twin = DIConditionLook::TwinOf(C);
			if (!Twin || !Twin->GetVisibleFlag() || Twin->bHiddenInGame) Out.Add(Id.ToString() + TEXT(" (dented, its twin not drawn)"));
		}
	}
	return Out;
}

TArray<FString> ADITruck::RoofGaps() const
{
	TArray<FString> Out;
	// (Heights in her root's frame, cm: each part sits at its pivot, turned about the vertical only.)
	auto Span = [this](const TCHAR* Id, double& Lo, double& Hi)
	{
		const UStaticMeshComponent* C = PartMesh(FName(Id));
		if (!C || !C->GetStaticMesh()) return false;
		const FBox B = C->GetStaticMesh()->GetBoundingBox();
		Lo = C->GetRelativeLocation().Z + B.Min.Z;
		Hi = C->GetRelativeLocation().Z + B.Max.Z;
		return true;
	};
	double Under = 0, Top = 0, Lo = 0;
	if (!Span(TEXT("roof"), Under, Top)) return Out;
	for (const TCHAR* Pillar : {TEXT("screenFrame"), TEXT("sideL"), TEXT("sideR"), TEXT("tailWindow")})
		if (Span(Pillar, Lo, Top) && Under - Top > 1.0)
			Out.Add(FString::Printf(TEXT("%s (%.0f mm under it)"), Pillar, (Under - Top) * 10.0));
	return Out;
}

UStaticMeshComponent* ADITruck::PartMesh(FName Id) const
{
	const TObjectPtr<UStaticMeshComponent>* C = Parts.Find(Id);
	return C ? C->Get() : nullptr;
}

void ADITruck::ShowRiders(FName Id, bool bShown)
{
	// (Each on its wheel only while that wheel is on her: a wheel off takes its tread with it.)
	auto Show = [bShown](UStaticMeshComponent* C)
	{
		if (C) C->SetVisibility(bShown && C->GetAttachParent() && C->GetAttachParent()->GetVisibleFlag(), true);
	};
	Show(PartMesh(Id));
	if (const TArray<int32>* Copies = RidersOf.Find(Id))
		for (int32 i : *Copies)
			if (WheelRiders.IsValidIndex(i)) Show(WheelRiders[i]);
}

int32 ADITruck::RidersShown(FName Id) const
{
	int32 N = PartShown(PartMesh(Id)) ? 1 : 0;
	if (const TArray<int32>* Copies = RidersOf.Find(Id))
		for (int32 i : *Copies)
			N += WheelRiders.IsValidIndex(i) && PartShown(WheelRiders[i]) ? 1 : 0;
	return N;
}

USceneComponent* ADITruck::CabFrame()
{
	if (!CabFrameComp)
	{
		CabFrameComp = NewObject<USceneComponent>(this, TEXT("CabFrame"));
		CabFrameComp->SetupAttachment(GetRootComponent());
		CabFrameComp->SetRelativeTransform(FTransform::Identity);
		CabFrameComp->RegisterComponent();
	}
	return CabFrameComp;
}

void ADITruck::ShowPart(FName Id, bool bShown)
{
	if (bool* Ride = RideShown.Find(Id))
	{
		*Ride = bShown;
		ShowRiders(Id, bShown);
		return;
	}
	if (UStaticMeshComponent* C = PartMesh(Id))
	{
		C->SetVisibility(bShown, true);
		// (A part of her body taken off: its shape goes with it, and her mass is worked out again. Only when
		// that changes: shown or hidden every frame (a test holding a part off), her body was rebuilt every
		// frame, 8 Dec.)
		TArray<UBoxComponent*> Pieces;
		PieceBoxes(C, Pieces);
		const bool bHasShape = (Pieces.Num() > 0 ? static_cast<UPrimitiveComponent*>(Pieces[0]) : C)->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
		if (Welded.Contains(C) && bHasShape != bShown)
		{
			PartBody(C, bShown);
			AppliedMass = -1;
			ApplyMass();
		}
	}
	// (A wheel shown again shows what rides on it: put each upgrade riding her wheels back as it is.)
	if (bShown && !RideShown.IsEmpty() && Id.ToString().StartsWith(TEXT("wheel")))
		for (const TPair<FName, bool>& R : RideShown) ShowRiders(R.Key, R.Value);
}

V3 ADITruck::DoorDesign() const
{
	if (!SimPtr) return V3();
	const DeadIronSim::VehicleSpec& T = SimPtr->Spec();
	return V3(-(T.Front.HalfTrack + T.Wheel.Width * 0.5 + 0.9), 0.0, T.Front.Z + T.Wheel.Radius + 0.5);
}

bool ADITruck::NearDoor(const FVector& At) const
{
	if (!SimPtr || IsTrailer()) return false;
	const FVector DoorAt = DoorPoint();
	return FVector::Dist2D(DoorAt, At) < DoorReach * 100.0 && FMath::Abs(DoorAt.Z - At.Z) < 300.0;
}

FVector ADITruck::DoorPoint() const
{
	if (!SimPtr) return GetActorLocation();
	// Her pose as drawn (both sides): the door's spot from her root.
	const V3 Door = DoorDesign() - SimPtr->Kit().Com;
	return GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(V3(Door.x, 0.0, Door.z)));
}

// ---- the host's tick ----

void ADITruck::BeginSimTick()
{
	if (!State || !SimPtr) return;
	DeadIronSim::TruckState& S = *State;
	const int32 Top = int32(SimPtr->Spec().Gearbox.Gears.size()) - 2;
	S.Throttle = FMath::Clamp(double(Applied.Throttle), 0.0, 1.0);
	S.Brake = FMath::Clamp(double(Applied.Brake), 0.0, 1.0);
	// (On tracks the wheel's steer moves her two levers, unless one is held back by hand: Truck.h.)
	S.Steer = FMath::Clamp(double(Applied.Steer), -1.0, 1.0);
	DeadIronSim::SteerFromControls(S, S.Steer, FMath::Clamp(double(Applied.LeverL), 0.0, 1.0), FMath::Clamp(double(Applied.LeverR), 0.0, 1.0));
	S.HandThrottle = FMath::Clamp(double(Applied.HandThrottle), 0.0, 1.0);
	S.Gear = FMath::Clamp(int32(Applied.Gear), -1, FMath::Max(Top, 0));
	// (Engine plan E6, Shift.inl) Her clutch: the game's, or her driver's own.
	S.ClutchPedal = Applied.Clutch < 0.f ? -1.0 : FMath::Clamp(double(Applied.Clutch), 0.0, 1.0);
	S.ClutchManual = Applied.bClutchManual;
	S.Range = Applied.Range ? 1 : 0;
	S.CtisLever = FMath::Clamp(int32(Applied.Ctis), -1, 1);
	S.Lights = Applied.bLights;
	S.WorkLights = Applied.bWorkLights;
	S.Heater = Applied.bHeater;
	S.Searchlight = Applied.bSearchlight;
	S.Beacons = Applied.bBeacons;
	S.Blade = Applied.bBlade;
	S.Spade = Applied.bSpade;
	S.Handbrake = Applied.bHandbrake;
	S.FourWD = Applied.bFourWD;
	S.DiffLock = Applied.bDiffLock;
	S.Master = Applied.bMaster;
	S.Starter = Applied.bStarter;
	S.Stop = Applied.bStop;
}

void ADITruck::EndSimTick(int32 Tick)
{
	if (!State) return;
	const DeadIronSim::TruckState& S = *State;
	PrevPos = CurPos;
	PrevRot = CurRot;
	PrevSnap = Snap;
	CurPos = DITruckFrame::ToUnreal(S.Pos);
	CurRot = DITruckFrame::ToUnreal(S.Rot);
	if (bGlide)
	{
		// (DISmoothTest) Along her line, a tick's travel at a time; her sim held there, still.
		const UDITruckSubsystem* Ts = UDITruckSubsystem::Get(this);
		const double Rate = Ts ? double(Ts->TickRate()) : 60.0;
		CurPos = GlideFrom + GlideVel * (double(GlideTicks++) / Rate);
		CurRot = GlideRot;
		State->Pos = DITruckFrame::FromUnreal(CurPos);
		State->Vel = DeadIronSim::V3();
	}
	// (Others' work on her that is stepped with her: Fix/'s booster leads and gauges.)
	OnSimTicked.Broadcast(this);
	if (S.Events)
	{
		MulticastEvents(int32(S.Events));
		State->Events = 0;
	}
	Snap.Tick = Tick;
	Snap.Pos = CurPos;
	Snap.Rot = CurRot;
	Snap.Vel = DITruckFrame::DirToUnreal(S.Vel) * 100.0;
	const int32 N = int32(S.Wheels.size());
	Snap.Spring.SetNum(N);
	Snap.Spin.SetNum(N);
	Snap.WheelSteer.SetNum(N);
	Snap.TyreFlat.SetNum(N);
	Snap.TyreSag.SetNum(N);
	Snap.WaterCm.SetNum(N);
	Snap.SinkCm.SetNum(N);
	Snap.Soft.SetNum(N);
	auto Cm = [](double M) { return uint8(FMath::Clamp(FMath::RoundToInt(M * 100.0), 0, 255)); };
	const DeadIronSim::VehicleSpec& Spec = SimPtr->Spec();
	DeadIronLook::FTyreIn Tyre;
	Tyre.Radius = Spec.Wheel.Radius;
	Tyre.Width = Spec.Wheel.Width;
	Tyre.FlatDrop = Spec.Tyre.FlatDrop;
	Tyre.StaticLoad = Spec.Mass * 9.81 / FMath::Max(N, 1);
	for (int32 i = 0; i < N; i++)
	{
		const DeadIronSim::WheelState& Wh = S.Wheels[size_t(i)];
		Snap.Spring[i] = float(Wh.Length);
		Snap.Spin[i] = float(Wh.Omega);
		Snap.WheelSteer[i] = float(Wh.Steer);
		Tyre.Pressure = Wh.Pressure;
		Tyre.Load = Wh.Load;
		Tyre.Contact = Wh.Contact;
		const DeadIronLook::FTyreSquash Sq = DeadIronLook::Squash(Tyre);
		Snap.TyreFlat[i] = DeadIronLook::ToMm(Sq.Flat);
		Snap.TyreSag[i] = DeadIronLook::ToMm(Sq.Sag);
		Snap.WaterCm[i] = Cm(Wh.WaterDepth);
		Snap.SinkCm[i] = Cm(Wh.Sink);
		Snap.Soft[i] = uint8(FMath::Clamp(FMath::RoundToInt(Wh.Soft * 255.0), 0, 255));
	}
	Snap.WaterLineCm = Cm(S.WaterLine);
	Snap.WadingCm = Cm(S.Wading);
	Snap.BowCm = Cm(S.Bow);
	Snap.Flooded = uint8(FMath::Clamp(FMath::RoundToInt(S.Flooded * 255.0), 0, 255));
	Snap.Rpm = float(S.Engine.Rpm);
	Snap.Speed = float(S.Speed);
	Snap.Controls = Applied;
	Snap.Controls.Gear = int8(S.Gear);
	Snap.Controls.Range = uint8(S.Range ? 1 : 0);   // (as she is: the HUD's RATIO)
	Snap.bRunning = S.Engine.Running;
	Snap.bCranking = S.Engine.Cranking;
	Snap.Force = FVector(LastForce.x, LastForce.y, LastForce.z);
	Snap.Torque = FVector(LastTorque.x, LastTorque.y, LastTorque.z);
	Snap.MassKg = float(SimPtr->BodyMass(S));
	// (What has come off her or gone on since: her body's mass to match.)
	ApplyMass();
}

void ADITruck::ShowHost(float Alpha)
{
	if (!State) return;
	const FVector Pos = FMath::Lerp(PrevPos, CurPos, double(Alpha));
	const FQuat Rot = FQuat::Slerp(PrevRot, CurRot, Alpha);
	const UWorld* W = GetWorld();
	const float Dt = W ? W->GetDeltaSeconds() : 0.f;
	// (Her wheels, springs, steering and tyres between her last two ticks, as her body: the snapshots
	// everyone else sees. Before 0.7.2 they jumped a tick at a time under a body drawn smoothly.)
	DrawBetween(PrevSnap, Snap, Alpha, Pos, Rot, Dt);
	FollowChase(Dt);
}

void ADITruck::TestView(bool bCab)
{
	FDISettings::Get().DrivingView = bCab ? 0 : 1;
	ApplyView(bCab);
}

void ADITruck::TestGlide(const FVector& From, const FVector& Vel, float Yaw)
{
	// (Held on her line by the test, not Chaos: her body kinematic while she glides.)
	if (Root) Root->SetSimulatePhysics(false);
	bGlide = true;
	GlideFrom = From;
	GlideVel = Vel;
	GlideRot = FRotator(0.f, Yaw, 0.f).Quaternion();
	GlideTicks = 0;
}

void ADITruck::StopGlide()
{
	bGlide = false;
	if (!bOnDeck) BackToChaos();
}

void ADITruck::BackToChaos()
{
	if (Root && SimPtr && !Root->IsSimulatingPhysics())
	{
		Root->SetSimulatePhysics(true);
		for (UStaticMeshComponent* C : Welded) PartBody(C, C == Body || PartShown(C));
		AppliedMass = -1;
		ApplyMass();
		// (Where her sim has her, at its speed: let off a deck rolling, she goes on rolling.)
		PhysSync.bWrite = true;
	}
}

void ADITruck::HoldOnDeck(bool bHold)
{
	if (bHold)
	{
		// (Only a Chaos truck: a guest's is kinematic already, and -DITrucksNoChaos has none.)
		if (bOnDeck || !Root || !Root->IsSimulatingPhysics()) return;
		bOnDeck = true;
		Root->SetSimulatePhysics(false);
		bResting = false;
		StillSubsteps = 0;
		return;
	}
	if (!bOnDeck) return;
	bOnDeck = false;
	if (!bGlide) BackToChaos();
}

void ADITruck::FollowChase(float Dt)
{
	// (Only the chase view stands its arm by itself: ApplyView. In the cab it rides her at her eye.)
	if (!Arm || bCabView || !Arm->IsUsingAbsoluteLocation()) return;
	constexpr double LagRate = 8.0;     // 1/s: as the spring arm's CameraLagSpeed was
	constexpr double SnapCm = 2000.0;   // a jump further than this is a move (righted, fetched): no trailing
	const FVector P = GetActorLocation();
	const DeadIronSmooth::V3 At = ChaseTrail.Step(DeadIronSmooth::V3(P.X, P.Y, P.Z), double(Dt), LagRate, SnapCm);
	Arm->SetWorldLocation(FVector(At.x, At.y, At.z));
}

bool ADITruck::IsWheelMesh(const UPrimitiveComponent* C) const
{
	for (const TObjectPtr<UStaticMeshComponent>& W : WheelMeshes)
		if (C && W.Get() == C) return true;
	return false;
}

FTransform ADITruck::DesignFrame() const
{
	const DeadIronSim::V3 Com = SimPtr ? SimPtr->Kit().Com : DeadIronSim::V3();
	return FTransform(FQuat::Identity, DITruckFrame::ToUnreal(-Com)) * GetActorTransform();
}

void ADITruck::MulticastEvents_Implementation(int32 Events)
{
	// (The engine's and truck's sounds hang on these: start, stall, stop, the solenoid's click, a clunk, a knock, boiling, the winch slipping: Fix/DIEngineAudio.)
	OnEvents.Broadcast(Events);
}

// ---- drawing ----

void ADITruck::Draw(const FVector& Pos, const FQuat& Rot, TArrayView<const float> Spring, TArrayView<const float> Steer, TArrayView<const float> Spin, float Rpm, float Speed, float Dt,
				   TArrayView<const float> Flat, TArrayView<const float> Sag)
{
	if (!SimPtr) return;
	// (A Chaos body is where Chaos has her: only a truck held by the sim alone is put where it says.)
	if (!UsesPhysicsBody()) SetActorLocationAndRotation(Pos, Rot, false, nullptr, ETeleportType::TeleportPhysics);
	if (Drawing) ShownWater = {Drawing->WaterLineCm / 100.f, Drawing->WadingCm / 100.f, Drawing->BowCm / 100.f, Drawing->Flooded / 255.f};
	const DeadIronSim::TruckKit& K = SimPtr->Kit();
	const int32 NW = FMath::Min(WheelMeshes.Num(), int32(K.Mounts.size()));
	TArray<V3, TInlineAllocator<12>> Centres;
	Centres.SetNum(NW);
	Drawn.SetNum(NW);
	const double Radius = SimPtr->Spec().Wheel.Radius;
	const double HalfWidth = SimPtr->Spec().Wheel.Width * 0.5;
	const float MaxLen = float(SimPtr->Spec().Suspension.HangLength());
	const FVector Down = -Rot.GetUpVector();
	for (int32 i = 0; i < NW; i++)
	{
		const float Len = i < Spring.Num() ? Spring[i] : float(SimPtr->RestLengthOf(size_t(i)));
		const float St = i < Steer.Num() ? Steer[i] : 0.f;
		// (A parked wheel's spin reads a millionth of a radian a second, not quite nothing: turned by it, the wheel
		// "moved" now and then and its sun shadow was thrown out of the cache and drawn again (14 Dec shed profile).
		// Under a thousandth of a radian a second, half a millimetre a second at the tread, it stands still.)
		if (i < Spin.Num() && i < SpinAngle.Num() && FMath::Abs(Spin[i]) >= 1e-3f) SpinAngle[i] = FMath::Fmod(SpinAngle[i] + Spin[i] * Dt, 2.f * UE_PI);
		// Her wheel's centre is down her spring's line from its top; turned by the steering (+ to her
		// right is a turn the sim's way about -y) and rolling (forward is about -x).
		// Her tyre's squash (Docs/VehicleLook.md): the hub drawn lower by its give under load (the sim's
		// drop for low pressure is in her spring already), the tread flattened by both onto the ground.
		const double TyreFlat = i < Flat.Num() ? double(Flat[i]) : 0.0;
		const double TyreSag = i < Sag.Num() ? double(Sag[i]) : 0.0;
		Centres[i] = K.Mounts[size_t(i)].P - V3(0.0, Len + TyreSag, 0.0);
		const Quat Turn = Quat::FromAxisAngle(V3(0, 1, 0), -St);
		// What the mud and the marks read: her foot under the hub (where the squashed tread meets the
		// ground), her heading there, the tread's slip.
		FDIDrawnWheel& D = Drawn[i];
		D.Foot = GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(Centres[i] - V3(0.0, Radius - TyreFlat - TyreSag, 0.0)));
		D.Forward = Rot.RotateVector(DITruckFrame::DirToUnreal(V3(0, 0, -1).Rotated(Turn))).GetSafeNormal();
		D.Hub = GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(Centres[i]));
		D.Spin = i < Spin.Num() ? Spin[i] : 0.f;
		D.Radius = float(Radius);
		D.Width = float(HalfWidth * 2.0);
		if (State && size_t(i) < State->Wheels.size())
		{
			D.Slip = float(State->Wheels[size_t(i)].Slip);
			D.bContact = State->Wheels[size_t(i)].Contact;
		}
		else
		{
			D.Slip = (i < Spin.Num() ? Spin[i] : 0.f) * float(Radius) - Speed;
			D.bContact = Len < MaxLen - 0.005f;
		}
		// (In water, and the ground under it: the snapshot being drawn, whole cm.)
		if (Drawing)
		{
			D.WaterDepth = Drawing->WaterCm.IsValidIndex(i) ? Drawing->WaterCm[i] / 100.f : 0.f;
			D.Sink = Drawing->SinkCm.IsValidIndex(i) ? Drawing->SinkCm[i] / 100.f : 0.f;
			D.Soft = Drawing->Soft.IsValidIndex(i) ? Drawing->Soft[i] / 255.f : 0.f;
		}
		if (!WheelMeshes[i]) continue;
		const Quat Q = Quat::Mul(Turn, Quat::FromAxisAngle(V3(1, 0, 0), i < SpinAngle.Num() ? -SpinAngle[i] : 0.f));
		WheelMeshes[i]->SetRelativeLocationAndRotation(DITruckFrame::ToUnreal(Centres[i]), DITruckFrame::ToUnreal(Q) * WheelBase[i]);
		if (WheelSquashes.IsValidIndex(i) && WheelSquashes[i])
		{
			// The rubber's shader reads these (custom primitive data 0-9, Tools/ue_build_vehicle_materials.py).
			const double Defl = TyreFlat + TyreSag;
			// (The pressure from the drawn Flat, the sim's own drop for it: the snapshot carries no pressure.)
			const double Bulge = DeadIronLook::BulgeOf(Defl, HalfWidth * 2.0, DeadIronLook::SectionOf(Radius, HalfWidth * 2.0),
				DeadIronLook::PressureOf(TyreFlat, SimPtr->Spec().Tyre.FlatDrop));
			const FVector Axle = Rot.RotateVector(DITruckFrame::DirToUnreal(V3(1, 0, 0).Rotated(Turn))).GetSafeNormal();
			UStaticMeshComponent* Wm = WheelMeshes[i];
			Wm->SetCustomPrimitiveDataVector4(0, FVector4(Down.X, Down.Y, Down.Z, Radius * 100.0));
			Wm->SetCustomPrimitiveDataVector4(4, FVector4(Axle.X, Axle.Y, Axle.Z, HalfWidth * 100.0));
			Wm->SetCustomPrimitiveDataFloat(8, float(Defl * 100.0));
			Wm->SetCustomPrimitiveDataFloat(9, float(Bulge * 100.0));
		}
	}
	// Her brake drums, bearings, shoes and the like: with their wheel's hub, turned with its steering.
	for (const FCornerDraw& Cd : Corners)
	{
		if (!Cd.Mesh || !Centres.IsValidIndex(Cd.Wheel)) continue;
		const Quat Turn = Quat::FromAxisAngle(V3(0, 1, 0), Cd.Wheel < Steer.Num() ? -Steer[Cd.Wheel] : 0.f);
		Cd.Mesh->SetRelativeLocationAndRotation(DITruckFrame::ToUnreal(Centres[Cd.Wheel] + Cd.Offset.Rotated(Turn)), DITruckFrame::ToUnreal(Turn) * HalfRound);
	}
	// A beam axle: a rigid beam from one wheel's hub to the other's, so its ends (the brake backing plates, the
	// swivels) stay on the hubs the drums ride on. (The person, build 26: the drum hung well below its backing
	// plate with the wheel off and that corner jacked: the beam had only been moved by its wheels' mean rise
	// and rolled about its own pivot, which isn't on the hubs' line.) Worked in her own Unreal frame: the
	// line between the hubs at rest turned and moved onto the line between them now.
	for (const FAxleDraw& A : Axles)
	{
		if (A.L >= NW || A.R >= NW || !WheelRest.IsValidIndex(A.L) || !WheelRest.IsValidIndex(A.R)) continue;
		const FVector RestL = DITruckFrame::ToUnreal(WheelRest[A.L]), RestR = DITruckFrame::ToUnreal(WheelRest[A.R]);
		const FVector NowL = DITruckFrame::ToUnreal(Centres[A.L]), NowR = DITruckFrame::ToUnreal(Centres[A.R]);
		const FVector RestDir = (RestR - RestL).GetSafeNormal(), NowDir = (NowR - NowL).GetSafeNormal();
		const FQuat Tilt = (RestDir.IsNearlyZero() || NowDir.IsNearlyZero()) ? FQuat::Identity : FQuat::FindBetweenNormals(RestDir, NowDir);
		const FVector RestMid = (RestL + RestR) * 0.5, NowMid = (NowL + NowR) * 0.5;
		A.Mesh->SetRelativeLocationAndRotation(NowMid + Tilt.RotateVector(A.Rest - RestMid), Tilt * HalfRound);
	}
	// Her fan on her crank's speed (about her length).
	if (Fan)
	{
		FanAngle = FMath::Fmod(FanAngle + Rpm * (float(UE_TWO_PI) / 60.f) * Dt, float(UE_TWO_PI));
		Fan->SetRelativeRotation(DITruckFrame::ToUnreal(Quat::FromAxisAngle(V3(0, 0, 1), FanAngle)) * HalfRound);
	}
	DrawTrackGear(TArrayView<const V3>(Centres.GetData(), NW), Spin, Dt);
	DrawLevers(Dt);
}

// ---- a tracked vehicle's running gear (Sim/Vehicle/TrackRun.h) ----

void ADITruck::BuildTrackGear(const TSharedPtr<FJsonObject>& Part, const FString& Id, UInstancedStaticMeshComponent* C)
{
	if (!C || !SimPtr || !Part) return;
	const TSharedPtr<FJsonObject>* In = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Ms = nullptr;
	if (!Part->TryGetObjectField(TEXT("instances"), In) || !In || !(*In)->TryGetArrayField(TEXT("matrices"), Ms)) return;
	const DeadIronSim::TruckKit& K = SimPtr->Kit();
	const bool bWheels = Id == TEXT("roadWheel"), bPlates = Id == TEXT("trackPlate");
	std::vector<V3> Plates[2];
	std::vector<double> Pitch[2];
	for (const TSharedPtr<FJsonValue>& MV : *Ms)
	{
		const TArray<TSharedPtr<FJsonValue>>* MA = nullptr;
		if (!MV->TryGetArray(MA) || MA->Num() < 16) continue;
		double m[16];
		for (int32 i = 0; i < 16; i++) m[i] = (*MA)[i]->AsNumber();
		// (glTF to her design frame: x and z reversed; a copy's turn about glTF's y is the same about hers.)
		const V3 Design(-m[12], m[13], -m[14]);
		const V3 At = Design - K.Com;
		if (bPlates)
		{
			const int32 S = Design.x < 0 ? 0 : 1; // (her left is the design frame's -x)
			Plates[S].push_back(Design);
			Pitch[S].push_back(DeadIronSim::PlatePitchFromGltf(m));
			PlateSide.Add(S);
			PlateAt.Add(int32(Plates[S].size()) - 1);
			C->AddInstance(FTransform(DITruckFrame::ToUnreal(Quat::FromAxisAngle(V3(1, 0, 0), Pitch[S].back())) * HalfRound, DITruckFrame::ToUnreal(At)));
			continue;
		}
		const Quat Turn = Quat::FromAxisAngle(V3(0, 1, 0), FMath::Atan2(-m[2], m[0]));
		C->AddInstance(FTransform(DITruckFrame::ToUnreal(Turn) * HalfRound, DITruckFrame::ToUnreal(At)));
		if (!bWheels) continue;
		// Which of the sim's wheels it is: the nearest along her and on her side.
		int32 Best = -1;
		double BestD = 1e9;
		for (int32 i = 0; i < int32(K.Mounts.size()); i++)
		{
			const V3& Mp = K.Mounts[size_t(i)].P;
			if ((Mp.x < 0) != (At.x < 0)) continue;
			const double D = FMath::Abs(Mp.z - At.z);
			if (D < BestD) { BestD = D; Best = i; }
		}
		RoadWheelOf.Add(Best);
		RoadWheelRest.Add(At);
		RoadWheelTurn.Add(Turn);
	}
	if (!bPlates) return;
	// Each track's loop, about the sim's own road wheels on that side at rest (design frame from the ground).
	for (int32 S = 0; S < 2; S++)
	{
		std::vector<V3> Wheels;
		RunWheels[S].Reset();
		for (int32 i = 0; i < int32(K.Mounts.size()); i++)
		{
			const V3& Mp = K.Mounts[size_t(i)].P;
			if ((Mp.x < 0) != (S == 0)) continue;
			RunWheels[S].Add(i);
			Wheels.push_back(Mp + K.Com - V3(0.0, SimPtr->RestLengthOf(size_t(i)), 0.0));
		}
		if (!Runs[S].Build(Plates[S], Pitch[S], Wheels))
			{ UE_LOG(LogDITruckModel, Warning, TEXT("%s: her %s track's plates make no loop (%d plates)"), *Kind.ToString(), S ? TEXT("right") : TEXT("left"), int32(Plates[S].size())); }
	}
}

void ADITruck::DrawTrackGear(TArrayView<const V3> Centres, TArrayView<const float> Spin, float Dt)
{
	if (!SimPtr || (!RoadWheelCopies && !PlateCopies)) return;
	const DeadIronSim::TruckKit& K = SimPtr->Kit();
	const double Radius = SimPtr->Spec().Wheel.Radius;
	// Each road wheel: risen as its sim wheel has from rest, turning at its spin.
	if (RoadWheelCopies && RoadWheelOf.Num() == RoadWheelCopies->GetInstanceCount())
	{
		CopyScratch.SetNum(RoadWheelOf.Num());
		for (int32 c = 0; c < RoadWheelOf.Num(); c++)
		{
			const int32 W = RoadWheelOf[c];
			V3 At = RoadWheelRest[c];
			double Angle = 0;
			if (Centres.IsValidIndex(W))
			{
				At.y += Centres[W].y - (K.Mounts[size_t(W)].P.y - SimPtr->RestLengthOf(size_t(W)));
				Angle = SpinAngle.IsValidIndex(W) ? SpinAngle[W] : 0.f;
			}
			const Quat Q = Quat::Mul(Quat::FromAxisAngle(V3(1, 0, 0), -Angle), RoadWheelTurn[c]);
			CopyScratch[c] = FTransform(DITruckFrame::ToUnreal(Q) * HalfRound, DITruckFrame::ToUnreal(At));
		}
		RoadWheelCopies->BatchUpdateInstancesTransforms(0, CopyScratch, false, true, false);
	}
	if (!PlateCopies || PlateSide.Num() != PlateCopies->GetInstanceCount()) return;
	// Each track runs at its road wheels' mean surface speed (one track, one speed), its lower run on them.
	std::vector<double> Rise[2];
	for (int32 S = 0; S < 2; S++)
	{
		double Sum = 0;
		int32 N = 0;
		for (int32 W : RunWheels[S])
		{
			const bool bOk = Centres.IsValidIndex(W);
			Rise[S].push_back(bOk ? Centres[W].y - (K.Mounts[size_t(W)].P.y - SimPtr->RestLengthOf(size_t(W))) : 0.0);
			if (Spin.IsValidIndex(W))
			{
				Sum += Spin[W];
				N++;
			}
		}
		const double Loop = Runs[S].Length();
		if (N && Loop > 0) TrackTravel[S] = FMath::Fmod(TrackTravel[S] + Sum / N * Radius * Dt, Loop);
	}
	// (What rides the plates, while it is on her: the right track's turned round about the plate's own y.)
	UInstancedStaticMeshComponent* PlateRiders[2] = {PlateRiderL, PlateRiderR};
	const bool bRiders = PlateRiderL && PlateRiderL->GetVisibleFlag();
	RiderScratch[0].Reset();
	RiderScratch[1].Reset();
	const Quat Round = Quat::FromAxisAngle(V3(0, 1, 0), UE_DOUBLE_PI);
	CopyScratch.SetNum(PlateSide.Num());
	for (int32 c = 0; c < PlateSide.Num(); c++)
	{
		const int32 S = PlateSide[c];
		V3 At;
		double Pitch = 0;
		Runs[S].Pose(PlateAt[c], TrackTravel[S], Rise[S], At, Pitch);
		const Quat Q = Quat::FromAxisAngle(V3(1, 0, 0), Pitch);
		const FVector Loc = DITruckFrame::ToUnreal(At - K.Com);
		CopyScratch[c] = FTransform(DITruckFrame::ToUnreal(Q) * HalfRound, Loc);
		if (bRiders) RiderScratch[S].Add(FTransform(DITruckFrame::ToUnreal(S ? Quat::Mul(Q, Round) : Q) * HalfRound, Loc));
	}
	PlateCopies->BatchUpdateInstancesTransforms(0, CopyScratch, false, true, false);
	for (int32 S = 0; bRiders && S < 2; S++)
	{
		UInstancedStaticMeshComponent* R = PlateRiders[S];
		if (!R) continue;
		// (Made as many as her plates on that track the first time it is drawn; laid at her root, as hers are.)
		if (R->GetInstanceCount() != RiderScratch[S].Num())
		{
			R->ClearInstances();
			R->AddInstances(RiderScratch[S], false);
		}
		else R->BatchUpdateInstancesTransforms(0, RiderScratch[S], false, true, false);
	}
}

// ---- her levers (Sim/Dash/Levers.h, Docs/Dash.md) ----

void ADITruck::BuildLevers(const FString& Title)
{
	for (UStaticMeshComponent* C : LeverMeshes)
		if (C) C->DestroyComponent();
	LeverMeshes.Reset();
	LeverDraws.Reset();
	std::vector<DeadIronDash::CabLever> List;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles") / Kind.ToString() / TEXT("vehicle.json"));
	if (!DeadIronDash::ReadLeversFile(TCHAR_TO_UTF8(*Path), List) || List.empty()) return;
	const V3 Com = SimPtr ? SimPtr->Kit().Com : V3();
	TArray<FString> Missing;
	for (const DeadIronDash::CabLever& L : List)
	{
		const FString Mesh = UTF8_TO_TCHAR(L.Mesh.c_str());
		UStaticMesh* Asset = LookMesh(Title, Mesh);
		if (!Asset)
		{
			Missing.Add(Mesh);
			continue;
		}
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, FName(*Mesh));
		C->SetStaticMesh(Asset);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(Root);
		C->SetRelativeLocationAndRotation(DITruckFrame::ToUnreal(L.Pivot - Com), HalfRound);
		C->ComponentTags.Add(FName(TEXT("DIMudCab")));   // (the mud's: none in her cab, Docs/Mud.md)
		C->RegisterComponent();
		LeverMeshes.Add(C);
		FLeverDraw D;
		D.Def = L;
		D.Mesh = C;
		D.Rest = DITruckFrame::ToUnreal(L.Pivot - Com);
		LeverDraws.Add(D);
	}
	if (!Missing.IsEmpty())
		{ UE_LOG(LogDITruckModel, Warning, TEXT("%s: %d of her levers not imported under /Game/Vehicles/%s (Tools/vehicles/ue_import_vehicles.py): %s"), *Kind.ToString(), Missing.Num(), *Title, *FString::Join(Missing, TEXT(", "))); }
}

double ADITruck::LeverValue(const DeadIronDash::CabLever& L) const
{
	// Her driver's own levers as they are set here (no wait for the host); everyone else's as the host says.
	const FDITruckControls& C = IsLocallyControlled() ? Want : Snap.Controls;
	const std::string& Id = L.Id;
	if (Id == "gear") return C.Gear;
	if (Id == "range") return C.Range;
	if (Id == "fourWD") return C.bFourWD ? 1.0 : 0.0;
	if (Id == "diffLock") return C.bDiffLock ? 1.0 : 0.0;
	if (Id == "handbrake") return C.bHandbrake ? 1.0 : 0.0;
	if (Id == "handThrottle") return C.HandThrottle;
	if (Id == "ctis") return C.Ctis;
	if (Id == "winch") return GripWinch;
	// Her dash switches, knobs and buttons (Docs/CabInteriors.md): flicked, turned, pulled and pressed as set.
	if (Id == "master") return C.bMaster ? 1.0 : 0.0;
	if (Id == "lamps") return C.bLights ? 1.0 : 0.0;
	if (Id == "cabLight") return C.bCabLight ? 1.0 : 0.0;
	if (Id == "wipers") return C.bWipers ? 1.0 : 0.0;
	if (Id == "workLights") return C.bWorkLights ? 1.0 : 0.0;
	if (Id == "heater") return C.bHeater ? 1.0 : 0.0;
	if (Id == "searchlight") return C.bSearchlight ? 1.0 : 0.0;
	if (Id == "beacons") return C.bBeacons ? 1.0 : 0.0;
	if (Id == "stop") return C.bStop ? 1.0 : 0.0;
	if (Id == "starter") return C.bStarter ? 1.0 : 0.0;
	// (A tank's steering levers: as held by hand, else as the steer moves them, Dead Iron's `steer` intent.)
	if (Id == "leverL") return C.LeverL > 0.f || C.LeverR > 0.f ? C.LeverL : FMath::Max(0.f, -C.Steer);
	if (Id == "leverR") return C.LeverL > 0.f || C.LeverR > 0.f ? C.LeverR : FMath::Max(0.f, C.Steer);
	return 0.0;
}

void ADITruck::DrawLevers(float Dt)
{
	for (FLeverDraw& D : LeverDraws)
	{
		if (!D.Mesh) continue;
		const DeadIronDash::LeverPose Set = DeadIronDash::PoseFor(D.Def, LeverValue(D.Def));
		D.Pose = D.bPosed ? DeadIronDash::StepPose(D.Def, D.Pose, Set, Dt) : Set;
		D.bPosed = true;
		D.Mesh->SetRelativeRotation(DITruckFrame::ToUnreal(DeadIronDash::LeverTurn(D.Def, D.Pose)) * HalfRound);
		if (D.Def.Control == DeadIronDash::ELever::Pull)
			D.Mesh->SetRelativeLocation(D.Rest + DITruckFrame::ToUnreal(DeadIronDash::LeverSlide(D.Def, D.Pose)));
	}
}

bool ADITruck::LeverSlideNow(const FString& Id, float& OutCm) const
{
	for (const FLeverDraw& D : LeverDraws)
		if (D.Mesh && Id == UTF8_TO_TCHAR(D.Def.Id.c_str()))
		{
			OutCm = float(FVector::Dist(D.Mesh->GetRelativeLocation(), D.Rest));
			return D.Def.Control == DeadIronDash::ELever::Pull;
		}
	return false;
}

bool ADITruck::CabControlNow(const std::string& Id, DeadIronSim::CabControl& Out) const
{
	const DeadIronSim::CabSeat* S = Seat();
	const DeadIronSim::CabControl* C = S ? S->Find(Id) : nullptr;
	if (!C) return false;
	Out = *C;
	for (const FLeverDraw& D : LeverDraws)
		if (D.bPosed && D.Def.Id == Id) DeadIronDash::LiveLever(Out, C->At, D.Def, D.Pose);
	return true;
}

TArray<FString> ADITruck::LeverIds() const
{
	TArray<FString> Out;
	for (const FLeverDraw& D : LeverDraws) Out.Add(UTF8_TO_TCHAR(D.Def.Id.c_str()));
	return Out;
}

bool ADITruck::LeverTurnNow(const FString& Id, FQuat& Out) const
{
	for (const FLeverDraw& D : LeverDraws)
		if (D.Mesh && Id == UTF8_TO_TCHAR(D.Def.Id.c_str()))
		{
			// (Read off the mesh itself: how it stands turned from as it was imported, upright.)
			Out = (D.Mesh->GetRelativeTransform().GetRotation() * HalfRound.Inverse()).GetNormalized();
			return true;
		}
	return false;
}

void ADITruck::OnRep_Kind()
{
	bKindArrived = true;
	if (bBuilt && SimPtr && UDITruckSubsystem::Get(this) && UDITruckSubsystem::Get(this)->SimOf(Kind) != SimPtr)
	{
		UE_LOG(LogDITruckModel, Warning, TEXT("%s: its kind (%s) came after it was built: drawn as the wrong kind"), *GetName(), *Kind.ToString());
	}
	if (!bBuilt && HasActorBegunPlay()) Build();
}

bool ADITruck::KindKnown(float DeltaSeconds)
{
	// (A truck placed in the level is the same on every machine; and if the host's word never comes, after
	// a few seconds she is built as she is rather than not at all.)
	if (HasAuthority() || bKindArrived || IsNetStartupActor()) return true;
	KindWait += DeltaSeconds;
	return KindWait > 5.f;
}

void ADITruck::OnRep_Snap()
{
	// (A guest's Chaos body is driven by these between the host's corrections: Docs/TruckPhysics.md.)
	LastForce = V3(Snap.Force.X, Snap.Force.Y, Snap.Force.Z);
	LastTorque = V3(Snap.Torque.X, Snap.Torque.Y, Snap.Torque.Z);
	ApplyMass();
	// Kept in tick order; a late one older than the oldest kept is dropped.
	int32 At = Buffer.Num();
	while (At > 0 && Buffer[At - 1].Tick >= Snap.Tick) At--;
	if (At < Buffer.Num() && Buffer[At].Tick == Snap.Tick) return;
	Buffer.Insert(Snap, At);
	while (Buffer.Num() > MostBuffered) Buffer.RemoveAt(0);
}

void ADITruck::ShowClient(float DeltaSeconds)
{
	if (Buffer.Num() == 0) return;
	const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const double Rate = Trucks ? Trucks->TickRate() : 60.0;
	const double Newest = Buffer.Last().Tick;
	const double Aim = Newest - ShowBehind;
	if (RenderTick < 0 || RenderTick < Newest - 4 * ShowBehind || RenderTick > Newest) RenderTick = Aim;
	// Running a little fast or slow to stay the same way behind the newest (the host's ticks arrive unevenly).
	else RenderTick += DeltaSeconds * Rate * FMath::Clamp(1.0 + 0.1 * (RenderTick < Aim ? 1.0 : -1.0) * FMath::Min(1.0, FMath::Abs(Aim - RenderTick) / ShowBehind), 0.9, 1.1);
	RenderTick = FMath::Min(RenderTick, Newest);

	int32 B = 0;
	while (B < Buffer.Num() - 1 && Buffer[B].Tick < RenderTick) B++;
	const FDITruckSnap& Sb = Buffer[B];
	const FDITruckSnap& Sa = Buffer[FMath::Max(B - 1, 0)];
	const double Span = double(Sb.Tick - Sa.Tick);
	const float A = Span > 0 ? float(FMath::Clamp((RenderTick - Sa.Tick) / Span, 0.0, 1.0)) : 1.f;
	DrawBetween(Sa, Sb, A, FMath::Lerp(Sa.Pos, Sb.Pos, double(A)), FQuat::Slerp(Sa.Rot, Sb.Rot, A), DeltaSeconds);
	FollowChase(DeltaSeconds);
}

void ADITruck::DrawBetween(const FDITruckSnap& Sa, const FDITruckSnap& Sb, float A, const FVector& Pos, const FQuat& Rot, float DeltaSeconds)
{
	// Each of her wheels' numbers A of the way from Sa's to Sb's (Sb's alone where Sa has none yet).
	auto Between = [A](const TArray<float>& From, const TArray<float>& To, TArray<float, TInlineAllocator<12>>& Out) {
		Out.SetNum(To.Num());
		for (int32 i = 0; i < To.Num(); i++) Out[i] = From.Num() == To.Num() ? FMath::Lerp(From[i], To[i], A) : To[i];
	};
	TArray<float, TInlineAllocator<12>> Spring, Steer, Flat, Sag;
	Between(Sa.Spring, Sb.Spring, Spring);
	Between(Sa.WheelSteer, Sb.WheelSteer, Steer);
	const int32 NT = FMath::Min(Sb.TyreFlat.Num(), Sb.TyreSag.Num());
	const bool bBoth = Sa.TyreFlat.Num() == Sb.TyreFlat.Num() && Sa.TyreSag.Num() == Sb.TyreSag.Num();
	for (int32 i = 0; i < NT; i++)
	{
		const float FlatB = float(DeadIronLook::FromMm(Sb.TyreFlat[i])), SagB = float(DeadIronLook::FromMm(Sb.TyreSag[i]));
		Flat.Add(bBoth ? FMath::Lerp(float(DeadIronLook::FromMm(Sa.TyreFlat[i])), FlatB, A) : FlatB);
		Sag.Add(bBoth ? FMath::Lerp(float(DeadIronLook::FromMm(Sa.TyreSag[i])), SagB, A) : SagB);
	}
	const bool bA = Sa.Spring.Num() > 0;
	Drawing = &Sb;
	Draw(Pos, Rot, Spring, Steer, Sb.Spin, bA ? FMath::Lerp(Sa.Rpm, Sb.Rpm, A) : Sb.Rpm, bA ? FMath::Lerp(Sa.Speed, Sb.Speed, A) : Sb.Speed, DeltaSeconds, Flat, Sag);
	Drawing = nullptr;
}

void ADITruck::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bBuilt && KindKnown(DeltaSeconds)) Build(); // (a client, once her kind has arrived)
	if (HasAuthority() && bRightIfPlacedOver && !bSpawnChecked)
	{
		// Stood on something as she was placed and tipped over in her first seconds: up she gets.
		if (SpawnAge == 0.f) PlacedAt = GetActorLocation();
		SpawnAge += DeltaSeconds;
		if (SpawnAge > 3.f && IsOver())
		{
			UE_LOG(LogDITruckModel, Warning, TEXT("%s went over as she was placed: righted (up %.2f at %s, %.0f cm/s, placed at %s)"), *GetName(),
				GetActorUpVector().Z, *GetActorLocation().ToString(), GetVelocity().Size(), *PlacedAt.ToString());
			RightHer();
			bSpawnChecked = true;
		}
		else if (SpawnAge > 10.f) bSpawnChecked = true;
	}
	if (bMappingAdded && !IsLocallyControlled()) RemoveMapping();

	if (IsLocallyControlled())
	{
		// The keys move the pedals and the wheel at a foot's and hands' pace.
		auto Toward = [DeltaSeconds](float V, float To, float Up, float Down) {
			return To > V ? FMath::Min(To, V + Up * DeltaSeconds) : FMath::Max(To, V - Down * DeltaSeconds);
		};
		Want.Throttle = Toward(Want.Throttle, ThrottleIn, PedalUp, PedalDown);
		Want.Brake = Toward(Want.Brake, BrakeIn, PedalUp, PedalDown);
		PadControls();
		ClutchFrame(DeltaSeconds);
		// The view Settings ask for (Controller > Driving view, and V), once she can show it.
		const bool bWantCab = FDISettings::Get().DrivingView == 0 && Seat() && SimPtr;
		if (bWantCab != bCabView) ApplyView(bWantCab);
		CameraFeelFrame(DeltaSeconds);
		if (bCabView) CabViewFrame();
		else ChaseFrame(Cast<APlayerController>(GetController()), DeltaSeconds);
		SearchAimFrame(Cast<APlayerController>(GetController()));
		// (A tank's levers let go spring forward: the keys and the pad then steer her through them.)
		if (GripId != TEXT("leverL") && GripId != TEXT("leverR")) Want.LeverL = Want.LeverR = 0.f;
		Want.Steer = Toward(Want.Steer, SteerIn, SteerRate, SteerRate);
		if (HasAuthority()) Applied = Want;
		else
		{
			SendWait -= DeltaSeconds;
			if (Want != Sent || SendWait <= 0.f)
			{
				ServerSetControls(Want);
				Sent = Want;
				SendWait = SendEvery;
			}
		}
	}
	if (!HasAuthority()) ShowClient(DeltaSeconds);
}

// ---- getting in and out (host) ----

bool ADITruck::Board(APawn* Walker)
{
	if (!HasAuthority() || !Walker || DriverOnFoot || GetController() || !State) return false;
	// (A trailer has no seat.)
	if (IsTrailer()) return false;
	// (Nobody gets in while her cab is tipped over: Workshop/DITeardownComponent.)
	if (const UDITeardownComponent* TD = FindComponentByClass<UDITeardownComponent>(); TD && TD->CabUp()) return false;
	AController* C = Walker->GetController();
	if (!C) return false;
	DriverOnFoot = Walker;
	if (ACharacter* Ch = Cast<ACharacter>(Walker)) Ch->GetCharacterMovement()->DisableMovement();
	Walker->SetActorEnableCollision(false);
	// Not hidden: his body (Avatar/DIAvatarComponent) sits in her seat while he is attached to her.
	Walker->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	// Looking where she points.
	C->SetControlRotation(FRotator(-10.f, (CurRot * FVector(0.f, -1.f, 0.f)).Rotation().Yaw, 0.f));
	bChaseYawKnown = false;
	C->Possess(this);
	return true;
}

void ADITruck::ServerLeave_Implementation()
{
	Leave();
}

void ADITruck::Leave()
{
	if (!HasAuthority()) return;
	AController* C = GetController();
	APawn* Walker = DriverOnFoot;
	DriverOnFoot = nullptr;
	// Her feet off the pedals and the starter; the rest stays as left (gear, handbrake, switches).
	Applied.Throttle = Applied.Brake = Applied.Steer = 0.f;
	Applied.bStarter = false;
	Applied.bHorn = false;
	if (!IsValid(Walker)) return;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	V3 Door = State && SimPtr ? SimPtr->DesignToWorld(*State, DoorDesign()) : DITruckFrame::FromUnreal(GetActorLocation());
	if (Trucks)
	{
		const double H = Trucks->GroundAround(Door.y).Height(Door.x, Door.z);
		if (H > FDITraceGround::NoGround) Door.y = H;
	}
	Walker->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	// Stood up straight at her door, facing her way (0.6.0: out of her on her side, he kept her roll).
	const float Heading = Walker->GetActorRotation().Yaw;
	Walker->SetActorLocationAndRotation(DITruckFrame::ToUnreal(Door) + FVector(0.f, 0.f, 100.f), FRotator(0.f, Heading, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (C)
	{
		const FRotator Look = C->GetControlRotation();
		C->SetControlRotation(FRotator(FMath::ClampAngle(Look.Pitch, -60.f, 60.f), Look.Yaw, 0.f));
	}
	Walker->SetActorHiddenInGame(false);
	Walker->SetActorEnableCollision(true);
	if (ACharacter* Ch = Cast<ACharacter>(Walker)) Ch->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	if (C) C->Possess(Walker);
}

// ---- passengers (host; Docs/Passengers.md) ----

int32 ADITruck::RiderSeats() const
{
	const DeadIronSim::CabSeat* S = IsTrailer() ? nullptr : Seat();
	return S ? int32(S->Riders.size()) : 0;
}

bool ADITruck::HasRiders() const
{
	for (const TObjectPtr<APawn>& P : Riders)
		if (IsValid(P)) return true;
	return false;
}

int32 ADITruck::RiderSeatOf(const APawn* P) const
{
	if (!P) return -1;
	for (int32 I = 0; I < Riders.Num(); ++I)
		if (Riders[I] == P) return I;
	return -1;
}

FVector ADITruck::RiderEyeWorld(int32 I) const
{
	const DeadIronSim::CabSeat* S = Seat();
	if (!S || I < 0 || I >= int32(S->Riders.size())) return GetActorLocation();
	return DesignFrame().TransformPosition(DITruckFrame::ToUnreal(S->Riders[size_t(I)]));
}

bool ADITruck::NearPassengerDoor(const FVector& At) const
{
	if (!SimPtr || IsTrailer() || RiderSeats() == 0) return false;
	const FVector DoorAt = PassengerDoorPoint();
	return FVector::Dist2D(DoorAt, At) < DoorReach * 100.0 && FMath::Abs(DoorAt.Z - At.Z) < 300.0;
}

FVector ADITruck::PassengerDoorPoint() const
{
	if (!SimPtr) return GetActorLocation();
	const V3 Door = DoorDesign() - SimPtr->Kit().Com;
	return GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(V3(-Door.x, 0.0, Door.z)));
}

V3 ADITruck::RearDoorDesign(int32 I) const
{
	const DeadIronSim::CabSeat* S = Seat();
	if (!SimPtr || !S || I < 1 || I >= int32(S->Riders.size()) || S->RearDoorZ == 0.0) return DoorDesign();
	// Her driver's door's distance out, on the seat's side, level with the middle of her back doors.
	const V3 D = DoorDesign();
	return V3(S->Riders[size_t(I)].x < 0.0 ? D.x : -D.x, D.y, S->RearDoorZ);
}

int32 ADITruck::NearRearDoor(const FVector& At, double& OutDist) const
{
	OutDist = TNumericLimits<double>::Max();
	const DeadIronSim::CabSeat* S = IsTrailer() ? nullptr : Seat();
	if (!SimPtr || !S || S->RearDoorZ == 0.0) return -1;
	int32 Best = -1;
	for (int32 I = 1; I < int32(S->Riders.size()); ++I)
	{
		const V3 Door = RearDoorDesign(I) - SimPtr->Kit().Com;
		const FVector DoorAt = GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(V3(Door.x, 0.0, Door.z)));
		const double D = FVector::Dist2D(DoorAt, At);
		if (D < DoorReach * 100.0 && FMath::Abs(DoorAt.Z - At.Z) < 300.0 && D < OutDist)
		{
			OutDist = D;
			Best = I;
		}
	}
	return Best;
}

bool ADITruck::HostRide(APawn* Walker, int32 I)
{
	if (!HasAuthority() || !IsValid(Walker) || Walker == DriverOnFoot || RiderSeatOf(Walker) >= 0) return false;
	if (const UDITeardownComponent* TD = FindComponentByClass<UDITeardownComponent>(); TD && TD->CabUp()) return false;   // (her cab tipped)
	const int32 N = RiderSeats();
	if (N == 0) return false;
	if (Riders.Num() != N) Riders.SetNum(N);
	if (I < 0)
		for (int32 K = 0; K < N && I < 0; ++K)
			if (!IsValid(Riders[K])) I = K;
	if (I < 0 || I >= N || IsValid(Riders[I])) return false;
	ADICharacter* Ch = Cast<ADICharacter>(Walker);
	if (!Ch) return false;
	Riders[I] = Walker;
	Ch->HostSitIn(this, I);
	UE_LOG(LogDITruckModel, Display, TEXT("[DeadIron] truck: %s rides in %s's passenger seat %d"), *Walker->GetName(), *GetName(), I + 1);
	return true;
}

void ADITruck::HostUnride(APawn* Walker, bool bOut)
{
	if (!HasAuthority()) return;
	const int32 I = RiderSeatOf(Walker);
	if (I < 0) return;
	Riders[I] = nullptr;
	ADICharacter* Ch = Cast<ADICharacter>(Walker);
	if (!Ch) return;
	FVector At = FVector::ZeroVector;
	if (bOut)
	{
		// Out at the door on her side the seat is (a back seat's by its front one's, or at its own back door
		// on a kind that has them: the Wayfarer's), on the ground.
		const DeadIronSim::CabSeat* S = Seat();
		const bool bLeft = S && I < int32(S->Riders.size()) && S->Riders[size_t(I)].x < 0.0;
		V3 Door = State && SimPtr ? SimPtr->DesignToWorld(*State, DoorDesign()) : DITruckFrame::FromUnreal(GetActorLocation());
		if (S && I >= 1 && S->RearDoorZ != 0.0 && State && SimPtr)
			Door = SimPtr->DesignToWorld(*State, RearDoorDesign(I));
		else if (!bLeft && State && SimPtr)
		{
			const V3 D = DoorDesign();
			Door = SimPtr->DesignToWorld(*State, V3(-D.x, D.y, D.z));
		}
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		{
			const double H = Trucks->GroundAround(Door.y).Height(Door.x, Door.z);
			if (H > FDITraceGround::NoGround) Door.y = H;
		}
		At = DITruckFrame::ToUnreal(Door) + FVector(0.f, 0.f, 100.f);
	}
	Ch->HostStandUpFrom(this, bOut, At);
}

bool ADITruck::HostDriverToPassenger()
{
	if (!HasAuthority()) return false;
	APawn* Walker = DriverOnFoot;
	if (!IsValid(Walker) || RiderSeats() == 0) return false;
	bool bFree = false;
	for (int32 K = 0; K < RiderSeats(); ++K) bFree = bFree || !IsValid(RiderIn(K));
	if (!bFree) return false;
	Leave();
	return HostRide(Walker);
}

void ADITruck::ServerChangeSeat_Implementation()
{
	HostDriverToPassenger();
}

void ADITruck::OnChangeSeat()
{
	if (HasAuthority()) HostDriverToPassenger();
	else ServerChangeSeat();
}

void ADITruck::UnPossessed()
{
	Super::UnPossessed();
	Applied.Throttle = Applied.Brake = Applied.Steer = 0.f;
	Applied.bStarter = false;
	Applied.bHorn = false;
}

void ADITruck::ServerSetControls_Implementation(const FDITruckControls& Controls)
{
	Applied = Controls;
}

// ---- input (Enhanced Input, made in code as the character's is) ----

UInputAction* ADITruck::Action(const TCHAR* Name) const
{
	const TObjectPtr<UInputAction>* A = Actions.Find(FName(Name));
	return A ? A->Get() : nullptr;
}

void ADITruck::MakeInput()
{
	if (Mapping) return;
	Mapping = NewObject<UInputMappingContext>(this, TEXT("DIDriving"));
	auto Make = [this](const TCHAR* Name, EInputActionValueType Type) {
		UInputAction* A = NewObject<UInputAction>(this, FName(FString(TEXT("DI")) + Name));
		A->ValueType = Type;
		Actions.Add(FName(Name), A);
		return A;
	};
	const auto B = EInputActionValueType::Boolean;
	Make(TEXT("Throttle"), EInputActionValueType::Axis1D);
	Make(TEXT("Brake"), EInputActionValueType::Axis1D);
	Make(TEXT("Steer"), EInputActionValueType::Axis1D);
	Make(TEXT("Look"), EInputActionValueType::Axis2D);
	Make(TEXT("PadLook"), EInputActionValueType::Axis2D);
	for (const TCHAR* Name : {TEXT("Handbrake"), TEXT("GearUp"), TEXT("GearDown"), TEXT("Range"), TEXT("FourWD"), TEXT("DiffLock"), TEXT("Master"),
			 TEXT("Starter"), TEXT("Stop"), TEXT("HandUp"), TEXT("HandDown"), TEXT("View"), TEXT("Leave"), TEXT("Lights")})
		Make(Name, B);
	MapKeys();
	// [front end] Settings > Controller (key bindings, look speeds, the steering stick): mapped again at once.
	FDIKeys::OnChanged().AddWeakLambda(this, [this]() {
		MapKeys();
		if (ULocalPlayer* LP = MappedFor.Get())
			if (UEnhancedInputLocalPlayerSubsystem* Input = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()) Input->RequestRebuildControlMappings();
	});
}

void ADITruck::MapKeys()
{
	if (!Mapping) return;
	Mapping->UnmapAll();
	// The keys from Settings > Controller > Key bindings (Game/DIKeys.h); the pad's stay as they are.
	auto Map = [this](UInputAction* A, const FKey& Key) { return &Mapping->MapKey(A, Key); };
	auto Keys = [this](const TCHAR* Name, EDIKey K) { FDIKeys::MapInto(Mapping, Action(Name), K); };
	const FDISettings& S = FDISettings::Get();
	Keys(TEXT("Throttle"), EDIKey::Throttle);
	Keys(TEXT("Brake"), EDIKey::Brake);
	Keys(TEXT("Steer"), EDIKey::SteerRight);
	FDIKeys::MapInto(Mapping, Action(TEXT("Steer")), EDIKey::SteerLeft,
		[this](FEnhancedActionKeyMapping& M) { M.Modifiers.Add(NewObject<UInputModifierNegate>(this)); });
	// The controller's left stick is the wheel, as Dead Iron's (Pad/DIPad.h); its buttons and triggers are read in PadControls.
	FDIPad::MapSteer(this, Mapping, Action(TEXT("Steer")));
	auto Scale = [this](const FVector& V) {
		UInputModifierScalar* M = NewObject<UInputModifierScalar>(this);
		M->Scalar = V;
		return M;
	};
	Map(Action(TEXT("Look")), EKeys::Mouse2D)->Modifiers.Add(Scale(S.LookScale(false)));
	Map(Action(TEXT("PadLook")), EKeys::Gamepad_Right2D);   // a rate, shaped in OnPadLook

	Keys(TEXT("Handbrake"), EDIKey::Handbrake);
	Keys(TEXT("GearUp"), EDIKey::GearUp);
	Keys(TEXT("GearDown"), EDIKey::GearDown);
	Keys(TEXT("Range"), EDIKey::Range);
	Keys(TEXT("FourWD"), EDIKey::FourWD);
	Keys(TEXT("DiffLock"), EDIKey::DiffLock);
	Keys(TEXT("Master"), EDIKey::Master);
	Keys(TEXT("Starter"), EDIKey::Starter);
	Keys(TEXT("Stop"), EDIKey::Stop);
	Keys(TEXT("HandUp"), EDIKey::HandThrottleUp);
	Keys(TEXT("HandDown"), EDIKey::HandThrottleDown);
	Keys(TEXT("View"), EDIKey::View);
	Keys(TEXT("Leave"), EDIKey::Leave);
	Keys(TEXT("Seat"), EDIKey::ChangeSeat);
	Keys(TEXT("Lights"), EDIKey::Lights);
}

void ADITruck::AddMapping()
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Input = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Input) return;
	MakeInput();
	// Above the on-foot keys (W, S, C, Space are both's), so the truck takes them while driven.
	if (!Input->HasMappingContext(Mapping)) Input->AddMappingContext(Mapping, 10);
	bMappingAdded = true;
	MappedFor = LP;
}

void ADITruck::RemoveMapping()
{
	if (!bMappingAdded) return;
	bMappingAdded = false;
	if (ULocalPlayer* LP = MappedFor.Get())
		if (UEnhancedInputLocalPlayerSubsystem* Input = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			if (Mapping) Input->RemoveMappingContext(Mapping);
}

void ADITruck::PawnClientRestart()
{
	Super::PawnClientRestart();
	// Her controls as they stand (her gear, switches), so the first send changes nothing.
	Want = Sent = Snap.Controls;
	Want.Throttle = Want.Brake = Want.Steer = 0.f;
	Want.bStarter = false;
	Want.bHorn = false;
	ThrottleIn = BrakeIn = SteerIn = 0.f;
	AddMapping();
	ApplyView(FDISettings::Get().DrivingView == 0);
}

void ADITruck::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	MakeInput();
	UEnhancedInputComponent* In = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!In) return;
	In->BindAction(Action(TEXT("Throttle")), ETriggerEvent::Triggered, this, &ADITruck::OnThrottle);
	In->BindAction(Action(TEXT("Throttle")), ETriggerEvent::Completed, this, &ADITruck::OnThrottleOff);
	In->BindAction(Action(TEXT("Brake")), ETriggerEvent::Triggered, this, &ADITruck::OnBrake);
	In->BindAction(Action(TEXT("Brake")), ETriggerEvent::Completed, this, &ADITruck::OnBrakeOff);
	In->BindAction(Action(TEXT("Steer")), ETriggerEvent::Triggered, this, &ADITruck::OnSteer);
	In->BindAction(Action(TEXT("Steer")), ETriggerEvent::Completed, this, &ADITruck::OnSteerOff);
	In->BindAction(Action(TEXT("Look")), ETriggerEvent::Triggered, this, &ADITruck::OnLook);
	In->BindAction(Action(TEXT("PadLook")), ETriggerEvent::Triggered, this, &ADITruck::OnPadLook);
	In->BindAction(Action(TEXT("Handbrake")), ETriggerEvent::Started, this, &ADITruck::OnHandbrake);
	In->BindAction(Action(TEXT("GearUp")), ETriggerEvent::Started, this, &ADITruck::OnGearUp);
	In->BindAction(Action(TEXT("GearDown")), ETriggerEvent::Started, this, &ADITruck::OnGearDown);
	In->BindAction(Action(TEXT("Range")), ETriggerEvent::Started, this, &ADITruck::OnRange);
	In->BindAction(Action(TEXT("FourWD")), ETriggerEvent::Started, this, &ADITruck::OnFourWD);
	In->BindAction(Action(TEXT("DiffLock")), ETriggerEvent::Started, this, &ADITruck::OnDiffLock);
	In->BindAction(Action(TEXT("Master")), ETriggerEvent::Started, this, &ADITruck::OnMaster);
	In->BindAction(Action(TEXT("Starter")), ETriggerEvent::Started, this, &ADITruck::OnStarterOn);
	In->BindAction(Action(TEXT("Starter")), ETriggerEvent::Completed, this, &ADITruck::OnStarterOff);
	In->BindAction(Action(TEXT("Stop")), ETriggerEvent::Started, this, &ADITruck::OnStop);
	In->BindAction(Action(TEXT("HandUp")), ETriggerEvent::Started, this, &ADITruck::OnHandThrottleUp);
	In->BindAction(Action(TEXT("HandDown")), ETriggerEvent::Started, this, &ADITruck::OnHandThrottleDown);
	In->BindAction(Action(TEXT("View")), ETriggerEvent::Started, this, &ADITruck::OnView);
	In->BindAction(Action(TEXT("Leave")), ETriggerEvent::Started, this, &ADITruck::OnLeave);
	In->BindAction(Action(TEXT("Lights")), ETriggerEvent::Started, this, &ADITruck::OnLights);
}

void ADITruck::OnThrottle(const FInputActionValue& V) { ThrottleIn = FMath::Clamp(V.Get<float>(), 0.f, 1.f); }
void ADITruck::OnBrake(const FInputActionValue& V) { BrakeIn = FMath::Clamp(V.Get<float>(), 0.f, 1.f); }
void ADITruck::OnSteer(const FInputActionValue& V) { SteerIn = FMath::Clamp(V.Get<float>(), -1.f, 1.f); }

void ADITruck::OnLook(const FInputActionValue& V)
{
	const FVector2D D = V.Get<FVector2D>();
	// A menu or panel up has the mouse: the view stays put behind it.
	if (const ADIPlayerController* PC = Cast<ADIPlayerController>(GetController()); PC && PC->IsMenuUp()) return;
	// A lever or the wheel in the mouse's hand: the mouse works it instead of looking (Dead Iron's takeWork).
	if (bCabView && !GripId.IsEmpty())
	{
		const float Up = FDISettings::Get().bInvertLook ? -D.Y : D.Y;
		GripDrag += FVector2D(D.X, -Up);   // (right, and back toward you)
		return;
	}
	MouseLooked(float(D.Size()));
	AddControllerYawInput(D.X);
	AddControllerPitchInput(-D.Y);
}

void ADITruck::PadControls()
{
	// The controller, as rebound in Settings > Controller > Key bindings (Dead Iron's layout by default:
	// RT / LT the pedals, B the handbrake, RB / LB tapped the gears, the D-pad the transfer box, and with LB
	// held A the starter, B the master, Y the stop). Read here rather than mapped, so Dead Iron's LB rules
	// hold: a combo is never its plain button too, and LB alone is gear down only as a tap.
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	// The triggers are the pedals themselves (no foot's pace, as Dead Iron's).
	Want.Throttle = FMath::Max(Want.Throttle, FDIKeys::PadValue(PC, EDIKey::Throttle, true));
	Want.Brake = FMath::Max(Want.Brake, FDIKeys::PadValue(PC, EDIKey::Brake, true));
	auto Just = [PC](EDIKey A) { return FDIKeys::PadJust(PC, A, true); };
	if (Just(EDIKey::Handbrake)) OnHandbrake();
	if (Just(EDIKey::GearUp)) OnGearUp();
	if (Just(EDIKey::GearDown)) OnGearDown();
	// (Outside, the D-pad up moves the camera nearer when it is the range's too: ChaseFrame.)
	const bool bRangeIsZoom = !bCabView && FDIKeys::GetPad(EDIKey::Range, true) == FDIKeys::GetPad(EDIKey::CamCloser, true);
	if (Just(EDIKey::Range) && !bRangeIsZoom) OnRange();
	if (Just(EDIKey::FourWD)) OnFourWD();
	if (Just(EDIKey::DiffLock)) OnDiffLock();
	if (Just(EDIKey::Master)) OnMaster();
	if (Just(EDIKey::Stop)) OnStop();
	if (Just(EDIKey::HandThrottleUp)) OnHandThrottleUp();
	if (Just(EDIKey::HandThrottleDown)) OnHandThrottleDown();
	if (Just(EDIKey::View)) OnView();
	if (Just(EDIKey::Lights)) OnLights();      // (LB + X, Dead Iron's)
	// The starter, held (LB + A): let go, it is the keys' again.
	const bool bPadStarter = FDIKeys::PadDown(PC, EDIKey::Starter, true);
	if (bPadStarter) Want.bStarter = true;
	else if (bPadStarterHeld) Want.bStarter = FDIKeys::Down(PC, EDIKey::Starter);
	bPadStarterHeld = bPadStarter;
	// The horn, held (H, or LB + RB): Dead Iron's.
	Want.bHorn = FDIKeys::Down(PC, EDIKey::Horn) || FDIKeys::PadDown(PC, EDIKey::Horn, true);
	if (Just(EDIKey::ChangeSeat)) OnChangeSeat();   // (moves over to a passenger seat: hands the pawn back too)
	else if (Just(EDIKey::Leave)) OnLeave();   // (last: getting out hands the pawn back)
}

void ADITruck::OnPadLook(const FInputActionValue& V)
{
	// Up looks up, in the cab and round her from outside alike (the owner, 0.4.0).
	const FVector2D D = V.Get<FVector2D>();
	if (D.Size() > 0.25f && GetWorld())
	{
		LastLookAt = GetWorld()->GetRealTimeSeconds();
		PadLookCount++;
	}
	FDIPad::Look(this, D);
}

void ADITruck::ClutchFrame(float DeltaSeconds)
{
	// (Engine plan E6, 14 Dec 2026, Docs/Clutch.md) Settings > Gameplay > Clutch: the game's (automatic), a button held
	// to press it (let go, the game takes the drive up gently), or a full pedal (the key pressed at a foot's pace
	// and let up slower, so the bite can be found by feathering it; bound to a trigger or a pedal's axis, its travel).
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const int32 Mode = FMath::Clamp(FDISettings::Get().ClutchMode, 0, 2);
	const bool bHeld = PC && (FDIKeys::Down(PC, EDIKey::Clutch) || FDIKeys::PadDown(PC, EDIKey::Clutch, true));
	Want.bClutchManual = Mode != 0;
	if (Mode == 0)
	{
		Want.Clutch = -1.f;
		ClutchFoot = 0.f;
		return;
	}
	if (Mode == 1)
	{
		Want.Clutch = bHeld ? 1.f : -1.f;
		return;
	}
	constexpr float FootDown = 5.f, FootUp = 1.6f;   // (pressed in a fifth of a second; let up over about 0.6 s)
	ClutchFoot = bHeld ? FMath::Min(1.f, ClutchFoot + FootDown * DeltaSeconds) : FMath::Max(0.f, ClutchFoot - FootUp * DeltaSeconds);
	const float Pad = PC ? FDIKeys::PadValue(PC, EDIKey::Clutch, true) : 0.f;
	// (Sent to the host in steps of 2 %: the pedal held still sends nothing more.)
	Want.Clutch = FMath::RoundToFloat(FMath::Max(ClutchFoot, Pad) * 50.f) / 50.f;
}

void ADITruck::OnHandbrake() { Want.bHandbrake = !Want.bHandbrake; }

void ADITruck::OnGearUp()
{
	const int32 Top = SimPtr ? int32(SimPtr->Spec().Gearbox.Gears.size()) - 2 : 4;
	Want.Gear = int8(FMath::Min(int32(Want.Gear) + 1, Top));
}

void ADITruck::OnGearDown() { Want.Gear = int8(FMath::Max(int32(Want.Gear) - 1, -1)); }
// (The sim decides whether the range will go in: in neutral or stopped, as Dead Iron's.)
void ADITruck::OnRange() { Want.Range = Want.Range ? 0 : 1; }
void ADITruck::OnFourWD() { Want.bFourWD = !Want.bFourWD; }
void ADITruck::OnDiffLock() { Want.bDiffLock = !Want.bDiffLock; }
void ADITruck::OnMaster() { Want.bMaster = !Want.bMaster; }
void ADITruck::OnStop() { Want.bStop = !Want.bStop; }
void ADITruck::OnLights() { Want.bLights = !Want.bLights; }
void ADITruck::OnHandThrottleUp() { Want.HandThrottle = FMath::Min(1.f, Want.HandThrottle + 0.1f); }
void ADITruck::OnHandThrottleDown() { Want.HandThrottle = FMath::Max(0.f, Want.HandThrottle - 0.1f); }

void ADITruck::OnView()
{
	// (Remembered, as Dead Iron keeps deadiron.view: the next time you get in, it is the same.)
	FDISettings& S = FDISettings::Get();
	S.DrivingView = bCabView ? 1 : 0;
	S.Save();
	ApplyView(S.DrivingView == 0);
}

void ADITruck::ReadUpgradeKit(const FString& Id, const TSharedPtr<FJsonObject>& P)
{
	// (V4, Docs/VehicleUpgrades.md) An upgrade part's lamps and cab controls, written by
	// Tools/vehicle_upgrades/upgrades.py: where each is on her (vehicle.json's frame) and what it is.
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (P->TryGetArrayField(TEXT("beams"), List))
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> B = V->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
			if (!B || !B->TryGetArrayField(TEXT("at"), At)) continue;
			FDIUpgradeBeam L;
			L.Part = FName(*Id);
			L.At = GltfOf(*At);
			B->TryGetNumberField(TEXT("yaw"), L.Yaw);
			B->TryGetNumberField(TEXT("dip"), L.Dip);
			B->TryGetNumberField(TEXT("lumens"), L.Lumens);
			B->TryGetNumberField(TEXT("reach"), L.Reach);
			B->TryGetNumberField(TEXT("inner"), L.Inner);
			B->TryGetNumberField(TEXT("outer"), L.Outer);
			FString Switch;
			B->TryGetStringField(TEXT("switch"), Switch);
			L.bWork = Switch == TEXT("work");
			L.bSearch = Switch == TEXT("search");
			L.bBeacon = Switch == TEXT("beacon");
			UpBeams.Add(L);
		}
	// (V5) A crane's or legs' moving meshes and numbers.
	const TArray<TSharedPtr<FJsonValue>>* Moves = nullptr;
	if (P->TryGetArrayField(TEXT("moving"), Moves))
	{
		FDIUpgradeRig R;
		R.Part = FName(*Id);
		for (const TSharedPtr<FJsonValue>& V : *Moves)
		{
			const TSharedPtr<FJsonObject> M = V->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
			FString Name, Mesh;
			if (!M || !M->TryGetStringField(TEXT("name"), Name) || !M->TryGetStringField(TEXT("mesh"), Mesh) || !M->TryGetArrayField(TEXT("pivot"), At)) continue;
			R.Moving.Add({FName(*Name), Mesh, GltfOf(*At)});
		}
		const TSharedPtr<FJsonObject>* Block = nullptr;
		if (P->TryGetObjectField(TEXT("crane"), Block) && Block->IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
			if ((*Block)->TryGetArrayField(TEXT("pivot"), At)) R.Pivot = GltfOf(*At);
			(*Block)->TryGetNumberField(TEXT("pinHeight"), R.PinHeight);
			(*Block)->TryGetNumberField(TEXT("drop"), R.Drop);
			(*Block)->TryGetNumberField(TEXT("travel"), R.Travel);
			(*Block)->TryGetNumberField(TEXT("post"), R.Post);
			(*Block)->TryGetNumberField(TEXT("pitch"), R.Pitch);
			(*Block)->TryGetBoolField(TEXT("modelOut"), R.bModelOut);
			const TSharedPtr<FJsonObject>* Own = nullptr;
			if ((*Block)->TryGetObjectField(TEXT("own"), Own) && Own->IsValid())
			{
				R.bOwn = true;
				const TArray<TSharedPtr<FJsonValue>>* Reach = nullptr;
				if ((*Block)->TryGetArrayField(TEXT("reach"), Reach) && Reach->Num() == 2)
				{
					R.OwnReach[0] = (*Reach)[0]->AsNumber();
					R.OwnReach[1] = (*Reach)[1]->AsNumber();
				}
				(*Own)->TryGetStringField(TEXT("label"), R.OwnLabel);
				(*Own)->TryGetNumberField(TEXT("slew"), R.OwnSlew);
				(*Own)->TryGetNumberField(TEXT("stow"), R.Stow);
				(*Own)->TryGetNumberField(TEXT("stages"), R.OwnStages);
				(*Own)->TryGetNumberField(TEXT("momentKgm"), R.OwnMomentKgm);
				(*Own)->TryGetNumberField(TEXT("maxKg"), R.OwnMaxKg);
				(*Own)->TryGetNumberField(TEXT("noLegs"), R.OwnNoLegs);
				(*Own)->TryGetBoolField(TEXT("rigs"), R.bOwnRigs);
			}
			const TSharedPtr<FJsonObject>* Luff = nullptr;
			if ((*Block)->TryGetObjectField(TEXT("luff"), Luff) && Luff->IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* Pin = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Base = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Boom = nullptr;
				if ((*Luff)->TryGetArrayField(TEXT("pin"), Pin) && (*Luff)->TryGetArrayField(TEXT("ramBase"), Base) && (*Luff)->TryGetArrayField(TEXT("ramBoom"), Boom))
				{
					R.bLuff = true;
					R.LuffPin = GltfOf(*Pin);
					R.RamBase = GltfOf(*Base);
					R.RamBoom = GltfOf(*Boom);
					(*Luff)->TryGetNumberField(TEXT("min"), R.LuffMin);
					(*Luff)->TryGetNumberField(TEXT("max"), R.LuffMax);
					(*Luff)->TryGetNumberField(TEXT("rate"), R.LuffRate);
					(*Luff)->TryGetNumberField(TEXT("rest"), R.LuffRest);
					const TArray<TSharedPtr<FJsonValue>>* More = nullptr;
					if ((*Luff)->TryGetArrayField(TEXT("more"), More))
						for (const TSharedPtr<FJsonValue>& Pr : *More)
						{
							const TArray<TSharedPtr<FJsonValue>>* Two = nullptr;
							const TArray<TSharedPtr<FJsonValue>>* B0 = nullptr;
							const TArray<TSharedPtr<FJsonValue>>* B1 = nullptr;
							if (!Pr->TryGetArray(Two) || Two->Num() != 2 || !(*Two)[0]->TryGetArray(B0) || !(*Two)[1]->TryGetArray(B1)) continue;
							R.MoreBases.Add(GltfOf(*B0));
							R.MoreBooms.Add(GltfOf(*B1));
						}
				}
			}
			const TSharedPtr<FJsonObject>* Rem = nullptr;
			if ((*Block)->TryGetObjectField(TEXT("remote"), Rem) && Rem->IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* RAt = nullptr;
				if ((*Rem)->TryGetArrayField(TEXT("at"), RAt))
				{
					R.bRemoteAt = true;
					R.RemoteAt = GltfOf(*RAt);
					(*Rem)->TryGetNumberField(TEXT("yaw"), R.RemoteYaw);
				}
			}
		}
		else if (P->TryGetObjectField(TEXT("legs"), Block) && Block->IsValid())
		{
			R.bLegs = true;
			const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
			if ((*Block)->TryGetArrayField(TEXT("pivot"), At)) R.Pivot = GltfOf(*At);
			(*Block)->TryGetNumberField(TEXT("drop"), R.Drop);
			const TArray<TSharedPtr<FJsonValue>>* Feet = nullptr;
			if ((*Block)->TryGetArrayField(TEXT("feet"), Feet))
				for (const TSharedPtr<FJsonValue>& F : *Feet)
				{
					const TArray<TSharedPtr<FJsonValue>>* Xyz = nullptr;
					if (F->TryGetArray(Xyz)) R.Feet.Add(GltfOf(*Xyz));
				}
			const TSharedPtr<FJsonObject>* Own = nullptr;
			if ((*Block)->TryGetObjectField(TEXT("own"), Own) && Own->IsValid())
			{
				R.bOwnLegs = true;
				(*Own)->TryGetStringField(TEXT("label"), R.OwnLegsLabel);
				(*Own)->TryGetNumberField(TEXT("share"), R.OwnLegsShare);
				(*Block)->TryGetNumberField(TEXT("out"), R.LegOut);
				(*Block)->TryGetNumberField(TEXT("lift"), R.Lift);
				const TArray<TSharedPtr<FJsonValue>>* Ctl = nullptr;
				if ((*Block)->TryGetArrayField(TEXT("controls"), Ctl))
					for (const TSharedPtr<FJsonValue>& V : *Ctl)
					{
						const TSharedPtr<FJsonObject> O = V->AsObject();
						const TArray<TSharedPtr<FJsonValue>>* Up = nullptr;
						const TArray<TSharedPtr<FJsonValue>>* Dn = nullptr;
						if (!O || !O->TryGetArrayField(TEXT("up"), Up) || !O->TryGetArrayField(TEXT("down"), Dn)) continue;
						FDIUpgradeRig::FLegControl K;
						O->TryGetNumberField(TEXT("side"), K.Side);
						K.Up = GltfOf(*Up);
						K.Down = GltfOf(*Dn);
						R.LegControls.Add(K);
					}
			}
		}
		else if (P->TryGetObjectField(TEXT("search"), Block) && Block->IsValid())
		{
			R.bSearch = true;
			const TArray<TSharedPtr<FJsonValue>>* Tilt = nullptr;
			if ((*Block)->TryGetArrayField(TEXT("tilt"), Tilt) && Tilt->Num() == 2)
			{
				R.TiltMin = (*Tilt)[0]->AsNumber();
				R.TiltMax = (*Tilt)[1]->AsNumber();
			}
		}
		if (R.Moving.Num()) UpRigs.Add(MoveTemp(R));
	}
	if (P->TryGetArrayField(TEXT("press"), List)) UpPresses.Add(FName(*Id), GltfOf(*List));
	if (P->TryGetArrayField(TEXT("generator"), List)) UpGenerators.Add(FName(*Id), GltfOf(*List));
	if (P->TryGetArrayField(TEXT("controls"), List))
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> C = V->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
			FString CId, Label;
			if (!C || !C->TryGetArrayField(TEXT("at"), At) || !C->TryGetStringField(TEXT("id"), CId)) continue;
			C->TryGetStringField(TEXT("label"), Label);
			FDIUpgradeControl K;
			K.Part = FName(*Id);
			K.Id = TCHAR_TO_UTF8(*CId);
			K.Label = TCHAR_TO_UTF8(*(Label.IsEmpty() ? CId : Label));
			K.At = GltfOf(*At);
			C->TryGetNumberField(TEXT("reach"), K.Reach);
			UpControls.Add(K);
		}
	if (P->TryGetArrayField(TEXT("gauges"), List))
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> G = V->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
			FString Dial;
			if (!G || !G->TryGetArrayField(TEXT("at"), At) || !G->TryGetStringField(TEXT("dial"), Dial)) continue;
			FDIUpgradeGauge K;
			K.Part = FName(*Id);
			K.Dial = TCHAR_TO_UTF8(*Dial);
			K.At = GltfOf(*At);
			G->TryGetNumberField(TEXT("radius"), K.Radius);
			const TArray<TSharedPtr<FJsonValue>>* Nm = nullptr;
			if (G->TryGetArrayField(TEXT("normal"), Nm) && Nm->Num() == 3)
			{
				K.bFacing = true;
				K.Facing = GltfOf(*Nm);
			}
			UpGauges.Add(K);
		}
}

const FDIUpgradeRig* ADITruck::OwnCraneRig() const
{
	for (const FDIUpgradeRig& R : UpRigs)
		if (R.bOwn && !R.bLegs) return &R;
	return nullptr;
}

const FDIUpgradeRig* ADITruck::UpgradeRig(FName Part) const
{
	for (const FDIUpgradeRig& R : UpRigs)
		if (R.Part == Part) return &R;
	return nullptr;
}

FVector ADITruck::PartLocal(const DeadIronSim::V3& Gltf) const
{
	const DeadIronSim::V3 Com = SimPtr ? SimPtr->Kit().Com : DeadIronSim::V3();
	return DITruckFrame::ToUnreal(DeadIronSim::V3(-Gltf.x, Gltf.y, -Gltf.z) - Com);
}

FQuat ADITruck::PartTurn() { return HalfRound; }

const std::vector<DeadIronV3::Variant>& ADITruck::Variants()
{
	static std::vector<DeadIronV3::Variant> All;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/V3/pilot.json"));
		DeadIronSim::Json J;
		std::string Err;
		if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err))
		{
			std::vector<std::string> Bad;
			All = DeadIronV3::ReadVariants(J, &Bad);
			for (const std::string& B : Bad)
			{
				UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] v3: variant %s has no kind or offer: left out"), UTF8_TO_TCHAR(B.c_str()));
			}
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] v3: %d pilot variant(s) read"), int32(All.size()));
		}
		else
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] v3: no %s (%s): no pilot variants"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		}
	}
	return All;
}

const DeadIronV3::Variant* ADITruck::Pilot() const
{
	return Variant.IsNone() ? nullptr : DeadIronV3::FindById(Variants(), TCHAR_TO_UTF8(*Variant.ToString()));
}

void ADITruck::HostSetVariant(FName InVariant)
{
	if (!HasAuthority()) return;
	Variant = InVariant;
	if (State) State->Variant = InVariant.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*InVariant.ToString()));
	const DeadIronV3::Variant* V = Pilot();
	if (State)
	{
		State->AirKit = V && V->bMech;   // (V3 M7b: the Surveyor III's brakes are plumbed for air)
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] v3: %s is variant %s (mech %s, audio %s)"), *GetName(), *Variant.ToString(),
		V && V->bMech ? TEXT("on") : TEXT("off"), V && V->bAudio ? TEXT("on") : TEXT("off"));
}

FString ADITruck::KindTitle() const
{
	FString Title = Kind.ToString();
	if (Title.Len() > 0) Title[0] = FChar::ToUpper(Title[0]);
	return Title;
}

const DeadIronSim::CabSeat* ADITruck::Seat() const
{
	if (OwnSeat) return OwnSeat.get();
	const std::map<std::string, DeadIronSim::CabSeat>& All = Cabs();
	const auto It = All.find(SeatId());
	return It == All.end() ? nullptr : &It->second;
}

std::string ADITruck::SeatId() const
{
	return DeadIronAvatar::SeatKey(Cabs(), TCHAR_TO_UTF8(*Kind.ToString().ToLower()), std::string());
}

void ADITruck::SetUpgradeCab(const TArray<FName>& OnParts, const TMap<FString, FString>& Lacking)
{
	// (What is aimed at points into the seat about to go: nothing is aimed until the next frame looks again.)
	AimedCab = nullptr;
	UpLacking = Lacking;
	OwnSeat.reset();
	const DeadIronSim::CabSeat* Own = Seat();
	if (!Own) return;
	std::shared_ptr<DeadIronSim::CabSeat> S;
	for (const FDIUpgradeControl& C : UpControls)
	{
		if (!OnParts.Contains(C.Part)) continue;
		if (!S) S = std::make_shared<DeadIronSim::CabSeat>(*Own);
		DeadIronSim::CabControl Add;
		Add.Id = C.Id;
		Add.Label = C.Label;
		Add.At = V3(-C.At.x, C.At.y, -C.At.z);   // (vehicle.json's frame to her design frame)
		Add.Reach = C.Reach;
		S->Controls.push_back(Add);
	}
	OwnSeat = S;
}

void ADITruck::ApplyView(bool bCab)
{
	const DeadIronSim::CabSeat* S = Seat();
	bCabView = bCab && S && SimPtr;
	AimedCab = nullptr;
	AController* C = GetController();
	if (bCabView)
	{
		// At her driver's eye (Dead Iron's driverEye), turning with her: the look is the controller's
		// rotation taken as relative to her nose, so the cab stays round you as she pitches and turns.
		Arm->SetUsingAbsoluteLocation(false);
		Arm->SetRelativeLocation(DITruckFrame::ToUnreal(S->Eye - SimPtr->Kit().Com));
		Arm->TargetArmLength = 0.f;
		Arm->SocketOffset = FVector::ZeroVector;
		Arm->bEnableCameraLag = false;
		Arm->bEnableCameraRotationLag = false;
		Arm->bDoCollisionTest = false;
		Arm->bUsePawnControlRotation = false;
		Arm->SetRelativeRotation(FRotator(CabPitch, NoseYaw, 0.f));
		if (C) C->SetControlRotation(FRotator(CabPitch, 0.f, 0.f));
	}
	else
	{
		// Stood by FollowChase where it trails her, from now (Docs/Smooth.md).
		Arm->SetUsingAbsoluteLocation(true);
		ChaseTrail.Reset(DeadIronSmooth::V3(GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z));
		Arm->SetWorldLocation(GetActorLocation());
		Arm->SetRelativeRotation(FRotator::ZeroRotator);
		Arm->SocketOffset = FVector(0.f, 0.f, 150.f);
		Arm->bEnableCameraLag = false;
		Arm->bDoCollisionTest = true;
		Arm->bUsePawnControlRotation = true;
		Arm->TargetArmLength = ChaseLength * ChaseZoom;
		// From behind her, looking the way she points.
		if (C) C->SetControlRotation(FRotator(-10.f, (GetActorQuat() * FVector(0.f, -1.f, 0.f)).Rotation().Yaw, 0.f));
		bChaseYawKnown = false;
	}
	if (bCabStarterHeld)
	{
		bCabStarterHeld = false;
		Want.bStarter = false;
	}
	if (!GripId.IsEmpty()) LetGo();
}

void ADITruck::SearchAimFrame(APlayerController* PC)
{
	if (!PC || !Want.bSearchlight || bTestAim || !GetWorld()) return;
	const UDITruckLamps* L = FindComponentByClass<UDITruckLamps>();
	FVector From;
	if (!L || !L->SearchPivot(From)) return;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	// (The spot the view's middle falls on, past her own parts; else 400 m out that way.)
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DISearchAim), false, this);
	for (AActor* A : Children) Q.AddIgnoredActor(A);
	const FVector End = Eye + Dir * 40000.0;
	const FVector Target = GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Q) ? Hit.ImpactPoint : End;
	// (In her own frame: her nose is -Y, her right +X, up +Z.)
	const FVector Local = GetActorTransform().InverseTransformVectorNoScale(Target - From);
	if (Local.SizeSquared() < 1.0) return;
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(float(Local.X), float(-Local.Y)));
	const float Tilt = FMath::RadiansToDegrees(FMath::Atan2(float(Local.Z), float(FVector2D(Local.X, Local.Y).Size())));
	Want.SearchYaw = int16(FMath::Clamp(FMath::RoundToInt(Yaw / 2.f) * 2, -180, 180));
	Want.SearchTilt = int8(FMath::Clamp(FMath::RoundToInt(Tilt / 2.f) * 2, -60, 60));
}

void ADITruck::CabViewFrame()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	const DeadIronSim::CabSeat* S = Seat();
	if (!PC || !S || !SimPtr) return;
	// The head turned in the seat (the mouse and the right stick move the controller's rotation).
	const FRotator L = PC->GetControlRotation();
	const float Pitch = FMath::Clamp(FRotator::NormalizeAxis(L.Pitch), CabPitchDown, CabPitchUp);
	const float Yaw = FMath::Clamp(FRotator::NormalizeAxis(L.Yaw), -CabYawMost, CabYawMost);
	if (!FMath::IsNearlyEqual(Pitch, FRotator::NormalizeAxis(L.Pitch)) || !FMath::IsNearlyEqual(Yaw, FRotator::NormalizeAxis(L.Yaw)) || L.Roll != 0.f)
		PC->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
	Arm->SetRelativeRotation(FRotator(Pitch, NoseYaw + Yaw, 0.f));
	Arm->UpdateComponentToWorld();

	// The starter is held only while its button is.
	const bool bDown = FDIKeys::Down(PC, EDIKey::SeatWork) || FDIKeys::PadDown(PC, EDIKey::SeatWork, true);
	if (bCabStarterHeld && !bDown)
	{
		bCabStarterHeld = false;
		Want.bStarter = FDIKeys::Down(PC, EDIKey::Starter) || FDIKeys::PadDown(PC, EDIKey::Starter, true);
	}
	if (bCabStarterHeld) Want.bStarter = true;

	// A lever or the wheel in the mouse's hand: worked by the drag until the button is let go.
	if (!GripId.IsEmpty())
	{
		GripFrame(PC);
		return;
	}

	// What the dot is on: her controls, along the look, in her design frame (the same rule SimTest/Cab checks),
	// else her steering wheel.
	AimedCab = nullptr;
	AimedDoor = NAME_None;
	if (PC->bShowMouseCursor) return;   // (a menu or a panel is up)
	const FTransform Frame = DesignFrame();
	const FVector From = Frame.InverseTransformPosition(Camera->GetComponentLocation());
	const FVector Dir = Frame.InverseTransformVectorNoScale(Camera->GetForwardVector());
	const V3 Eye = DITruckFrame::FromUnreal(From), Look = V3(Dir.X, Dir.Z, Dir.Y).Normalized();
	LiveSeat = *S;
	for (const FLeverDraw& D : LeverDraws)
		for (DeadIronSim::CabControl& C : LiveSeat.Controls)
			if (D.bPosed && C.Id == D.Def.Id) DeadIronDash::LiveLever(C, C.At, D.Def, D.Pose);
	AimedCab = DeadIronSim::PickCabControl(LiveSeat, Eye, Look);
	double WheelAt = 0.0;
	const bool bWheel = !AimedCab && DeadIronDash::PickWheel(*S, Eye, Look, WheelAt);
	const bool bTestPress = bTestPressNow;
	bTestPressNow = false;
	// (Nothing of her controls looked at: her door, if the look meets one.)
	if (!AimedCab && !bWheel) return CabDoorFrame(PC, bTestPress);
	const FString Id = AimedCab ? FString(UTF8_TO_TCHAR(AimedCab->Id.c_str())) : FString(TEXT("wheel"));
	// The mouse: a click throws a switch, the starter is held, a lever or the wheel is taken and dragged.
	// The controller's A presses it as before (a lever a notch).
	if (FDIKeys::Just(PC, EDIKey::SeatWork) || bTestPress) TakeGrip(Id, false);
	else if (FDIKeys::Just(PC, EDIKey::SeatWorkBack)) TakeGrip(Id, true);
	else if (AimedCab && FDIKeys::PadJust(PC, EDIKey::SeatWork, true)) PressCabControl(Id, false);
	if (!GripId.IsEmpty()) return;
	// What it is and how to work it, in the band of prompts (keys or pad buttons as used: UI/DIPrompts).
	{
		const FString Click = FDIPrompts::Key(EDIKey::SeatWork), Back = FDIPrompts::Key(EDIKey::SeatWorkBack);
		const FString Label = AimedCab ? FString(UTF8_TO_TCHAR(AimedCab->Label.c_str())) : FString(TEXT("Steering wheel"));
		FDIPrompts::Describe(Label);   // (named at the pointer too: UI/DIPrompts DrawHover)
		const DeadIronDash::EGrip G = DeadIronDash::GripOf(TCHAR_TO_UTF8(*Id));
		FString Line;
		if (Id == TEXT("workLights"))
			Line = FString::Printf(TEXT("%s   %s: %s%s"), *Label, *Click, Want.bWorkLights ? TEXT("off") : TEXT("on"), bWorkLampsOn ? TEXT("") : TEXT("   (no work lamps on her: rear work lamps are a vehicle upgrade)"));
		else if (Id == TEXT("heater"))
			Line = FString::Printf(TEXT("%s   %s: %s"), *Label, *Click, Want.bHeater ? TEXT("off") : TEXT("on (warm air on her glass, her water's heat into her cab)"));
		else if (Id == TEXT("blade"))
			Line = FString::Printf(TEXT("%s (%s)   %s: %s"), *Label, Want.bBlade ? TEXT("down") : TEXT("up"), *Click, Want.bBlade ? TEXT("raise it to drive") : TEXT("lower it to level the ground ahead"));
		else if (Id == TEXT("spade"))
			Line = FString::Printf(TEXT("%s (%s)   %s: %s"), *Label, Want.bSpade ? TEXT("dug in") : TEXT("up"), *Click, Want.bSpade ? TEXT("lift it") : TEXT("let it down to hold her against a winch's pull"));
		else if (Id == TEXT("cabLight"))
			Line = FString::Printf(TEXT("%s (%s)   %s: %s%s"), *Label, Want.bCabLight ? TEXT("on") : TEXT("off"), *Click, Want.bCabLight ? TEXT("off") : TEXT("on"),
				Want.bMaster ? TEXT("") : TEXT("   (the battery master switch must be on for it to light)"));
		else if (Id == TEXT("searchlight"))
			Line = FString::Printf(TEXT("%s (%s)   %s: %s%s"), *Label, Want.bSearchlight ? TEXT("on") : TEXT("off"), *Click,
				Want.bSearchlight ? TEXT("off") : TEXT("on (it turns to wherever you look)"), Want.bMaster ? TEXT("") : TEXT("   (the battery master switch must be on for it to light)"));
		else if (Id == TEXT("beacons"))
			Line = FString::Printf(TEXT("%s (%s)   %s: %s%s"), *Label, Want.bBeacons ? TEXT("on") : TEXT("off"), *Click,
				Want.bBeacons ? TEXT("off") : TEXT("on (seen from far off, and marked on every driver's screen)"), Want.bMaster ? TEXT("") : TEXT("   (the battery master switch must be on for them to turn)"));
		else if (Id == TEXT("wipers"))
			Line = FString::Printf(TEXT("%s (%s)   %s: %s%s"), *Label, Want.bWipers ? TEXT("on") : TEXT("off"), *Click, Want.bWipers ? TEXT("off (they finish their sweep and park)") : TEXT("on"),
				Want.bMaster ? TEXT("") : TEXT("   (the battery master switch must be on for them to run)"));
		else if (G == DeadIronDash::EGrip::Wheel) Line = FString::Printf(TEXT("%s   hold %s and drag left / right to steer"), *Label, *Click);
		else if (G == DeadIronDash::EGrip::Lever)
		{
			FString Fwd, Bk;
			LeverWords(Id, Fwd, Bk);
			Line = FString::Printf(TEXT("%s   hold %s and drag: forward %s, back %s   %s: a notch forward   %s: a notch back"), *Label, *Click, *Fwd, *Bk, *Click, *Back);
		}
		else if (G == DeadIronDash::EGrip::Held) Line = FString::Printf(TEXT("%s   %s: hold to turn her over"), *Label, *Click);
		else Line = FString::Printf(TEXT("%s   %s"), *Label, *Click);
		// (A control an upgrade brought, whose upgrade can't work yet: the compressor's air it needs.)
		if (const FString* Lacks = UpLacking.Find(Id)) Line += TEXT("   (") + *Lacks + TEXT(")");
		FDIPrompts::Add(Line, FColor(255, 230, 160));
	}
}

void ADITruck::CabDoorFrame(APlayerController* PC, bool bTestPress)
{
	// Her doors from the seat (the person, 1 Dec 2026: "In first person I should be able to L Click the door
	// when I am in the driver seat to open or close it"; Docs/CabDoors.md): the part of hers the look meets
	// first, on her own meshes as drawn now (an open door where it has swung to), if it is a door within reach.
	const UDITeardownComponent* TD = FindComponentByClass<UDITeardownComponent>();
	const DeadIronWorkshop::Register* R = TD ? TD->Reg() : nullptr;
	if (!R || !Camera) return;
	double Dist = 0.0;
	const FName Part = TD->PartAt(Camera->GetComponentLocation(), Camera->GetForwardVector(), DeadIronSim::CabDoorReach * 100.0, Dist);
	const DeadIronWorkshop::Place* P = Part.IsNone() ? nullptr : R->Find(DIPartIds::Std(Part));
	if (!P || !P->bHinged || P->Drawn != DeadIronWorkshop::EDrawn::Door) return;
	AimedDoor = Part;
	FDIPrompts::Describe(UTF8_TO_TCHAR(P->Label.c_str()));   // (named at the pointer: UI/DIPrompts DrawHover)
	const bool bOpen = TD->IsOpen(Part);
	// One rule for every click (Docs/Gear.md): the left button, or the controller's A.
	if (FDIKeys::Just(PC, EDIKey::SeatWork) || FDIKeys::PadJust(PC, EDIKey::SeatWork, true) || bTestPress)
	{
		ServerCabDoor(Part);
		return;
	}
	FDIPrompts::Add(FString::Printf(TEXT("%s   %s: %s"), UTF8_TO_TCHAR(P->Label.c_str()), *FDIPrompts::Key(EDIKey::SeatWork), bOpen ? TEXT("shut it") : TEXT("open it")),
		FColor(255, 230, 160));
}

void ADITruck::ServerCabDoor_Implementation(FName Part)
{
	// Host: only a door of hers (a hinged part drawn as one), swung the other way.
	UDITeardownComponent* TD = FindComponentByClass<UDITeardownComponent>();
	const DeadIronWorkshop::Register* R = TD ? TD->Reg() : nullptr;
	const DeadIronWorkshop::Place* P = R ? R->Find(DIPartIds::Std(Part)) : nullptr;
	if (!P || !P->bHinged || P->Drawn != DeadIronWorkshop::EDrawn::Door) return;
	const FString Why = TD->HostSetOpen(Part, !TD->IsOpen(Part));
	if (!Why.IsEmpty()) { UE_LOG(LogDITruckModel, Log, TEXT("[DeadIron] cab door %s: %s"), *Part.ToString(), *Why); }
}

void ADITruck::LeverWords(const FString& Id, FString& Fwd, FString& Bk) const
{
	// Which way does what, as Dead Iron's levers are labelled (truckView.ts): forward is notch 0.
	if (Id == TEXT("gear")) Fwd = TEXT("up a gear"), Bk = TEXT("down a gear");
	else if (Id == TEXT("range")) Fwd = TEXT("HIGH"), Bk = TEXT("LOW");
	else if (Id == TEXT("fourWD")) Fwd = TEXT("front axle out"), Bk = TEXT("front axle IN");
	else if (Id == TEXT("diffLock")) Fwd = TEXT("open"), Bk = TEXT("LOCKED");
	else if (Id == TEXT("handbrake")) Fwd = TEXT("off"), Bk = TEXT("ON");
	else if (Id == TEXT("handThrottle")) Fwd = TEXT("fewer revs"), Bk = TEXT("more revs");
	else if (Id == TEXT("ctis")) Fwd = TEXT("tyres DOWN"), Bk = TEXT("tyres UP");
	else if (Id == TEXT("winch")) Fwd = TEXT("pay out"), Bk = TEXT("wind in (held)");
	else if (Id == TEXT("leverL")) Fwd = TEXT("let her left track run"), Bk = TEXT("slow her left track (turn left)");
	else if (Id == TEXT("leverR")) Fwd = TEXT("let her right track run"), Bk = TEXT("slow her right track (turn right)");
}

int32 ADITruck::NotchOf(const FString& Id, int32& Last, int32& Home) const
{
	Home = -1;
	Last = 1;
	if (Id == TEXT("gear"))
	{
		// Forward is a higher gear: notch 0 her top, the last reverse.
		const int32 Top = SimPtr ? int32(SimPtr->Spec().Gearbox.Gears.size()) - 2 : 4;
		Last = Top + 1;
		return Top - int32(Want.Gear);
	}
	if (Id == TEXT("range")) return Want.Range ? 0 : 1;
	if (Id == TEXT("fourWD")) return Want.bFourWD ? 1 : 0;
	if (Id == TEXT("diffLock")) return Want.bDiffLock ? 1 : 0;
	if (Id == TEXT("handbrake")) return Want.bHandbrake ? 1 : 0;
	if (Id == TEXT("handThrottle"))
	{
		Last = 10;
		return FMath::RoundToInt(Want.HandThrottle * 10.f);
	}
	if (Id == TEXT("ctis"))
	{
		Last = 2;
		return int32(Want.Ctis) + 1;
	}
	if (Id == TEXT("winch"))
	{
		Last = 2;
		Home = 1;
		return 1;
	}
	if (Id == TEXT("leverL") || Id == TEXT("leverR"))
	{
		// A tank's steering lever: pulled back by tenths, sprung forward when let go.
		Last = 10;
		Home = 0;
		return FMath::RoundToInt((Id == TEXT("leverL") ? Want.LeverL : Want.LeverR) * 10.f);
	}
	return 0;
}

void ADITruck::SetNotch(const FString& Id, int32 Notch)
{
	if (Id == TEXT("gear"))
	{
		const int32 Top = SimPtr ? int32(SimPtr->Spec().Gearbox.Gears.size()) - 2 : 4;
		Want.Gear = int8(FMath::Clamp(Top - Notch, -1, Top));
	}
	else if (Id == TEXT("range")) Want.Range = Notch == 0 ? 1 : 0;
	else if (Id == TEXT("fourWD")) Want.bFourWD = Notch == 1;
	else if (Id == TEXT("diffLock")) Want.bDiffLock = Notch == 1;
	else if (Id == TEXT("handbrake")) Want.bHandbrake = Notch == 1;
	else if (Id == TEXT("handThrottle")) Want.HandThrottle = FMath::Clamp(Notch / 10.f, 0.f, 1.f);
	else if (Id == TEXT("ctis")) Want.Ctis = int8(FMath::Clamp(Notch - 1, -1, 1));
	else if (Id == TEXT("winch")) GripWinch = FMath::Clamp(Notch - 1, -1, 1);
	else if (Id == TEXT("leverL") || Id == TEXT("leverR"))
	{
		(Id == TEXT("leverL") ? Want.LeverL : Want.LeverR) = FMath::Clamp(Notch / 10.f, 0.f, 1.f);
		// (Her steer is right less left, as Dead Iron's: what the dash and the sound read.)
		Want.Steer = SteerIn = Want.LeverR - Want.LeverL;
	}
}

void ADITruck::TakeGrip(const FString& Id, bool bBack)
{
	const DeadIronDash::EGrip G = DeadIronDash::GripOf(TCHAR_TO_UTF8(*Id));
	switch (G)
	{
	case DeadIronDash::EGrip::Click:
	case DeadIronDash::EGrip::Held:
		// (The starter is held while the button is: CabFrame lets go.)
		PressCabControl(Id, bBack);
		return;
	case DeadIronDash::EGrip::Lever:
	{
		int32 Last = 1, Home = -1;
		const int32 Now = NotchOf(Id, Last, Home);
		Lever = DeadIronDash::TakeLever(Now, Last, Home);
		break;
	}
	case DeadIronDash::EGrip::Wheel: break;
	default: return;
	}
	GripId = Id;
	bGripBack = bBack;
	GripDrag = FVector2D::ZeroVector;
}

void ADITruck::GripFrame(APlayerController* PC)
{
	// Still held? (The button it was taken with; a hands-off test holds it by TestGrip.)
	const bool bDown = bTestGrip ? bTestGripDown : FDIKeys::Down(PC, bGripBack ? EDIKey::SeatWorkBack : EDIKey::SeatWork);
	const FVector2D Drag = GripDrag;
	GripDrag = FVector2D::ZeroVector;
	FString Fwd, Bk;
	if (GripId == TEXT("wheel"))
	{
		// Mouse right turns her right; she stays where the wheel is left, as Dead Iron's.
		SteerIn = float(DeadIronDash::SteerDrag(SteerIn, Drag.X, GripTune));
		Want.Steer = SteerIn;
		FDIPrompts::Add(TEXT("Steering wheel   drag left / right   let go to leave it there"), FColor(255, 230, 160));
	}
	else
	{
		const int32 N = DeadIronDash::DragLever(Lever, Drag.Y, GripTune);
		if (Lever.bMoved) SetNotch(GripId, N);
		LeverWords(GripId, Fwd, Bk);
		FDIPrompts::Add(FString::Printf(TEXT("%s   drag forward: %s   back: %s"), AimedCab ? UTF8_TO_TCHAR(AimedCab->Label.c_str()) : *GripId, *Fwd, *Bk), FColor(255, 230, 160));
	}
	if (!bDown) LetGo();
}

void ADITruck::LetGo()
{
	if (GripId != TEXT("wheel") && !GripId.IsEmpty()) SetNotch(GripId, DeadIronDash::LetGoLever(Lever, bGripBack, GripTune));
	GripWinch = 0;
	GripId.Reset();
	GripDrag = FVector2D::ZeroVector;
}

void ADITruck::TestGrip(bool bDown, FVector2D Drag)
{
	bTestGrip = true;
	if (bDown && !bTestGripDown) bTestPressNow = true;
	bTestGripDown = bDown;
	if (!GripId.IsEmpty()) GripDrag += Drag;
}

void ADITruck::TestLooked()
{
	if (GetWorld()) LastLookAt = GetWorld()->GetRealTimeSeconds();
	MouseLookCount = PadLookCount = 0;
	LookWindow = 0.f;
}

void ADITruck::MouseLooked(float Amount)
{
	const UWorld* W = GetWorld();
	if (!W || Amount <= 0.f) return;
	const double Now = W->GetRealTimeSeconds();
	if (Now - LookWindowAt > MouseLookWindow)
	{
		LookWindowAt = Now;
		LookWindow = 0.f;
	}
	LookWindow += Amount;
	if (LookWindow < MouseLookTurn) return;
	LastLookAt = Now;
	MouseLookCount++;
}

float ADITruck::LookIdle() const
{
	return GetWorld() ? float(GetWorld()->GetRealTimeSeconds() - LastLookAt) : 0.f;
}

void ADITruck::ChaseFrame(APlayerController* PC, float Dt)
{
	if (!PC || !Arm) return;
	// Nearer and further: the mouse wheel a notch at a time, the D-pad while held (Settings > Controller).
	if (!PC->bShowMouseCursor)
	{
		if (FDIKeys::Just(PC, EDIKey::CamCloser)) ChaseZoom = float(DeadIronDash::ChaseZoom(ChaseZoom, -1.0, ChaseTune));
		if (FDIKeys::Just(PC, EDIKey::CamFurther)) ChaseZoom = float(DeadIronDash::ChaseZoom(ChaseZoom, 1.0, ChaseTune));
		if (FDIKeys::PadDown(PC, EDIKey::CamCloser, true)) ChaseZoom = float(DeadIronDash::ChaseZoomHeld(ChaseZoom, -1, Dt, ChaseTune));
		if (FDIKeys::PadDown(PC, EDIKey::CamFurther, true)) ChaseZoom = float(DeadIronDash::ChaseZoomHeld(ChaseZoom, 1, Dt, ChaseTune));
	}
	// (Further back at speed: Docs/Camera.md, CameraFeelFrame.)
	const float Motion = FDISettings::Get().HeadMotion;
	Arm->TargetArmLength = ChaseLength * ChaseZoom * float(1.0 + (ChaseFeel.ReachScale() - 1.0) * Motion);
	// Turned round her and left: it stays there, keeping its angle round her as she turns (the person,
	// 15 Dec 2026: "stay in the place where it is left and not return to centre").
	const float NowYaw = GetActorRotation().Yaw;
	if (bChaseYawKnown)
	{
		const FRotator L = PC->GetControlRotation();
		const float Yaw = float(DeadIronDash::TurnWith(FRotator::NormalizeAxis(L.Yaw), ChaseYawWas, NowYaw));
		if (!FMath::IsNearlyEqual(Yaw, FRotator::NormalizeAxis(L.Yaw), 0.001f)) PC->SetControlRotation(FRotator(L.Pitch, Yaw, 0.f));
	}
	ChaseYawWas = NowYaw;
	bChaseYawKnown = true;
}

void ADITruck::CameraFeelFrame(float Dt)
{
	// The camera's feel (Docs/Camera.md, Sim/Camera/HeadMotion.h), on her driver's machine.
	const FDISettings& Set = FDISettings::Get();
	const float Motion = Set.HeadMotion;

	// The road's buzz: how fast her springs are working, from their lengths each time a tick moves them
	// (a frame with no tick between two with one would otherwise read as still).
	FeelSpringAge += Dt;
	if (Snap.Spring.Num() != FeelSprings.Num())
	{
		FeelSprings = Snap.Spring;
		FeelSpringAge = 0.f;
	}
	else if (Snap.Spring != FeelSprings)
	{
		float Sum = 0.f;
		for (int32 i = 0; i < FeelSprings.Num(); i++) Sum += FMath::Abs(Snap.Spring[i] - FeelSprings[i]);
		FeelSpringSpeed = FeelSprings.Num() > 0 && FeelSpringAge > 0.f ? Sum / FeelSprings.Num() / FeelSpringAge : 0.f;
		FeelSprings = Snap.Spring;
		FeelSpringAge = 0.f;
	}
	else if (FeelSpringAge > 0.1f) FeelSpringSpeed = 0.f;   // (stood still, or her ticks have stopped)
	Road.Step(FeelSpringSpeed, Dt);

	// The engine's shudder by her revs.
	FeelEngine = 0.f;
	if (SimPtr)
	{
		const auto& E = SimPtr->Spec().Engine;
		FeelEngine = float(DeadIronCamera::EngineShake(Snap.Rpm, E.IdleRpm, E.MaxRpm, E.Cylinders, E.Petrol, Snap.bRunning, Snap.bCranking));
	}
	// (V3 M8) A bent propeller shaft's vibration up through her floor, by her rear wheels' spin (where her sim runs).
	FeelShaft = State && State->Wheels.size() > 2 ? float(DeadIronSim::RunningGear::ShaftShake(*State, State->Wheels[2].Omega)) : 0.f;

	if (bCabView && Arm && Camera)
	{
		// The head on its neck, hung from her driver's eye: stepped in the world with her cab's axes.
		const FTransform Eye = Arm->GetSocketTransform(USpringArmComponent::SocketName, RTS_World);
		const FQuat Q = GetActorQuat();
		const FVector Fwd = Q * FRotator(0.f, NoseYaw, 0.f).Vector();
		const FVector Up = Q.GetUpVector();
		const FVector Right = FVector::CrossProduct(Up, Fwd);
		auto M = [](const FVector& V) { return DeadIronCamera::V3(V.X, V.Y, V.Z); };
		CabHead.Step(M(Eye.GetLocation() / 100.0), M(Fwd), M(Right), M(Up), double(Dt));
		const DeadIronCamera::V3 O = CabHead.Offset();
		const FVector World = (Fwd * O.x + Right * O.y + Up * O.z) * (100.0 * Motion);
		Camera->SetRelativeLocation(Eye.InverseTransformVectorNoScale(World));
		Camera->SetRelativeRotation(FRotator(float(-CabHead.NodDeg()) * Motion, 0.f, float(CabHead.LeanDeg()) * Motion));
		ChaseFeel.Step(0.0, Dt);
		FeelFov = 0.f;
	}
	else
	{
		CabHead.Reset();
		if (Camera)
		{
			Camera->SetRelativeLocation(FVector::ZeroVector);
			Camera->SetRelativeRotation(FRotator::ZeroRotator);
		}
		ChaseFeel.Step(Snap.Speed, Dt);
		FeelFov = float(ChaseFeel.FovAdd()) * Motion;
	}
}

bool ADITruck::PressCabControl(const FString& Id, bool bBack)
{
	// What a hand does to each of Dead Iron's cab controls, as its keys do (the switch thrown, the
	// lever moved a notch); the starter is held while the button is (CabFrame lets go).
	if (Id == TEXT("master")) OnMaster();
	else if (Id == TEXT("stop")) OnStop();
	else if (Id == TEXT("starter"))
	{
		Want.bStarter = true;
		bCabStarterHeld = true;
	}
	else if (Id == TEXT("gear")) bBack ? OnGearDown() : OnGearUp();
	else if (Id == TEXT("range")) OnRange();
	else if (Id == TEXT("fourWD")) OnFourWD();
	else if (Id == TEXT("diffLock")) OnDiffLock();
	else if (Id == TEXT("handbrake")) OnHandbrake();
	else if (Id == TEXT("handThrottle")) bBack ? OnHandThrottleDown() : OnHandThrottleUp();
	else if (Id == TEXT("lamps")) OnLights();
	else if (Id == TEXT("ctis")) Want.Ctis = int8(FMath::Clamp(int32(Want.Ctis) + (bBack ? -1 : 1), -1, 1));   // (back: pump them UP, +1)
	else if (Id == TEXT("workLights")) Want.bWorkLights = !Want.bWorkLights;   // (the work lamps an upgrade brings: Docs/VehicleUpgrades.md)
	else if (Id == TEXT("heater")) Want.bHeater = !Want.bHeater;   // (V4: a heater and demister's switch)
	else if (Id == TEXT("blade")) Want.bBlade = !Want.bBlade;   // (V5: the dozer blade, up or down)
	else if (Id == TEXT("spade")) Want.bSpade = !Want.bSpade;   // (V5: the recovery spade, up or down)
	else if (Id == TEXT("cabLight")) Want.bCabLight = !Want.bCabLight;   // (her cab light: Vehicle/DITruckCab)
	else if (Id == TEXT("wipers")) Want.bWipers = !Want.bWipers;         // (her windscreen wipers)
	else if (Id == TEXT("searchlight")) Want.bSearchlight = !Want.bSearchlight;   // (an upgrade's searchlight: Vehicle/DITruckLamps)
	else if (Id == TEXT("beacons")) Want.bBeacons = !Want.bBeacons;               // (an upgrade's amber beacons)
	else return false;   // (the winch lever: not in the port yet)
	// Each switch clicks under the hand (0.13.0: "no click sounds" in the Scout's cab): the soundscape's recorded
	// switch, at the driver's head, heard in her cab; the starter's own sounds are its own.
	const FVector Hand = Camera ? Camera->GetComponentLocation() : GetActorLocation();
	DISoundBank::Play(this, TEXT("switch"), Hand, Id == TEXT("starter") ? 0.8f : 1.f);
	return true;
}

bool ADITruck::CheckCabView(FString& Why) const
{
	const DeadIronSim::CabSeat* S = Seat();
	if (!S || !SimPtr) { Why = TEXT("no seat for her kind in Data/Vehicles/cabs.json"); return false; }
	if (!bCabView) { Why = TEXT("not in the cab view"); return false; }
	// The head's resting place (the arm's end), in her design frame, against her seat's eye; the camera
	// itself moves with the head (Docs/Camera.md), never further than the neck lets it.
	const V3 At = DITruckFrame::FromUnreal(DesignFrame().InverseTransformPosition(Arm->GetSocketLocation(USpringArmComponent::SocketName)));
	const double Off = (At - S->Eye).Length();
	if (Off > 0.02)
	{
		Why = FString::Printf(TEXT("the camera is at (%.2f, %.2f, %.2f), %.0f cm from her driver's eye (%.2f, %.2f, %.2f)"), At.x, At.y, At.z, Off * 100.0, S->Eye.x, S->Eye.y, S->Eye.z);
		return false;
	}
	const DeadIronCamera::HeadTune& T = DeadIronCamera::DefaultTune();
	const double Neck = FMath::Sqrt(T.MostFore * T.MostFore + T.MostSide * T.MostSide + T.MostUp * T.MostUp);
	const double Head = FVector::Dist(Camera->GetComponentLocation(), Arm->GetSocketLocation(USpringArmComponent::SocketName)) / 100.0;
	if (Head > Neck + 0.005)
	{
		Why = FString::Printf(TEXT("the head is %.0f cm from her driver's eye, past the neck's %.0f cm"), Head * 100.0, Neck * 100.0);
		return false;
	}
	return true;
}

void ADITruck::OnLeave()
{
	if (HasAuthority()) Leave();
	else ServerLeave();
}

bool ADITruck::IsOver() const
{
	return GetActorUpVector().Z < FMath::Cos(FMath::DegreesToRadians(OverLean));
}

void ADITruck::LayOver(double Roll)
{
	if (!HasAuthority() || !State) return;
	State->Rot = DeadIronSim::Quat::Mul(State->Rot, DeadIronSim::Quat::FromAxisAngle(DeadIronSim::V3(0, 0, 1), -Roll)).Normalized();
	State->Pos.y += FMath::Abs(FMath::Sin(Roll)) * 0.35;
	State->Vel = State->AngVel = DeadIronSim::V3();
	CurPos = PrevPos = DITruckFrame::ToUnreal(State->Pos);
	CurRot = PrevRot = DITruckFrame::ToUnreal(State->Rot);
	SetActorLocationAndRotation(CurPos, CurRot, false, nullptr, ETeleportType::ResetPhysics);
	UE_LOG(LogDITruckModel, Log, TEXT("%s laid over (a test) at %s"), *GetName(), *CurPos.ToString());
}

void ADITruck::RightHer()
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!HasAuthority() || !State || !SimPtr || !Trucks) return;
	// Stood on what she lies on: a deck, planks, a bridge or a floor that moves or can be moved stand above
	// the estate's ground, and the sim's ground alone would stand her under them (8 Dec: the drive test's
	// pad, 30 m over the fields, righted the trucks onto the slopes under it).
	struct FRightGround : DeadIronSim::ITerrain
	{
		const DeadIronSim::ITerrain& Base;
		const UWorld* W = nullptr;
		double TopY = 0;
		FCollisionObjectQueryParams Types;
		FCollisionQueryParams Params{SCENE_QUERY_STAT(DITruckRight), false};
		explicit FRightGround(const DeadIronSim::ITerrain& InBase) : Base(InBase) {}
		double Height(double X, double Z) const override
		{
			const double G = Base.Height(X, Z);
			if (!W || TopY <= G) return G;
			TArray<FHitResult> Hits;
			W->LineTraceMultiByObjectType(Hits, DITruckFrame::ToUnreal(DeadIronSim::V3(X, TopY, Z)), DITruckFrame::ToUnreal(DeadIronSim::V3(X, G, Z)), Types, Params);
			for (const FHitResult& H : Hits)
			{
				// (Not another truck's roof, and only a top: under 45 degrees. Only something she could lie on:
				// at least 1.5 m across both ways (a deck, a pad, a floor), not a lamp, a can or a hoist's hook.)
				if (!H.bBlockingHit || Cast<ADITruck>(H.GetActor()) || H.ImpactNormal.Z < 0.7) continue;
				const UPrimitiveComponent* Pc = H.GetComponent();
				const FVector Ext = Pc ? Pc->Bounds.BoxExtent : FVector::ZeroVector;
				if (Ext.X < 75.0 || Ext.Y < 75.0) continue;
				return FMath::Max(G, DITruckFrame::FromUnreal(H.ImpactPoint).y);
			}
			return G;
		}
		double Softness(double X, double Z) const override { return Base.Softness(X, Z); }
		int Surface(double X, double Z) const override { return Base.Surface(X, Z); }
	};
	FRightGround On(Trucks->GroundAround(State->Pos.y));
	On.W = GetWorld();
	// (From her middle down: what she lies on is under her middle. 8 Dec: traced from 3 m over her, the
	// truck in the shed bay was stood on something 3.7 m up.)
	On.TopY = State->Pos.y + 0.3;
	On.Types.AddObjectTypesToQuery(ECC_PhysicsBody);
	On.Types.AddObjectTypesToQuery(ECC_WorldDynamic);
	On.Params.AddIgnoredActor(this);
	SimPtr->Right(*State, On);
	// (Drawn there at once: no sliding over from where she lay.)
	CurPos = PrevPos = DITruckFrame::ToUnreal(State->Pos);
	CurRot = PrevRot = DITruckFrame::ToUnreal(State->Rot);
	// (Her body stood where her state is, still.)
	SetActorLocationAndRotation(CurPos, CurRot, false, nullptr, ETeleportType::ResetPhysics);
	ApplyMass();
	UE_LOG(LogDITruckModel, Log, TEXT("%s stood back on her wheels at %s"), *GetName(), *CurPos.ToString());
}


