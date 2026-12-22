#include "Wet/DIWetSubsystem.h"
#include "Bike/DIRideTiming.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Ground/GroundMemorySubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Sim/Ground/DigMap.h"
#include "Sim/Ground/GroundSurvey.h"
#include "Sim/Water/EstateWater.h"
#include "Sim/Wet/Puddle.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Water/DIWaterSubsystem.h"
#include "Weather/DIWeather.h"
#include "Wet/DIWetState.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIWet, Log, All);

using namespace DeadIronSim;

namespace
{
const TCHAR* CollectionPath = TEXT("/Game/Ground/MPC_Ground.MPC_Ground");

// The truck sim's game hours run at Dead Iron's 30 minute day when there is no weather to say.
constexpr double HoursPerSecond = 24.0 / 1800.0;
// How often the host works out the trucks' marks (s).
constexpr double BodyStep = 0.1;
// A tyre's width for its print (m): Dead Iron's trucks' are 0.25 .. 0.4.
constexpr double TyreWidth = 0.32;

double SimX(const FVector& P) { return P.X / 100.0; }
double SimZ(const FVector& P) { return P.Y / 100.0; }

// Her design frame (the truck sim's, Docs/VehicleSim.md "Water"): origin on her ground line, local Z her up.
FVector GroundLine(const ADITruck* Truck) { return Truck->DesignFrame().GetLocation(); }
FVector HerUp(const ADITruck* Truck) { return Truck->DesignFrame().GetRotation().GetUpVector(); }

EWaterClass ClassOfStream(const FEstateWater& W, int32 Stream)
{
	return Stream >= 0 && Stream < (int32)W.Streams.size() ? WaterClassOf(W.Streams[Stream].Kind.c_str()) : EWaterClass::Burn;
}

// For telling the ground's own wet look from the puddles' and the wet tracks' (0 hides both).
TAutoConsoleVariable<int32> CVarWetLook(TEXT("di.WetLook"), 1,
	TEXT("1: puddles in the ruts and wet tyre tracks drawn; 0: neither (to compare in a screenshot)"));

// The water's state for the console: di.Fords, di.Spate.
FAutoConsoleCommandWithWorld FordsCommand(TEXT("di.Fords"), TEXT("Each ford's water and danger for a light truck now (Docs/Wet.md)"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) {
		if (UDIWetSubsystem* S = UDIWetSubsystem::Get(World))
		{
			UE_LOG(LogDIWet, Display, TEXT("burns %.2f, river %.2f of full spate; ruts %.0f%% full"), S->Flood01(EWaterClass::Burn),
				S->Flood01(EWaterClass::River), S->PuddleFill() * 100.0);
			UE_LOG(LogDIWet, Display, TEXT("%s"), *S->FordReport());
		}
	}));

FAutoConsoleCommandWithWorldAndArgs SpateCommand(TEXT("di.Spate"),
	TEXT("Host: put the burns and the river in spate now: di.Spate <burn 0..1> [river 0..1] (they fall back with the weather)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		UDIWetSubsystem* S = UDIWetSubsystem::Get(World);
		if (!S || Args.Num() < 1 || (World && World->GetNetMode() == NM_Client)) return;
		const double B = FMath::Clamp(FCString::Atod(*Args[0]), 0.0, 0.999);
		const double R = Args.Num() > 1 ? FMath::Clamp(FCString::Atod(*Args[1]), 0.0, 0.999) : B;
		// Fills each class's stores to the steady state that holds that rise.
		const FSpateConfig& C = SpateConfig();
		const double Want[2] = {B, R};
		for (int32 K = 0; K < 2; ++K)
		{
			const FSpateClass& P = C.Classes[K];
			const double Q = -FMath::Loge(1.0 - Want[K]) * P.Ease / 1.1;   // RiseMetres' inverse
			for (double& V : S->Spate().Store[K]) V = Q * P.Lag;
		}
	}));
} // namespace

UDIWetSubsystem* UDIWetSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDIWetSubsystem>() : nullptr;
}

bool UDIWetSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDIWetSubsystem::Deinitialize()
{
	if (WaterTask.IsValid()) WaterTask.Wait();
	Water.Reset();
	WetTracks.Reset();
	Hosted.Empty();
	Drawn.Empty();
	Super::Deinitialize();
}

TStatId UDIWetSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWetSubsystem, STATGROUP_Tickables);
}

bool UDIWetSubsystem::IsHost() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() != NM_Client;
}

double UDIWetSubsystem::ClockHour() const
{
	if (const ADIWeather* Wx = ADIWeather::Get(this)) return Wx->ClockHour();
	const UWorld* World = GetWorld();
	return World ? FMath::Fmod(10.0 + World->GetTimeSeconds() * HoursPerSecond, 24.0) : 10.0;
}

double UDIWetSubsystem::DryRate() const
{
	const ADIWeather* Wx = ADIWeather::Get(this);
	if (!Wx) return 1.0;
	const auto& Sky = Wx->GetSkyWeather();
	const FWeatherNow N = Wx->GetNow();
	// Wind and sun dry things; fog, cold and a soaked world don't (1 on an ordinary breezy day).
	const double Wind = 0.55 + 0.45 * FMath::Clamp(Sky.Wind / 5.5, 0.0, 2.5);
	const double Sun = 0.6 + 0.5 * FMath::Clamp((double)Wx->GetDayLight(), 0.0, 1.0);
	const double Air = FMath::Clamp(0.6 + Sky.Air / 35.0, 0.4, 1.6);
	return FMath::Clamp(Wind * Sun * Air * (1.0 - 0.6 * N.Fog) * (1.0 - 0.5 * N.Rain), 0.15, 3.0);
}

double UDIWetSubsystem::WaterAt(const FVector& Foot, FVector2D* Current, double* Clean) const
{
	if (Clean) *Clean = 0.0;
	const double X = SimX(Foot), Z = SimZ(Foot);
	double Deep = PuddleDepth(X, Z);
	if (const IWater* W = UDIWaterSubsystem::WaterOf(this))
	{
		WaterHere H;
		if (W->At(X, Z, H))
		{
			// The water over where the tyre meets the ground (in a rut that is below the survey).
			const double Over = H.Surface - Foot.Z / 100.0;
			// (A burn, a loch or the sea: clean water, which washes. A rut's puddle is muddy and doesn't.)
			if (Clean) *Clean = FMath::Max(0.0, Over);
			if (Over > Deep)
			{
				Deep = Over;
				if (Current) *Current = FVector2D(H.CurrentX, H.CurrentZ);
			}
		}
	}
	return FMath::Max(0.0, Deep);
}

bool UDIWetSubsystem::PuddleWaterAt(int32 I, int32 J, double& Depth) const
{
	if (!Water || !Water->Has(I, J)) return false;
	Depth = Water->ShownAt(I, J);
	return true;
}

void UDIWetSubsystem::PuddleStep(float Dt)
{
	// (While a step runs the water is the worker's: only what it last gave out is read, by PuddleWaterAt.)
	if (WaterTask.IsValid() && !WaterTask.IsCompleted()) return;
	UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	const ADIWeather* Wx = ADIWeather::Get(this);
	UWorld* World = GetWorld();
	if (!Ground || !Wx || !World) return;
	if (!Water) Water = MakeUnique<DeadIronSim::FPuddleWater>();
	FDigMap& Map = Ground->Map();
	// What the last step changed is drawn again (the rut picture reads it: Ground/RutPatch.cpp).
	std::vector<std::pair<int, int>> Changed;
	Water->TakeChanged(Changed);
	for (const auto& T : Changed) Map.AddRedraw(T.first, T.second);
	// The weather's time since (a skip of the clock, sleeping, counts an hour at most).
	const double Hours = Wx->GetClock().Hours;
	if (WaterHours >= 0.0) WaterGameDt += FMath::Clamp(Hours - WaterHours, 0.0, 1.0) * 3600.0;
	WaterHours = Hours;
	WaterClock += Dt;
	if (WaterClock < 0.25) return;
	WaterClock = 0.0;
	const APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->IsLocalController()) return;
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	Water->Follow(DIGround::SimX(Eye), DIGround::SimZ(Eye), Map, Ground->Survey(), Fill);
	// (The ground's softness follows the weather: how fast it soaks water away is asked again every 10 s.)
	WaterSoakClock += 0.25;
	if (WaterSoakClock >= 10.0)
	{
		WaterSoakClock = 0.0;
		Water->Soak(Ground->Survey());
	}
	const double GameDt = WaterGameDt;
	WaterGameDt = 0.0;
	const FWeatherNow Now = Wx->GetNow();
	const double Rain = Now.Rain, Soaked = DeadIronSim::Puddle::Soaked(Now.Open);
	DeadIronSim::FPuddleWater* W = Water.Get();
	// (4 passes a quarter second: the water runs about 2 m a second along a rut.)
	WaterTask = UE::Tasks::Launch(UE_SOURCE_LOCATION, [W, GameDt, Rain, Soaked]() { W->Step(GameDt, Rain, 4, Soaked); });
}

double UDIWetSubsystem::PuddleDepth(double X, double Z) const
{
	const UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	if (!Ground) return 0.0;
	const FDigMap& Map = const_cast<UGroundMemorySubsystem*>(Ground)->Map();   // (only read)
	const double Cell = Map.Config().Cell;
	const int32 I = Map.GridOf(X), J = Map.GridOf(Z);
	// Near the viewer: the water that has gathered there (Sim/Wet/PuddleWater.h).
	if (Water && Water->Has(I, J)) return Water->ShownAtXZ(X, Z);
	if (!Map.AnyIn(X - 1.0, Z - 1.0, X + 1.0, Z + 1.0)) return 0.0;
	const int32 R = Puddle::Reach;
	float Change[(2 * Puddle::Reach + 1) * (2 * Puddle::Reach + 1)];
	Map.SampleChange(I - R, J - R, 2 * R + 1, 2 * R + 1, Change);
	float Hollow = 0.0f;
	for (float C : Change) Hollow = FMath::Max(Hollow, -C);
	const double Here = Change[R * (2 * R + 1) + R];
	const double Soft = Ground->Survey().Softness((I + 0.5) * Cell, (J + 0.5) * Cell);
	return Puddle::Depth(Here, Hollow, Puddle::Holding(Soft), Fill);
}

void UDIWetSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || DeltaTime <= 0.f) return;
	const float Dt = FMath::Min(DeltaTime, 0.25f);

	if (!State)
	{
		for (TActorIterator<ADIWetState> It(World); It; ++It)
		{
			State = *It;
			break;
		}
		if (!State && IsHost())
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			P.ObjectFlags |= RF_Transient;
			State = World->SpawnActor<ADIWetState>(ADIWetState::StaticClass(), FTransform::Identity, P);
		}
	}
	if (!bSaidHello && State)
	{
		bSaidHello = true;
		UE_LOG(LogDIWet, Log, TEXT("DI WET: water's marks and floods running (%s)"), IsHost() ? TEXT("host") : TEXT("client"));
	}

	if (const ADIWeather* Wx = ADIWeather::Get(this))
	{
		const FWeatherNow N = Wx->GetNow();
		Fill = Puddle::Fill(N.Open, N.Rain);
	}

	PuddleStep(Dt);
	if (IsHost()) HostStep(Dt);
	if (State)
	{
		Floods[(int32)EWaterClass::Burn] = State->FloodBurn / 65535.0;
		Floods[(int32)EWaterClass::River] = State->FloodRiver / 65535.0;
	}
	ApplyFloods();
	FordClock -= Dt;
	if (FordClock <= 0.0)
	{
		FordClock = 1.0;
		UpdateFords();
	}
	if (World->GetNetMode() != NM_DedicatedServer)
	{
		DrawTrucks(Dt);
		Tracks(Dt);
		SetCollection();
	}
}

// ---- Host ---------------------------------------------------------------------------------------

void UDIWetSubsystem::HostStep(float Dt)
{
	const ADIWeather* Wx = ADIWeather::Get(this);
	double Dh = Dt * HoursPerSecond;
	FWeatherNow N;
	if (Wx)
	{
		N = Wx->GetNow();
		const double Hours = Wx->GetClock().Hours;
		Dh = LastGameHours < 0.0 ? 0.0 : FMath::Clamp(Hours - LastGameHours, 0.0, 1.0);
		LastGameHours = Hours;
	}
	StepSpate(SpateState, N.Rain, N.Open, Dh);
	if (State)
	{
		const uint16 B = (uint16)FMath::RoundToInt(FMath::Clamp(DeadIronSim::Flood01(SpateState, EWaterClass::Burn), 0.0, 1.0) * 65535.0);
		const uint16 R = (uint16)FMath::RoundToInt(FMath::Clamp(DeadIronSim::Flood01(SpateState, EWaterClass::River), 0.0, 1.0) * 65535.0);
		// (Sent when they move by a centimetre's worth or so, not every frame.)
		if (FMath::Abs(int32(B) - int32(State->FloodBurn)) > 64 || (B == 0) != (State->FloodBurn == 0)) State->FloodBurn = B;
		if (FMath::Abs(int32(R) - int32(State->FloodRiver)) > 64 || (R == 0) != (State->FloodRiver == 0)) State->FloodRiver = R;
	}

	BodyClock += Dt;
	BodyHours += Dh;
	if (BodyClock < BodyStep) return;
	const double Step = BodyClock, StepHours = BodyHours;
	BodyClock = 0.0;
	BodyHours = 0.0;

	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	TArray<FDIWetBodyNet> Bodies;
	if (Trucks)
		for (ADITruck* Truck : Trucks->AllTrucks())
		{
			if (!IsValid(Truck)) continue;
			FHostTruck& H = Hosted.FindOrAdd(Truck);
			HostTruck(Truck, H, Step, StepHours);
			FDIWetBodyNet Net;
			Net.Truck = Truck;
			Net.SetWire(PackBodyWet(H.Body));
			Bodies.Add(Net);
		}
	for (auto It = Hosted.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	if (!State) return;
	bool bSame = Bodies.Num() == State->Bodies.Num();
	for (int32 I = 0; bSame && I < Bodies.Num(); ++I)
		bSame = Bodies[I].Truck == State->Bodies[I].Truck && Bodies[I].Wire() == State->Bodies[I].Wire();
	if (!bSame) State->Bodies = MoveTemp(Bodies);
}

void UDIWetSubsystem::HostTruck(ADITruck* Truck, FHostTruck& H, float Dt, double Dh)
{
	const FVector At = Truck->GetActorLocation();
	const FVector Vel = H.bHasLast && Dt > 0 ? (At - H.LastAt) / Dt / 100.0 : FVector::ZeroVector;   // m/s
	H.LastAt = At;
	H.bHasLast = true;
	const FVector Up = HerUp(Truck);
	const FVector Line = GroundLine(Truck);

	FBodyWetIn In;
	// The water up her body: the truck sim's own water line (burns, lochs, the sea), or a rut's puddle
	// at any wheel if that stands higher (the sim doesn't wade in puddles), measured along her up.
	In.WaterNow = Truck->WaterLine();
	FVector2D Current(0, 0);
	double Deepest = 0.0, Muddy = 0.0;
	for (const FDIDrawnWheel& W : Truck->Wheels())
	{
		FVector2D C(0, 0);
		double CleanDeep = 0.0;
		const double Deep = WaterAt(W.Foot, &C, &CleanDeep);
		if (Deep <= 0.0) continue;
		auto OverLine = [&](double D) { return (W.Foot.Z / 100.0 + D - Line.Z / 100.0) * FMath::Max(0.5, Up.Z); };
		Muddy = FMath::Max(Muddy, OverLine(Deep));
		if (CleanDeep > 0.0 && OverLine(CleanDeep) > Deepest)
		{
			Deepest = OverLine(CleanDeep);
			Current = C;   // (the stream's current where she is deepest)
		}
	}
	In.WaterNow = FMath::Max(In.WaterNow, Deepest);
	// (A rut's puddle is muddy water: it wets her but doesn't wash her. Only clean water, the sim's own water
	// line, a burn, a loch, the sea, washes. 0.10's puddles took her mud off as fast as her wheels threw it on.)
	In.Puddle = Muddy;
	const double Speed = FVector2D(Vel.X, Vel.Y).Size();
	if (FMath::Max(In.WaterNow, In.Puddle) > 0.0)
	{
		// Her bow wave (the truck sim's own).
		In.Bow = Truck->BowWave();
		In.Flow = (Current - FVector2D(Vel.X, Vel.Y)).Size();
	}

	const ADIWeather* Wx = ADIWeather::Get(this);
	In.Rain = Wx ? Wx->Rain01At(Truck->GetActorLocation()) : 0.0;   // ([L4] the rain where she is, from the weather field)
	In.DryRate = DryRate();
	// A roof over her (the workshop, a shed, a bridge): looked for every two seconds.
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - H.CoverClock > 2.0)
	{
		H.CoverClock = Now;
		FHitResult Hit;
		FCollisionQueryParams Q(TEXT("DIWetCover"), false, Truck);
		const FVector From = At + FVector(0, 0, 350.0);
		H.bCovered = GetWorld()->LineTraceSingleByChannel(Hit, From, From + FVector(0, 0, 3000.0), ECC_WorldStatic, Q);
	}
	In.bCovered = H.bCovered;

	// Her wheels in soft ground: slip and softness under each.
	{
		double Soft = 0.0;
		int32 On = 0;
		for (const FDIDrawnWheel& W : Truck->Wheels())
		{
			if (!W.bContact) continue;
			In.Slip += FMath::Abs(W.Slip) * W.Soft;
			Soft += W.Soft;
			++On;
		}
		In.SoftSpeed = On ? Speed * Soft / On : 0.0;
	}
	StepBodyWet(H.Body, In, Dt, Dh);
}

// ---- Floods and fords (every machine) ------------------------------------------------------------

void UDIWetSubsystem::ApplyFloods()
{
	UDIWaterSubsystem* WaterSys = UDIWaterSubsystem::Get(this);
	FEstateWater* W = WaterSys ? WaterSys->Estate() : nullptr;
	if (!W) return;
	if (!bFloodsSet) WaterSys->SetFloodFromWeather(false);
	const FSpateConfig& C = SpateConfig();
	for (int32 I = 0; I < (int32)W->Streams.size(); ++I)
	{
		const EWaterClass K = ClassOfStream(*W, I);
		const double F = Floods[(int32)K];
		if (!bFloodsSet || FMath::Abs(W->StreamFlood(I) - F) > 1e-4) W->SetStreamFlood(I, F, C.Classes[(int32)K].Most);
	}
	bFloodsSet = true;
}

bool UDIWetSubsystem::FordWater(int32 Ford, double& Depth, double& Current) const
{
	const UDIWaterSubsystem* WaterSys = UDIWaterSubsystem::Get(this);
	const FEstateWater* W = WaterSys ? WaterSys->Estate() : nullptr;
	if (!W || Ford < 0 || Ford >= (int32)W->Fords.size()) return false;
	const FWaterFord& F = W->Fords[Ford];
	WaterHere H;
	if (!W->At(F.X, F.Z, H))
	{
		Depth = 0.0;
		Current = 0.0;
		return true;
	}
	// The deepest of the crossing is the burn's middle, where the query stands.
	Depth = H.Depth;
	Current = FMath::Sqrt(H.CurrentX * H.CurrentX + H.CurrentZ * H.CurrentZ);
	return true;
}

EFordLevel UDIWetSubsystem::FordLevelFor(int32 Ford, const FWader& Wader) const
{
	double D = 0, C = 0;
	return FordWater(Ford, D, C) ? FordDanger::Level(D, C, Wader) : EFordLevel::Easy;
}

FString UDIWetSubsystem::FordName(int32 Ford) const
{
	const UDIWaterSubsystem* WaterSys = UDIWaterSubsystem::Get(this);
	const FEstateWater* W = WaterSys ? WaterSys->Estate() : nullptr;
	if (!W || Ford < 0 || Ford >= (int32)W->Fords.size()) return TEXT("a ford");
	const FWaterFord& F = W->Fords[Ford];
	const FString Stream = UTF8_TO_TCHAR(F.Stream.c_str());
	if (Stream.IsEmpty() || Stream == TEXT("stream")) return FString::Printf(TEXT("the burn ford %d"), Ford + 1);
	return FString::Printf(TEXT("the ford on %s"), *Stream);
}

FString UDIWetSubsystem::FordReport() const
{
	if (FordLevels.Num() == 0) return TEXT("No fords here.");
	TArray<int32> Order;
	for (int32 I = 0; I < FordLevels.Num(); ++I) Order.Add(I);
	Order.StableSort([this](int32 A, int32 B) { return FordLevels[A] > FordLevels[B]; });
	FString Out;
	for (int32 I : Order)
	{
		double D = 0, C = 0;
		FordWater(I, D, C);
		Out += FString::Printf(TEXT("%s%s: %s (%.0f cm, %.1f m/s)"), Out.IsEmpty() ? TEXT("") : TEXT("; "), *FordName(I),
			UTF8_TO_TCHAR(FordDanger::Words(FordLevels[I])), D * 100.0, C);
	}
	return Out;
}

void UDIWetSubsystem::UpdateFords()
{
	const UDIWaterSubsystem* WaterSys = UDIWaterSubsystem::Get(this);
	const FEstateWater* W = WaterSys ? WaterSys->Estate() : nullptr;
	if (!W) return;
	const int32 N = (int32)W->Fords.size();
	const bool bFirst = FordLevels.Num() != N;
	if (bFirst) FordLevels.Init(EFordLevel::Easy, N);
	for (int32 I = 0; I < N; ++I)
	{
		const EFordLevel Now = FordLevelFor(I, FordDanger::Standard());
		const EFordLevel Was = FordLevels[I];
		FordLevels[I] = Now;
		if (Now != Was || bFirst)
		{
			double D = 0, C = 0;
			FordWater(I, D, C);
			UE_LOG(LogDIWet, Log, TEXT("DI WET: %s is %s (%.0f cm deep, %.1f m/s)"), *FordName(I), UTF8_TO_TCHAR(FordDanger::Words(Now)), D * 100.0, C);
			if (!bFirst) OnFordChanged.Broadcast(I, Was, Now);
		}
	}
}

// ---- Drawing (every machine that draws) ----------------------------------------------------------

bool UDIWetSubsystem::BodyOf(const ADITruck* Truck, FBodyWet& Out) const
{
	if (!State || !Truck) return false;
	for (const FDIWetBodyNet& B : State->Bodies)
		if (B.Truck == Truck)
		{
			Out = UnpackBodyWet(B.Wire());
			return true;
		}
	return false;
}

bool UDIWetSubsystem::HostHoseDown(ADITruck* Truck)
{
	if (!IsHost() || !IsValid(Truck)) return false;
	FHostTruck& H = Hosted.FindOrAdd(Truck);
	for (double& D : H.Body.Dirt) D = -BodyWetConfig().MostClean;
	H.Body.Wet = 1.0;
	H.Body.RainWet = 1.0;
	H.Body.WetLine = FMath::Max(H.Body.WetLine, BodyWetConfig().Band * WetBands);
	BodyClock = FMath::Max(BodyClock, BodyStep);   // (sent on the next tick)
	return true;
}

bool UDIWetSubsystem::HostBody(const ADITruck* Truck, FBodyWet& Out)
{
	if (!IsHost() || !IsValid(Truck)) return false;
	FHostTruck& H = Hosted.FindOrAdd(const_cast<ADITruck*>(Truck));
	Out = H.Body;
	return true;
}

bool UDIWetSubsystem::HostCovered(const ADITruck* Truck) const
{
	if (!IsHost() || !IsValid(Truck)) return false;
	const FHostTruck* H = Hosted.Find(const_cast<ADITruck*>(Truck));
	return H && H->bCovered;
}

bool UDIWetSubsystem::HostWashed(ADITruck* Truck, const std::array<double, WetBands>& Dirt)
{
	if (!IsHost() || !IsValid(Truck)) return false;
	FHostTruck& H = Hosted.FindOrAdd(Truck);
	double Top = 0.0;
	bool bChanged = false;
	for (int32 B = 0; B < WetBands; ++B)
	{
		if (Dirt[size_t(B)] < H.Body.Dirt[size_t(B)] - 1e-4)
		{
			H.Body.Dirt[size_t(B)] = FMath::Max(Dirt[size_t(B)], -BodyWetConfig().MostClean);
			Top = (B + 1) * BodyWetConfig().Band;
			bChanged = true;
		}
	}
	if (!bChanged) return true;
	// (Wet up to the highest band it has washed, and soaked.)
	H.Body.Wet = 1.0;
	H.Body.WetLine = FMath::Max(H.Body.WetLine, Top);
	BodyClock = FMath::Max(BodyClock, BodyStep);   // (sent on the next tick)
	return true;
}

bool UDIWetSubsystem::HostSoaked(ADITruck* Truck, double UpToM)
{
	if (!IsHost() || !IsValid(Truck)) return false;
	FHostTruck& H = Hosted.FindOrAdd(Truck);
	const double Top = FMath::Clamp(UpToM, 0.0, WetBands * BodyWetConfig().Band);
	if (H.Body.Wet >= 1.0 && H.Body.WetLine >= Top) return true;
	H.Body.Wet = 1.0;
	H.Body.WetLine = FMath::Max(H.Body.WetLine, Top);
	BodyClock = FMath::Max(BodyClock, BodyStep);   // (sent on the next tick)
	return true;
}

bool UDIWetSubsystem::HostSetDirt(ADITruck* Truck, const std::array<double, WetBands>& Dirt)
{
	if (!IsHost() || !IsValid(Truck)) return false;
	FHostTruck& H = Hosted.FindOrAdd(Truck);
	H.Body.Dirt = Dirt;
	H.Body.Wet = 0.0;
	H.Body.RainWet = 0.0;
	BodyClock = FMath::Max(BodyClock, BodyStep);   // (sent on the next tick)
	return true;
}

void UDIWetSubsystem::DrawTrucks(float Dt)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return;
	for (ADITruck* Truck : Trucks->AllTrucks())
	{
		if (!IsValid(Truck)) continue;
		FDrawnTruck& D = Drawn.FindOrAdd(Truck);
		FBodyWetWire Wire;
		if (State)
			for (const FDIWetBodyNet& B : State->Bodies)
				if (B.Truck == Truck)
				{
					Wire = B.Wire();
					break;
				}
		const bool bBlank = Wire == FBodyWetWire();
		// Nothing on her and nothing drawn: nothing to do (a dry clean truck costs nothing).
		if (bBlank && D.bBlank && D.bApplied) continue;
		const bool bChanged = !D.bApplied || Wire != D.Wire;
		D.Wire = Wire;
		DrawMarks(Truck, D, bChanged);
		D.bApplied = true;
		D.bBlank = bBlank;
	}
	for (auto It = Drawn.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
}

void UDIWetSubsystem::DrawMarks(ADITruck* Truck, FDrawnTruck& D, bool bForce)
{
	const FBodyWet B = UnpackBodyWet(D.Wire);
	const FTransform& Her = Truck->GetActorTransform();
	const FVector Up = HerUp(Truck);
	const FVector O = GroundLine(Truck);
	TArray<UStaticMeshComponent*> Meshes;
	Truck->GetComponents<UStaticMeshComponent>(Meshes);
	for (UStaticMeshComponent* C : Meshes)
	{
		if (!C || !C->IsVisible()) continue;
		// Only parts that moved on her (wheels, axles, a door) need their plane again, unless the marks changed.
		const FTransform Rel = C->GetComponentTransform().GetRelativeTransform(Her);
		FTransform* Was = D.Placed.Find(C);
		if (!bForce && Was && Was->Equals(Rel, 0.01)) continue;
		D.Placed.Add(C, Rel);
		const FQuat R = C->GetComponentQuat();
		const FVector S = C->GetComponentScale();
		const FVector N = S * R.UnrotateVector(Up);
		const double W = FVector::DotProduct(Up, O - C->GetComponentLocation());
		C->SetCustomPrimitiveDataVector4(10, FVector4(N.X, N.Y, N.Z, W));
		C->SetCustomPrimitiveDataFloat(14, float(B.WetLine * 100.0));
		C->SetCustomPrimitiveDataFloat(15, float(B.Wet));
		C->SetCustomPrimitiveDataFloat(16, float(B.RainWet));
		C->SetCustomPrimitiveDataVector4(17, FVector4(B.Dirt[0], B.Dirt[1], B.Dirt[2], B.Dirt[3]));
		C->SetCustomPrimitiveDataVector4(21, FVector4(B.Dirt[4], B.Dirt[5], B.Dirt[6], B.Dirt[7]));
		// 35 WetWheel: a wheel turns, so its material wets (and muds) it all round (Tools/wet/tyre_wet.hlsl).
		C->SetCustomPrimitiveDataFloat(35, Truck->IsWheelMesh(C) ? 1.f : 0.f);
	}
}

void UDIWetSubsystem::Tracks(float Dt)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->IsLocalController()) return;
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	if (!WetTracks)
	{
		WetTracks = MakeUnique<FWetTracks>();
		const int32 N = WetTracks->Size();
		// (32-bit floats: B and A carry two tread prints' codes each, exact only in 32 bits, FWetTracks::PrintCode.)
		TrackTex = UTexture2D::CreateTransient(N, N, PF_A32B32G32R32F, TEXT("WetTracks"));
		TrackTex->AddressX = TA_Wrap;
		TrackTex->AddressY = TA_Wrap;
		TrackTex->Filter = TF_Bilinear;
		TrackTex->SRGB = false;
		TrackTex->NeverStream = true;
		// (A transient texture's memory is not cleared, and only laid prints are uploaded: zeroed here, or
		// what was left in it drew as hard-edged black and white squares round the player, 0.4.0.)
		if (FTexturePlatformData* Pd = TrackTex->GetPlatformData())
			for (FTexture2DMipMap& Mip : Pd->Mips)
			{
				if (void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE)) FMemory::Memzero(Data, Mip.BulkData.GetBulkDataSize());
				Mip.BulkData.Unlock();
			}
		TrackTex->UpdateResource();
	}
	if (!bTexRegistered)
		if (UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this))
		{
			Ground->SetWetTexture(TrackTex);
			bTexRegistered = true;
		}
	if (UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this))
		if (Ground->Map().Worn() != WornSet)
		{
			WornSet = Ground->Map().Worn();
			WetTracks->SetWorn(WornSet);
		}
	DIRideTiming::FMeasure Measure(DIRideTiming::Current.Tracks);
	WetTracks->Follow(SimX(Eye), SimZ(Eye));
	const double Now = ClockHour(), Dry = DryRate();
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (ADITruck* Truck : Trucks->AllTrucks())
		{
			if (!IsValid(Truck)) continue;
			FDrawnTruck& D = Drawn.FindOrAdd(Truck);
			const TArray<FDIDrawnWheel>& Wheels = Truck->Wheels();
			D.Tyres.SetNum(Wheels.Num());
			for (int32 I = 0; I < Wheels.Num(); ++I)
			{
				const FDIDrawnWheel& W = Wheels[I];
				if (!W.bContact) continue;
				WetTracks->Roll(D.Tyres[I], SimX(W.Foot), SimZ(W.Foot), TyreWidth, FMath::Max((double)W.WaterDepth, WaterAt(W.Foot)), Now, Dry);
			}
		}
	int32 X0, Y0, X1, Y1;
	if (!WetTracks->TakeDirty(X0, Y0, X1, Y1)) return;
	const int32 W = X1 - X0 + 1, H = Y1 - Y0 + 1;
	float* Texels = static_cast<float*>(FMemory::Malloc(W * H * 4 * sizeof(float)));
	for (int32 Y = 0; Y < H; ++Y)
		for (int32 X = 0; X < W; ++X)
		{
			// PF_A32B32G32R32F: R how dark, G when (the game clock), B and A the tread prints over the texel, the
			// top first (codes, FWetTracks::PrintCode; Docs/Ground.md "Worn ways").
			float* P = Texels + 4 * (Y * W + X);
			P[0] = WetTracks->AmountAt(X0 + X, Y0 + Y);
			P[1] = WetTracks->LaidAt(X0 + X, Y0 + Y);
			P[2] = WetTracks->PrintAt(X0 + X, Y0 + Y, 0);
			P[3] = WetTracks->PrintAt(X0 + X, Y0 + Y, 1);
		}
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(X0, Y0, 0, 0, W, H);
	TrackTex->UpdateTextureRegions(0, 1, Region, W * 4 * sizeof(float), 4 * sizeof(float), reinterpret_cast<uint8*>(Texels),
		[](uint8* Data, const FUpdateTextureRegion2D* Regions) {
			FMemory::Free(Data);
			delete Regions;
		});
}

void UDIWetSubsystem::SetCollection()
{
	if (!Collection) Collection = LoadObject<UMaterialParameterCollection>(nullptr, CollectionPath);
	if (!Collection) return;
	UWorld* World = GetWorld();
	const ADIWeather* Wx = ADIWeather::Get(this);
	const FWeatherNow N = Wx ? Wx->GetNow() : FWeatherNow();
	const double Look = WetLookOf(N.Open);
	const bool bLook = CVarWetLook.GetValueOnGameThread() != 0;
	UKismetMaterialLibrary::SetVectorParameterValue(World, Collection, TEXT("Puddles"),
		FLinearColor(bLook ? float(Fill) : 0.f, float(Wx ? Wx->Rain01Here() : 0.0), float(FMath::Fmod(World->GetTimeSeconds(), 600.0)), float(Look)));
	{
		const FSpateConfig& Sc = SpateConfig();
		const double B = Floods[(int32)EWaterClass::Burn], R = Floods[(int32)EWaterClass::River];
		UKismetMaterialLibrary::SetVectorParameterValue(World, Collection, TEXT("Spate"),
			FLinearColor(float(B * Sc.Classes[0].Most), float(R * Sc.Classes[1].Most), float(B), float(R)));
	}
	if (WetTracks)
	{
		const FWetTracksConfig& C = WetTracks->Config();
		const double CellCm = C.Cell * 100.0;
		const double Half = 0.5 * C.Size * CellCm;
		UKismetMaterialLibrary::SetVectorParameterValue(World, Collection, TEXT("WetWindow"),
			FLinearColor(float(WetTracks->OriginI() * CellCm + Half), float(WetTracks->OriginJ() * CellCm + Half), bLook ? float(Half) : 0.f, float(ClockHour())));
		UKismetMaterialLibrary::SetVectorParameterValue(World, Collection, TEXT("WetDry"),
			FLinearColor(float(DryRate()), float(C.FadeHours), float(CellCm), float(C.Size)));
	}
}
