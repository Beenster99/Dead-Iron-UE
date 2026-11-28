#include "Vehicle/DITruckSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Vehicle/DITruck.h"

DEFINE_LOG_CATEGORY_STATIC(LogDITruck, Log, All);

namespace DITruckSubsystemDetail
{
// After a long hitch the host catches up at most this many ticks in one frame (then lets the rest go),
// so a slow frame never snowballs.
constexpr int32 MostTicksAFrame = 8;

FString DataDir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sim/Vehicles")); }

FAutoConsoleCommandWithWorldAndArgs SpawnTruckCommand(TEXT("DI.SpawnTruck"),
	TEXT("DI.SpawnTruck [kind]: stands a truck (ranger by default) 8 m in front of you. Host only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (!World || World->GetNetMode() == NM_Client) return;
		UDITruckSubsystem* Trucks = World->GetSubsystem<UDITruckSubsystem>();
		APlayerController* PC = World->GetFirstPlayerController();
		const APawn* P = PC ? PC->GetPawn() : nullptr;
		if (!Trucks || !P) return;
		const FRotator Yaw(0.f, P->GetActorRotation().Yaw, 0.f);
		const FVector At = P->GetActorLocation() + Yaw.Vector() * 800.f;
		// (Side on to you, so you walk up to her door.)
		Trucks->Spawn(Args.Num() > 0 ? FName(*Args[0]) : FName(TEXT("ranger")), At, Yaw.Yaw + 90.f);
	}));
} // namespace DITruckSubsystemDetail
using namespace DITruckSubsystemDetail;

UDITruckSubsystem* UDITruckSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDITruckSubsystem>() : nullptr;
}

bool UDITruckSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDITruckSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Trace.SetWorld(GetWorld());
	std::string Err;
	const FString Path = DataDir() / TEXT("_world.json");
	bWorldLoaded = DeadIronSim::SimWorld::LoadFile(TCHAR_TO_UTF8(*Path), Tuning, &Err);
	if (!bWorldLoaded) UE_LOG(LogDITruck, Error, TEXT("The truck sim's world numbers did not load from %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str()));
}

void UDITruckSubsystem::Deinitialize()
{
	Trucks.Reset();
	Kinds.Reset();
	Dig = nullptr;
	Super::Deinitialize();
}

void UDITruckSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Trace.SetWorld(&InWorld);
	if (InWorld.GetNetMode() == NM_Client) return;
	// Until the first map places its own: a level with none gets a Ranger beside the first player start.
	if (TActorIterator<ADITruck>(&InWorld)) return;
	TActorIterator<APlayerStart> Start(&InWorld);
	if (!Start) return;
	const FRotator Yaw(0.f, Start->GetActorRotation().Yaw, 0.f);
	Spawn(TEXT("ranger"), Start->GetActorLocation() + Yaw.Vector() * 1000.f + FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y) * 300.f, Yaw.Yaw + 90.f);
}

const DeadIronSim::TruckSim* UDITruckSubsystem::SimOf(FName Kind)
{
	if (const TUniquePtr<FKind>* Have = Kinds.Find(Kind)) return (*Have)->Sim.Get();
	if (!bWorldLoaded || Missing.Contains(Kind)) return nullptr;
	TUniquePtr<FKind> K = MakeUnique<FKind>();
	std::string Err;
	const FString Path = DataDir() / (Kind.ToString() + TEXT(".json"));
	if (!DeadIronSim::VehicleSpec::LoadFile(TCHAR_TO_UTF8(*Path), K->Spec, &Err))
	{
		UE_LOG(LogDITruck, Error, TEXT("Truck kind %s did not load from %s: %s"), *Kind.ToString(), *Path, UTF8_TO_TCHAR(Err.c_str()));
		Missing.Add(Kind);
		return nullptr;
	}
	if (K->Spec.Tracked || K->Spec.Trailer)
	{
		UE_LOG(LogDITruck, Warning, TEXT("Truck kind %s is tracked or a trailer: not ported to the sim yet."), *Kind.ToString());
		Missing.Add(Kind);
		return nullptr;
	}
	// (The kind's tuning and the world's numbers are kept here for as long as her sim is.)
	K->Sim = MakeUnique<DeadIronSim::TruckSim>(K->Spec, Tuning);
	const DeadIronSim::TruckSim* S = K->Sim.Get();
	Kinds.Add(Kind, MoveTemp(K));
	return S;
}

void UDITruckSubsystem::Register(ADITruck* Truck)
{
	Trucks.AddUnique(Truck);
}

void UDITruckSubsystem::Unregister(ADITruck* Truck)
{
	// (Removed in place: the others keep their order, so the stepping order stays the same.)
	Trucks.Remove(Truck);
}

ADITruck* UDITruckSubsystem::Spawn(FName Kind, const FVector& At, float Yaw)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || !SimOf(Kind)) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.bDeferConstruction = true;
	ADITruck* T = W->SpawnActor<ADITruck>(ADITruck::StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), At), P);
	if (!T) return nullptr;
	T->Kind = Kind;
	T->FinishSpawning(FTransform(FRotator(0.f, Yaw, 0.f), At));
	return T;
}

TStatId UDITruckSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDITruckSubsystem, STATGROUP_Tickables);
}

void UDITruckSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || W->IsPaused()) return;
	const double Dt = 1.0 / TickRate();
	Accum += FMath::Min(double(DeltaTime), 0.25);
	int32 N = 0;
	while (Accum >= Dt && N < MostTicksAFrame)
	{
		StepAll();
		Accum -= Dt;
		N++;
	}
	if (N == MostTicksAFrame) Accum = FMath::Min(Accum, Dt);
	// Each drawn between her last two ticks, by how far into the next one this frame is.
	const float Alpha = float(Accum / Dt);
	for (ADITruck* T : Trucks)
		if (IsValid(T)) T->ShowHost(Alpha);
}

void UDITruckSubsystem::StepAll()
{
	TickCount++;
	const int32 N = Substeps();
	const double Dt = 1.0 / (double(TickRate()) * N);
	for (ADITruck* T : Trucks)
		if (IsValid(T)) T->BeginSimTick();
	// Dead Iron's Simulation.step: each truck in turn takes her four small steps, meeting the others
	// as they stand just then (those before her in the list have taken this tick's already).
	for (ADITruck* T : Trucks)
	{
		DeadIronSim::TruckState* S = IsValid(T) ? T->SimState() : nullptr;
		const DeadIronSim::TruckSim* Sim = S ? T->Sim() : nullptr;
		if (!Sim) continue;
		Others.clear();
		for (ADITruck* O : Trucks)
			if (O != T && IsValid(O) && O->SimState() && O->Sim()) O->Sim()->AsPosts(*O->SimState(), Others);
		Trace.SetAround(S->Pos.y);
		for (int32 k = 0; k < N; k++) Sim->Step(*S, Dt, Trace, Dig, Others.empty() ? nullptr : &Others);
	}
	for (ADITruck* T : Trucks)
		if (IsValid(T)) T->EndSimTick(int32(TickCount));
}
