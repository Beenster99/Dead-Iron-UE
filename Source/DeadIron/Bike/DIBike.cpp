#include "Bike/DIBike.h"

#include "Bike/DIBikeFrame.h"
#include "Bike/DIBikeHands.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Bike/DIBikePhysics.h"
#include "Bike/DIBikeSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Camera/CameraTypes.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "Fix/DIEngineAudio.h"
#include "Water/DIWaterSubsystem.h"
#include "Game/DIKeys.h"
#include "UI/DIPrompts.h"
#include "Game/DIPlayerController.h"
#include "Game/DISettings.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Pad/DIPad.h"
#include "Physics/PhysicsInterfaceCore.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sim/Bike/BikeData.h"
#include "Sim/Bike/FuelModel.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DITruckPhysics.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIBikeRide, Log, All);

using TorqueSim::M3;
using TorqueSim::V3;
using namespace DIBikeFrame;

namespace DIBikeDetail
{
constexpr float ShowEvery = 1.f / 30.f;       // the snapshot's rate
constexpr double StandLeanDeg = 9.0;          // parked on the side stand, leaning on it to the left
constexpr double ParkSag = 0.03;              // m, each end's springs under the bike alone
constexpr float LeaveSpeed = 3.f;             // m/s: slower than this to get off
constexpr float ReachCm = 160.f;              // the Board key's reach, from the seat
constexpr float ChaseBack = 330.f, ChaseUp = 140.f, ChaseFov = 85.f;
// [M3] The rider's own view: back in the head (cm), up, dipped (deg) and as wide as a helmet camera's (before the
// player's own field of view setting, which moves both views as it moves the walker's).
constexpr float EyesBackCm = 16.f, EyesUpCm = 4.f, EyesDipDeg = -17.f, EyesFov = 100.f;
// [M3] Respawn on the bike: after this long tumbling (s) and for this long (s); a good spot noted this often (s), no
// deeper in water than this (m, a burn crossing's 0.22 is fine); a resting place this far below the last good spot
// (cm) is down a drop: back to the good spot.
constexpr float RespawnAfter = 1.2f, RespawnWithin = 60.f, SafeEvery = 1.f, SafeWading = 0.3f, DropTooFarCm = 400.f;
// [M2] The roost off the back tyre stays this far under the chase camera, so it flies off below the view rather
// than across it (the person's 0.20.2 ride: "the mud that comes off the rear tyre should go underneath the 3rd
// person camera as its quite distracting"). Only for the bike the camera's on, and only from behind.
constexpr float RoostUnderCam = 60.f, RoostLeast = 40.f;

// "corvano_mx" -> "CorvanoMx" (the importer's folder and mesh names: Tools/bikes/ue_import_bikes.py).
// (M4) A bike's folder: Data/Bikes/<id>, or for the person's bought bikes Data/Bikes/Bought/<id> (on their PC only,
// ignored by git: the models are bought; Tools/bikes/bought/install.py).
FString DataDir(const FString& Id)
{
	const FString Own = FPaths::ProjectDir() / TEXT("Data/Bikes") / Id;
	if (FPaths::FileExists(Own / TEXT("ride.json"))) return Own;
	return FPaths::ProjectDir() / TEXT("Data/Bikes/Bought") / Id;
}

FString TitleOf(const FString& Id)
{
	FString Out;
	bool bUp = true;
	for (const TCHAR C : Id)
	{
		if (C == TEXT('_'))
		{
			bUp = true;
			continue;
		}
		Out.AppendChar(bUp ? FChar::ToUpper(C) : C);
		bUp = false;
	}
	return Out;
}

UStaticMesh* MeshOf(const FString& Title, const FString& Group)
{
	const FString Name = FString::Printf(TEXT("SM_%s_%s"), *Title, *Group);
	const FString Folder = FString(TEXT("/Game/Bikes")) / Title;
	if (UStaticMesh* M = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, *FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet)))
		return M;
	// (Interchange may file it in a subfolder: found by name.)
	TArray<FAssetData> List;
	if (IAssetRegistry* Registry = IAssetRegistry::Get()) Registry->GetAssetsByPath(FName(*Folder), List, true);
	for (const FAssetData& A : List)
		if (A.AssetName.ToString() == Name) return Cast<UStaticMesh>(A.GetAsset());
	return nullptr;
}

// How a part's mesh lies on the bike: its AxisX/AxisY/AxisZ sockets (Tools/bikes/ue_import_bikes.py: 1 cm along where
// Blender's x forward, y left and z up landed, measured on an axis probe) turned onto the actor's nose (-Y), left (-X)
// and up (+Z). False with none (an import before the sockets): the frame the importer was assumed to use.
bool MeshTurn(const UStaticMesh* Mesh, FTransform& Out)
{
	FVector Ax[3];
	const TCHAR* Names[3] = {TEXT("AxisX"), TEXT("AxisY"), TEXT("AxisZ")};
	for (int32 I = 0; I < 3; ++I)
	{
		const UStaticMeshSocket* S = Mesh ? Mesh->FindSocket(FName(Names[I])) : nullptr;
		if (!S || S->RelativeLocation.IsNearlyZero()) return false;
		Ax[I] = S->RelativeLocation.GetSafeNormal();
	}
	// (Row-vector matrices: A takes Blender's axes to the mesh's, B to the actor's; the part's turn is A's inverse then B.)
	const FMatrix A(Ax[0], Ax[1], Ax[2], FVector::ZeroVector);
	const FMatrix B(FVector(0, -1, 0), FVector(-1, 0, 0), FVector(0, 0, 1), FVector::ZeroVector);
	Out = FTransform(A.Inverse() * B);
	return true;
}

bool ReadJson(const FString& Path, TSharedPtr<FJsonObject>& Out)
{
	FString Text;
	return FFileHelper::LoadFileToString(Text, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Out) && Out.IsValid();
}

FVector ModelPoint(const TSharedPtr<FJsonObject>& Points, const TCHAR* Key)
{
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	if (!Points || !Points->TryGetArrayField(Key, A) || A->Num() < 3) return FVector::ZeroVector;
	return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
}

// About a line through Pivot (actor cm): a transform on the root turned by Q there.
FTransform TurnAbout(const FTransform& Rest, const FVector& Pivot, const FQuat& Q)
{
	return FTransform(Q * Rest.GetRotation(), Pivot + Q.RotateVector(Rest.GetLocation() - Pivot), Rest.GetScale3D());
}
} // namespace DIBikeDetail
using namespace DIBikeDetail;

ADIBike::ADIBike()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = true;
	// Its body is Chaos's on every machine, as a truck's: the host's simulates it, a guest's is pulled to the host's.
	SetReplicatingMovement(true);
	SetPhysicsReplicationMode(EPhysicsReplicationMode::PredictiveInterpolation);
	SetNetUpdateFrequency(30.f);
	SetNetCullDistanceSquared(FMath::Square(150000.f));
	AutoPossessAI = EAutoPossessAI::Disabled;
	bUseControllerRotationYaw = bUseControllerRotationPitch = bUseControllerRotationRoll = false;

	Root = CreateDefaultSubobject<UBoxComponent>(TEXT("Chassis"));
	Root->SetMobility(EComponentMobility::Movable);
	Root->InitBoxExtent(FVector(5.f));
	// (No shape of its own that touches anything: the welded frame and stops are its shape.)
	Root->SetCollisionObjectType(ECC_Vehicle);
	Root->SetCollisionResponseToAllChannels(ECR_Ignore);
	Root->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Root->SetGenerateOverlapEvents(false);
	Root->SetHiddenInGame(true);
	Root->SetLinearDamping(0.f);
	Root->SetAngularDamping(0.f);
	Root->BodyInstance.bUseCCD = true;
	RootComponent = Root;

	auto Solid = [](UPrimitiveComponent* C) {
		C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		C->SetCollisionObjectType(ECC_Vehicle);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		for (const ECollisionChannel Ch : {ECC_WorldStatic, ECC_WorldDynamic, ECC_PhysicsBody, ECC_Vehicle, ECC_Pawn, ECC_Visibility, ECC_Camera})
			C->SetCollisionResponseToChannel(Ch, ECR_Block);
		C->SetCollisionResponseToChannel(DITruckPhysics::TruckChannel, ECR_Block);
		C->SetGenerateOverlapEvents(false);
		C->SetHiddenInGame(true);
	};
	EngineBox = CreateDefaultSubobject<UBoxComponent>(TEXT("Frame"));
	EngineBox->SetupAttachment(Root);
	Solid(EngineBox);
	FrontStop = CreateDefaultSubobject<USphereComponent>(TEXT("FrontStop"));
	FrontStop->SetupAttachment(Root);
	Solid(FrontStop);
	RearStop = CreateDefaultSubobject<USphereComponent>(TEXT("RearStop"));
	RearStop->SetupAttachment(Root);
	Solid(RearStop);

	EngineSound = CreateDefaultSubobject<UDIEngineAudio>(TEXT("EngineSound"));
	EngineSound->SetupAttachment(Root);
	EngineSound->SetVoiceOnly(true);
	Headlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Headlight"));
	Headlight->SetupAttachment(Root);
	Headlight->SetIntensityUnits(ELightUnits::Candelas);
	Headlight->SetIntensity(6000.f);
	Headlight->SetAttenuationRadius(6000.f);
	Headlight->SetOuterConeAngle(28.f);
	Headlight->SetInnerConeAngle(12.f);
	Headlight->SetLightColor(FLinearColor(1.f, 0.95f, 0.85f));
	Headlight->SetVisibility(false);
	TailLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("TailLight"));
	TailLight->SetupAttachment(Root);
	TailLight->SetIntensityUnits(ELightUnits::Candelas);
	TailLight->SetIntensity(4.f);
	TailLight->SetAttenuationRadius(300.f);
	TailLight->SetLightColor(FLinearColor(1.f, 0.05f, 0.02f));
	Speedo = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Speedo"));
	Speedo->SetupAttachment(Root);
	Speedo->SetHorizontalAlignment(EHTA_Center);
	Speedo->SetVerticalAlignment(EVRTA_TextCenter);
	Speedo->SetWorldSize(2.4f);   // cm a line: a trip meter's figures
	Speedo->SetTextRenderColor(FColor(255, 196, 120));
	Speedo->SetCastShadow(false);
	Speedo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Speedo->SetVisibility(false);
	TailLight->SetVisibility(false);
}

void ADIBike::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIBike, BikeId);
	DOREPLIFETIME(ADIBike, Show);
	DOREPLIFETIME(ADIBike, Rider);
	DOREPLIFETIME(ADIBike, FellRider);
}

float ADIBike::Assist()
{
	// (Settings > Gameplay > Riding realism: 0 full sim .. 1 easy.)
	return FMath::Clamp(FDISettings::Get().BikeAssist, 0.f, 1.f);
}

// ---- data and model ----

bool ADIBike::LoadData()
{
	const FString Id = BikeId.ToString();
	const FString Dir = DataDir(Id);
	BikeTitle = TitleOf(Id);
	BikeName = BikeTitle;
	std::string Error;
	DeadIronSim::Json J;
	const FString RidePath = FPaths::ConvertRelativePathToFull(Dir / TEXT("ride.json"));
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*RidePath), J, &Error) || !TorqueSim::BikeSpecFromJson(J, Spec, &Error))
	{
		UE_LOG(LogDIBikeRide, Error, TEXT("DI BIKE: %s: %s"), *RidePath, UTF8_TO_TCHAR(Error.c_str()));
		return false;
	}
	if (const DeadIronSim::Json* N = J.Get("name"); N && !N->S.empty()) BikeName = UTF8_TO_TCHAR(N->S.c_str());
	TankLitres = FMath::Max(1.0, TorqueSim::BikeTankLitres(J));
	if (const DeadIronSim::Json* E = J.Get("engine")) Displacement = E->Num("displacement", 450.0);
	Fuel = TankLitres;

	// The sim, on the host (a guest draws from the snapshot).
	if (HasAuthority())
	{
		SimPtr = MakeUnique<TorqueSim::BikeSim>();
		TorqueSim::BikeSim& S = *SimPtr;
		S.Setup(Spec);
		S.ExternalBody = true;
		S.AutoShift = true;
		S.StopEngine();
		S.FuelLitres = Fuel;
		Ground.World = GetWorld();
		Ground.Probe.World = GetWorld();
		Ground.Probe.Ignore.Add(this);
		S.Ray = [this](const V3& From, const V3& To) { return Ground.Ray(From, To); };
		// (M1) The soft ground and the water, as the trucks' wheels feel them.
		S.Soil = [this](const TorqueSim::SoilIn& In, TorqueSim::SoilOut& Out) { Ground.Soil(In, Out); };
		S.Water = [this](double X, double Z, TorqueSim::WaterHit& Out) { return Ground.WaterAt(X, Z, Out); };
	}

	TSharedPtr<FJsonObject> Model;
	if (ReadJson(Dir / TEXT("model.json"), Model))
	{
		BuildModel(Model);
	}
	else
	{
		UE_LOG(LogDIBikeRide, Warning, TEXT("DI BIKE: %s has no model.json (Tools/bikes/split_bike.py)"), *Id);
	}
	SetupBody();
	return true;
}

bool ADIBike::IsWheelMesh(const UStaticMeshComponent* C) const
{
	for (const FGroup& G : Groups)
		if (G.Mesh == C) return G.Id == FName(TEXT("front_wheel")) || G.Id == FName(TEXT("rear_wheel"));
	return false;
}

ADIBike::FGroup* ADIBike::Group(const TCHAR* Id)
{
	const FName N(Id);
	for (FGroup& G : Groups)
		if (G.Id == N) return &G;
	return nullptr;
}

void ADIBike::BuildModel(const TSharedPtr<FJsonObject>& Model)
{
	const TSharedPtr<FJsonObject>* PointsP = nullptr;
	const TSharedPtr<FJsonObject>* PivotsP = nullptr;
	Model->TryGetObjectField(TEXT("points"), PointsP);
	Model->TryGetObjectField(TEXT("pivots"), PivotsP);
	const TSharedPtr<FJsonObject> Points = PointsP ? *PointsP : nullptr;
	const TSharedPtr<FJsonObject> Pivots = PivotsP ? *PivotsP : nullptr;
	const V3 Com = SimPtr ? SimPtr->BodyCom() : V3(0.0, Spec.ComHeight - Spec.RearRadius, 0.06 + Spec.ComOffset.z);
	// A model point (m: forward from the rear axle, left, up) in the actor's frame (cm).
	auto At = [&](const FVector& P) { return BodyToActor(ModelToBody(P.X, P.Y, P.Z, Spec.Wheelbase, Spec.RearRadius), Com); };
	auto Point = [&](const TCHAR* K) { return At(ModelPoint(Points, K)); };
	const FVector SteerTop = Point(TEXT("steer_top"));
	SteerPivot = Point(TEXT("steer_bottom"));
	SteerAxis = (SteerTop - SteerPivot).GetSafeNormal();
	if (SteerAxis.IsNearlyZero()) SteerAxis = DirToUnreal(V3(0.0, std::cos(TorqueSim::DegToRad(Spec.RakeDeg)), std::sin(TorqueSim::DegToRad(Spec.RakeDeg))));
	ForkDir = DirToUnreal(Spec.ForkPath).GetSafeNormal();
	FrontAxle = Point(TEXT("front_axle"));
	RearAxle = Point(TEXT("rear_axle"));
	SwingPivot = Point(TEXT("swing_pivot"));
	ShockTop = Point(TEXT("shock_top"));
	ShockBottom = Point(TEXT("shock_bottom"));
	HipAt = Point(TEXT("hip"));
	const FVector Grip = ModelPoint(Points, TEXT("grip")), Peg = ModelPoint(Points, TEXT("peg"));
	for (int32 S = 0; S < 2; ++S)
	{
		// ([0] left: the model's +y; [1] right.)
		const double Side = S == 0 ? 1.0 : -1.0;
		GripAt[S] = At(FVector(Grip.X, FMath::Abs(Grip.Y) * Side, Grip.Z));
		PegAt[S] = At(FVector(Peg.X, FMath::Abs(Peg.Y) * Side, Peg.Z));
	}
	GroundBelowCom = (Com.y + Spec.RearRadius) * 100.0;
	const TSharedPtr<FJsonObject>* StandP = nullptr;
	if (Model->TryGetObjectField(TEXT("stand"), StandP))
	{
		const TArray<TSharedPtr<FJsonValue>>* Ax = nullptr;
		if ((*StandP)->TryGetArrayField(TEXT("axis"), Ax) && Ax->Num() >= 3)
		{
			// (Model axes: forward, left, up. Its turn in the actor: a direction through ModelToBody's swap, which
			// is a reflection, so a turn's axis is negated too: Docs/Bikes.md "Frames".)
			const V3 D(-(*Ax)[1]->AsNumber(), (*Ax)[2]->AsNumber(), -(*Ax)[0]->AsNumber());
			StandAxis = -DirToUnreal(D).GetSafeNormal();
		}
		StandDownDeg = float((*StandP)->GetNumberField(TEXT("angleDownDeg")));
		const TArray<TSharedPtr<FJsonValue>>* Pv = nullptr;
		if ((*StandP)->TryGetArrayField(TEXT("pivot"), Pv) && Pv->Num() >= 3) StandPivot = At(FVector((*Pv)[0]->AsNumber(), (*Pv)[1]->AsNumber(), (*Pv)[2]->AsNumber()));
	}

	// The groups' meshes, each hung on the root at its pivot, turned as the model's axes are (X forward is the nose, -Y).
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Model->TryGetArrayField(TEXT("groups"), List)) return;
	const FQuat ModelTurn = FRotator(0.f, -90.f, 0.f).Quaternion();
	int32 Made = 0, Unmeasured = 0;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject> G = V->AsObject();
		if (!G) continue;
		const FString Id = G->GetStringField(TEXT("id"));
		FGroup Gr;
		Gr.Id = FName(*Id);
		const FVector Pivot = At(ModelPoint(Pivots, *Id));
		Gr.Rest = FTransform(ModelTurn, Pivot);
		UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this, FName(*(TEXT("Part_") + Id)));
		M->SetupAttachment(Root);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (UStaticMesh* Mesh = MeshOf(BikeTitle, Id))
		{
			M->SetStaticMesh(Mesh);
			++Made;
			FTransform Turn;
			if (MeshTurn(Mesh, Turn))
			{
				Turn.SetTranslation(Pivot);
				Gr.Rest = Turn;
			}
			else
				++Unmeasured;
		}
		M->SetRelativeTransform(Gr.Rest);
		M->RegisterComponent();
		Gr.Mesh = M;
		Groups.Add(Gr);
	}
	bModel = Made > 0;
	if (Unmeasured > 0)
	{
		UE_LOG(LogDIBikeRide, Warning, TEXT("DI BIKE: %s: %d parts have no AxisX/Y/Z sockets: laid as the importer was assumed to (run Tools/bikes/ue_import_bikes.py all)"), *BikeId.ToString(), Unmeasured);
	}
	if (Made < Groups.Num())
	{
		UE_LOG(LogDIBikeRide, Warning, TEXT("DI BIKE: %s: %d of %d parts imported (run Tools/bikes/ue_import_bikes.py in the editor)"), *BikeId.ToString(), Made, Groups.Num());
	}

	// The lamps: the headlight at the front of the bars, the tail light over the back of the seat.
	Headlight->SetRelativeLocation(SteerPivot + SteerAxis * 25.f + FVector(0.f, -15.f, 0.f));
	Headlight->SetRelativeRotation(FRotator(-4.f, -90.f, 0.f));
	TailLight->SetRelativeLocation(At(FVector(-0.05, 0.0, 0.95)));
	// The speedo on the top clamp, a little up the steering axis and back toward the rider.
	SpeedoAt = SteerTop + SteerAxis * 6.f + FVector(0.f, 4.f, 0.f);
	Speedo->SetVisibility(true);
}

void ADIBike::SetupBody()
{
	// The frame and engine as one box: from the swingarm pivot forward to the steering head, the sump to the seat.
	// Its floor, like the wheels' stops below, is raised by as deep as a tyre may dig into soft ground (dirt.json's
	// maxSink): in a bog the sim's wheels sit that far below the surveyed surface, which is what Chaos's shapes meet,
	// and the belly slides on the mud there rather than catching on the hard ground under it.
	const double Dug = FMath::Max(0.0, FDIBikeGround::Dirt().MaxSink);
	const V3 Com = SimPtr ? SimPtr->BodyCom() : V3(0.0, Spec.ComHeight - Spec.RearRadius, 0.06 + Spec.ComOffset.z);
	auto At = [&](double X, double Z) { return BodyToActor(ModelToBody(X, 0.0, Z, Spec.Wheelbase, Spec.RearRadius), Com); };
	const FVector A = At(0.40, 0.30 + Dug), B = At(1.12, 1.00);
	EngineBox->SetRelativeLocation((A + B) * 0.5);
	EngineSound->SetRelativeLocation((A + B) * 0.5);   // (its voice from the engine, in the frame)
	EngineBox->SetBoxExtent(FVector(14.f, FMath::Abs(A.Y - B.Y) * 0.5f, FMath::Abs(A.Z - B.Z) * 0.5f));
	// The wheels as they bottom out (full travel): what it lands on when the springs can give no more (the sim's own
	// bump stops take a hard landing first; these are the backstop). Smaller than the tyres by as deep as a tyre may
	// dig into soft ground (dirt.json's maxSink): the sim's wheel sits that far below the surveyed surface in a bog, and
	// a stop as big as the tyre then met the hard terrain under the mud at speed, as the fork dived, and Chaos threw the
	// bike off (0.20.2 bike test, 2 falls in 3 runs: comp 0/0, over at 1.3-1.5 s in). Still well outside the rims.
	const V3 FrontFull = V3(0.0, 0.0, -Spec.Wheelbase * 0.5) + Spec.ForkPath * Spec.FrontTravel;
	const V3 RearFull = Spec.RearAxleAt(Spec.RearTravel);
	FrontStop->SetRelativeLocation(BodyToActor(FrontFull, Com));
	FrontStop->SetSphereRadius(float((Spec.FrontRadius - Dug) * 100.0 - 3.0));
	RearStop->SetRelativeLocation(BodyToActor(RearFull, Com));
	RearStop->SetSphereRadius(float((Spec.RearRadius - Dug) * 100.0 - 3.0));
	for (UPrimitiveComponent* C : {(UPrimitiveComponent*)EngineBox.Get(), (UPrimitiveComponent*)FrontStop.Get(), (UPrimitiveComponent*)RearStop.Get()})
		C->WeldTo(Root);
}

void ADIBike::ApplyMass()
{
	if (!Root || !Root->IsSimulatingPhysics()) return;
	FBodyInstance* BI = Root->GetBodyInstance();
	if (!BI || !BI->ActorHandle) return;
	const double M = Spec.TotalMass;
	if (FMath::Abs(double(BI->GetBodyMass()) - M) < 0.5) return;
	// The sim's inertia (pitch about x, yaw about y, roll about z: kg m^2) on Unreal's axes (+X right, +Y back, +Z up), kg cm^2.
	const FVector Inertia(Spec.Inertia.x * 1e4, Spec.Inertia.z * 1e4, Spec.Inertia.y * 1e4);
	FPhysicsCommand::ExecuteWrite(BI->ActorHandle, [&](const FPhysicsActorHandle& Actor) {
		FPhysicsInterface::SetMass_AssumesLocked(Actor, float(M));
		FPhysicsInterface::SetMassSpaceInertiaTensor_AssumesLocked(Actor, Inertia);
		FPhysicsInterface::SetComLocalPose_AssumesLocked(Actor, FTransform::Identity);
	});
}

// ---- life ----

void ADIBike::BeginPlay()
{
	Super::BeginPlay();
	LoadData();
	if (UDIBikeSubsystem* Bikes = UDIBikeSubsystem::Get(this)) Bikes->Register(this);
	// (Spawned parked: PlaceAt. A guest's copy simulates once the host's does: OnRep_Show.)
	if (!HasAuthority()) Root->SetSimulatePhysics(false);
}

void ADIBike::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UDIBikeSubsystem* Bikes = UDIBikeSubsystem::Get(this)) Bikes->Unregister(this);
	RemoveMapping();
	Super::EndPlay(Reason);
}

bool ADIBike::UsesBody() const { return Root && Root->IsSimulatingPhysics(); }

void ADIBike::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// The rider's controls, from his machine.
	if (IsLocallyControlled())
	{
		PadControls();
		const APlayerController* PC = Cast<APlayerController>(GetController());
		Want.Throttle = FMath::Max(KeyThrottle, PC ? FDIKeys::PadValue(PC, EDIKey::Throttle, true) : 0.f);
		Want.Front = FMath::Max(KeyFront, PC ? FDIKeys::PadValue(PC, EDIKey::Brake, true) : 0.f);
		Want.Rear = FMath::Max(KeyRear, (PC && FDIKeys::PadDown(PC, EDIKey::Handbrake, true)) ? 1.f : 0.f);
		Want.Lean = KeyLean;
		Want.Shift = KeyShift;
		if (bTestIn) Want = TestIn;
		if (!(Want == Sent))
		{
			Sent = Want;
			ServerInput(Want);
		}
		LookIdle += DeltaSeconds;
		// (Let go of the look: it comes back ahead after a moment.)
		if (LookIdle > 1.5f) ChaseLook = FMath::RInterpTo(ChaseLook, FRotator::ZeroRotator, DeltaSeconds, 2.f);
	}
	if (HasAuthority() && SimPtr)
	{
		FDIBikeShow Now;
		{
			FScopeLock L(&Lock);
			HostIn = Rider ? HostIn : FDIBikeInput();
			Now = Stepped;
			Ground.Water = UDIWaterSubsystem::WaterOf(this);   // (the world's water, read on the physics thread)
			if (!StartRefused.empty())
			{
				Say(UTF8_TO_TCHAR(StartRefused.c_str()));
				StartRefused.clear();
			}
			// Fuel: what the engine burns for the power it makes (Torque Shed's FuelModel).
			if (SimPtr->EngineOn)
			{
				TorqueSim::FuelModel F;
				F.Displacement = Displacement;
				const double FullKw = Spec.PeakTorque * Spec.PeakTorqueRpm * TorqueSim::TAU / 60.0 / 1000.0;
				Fuel = FMath::Max(0.0, Fuel - F.LitresPerHour(SimPtr->EngineKw, SimPtr->Rpm, FullKw) * DeltaSeconds / 3600.0);
				if (Fuel <= 0.0) bStopAsk = true;
			}
			SimPtr->FuelLitres = Fuel;
		}
		Now.FuelLitres = float(Fuel);
		Now.bLights = bLights;
		Now.bStand = bParked;
		if (bParked)
		{
			Now.Comp[0] = Now.Comp[1] = float(ParkSag);
			Now.Speed = 0.f;
			Now.Steer = -0.35f;   // parked with the bars turned to the left, as on a side stand
		}
		const float T = GetWorld()->GetTimeSeconds();
		if (T - ShowSentAt >= ShowEvery)
		{
			ShowSentAt = T;
			Show = Now;
		}
		if (Now.bCrashed && Rider) HostCrashed();
		if (Rider) NoteSafeSpot(Now);
		if (FellRider && GetWorld()->GetTimeSeconds() - FellAt > RespawnWithin) FellRider = nullptr;
		ApplyMass();
	}
	Headlight->SetVisibility(Show.bLights);
	TailLight->SetVisibility(Show.bLights);
	{
		// (The host hears its own sim every frame; a guest, the 30-a-second snapshot, which the voice eases between.)
		FDIBikeShow Heard = Show;
		if (HasAuthority() && SimPtr)
		{
			FScopeLock L(&Lock);
			Heard = Stepped;
		}
		FeedSound(Heard, DeltaSeconds);
	}
	DrawModel(DeltaSeconds);
}

void ADIBike::OnRep_Show()
{
	FScopeLock L(&Lock);
	Stepped.Force = Show.Force;
	Stepped.Torque = Show.Torque;
	Stepped.bStand = Show.bStand;
	Stepped.bCrashed = Show.bCrashed;
	// A guest's copy simulates while the host's does (pulled to it by the physics replication), still when parked.
	if (Root && Root->IsSimulatingPhysics() == Show.bStand) Root->SetSimulatePhysics(!Show.bStand);
}

// ---- physics thread ----

void ADIBike::PhysicsSubstep(double Dt)
{
	if (!SimPtr || bParked) return;
	const DIBikePhysics::FBody Body = DIBikePhysics::BodyOf(Root);
	if (!Body.Valid() || !Body.IsDynamic()) return;
	FScopeLock L(&Lock);
	TorqueSim::BikeSim& S = *SimPtr;
	if (bPlaceNext)
	{
		bPlaceNext = false;
		S.Place(V3(), 0.0);
		S.Drowned = bDrowned;   // (getting on doesn't dry it out)
	}
	if (bResetGround)
	{
		bResetGround = false;
		Ground.Reset();
	}
	S.Standing = bStanding;
	S.Throttle = bHeld ? 0.f : HostIn.Throttle;
	S.FrontBrake = bHeld ? 1.f : HostIn.Front;
	S.RearBrake = bHeld ? 1.f : HostIn.Rear;
	S.LeanInput = HostIn.Lean;
	S.BodyShift = HostIn.Shift;
	S.Assist = Assist();
	if (bStartAsk)
	{
		bStartAsk = false;
		StartRefused = S.StartEngine();
	}
	if (bStopAsk)
	{
		bStopAsk = false;
		S.StopEngine();
	}
	V3 Com, Vel, W;
	M3 R;
	Body.Read(Com, R, Vel, W);
	S.SetBody(Com, R, Vel, W);
	S.Step(Dt);
	Body.AddForceTorque(S.BodyForce, S.BodyTorque);
	if (S.Drowned && !bDrowned) StartRefused = "Water in the airbox: the engine's drowned. Fetch the bike back to the lean-to.";
	bDrowned = S.Drowned;

	FDIBikeShow& O = Stepped;
	O.Steer = float(S.Steer);
	for (int32 I = 0; I < 2; ++I)
	{
		O.Comp[I] = float(S.Wheels[I].Compression);
		O.Spin[I] = float(S.Wheels[I].Spin);
	}
	O.Rpm = float(S.Rpm);
	O.Speed = float(S.Speed);
	O.Throttle = float(S.ThrottleNow());
	O.Lean = float(S.LeanAngle);
	O.Gear = int8(S.Gear);
	O.bEngine = S.EngineOn;
	O.bCranking = S.IsStarting();
	O.bStanding = S.Standing;
	O.bDrowned = S.Drowned;
	O.RiderBob = float(S.RiderBob);
	O.Wading = float(FMath::Max(S.Wheels[0].Wading, S.Wheels[1].Wading));
	O.Touch = 0;
	for (int32 I = 0; I < 2; ++I)
	{
		O.Sink[I] = float(S.Wheels[I].Sink);
		O.Soft[I] = uint8(FMath::Clamp(S.Wheels[I].Soft, 0.0, 1.0) * 255.0 + 0.5);
		O.Touch |= S.Wheels[I].Contact ? uint8(1 << I) : uint8(0);
	}
	O.bCrashed = S.IsCrashed;
	O.Force = ToUnreal(S.BodyForce);
	O.Torque = AxialToUnreal(S.BodyTorque) * 10000.0;
}

void ADIBike::FeedSound(const FDIBikeShow& Now, float Dt)
{
	if (!EngineSound) return;
	// Its kind in voice.json is its id; its seed, the same on every machine and for its life (one of each bike in the
	// lean-to); how hard it pulls, the throttle while it drives (free in neutral or with the clutch in at a standstill).
	EngineSound->SetRecorded(BikeId.ToString(), float(Spec.Redline));
	EngineSound->SetVoice(GetTypeHash(BikeId) | 1u, Now.Gear != 0 && Now.Speed > 1.f ? FMath::Clamp(Now.Throttle, 0.f, 1.f) : 0.f);
	EngineSound->Feed(Now.Rpm, Now.Throttle, Now.bCranking, Now.bEngine, 0.f, 80.f, float(Spec.IdleRpm), Dt);
}

void ADIBike::GuestSubstep()
{
	const DIBikePhysics::FBody Body = DIBikePhysics::BodyOf(Root);
	if (!Body.Valid() || !Body.IsDynamic()) return;
	FScopeLock L(&Lock);
	if (Stepped.bStand || Stepped.bCrashed) return;
	Body.AddUnrealForceTorque(Stepped.Force, Stepped.Torque);
}

// ---- parked, placed, stood up ----

float ADIBike::NoseYaw() const { return GetActorRotation().Yaw - 90.f; }

bool ADIBike::GroundBelow(const FVector& At, FVector& Out) const
{
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBikeGround), false, this);
	if (Rider) Q.AddIgnoredActor(Rider);
	// The first face looking up below a little over the point (a bike's place, or where it lies): not from far above,
	// under a roof (0.20.1: from 1.5 m up, a trace begun inside the lean-to's box stood the bike on its roof), and
	// never a hit the trace began inside.
	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByChannel(Hits, At + FVector(0, 0, 60), At - FVector(0, 0, 400), ECC_Visibility, Q);
	for (const FHitResult& H : Hits)
		if (!H.bStartPenetrating && H.ImpactNormal.Z > 0.5f)
		{
			Out = H.ImpactPoint;
			return true;
		}
	Out = At;
	return false;
}

void ADIBike::Park(const FVector& GroundAt, float NoseYawDeg)
{
	bParked = true;
	Root->SetSimulatePhysics(false);
	// Upright, then leant over to its left on the stand about the line its tyres stand on.
	const FQuat Up = FRotator(0.f, NoseYawDeg + 90.f, 0.f).Quaternion();
	const FQuat Lean = FQuat(FVector::YAxisVector, -FMath::DegreesToRadians(StandLeanDeg));
	const FQuat Q = Up * Lean;
	const FVector Com = GroundAt + Q.RotateVector(FVector(0.0, 0.0, GroundBelowCom - ParkSag * 100.0));
	SetActorLocationAndRotation(Com, Q, false, nullptr, ETeleportType::TeleportPhysics);
	FScopeLock L(&Lock);
	HostIn = FDIBikeInput();
	// (The engine is stopped here, below. A stop left asked for waited out the parking, as no substep runs parked, and
	// then cancelled the starter of whoever got straight back on: RespawnOn, HostRaceStart.)
	bStartAsk = bStopAsk = false;
	Stepped.bEngine = Stepped.bCranking = false;
	Show.bEngine = Show.bCranking = false;   // (nor is it still shown running until the next snapshot)
	Stepped.Rpm = 0.f;
	Stepped.bCrashed = false;
	Show.bCrashed = false;   // ([M3] at once: getting straight back on (RespawnOn) mustn't wait for the next snapshot)
	Stepped.Speed = 0.f;
	Stepped.Force = Stepped.Torque = FVector::ZeroVector;
	if (SimPtr)
	{
		SimPtr->Place(V3(), 0.0);
		SimPtr->StopEngine();
	}
}

void ADIBike::Unpark()
{
	if (!bParked) return;
	// Off its stand and upright, on its wheels, ready to ride.
	FVector G;
	GroundBelow(GetActorLocation(), G);
	const FQuat Up = FRotator(0.f, NoseYaw() + 90.f, 0.f).Quaternion();
	SetActorLocationAndRotation(G + FVector(0.0, 0.0, GroundBelowCom + 3.0), Up, false, nullptr, ETeleportType::TeleportPhysics);
	bParked = false;
	Root->SetSimulatePhysics(true);
	Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Root->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	ApplyMass();
	FScopeLock L(&Lock);
	bPlaceNext = true;
}

void ADIBike::PlaceAt(const FVector& At, float YawDeg)
{
	if (!HasAuthority()) return;
	if (Rider) Leave();
	FVector G;
	GroundBelow(At, G);
	Park(G, YawDeg);
	ForceNetUpdate();
}

void ADIBike::StandUp()
{
	if (!HasAuthority() || Rider) return;
	// Picked up where it lies, facing the way it lay.
	const FVector Fwd = GetActorQuat().RotateVector(FVector(0.0, -1.0, 0.0));
	const float Yaw = Fwd.Size2D() > 0.2 ? float(FMath::RadiansToDegrees(FMath::Atan2(Fwd.Y, Fwd.X))) : NoseYaw();
	PlaceAt(GetActorLocation(), Yaw);
}

bool ADIBike::InReach(const FVector& Where) const
{
	const FVector Seat = GetActorTransform().TransformPosition(HipAt);
	return FVector::Dist2D(Seat, Where) < ReachCm && FMath::Abs(Seat.Z - Where.Z) < 220.f;
}

// ---- on and off ----

bool ADIBike::HostRaceStart(APawn* Walker, const FVector& At, float YawDeg)
{
	if (!HasAuthority() || !Walker) return false;
	if (Rider && Rider != Walker) return false;
	FellRider = nullptr;
	PlaceAt(At, YawDeg);
	if (!Board(Walker)) return false;
	{
		FScopeLock L(&Lock);
		bStartAsk = true;
	}
	bHeld = true;
	return true;
}

FString ADIBike::TooLaden(const APawn* Walker)
{
	// (Read once: the kinds that may come.)
	static TSet<FName> Carries;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Bikes/carry.json"))))
		{
			TSharedPtr<FJsonObject> J;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
				if (J->TryGetArrayField(TEXT("carries"), List))
					for (const TSharedPtr<FJsonValue>& V : *List) Carries.Add(FName(V->AsString()));
			}
		}
	}
	const UDIKitComponent* K = UDIKitComponent::Of(Walker);
	if (!K || Carries.Num() == 0) return FString();
	TArray<FString> Leave;
	auto Check = [&](FName Kind) {
		if (!Kind.IsNone() && !Carries.Contains(Kind) && !Leave.Contains(Kind.ToString())) Leave.Add(Kind.ToString());
	};
	if (const ADIKitItem* C = K->Carrying()) Check(C->Kind());
	for (const FDIPacked& P : K->Pack()) Check(P.Kind);
	if (Leave.Num() == 0) return FString();
	return FString::Printf(TEXT("Leave the %s: on a bike you carry only the clipboard, compass, torch, a tow rope, straps and small tools."), *FString::Join(Leave, TEXT(", the ")));
}

bool ADIBike::Board(APawn* Walker)
{
	if (!HasAuthority() || !Walker || Rider || GetController() || Show.bCrashed) return false;
	AController* C = Walker->GetController();
	if (!C) return false;
	Unpark();
	Rider = Walker;
	if (ACharacter* Ch = Cast<ACharacter>(Walker)) Ch->GetCharacterMovement()->DisableMovement();
	Walker->SetActorEnableCollision(false);
	// (His body sits on it, drawn by Avatar/DIAvatarComponent while he is attached to it.)
	Walker->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	C->SetControlRotation(FRotator(-8.f, NoseYaw(), 0.f));
	bChaseYawKnown = false;
	C->Possess(this);
	ForceNetUpdate();
	return true;
}

void ADIBike::ServerLeave_Implementation()
{
	if (FMath::Abs(Show.Speed) > LeaveSpeed)
	{
		Say(TEXT("Slow down to get off"));
		return;
	}
	Leave();
	FVector G;
	GroundBelow(GetActorLocation(), G);
	Park(G, NoseYaw());
}

void ADIBike::Leave()
{
	if (!HasAuthority()) return;
	AController* C = GetController();
	APawn* Walker = Rider;
	Rider = nullptr;
	bStanding = false;   // (the next rider sits down first)
	{
		FScopeLock L(&Lock);
		HostIn = FDIBikeInput();
	}
	if (!IsValid(Walker)) return;
	Walker->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	// Stood on the bike's left, by the seat, facing its way.
	const FVector Left = GetActorQuat().RotateVector(FVector(-1.0, 0.0, 0.0)).GetSafeNormal2D();
	FVector G;
	GroundBelow(GetActorTransform().TransformPosition(HipAt) + Left * 70.0, G);
	Walker->SetActorLocationAndRotation(G + FVector(0.f, 0.f, 100.f), FRotator(0.f, NoseYaw(), 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Walker->SetActorEnableCollision(true);
	if (ACharacter* Ch = Cast<ACharacter>(Walker)) Ch->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	if (C)
	{
		C->SetControlRotation(FRotator(0.f, NoseYaw(), 0.f));
		C->Possess(Walker);
	}
	ForceNetUpdate();
}

void ADIBike::HostCrashed()
{
	// Off: the rider thrown clear, the bike left to tumble; the Board key puts them back on it (RespawnOn).
	APawn* Walker = Rider;
	{
		FScopeLock L(&Lock);
		bFellRunning = SimPtr && SimPtr->EngineOn;
	}
	Leave();
	FellRider = Walker;
	FellAt = GetWorld()->GetTimeSeconds();
	ForceNetUpdate();
	if (UDIBikeHands* H = UDIBikeHands::Of(Walker))
		H->Tell(FString::Printf(TEXT("Off! %s puts you back on the bike"), *FDIPrompts::Key(EDIKey::Board)));
}

void ADIBike::NoteSafeSpot(const FDIBikeShow& Now)
{
	const float T = GetWorld()->GetTimeSeconds();
	if (T - SafeSeenAt < SafeEvery) return;
	// (Both tyres on the ground, near upright, moving, not wading deep, not drowned.)
	if (Now.Touch != 3 || FMath::Abs(Now.Lean) > 0.35f || FMath::Abs(Now.Speed) < 1.f || Now.Wading > SafeWading || Now.bDrowned || Now.bCrashed) return;
	FVector G;
	if (!GroundBelow(GetActorLocation(), G)) return;
	SafeSeenAt = T;
	SafeSpots.Add({G, NoseYaw(), T});
	if (SafeSpots.Num() > 12) SafeSpots.RemoveAt(0);
}

bool ADIBike::RespawnOn(APawn* Walker)
{
	if (!HasAuthority() || !CanRespawn(Walker)) return false;
	const float T = GetWorld()->GetTimeSeconds();
	if (T - FellAt < RespawnAfter)
	{
		if (UDIBikeHands* H = UDIBikeHands::Of(Walker)) H->Tell(TEXT("Wait for it to stop"));
		return false;
	}
	// Where it lies, unless that is hopeless: in water deeper than a burn crossing, drowned, or well below where it was
	// last ridden (off a drop, down a gully). Then the newest good spot at least a couple of seconds before the fall
	// (the moment before it is often what threw them).
	FVector Here;
	const bool bGround = GroundBelow(GetActorLocation(), Here);
	const FSafeSpot* Back = nullptr;
	for (int32 I = SafeSpots.Num() - 1; I >= 0; --I)
		if (SafeSpots[I].Time < FellAt - 2.f) { Back = &SafeSpots[I]; break; }
	if (!Back && SafeSpots.Num()) Back = &SafeSpots[0];
	const bool bHopeless = !bGround || Show.Wading > SafeWading || Show.bDrowned || (Back && Back->At.Z - Here.Z > DropTooFarCm);
	FVector At = Here;
	float Yaw = NoseYaw();
	if (bHopeless && Back)
	{
		At = Back->At;
		Yaw = Back->Yaw;
	}
	// (Facing the way it lay, as StandUp: a fallen bike's nose may point anywhere, so from its body.)
	if (!bHopeless || !Back)
	{
		const FVector Fwd = GetActorQuat().RotateVector(FVector(0.0, -1.0, 0.0));
		if (Fwd.Size2D() > 0.2) Yaw = float(FMath::RadiansToDegrees(FMath::Atan2(Fwd.Y, Fwd.X)));
	}
	const bool bRunning = bFellRunning;
	FellRider = nullptr;
	PlaceAt(At, Yaw);
	if (!Board(Walker)) return false;
	if (bRunning && !bDrowned && Fuel > 0.0)
	{
		FScopeLock L(&Lock);
		bStartAsk = true;
	}
	if (bHopeless && Back) Say(TEXT("Back where you last rode it"));
	return true;
}

void ADIBike::Say(const FString& S) const
{
	if (UDIBikeHands* H = UDIBikeHands::Of(Rider)) H->Tell(S);
}

void ADIBike::PossessedBy(AController* NewController) { Super::PossessedBy(NewController); }

void ADIBike::UnPossessed()
{
	Super::UnPossessed();
	RemoveMapping();
	FScopeLock L(&Lock);
	HostIn = FDIBikeInput();
}

void ADIBike::ServerInput_Implementation(const FDIBikeInput& In)
{
	FScopeLock L(&Lock);
	HostIn.Throttle = FMath::Clamp(In.Throttle, 0.f, 1.f);
	HostIn.Front = FMath::Clamp(In.Front, 0.f, 1.f);
	HostIn.Rear = FMath::Clamp(In.Rear, 0.f, 1.f);
	HostIn.Lean = FMath::Clamp(In.Lean, -1.f, 1.f);
	HostIn.Shift = FMath::Clamp(In.Shift, -1.f, 1.f);
}

void ADIBike::ServerEngine_Implementation(bool bOn)
{
	FScopeLock L(&Lock);
	if (bOn && Fuel <= 0.0)
	{
		Say(TEXT("Out of petrol: fetch it back to the lean-to"));
		return;
	}
	(bOn ? bStartAsk : bStopAsk) = true;
}

void ADIBike::ServerLights_Implementation(bool bOn) { bLights = bOn; }
void ADIBike::ServerStand_Implementation(bool bUp) { bStanding = bUp; }

void ADIBike::FillUp()
{
	Fuel = TankLitres;
	FScopeLock L(&Lock);
	bDrowned = false;
	if (SimPtr) SimPtr->Drowned = false;
	bResetGround = true;
}

// ---- input ----

UInputAction* ADIBike::Action(const TCHAR* Name)
{
	const TObjectPtr<UInputAction>* A = Actions.Find(FName(Name));
	return A ? A->Get() : nullptr;
}

void ADIBike::MakeInput()
{
	if (Mapping) return;
	Mapping = NewObject<UInputMappingContext>(this, TEXT("DIRiding"));
	auto Make = [this](const TCHAR* Name, EInputActionValueType Type) {
		UInputAction* A = NewObject<UInputAction>(this, FName(FString(TEXT("DIBike")) + Name));
		A->ValueType = Type;
		Actions.Add(FName(Name), A);
	};
	Make(TEXT("Throttle"), EInputActionValueType::Axis1D);
	Make(TEXT("Brake"), EInputActionValueType::Axis1D);
	Make(TEXT("Lean"), EInputActionValueType::Axis1D);
	Make(TEXT("Shift"), EInputActionValueType::Axis1D);
	Make(TEXT("Look"), EInputActionValueType::Axis2D);
	Make(TEXT("PadLook"), EInputActionValueType::Axis2D);
	for (const TCHAR* Name : {TEXT("Rear"), TEXT("Starter"), TEXT("Stop"), TEXT("View"), TEXT("Leave"), TEXT("Lights"), TEXT("Stand")})
		Make(Name, EInputActionValueType::Boolean);

	// The trucks' driving keys (Settings > Controller > Key bindings): throttle, front brake (the foot brake), back
	// brake (the handbrake), lean (the steering), and the pad's left stick for both lean and the rider's weight.
	auto Keys = [this](const TCHAR* Name, EDIKey K) { FDIKeys::MapInto(Mapping, Action(Name), K); };
	Keys(TEXT("Throttle"), EDIKey::Throttle);
	Keys(TEXT("Brake"), EDIKey::Brake);
	Keys(TEXT("Rear"), EDIKey::Handbrake);
	Keys(TEXT("Lean"), EDIKey::SteerRight);
	FDIKeys::MapInto(Mapping, Action(TEXT("Lean")), EDIKey::SteerLeft,
		[this](FEnhancedActionKeyMapping& M) { M.Modifiers.Add(NewObject<UInputModifierNegate>(this)); });
	FDIPad::MapSteer(this, Mapping, Action(TEXT("Lean")));
	Mapping->MapKey(Action(TEXT("Shift")), EKeys::Gamepad_LeftY);
	const FDISettings& S = FDISettings::Get();
	UInputModifierScalar* LookScale = NewObject<UInputModifierScalar>(this);
	LookScale->Scalar = S.LookScale(false);
	Mapping->MapKey(Action(TEXT("Look")), EKeys::Mouse2D).Modifiers.Add(LookScale);
	Mapping->MapKey(Action(TEXT("PadLook")), EKeys::Gamepad_Right2D);
	Keys(TEXT("Starter"), EDIKey::Starter);
	Keys(TEXT("Stop"), EDIKey::Stop);
	Keys(TEXT("View"), EDIKey::View);
	Keys(TEXT("Leave"), EDIKey::Leave);
	Keys(TEXT("Lights"), EDIKey::Lights);
	Keys(TEXT("Stand"), EDIKey::GearUp);   // (M1: the gears change by themselves, so gear up is sit or stand)
}

void ADIBike::AddMapping()
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Input = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Input) return;
	MakeInput();
	if (!Input->HasMappingContext(Mapping)) Input->AddMappingContext(Mapping, 10);
	bMappingAdded = true;
	MappedFor = LP;
}

void ADIBike::RemoveMapping()
{
	if (!bMappingAdded) return;
	bMappingAdded = false;
	if (ULocalPlayer* LP = MappedFor.Get())
		if (UEnhancedInputLocalPlayerSubsystem* Input = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			if (Mapping) Input->RemoveMappingContext(Mapping);
}

void ADIBike::PawnClientRestart()
{
	Super::PawnClientRestart();
	Want = Sent = FDIBikeInput();
	KeyThrottle = KeyFront = KeyRear = KeyLean = KeyShift = 0.f;
	ChaseLook = FRotator::ZeroRotator;
	bFirstPerson = FDISettings::Get().DrivingView == 0;
	AddMapping();
}

void ADIBike::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	MakeInput();
	UEnhancedInputComponent* In = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!In) return;
	In->BindAction(Action(TEXT("Throttle")), ETriggerEvent::Triggered, this, &ADIBike::OnThrottle);
	In->BindAction(Action(TEXT("Throttle")), ETriggerEvent::Completed, this, &ADIBike::OnThrottleOff);
	In->BindAction(Action(TEXT("Brake")), ETriggerEvent::Triggered, this, &ADIBike::OnBrake);
	In->BindAction(Action(TEXT("Brake")), ETriggerEvent::Completed, this, &ADIBike::OnBrakeOff);
	In->BindAction(Action(TEXT("Rear")), ETriggerEvent::Triggered, this, &ADIBike::OnRear);
	In->BindAction(Action(TEXT("Rear")), ETriggerEvent::Completed, this, &ADIBike::OnRearOff);
	In->BindAction(Action(TEXT("Lean")), ETriggerEvent::Triggered, this, &ADIBike::OnLean);
	In->BindAction(Action(TEXT("Lean")), ETriggerEvent::Completed, this, &ADIBike::OnLeanOff);
	In->BindAction(Action(TEXT("Shift")), ETriggerEvent::Triggered, this, &ADIBike::OnShift);
	In->BindAction(Action(TEXT("Shift")), ETriggerEvent::Completed, this, &ADIBike::OnShiftOff);
	In->BindAction(Action(TEXT("Look")), ETriggerEvent::Triggered, this, &ADIBike::OnLook);
	In->BindAction(Action(TEXT("PadLook")), ETriggerEvent::Triggered, this, &ADIBike::OnPadLook);
	In->BindAction(Action(TEXT("Starter")), ETriggerEvent::Started, this, &ADIBike::OnStarter);
	In->BindAction(Action(TEXT("Stop")), ETriggerEvent::Started, this, &ADIBike::OnStop);
	In->BindAction(Action(TEXT("View")), ETriggerEvent::Started, this, &ADIBike::OnView);
	In->BindAction(Action(TEXT("Leave")), ETriggerEvent::Started, this, &ADIBike::OnLeave);
	In->BindAction(Action(TEXT("Lights")), ETriggerEvent::Started, this, &ADIBike::OnLights);
	In->BindAction(Action(TEXT("Stand")), ETriggerEvent::Started, this, &ADIBike::OnStand);
}

void ADIBike::OnLook(const FInputActionValue& V)
{
	if (const ADIPlayerController* PC = Cast<ADIPlayerController>(GetController()); PC && PC->IsMenuUp()) return;
	const FVector2D D = V.Get<FVector2D>();
	const float Up = FDISettings::Get().bInvertLook ? -D.Y : D.Y;
	ChaseLook.Yaw = FMath::Clamp(ChaseLook.Yaw + D.X, -150.f, 150.f);
	ChaseLook.Pitch = FMath::Clamp(ChaseLook.Pitch + Up, -60.f, 50.f);
	LookIdle = 0.f;
}

void ADIBike::OnPadLook(const FInputActionValue& V)
{
	const FVector2D D = V.Get<FVector2D>();
	if (D.Size() < 0.15f || !GetWorld()) return;
	const float Dt = GetWorld()->GetDeltaSeconds();
	ChaseLook.Yaw = FMath::Clamp(ChaseLook.Yaw + D.X * 160.f * Dt, -150.f, 150.f);
	ChaseLook.Pitch = FMath::Clamp(ChaseLook.Pitch + D.Y * 110.f * Dt, -60.f, 50.f);
	LookIdle = 0.f;
}

void ADIBike::OnView(const FInputActionValue&)
{
	bFirstPerson = !bFirstPerson;
	bChaseYawKnown = false;
	// (Remembered, as the trucks' view is: the person, 0.20.2, "when you get on the bike it should keep the last view
	// you had". One driving view for trucks and bikes alike.)
	FDISettings& S = FDISettings::Get();
	S.DrivingView = bFirstPerson ? 0 : 1;
	S.Save();
}

void ADIBike::OnLeave(const FInputActionValue&) { ServerLeave(); }
void ADIBike::OnStarter(const FInputActionValue&) { ServerEngine(!Show.bEngine); }
void ADIBike::OnStop(const FInputActionValue&) { ServerEngine(false); }
void ADIBike::OnLights(const FInputActionValue&) { ServerLights(!Show.bLights); }
void ADIBike::OnStand(const FInputActionValue&) { ServerStand(!Show.bStanding); }

void ADIBike::PadControls()
{
	// The pad's buttons as the trucks' (Dead Iron's layout): read here, so the LB combinations hold.
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	auto Just = [PC](EDIKey A) { return FDIKeys::PadJust(PC, A, true); };
	const FInputActionValue None;
	// Getting on and off are the same button (Y): the press that put the rider on is still "just pressed" in the frame
	// the bike takes over, and got them straight off again (the person, 0.20.2: "I cant get on the bike with the
	// controller"). Off only on a press that starts after it has been let go since getting on.
	if (GFrameCounter > PadSeenFrame + 1) bPadLeaveArmed = false;
	PadSeenFrame = GFrameCounter;
	const bool bLeaveDown = FDIKeys::PadDown(PC, EDIKey::Leave, true);
	const bool bLeave = bPadLeaveArmed && Just(EDIKey::Leave);
	if (!bLeaveDown) bPadLeaveArmed = true;
	if (Just(EDIKey::View)) OnView(None);
	if (Just(EDIKey::Lights)) OnLights(None);
	if (Just(EDIKey::GearUp)) OnStand(None);
	if (Just(EDIKey::Starter)) OnStarter(None);
	if (Just(EDIKey::Stop)) OnStop(None);
	if (bLeave) OnLeave(None);
}

// ---- views ----

void ADIBike::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	OutResult.FOV = FDISettings::Get().FovFor(ChaseFov);
	FRiderPlaces P;
	const FQuat Body = GetActorQuat() * FRotator(0.f, -90.f, 0.f).Quaternion();   // x the nose, y right, z up
	const FRotator BodyRot = Body.Rotator();
	if (bFirstPerson && RiderPlaces(P))
	{
		// From his eyes: the bike's heading and pitch, half its lean (a rider's head stays nearer level), the look on top.
		// [M3] A real rider's hands and bars are almost straight below their eyes, seen at the bottom of a view far wider
		// than a screen's. So the view sits a little back in the (folded away) head, a little wider, and dipped, as a
		// helmet camera is: the hands on the grips, the bars and the speedo across the bottom of the screen (the person's
		// 0.20.2 ride: "1st person view needs to be able to see the hands on the grips and the speedo").
		const FRotator Head(BodyRot.Pitch + EyesDipDeg + ChaseLook.Pitch, BodyRot.Yaw + ChaseLook.Yaw, BodyRot.Roll * 0.5f);
		const FQuat BodyLevel = FRotator(0.f, BodyRot.Yaw, 0.f).Quaternion();
		OutResult.Location = P.Eye.GetLocation() + BodyLevel.RotateVector(FVector(-EyesBackCm, 0.f, EyesUpCm));
		OutResult.Rotation = Head;
		OutResult.FOV = FDISettings::Get().FovFor(EyesFov);
		return;
	}
	// Behind it, following its heading (eased), level, the look swinging round it.
	const float Yaw = BodyRot.Yaw;
	if (!bChaseYawKnown)
	{
		ChaseYaw = Yaw;
		bChaseYawKnown = true;
	}
	ChaseYaw = ChaseYaw + FMath::FindDeltaAngleDegrees(ChaseYaw, Yaw) * FMath::Clamp(DeltaTime * 4.f, 0.f, 1.f);
	const FRotator Look(-12.f + ChaseLook.Pitch, ChaseYaw + ChaseLook.Yaw, 0.f);
	const FVector Pivot = GetActorLocation() + FVector(0, 0, 60);
	FVector CamAt = Pivot - Look.Vector() * ChaseBack + FVector(0, 0, ChaseUp - 60);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBikeCamera), false, this);
	if (Rider) Q.AddIgnoredActor(Rider);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Pivot, CamAt, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12.f), Q)) CamAt = Hit.Location;
	OutResult.Location = CamAt;
	OutResult.Rotation = Look;
	ChaseCamZ = float(CamAt.Z);
	ChaseCamFrame = GFrameCounter;
}

// ---- the rider's places and the model ----

bool ADIBike::RiderPlaces(FRiderPlaces& Out) const
{
	if (HipAt.IsZero()) return false;
	const FTransform A = GetActorTransform();
	const FQuat Bars(SteerAxis, Show.Steer);
	const FQuat Body = A.GetRotation() * FRotator(0.f, -90.f, 0.f).Quaternion();
	// His eye over his hips: sat, leant a little forward to the bars. (M1) Up on the pegs: off the seat, knees and
	// hips bent, further over the bars, his body riding on his legs as they soak the ground (Show.RiderBob). (M3) His
	// weight forward over the bars up a climb and back over the rear down a descent, standing most (actor +Y is back).
	const float Pitch = Body.Rotator().Pitch;   // + nose up
	const float Shift = FMath::Clamp(-Pitch * (Show.bStanding ? 0.9f : 0.35f), -16.f, 16.f);
	const FVector EyeLocal = Show.bStanding ? HipAt + FVector(0.0, -24.0 + Shift, 74.0 + 26.0 + Show.RiderBob * 100.0)
											: HipAt + FVector(0.0, -14.0 + Shift, 74.0);
	Out.Eye = FTransform(Body, A.TransformPosition(EyeLocal));
	Out.Seat = A.TransformPosition(HipAt);
	for (int32 S = 0; S < 2; ++S)
	{
		Out.Grip[S] = A.TransformPosition(SteerPivot + Bars.RotateVector(GripAt[S] - SteerPivot));
		Out.Peg[S] = A.TransformPosition(PegAt[S]);
	}
	Out.SteerRad = Show.Steer;
	return true;
}

void ADIBike::DrawModel(float Dt)
{
	if (Groups.Num() == 0) return;
	const FDIBikeShow& S = Show;
	// The bars, fork and front wheel turned about the steering axis (the sim's front frame turns by -Steer about its
	// axis, which in Unreal's numbers is +Steer about ours: Docs/Bikes.md "Frames").
	const FQuat Bars(SteerAxis, S.Steer);
	const FVector Slide = ForkDir * (S.Comp[0] * 100.f);
	// The swingarm about its pivot, to where the sim's rear axle is at this compression.
	const V3 SP = Spec.SwingPivot;
	const FVector A0 = DirToUnreal(Spec.RearAxleAt(0.0) - SP), A1 = DirToUnreal(Spec.RearAxleAt(S.Comp[1]) - SP);
	const FQuat Swing = FQuat::FindBetweenNormals(A0.GetSafeNormal(), A1.GetSafeNormal());
	const FVector RearNow = SwingPivot + Swing.RotateVector(RearAxle - SwingPivot);
	const FQuat SpinF(FVector::XAxisVector, S.Spin[0]), SpinR(FVector::XAxisVector, S.Spin[1]);
	FVector ShockBottomNow = SwingPivot + Swing.RotateVector(ShockBottom - SwingPivot);
	for (FGroup& G : Groups)
	{
		FTransform T = G.Rest;
		const FName& Id = G.Id;
		if (Id == TEXT("steer")) T = TurnAbout(G.Rest, SteerPivot, Bars);
		else if (Id == TEXT("front_hub"))
		{
			T.AddToTranslation(Slide);
			T = TurnAbout(T, SteerPivot, Bars);
		}
		else if (Id == TEXT("front_wheel"))
		{
			T = FTransform(SpinF * G.Rest.GetRotation(), G.Rest.GetLocation() + Slide, G.Rest.GetScale3D());
			T = TurnAbout(T, SteerPivot, Bars);
		}
		else if (Id == TEXT("swingarm")) T = TurnAbout(G.Rest, SwingPivot, Swing);
		else if (Id == TEXT("rear_wheel")) T = FTransform(SpinR * G.Rest.GetRotation(), RearNow, G.Rest.GetScale3D());
		else if (Id == TEXT("shock_top") || Id == TEXT("shock_spring"))
		{
			// (The shock aimed at its bottom eye; the spring squashed along it.)
			const FVector Rest = (ShockBottom - ShockTop).GetSafeNormal(), Now = (ShockBottomNow - ShockTop).GetSafeNormal();
			T = TurnAbout(G.Rest, ShockTop, FQuat::FindBetweenNormals(Rest, Now));
		}
		else if (Id == TEXT("shock_bottom"))
		{
			const FVector Rest = (ShockBottom - ShockTop).GetSafeNormal(), Now = (ShockBottomNow - ShockTop).GetSafeNormal();
			T = FTransform(FQuat::FindBetweenNormals(Rest, Now) * G.Rest.GetRotation(), ShockBottomNow);
		}
		else if (Id == TEXT("side_stand"))
		{
			// Folded up when ridden; down when parked (Tools/bikes/split_bike.py "stand": its turn down).
			const float Down = S.bStand ? 1.f : 0.f;
			T = TurnAbout(G.Rest, G.Rest.GetLocation(), FQuat(StandAxis, FMath::DegreesToRadians(FMath::Abs(StandDownDeg)) * Down));
		}
		if (G.Mesh) G.Mesh->SetRelativeTransform(T);
	}
	// [M3] The speedo, turned with the bars, its face toward the rider and tipped up to their eyes (+X of a text render
	// is the way it faces: the actor's +Y is back).
	if (!SpeedoAt.IsZero())
	{
		Speedo->SetRelativeLocationAndRotation(SteerPivot + Bars.RotateVector(SpeedoAt - SteerPivot), Bars * FRotator(50.f, 90.f, 0.f).Quaternion());
		const int32 Mph = FMath::RoundToInt(FMath::Abs(S.Speed) * 2.23694f);
		const int32 Shows = S.bEngine ? Mph * 16 + FMath::Clamp(int32(S.Gear), 0, 9) : -2;
		if (Shows != SpeedoShows)
		{
			SpeedoShows = Shows;
			Speedo->SetText(S.bEngine ? FText::FromString(FString::Printf(TEXT("%d<br>mph  %d"), Mph, int32(S.Gear))) : FText::GetEmpty());
		}
	}
	// (M1) Where its hubs are as drawn, and how fast each tyre turns, for the mud it throws (MudWheels).
	const FTransform& A = GetActorTransform();
	HubDrawn[0] = A.TransformPosition(SteerPivot + Bars.RotateVector(FrontAxle + Slide - SteerPivot));
	HubDrawn[1] = A.TransformPosition(RearNow);
	for (int32 I = 0; I < 2; ++I)
	{
		SpinRate[I] = bHubsDrawn && Dt > 1e-4f ? FMath::FindDeltaAngleRadians(SpinWas[I], S.Spin[I]) / Dt : 0.f;
		SpinWas[I] = S.Spin[I];
	}
	bHubsDrawn = true;
}

bool ADIBike::MudWheels(FMudWheel Out[2]) const
{
	if (!bHubsDrawn || !bModel) return false;
	const FTransform& A = GetActorTransform();
	const FVector Up = A.GetUnitAxis(EAxis::Z);
	const FVector Nose = -A.GetUnitAxis(EAxis::Y);
	for (int32 I = 0; I < 2; ++I)
	{
		FMudWheel& W = Out[I];
		W.Hub = HubDrawn[I];
		// (The front tyre rolls the way the bars point.)
		W.Forward = I == 0 ? A.TransformVectorNoScale(FQuat(SteerAxis, Show.Steer).RotateVector(FVector(0, -1, 0))) : Nose;
		W.Forward = (W.Forward - Up * FVector::DotProduct(W.Forward, Up)).GetSafeNormal(1e-4, Nose);
		W.Up = Up;
		W.Radius = float(I == 0 ? Spec.FrontRadius : Spec.RearRadius);
		W.Width = I == 0 ? 0.09f : 0.12f;   // (a 90/100-21 front and a 120/90-19 rear: the motocross knobblies)
		W.SpinRate = SpinRate[I];
		W.Sink = Show.Sink[I];
		W.Soft = Show.Soft[I] / 255.f;
		W.Water = Show.Wading;
		W.bContact = (Show.Touch >> I) & 1;
		W.Ceiling = !bFirstPerson && GFrameCounter <= ChaseCamFrame + 2 ? FMath::Max(RoostLeast, ChaseCamZ - RoostUnderCam - float(W.Hub.Z)) : 0.f;
	}
	return true;
}

FString ADIBike::TestTrace() const
{
	FDIBikeShow N;
	{
		FScopeLock L(&Lock);
		N = Stepped;
	}
	const FRotator R = GetActorRotation();
	const FVector W = Root ? Root->GetPhysicsAngularVelocityInDegrees() : FVector::ZeroVector;
	const FVector V = Root ? Root->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	return FString::Printf(TEXT("v %.1f (vz %.2f) rpm %.0f g%d lean %.1f rot P%.1f R%.1f Y%.1f steer %.2f comp %.0f/%.0f sink %.0f/%.0f soft %d/%d touch %d force (%.0f %.0f %.0f) torque (%.0f %.0f %.0f) spin (%.0f %.0f %.0f) deg/s%s"),
		N.Speed, V.Z * 0.01, N.Rpm, int32(N.Gear), FMath::RadiansToDegrees(N.Lean), R.Pitch, R.Roll, R.Yaw, N.Steer, N.Comp[0] * 1000.f, N.Comp[1] * 1000.f,
		N.Sink[0] * 1000.f, N.Sink[1] * 1000.f, int32(N.Soft[0]), int32(N.Soft[1]), int32(N.Touch), N.Force.X, N.Force.Y, N.Force.Z, N.Torque.X * 1e-4, N.Torque.Y * 1e-4,
		N.Torque.Z * 1e-4, W.X, W.Y, W.Z, N.bCrashed ? TEXT(" DOWN") : TEXT(""));
}

FString ADIBike::TestLine() const
{
	return FString::Printf(TEXT("%s speed %.1f m/s gear %d rpm %.0f lean %.1f deg steer %.2f comp %.0f/%.0f mm fuel %.2f l%s%s%s"), *BikeId.ToString(), Show.Speed,
		int32(Show.Gear), Show.Rpm, FMath::RadiansToDegrees(Show.Lean), Show.Steer, Show.Comp[0] * 1000.f, Show.Comp[1] * 1000.f, Show.FuelLitres,
		Show.bEngine ? TEXT(" engine") : TEXT(""), Show.bCrashed ? TEXT(" DOWN") : TEXT(""), Show.bStand ? TEXT(" parked") : TEXT(""));
}
