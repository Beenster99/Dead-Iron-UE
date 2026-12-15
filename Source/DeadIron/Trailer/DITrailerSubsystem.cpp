#include "Trailer/DITrailerSubsystem.h"
#include "Haul/DIHaulSubsystem.h"
#include "Loop/DICommissionSubsystem.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/Hitch.h"
#include "Sim/Vehicle/SimJson.h"
#include "Trailer/DITrailerComponent.h"
#include "Trailer/DITrailerHands.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

namespace DITrailerSubsystemDetail
{
// The truck the host's player drives, or the one they look at within 12 m, or null.
ADITruck* HostsTruck(UWorld* World)
{
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* P = PC ? PC->GetPawn() : nullptr;
	if (ADITruck* T = Cast<ADITruck>(P)) return T->IsTrailer() ? nullptr : T;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(World);
	if (!P || !Trucks) return nullptr;
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	ADITruck* Best = nullptr;
	double BestD = 1200.0;
	for (ADITruck* T : Trucks->All())
	{
		if (!IsValid(T) || T->IsTrailer()) continue;
		const FVector To = T->GetActorLocation() - Eye;
		const double D = To.Size();
		if (D < BestD && FVector::DotProduct(To.GetSafeNormal(), Rot.Vector()) > 0.7)
		{
			BestD = D;
			Best = T;
		}
	}
	return Best;
}

FAutoConsoleCommandWithWorldAndArgs SpawnTrailerCommand(TEXT("DI.SpawnTrailer"),
	TEXT("DI.SpawnTrailer [kind]: stands a trailer (boxtrailer) behind the truck you drive or look at, or 8 m in front of you. Host only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (!World || World->GetNetMode() == NM_Client) return;
		const FName Kind = Args.Num() > 0 ? FName(*Args[0]) : FName(TEXT("boxtrailer"));
		UDITrailerSubsystem* S = UDITrailerSubsystem::Get(World);
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(World);
		if (!S || !Trucks) return;
		if (ADITruck* T = HostsTruck(World))
		{
			if (!S->StandBehind(T, Kind)) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] No room for a %s behind %s."), *Kind.ToString(), *T->GetName()); }
			return;
		}
		APlayerController* PC = World->GetFirstPlayerController();
		const APawn* P = PC ? PC->GetPawn() : nullptr;
		if (!P) return;
		const FRotator Yaw(0.f, P->GetActorRotation().Yaw, 0.f);
		if (!Trucks->Spawn(Kind, P->GetActorLocation() + Yaw.Vector() * 800.f, Yaw.Yaw + 90.f))
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] Can't stand a %s there."), *Kind.ToString()); }
	}));
} // namespace DITrailerSubsystemDetail

UDITrailerSubsystem* UDITrailerSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDITrailerSubsystem>() : nullptr;
}

bool UDITrailerSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDITrailerSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDITrailerSubsystem, STATGROUP_Tickables); }

void UDITrailerSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client) return;
	// (No box trailer stood behind the first truck any more: the yard starts empty, a lonely shed, and the
	// trailer is ordered at the shed's noticeboard, Shed/DIShedSubsystem. DI.SpawnTrailer still stands one.)
	bStood = true;
	// Commissions (Loop/DICommissionSubsystem): a customer's tug arrives with a car transporter coupled, and the
	// truck they collect must be on its bed, strapped down, the bed level, before they drive off.
	UDICommissionSubsystem::StandHitched = [](ADITruck* Tow, FName Trailer) -> ADITruck* {
		UDITrailerSubsystem* TS = Tow ? UDITrailerSubsystem::Get(Tow) : nullptr;
		return TS ? TS->HostStandHitched(Tow, Trailer) : nullptr;
	};
	UDICommissionSubsystem::Lashed = [](const ADITruck* Trailer, const ADITruck* Truck, FString& Why) -> bool {
		UDIHaulSubsystem* Haul = Trailer ? UDIHaulSubsystem::Get(Trailer) : nullptr;
		if (!Haul || !Truck || Haul->CarriedOn(Truck) != Trailer) { Why = TEXT("not on the trailer's bed"); return false; }
		int32 Done = 0, Need = 0;
		Haul->StrapsOn(Truck, Done, Need);
		if (!Haul->IsLashed(Truck)) { Why = FString::Printf(TEXT("%d of %d straps on"), Done, Need); return false; }
		if (Haul->RampsOpen(Trailer) > 0.0) { Why = TEXT("the bed isn't pumped level"); return false; }
		Why.Reset();
		return true;
	};
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<AActor> It(&InWorld); It; ++It) Arrived.Add(*It);
}

void UDITrailerSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

const FDILoadFloor* UDITrailerSubsystem::FloorOf(FName Kind)
{
	if (const TOptional<FDILoadFloor>* Have = Floors.Find(Kind)) return Have->IsSet() ? &Have->GetValue() : nullptr;
	TOptional<FDILoadFloor>& F = Floors.Add(Kind);
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / FString::Printf(TEXT("Data/Sim/Vehicles/%s.json"), *Kind.ToString()));
	DeadIronSim::Json J;
	std::string Err;
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err)) return nullptr;
	const DeadIronSim::Json* L = J.Get("loadFloor");
	if (!L) return nullptr;
	FDILoadFloor Out;
	Out.X = L->Num("x", Out.X);
	if (const DeadIronSim::Json* Z = L->Get("z"); Z && Z->IsArray())
	{
		Out.Z0 = Z->At(0, Out.Z0);
		Out.Z1 = Z->At(1, Out.Z1);
	}
	Out.Y = L->Num("y", Out.Y);
	Out.Top = L->Num("top", Out.Top);
	F = Out;
	return &F.GetValue();
}

void UDITrailerSubsystem::Tick(float Dt)
{
	if (ToCouple.Num() > 0) TickCouple(Dt);
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
		if (A.IsValid()) FitOut(A.Get());
}

void UDITrailerSubsystem::FitOut(AActor* A)
{
	if (ADITruck* T = Cast<ADITruck>(A))
	{
		if (!T->Sim()) return; // (her kind isn't ported)
		if (T->IsTrailer())
		{
			if (UDITrailerComponent::Of(T)) return;
			UDITrailerComponent* C = NewObject<UDITrailerComponent>(T, TEXT("Trailer"));
			T->AddInstanceComponent(C);
			C->RegisterComponent();
		}
		else if (!bStood)
		{
			// One box trailer behind the first truck, for a car to back up to.
			bStood = true;
			StandBehind(T);
		}
	}
	else if (ADICharacter* P = Cast<ADICharacter>(A))
	{
		if (P->FindComponentByClass<UDITrailerHands>()) return;
		UDITrailerHands* H = NewObject<UDITrailerHands>(P, TEXT("TrailerHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

ADITruck* UDITrailerSubsystem::StandBehind(ADITruck* Truck, FName Kind, float Gap, bool bBehindOnly)
{
	UWorld* W = GetWorld();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!W || W->GetNetMode() == NM_Client || !Trucks || !IsValid(Truck) || !Truck->Sim()) return nullptr;
	const DeadIronSim::HitchSpec* Hook = Trucks->HitchOf(Truck->Kind);
	const DeadIronSim::HitchSpec* Mine = Trucks->HitchOf(Kind);
	if (!Hook || !Hook->HasHook || !Mine || !Mine->IsTrailer)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] No %s behind %s: %s."), *Kind.ToString(), *Truck->GetName(), !Mine || !Mine->IsTrailer ? TEXT("not a trailer kind") : TEXT("she has no tow hook"));
		return nullptr;
	}
	// Her nose the way the truck's points (the truck's nose is her actor's -Y: Vehicle/DITruckFrame.h).
	FVector Nose = Truck->GetActorQuat().RotateVector(FVector(0.f, -1.f, 0.f));
	Nose.Z = 0.f;
	if (!Nose.Normalize()) return nullptr;
	const FVector Right(-Nose.Y, Nose.X, 0.f);
	const FVector HookAt = Truck->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(Hook->Hook - Truck->Sim()->Kit().Com));
	// Her place is her design origin (between her axles), her coupling Pivot.z ahead of it: behind the
	// truck's hook if there is room (a shed's wall may be in the way), else alongside her, either side.
	const FVector Behind = FVector(HookAt.X, HookAt.Y, Truck->GetActorLocation().Z) - Nose * ((Gap - Mine->Pivot.z) * 100.0);
	const FVector Beside = FVector(Truck->GetActorLocation().X, Truck->GetActorLocation().Y, Truck->GetActorLocation().Z) + Nose * (Mine->Pivot.z * 50.0);
	const float Yaw = float(Nose.Rotation().Yaw);
	const TPair<FVector, const TCHAR*> Tries[] = {{Behind, TEXT("behind")}, {Beside + Right * 400.f, TEXT("beside")}, {Beside - Right * 400.f, TEXT("beside")}};
	ADITruck* T = nullptr;
	for (const TPair<FVector, const TCHAR*>& Try : Tries)
	{
		// (Behind: clear of all but the truck itself, whose tail her drawbar reaches over to its ball.)
		const bool bBehind = Try.Key == Behind;
		if (!bBehind && bBehindOnly) break;
		FString Blocker;
		if (!Trucks->ClearFor(Kind, Try.Key, Yaw, bBehind ? Truck : nullptr, bBehind ? &Blocker : nullptr))
		{
			if (bBehind)
			{
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] No %s behind %s: in the way, %s."), *Kind.ToString(), *Truck->GetName(), *Blocker);
			}
			continue;
		}
		T = Trucks->Spawn(Kind, Try.Key, Yaw);
		if (T)
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] A %s stands %s %s at %s."), *Kind.ToString(), Try.Value, *Truck->GetName(), *Try.Key.ToString());
			break;
		}
	}
	if (!T) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] No room for a %s behind or beside %s."), *Kind.ToString(), *Truck->GetName()); }
	return T;
}

ADITruck* UDITrailerSubsystem::HostStandHitched(ADITruck* Tug, FName Kind)
{
	// (Its coupling a hair behind the ball, inside the hitch's reach: Data/Sim/Vehicles/<kind>.json hitch.)
	// (Behind it or nowhere: stood beside, out of its towbar's reach, it never couples. 15 Dec, haul:car-hitched.)
	ADITruck* T = StandBehind(Tug, Kind, 0.05f, true);
	if (!T) return nullptr;
	FToCouple C;
	C.Trailer = T;
	C.Tug = Tug;
	ToCouple.Add(C);
	TickCouple(0.f);
	return T;
}

bool UDITrailerSubsystem::IsHitched(const ADITruck* Trailer) const
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	return Trucks && IsValid(Trailer) && Trucks->TugOf(Trailer) != nullptr;
}

void UDITrailerSubsystem::TickCouple(float Dt)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return;
	for (int32 i = ToCouple.Num() - 1; i >= 0; i--)
	{
		FToCouple& C = ToCouple[i];
		C.Left -= Dt;
		ADITruck* T = C.Trailer.Get();
		ADITruck* Tug = C.Tug.Get();
		if (!IsValid(T) || !IsValid(Tug) || Trucks->TugOf(T) == Tug)
		{
			ToCouple.RemoveAt(i);
			continue;
		}
		// (ToggleHitch couples it to the nearest ball in reach: the tug's, where it was stood.)
		if (T->SimState() && !Trucks->TugOf(T) && Trucks->ToggleHitch(T) && Trucks->TugOf(T) == Tug)
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] %s coupled to %s where it was stood."), *T->GetName(), *Tug->GetName());
			ToCouple.RemoveAt(i);
			continue;
		}
		if (C.Left <= 0.f)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] %s stood behind %s didn't couple (out of the hitch's reach?)."), *T->GetName(), *Tug->GetName());
			ToCouple.RemoveAt(i);
		}
	}
}
