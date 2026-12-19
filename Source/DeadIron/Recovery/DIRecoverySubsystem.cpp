#include "Recovery/DIRecoverySubsystem.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Ground/GroundMemorySubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Dom/JsonObject.h"
#include "Fix/DIFixComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Map/DIBarriers.h"
#include "Map/DIEstate.h"
#include "Map/DIFoliage.h"
#include "Sim/Foliage/EstateTrees.h"
#include "Recovery/DIEstateJobs.h"
#include "Recovery/DIProvingGround.h"
#include "Recovery/DIRecoveryHands.h"
#include "Recovery/DIRecoveryPiece.h"
#include "Recovery/DIRecoveryState.h"
#include "Recovery/DIRecoveryTest.h"
#include "Vehicle/DITruck.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Vehicle/DITruckFrame.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIRecovery, Log, All);

using DeadIronSim::EHook;
using DeadIronSim::EKit;
using DeadIronSim::EKitPlace;
using DeadIronSim::HookRef;
using DeadIronSim::KitPiece;
using DeadIronSim::V3;

namespace DIRecoverySubsystemDetail
{
const FName Busy(TEXT("recovery"));
// The hands busy with the hand winch's hook (Docs/Recovery.md "The hand winch").
const FName BusyWinch(TEXT("handWinch"));
// How near (cm) a player must stand to what their hands work (the kit's own is 400).
constexpr float HandsNear = 450.f;
// From her seat or within this of her fairlead, the winch's control box.
constexpr float BoxNear = 450.f;

FString VehiclesDir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sim/Vehicles")); }

FAutoConsoleCommandWithWorldAndArgs JobCommand(TEXT("DI.Recovery.Job"),
	TEXT("DI.Recovery.Job <bogged|edge|hill>: makes the truck nearest you into that recovery job, to be got onto her wheels and stopped 10 m from where she is. Host only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 1) return;
		UDIRecoverySubsystem* R = World->GetSubsystem<UDIRecoverySubsystem>();
		UDITruckSubsystem* Trucks = World->GetSubsystem<UDITruckSubsystem>();
		APlayerController* PC = World->GetFirstPlayerController();
		const APawn* P = PC ? PC->GetPawn() : nullptr;
		if (!R || !Trucks || !P) return;
		ADITruck* Best = nullptr;
		double BestD = 1e18;
		for (ADITruck* T : Trucks->All())
			if (IsValid(T) && T != P)
			{
				const double D = FVector::DistSquared(T->GetActorLocation(), P->GetActorLocation());
				if (D < BestD) BestD = D, Best = T;
			}
		if (!Best) return;
		const FString J = Args[0].ToLower();
		const DeadIronSim::EJob Job = J.StartsWith(TEXT("edge")) ? DeadIronSim::EJob::OverTheEdge : J.StartsWith(TEXT("hill")) ? DeadIronSim::EJob::DeadOnHill : DeadIronSim::EJob::Bogged;
		R->MakeJob(Best, Job, Best->GetActorLocation(), 1000.f, FString::Printf(TEXT("%s (console)"), *J));
	}));
} // namespace DIRecoverySubsystemDetail
using namespace DIRecoverySubsystemDetail;

// ---- the ground the recovery world reads ----

double UDIRecoverySubsystem::FGround::Height(double X, double Z) const
{
	return Trucks ? Trucks->GroundAround(Around).Height(X, Z) : 0.0;
}

double UDIRecoverySubsystem::FGround::Softness(double X, double Z) const
{
	return Trucks ? Trucks->GroundAround(Around).Softness(X, Z) : 0.0;
}

int UDIRecoverySubsystem::FGround::Surface(double X, double Z) const
{
	return Trucks ? Trucks->GroundAround(Around).Surface(X, Z) : 0;
}

// ---- set up ----

UDIRecoverySubsystem* UDIRecoverySubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIRecoverySubsystem>() : nullptr;
}

bool UDIRecoverySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIRecoverySubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIRecoverySubsystem, STATGROUP_Tickables); }

void UDIRecoverySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UDITruckSubsystem>();
	Super::Initialize(Collection);
	std::string Err;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sim/Recovery/kit.json"));
	bKitLoaded = DeadIronSim::KitTuning::LoadFile(TCHAR_TO_UTF8(*Path), Kit, &Err);
	// No planks or shovels laid on any truck at the start (kit.json notGiven): the player buys them. Every truck has a
	// tree strap and a kinetic rope free (kit.json everyTruck).
	Kit.DropNotGiven = true;
	if (!bKitLoaded) { UE_LOG(LogDIRecovery, Error, TEXT("The recovery kit's numbers did not load from %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str())); }
	// The spare trees first, so they are the same anchors on every machine.
	for (int32 I = 0; I < SpareAnchors; I++)
	{
		AddAnchor(FName(*FString::Printf(TEXT("spare%d"), I)), true, 0.0, 0.0, -10000.0);
		ParkAnchor(I);
	}
	// Then the wild ones (trees, stumps, rocks and posts anywhere: FDIWildSpot).
	for (int32 I = 0; I < WildAnchors; I++)
	{
		AddAnchor(FName(*FString::Printf(TEXT("wild%d"), I)), true, 0.0, 0.0, -10000.0);
		ParkAnchor(FirstWild() + I);
	}
}

void UDIRecoverySubsystem::Deinitialize()
{
	if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this))
		if (bHooked) T->SetStepHooks(nullptr);
	bHooked = false;
	RWorld.Reset();
	Super::Deinitialize();
}

void UDIRecoverySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Ground.Trucks = UDITruckSubsystem::Get(this);
	// The estate's jobs (on every machine: the posts and trees are everyone's; the host stands the trucks).
	if (ADIEstate::Find(&InWorld) && !ADIProvingGround::Find(&InWorld))
	{
		FActorSpawnParameters JP;
		JP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		InWorld.SpawnActor<ADIEstateJobs>(ADIEstateJobs::StaticClass(), FTransform::Identity, JP);
	}
	if (InWorld.GetNetMode() == NM_Client) return;
	RWorld = MakeUnique<DeadIronSim::RecoveryWorld>(Kit, Ground);
	// (Anchors added before play began are put into the world now.)
	for (const FDIAnchor& A : AnchorList) RWorld->AddAnchor(TCHAR_TO_UTF8(*A.Id.ToString()), A.bTree, A.X, A.Z);
	for (int32 I = 0; I < SpareAnchors + WildAnchors && I < AnchorList.Num(); I++)
	{
		const DeadIronSim::V3 At = DITruckFrame::FromUnreal(AnchorList[I].At);
		PlaceAnchor(I, AnchorList[I].X, AnchorList[I].Z, At.y);
	}
	if (Ground.Trucks)
	{
		Ground.Trucks->SetStepHooks(this);
		bHooked = true;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	StateActor = InWorld.SpawnActor<ADIRecoveryState>(ADIRecoveryState::StaticClass(), FTransform::Identity, SP);
	// The co-op check of the three jobs (Tools/recovery_coop_test.ps1).
	if (ADIRecoveryTest::Role() == TEXT("host")) InWorld.SpawnActor<ADIRecoveryTest>(ADIRecoveryTest::StaticClass(), FTransform::Identity, SP);
}

void UDIRecoverySubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* W = GetWorld();
	if (!W) return;
	// Clients: the state actor arrives by replication.
	if (!StateActor.IsValid())
		for (TActorIterator<ADIRecoveryState> It(W); It; ++It) StateActor = *It;
	if (W->GetNetMode() == NM_Client)
	{
		// A guest asked to run the co-op check that never hears of it from the host.
		if (ADIRecoveryTest::Role() == TEXT("guest"))
		{
			GuestWait += DeltaTime;
			if (GuestWait > 300.f && !TActorIterator<ADIRecoveryTest>(W))
			{
				GuestWait = -1e9f;
				ADIRecoveryTest::Fail(this, TEXT("recovery:guest-joined"), TEXT("no recovery test from the host after 5 minutes"));
			}
		}
		return;
	}
	// Every player's controller gets its recovery hands (their keys and prompts; the host's checks).
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || PC->FindComponentByClass<UDIRecoveryHands>()) continue;
		UDIRecoveryHands* H = NewObject<UDIRecoveryHands>(PC, TEXT("RecoveryHands"));
		PC->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

const DeadIronSim::RecoverySpec* UDIRecoverySubsystem::SpecOf(FName Kind)
{
	if (const TUniquePtr<DeadIronSim::RecoverySpec>* Have = Specs.Find(Kind)) return Have->Get();
	if (Missing.Contains(Kind)) return nullptr;
	TUniquePtr<DeadIronSim::RecoverySpec> S = MakeUnique<DeadIronSim::RecoverySpec>();
	std::string Err;
	const FString Path = VehiclesDir() / (Kind.ToString() + TEXT(".json"));
	if (!DeadIronSim::RecoverySpec::LoadFile(TCHAR_TO_UTF8(*Path), *S, &Err))
	{
		UE_LOG(LogDIRecovery, Error, TEXT("Kind %s's winch and tow points did not load from %s: %s"), *Kind.ToString(), *Path, UTF8_TO_TCHAR(Err.c_str()));
		Missing.Add(Kind);
		return nullptr;
	}
	const DeadIronSim::RecoverySpec* Out = S.Get();
	Specs.Add(Kind, MoveTemp(S));
	return Out;
}

const DeadIronSim::RecoverySpec* UDIRecoverySubsystem::SpecFor(const ADITruck* Truck)
{
	if (!Truck) return nullptr;
	if (const UDIVehicleUpgradeSubsystem* VU = UDIVehicleUpgradeSubsystem::Get(this))
		if (const DeadIronSim::RecoverySpec* Own = VU->RecoveryOf(Truck)) return Own;
	return SpecOf(Truck->Kind);
}

int32 UDIRecoverySubsystem::AddAnchor(FName Id, bool bTree, double SimX, double SimZ, double GroundY)
{
	const int32 Have = FindAnchor(Id);
	if (Have >= 0) return Have;
	FDIAnchor A;
	A.Id = Id;
	A.bTree = bTree;
	A.X = SimX;
	A.Z = SimZ;
	A.Foot = DITruckFrame::ToUnreal(V3(SimX, GroundY, SimZ));
	A.At = DITruckFrame::ToUnreal(V3(SimX, GroundY + (bTree ? Kit.TreeHeight : Kit.PostHeight), SimZ));
	const int32 I = AnchorList.Add(A);
	if (RWorld)
	{
		// (The host's own reckoning of where its hook goes, from the ground the trucks read.)
		Ground.Around = GroundY;
		RWorld->AddAnchor(TCHAR_TO_UTF8(*Id.ToString()), bTree, SimX, SimZ);
		AnchorList[I].At = DITruckFrame::ToUnreal(RWorld->Anchors.back().At);
	}
	return I;
}

void UDIRecoverySubsystem::PlaceAnchor(int32 I, double SimX, double SimZ, double AtY)
{
	if (!AnchorList.IsValidIndex(I)) return;
	FDIAnchor& A = AnchorList[I];
	A.X = SimX;
	A.Z = SimZ;
	A.At = DITruckFrame::ToUnreal(DeadIronSim::V3(SimX, AtY, SimZ));
	A.Foot = DITruckFrame::ToUnreal(DeadIronSim::V3(SimX, AtY - Kit.PostHeight, SimZ));
	if (RWorld && I < int32(RWorld->Anchors.size()))
	{
		DeadIronSim::Anchor& R = RWorld->Anchors[size_t(I)];
		R.X = SimX;
		R.Z = SimZ;
		R.At = DeadIronSim::V3(SimX, AtY, SimZ);
	}
}

int32 UDIRecoverySubsystem::FindAnchor(FName Id) const
{
	for (int32 i = 0; i < AnchorList.Num(); i++)
		if (AnchorList[i].Id == Id) return i;
	return -1;
}

// ---- where things are, drawn ----

FVector UDIRecoverySubsystem::DesignPoint(const ADITruck* T, const V3& P)
{
	if (!T || !T->Sim()) return FVector::ZeroVector;
	// Her actor stands at her centre of mass, turned as she is (ADITruck::Draw): the design point is
	// her frame's point less that centre, carried by the actor's transform.
	return T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(P - T->Sim()->Kit().Com));
}

bool UDIRecoverySubsystem::Fairlead(const ADITruck* T, FVector& Out, int32 Which)
{
	const DeadIronSim::RecoverySpec* S = T ? SpecFor(T) : nullptr;
	const DeadIronSim::WinchSpec* W = S ? (Which ? &S->RearWinch : &S->Winch) : nullptr;
	if (!W || !W->Has || !T->Sim()) return false;
	Out = DesignPoint(T, W->Fairlead);
	return true;
}

bool UDIRecoverySubsystem::HookRest(const ADITruck* T, FVector& Out, int32 Which)
{
	const DeadIronSim::RecoverySpec* S = T ? SpecFor(T) : nullptr;
	const DeadIronSim::WinchSpec* W = S ? (Which ? &S->RearWinch : &S->Winch) : nullptr;
	if (!W || !W->Has || !T->Sim()) return false;
	Out = DesignPoint(T, W->HookRest);
	return true;
}

bool UDIRecoverySubsystem::SecondAtFront(const ADITruck* T)
{
	const DeadIronSim::RecoverySpec* S = T ? SpecFor(T) : nullptr;
	return S && S->HasRear && S->SecondAtFront;
}

bool UDIRecoverySubsystem::TowPoint(const ADITruck* T, int32 Point, FVector& Out)
{
	const DeadIronSim::RecoverySpec* S = T ? SpecFor(T) : nullptr;
	if (!S || Point < 0 || Point >= int32(S->TowPoints.size()) || !T->Sim()) return false;
	Out = DesignPoint(T, S->TowPoints[size_t(Point)].At);
	return true;
}

bool UDIRecoverySubsystem::KitBox(const ADITruck* T, FVector& Out)
{
	const DeadIronSim::RecoverySpec* S = T ? SpecFor(T) : nullptr;
	if (!S || !T->Sim()) return false;
	// Her kit rides at her tail: over her rear tow hook, at a hand's height.
	const int32 Rear = S->Point("rear");
	if (Rear >= 0)
	{
		V3 P = S->TowPoints[size_t(Rear)].At;
		P.y = FMath::Max(P.y + 0.5, 1.0);
		Out = DesignPoint(T, P);
		return true;
	}
	const DeadIronSim::VehicleSpec& V = T->Sim()->Spec();
	Out = DesignPoint(T, V3(0, 1.0, V.Rear.Z + V.Wheel.Radius + 0.4));
	return true;
}

bool UDIRecoverySubsystem::TargetAt(const FDIHookTarget& T, FVector& Out)
{
	if (T.Anchor >= 0)
	{
		if (!AnchorList.IsValidIndex(T.Anchor)) return false;
		Out = AnchorList[T.Anchor].At;
		return true;
	}
	return IsValid(T.Truck) && TowPoint(T.Truck, T.Point, Out);
}

FString UDIRecoverySubsystem::TargetName(const FDIHookTarget& T)
{
	if (T.Anchor >= 0)
	{
		if (!AnchorList.IsValidIndex(T.Anchor)) return FString();
		const FDIAnchor& A = AnchorList[T.Anchor];
		if (A.WildKind >= 0)
		{
			FDIWildSpot W;
			W.Kind = EDIWildKind(A.WildKind);
			return WildName(W);
		}
		return A.bTree ? TEXT("the tree") : TEXT("the post");
	}
	const DeadIronSim::RecoverySpec* S = IsValid(T.Truck) ? SpecFor(T.Truck) : nullptr;
	if (!S || T.Point < 0 || T.Point >= int32(S->TowPoints.size())) return FString();
	const FString P = UTF8_TO_TCHAR(S->TowPoints[size_t(T.Point)].Name.c_str());
	if (P == TEXT("front")) return TEXT("her front tow hook");
	if (P == TEXT("rear")) return TEXT("her rear tow hook");
	if (P.StartsWith(TEXT("roof"))) return TEXT("her roof rail");
	if (P == TEXT("left") || P == TEXT("right")) return FString::Printf(TEXT("her %s rail"), *P);
	return FString::Printf(TEXT("her %s point"), *P);
}

FVector UDIRecoverySubsystem::HandOf(const APawn* P)
{
	if (!P) return FVector::ZeroVector;
	const FRotator Yaw(0.f, P->GetActorRotation().Yaw, 0.f);
	// (A character stands at its middle: the hand at its right hip, in front.)
	return P->GetActorLocation() + Yaw.RotateVector(FVector(45.f, 25.f, -10.f));
}

std::string UDIRecoverySubsystem::Who(const APawn* P)
{
	const APlayerState* S = P ? P->GetPlayerState() : nullptr;
	if (S) return "p" + std::to_string(S->GetPlayerId());
	return P ? "pawn" + std::to_string(P->GetUniqueID()) : std::string();
}

// ---- host: the trucks ----

int32 UDIRecoverySubsystem::SlotOf(const ADITruck* T) const
{
	// (Not her rear winch's slot: V5, RecoveryWorld::MainOf.)
	for (int32 i = 0; i < Slots.Num(); i++)
		if (Slots[i].Get() == T && T && (!RWorld || RWorld->MainOf(i) == i)) return i;
	return -1;
}

ADITruck* UDIRecoverySubsystem::TruckAt(int32 Slot) const { return Slots.IsValidIndex(Slot) ? Slots[Slot].Get() : nullptr; }

int32 UDIRecoverySubsystem::WinchSlot(const ADITruck* T, int32 Which) const
{
	const int32 Slot = SlotOf(T);
	if (Slot < 0 || !RWorld) return -1;
	return Which ? RWorld->RearOf(Slot) : Slot;
}

int32 UDIRecoverySubsystem::HeldSlot(const APawn* P) const
{
	if (!RWorld || !P) return -1;
	const std::string W = Who(P);
	for (int32 i = 0; i < Slots.Num(); i++)
		if (const DeadIronSim::WinchState* S = RWorld->Has(i) ? RWorld->Winch(i) : nullptr)
			if (S->Hook == EHook::Held && S->Holder == W) return i;
	return -1;
}

int32 UDIRecoverySubsystem::AddAnchorsFrom(const FString& Path, TFunctionRef<double(double, double)> GroundY)
{
	FString Text;
	TArray<TSharedPtr<FJsonValue>> List;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), List))
	{
		UE_LOG(LogTemp, Error, TEXT("Recovery: the posts and trees did not load from %s"), *Path);
		return -1;
	}
	int32 N = 0;
	for (const TSharedPtr<FJsonValue>& V : List)
	{
		const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
		if (!O) continue;
		const double X = O->GetNumberField(TEXT("x")), Z = O->GetNumberField(TEXT("z"));
		AddAnchor(FName(*O->GetStringField(TEXT("id"))), O->GetStringField(TEXT("kind")) == TEXT("tree"), X, Z, GroundY(X, Z));
		N++;
	}
	return N;
}

float UDIRecoverySubsystem::UnrealYaw(double SimYaw)
{
	// Her forward in the sim is (-sin a, 0, -cos a): in Unreal (X, Y) that is (-sin a, -cos a).
	return float(FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(SimYaw), -FMath::Sin(SimYaw))));
}

int32 UDIRecoverySubsystem::StandJobsFrom(const FString& Path, TFunctionRef<double(double, double)> GroundY)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return 0;
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogTemp, Error, TEXT("Recovery: the jobs did not load from %s"), *Path);
		return 0;
	}
	auto OnGround = [&GroundY](double X, double Z) { return DITruckFrame::ToUnreal(V3(X, GroundY(X, Z), Z)); };
	auto Stand = [Trucks, &OnGround](const TSharedPtr<FJsonObject>& O) -> ADITruck* {
		const double X = O->GetNumberField(TEXT("x")), Z = O->GetNumberField(TEXT("z"));
		const double Yaw = O->HasField(TEXT("yaw")) ? O->GetNumberField(TEXT("yaw")) : 0.0;
		const FString Kind = O->HasField(TEXT("kind")) ? O->GetStringField(TEXT("kind")) : FString(TEXT("ranger"));
		return Trucks->Spawn(FName(*Kind), OnGround(X, Z), UnrealYaw(Yaw));
	};
	int32 N = 0;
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
			MakeJob(T, Job, OnGround(Gx, Gz), float(Radius * 100.0), O->GetStringField(TEXT("name")));
			N++;
		}
	return N;
}

void UDIRecoverySubsystem::MakeJob(ADITruck* T, DeadIronSim::EJob Job, const FVector& Goal, float Radius, const FString& Name)
{
	if (!T) return;
	FJob J;
	J.Truck = T;
	J.Job = Job;
	J.Goal = Goal;
	J.Radius = Radius;
	J.Name = Name;
	FJob& Added = JobList.Add_GetRef(J);
	// (One already stepped is set up now; a new one as she is first stepped.)
	if (SlotOf(T) >= 0) SetUpJob(Added);
}

void UDIRecoverySubsystem::SetUpJob(FJob& J)
{
	ADITruck* T = J.Truck.Get();
	if (J.bSetUp || !T || !T->SimState() || !T->Sim()) return;
	DeadIronSim::SetUpJob(*T->SimState(), *T->Sim(), J.Job);
	// (As she was left: her controls too, or her next tick puts them back.)
	FDITruckControls C = T->AppliedControls();
	C.bHandbrake = true;
	C.Gear = 0;
	C.bStop = true;
	C.bMaster = false;
	C.Throttle = C.HandThrottle = 0.f;
	T->HostSetControls(C);
	J.bSetUp = true;
}

void UDIRecoverySubsystem::Sync()
{
	if (!RWorld || !Ground.Trucks) return;
	// Gone trucks first (a slot is used again by the next).
	for (int32 i = 0; i < Slots.Num(); i++)
		if (RWorld->Has(i) && (!Slots[i].IsValid() || !IsValid(Slots[i].Get()) || !Slots[i]->SimState()))
		{
			RWorld->RemoveTruck(i);
			Slots[i] = nullptr;
			Levers.Remove(i);
		}
	for (ADITruck* T : Ground.Trucks->All())
	{
		if (!IsValid(T) || !T->SimState() || !T->Sim()) continue;
		// Already in: her sim or her recovery numbers may be new (a vehicle upgrade on or off).
		if (const int32 Have = SlotOf(T); Have >= 0)
		{
			const DeadIronSim::RecoverySpec* Now = SpecFor(T);
			if (Now && (RWorld->SimOf(Have) != T->Sim() || RWorld->SpecOf(Have) != Now)) RWorld->Retarget(Have, T->Sim(), Now);
			MapRear(T, Have);
			continue;
		}
		const DeadIronSim::RecoverySpec* Spec = SpecFor(T);
		if (!Spec) continue;
		FJob* J = JobList.FindByPredicate([T](const FJob& X) { return X.Truck.Get() == T; });
		if (J) SetUpJob(*J);
		// The players' trucks carry their kind's kit; a job's truck was left with none.
		const int32 Slot = RWorld->AddTruck(T->SimState(), T->Sim(), Spec, !J);
		if (Slots.Num() <= Slot) Slots.SetNum(Slot + 1);
		Slots[Slot] = T;
		MapRear(T, Slot);
	}
	// A player who has gone lets go of all they held.
	TSet<FString> Holding;
	for (int32 i = 0; i < Slots.Num(); i++)
		if (const DeadIronSim::WinchState* W = RWorld->Has(i) ? RWorld->Winch(i) : nullptr)
			if (W->Hook == EHook::Held) Holding.Add(UTF8_TO_TCHAR(W->Holder.c_str()));
	for (const KitPiece& K : RWorld->Kit)
	{
		if (K.Place == EKitPlace::Held) Holding.Add(UTF8_TO_TCHAR(K.Holder.c_str()));
		// (A hand winch out of its owner's pack goes home with them.)
		if (K.Kind == EKit::Puller && K.Place != EKitPlace::Stowed && K.Id.rfind("puller@", 0) == 0) Holding.Add(UTF8_TO_TCHAR(K.Id.substr(7).c_str()));
	}
	for (const FString& H : Holding)
	{
		const TWeakObjectPtr<APawn>* P = Players.Find(H);
		if (!P || !P->IsValid()) RWorld->LetGo(TCHAR_TO_UTF8(*H));
	}
}

void UDIRecoverySubsystem::MapRear(ADITruck* T, int32 Slot)
{
	// (V5) Her rear winch's slot is hers too (TruckAt gives her); a slot the world has dropped (the upgrade
	// off) is no one's.
	for (int32 i = 0; i < Slots.Num(); i++)
		if (!RWorld->Has(i) && Slots[i].IsValid())
		{
			Slots[i] = nullptr;
			Levers.Remove(i);
		}
	const int32 R = RWorld->RearOf(Slot);
	if (R < 0) return;
	if (Slots.Num() <= R) Slots.SetNum(R + 1);
	Slots[R] = T;
}

void UDIRecoverySubsystem::CarryHooks()
{
	for (int32 i = 0; i < Slots.Num(); i++)
	{
		DeadIronSim::WinchState* W = RWorld->Has(i) ? RWorld->Winch(i) : nullptr;
		if (!W || W->Hook != EHook::Held) continue;
		const TWeakObjectPtr<APawn>* P = Players.Find(UTF8_TO_TCHAR(W->Holder.c_str()));
		APawn* Pawn = P ? P->Get() : nullptr;
		// (Gone, or climbed into a seat (their character is left without its controller): let go where it was.)
		if (!Pawn || !Pawn->GetController())
		{
			RWorld->DropHook(i, W->Holder);
			ClearHands(Pawn);
			continue;
		}
		const V3 At = DITruckFrame::FromUnreal(HandOf(Pawn));
		Ground.Around = At.y;
		if (!RWorld->CarryHook(i, W->Holder, At) && W->Hook != EHook::Held)
		{
			ClearHands(Pawn);
			if (UDIKitComponent* K = KitOf(Pawn)) K->Say(TEXT("The cable's run out: it's pulled out of your hand"));
		}
	}
}

void UDIRecoverySubsystem::BeginTick(double TickDt, DeadIronSim::IDig* Dig)
{
	if (!RWorld) return;
	Sync();
	CarryHooks();
	// A lever let go when its player walks off or is gone.
	for (auto It = Levers.CreateIterator(); It; ++It)
	{
		ADITruck* T = TruckAt(It.Key());
		APawn* By = It.Value().By.Get();
		DeadIronSim::WinchState* W = RWorld->Has(It.Key()) ? RWorld->Winch(It.Key()) : nullptr;
		const bool bStill = T && By && W && (By == T || AtWinchControls(By, T, RWorld->MainOf(It.Key()) != It.Key() ? 1 : 0));
		if (!bStill)
		{
			if (W) W->Lever = 0;
			It.RemoveCurrent();
		}
	}
	// A hand winch turns only while someone at it holds its lever (cranks it: WinchSpec::HandSpeed, the car
	// transporter's): a player at its controls, not the truck itself.
	for (int32 i = 0; i < Slots.Num(); i++)
		if (RWorld->Has(i))
		{
			const FLever* L = Levers.Find(i);
			const APawn* By = L ? L->By.Get() : nullptr;
			RWorld->SetHand(i, By && static_cast<const UObject*>(By) != static_cast<const UObject*>(Slots[i].Get()));
		}
	// (Around the first truck's height: the ropes' and planks' ground is read near the trucks.)
	for (int32 i = 0; i < Slots.Num(); i++)
		if (RWorld->Has(i))
		{
			Ground.Around = RWorld->State(i)->Pos.y;
			break;
		}
	// (V5) A trailer's winch wound off the truck towing her (the Sixty's: WinchSpec::Tug), as the
	// trailers are coupled this tick (UDITruckSubsystem::StepAll's HitchTick runs before this).
	for (int32 i = 0; i < Slots.Num(); i++)
		if (RWorld->Has(i))
		{
			const ADITruck* T = Slots[i].Get();
			RWorld->SetDrive(i, T ? T->Hitch.Tug : nullptr);
		}
	RWorld->BeginTick(TickDt, Dig);
}

void UDIRecoverySubsystem::BeforeStep(ADITruck* Truck, DeadIronSim::IBoards*& Boards, DeadIronSim::IWinch*& Winch)
{
	const int32 Slot = RWorld ? SlotOf(Truck) : -1;
	if (Slot < 0 || !RWorld->Has(Slot)) return;
	Ground.Around = RWorld->State(Slot)->Pos.y;
	RWorld->BeforeStep(Slot);
	Boards = RWorld->Boards();
	Winch = RWorld->WinchOf(Slot);
}

void UDIRecoverySubsystem::EndTick(double TickDt)
{
	if (!RWorld) return;
	RWorld->EndTick(TickDt);
	Ticks++;
	// The laid planks drawn where the sim has them; a broken one let go.
	for (auto It = Pieces.CreateIterator(); It; ++It)
	{
		ADIRecoveryPiece* A = It.Value().Get();
		if (!A)
		{
			It.RemoveCurrent();
			continue;
		}
		// Put back on a truck or rigged by the sim itself (a player gone): no longer a thing lying about.
		const int32 i = It.Key();
		const bool bGone = i < 0 || i >= int32(RWorld->Kit.size()) || RWorld->Kit[size_t(i)].Place == EKitPlace::Stowed || RWorld->Kit[size_t(i)].Place == EKitPlace::Rigged;
		if (bGone && !A->Holder())
		{
			A->Destroy();
			It.RemoveCurrent();
			continue;
		}
		PieceSettled(i);
	}
	CheckJobs();
	// What the others draw, 20 times a second.
	if (Ticks % 3 == 0) Publish();
	else if (!RWorld->Events.empty() && StateActor.IsValid())
	{
		// (Sounds as they happen, not with the next snapshot.)
		Publish();
	}
}

void UDIRecoverySubsystem::PieceSettled(int32 Index)
{
	ADIRecoveryPiece* A = Pieces.FindRef(Index).Get();
	if (!A || Index < 0 || Index >= int32(RWorld->Kit.size())) return;
	const KitPiece& K = RWorld->Kit[size_t(Index)];
	A->HostSetHealth(float(K.Health));
	if (K.Kind != EKit::Plank || K.Place != EKitPlace::Laid || A->Holder())
	{
		A->HostLetLie();
		return;
	}
	if (K.Health <= 0)
	{
		// Cracked through: two halves of a plank are no use under a wheel; it is loose again.
		A->HostLetLie();
		return;
	}
	// Where the sim has it: straight from end to end over a hollow, pressed in by its sinkage.
	const auto& P = Kit.Plank;
	const double Ux = -FMath::Sin(K.Yaw), Uz = -FMath::Cos(K.Yaw), h = P.Length / 2;
	Ground.Around = Ground.Height(K.X, K.Z);
	UGroundMemorySubsystem* Mem = UGroundMemorySubsystem::Get(this);
	auto Surface = [this, Mem](double X, double Z) { return Ground.Height(X, Z) + (Mem ? Mem->Map().HeightAt(X, Z) : 0.0); };
	const double E0 = Surface(K.X - Ux * h, K.Z - Uz * h), E1 = Surface(K.X + Ux * h, K.Z + Uz * h);
	const double Mid = FMath::Max((E0 + E1) / 2, Surface(K.X, K.Z));
	FVector At = DITruckFrame::ToUnreal(V3(K.X, Mid + P.Thick / 2 - K.Sink, K.Z));
	const double YawDeg = FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(K.Yaw), -FMath::Sin(K.Yaw)));
	double PitchDeg = FMath::RadiansToDegrees(FMath::Atan2(E1 - E0, P.Length));
	// On what is built there, not in the ground under it (the person, 2026-12-03: planks "need to sit on the
	// shed floor not just below it"): the shed's slab, a hardstanding or a loading bank stands over the sim's
	// ground, so the plank lies level on its top. (Not on a truck or another plank: those are not floors.)
	if (UWorld* World = GetWorld())
	{
		const double GroundZ = At.Z - (P.Thick / 2 - K.Sink) * 100.0;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPlankFloor), false);
		for (const auto& KV : Pieces)
			if (KV.Value.IsValid()) Q.AddIgnoredActor(KV.Value.Get());
		for (const TWeakObjectPtr<ADITruck>& T : Slots)
			if (T.IsValid()) Q.AddIgnoredActor(T.Get());
		FHitResult Hit;
		if (World->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, GroundZ + 40.0), FVector(At.X, At.Y, GroundZ + 2.0), FCollisionObjectQueryParams(ECC_WorldStatic), Q)
			&& Hit.ImpactNormal.Z > 0.9)
		{
			At.Z = Hit.ImpactPoint.Z + P.Thick * 50.0;
			PitchDeg = 0.0;
		}
	}
	// Stacked: each plank lying under it lifts it by a plank's thickness.
	At.Z += PlanksUnder(Index) * P.Thick * 100.0;
	A->HostHoldLaid(FTransform(FRotator(PitchDeg, YawDeg, 0.0), At));
}

int32 UDIRecoverySubsystem::PlanksUnder(int32 Index) const
{
	if (!RWorld || Index < 0 || Index >= int32(RWorld->Kit.size())) return 0;
	const KitPiece& K = RWorld->Kit[size_t(Index)];
	const int32 Mine = LaidOrder.FindRef(Index);
	int32 Under = 0;
	for (int32 n = 0; n < int32(RWorld->Kit.size()); n++)
	{
		const KitPiece& O = RWorld->Kit[size_t(n)];
		if (n == Index || O.Kind != EKit::Plank || O.Place != EKitPlace::Laid || O.Health <= 0) continue;
		if (FMath::Abs(O.X - K.X) > 0.05 || FMath::Abs(O.Z - K.Z) > 0.05) continue;
		// (Laid before this one; ones from a saved game, which have no order, by their place in the kit.)
		const int32 Theirs = LaidOrder.FindRef(n);
		if (Theirs < Mine || (Theirs == Mine && n < Index)) ++Under;
	}
	return Under;
}

void UDIRecoverySubsystem::CheckJobs()
{
	for (FJob& J : JobList)
	{
		ADITruck* T = J.Truck.Get();
		if (!T || !T->SimState() || J.bDone || !J.bSetUp) continue;
		const V3 G = DITruckFrame::FromUnreal(J.Goal);
		if (DeadIronSim::Recovered(*T->SimState(), G.x, G.z, J.Radius / 100.0))
		{
			J.bDone = true;
			UE_LOG(LogDIRecovery, Log, TEXT("Recovery job done: %s"), *J.Name);
		}
	}
}

void UDIRecoverySubsystem::Publish()
{
	ADIRecoveryState* S = StateActor.Get();
	if (!S || !RWorld) return;
	S->Winches.Reset();
	for (int32 i = 0; i < Slots.Num(); i++)
	{
		const DeadIronSim::WinchState* W = RWorld->Has(i) ? RWorld->Winch(i) : nullptr;
		const DeadIronSim::RecoverySpec* Spec = RWorld->Has(i) ? RWorld->SpecOf(i) : nullptr;
		if (!W || !Spec || !Spec->Winch.Has) continue;
		FDIWinchSnap N;
		N.Truck = Slots[i].Get();
		N.Which = RWorld->MainOf(i) != i ? 1 : 0;
		N.Hook = uint8(W->Hook);
		N.HookPos = DITruckFrame::ToUnreal(W->HookPos);
		if (W->Hook == EHook::Held)
			if (const TWeakObjectPtr<APawn>* P = Players.Find(UTF8_TO_TCHAR(W->Holder.c_str()))) N.Holder = P->Get();
		if (W->Hook == EHook::Anchored)
		{
			N.OnAnchor = int16(W->On.Anchor);
			N.OnTruck = W->On.IsTruck() ? TruckAt(W->On.Truck) : nullptr;
			N.OnPoint = int8(W->On.Point);
		}
		N.Via = W->Via >= 0 && W->Via < int32(RWorld->Kit.size()) ? int16(RWorld->Kit[size_t(W->Via)].Anchor) : int16(-1);
		N.Cable = float(W->Cable);
		N.Tension = float(W->Tension);
		N.Pull = float(Spec->Winch.Pull);
		N.bSlipping = W->Slipping;
		N.Lever = int8(W->Lever);
		const DeadIronSim::TruckState* TS = RWorld->State(i);
		N.Rpm = float(TS->Engine.Rpm);
		N.bRunning = TS->Engine.Running;
		S->Winches.Add(N);
		// A thump each time the clutch lets go (Dead Iron's winchSlip event).
		// (A strength below 0 marks it, sent as the slip's own sound below.)
		if (W->Slipping && LastSlip.FindRef(i) < Ticks - 6)
		{
			RWorld->Events.push_back({DeadIronSim::ERecoveryEvent::HookOff, RWorld->Fairlead(i), -1});
			LastSlip.Add(i, Ticks);
		}
	}
	S->Ropes.Reset();
	S->Straps.Reset();
	S->Stowed.Reset();
	TMap<int32, FDIStowSnap> Stow;
	for (int32 i = 0; i < int32(RWorld->Kit.size()); i++)
	{
		const KitPiece& K = RWorld->Kit[size_t(i)];
		if (K.Kind == EKit::Rope && K.Ends[0].IsTruck() && (K.Place == EKitPlace::Rigged || K.Place == EKitPlace::Held))
		{
			FDIRopeSnap R;
			R.Piece = i;
			R.TruckA = TruckAt(K.Ends[0].Truck);
			R.PointA = int8(K.Ends[0].Point);
			if (K.Place == EKitPlace::Rigged && K.Ends[1].IsTruck())
			{
				R.TruckB = TruckAt(K.Ends[1].Truck);
				R.PointB = int8(K.Ends[1].Point);
			}
			else if (const TWeakObjectPtr<APawn>* P = Players.Find(UTF8_TO_TCHAR(K.Holder.c_str()))) R.Holder = P->Get();
			R.Health = float(K.Health);
			S->Ropes.Add(R);
		}
		else if (K.Kind == EKit::Strap && K.Place == EKitPlace::Rigged)
		{
			FDIStrapSnap St;
			St.Piece = i;
			St.Anchor = int16(K.Anchor);
			St.Health = float(K.Health);
			for (int32 j = 0; j < Slots.Num(); j++)
				if (const DeadIronSim::WinchState* W = RWorld->Has(j) ? RWorld->Winch(j) : nullptr)
					if (W->Via == i) St.Load = float(W->ViaLoad);
			S->Straps.Add(St);
		}
		else if (K.Place == EKitPlace::Stowed && K.Health > 0 && Slots.IsValidIndex(K.On) && Slots[K.On].IsValid())
		{
			FDIStowSnap& N = Stow.FindOrAdd(K.On);
			N.Truck = Slots[K.On].Get();
			N.Count.SetNumZeroed(4);
			N.Count[int32(K.Kind)]++;
		}
	}
	for (auto& KV : Stow) S->Stowed.Add(KV.Value);
	// The hand winches out of their owners' packs.
	S->Pullers.Reset();
	for (int32 i = 0; i < int32(RWorld->Kit.size()); i++)
	{
		const KitPiece& K = RWorld->Kit[size_t(i)];
		if (K.Kind != EKit::Puller || K.Place == EKitPlace::Stowed || K.Id.rfind("puller@", 0) != 0) continue;
		FDIPullerSnap N;
		N.Piece = i;
		if (const TWeakObjectPtr<APawn>* P = Players.Find(UTF8_TO_TCHAR(K.Id.substr(7).c_str()))) N.Owner = P->Get();
		N.Place = uint8(K.Place);
		N.Anchor = int16(K.Anchor);
		if (K.Place == EKitPlace::Rigged && K.Ends[0].IsTruck())
		{
			N.OnTruck = TruckAt(K.Ends[0].Truck);
			N.OnPoint = int8(K.Ends[0].Point);
		}
		N.Cable = float(K.Cable);
		N.Load = float(K.Load);
		N.Strokes = K.Strokes;
		if (K.Place == EKitPlace::Laid)
		{
			N.LaidAt = DITruckFrame::ToUnreal(V3(K.X, RWorld->Ground().Height(K.X, K.Z), K.Z));
			N.LaidYaw = float(K.Yaw);
		}
		S->Pullers.Add(N);
	}
	S->Jobs.Reset();
	for (const FJob& J : JobList)
	{
		FDIJobSnap N;
		N.Truck = J.Truck.Get();
		N.Name = J.Name;
		N.bDone = J.bDone;
		S->Jobs.Add(N);
	}
	// The sounds of what happened.
	if (!RWorld->Events.empty())
	{
		TArray<FDIRecoveryNetEvent> Out;
		for (const DeadIronSim::RecoveryEvent& E : RWorld->Events)
		{
			FDIRecoveryNetEvent N;
			N.Kind = E.Strength < 0 ? 4 : uint8(E.Kind);
			N.At = DITruckFrame::ToUnreal(E.At);
			N.Strength = float(FMath::Abs(E.Strength));
			Out.Add(N);
		}
		RWorld->Events.clear();
		S->MulticastEvents(Out);
	}
}

// ---- host: hands ----

bool UDIRecoverySubsystem::AtWinchControls(const APawn* P, const ADITruck* T, int32 Which)
{
	// By her fairlead (U and Y), or at her winch's own control box where it stands apart (the Carrier's at
	// her tail: Data/Fix/works.json winchBox, drawn by Fix/DIHandLevers). A rear winch: by its fairlead.
	FVector F, Out, Up;
	if (Fairlead(T, F, Which) && Near(P, F, BoxNear)) return true;
	if (Which) return false;
	const UDIFixComponent* Fx = T ? T->FindComponentByClass<UDIFixComponent>() : nullptr;
	return Fx && Fx->WinchBoxAt(F, Out, Up) && Near(P, F, BoxNear);
}

bool UDIRecoverySubsystem::Near(const APawn* P, const FVector& At, float Cm) const
{
	return P && FVector::DistSquared(P->GetActorLocation(), At) <= FMath::Square(Cm);
}

UDIKitComponent* UDIRecoverySubsystem::KitOf(const APawn* P) const { return P ? UDIKitComponent::Of(P) : nullptr; }

void UDIRecoverySubsystem::BindLetGo(APawn* P)
{
	UDIKitComponent* K = KitOf(P);
	if (!K || Bound.Contains(K)) return;
	Bound.Add(K);
	TWeakObjectPtr<APawn> Weak(P);
	// Key 1 while the hook is in your hands lets it go where you stand.
	// Key 1 with the hand winch's hook in your hands: the winch comes off its tree and goes back in your pack.
	K->BusyLetGo.AddWeakLambda(this, [this, Weak](FName By) {
		if (By == Busy && Weak.IsValid()) HostDropHook(Weak.Get());
		if (By == BusyWinch && Weak.IsValid()) HostPackWinch(Weak.Get(), false);
	});
}

void UDIRecoverySubsystem::ClearHands(APawn* P)
{
	if (UDIKitComponent* K = KitOf(P)) K->ClearHandsBusy(Busy);
}

ADITruck* UDIRecoverySubsystem::HookHeldBy(const APawn* P) const
{
	if (!RWorld || !P) return nullptr;
	const std::string W = Who(P);
	for (int32 i = 0; i < Slots.Num(); i++)
		if (const DeadIronSim::WinchState* S = RWorld->Has(i) ? RWorld->Winch(i) : nullptr)
			if (S->Hook == EHook::Held && S->Holder == W) return Slots[i].Get();
	return nullptr;
}

bool UDIRecoverySubsystem::HostTakeHook(APawn* P, ADITruck* T, FString* Why, int32 Which)
{
	Sync();
	const int32 Slot = WinchSlot(T, Which);
	DeadIronSim::WinchState* W = Slot >= 0 ? RWorld->Winch(Slot) : nullptr;
	if (!W || !P) return false;
	UDIKitComponent* K = KitOf(P);
	if (K && !K->HandsEmpty())
	{
		if (Why) *Why = TEXT("Your hands are full");
		return false;
	}
	FVector At;
	if (W->Hook == EHook::Home) HookRest(T, At, Which);
	else At = DITruckFrame::ToUnreal(W->HookPos);
	if (W->Hook == EHook::Anchored && W->On.IsTruck())
	{
		FDIHookTarget Tg;
		Tg.Truck = TruckAt(W->On.Truck);
		Tg.Point = W->On.Point;
		TargetAt(Tg, At);
	}
	if (!Near(P, At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	const std::string Me = Who(P);
	Players.Add(UTF8_TO_TCHAR(Me.c_str()), P);
	const V3 Hand = DITruckFrame::FromUnreal(HandOf(P));
	Ground.Around = Hand.y;
	if (!RWorld->TakeHook(Slot, Me, &Hand)) return false;
	if (K)
	{
		BindLetGo(P);
		K->SetHandsBusy(Busy);
	}
	return true;
}

// ---- host: the hand winch ----

const FName UDIRecoverySubsystem::HandWinchItem(TEXT("handWinch"));

bool UDIRecoverySubsystem::HostSlingWinch(APawn* P, int32 Anchor, FString* Why)
{
	Sync();
	UDIKitComponent* K = KitOf(P);
	if (!RWorld || !K || !AnchorList.IsValidIndex(Anchor) || K->InHand() != HandWinchItem) return false;
	if (!Near(P, AnchorList[Anchor].At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	const std::string Me = Who(P);
	Players.Add(UTF8_TO_TCHAR(Me.c_str()), P);
	Ground.Around = DITruckFrame::FromUnreal(AnchorList[Anchor].At).y;
	if (RWorld->SlingPuller(Me, Anchor) < 0)
	{
		if (Why) *Why = TEXT("Something's round it already");
		return false;
	}
	// The winch is on the tree now; its hook is what is in your hand.
	K->HostSetTool(NAME_None);
	BindLetGo(P);
	K->SetHandsBusy(BusyWinch);
	RWorld->Events.push_back({DeadIronSim::ERecoveryEvent::HookOn, RWorld->Anchors[size_t(Anchor)].At, 0.6});
	return true;
}

bool UDIRecoverySubsystem::HostHookWinch(APawn* P, ADITruck* T, int32 Point, FString* Why)
{
	Sync();
	if (!RWorld || !P) return false;
	const std::string Me = Who(P);
	const int32 Piece = RWorld->PullerOf(Me);
	const int32 Slot = SlotOf(T);
	FVector At;
	if (Piece < 0 || Slot < 0 || !TowPoint(T, Point, At)) return false;
	const KitPiece& Kp = RWorld->Kit[size_t(Piece)];
	if (Kp.Place != EKitPlace::Held || Kp.Holder != Me) return false;
	if (!Near(P, At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	HookRef R;
	R.Truck = Slot;
	R.Point = Point;
	if (!RWorld->HookPuller(Piece, Me, R))
	{
		const bool bFar = AnchorList.IsValidIndex(Kp.Anchor) && FVector::Dist(AnchorList[Kp.Anchor].At, At) > Kit.Puller.Cable * 100.0 + 30.0;
		if (Why) *Why = bFar ? FString::Printf(TEXT("Too far from its tree: the wire is %.0f m"), Kit.Puller.Cable) : FString(TEXT("It won't go on there"));
		return false;
	}
	if (UDIKitComponent* K = KitOf(P)) K->ClearHandsBusy(BusyWinch);
	RWorld->Events.push_back({DeadIronSim::ERecoveryEvent::HookOn, DITruckFrame::FromUnreal(At), 0.6});
	return true;
}

bool UDIRecoverySubsystem::HostUnhookWinch(APawn* P, FString* Why)
{
	Sync();
	UDIKitComponent* K = KitOf(P);
	if (!RWorld || !K) return false;
	const std::string Me = Who(P);
	const int32 Piece = RWorld->PullerOf(Me);
	if (Piece < 0) return false;
	const KitPiece& Kp = RWorld->Kit[size_t(Piece)];
	FVector At;
	if (Kp.Place != EKitPlace::Rigged || !Kp.Ends[0].IsTruck() || !TowPoint(TruckAt(Kp.Ends[0].Truck), Kp.Ends[0].Point, At)) return false;
	if (!Near(P, At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	if (!K->HandsEmpty())
	{
		if (Why) *Why = TEXT("Your hands are full");
		return false;
	}
	if (!RWorld->UnhookPuller(Piece, Me)) return false;
	BindLetGo(P);
	K->SetHandsBusy(BusyWinch);
	RWorld->Events.push_back({DeadIronSim::ERecoveryEvent::HookOff, DITruckFrame::FromUnreal(At), 0.6});
	return true;
}

bool UDIRecoverySubsystem::HostPackWinch(APawn* P, bool bInHand, FString* Why)
{
	Sync();
	UDIKitComponent* K = KitOf(P);
	if (!RWorld || !K) return false;
	const std::string Me = Who(P);
	const int32 Piece = RWorld->PullerOf(Me);
	if (Piece < 0) return false;
	const KitPiece& Kp = RWorld->Kit[size_t(Piece)];
	const bool bBroken = Kp.Place == EKitPlace::Laid;
	FVector At = bBroken ? DITruckFrame::ToUnreal(V3(Kp.X, RWorld->Ground().Height(Kp.X, Kp.Z), Kp.Z))
		: (AnchorList.IsValidIndex(Kp.Anchor) ? AnchorList[Kp.Anchor].At : P->GetActorLocation());
	// (Key 1 puts it away from wherever you stand; to take it in hand you go to it.)
	if (bInHand && !Near(P, At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	if (bBroken && bInHand && !K->HandsEmpty())
	{
		if (Why) *Why = TEXT("Your hands are full");
		return false;
	}
	if (!RWorld->PackPuller(Piece, Me)) return false;
	K->ClearHandsBusy(BusyWinch);
	if (bInHand) K->HostSetTool(HandWinchItem);
	if (bBroken && Why) *Why = TEXT("A spare shear pin from its handle: it's ready again");
	return true;
}

bool UDIRecoverySubsystem::HostHaulWinch(APawn* P, int32 Piece, int32 Dir)
{
	if (!RWorld || !P || Piece < 0 || Piece >= int32(RWorld->Kit.size())) return false;
	const KitPiece& Kp = RWorld->Kit[size_t(Piece)];
	if (Kp.Kind != EKit::Puller || Kp.Place != EKitPlace::Rigged || !AnchorList.IsValidIndex(Kp.Anchor) || !Near(P, AnchorList[Kp.Anchor].At, HandsNear)) return false;
	return RWorld->HaulPuller(Piece, Dir >= 0 ? 1 : -1) != DeadIronSim::EPullerStroke::None;
}

bool UDIRecoverySubsystem::HostAttachHook(APawn* P, const FDIHookTarget& To, FString* Why)
{
	Sync();
	const int32 Slot = HeldSlot(P);
	if (Slot < 0) return false;
	FVector At;
	if (!TargetAt(To, At) || !Near(P, At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	HookRef R;
	if (To.Anchor >= 0) R.Anchor = To.Anchor;
	else
	{
		R.Truck = SlotOf(To.Truck);
		R.Point = To.Point;
		if (R.Truck < 0) return false;
	}
	// The hand is taken to the point to put it on (the sim asks the hook to be within reach of it).
	const std::string Me = Who(P);
	RWorld->CarryHook(Slot, Me, DITruckFrame::FromUnreal(At));
	if (!RWorld->AttachHook(Slot, Me, R))
	{
		if (const DeadIronSim::WinchState* W = RWorld->Winch(Slot))
			if (W->Hook == EHook::Held) RWorld->CarryHook(Slot, Me, DITruckFrame::FromUnreal(HandOf(P)));
		if (Why) *Why = RWorld->Winch(Slot) && RWorld->Winch(Slot)->Hook == EHook::Held ? TEXT("It won't go on there (out of cable, or her own)") : TEXT("The cable's run out");
		return false;
	}
	ClearHands(P);
	return true;
}

bool UDIRecoverySubsystem::HostDropHook(APawn* P)
{
	Sync();
	const int32 Slot = HeldSlot(P);
	if (Slot < 0) return false;
	Ground.Around = DITruckFrame::FromUnreal(HandOf(P)).y;
	const bool b = RWorld->DropHook(Slot, Who(P));
	ClearHands(P);
	return b;
}

bool UDIRecoverySubsystem::HostHomeHook(APawn* P, FString* Why)
{
	Sync();
	const int32 Slot = HeldSlot(P);
	if (Slot < 0) return false;
	if (!Near(P, DITruckFrame::ToUnreal(RWorld->HookHome(Slot)), RestReach))
	{
		if (Why) *Why = TEXT("Too far from its rest");
		return false;
	}
	const bool b = RWorld->HomeHook(Slot, Who(P));
	ClearHands(P);
	return b;
}

bool UDIRecoverySubsystem::HostReeve(APawn* P, int32 Strap, FString* Why)
{
	Sync();
	const int32 Slot = HeldSlot(P);
	V3 B;
	if (Slot < 0 || !RWorld->BlockAt(Strap, B)) return false;
	if (!Near(P, DITruckFrame::ToUnreal(B), HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	const std::string Me = Who(P);
	RWorld->CarryHook(Slot, Me, B);
	const bool b = RWorld->Reeve(Slot, Me, Strap);
	RWorld->CarryHook(Slot, Me, DITruckFrame::FromUnreal(HandOf(P)));
	return b;
}

bool UDIRecoverySubsystem::HostLever(APawn* P, ADITruck* T, int32 Dir, int32 Which)
{
	Sync();
	const int32 Slot = WinchSlot(T, Which);
	DeadIronSim::WinchState* W = Slot >= 0 ? RWorld->Winch(Slot) : nullptr;
	if (!W || !P) return false;
	if (P != T && !AtWinchControls(P, T, Which)) return false;
	W->Lever = FMath::Clamp(Dir, -1, 1);
	if (W->Lever == 0) Levers.Remove(Slot);
	else Levers.Add(Slot, {P, W->Lever});
	return true;
}

ADIRecoveryPiece* UDIRecoverySubsystem::SpawnPiece(int32 Piece, const FTransform& At)
{
	if (Piece < 0 || Piece >= int32(RWorld->Kit.size())) return nullptr;
	ADIKitItem* I = ADIKitItem::SpawnKind(GetWorld(), ItemOf(RWorld->Kit[size_t(Piece)].Kind), At);
	ADIRecoveryPiece* A = Cast<ADIRecoveryPiece>(I);
	if (!A)
	{
		// (Its row names another class: the kit's table and this disagree.)
		if (I) I->Destroy();
		UE_LOG(LogDIRecovery, Error, TEXT("Kit row %s is not a DIRecoveryPiece (Data/Kit/items.json's actor column)."), *ItemOf(RWorld->Kit[size_t(Piece)].Kind).ToString());
		return nullptr;
	}
	A->HostSetPiece(Piece);
	A->HostSetHealth(float(RWorld->Kit[size_t(Piece)].Health));
	Pieces.Add(Piece, A);
	return A;
}

bool UDIRecoverySubsystem::HostTakeKit(APawn* P, ADITruck* T, EKit Kind, FString* Why)
{
	Sync();
	const int32 Slot = SlotOf(T);
	UDIKitComponent* K = KitOf(P);
	FVector Box;
	if (Slot < 0 || !K || !KitBox(T, Box)) return false;
	if (!Near(P, Box, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	if (!K->HandsEmpty())
	{
		if (Why) *Why = TEXT("Your hands are full");
		return false;
	}
	int32 Piece = -1;
	for (int32 i = 0; i < int32(RWorld->Kit.size()); i++)
	{
		const KitPiece& Kp = RWorld->Kit[size_t(i)];
		if (Kp.Kind == Kind && Kp.Place == EKitPlace::Stowed && Kp.On == Slot && Kp.Health > 0)
		{
			Piece = i;
			break;
		}
	}
	if (Piece < 0)
	{
		if (Why) *Why = FString::Printf(TEXT("She has no %s left on her"), *KitName(Kind).ToLower());
		return false;
	}
	const std::string Me = Who(P);
	Players.Add(UTF8_TO_TCHAR(Me.c_str()), P);
	if (!RWorld->TakeKit(Piece, Me)) return false;
	ADIRecoveryPiece* A = SpawnPiece(Piece, FTransform(P->GetActorRotation(), HandOf(P)));
	if (!A || !K->HostTake(A))
	{
		RWorld->StowKit(Piece, Me, Slot);
		if (A) A->Destroy();
		return false;
	}
	return true;
}

bool UDIRecoverySubsystem::HostStowKit(APawn* P, ADITruck* T, FString* Why)
{
	Sync();
	const int32 Slot = SlotOf(T);
	UDIKitComponent* K = KitOf(P);
	ADIRecoveryPiece* A = K ? Cast<ADIRecoveryPiece>(K->Carrying()) : nullptr;
	FVector Box;
	if (Slot < 0 || !A || !KitBox(T, Box)) return false;
	if (!Near(P, Box, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	const int32 Piece = Adopt(A, P);
	if (!RWorld->StowKit(Piece, Who(P), Slot)) return false;
	K->HostReleaseCarried();
	Pieces.Remove(Piece);
	A->Destroy();
	return true;
}

int32 UDIRecoverySubsystem::StrapOn(int32 Anchor) const
{
	for (int32 i = 0; i < int32(RWorld->Kit.size()); i++)
	{
		const KitPiece& K = RWorld->Kit[size_t(i)];
		if (K.Kind == EKit::Strap && K.Place == EKitPlace::Rigged && K.Anchor == Anchor) return i;
	}
	return -1;
}

bool UDIRecoverySubsystem::HostRigStrap(APawn* P, int32 Anchor, FString* Why)
{
	Sync();
	UDIKitComponent* K = KitOf(P);
	ADIRecoveryPiece* A = K ? Cast<ADIRecoveryPiece>(K->Carrying()) : nullptr;
	if (!A || !AnchorList.IsValidIndex(Anchor)) return false;
	if (!Near(P, AnchorList[Anchor].At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	const int32 Piece = Adopt(A, P);
	if (!RWorld->RigStrap(Piece, Who(P), Anchor))
	{
		if (Why) *Why = StrapOn(Anchor) >= 0 ? TEXT("There's a strap round it already") : TEXT("It won't go on");
		return false;
	}
	K->HostReleaseCarried();
	Pieces.Remove(Piece);
	A->Destroy();
	RWorld->Events.push_back({DeadIronSim::ERecoveryEvent::HookOn, RWorld->Anchors[size_t(Anchor)].At, 0.5});
	return true;
}

bool UDIRecoverySubsystem::HostTakeStrap(APawn* P, int32 Piece, FString* Why)
{
	Sync();
	UDIKitComponent* K = KitOf(P);
	if (!K || Piece < 0 || Piece >= int32(RWorld->Kit.size())) return false;
	const KitPiece& Kp = RWorld->Kit[size_t(Piece)];
	if (Kp.Kind != EKit::Strap || Kp.Place != EKitPlace::Rigged || !AnchorList.IsValidIndex(Kp.Anchor)) return false;
	if (!Near(P, AnchorList[Kp.Anchor].At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	if (!K->HandsEmpty())
	{
		if (Why) *Why = TEXT("Your hands are full");
		return false;
	}
	const std::string Me = Who(P);
	Players.Add(UTF8_TO_TCHAR(Me.c_str()), P);
	if (!RWorld->TakeKit(Piece, Me))
	{
		if (Why) *Why = TEXT("Not while the cable runs through its block");
		return false;
	}
	ADIRecoveryPiece* A = SpawnPiece(Piece, FTransform(P->GetActorRotation(), HandOf(P)));
	return A && K->HostTake(A);
}

bool UDIRecoverySubsystem::HostHookRope(APawn* P, ADITruck* T, int32 Point, FString* Why)
{
	Sync();
	UDIKitComponent* K = KitOf(P);
	ADIRecoveryPiece* A = K ? Cast<ADIRecoveryPiece>(K->Carrying()) : nullptr;
	const int32 Slot = SlotOf(T);
	FVector At;
	if (!A || Slot < 0 || !TowPoint(T, Point, At)) return false;
	if (!Near(P, At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	const int32 Piece = Adopt(A, P);
	HookRef R;
	R.Truck = Slot;
	R.Point = Point;
	if (!RWorld->HookRope(Piece, Who(P), R))
	{
		if (Why) *Why = TEXT("It won't reach, or that's the same truck");
		return false;
	}
	RWorld->Events.push_back({DeadIronSim::ERecoveryEvent::HookOn, DITruckFrame::FromUnreal(At), 0.7});
	// Both ends on: it is the rope between them now, not a thing in your hands.
	if (RWorld->Kit[size_t(Piece)].Place == EKitPlace::Rigged)
	{
		K->HostReleaseCarried();
		Pieces.Remove(Piece);
		A->Destroy();
	}
	return true;
}

bool UDIRecoverySubsystem::HostTakeRopeEnd(APawn* P, int32 Piece, int32 End, FString* Why)
{
	Sync();
	UDIKitComponent* K = KitOf(P);
	if (!K || Piece < 0 || Piece >= int32(RWorld->Kit.size())) return false;
	const KitPiece& Kp = RWorld->Kit[size_t(Piece)];
	if (Kp.Kind != EKit::Rope || Kp.Place != EKitPlace::Rigged || End < 0 || End > 1 || !Kp.Ends[End].IsTruck()) return false;
	FVector At;
	if (!TowPoint(TruckAt(Kp.Ends[End].Truck), Kp.Ends[End].Point, At) || !Near(P, At, HandsNear))
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	if (!K->HandsEmpty())
	{
		if (Why) *Why = TEXT("Your hands are full");
		return false;
	}
	const std::string Me = Who(P);
	Players.Add(UTF8_TO_TCHAR(Me.c_str()), P);
	if (!RWorld->TakeKit(Piece, Me, 1, End)) return false;
	ADIRecoveryPiece* A = SpawnPiece(Piece, FTransform(P->GetActorRotation(), HandOf(P)));
	return A && K->HostTake(A);
}

bool UDIRecoverySubsystem::HostShovel(APawn* P, const FVector& At, FString* Why)
{
	Sync();
	UDIKitComponent* K = KitOf(P);
	ADIRecoveryPiece* A = K ? Cast<ADIRecoveryPiece>(K->Carrying()) : nullptr;
	if (!A || Adopt(A, P) < 0)
	{
		if (Why) *Why = TEXT("That shovel won't dig");
		return false;
	}
	const KitPiece& Kp = RWorld->Kit[size_t(A->PieceIndex())];
	// A spadeful from within a step or two of your feet; thrown up to a few metres.
	const float Reach = float((Kp.Full ? Kit.Shovel.ThrowReach : Kit.Shovel.DigReach) * 100.0);
	if (FVector::Dist2D(P->GetActorLocation(), At) > Reach)
	{
		if (Why) *Why = Kp.Full ? TEXT("Too far to throw it") : TEXT("Too far to dig");
		return false;
	}
	UGroundMemorySubsystem* M = UGroundMemorySubsystem::Get(this);
	if (!M) return false;
	const V3 S = DITruckFrame::FromUnreal(At);
	Ground.Around = S.y;
	return RWorld->Shovel(A->PieceIndex(), Who(P), S.x, S.z, &M->Map());
}

bool UDIRecoverySubsystem::HostLayPlank(APawn* P, const FVector& At, float YawDeg, FString* Why)
{
	UDIKitComponent* K = KitOf(P);
	ADIRecoveryPiece* A = K ? Cast<ADIRecoveryPiece>(K->Carrying()) : nullptr;
	if (!A) return false;
	if (FVector::Dist2D(P->GetActorLocation(), At) > HandsNear)
	{
		if (Why) *Why = TEXT("Too far to reach");
		return false;
	}
	A->HostLayNextAt(FTransform(FRotator(0.f, YawDeg, 0.f), At));
	// The kit puts it down (its own rule: hands free), and OnPieceLaid lays it in the sim where asked.
	return K->HostDropCarried() != nullptr;
}

int32 UDIRecoverySubsystem::Adopt(ADIRecoveryPiece* Piece, APawn* By)
{
	if (!RWorld || !Piece || !By) return -1;
	const int32 Have = Piece->PieceIndex();
	if (Have >= 0 && Have < int32(RWorld->Kit.size())) return Have;
	EKit Kind = EKit::Plank;
	if (!KindOfItem(Piece->Kind(), Kind)) return -1;
	const std::string Me = Who(By);
	Players.Add(UTF8_TO_TCHAR(Me.c_str()), By);
	// One of hers already in this hand with no thing in the world (packed away and taken out again): that one.
	int32 i = -1;
	for (int32 n = 0; n < int32(RWorld->Kit.size()) && i < 0; n++)
	{
		const KitPiece& Kp = RWorld->Kit[size_t(n)];
		const TWeakObjectPtr<ADIRecoveryPiece>* Was = Pieces.Find(n);
		if (Kp.Kind == Kind && Kp.Place == EKitPlace::Held && Kp.Holder == Me && Kp.Health > 0 && !(Was && Was->IsValid() && Was->Get() != Piece)) i = n;
	}
	if (i < 0) i = RWorld->AdoptKit(Kind, Me);
	if (i < 0) return -1;
	Piece->HostSetPiece(i);
	Pieces.Add(i, Piece);
	UE_LOG(LogDIRecovery, Display, TEXT("A loose %s joins the kit in %s's hand (piece %d)"), *Piece->Kind().ToString(), UTF8_TO_TCHAR(Me.c_str()), i);
	return i;
}

bool UDIRecoverySubsystem::OnPieceTaken(ADIRecoveryPiece* Piece, APawn* By)
{
	if (!RWorld || !Piece || !By) return false;
	const int32 i = Piece->PieceIndex();
	// (A piece the trucks' kit never had: the shop's shovel, one off a shelf or out of a saved game. It
	// joins the kit in this player's hand, or the shovel never digs: 0.7.1, "shovel doesn't dig".)
	if (i < 0 || i >= int32(RWorld->Kit.size())) return Adopt(Piece, By) >= 0;
	Pieces.Add(i, Piece);
	const std::string Me = Who(By);
	Players.Add(UTF8_TO_TCHAR(Me.c_str()), By);
	const KitPiece& K = RWorld->Kit[size_t(i)];
	if (K.Place == EKitPlace::Held && K.Holder == Me) return true;
	// Picked up off the ground (left mouse, through the kit): its piece goes into this player's hand.
	return RWorld->TakeKit(i, Me);
}

void UDIRecoverySubsystem::OnPieceLaid(ADIRecoveryPiece* Piece, APawn* By, const FTransform& At)
{
	if (!RWorld || !Piece) return;
	const int32 i = Piece->PieceIndex();
	if (i < 0 || i >= int32(RWorld->Kit.size())) return;
	KitPiece& K = RWorld->Kit[size_t(i)];
	FTransform Where = At;
	const bool bAimed = Piece->TakeNextLay(Where);
	if (K.Kind == EKit::Plank && !bAimed && By)
	{
		// Put down at your feet, a plank lies out ahead of you along the way you face.
		const FRotator Yaw(0.f, By->GetActorRotation().Yaw, 0.f);
		Where = FTransform(Yaw, At.GetLocation() + Yaw.Vector() * (Kit.Plank.Length * 50.0));
	}
	const V3 S = DITruckFrame::FromUnreal(Where.GetLocation());
	const double SimYaw = DITruckFrame::SimYawOf(Where.Rotator().Yaw);
	const std::string Me = By ? Who(By) : K.Holder;
	if (!(K.Place == EKitPlace::Held && RWorld->LayKit(i, Me, S.x, S.z, SimYaw)))
	{
		// (Its holder has gone, or it was let go some other way: it lies where it is.)
		K.Place = EKitPlace::Laid;
		K.Holder.clear();
		K.X = S.x;
		K.Z = S.z;
		K.Yaw = SimYaw;
		K.Sink = 0;
	}
	Pieces.Add(i, Piece);
	if (K.Kind == EKit::Plank && K.Health > 0)
	{
		// Put down on a plank that lies there already (its middle within 45 cm), it lies square on top of it.
		for (int32 n = 0; n < int32(RWorld->Kit.size()); n++)
		{
			const KitPiece& O = RWorld->Kit[size_t(n)];
			if (n == i || O.Kind != EKit::Plank || O.Place != EKitPlace::Laid || O.Health <= 0) continue;
			if (FMath::Square(O.X - K.X) + FMath::Square(O.Z - K.Z) > FMath::Square(0.45)) continue;
			K.X = O.X;
			K.Z = O.Z;
			K.Yaw = O.Yaw;
			break;
		}
		LaidOrder.Add(i, ++LaidCount);
		// A plank is the sim's from now on (its wheels stand on it): held where it lies.
		Ground.Around = S.y;
		PieceSettled(i);
	}
}

FName UDIRecoverySubsystem::ItemOf(EKit Kind)
{
	switch (Kind)
	{
	case EKit::Plank: return TEXT("plank");
	case EKit::Shovel: return TEXT("shovel");
	case EKit::Strap: return TEXT("strap");
	default: return TEXT("kineticRope");
	}
}

bool UDIRecoverySubsystem::KindOfItem(FName Item, EKit& Out)
{
	static const EKit All[] = {EKit::Plank, EKit::Shovel, EKit::Strap, EKit::Rope};
	for (const EKit K : All)
		if (ItemOf(K) == Item)
		{
			Out = K;
			return true;
		}
	return false;
}

FString UDIRecoverySubsystem::KitName(EKit Kind)
{
	switch (Kind)
	{
	case EKit::Plank: return TEXT("Plank");
	case EKit::Shovel: return TEXT("Shovel");
	case EKit::Strap: return TEXT("Tree strap and block");
	default: return TEXT("Kinetic rope");
	}
}

// ---- wild anchors: any solid tree, stump, rock or fence post ----

FVector FDIWildSpot::At() const { return DITruckFrame::ToUnreal(DeadIronSim::V3(X, AtY, Z)); }

FString UDIRecoverySubsystem::WildName(const FDIWildSpot& S)
{
	switch (S.Kind)
	{
	case EDIWildKind::Stump: return TEXT("the stump");
	case EDIWildKind::Rock: return TEXT("the rock");
	case EDIWildKind::Post: return TEXT("the post");
	default: return TEXT("the tree");
	}
}

namespace
{
int64 PostKey(int64 X, int64 Y) { return (X << 32) ^ (Y & 0xffffffff); }
constexpr double PostSquareCm = 800.0;
} // namespace

void UDIRecoverySubsystem::IndexPosts() const
{
	const ADIBarriers* B = ADIBarriers::Find(this);
	if (!B || !B->IsBuilt()) return; // (asked again later: its pieces are read on a worker thread)
	bPostsIndexed = true;
	for (int32 K = 0; K < B->PiecesRead(); K++)
	{
		const FDIBarrierModel* M = B->PieceModel(K);
		// Timber fence posts (a stock or deer fence's): not the gates, wire, walls or waymarkers.
		if (!M || !M->Name.ToString().Contains(TEXT("_post_"))) continue;
		const FVector P = B->PieceTransform(K).GetLocation();
		PostSquares.FindOrAdd(PostKey(int64(FMath::FloorToDouble(P.X / PostSquareCm)), int64(FMath::FloorToDouble(P.Y / PostSquareCm)))).Add(P);
	}
}

void UDIRecoverySubsystem::WildNear(const FVector& Around, float RadiusCm, TArray<FDIWildSpot>& Out) const
{
	const DeadIronSim::V3 C = DITruckFrame::FromUnreal(Around);
	const double R = RadiusCm / 100.0;
	auto IsAnchor = [this](double X, double Z) {
		for (const FDIAnchor& A : AnchorList)
			if (FMath::Square(A.X - X) + FMath::Square(A.Z - Z) < 0.36 && A.At.Z > -500000.0) return true;
		return false;
	};
	// The map's trees, stumps and rocks (every ADIFoliage set: the trees', the rocks', the dead wood's).
	if (UWorld* W = GetWorld())
		for (TActorIterator<ADIFoliage> It(W); It; ++It)
		{
			const DeadIronSim::FEstateTrees* T = It->Trees();
			if (!T) continue;
			std::vector<size_t> Near;
			T->AnchorsNear(C.x, C.z, R, Near);
			for (const size_t I : Near)
			{
				const DeadIronSim::FTree& Tr = T->Trees[I];
				if (size_t(Tr.Model) >= T->Models.size()) continue;
				const DeadIronSim::FTreeModel& M = T->Models[Tr.Model];
				const double H = T->TreeHeight(Tr);
				FDIWildSpot S;
				S.Index = int32(I);
				S.X = Tr.X;
				S.Z = Tr.Z;
				using EShape = DeadIronSim::FTreeModel::EShape;
				if (M.Shape == EShape::Upright)
				{
					if (H < 1.0) continue; // (a sapling: nothing to winch on)
					S.Kind = EDIWildKind::Tree;
					S.AtY = Tr.Y + FMath::Min(Kit.TreeHeight, H * 0.5);
				}
				else if (M.Shape == EShape::Stump)
				{
					if (H < 0.25) continue;
					S.Kind = EDIWildKind::Stump;
					S.AtY = Tr.Y + FMath::Clamp(H - 0.12, 0.15, Kit.TreeHeight);
				}
				else if (M.Shape == EShape::Dome)
				{
					// (A boulder you can get a strap round: half a metre high or more.)
					if (H < 0.5) continue;
					S.Kind = EDIWildKind::Rock;
					S.AtY = Tr.Y + FMath::Clamp(H * 0.45, 0.2, 0.7);
				}
				else continue; // (lying logs and windblow: no good to sling round)
				if (!IsAnchor(S.X, S.Z)) Out.Add(S);
			}
		}
	// Fence posts.
	if (!bPostsIndexed) IndexPosts();
	const int64 X0 = int64(FMath::FloorToDouble((Around.X - RadiusCm) / PostSquareCm)), X1 = int64(FMath::FloorToDouble((Around.X + RadiusCm) / PostSquareCm));
	const int64 Y0 = int64(FMath::FloorToDouble((Around.Y - RadiusCm) / PostSquareCm)), Y1 = int64(FMath::FloorToDouble((Around.Y + RadiusCm) / PostSquareCm));
	for (int64 Y = Y0; Y <= Y1; Y++)
		for (int64 X = X0; X <= X1; X++)
			if (const TArray<FVector>* Sq = PostSquares.Find(PostKey(X, Y)))
				for (int32 K = 0; K < Sq->Num(); K++)
				{
					const FVector& P = (*Sq)[K];
					if (FVector::Dist2D(P, Around) > RadiusCm) continue;
					const DeadIronSim::V3 Ps = DITruckFrame::FromUnreal(P);
					FDIWildSpot S;
					S.Kind = EDIWildKind::Post;
					S.Index = K;
					S.X = Ps.x;
					S.Z = Ps.z;
					S.AtY = Ps.y + FMath::Min(Kit.PostHeight, 0.6);
					if (!IsAnchor(S.X, S.Z)) Out.Add(S);
				}
}

bool UDIRecoverySubsystem::AnchorInUse(int32 I) const
{
	if (!RWorld) return false;
	for (const DeadIronSim::KitPiece& Kp : RWorld->Kit)
		if (Kp.Place != DeadIronSim::EKitPlace::Stowed && (Kp.Anchor == I || Kp.Ends[0].Anchor == I || Kp.Ends[1].Anchor == I)) return true;
	for (int32 S = 0; S < RWorld->Slots(); S++)
		if (const DeadIronSim::WinchState* Wn = RWorld->Winch(S))
			if (Wn->Hook == DeadIronSim::EHook::Anchored && Wn->On.Anchor == I) return true;
	return false;
}

void UDIRecoverySubsystem::PlaceWild(int32 I, const FDIWildSpot& S)
{
	const int32 A = FirstWild() + I;
	if (I < 0 || I >= WildAnchors || !AnchorList.IsValidIndex(A)) return;
	PlaceAnchor(A, S.X, S.Z, S.AtY);
	AnchorList[A].bTree = S.Kind != EDIWildKind::Post;
	AnchorList[A].WildKind = int8(S.Kind);
	if (RWorld && A < int32(RWorld->Anchors.size())) RWorld->Anchors[size_t(A)].Tree = AnchorList[A].bTree;
}

int32 UDIRecoverySubsystem::HostClaimWild(const FDIWildSpot& Asked, FString* Why)
{
	auto No = [Why](const TCHAR* S) {
		if (Why) *Why = S;
		return -1;
	};
	// (The host's own reading of the map at that spot: it must be there, and of that kind.)
	TArray<FDIWildSpot> There;
	WildNear(Asked.At(), 60.f, There);
	const FDIWildSpot* Found = nullptr;
	double Best = 1e9;
	for (const FDIWildSpot& S : There)
	{
		const double D = FMath::Square(S.X - Asked.X) + FMath::Square(S.Z - Asked.Z);
		if (S.Kind == Asked.Kind && D < Best) Best = D, Found = &S;
	}
	if (!Found)
	{
		// Already a wild anchor there (another player's, or one put there before)?
		for (int32 I = 0; I < WildAnchors; I++)
		{
			const FDIAnchor& A = AnchorList[FirstWild() + I];
			if (FMath::Square(A.X - Asked.X) + FMath::Square(A.Z - Asked.Z) < 0.36 && A.WildKind == int8(Asked.Kind)) return FirstWild() + I;
		}
		return No(TEXT("There's nothing solid there to go round"));
	}
	// A free one: never placed first, then the one placed longest ago with nothing round it.
	int32 Free = -1;
	for (int32 I = 0; I < WildAnchors && Free < 0; I++)
		if (AnchorList[FirstWild() + I].WildKind < 0) Free = I;
	if (Free < 0)
		for (int32 n = 0; n < WildAnchors && Free < 0; n++)
		{
			const int32 I = (WildNext + n) % WildAnchors;
			if (!AnchorInUse(FirstWild() + I)) Free = I;
		}
	if (Free < 0) return No(TEXT("Too many straps and winches out already: take one in first"));
	WildNext = (Free + 1) % WildAnchors;
	PlaceWild(Free, *Found);
	if (ADIRecoveryState* St = State())
	{
		St->Wild.SetNum(WildAnchors);
		St->Wild[Free] = *Found;
	}
	UE_LOG(LogDIRecovery, Log, TEXT("Wild anchor %d: %s at sim (%.1f, %.1f), hook at %.2f m"), Free, *WildName(*Found), Found->X, Found->Z, Found->AtY);
	return FirstWild() + Free;
}
