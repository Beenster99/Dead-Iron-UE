#include "Recovery/DIProvingGround.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Ground/GroundMemorySubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sim/Recovery/Recovery.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIProving, Log, All);

namespace DIProvingGroundDetail
{
// The rut patch's survey: the field's own heights (its 2 m grid, split Dead Iron's way).
class FProvingSurvey final : public DeadIronSim::IGroundSurvey
{
public:
	explicit FProvingSurvey(const DeadIronSim::GridTerrain& InGrid) : G(InGrid) {}
	double Height(double X, double Z) const override { return G.Height(X, Z); }
	double Cell() const override { return G.Cell; }
	double Softness(double X, double Z) const override { return G.Softness(X, Z); }

private:
	const DeadIronSim::GridTerrain& G;
};

// The field's colours (linear): Dead Iron's pasture, gravel, concrete and mud.
FLinearColor GroundColour(double Soft, int Surface)
{
	if (Surface == 2) return FLinearColor(0.32f, 0.31f, 0.29f);
	if (Surface == 1) return FLinearColor(0.2f, 0.18f, 0.15f);
	const FLinearColor Grass(0.07f, 0.13f, 0.035f), Mud(0.09f, 0.065f, 0.035f);
	return FLinearColor::LerpUsingHSV(Grass, Mud, float(FMath::Clamp((Soft - 0.3) / 0.5, 0.0, 1.0)));
}

const TCHAR* GroundMaterial = TEXT("/Game/Proving/M_ProvingGround.M_ProvingGround");
const TCHAR* FallbackMaterial = TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial");
} // namespace DIProvingGroundDetail
using namespace DIProvingGroundDetail;

ADIProvingGround::ADIProvingGround()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	Ground = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Ground"));
	SetRootComponent(Ground);
	Ground->bUseAsyncCooking = false;
	Ground->SetCollisionProfileName(TEXT("BlockAll"));
	Ground->SetCastShadow(false);
	// (The trucks read the sim's ground, never this mesh: Docs/Ground.md.)
	Ground->ComponentTags.Add(TEXT("DINotGround"));
	auto Inst = [this](const TCHAR* Name, bool bSolid) {
		UInstancedStaticMeshComponent* C = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		C->SetupAttachment(Ground);
		C->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
		C->SetCastShadow(true);
		return C;
	};
	Posts = Inst(TEXT("Posts"), true);
	Trunks = Inst(TEXT("Trunks"), true);
	Crowns = Inst(TEXT("Crowns"), false);
}

ADIProvingGround::~ADIProvingGround() = default;

ADIProvingGround* ADIProvingGround::Find(const UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<ADIProvingGround> It(const_cast<UWorld*>(World)); It; ++It) return *It;
	return nullptr;
}

FVector ADIProvingGround::OnGround(double SimX, double SimZ, double Up) const
{
	const double H = Grid && bLoaded ? Grid->Height(SimX, SimZ) : 0.0;
	return DITruckFrame::ToUnreal(DeadIronSim::V3(SimX, H + Up, SimZ));
}

float ADIProvingGround::UnrealYaw(double SimYaw)
{
	// Her forward in the sim is (-sin a, 0, -cos a): in Unreal (X, Y) that is (-sin a, -cos a).
	return float(FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(SimYaw), -FMath::Sin(SimYaw))));
}

void ADIProvingGround::Load()
{
	if (bLoaded) return;
	Grid = std::make_unique<DeadIronSim::GridTerrain>();
	std::string Err;
	const FString Base = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / DataDir / TEXT("ground"));
	bLoaded = Grid->Load(TCHAR_TO_UTF8(*Base), &Err);
	if (!bLoaded) UE_LOG(LogDIProving, Error, TEXT("The proving ground did not load from %s: %s"), *Base, UTF8_TO_TCHAR(Err.c_str()));
}

void ADIProvingGround::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	UWorld* W = GetWorld();
	if (!W || !W->IsGameWorld()) return;
	Load();
	if (!bLoaded) return;
	// Before any truck is stood (the yard's own Ranger is stood as play begins): the trucks' ground is ours.
	if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this))
	{
		T->SetTerrain(Grid.get());
		bTerrainSet = true;
	}
	if (UGroundMemorySubsystem* M = UGroundMemorySubsystem::Get(this)) M->SetSurvey(MakeShared<FProvingSurvey>(*Grid));
	BuildGround();
	BuildUprights();
	// The posts and trees a hook or strap goes round, in Dead Iron's order, on every machine alike.
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
	{
		FString Text;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / DataDir / TEXT("anchors.json"));
		TArray<TSharedPtr<FJsonValue>> List;
		if (FFileHelper::LoadFileToString(Text, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), List))
			for (const TSharedPtr<FJsonValue>& V : List)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O) continue;
				const double X = O->GetNumberField(TEXT("x")), Z = O->GetNumberField(TEXT("z"));
				R->AddAnchor(FName(*O->GetStringField(TEXT("id"))), O->GetStringField(TEXT("kind")) == TEXT("tree"), X, Z, Grid->Height(X, Z));
			}
		else UE_LOG(LogDIProving, Error, TEXT("The proving ground's posts and trees did not load from %s"), *Path);
	}
}

void ADIProvingGround::BuildGround()
{
	const DeadIronSim::GridTerrain& G = *Grid;
	const int32 Nx = G.Nx, Nz = G.Nz;
	TArray<FVector> V;
	TArray<FVector> N;
	TArray<FVector2D> UV;
	TArray<FLinearColor> C;
	TArray<int32> Tri;
	V.Reserve(Nx * Nz);
	N.Reserve(Nx * Nz);
	UV.Reserve(Nx * Nz);
	C.Reserve(Nx * Nz);
	const double X0 = -G.SizeX / 2, Z0 = -G.SizeZ / 2;
	auto H = [&G, Nx, Nz](int32 i, int32 j) {
		return double(G.Heights[size_t(FMath::Clamp(j, 0, Nz - 1)) * size_t(Nx) + size_t(FMath::Clamp(i, 0, Nx - 1))]);
	};
	for (int32 j = 0; j < Nz; j++)
		for (int32 i = 0; i < Nx; i++)
		{
			const double x = X0 + i * G.Cell, z = Z0 + j * G.Cell;
			V.Add(DITruckFrame::ToUnreal(DeadIronSim::V3(x, H(i, j), z)));
			// Unreal's X is the sim's x, its Y the sim's z: the slope across each.
			const double dx = (H(i + 1, j) - H(i - 1, j)) / (2 * G.Cell), dz = (H(i, j + 1) - H(i, j - 1)) / (2 * G.Cell);
			N.Add(FVector(-dx, -dz, 1.0).GetSafeNormal());
			UV.Add(FVector2D(x / 4.0, z / 4.0));
			C.Add(GroundColour(G.Softness(x, z), G.Surface(x, z)));
		}
	// Each cell split Dead Iron's way, from its (+x, -z) corner to its (-x, +z) corner (Docs/Ground.md),
	// so the drawn ground is the ground the wheels read, to the millimetre. (Its material is two-sided.)
	Tri.Reserve((Nx - 1) * (Nz - 1) * 6);
	for (int32 j = 0; j + 1 < Nz; j++)
		for (int32 i = 0; i + 1 < Nx; i++)
		{
			const int32 a = j * Nx + i, b = a + 1, c = a + Nx, d = c + 1; // a (-x,-z) b (+x,-z) c (-x,+z) d (+x,+z)
			Tri.Append({a, c, b});
			Tri.Append({b, c, d});
		}
	Ground->CreateMeshSection_LinearColor(0, V, Tri, N, UV, C, TArray<FProcMeshTangent>(), true);
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, GroundMaterial, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!M)
	{
		UE_LOG(LogDIProving, Warning, TEXT("%s is not made yet (Tools/ue_build_proving.py): the ground is drawn plain."), GroundMaterial);
		M = LoadObject<UMaterialInterface>(nullptr, FallbackMaterial);
	}
	if (M)
	{
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, this);
		Ground->SetMaterial(0, D);
		// The far ruts' look (MF_GroundRuts reads the rut picture).
		if (UGroundMemorySubsystem* Mem = UGroundMemorySubsystem::Get(this)) Mem->AddGroundMaterial(D);
	}
}

void ADIProvingGround::BuildUprights()
{
	const DeadIronSim::GridTerrain& G = *Grid;
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	auto Paint = [this, Base](UInstancedStaticMeshComponent* C, UStaticMesh* Mesh, const FLinearColor& Colour) {
		C->SetStaticMesh(Mesh);
		if (!Base) return;
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetVectorParameterValue(TEXT("Color"), Colour);
		C->SetMaterial(0, M);
	};
	Paint(Posts, Cyl, FLinearColor(0.2f, 0.13f, 0.07f));
	Paint(Trunks, Cyl, FLinearColor(0.12f, 0.09f, 0.06f));
	Paint(Crowns, Ball, FLinearColor(0.03f, 0.08f, 0.02f));
	// Dead Iron's solid uprights: winch posts (and gate posts) a fifth of a metre round, trees 0.4.
	for (const DeadIronSim::Obstacle& O : G.Obstacles)
	{
		const double Foot = G.Height(O.X, O.Z);
		const bool bTree = O.R >= 0.3;
		if (bTree)
		{
			// A trunk 0.5 m through and 7 m tall, standing 0.4 m into the ground; a crown over it.
			const double Tall = 7.0;
			Trunks->AddInstance(FTransform(FQuat::Identity, DITruckFrame::ToUnreal(DeadIronSim::V3(O.X, Foot - 0.4 + (Tall + 0.4) / 2, O.Z)), FVector(0.5, 0.5, Tall + 0.4)), true);
			Crowns->AddInstance(FTransform(FQuat::Identity, DITruckFrame::ToUnreal(DeadIronSim::V3(O.X, Foot + Tall, O.Z)), FVector(4.5, 4.5, 3.6)), true);
		}
		else
		{
			// A post 1.2 m out of the ground, set 0.3 m in.
			const double D = O.R * 1.2, Tall = 1.5;
			Posts->AddInstance(FTransform(FQuat::Identity, DITruckFrame::ToUnreal(DeadIronSim::V3(O.X, Foot - 0.3 + Tall / 2, O.Z)), FVector(D, D, Tall)), true);
		}
	}
}

void ADIProvingGround::BeginPlay()
{
	Super::BeginPlay();
	if (bLoaded && bJobs && HasAuthority() && GetNetMode() != NM_Client) StandJobs();
}

void ADIProvingGround::StandJobs()
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!Trucks || !R) return;
	FString Text;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / DataDir / TEXT("jobs.json"));
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogDIProving, Error, TEXT("The proving ground's jobs did not load from %s"), *Path);
		return;
	}
	auto Stand = [this, Trucks](const TSharedPtr<FJsonObject>& O) -> ADITruck* {
		const double X = O->GetNumberField(TEXT("x")), Z = O->GetNumberField(TEXT("z"));
		const double Yaw = O->HasField(TEXT("yaw")) ? O->GetNumberField(TEXT("yaw")) : 0.0;
		const FString Kind = O->HasField(TEXT("kind")) ? O->GetStringField(TEXT("kind")) : FString(TEXT("ranger"));
		return Trucks->Spawn(FName(*Kind), OnGround(X, Z, 0.0), UnrealYaw(Yaw));
	};
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Root->TryGetArrayField(TEXT("trucks"), List))
		for (const TSharedPtr<FJsonValue>& V : *List)
			if (const TSharedPtr<FJsonObject> O = V->AsObject()) Stand(O);
	if (Root->TryGetArrayField(TEXT("jobs"), List))
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O) continue;
			ADITruck* T = Stand(O);
			if (!T) continue;
			const FString J = O->GetStringField(TEXT("job"));
			const DeadIronSim::EJob Job = J == TEXT("edge") ? DeadIronSim::EJob::OverTheEdge : J == TEXT("hill") ? DeadIronSim::EJob::DeadOnHill : DeadIronSim::EJob::Bogged;
			const TArray<TSharedPtr<FJsonValue>>* Goal = nullptr;
			double Gx = O->GetNumberField(TEXT("x")), Gz = O->GetNumberField(TEXT("z"));
			if (O->TryGetArrayField(TEXT("goal"), Goal) && Goal->Num() == 2) Gx = (*Goal)[0]->AsNumber(), Gz = (*Goal)[1]->AsNumber();
			const double Radius = O->HasField(TEXT("radius")) ? O->GetNumberField(TEXT("radius")) : 10.0;
			R->MakeJob(T, Job, OnGround(Gx, Gz), float(Radius * 100.0), O->GetStringField(TEXT("name")));
		}
}

void ADIProvingGround::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bTerrainSet)
		if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this)) T->SetTerrain(nullptr);
	bTerrainSet = false;
	Super::EndPlay(Reason);
}
