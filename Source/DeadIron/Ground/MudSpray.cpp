// Thrown mud, drawn (MudSpray.h).
#include "Ground/MudSpray.h"

#include "Ground/GroundMemorySubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace
{
const TCHAR* ClodMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");       // 12 triangles, 100 cm
const TCHAR* ClodMaterialPath = TEXT("/Game/Ground/M_MudClod.M_MudClod"); // Tools/ue_build_ground.py
} // namespace

AMudSpray::AMudSpray()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the trucks have been drawn for this frame (their wheels' places and slip).
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = false;
	Clods = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Clods"));
	RootComponent = Clods;
	Clods->SetMobility(EComponentMobility::Movable);
	Clods->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Clods->SetCastShadow(false); // specks: their shadows would cost more than they show
	Clods->bDisableCollision = true;
	Tags.Add(TEXT("DINotGround"));
	Clods->ComponentTags.Add(TEXT("DINotGround"));
}

void AMudSpray::BeginPlay()
{
	Super::BeginPlay();
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, ClodMeshPath)) Clods->SetStaticMesh(Mesh);
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, ClodMaterialPath))
		Clods->SetMaterial(0, Mat);
	else
		UE_LOG(LogTemp, Warning, TEXT("[DeadIron] %s missing: run Tools/ue_build_ground.py. Thrown mud is drawn grey."), ClodMaterialPath);
	const int32 N = static_cast<int32>(Throw.Clods().size());
	Turn.SetNum(N);
	Tumble.SetNum(N);
	FRandomStream R(7);
	for (int32 K = 0; K < N; ++K)
	{
		Turn[K] = FQuat(FRotator(R.FRandRange(0, 360), R.FRandRange(0, 360), R.FRandRange(0, 360)));
		Tumble[K] = R.GetUnitVector() * R.FRandRange(4.0, 14.0);
	}
	// One instance per clod of the pool, for good; those not flying are shrunk to nothing. (A plain
	// instanced mesh, not a hierarchical one: these move every frame, and a tree would be rebuilt.)
	Shown.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), N);
	Clods->AddInstances(Shown, false, true);
}

void AMudSpray::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Ground || !Trucks) return;
	const double Dt = FMath::Min<double>(DeltaSeconds, 0.05);
	const DeadIronSim::IGroundSurvey& Survey = Ground->Survey();

	// Mud leaves a spinning tyre backward (forward from one spinning in reverse), from a little behind
	// where it meets the ground (Dead Iron's App.markGround: 0.7 of a wheel's radius; ~0.35 m here).
	// (Slip is signed along her forward: a wheel skidding forward throws its mud ahead, as Dead Iron's.)
	for (const TObjectPtr<ADITruck>& Truck : Trucks->AllTrucks())
	{
		if (!IsValid(Truck)) continue;
		for (const FDIDrawnWheel& W : Truck->Wheels())
		{
			if (!W.bContact || FMath::Abs(W.Slip) <= Throw.Config().SlipFrom) continue;
			const FVector Back = (W.Forward * -FMath::Sign(W.Slip)).GetSafeNormal2D();
			const FVector Side(-Back.Y, Back.X, 0.0);
			const FVector Foot = W.Foot + Back * 35.0;
			const double X = DIGround::SimX(Foot), Z = DIGround::SimZ(Foot);
			const double Soft = Survey.Softness(X, Z);
			// Sim frame: (x, z) across, y up; Unreal's (X, Y) are the sim's (x, z).
			Throw.Emit(DeadIronSim::V3(X, Foot.Z / 100.0, Z), DeadIronSim::V3(Back.X, 0, Back.Y), DeadIronSim::V3(Side.X, 0, Side.Y),
				W.Slip, Soft, Dt);
		}
	}

	// The ground a clod falls onto: the survey and the ruts (berms too), as drawn.
	DeadIronSim::FDigMap& Map = Ground->Map();
	Throw.Step(Dt, [&Survey, &Map](double X, double Z) { return Survey.Height(X, Z) + Map.HeightAt(X, Z); });

	// Flying clods as instances; the rest shrunk to nothing.
	const std::vector<DeadIronSim::FMudClod>& Pool = Throw.Clods();
	const int32 N = Shown.Num();
	if (Throw.Flying() == 0 && !bWasFlying) return;
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 K = 0; K < N; ++K)
	{
		const DeadIronSim::FMudClod& C = Pool[static_cast<size_t>(K)];
		if (C.Life <= 0)
		{
			Shown[K] = FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
			continue;
		}
		const FQuat Spin = FQuat(Tumble[K].GetSafeNormal(), Tumble[K].Size() * (Now + K)) * Turn[K];
		// The 1 m cube scaled to the clod's size (m), a little flattened: a rough lump.
		const double S = C.Size;
		Shown[K] = FTransform(Spin, DIGround::ToUnreal(C.Pos.x, C.Pos.y, C.Pos.z), FVector(S, S * 0.8, S * 0.6));
	}
	Clods->BatchUpdateInstancesTransforms(0, Shown, true, true, true);
	bWasFlying = Throw.Flying() > 0;
	Clods->SetVisibility(Throw.Flying() > 0);
}
