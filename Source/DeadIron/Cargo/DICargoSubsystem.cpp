#include "Cargo/DICargoSubsystem.h"

#include "Cargo/DICargoHands.h"
#include "Cargo/DIStrapHands.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DITruck.h"

UDICargoSubsystem* UDICargoSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDICargoSubsystem>() : nullptr;
}

bool UDICargoSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDICargoSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDICargoSubsystem, STATGROUP_Tickables); }

void UDICargoSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// (Every machine: the components replicate their parts, but each machine makes its own.)
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<AActor> It(&InWorld); It; ++It) Arrived.Add(*It);
}

void UDICargoSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

const UDICargoSubsystem::FKindFloor& UDICargoSubsystem::Kind(FName K)
{
	if (const FKindFloor* Have = Floors.Find(K)) return *Have;
	FKindFloor& Out = Floors.Add(K);
	if (!bTuned)
	{
		bTuned = true;
		std::string Err;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Cargo/cargo.json"));
		if (!Tu.LoadFile(TCHAR_TO_UTF8(*Path), &Err)) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] cargo: %s (the packing's own numbers used)"), UTF8_TO_TCHAR(Err.c_str())); }
	}
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / FString::Printf(TEXT("Data/Sim/Vehicles/%s.json"), *K.ToString()));
	DeadIronSim::Json J;
	std::string Err;
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err)) return Out;
	// Her roof, if things go on it (Gear/DILoadSpace).
	if (const DeadIronSim::Json* R = J.Get("roofLoad"); R && R->IsObject())
	{
		Out.Roof.X = R->Num("x");
		if (const DeadIronSim::Json* Z = R->Get("z"); Z && Z->IsArray())
		{
			Out.Roof.Z0 = Z->At(0);
			Out.Roof.Z1 = Z->At(1);
		}
		Out.Roof.Y = R->Num("y");
		Out.Roof.Word = UTF8_TO_TCHAR(R->Str("word", "her roof").c_str());
		Out.bRoof = Out.Roof.X > 0 && Out.Roof.Z1 > Out.Roof.Z0;
	}
	// Her locker bays (Gear/DILoadSpace: each a space while its door is open).
	if (const DeadIronSim::Json* Ls = J.Get("lockers"); Ls && Ls->IsArray())
		for (const DeadIronSim::Json& B : Ls->A)
		{
			const DeadIronSim::Json* X = B.Get("x");
			const DeadIronSim::Json* Z = B.Get("z");
			const std::string Door = B.Str("door", "");
			if (!X || !Z || !X->IsArray() || !Z->IsArray() || Door.empty()) continue;
			FDILocker K;
			K.Door = FName(UTF8_TO_TCHAR(Door.c_str()));
			K.X0 = X->At(0);
			K.X1 = X->At(1);
			K.Z0 = Z->At(0);
			K.Z1 = Z->At(1);
			K.Y = B.Num("y");
			K.Word = UTF8_TO_TCHAR(B.Str("word", "the locker").c_str());
			Out.Lockers.Add(K);
		}
	const DeadIronSim::Json* L = J.Get("loadFloor");
	if (!L || !L->IsObject()) return Out;
	DeadIronCargo::Floor& F = Out.Floor.F;
	F.X = L->Num("x");
	if (const DeadIronSim::Json* Z = L->Get("z"); Z && Z->IsArray())
	{
		F.Z0 = Z->At(0);
		F.Z1 = Z->At(1);
	}
	F.Y = L->Num("y");
	F.Top = L->Num("top");
	if (const DeadIronSim::Json* Fx = L->Get("fixed"); Fx && Fx->IsArray())
		for (const DeadIronSim::Json& R : Fx->A)
		{
			const DeadIronSim::Json* X = R.Get("x");
			const DeadIronSim::Json* Z = R.Get("z");
			if (X && Z) Out.Floor.Fixed.push_back({X->At(0), X->At(1), Z->At(0), Z->At(1)});
		}
	Out.Word = UTF8_TO_TCHAR(L->Str("word", "her bed").c_str());
	Out.bHas = F.X > 0 && F.Z1 > F.Z0;
	return Out;
}

const FDICargoFloor* UDICargoSubsystem::FloorOf(FName K)
{
	const FKindFloor& F = Kind(K);
	return F.bHas ? &F.Floor : nullptr;
}

FString UDICargoSubsystem::WordOf(FName K) { return Kind(K).Word; }

const TArray<FDILocker>& UDICargoSubsystem::LockersOf(FName K) { return Kind(K).Lockers; }

const FDIRoofLoad* UDICargoSubsystem::RoofOf(FName K)
{
	const FKindFloor& F = Kind(K);
	return F.bRoof ? &F.Roof : nullptr;
}

void UDICargoSubsystem::Tick(float)
{
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
		if (A.IsValid()) FitOut(A.Get());
}

void UDICargoSubsystem::FitOut(AActor* A)
{
	if (ADITruck* T = Cast<ADITruck>(A))
	{
		if (!T->Sim() || UDICargoComponent::Of(T) || !FloorOf(T->Kind)) return;
		UDICargoComponent* C = NewObject<UDICargoComponent>(T, TEXT("Cargo"));
		T->AddInstanceComponent(C);
		C->RegisterComponent();
	}
	else if (ADICharacter* P = Cast<ADICharacter>(A))
	{
		if (P->FindComponentByClass<UDICargoHands>()) return;
		UDICargoHands* H = NewObject<UDICargoHands>(P, TEXT("CargoHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
		// (Ratchet straps: Cargo/DIStrapHands.)
		UDIStrapHands* S = NewObject<UDIStrapHands>(P, TEXT("StrapHands"));
		P->AddInstanceComponent(S);
		S->RegisterComponent();
	}
}
