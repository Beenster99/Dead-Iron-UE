#include "Fix/DIFixSubsystem.h"

#include "Sim/Fix/Locker.h"

#include "Game/DISettings.h"

#include <cmath>

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixHands.h"
#include "Fix/DIMachineHands.h"
#include "Fix/DIMachineLook.h"
#include "Fix/DIMachineTest.h"
#include "Fix/DIFixTest.h"
#include "Fix/DIDrainTest.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kit/DIKitItem.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/EngineSwap.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DITeardownComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIFix, Log, All);

namespace DIFixSubsystemDetail
{
using DeadIronSim::Json;
using DeadIronSim::V3;

FString DataPath(const TCHAR* Rel) { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Rel); }

V3 V3Of(const Json* J, const V3& Fallback)
{
	if (!J || !J->IsArray() || J->Size() < 3) return Fallback;
	return V3(J->At(0), J->At(1), J->At(2));
}

void ReadWorks(const Json& K, FDIWorks& W)
{
	const Json* E = K.Get("engine");
	auto P = [&W](EDIServicePoint S) -> V3& { return W.Points[int32(S)]; };
	if (E)
	{
		P(EDIServicePoint::RadCap) = V3Of(E->Get("radiatorCap"), P(EDIServicePoint::RadCap));
		P(EDIServicePoint::OilCap) = V3Of(E->Get("oilFiller"), P(EDIServicePoint::OilCap));
		P(EDIServicePoint::Dipstick) = V3Of(E->Get("dipstick"), P(EDIServicePoint::Dipstick));
		P(EDIServicePoint::Primer) = V3Of(E->Get("primer"), P(EDIServicePoint::Primer));
		P(EDIServicePoint::StopLever) = V3Of(E->Get("stop"), P(EDIServicePoint::StopLever));
		P(EDIServicePoint::BleedScrew) = V3Of(E->Get("bleedScrew"), P(EDIServicePoint::BleedScrew));
		P(EDIServicePoint::Injectors) = V3Of(E->Get("injectors"), P(EDIServicePoint::Injectors));
		P(EDIServicePoint::DrainTap) = V3Of(E->Get("bowl"), P(EDIServicePoint::DrainTap));
		P(EDIServicePoint::Starter) = V3Of(E->Get("starter"), P(EDIServicePoint::Starter));
	}
	P(EDIServicePoint::FuelCap) = V3Of(K.Get("filler"), P(EDIServicePoint::FuelCap));
	if (const Json* L = K.Get("locker"))
	{
		W.LockerMin = V3(L->Num("x0"), L->Num("y0"), L->Num("z0"));
		W.LockerMax = V3(L->Num("x1"), L->Num("y1"), L->Num("z1"));
		const V3 Mid = (W.LockerMin + W.LockerMax) * 0.5;
		// The lid on its outboard face, the terminals inside, a hand's breadth under its top.
		const double Out = std::fabs(W.LockerMax.x) > std::fabs(W.LockerMin.x) ? W.LockerMax.x : W.LockerMin.x;
		P(EDIServicePoint::Locker) = V3(Out, W.LockerMax.y - L->Num("lid", 0.14) * 0.5, Mid.z);
		// (Her free battery posts, as Fix/UDIBatteryLocker draws them: Sim/Fix/Locker.)
		P(EDIServicePoint::Terminals) = DeadIronFix::LayoutOf(W.LockerMin, W.LockerMax).Terminals;
	}
	W.Exhaust = V3Of(K.Get("exhaust"), W.Exhaust);
	{
		const V3 O = V3Of(K.Get("exhaustOut"), W.ExhaustOut);
		const double L = O.Length();
		if (L > 1e-6) W.ExhaustOut = O * (1.0 / L);
	}
	if (const Json* B = K.Get("winchBox"))
		if (B->IsObject())
		{
			W.WinchBox = V3Of(B->Get("at"), W.WinchBox);
			W.WinchFace = DeadIronFix::BoxFaceOf(B->Str("face").c_str());
		}
	if (const Json* D = K.Get("dash"))
	{
		const char* Names[5] = {"oil", "water", "volts", "fuel", "rev"};
		for (int32 i = 0; i < 5; i++) W.Dials[i] = V3Of(D->Get(Names[i]), W.Dials[i]);
		W.DialRadius = D->Num("radius", W.DialRadius);
		W.RevRadius = D->Num("revRadius", W.RevRadius);
		W.DashTilt = D->Num("tilt", W.DashTilt);
	}
}

UDIFixComponent* NearestFix(UWorld* World, const FVector& At)
{
	UDIFixSubsystem* S = UDIFixSubsystem::Get(World);
	UDIFixComponent* Best = nullptr;
	double BestD = 1e18;
	if (S)
		for (const TWeakObjectPtr<UDIFixComponent>& W : S->All())
			if (UDIFixComponent* C = W.Get())
			{
				const double D = FVector::DistSquared(C->GetOwner()->GetActorLocation(), At);
				if (D < BestD)
				{
					BestD = D;
					Best = C;
				}
			}
	return Best;
}

APawn* HostPawn(UWorld* World)
{
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	return PC ? PC->GetPawn() : nullptr;
}

FAutoConsoleCommandWithWorldAndArgs FaultCommand(TEXT("DI.Fault"),
	TEXT("DI.Fault <condition>: deals the nearest truck that condition afresh (batteries, fuel, stop, healthy, or any of Sim/Fix/Faults.h). Host only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 1) return;
		const APawn* P = HostPawn(World);
		if (UDIFixComponent* C = NearestFix(World, P ? P->GetActorLocation() : FVector::ZeroVector))
			{ UE_LOG(LogDIFix, Display, TEXT("[DeadIron] %s"), *C->HostDeal(Args[0])); }
	}));

FAutoConsoleCommandWithWorldAndArgs FaultsCommand(TEXT("DI.Faults"), TEXT("DI.Faults: logs what is wrong with every truck (the game never says). Host only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) {
		if (!World || World->GetNetMode() == NM_Client) return;
		if (UDIFixSubsystem* S = UDIFixSubsystem::Get(World))
			for (const TWeakObjectPtr<UDIFixComponent>& W : S->All())
				if (UDIFixComponent* C = W.Get()) { UE_LOG(LogDIFix, Display, TEXT("[DeadIron] %s: %s"), *C->GetOwner()->GetName(), *C->HostFaultsText()); }
	}));

FAutoConsoleCommandWithWorldAndArgs BenchCommand(TEXT("DI.Bench"), TEXT("DI.Bench: lays out another set of the bench's things in front of you. Host only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) {
		if (!World || World->GetNetMode() == NM_Client) return;
		const APawn* P = HostPawn(World);
		UDIFixSubsystem* S = UDIFixSubsystem::Get(World);
		if (!P || !S) return;
		const FRotator Yaw(0.f, P->GetActorRotation().Yaw, 0.f);
		S->LayBench(P->GetActorLocation() + Yaw.Vector() * 200.f, Yaw.Yaw + 90.f);
	}));
} // namespace DIFixSubsystemDetail

UDIFixSubsystem* UDIFixSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIFixSubsystem>() : nullptr;
}

bool UDIFixSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIFixSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIFixSubsystem, STATGROUP_Tickables); }

void UDIFixSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	int32 Seed = 0;
	if (!FParse::Value(FCommandLine::Get(), TEXT("DISeed="), Seed)) Seed = int32(FDateTime::Now().GetTicks() & 0x7fffffff);
	Stream.Initialize(Seed);
	FParse::Value(FCommandLine::Get(), TEXT("DIFault="), NextCondition);
	// A truck stood without a condition asked for is sound. The condition a player's truck is found in
	// is picked when she is ordered (the parts book's order sheet, UDIShedSubsystem::HostOrderIn); the old
	// Settings > Gameplay > How she's found is gone (the person, 2026-11-30). The fix test deals its own.
	if (NextCondition.IsEmpty()) NextCondition = TEXT("healthy");
	if (InWorld.GetNetMode() == NM_Client) return;
	ADIFixTest::StartIfAsked(&InWorld);
	ADIDrainTest::StartIfAsked(&InWorld);
	ADIMachineTest::StartIfAsked(&InWorld);
	// The bench's things go in the shed, at its supplies spot, when it has one (a lonely shed: nothing out
	// in the yard; Docs/Shed.md). Laid from Tick once the floor there is loaded.
	// In a game nothing is laid at all (the person, 2026-11-29: the shed starts empty; the booster, charged
	// batteries, diesel, water and oil are bought from the parts book, Docs/Shop.md). A hands-off test run
	// still gets them, as its checks expect.
	static const FName SuppliesTag(TEXT("DIShedSupplies"));
	if (FDISettings::AppliesThisRun()) bBenchLaid = true;
	else
		for (TActorIterator<AActor> It(&InWorld); It; ++It)
			if (It->ActorHasTag(SuppliesTag))
			{
				SuppliesSpot = *It;
				bBenchLaid = true;
				break;
			}
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<AActor> It(&InWorld); It; ++It) Arrived.Add(*It);
}

void UDIFixSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

double UDIFixSubsystem::Random() { return Stream.FRand(); }

const FDIKindFix* UDIFixSubsystem::For(const ADITruck* Truck)
{
	if (!Truck || !Truck->Sim()) return nullptr;
	// (A converted truck, another engine in her bay: her kind with that engine, Docs/DieselConversion.md.)
	const UDITeardownComponent* TD = Truck->FindComponentByClass<UDITeardownComponent>();
	const FName Engine = TD ? TD->EngineOn() : NAME_None;
	const FName Key = Engine.IsNone() ? Truck->Kind : FName(*FString::Printf(TEXT("%s+%s"), *Truck->Kind.ToString(), *Engine.ToString()));
	if (TUniquePtr<FDIKindFix>* Have = Kinds.Find(Key)) return (*Have)->bLoaded ? Have->Get() : nullptr;
	TUniquePtr<FDIKindFix>& K = Kinds.Add(Key, MakeUnique<FDIKindFix>());
	const FString Kind = Truck->Kind.ToString();
	const FString KindPath = DIFixSubsystemDetail::DataPath(*FString::Printf(TEXT("Data/Sim/Vehicles/%s.json"), *Kind));
	const FString ToolsPath = DIFixSubsystemDetail::DataPath(TEXT("Data/Fix/fix.json"));
	const DeadIronSim::TruckSim* Ranger = nullptr;
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this)) Ranger = Trucks->SimOf(TEXT("ranger"));
	std::string Err;
	if (Engine.IsNone())
	{
		// Spec.Truck must outlive this truck: the cache serves every later truck of her kind, and 0.7.0 build 13
		// crashed in HasSlot once the first truck of a kind was gone. Keep the kind's own copy of her spec.
		K->EngineSpec = Truck->Sim()->Spec();
		K->bLoaded = DeadIronFix::FixSpec::LoadFiles(TCHAR_TO_UTF8(*KindPath), TCHAR_TO_UTF8(*ToolsPath), K->EngineSpec, K->Spec,
			Ranger ? &Ranger->Spec() : nullptr, &Err);
	}
	else
	{
		DeadIronSim::Json KJ, Tl;
		K->bLoaded = DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*KindPath), KJ, &Err) && DeadIronSim::WithEngine(KJ, TCHAR_TO_UTF8(*Engine.ToString()), &Err) &&
			K->EngineSpec.FromJson(KJ, &Err);
		const bool bTools = DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*ToolsPath), Tl, nullptr);
		K->bLoaded = K->bLoaded && K->Spec.FromJson(KJ, bTools ? &Tl : nullptr, K->EngineSpec, Ranger ? &Ranger->Spec() : nullptr, &Err);
	}
	if (!K->bLoaded) { UE_LOG(LogDIFix, Error, TEXT("Can't read %s: %s"), *KindPath, UTF8_TO_TCHAR(Err.c_str())); }
	// Her worked places (the Ranger's for a kind that has none listed).
	DeadIronSim::Json Works;
	const FString WorksPath = DIFixSubsystemDetail::DataPath(TEXT("Data/Fix/works.json"));
	if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*WorksPath), Works, &Err))
	{
		const DeadIronSim::Json* Own = Works.Get(TCHAR_TO_UTF8(*Kind));
		if (!Own) Own = Works.Get("ranger");
		if (Own) DIFixSubsystemDetail::ReadWorks(*Own, K->Works);
	}
	else { UE_LOG(LogDIFix, Error, TEXT("Can't read %s: %s"), *WorksPath, UTF8_TO_TCHAR(Err.c_str())); }
	// Her sump plug's hole and her radiator's drain tap (Tools/vehicles/drains.py; Docs/Fix.md "Oil changes and coolant flushes").
	DeadIronSim::Json Drains;
	const FString DrainsPath = DIFixSubsystemDetail::DataPath(TEXT("Data/Fix/drains.json"));
	if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*DrainsPath), Drains, &Err))
	{
		if (const DeadIronSim::Json* Own = Drains.Get(TCHAR_TO_UTF8(*Kind)))
		{
			FDIWorks& W = K->Works;
			if (const DeadIronSim::Json* P = Own->Get("sumpPlug"))
			{
				W.SumpOut = DIFixSubsystemDetail::V3Of(P, W.SumpOut);
				W.bSump = true;
			}
			if (const DeadIronSim::Json* P = Own->Get("radiatorTap"))
			{
				W.Points[int32(EDIServicePoint::RadTap)] = DIFixSubsystemDetail::V3Of(P, W.Points[int32(EDIServicePoint::RadTap)]);
				W.bRadTap = true;
			}
		}
	}
	else { UE_LOG(LogDIFix, Error, TEXT("Can't read %s: %s"), *DrainsPath, UTF8_TO_TCHAR(Err.c_str())); }
	// Where her open filler necks stand, clear of her own filler's top (Tools/fix/measure_filler_necks.py; the
	// person, 0.9.0: "I can still see the flat plate in both caps").
	DeadIronSim::Json Necks;
	const FString NecksPath = DIFixSubsystemDetail::DataPath(TEXT("Data/Fix/filler_necks.json"));
	if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*NecksPath), Necks, &Err))
	{
		if (const DeadIronSim::Json* Own = Necks.Get(TCHAR_TO_UTF8(*Kind)))
			for (int32 i = 0; i < 2; ++i)
				if (const DeadIronSim::Json* N = Own->Get(i == 0 ? "radiatorCap" : "oilFiller"))
				{
					FDIWorks& W = K->Works;
					const DeadIronSim::V3 Up = DIFixSubsystemDetail::V3Of(N->Get("up"), W.NeckUp[i]);
					const double L = FMath::Sqrt(Up.x * Up.x + Up.y * Up.y + Up.z * Up.z);
					if (L > 0.5 && Up.y > 0.2) W.NeckUp[i] = Up * (1.0 / L);
					W.NeckFloor[i] = FMath::Clamp(N->Num("floor", W.NeckFloor[i]), 0.0, 6.0);
				}
	}
	else { UE_LOG(LogDIFix, Error, TEXT("Can't read %s: %s"), *NecksPath, UTF8_TO_TCHAR(Err.c_str())); }
	return K->bLoaded ? K.Get() : nullptr;
}

void UDIFixSubsystem::Tick(float DeltaTime)
{
	if (AActor* Spot = SuppliesSpot.Get())
	{
		// (Waits for the floor under the spot: World Partition may still be loading it. After 20 s, laid anyway.)
		SuppliesWait += DeltaTime;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIShedSupplies), false);
		const FVector At = Spot->GetActorLocation();
		if (SuppliesWait > 20.0 || GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 150), At - FVector(0, 0, 300), ECC_WorldStatic, Q))
		{
			SuppliesSpot.Reset();
			LayBench(At, float(Spot->GetActorRotation().Yaw));
			UE_LOG(LogDIFix, Log, TEXT("[DeadIron] fix: the bench's things laid at the shed's supplies spot %s"), *At.ToString());
		}
	}
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
		if (A.IsValid()) FitOut(A.Get());
}

void UDIFixSubsystem::HostFitOutAs(AActor* A, const FString& Condition)
{
	const FString Was = NextCondition;
	NextCondition = Condition;
	FitOut(A);
	NextCondition = Was;
}

void UDIFixSubsystem::FitOut(AActor* A)
{
	if (ADITruck* T = Cast<ADITruck>(A))
	{
		// (D5) Her special machines' faults as they show, trailers' too (Fix/DIMachineLook).
		if (!T->FindComponentByClass<UDIMachineLook>())
		{
			UDIMachineLook* ML = NewObject<UDIMachineLook>(T, TEXT("Machines"));
			T->AddInstanceComponent(ML);
			ML->RegisterComponent();
		}
		// (A trailer has nothing to fix: no engine, no batteries. Trailer/.)
		if (T->FindComponentByClass<UDIFixComponent>() || T->IsTrailer()) return;
		UDIFixComponent* C = NewObject<UDIFixComponent>(T, TEXT("Fix"));
		C->Condition = NextCondition;
		T->AddInstanceComponent(C);
		C->RegisterComponent();
		if (!bBenchLaid)
		{
			// The bench's things by the first truck (when the shed has no supplies spot): on her right, a few metres off, in a row along her.
			bBenchLaid = true;
			const FRotator Yaw(0.f, T->GetActorRotation().Yaw, 0.f);
			// (Her nose is her actor's -Y, her right its +X: Vehicle/DITruckFrame.h.)
			const FVector Right = Yaw.RotateVector(FVector(1.f, 0.f, 0.f));
			LayBench(T->GetActorLocation() + Right * 420.f, Yaw.Yaw);
		}
	}
	else if (ADICharacter* P = Cast<ADICharacter>(A))
	{
		if (!P->FindComponentByClass<UDIMachineHands>())
		{
			// (D5) Hands at a special machine's places (Fix/DIMachineHands).
			UDIMachineHands* MH = NewObject<UDIMachineHands>(P, TEXT("MachineHands"));
			P->AddInstanceComponent(MH);
			MH->RegisterComponent();
		}
		if (P->FindComponentByClass<UDIFixHands>()) return;
		UDIFixHands* H = NewObject<UDIFixHands>(P, TEXT("FixHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

void UDIFixSubsystem::LayBench(const FVector& At, float Yaw)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	static const TCHAR* Things[] = {TEXT("booster"), TEXT("batteries"), TEXT("jerry"), TEXT("jerry"), TEXT("water"), TEXT("engineOil")};
	const FRotator R(0.f, Yaw, 0.f);
	const FVector Along = R.RotateVector(FVector(0.f, 1.f, 0.f));
	for (int32 i = 0; i < UE_ARRAY_COUNT(Things); i++)
	{
		FVector P = At + Along * ((i - 2.5f) * 75.f);
		// On the ground under the place (things settle by physics from a hand's height).
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBench), false);
		if (W->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 300), P - FVector(0, 0, 2000), ECC_WorldStatic, Q)) P = Hit.ImpactPoint + FVector(0, 0, 40);
		ADIKitItem::SpawnKind(W, FName(Things[i]), FTransform(R, P));
	}
}

void UDIFixSubsystem::Register(UDIFixComponent* C) { Fixes.AddUnique(C); }
void UDIFixSubsystem::Unregister(UDIFixComponent* C) { Fixes.Remove(C); }
