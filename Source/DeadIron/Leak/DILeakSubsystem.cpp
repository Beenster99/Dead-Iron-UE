#include "Leak/DILeakSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "Fix/DIFixTypes.h"
#include "Game/DISaveGames.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Leak/DILeakState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Sim/Fix/FixSpec.h"
#include "Sim/Vehicle/RunningGear.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Vehicle/VehicleSpec.h"
#include "Vehicle/DIShapeLook.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Weather/DIWeather.h"

using namespace DeadIronLeak;

namespace DILeakDetail
{
// How often the host lets its puddles dry (s), and sends them (s).
constexpr double DryEvery = 1.0, PublishEvery = 0.25;
// How far below a leak the ground is looked for (cm).
constexpr float Reach = 1000.f;
// Drops drawn only this near the camera (cm); puddles to PuddleCull.
constexpr float DropNear = 4000.f;
constexpr int32 DropCullCm = 4500, PuddleCullCm = 9000;
// Each fluid's drops' instances (beads and falling drops of every truck in view).
constexpr int32 DropPool = 48;
// A puddle's disc is this thick (cm); the engine's cylinder is 100 cm across and 100 tall about its middle.
constexpr float Thick = 0.2f;
// A see-through fluid's colour is drawn this many times its own through the glass material (it shows a
// tenth of its tint: Tools/vehicle_look/bare.hlsl).
constexpr float ClearTint = 4.f;

inline uint32 Mix(uint32 X)
{
	X ^= X >> 16;
	X *= 0x7feb352dU;
	X ^= X >> 15;
	X *= 0x846ca68bU;
	X ^= X >> 16;
	return X;
}
inline float Unit(uint32 Seed, uint32 Salt) { return float(Mix(Seed * 2654435761U + Salt) & 0xffffff) / float(0xffffff); }

UMaterialInterface* FluidMaterial(UObject* Outer, const FluidLook& L)
{
	const FLinearColor C(float(L.Colour.R), float(L.Colour.G), float(L.Colour.B));
	UMaterialInstanceDynamic* M = L.Clear() ? DIShapeLook::Make(Outer, C * ClearTint, TEXT("Glass"), 0.f, float(L.Roughness))
											: DIShapeLook::Make(Outer, C, TEXT("BlackMetal"), 0.f, float(L.Roughness));
	if (M)
	{
		M->SetScalarParameterValue(TEXT("Dust"), 0.f);
		if (L.Clear()) M->SetScalarParameterValue(TEXT("Opacity"), float(L.Opacity));
	}
	return M;
}

UInstancedStaticMeshComponent* MakeMesh(AActor* Holder, const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Mat, int32 Cull)
{
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Holder, Name);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->CastShadow = false;
	C->bCastDynamicShadow = false;
	C->SetCanEverAffectNavigation(false);
	C->SetMobility(EComponentMobility::Movable);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->SetStaticMesh(Mesh);
	if (Mat) C->SetMaterial(0, Mat);
	C->SetCullDistances(0, Cull);
	C->RegisterComponent();
	C->SetWorldTransform(FTransform::Identity);
	return C;
}

FVector BottomOf(const UStaticMeshComponent* M) { return M->Bounds.Origin - FVector(0, 0, M->Bounds.BoxExtent.Z); }

const UStaticMeshComponent* Shown(const ADITruck* T, const TCHAR* Id)
{
	const UStaticMeshComponent* M = T->PartMesh(FName(Id));
	return ADITruck::PartShown(M) ? M : nullptr;
}
} // namespace DILeakDetail

// ---- the numbers and the API -------------------------------------------------------------------

UDILeakSubsystem* UDILeakSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDILeakSubsystem>() : nullptr;
}

const LeakSpec& UDILeakSubsystem::Spec()
{
	static LeakSpec S;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Leaks/leaks.json"));
		std::string Error;
		if (LeakSpec::LoadFile(TCHAR_TO_UTF8(*Path), S, &Error))
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] leaks: numbers from %s"), *Path);
		}
		else
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] leaks: couldn't read %s (%s): the built-in numbers"), *Path, UTF8_TO_TCHAR(Error.c_str()));
		}
	}
	return S;
}

bool UDILeakSubsystem::HostSpill(const UObject* WorldContext, const FVector& From, float Litres, EFluid Fluid, const AActor* Ignore)
{
	UDILeakSubsystem* S = Get(WorldContext);
	if (!S || !S->IsHost() || !(Litres > 0.f)) return false;
	return S->HostLand(From, FVector::ZeroVector, Litres, Fluid, Ignore);
}

bool UDILeakSubsystem::LeakFrom(const ADITruck* T, EFluid Fluid, FVector& Out)
{
	using namespace DILeakDetail;
	if (!T) return false;
	EDIServicePoint Fallback = EDIServicePoint::None;
	float Below = 0.f;
	switch (Fluid)
	{
	case EFluid::Oil:
		// Her sump plug, at the bottom of her sump (her engine's bottom where her sump isn't drawn apart).
		if (const UStaticMeshComponent* M = Shown(T, TEXT("sump"))) { Out = BottomOf(M); return true; }
		if (const UStaticMeshComponent* M = Shown(T, TEXT("engine"))) { Out = BottomOf(M); return true; }
		Fallback = EDIServicePoint::Dipstick;
		Below = 50.f;
		break;
	case EFluid::Coolant:
		// The bottom of her radiator, under her nose.
		if (const UStaticMeshComponent* M = Shown(T, TEXT("radiator"))) { Out = BottomOf(M); return true; }
		Fallback = EDIServicePoint::RadCap;
		Below = 60.f;
		break;
	default:
		// Her fuel filter's glass bowl and its drain tap.
		if (const UStaticMeshComponent* M = Shown(T, TEXT("fuelFilter"))) { Out = BottomOf(M); return true; }
		Fallback = EDIServicePoint::DrainTap;
		break;
	}
	const UDIFixComponent* F = T->FindComponentByClass<UDIFixComponent>();
	if (!F || !F->PointAt(Fallback, Out)) return false;
	Out -= T->GetActorUpVector() * Below;
	return true;
}

LeakRates UDILeakSubsystem::RatesOf(const ADITruck* Truck) const
{
	LeakRates R;
	if (!State || !Truck) return R;
	for (const FDILeakTruckNet& N : State->Trucks)
		if (N.Truck == Truck)
		{
			for (int32 I = 0; I < FluidCount; ++I) R.Of[I] = N.Rate[I] / 10000.0;
			break;
		}
	return R;
}

int32 UDILeakSubsystem::NumPuddles() const { return State ? State->Puddles.Num() : 0; }

float UDILeakSubsystem::LitresNear(const FVector& At, float RadiusCm, EFluid Fluid) const
{
	float L = 0.f;
	if (!State) return L;
	for (const FDILeakPuddleNet& P : State->Puddles)
		if (P.Fluid == uint8(Fluid) && FVector::Dist2D(P.At, At) <= RadiusCm && FMath::Abs(P.At.Z - At.Z) < 300.f) L += P.Ml / 1000.f;
	return L;
}

// ---- the world ----------------------------------------------------------------------------------

void UDILeakSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Field = MakeUnique<PuddleField>(Spec());
	bTest = FParse::Param(FCommandLine::Get(), TEXT("DILeakTest"));
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	// The save: the puddles, one a line.
	UDISaveGames::RegisterSection(TEXT("leaks"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDILeakSubsystem* Sub = Get(W))
			{
				const FTCHARToUTF8 T(*Sub->HostSaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDILeakSubsystem* Sub = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				Sub->HostLoad(FString(T.Length(), T.Get()));
			}
		});
}

void UDILeakSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (bTest && InWorld.GetNetMode() != NM_Client) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: leaks on %s"), *InWorld.GetMapName()); }
}

bool UDILeakSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDILeakSubsystem::Deinitialize()
{
	Hosted.Reset();
	Dripping.Reset();
	PuddleMeshes.Reset();
	DropMeshes.Reset();
	Drawn = nullptr;
	State = nullptr;
	Super::Deinitialize();
}

TStatId UDILeakSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDILeakSubsystem, STATGROUP_Tickables); }

bool UDILeakSubsystem::IsHost() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() != NM_Client;
}

void UDILeakSubsystem::FindState()
{
	if (State) return;
	UWorld* World = GetWorld();
	for (TActorIterator<ADILeakState> It(World); It; ++It)
	{
		State = *It;
		return;
	}
	if (!IsHost()) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	State = World->SpawnActor<ADILeakState>(ADILeakState::StaticClass(), FTransform::Identity, P);
}

void UDILeakSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || DeltaTime <= 0.f) return;
	const float Dt = FMath::Min(DeltaTime, 0.25f);
	FindState();
	if (!bSaidHello && State)
	{
		bSaidHello = true;
		UE_LOG(LogDeadIron, Log, TEXT("DI LEAK: drips and puddles running (%s)"), IsHost() ? TEXT("host") : TEXT("guest"));
	}
	if (IsHost()) HostStep(Dt);
	if (World->GetNetMode() != NM_DedicatedServer && State)
	{
		if (!Drawn) MakeMeshes();
		DrawPuddles();
		DrawDrops(Dt);
	}
	if (bTest && !bTestDone && IsHost()) TestStep(DeltaTime);
}

// ---- host ---------------------------------------------------------------------------------------

bool UDILeakSubsystem::GroundBelow(const FVector& From, const AActor* Ignore, FHitResult& Hit) const
{
	UWorld* World = GetWorld();
	if (!World) return false;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DILeakGround), false);
	if (Ignore) Q.AddIgnoredActor(Ignore);
	FCollisionObjectQueryParams O;
	O.AddObjectTypesToQuery(ECC_WorldStatic);
	O.AddObjectTypesToQuery(ECC_WorldDynamic);
	return World->LineTraceSingleByObjectType(Hit, From + FVector(0, 0, 2.f), From - FVector(0, 0, DILeakDetail::Reach), O, Q);
}

bool UDILeakSubsystem::HostLand(const FVector& From, const FVector& Velocity, float Litres, EFluid Fluid, const AActor* Ignore)
{
	if (!Field) return false;
	FHitResult Hit;
	if (!GroundBelow(From, Ignore, Hit)) return false;
	// Carried on by her speed while it falls.
	const FVector Along(Velocity.X, Velocity.Y, 0.0);
	if (Along.SizeSquared() > 25.0)
	{
		const double Fall = FMath::Max(0.0, From.Z - Hit.ImpactPoint.Z) / 100.0;
		const double T = FMath::Sqrt(2.0 * Fall / Spec().Gravity);
		FHitResult On;
		if (GroundBelow(From + Along * T, Ignore, On)) Hit = On;
	}
	const FVector P = Hit.ImpactPoint;
	const FVector N = Hit.ImpactNormal.GetSafeNormal();
	const bool bSoft = Hit.GetComponent() && Hit.GetComponent()->IsA(UProceduralMeshComponent::StaticClass());
	return Field->Spill(Fluid, P.X / 100.0, P.Y / 100.0, P.Z / 100.0, N.X, N.Y, N.Z, Litres, bSoft) >= 0;
}

void UDILeakSubsystem::HostStep(float Dt)
{
	using namespace DILeakDetail;
	const LeakSpec& L = Spec();
	TArray<FDILeakTruckNet> Rates;
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
	{
		for (const TObjectPtr<ADITruck>& Each : Trucks->AllTrucks())
		{
			ADITruck* T = Each.Get();
			if (!IsValid(T) || !T->Sim() || !T->SimState()) continue;
			const UDIFixComponent* Fix = T->FindComponentByClass<UDIFixComponent>();
			const FDIKindFix* K = Fix ? Fix->KindFix() : nullptr;
			const DeadIronFix::ToolSpec Tools = K ? K->Spec.Tools : DeadIronFix::ToolSpec();
			const LeakRates R = DeadIronLeak::RatesOf(T->Sim()->Spec(), *T->SimState(), Tools.Sump, Tools.Radiator, L.BowlLitres);
			FHostTruck& H = Hosted.FindOrAdd(T);
			// The running gear's drips at her wheels (brake fluid drawn as the clear "fuel" puddle: it has no
			// colour of its own yet).
			{
				const TArray<FDIDrawnWheel>& Ws = T->Wheels();
				for (int32 i = 0; i < FMath::Min(Ws.Num(), 6); ++i)
				{
					const double Gear = DeadIronSim::RunningGear::GearOilLeakAt(T->Sim()->Spec(), *T->SimState(), i);
					const double Brake = DeadIronSim::RunningGear::BrakeFluidLeakAt(T->Sim()->Spec(), *T->SimState(), i);
					H.GearOil[i] += Gear * Dt;
					H.BrakeFluid[i] += Brake * Dt;
					// (Just inside the wheel, under its hub.)
					const FVector At = Ws[i].Hub - FVector(0, 0, Ws[i].Radius * 60.f);
					if (H.GearOil[i] >= L.Fluids[int32(EFluid::Oil)].DropMl / 1000.0)
					{
						// (Landed, or nowhere to land: it runs off either way.)
						HostLand(At, T->GetVelocity(), float(H.GearOil[i]), EFluid::Oil, T);
						H.GearOil[i] = 0;
					}
					if (H.BrakeFluid[i] >= L.Fluids[int32(EFluid::Fuel)].DropMl / 1000.0)
					{
						HostLand(At, T->GetVelocity(), float(H.BrakeFluid[i]), EFluid::Fuel, T);
						H.BrakeFluid[i] = 0;
					}
				}
			}
			if (!R.Any())
			{
				for (double& G : H.Gathered) G = 0;
				continue;
			}
			FDILeakTruckNet N;
			N.Truck = T;
			for (int32 I = 0; I < FluidCount; ++I)
			{
				N.Rate[I] = uint16(FMath::Clamp(FMath::RoundToInt(R.Of[I] * 10000.0), 0, 65535));
				if (R.Of[I] <= 0) continue;
				// Gathered a drop at a time, landed where it falls.
				H.Gathered[I] += R.Of[I] * Dt;
				const double Drop = L.Fluids[I].DropMl / 1000.0;
				if (H.Gathered[I] < Drop) continue;
				FVector From;
				if (LeakFrom(T, EFluid(I), From) && HostLand(From, T->GetVelocity(), float(H.Gathered[I]), EFluid(I), T)) H.Gathered[I] = 0;
				else H.Gathered[I] = FMath::Min(H.Gathered[I], Drop * 4); // (nowhere to land: it runs off)
			}
			Rates.Add(N);
		}
	}
	for (auto It = Hosted.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	if (State && State->Trucks != Rates) State->Trucks = MoveTemp(Rates);

	DryClock += Dt;
	if (DryClock >= DryEvery)
	{
		// Rain keeps them wet; dry weather takes them.
		double Scale = 1.0;
		if (const ADIWeather* Wx = ADIWeather::Get(this)) Scale = FMath::Clamp(1.0 - 0.8 * Wx->GetNow().Rain, 0.2, 1.0);
		Field->Step(DryClock, Scale);
		DryClock = 0;
	}
	PublishClock += Dt;
	if (PublishClock >= PublishEvery)
	{
		PublishClock = 0;
		HostPublish();
	}
	LogClock += Dt;
	if (LogClock >= 30.0 && Field->All().size() > 0)
	{
		LogClock = 0;
		UE_LOG(LogDeadIron, Log, TEXT("DI LEAK: %d puddles (oil %.2f l, coolant %.2f l, fuel %.2f l, water %.2f l), %d trucks leaking"), int32(Field->All().size()),
			Field->Total(EFluid::Oil), Field->Total(EFluid::Coolant), Field->Total(EFluid::Fuel), Field->Total(EFluid::Water), State ? State->Trucks.Num() : 0);
	}
}

void UDILeakSubsystem::HostPublish()
{
	if (!State || !Field || Field->Version() == PublishedVersion) return;
	PublishedVersion = Field->Version();
	const TArray<FDILeakPuddleNet>& Was = State->Puddles;
	TArray<FDILeakPuddleNet> Now;
	Now.Reserve(int32(Field->All().size()));
	bool bChanged = int32(Field->All().size()) != Was.Num();
	for (const Puddle& P : Field->All())
	{
		FDILeakPuddleNet N;
		N.At = FVector(P.X, P.Y, P.Z) * 100.0;
		N.Nx = int8(FMath::Clamp(FMath::RoundToInt(P.Nx * 127.0), -127, 127));
		N.Ny = int8(FMath::Clamp(FMath::RoundToInt(P.Ny * 127.0), -127, 127));
		N.Fluid = uint8(P.Fluid);
		N.Soft = P.Soft ? 1 : 0;
		N.Ml = uint32(FMath::Max(1, FMath::RoundToInt(P.Litres * 1000.0)));
		N.Seed = uint16(P.Seed & 0xffff);
		// (As it dries a puddle is sent again only once it has changed by a few per cent.)
		const int32 I = Now.Num();
		if (Was.IsValidIndex(I) && Was[I].Seed == N.Seed && Was[I].Fluid == N.Fluid && Was[I].At.Equals(N.At, 0.5))
		{
			const int32 D = FMath::Abs(int32(Was[I].Ml) - int32(N.Ml));
			if (D < FMath::Max(3, int32(Was[I].Ml / 30))) N = Was[I];
		}
		bChanged = bChanged || !Was.IsValidIndex(I) || !(Was[I] == N);
		Now.Add(N);
	}
	if (!bChanged) return;
	State->Puddles = MoveTemp(Now);
	++State->Revision;
}

FString UDILeakSubsystem::HostSaveText() const
{
	FString Out;
	if (!Field) return Out;
	for (const Puddle& P : Field->All())
		Out += FString::Printf(TEXT("%s %.3f %.3f %.3f %.4f %.4f %.4f %.4f %d %u\n"), UTF8_TO_TCHAR(FluidName(P.Fluid)), P.X, P.Y, P.Z, P.Nx, P.Ny, P.Nz, P.Litres,
			P.Soft ? 1 : 0, P.Seed);
	return Out;
}

void UDILeakSubsystem::HostLoad(const FString& Text)
{
	if (!Field || !IsHost()) return;
	std::vector<Puddle> Back;
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines)
	{
		TArray<FString> W;
		Line.ParseIntoArrayWS(W);
		if (W.Num() < 10) continue;
		Puddle P;
		if (!FluidFromName(TCHAR_TO_UTF8(*W[0]), P.Fluid)) continue;
		P.X = FCString::Atod(*W[1]);
		P.Y = FCString::Atod(*W[2]);
		P.Z = FCString::Atod(*W[3]);
		P.Nx = FCString::Atod(*W[4]);
		P.Ny = FCString::Atod(*W[5]);
		P.Nz = FCString::Atod(*W[6]);
		P.Litres = FCString::Atod(*W[7]);
		P.Soft = FCString::Atoi(*W[8]) != 0;
		P.Seed = uint32(FCString::Strtoui64(*W[9], nullptr, 10)) | 1u;
		Back.push_back(P);
	}
	Field->Restore(Back);
	UE_LOG(LogDeadIron, Display, TEXT("DI LEAK: %d puddles back from the save"), int32(Field->All().size()));
}

// ---- drawing (every machine) --------------------------------------------------------------------

void UDILeakSubsystem::MakeMeshes()
{
	using namespace DILeakDetail;
	UWorld* World = GetWorld();
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Drawn = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	if (!Drawn) return;
	UStaticMesh* Disc = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	const LeakSpec& L = Spec();
	for (int32 I = 0; I < FluidCount; ++I)
	{
		UMaterialInterface* M = FluidMaterial(Drawn, L.Fluids[I]);
		PuddleMeshes.Add(MakeMesh(Drawn, *FString::Printf(TEXT("LeakPuddles_%s"), UTF8_TO_TCHAR(FluidName(EFluid(I)))), Disc, M, PuddleCullCm));
		UInstancedStaticMeshComponent* D = MakeMesh(Drawn, *FString::Printf(TEXT("LeakDrops_%s"), UTF8_TO_TCHAR(FluidName(EFluid(I)))), Ball, M, DropCullCm);
		TArray<FTransform> Hidden;
		Hidden.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), DropPool);
		D->AddInstances(Hidden, false, true);
		DropMeshes.Add(D);
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] leaks: %d instanced meshes (puddles and drops), %s"), PuddleMeshes.Num() + DropMeshes.Num(),
		Disc && Ball ? TEXT("engine shapes found") : TEXT("ENGINE SHAPES MISSING: nothing will show"));
}

void UDILeakSubsystem::DrawPuddles()
{
	using namespace DILeakDetail;
	if (!State || State->Revision == DrawnRevision || PuddleMeshes.Num() != FluidCount) return;
	DrawnRevision = State->Revision;
	const LeakSpec& L = Spec();
	TArray<FTransform> Each[FluidCount];
	for (const FDILeakPuddleNet& P : State->Puddles)
	{
		if (P.Fluid >= FluidCount) continue;
		const EFluid F = EFluid(P.Fluid);
		const double Nx = P.Nx / 127.0, Ny = P.Ny / 127.0;
		const FVector Up = FVector(Nx, Ny, FMath::Sqrt(FMath::Max(0.04, 1.0 - Nx * Nx - Ny * Ny))).GetSafeNormal();
		const double R = RadiusOf(L, F, P.Ml / 1000.0);
		if (R <= 0) continue;
		const uint32 Seed = P.Seed;
		const float Angle = Unit(Seed, 1) * 2.f * PI;
		const float Round = 1.f + 0.28f * Unit(Seed, 2);
		const FVector Way = FVector::VectorPlaneProject(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f), Up).GetSafeNormal();
		const FQuat Q = FRotationMatrix::MakeFromZX(Up, Way.IsNearlyZero() ? FVector::ForwardVector : Way).ToQuat();
		const FVector Mid = FVector(P.At) + Up * (L.Of(F).Lift + Thick * 0.5);
		const double Across = 2.0 * R; // (the cylinder is 100 cm across: a scale of 1 is a metre)
		Each[P.Fluid].Add(FTransform(Q, Mid, FVector(Across * Round, Across / Round, Thick / 100.0)));
		// A lobe off its side so it isn't a perfect ellipse (the same height: the same fluid never fights itself).
		if (R > 0.06)
		{
			const float A2 = Angle + 1.2f + 1.5f * Unit(Seed, 3);
			const FVector Side = FVector::VectorPlaneProject(FVector(FMath::Cos(A2), FMath::Sin(A2), 0.f), Up).GetSafeNormal();
			const double R2 = R * (0.45 + 0.2 * Unit(Seed, 4));
			Each[P.Fluid].Add(FTransform(Q, Mid + Side * (R * 0.75 * 100.0), FVector(2.0 * R2 * 1.15, 2.0 * R2 / 1.15, Thick / 100.0)));
		}
	}
	for (int32 I = 0; I < FluidCount; ++I)
	{
		UInstancedStaticMeshComponent* C = PuddleMeshes[I];
		if (!C) continue;
		C->ClearInstances();
		if (Each[I].Num()) C->AddInstances(Each[I], false, true);
	}
}

bool UDILeakSubsystem::EyeAt(FVector& Out) const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return false;
	Out = PC->PlayerCameraManager->GetCameraLocation();
	return true;
}

void UDILeakSubsystem::DrawDrops(float Dt)
{
	using namespace DILeakDetail;
	if (DropMeshes.Num() != FluidCount) return;
	const LeakSpec& L = Spec();
	FVector Eye;
	const bool bEye = EyeAt(Eye);
	TArray<FTransform> Each[FluidCount];
	// Which trucks are leaking (as sent), near enough to see.
	TSet<ADITruck*> Leaking;
	if (State)
		for (const FDILeakTruckNet& N : State->Trucks)
			if (IsValid(N.Truck) && (!bEye || FVector::Dist(N.Truck->GetActorLocation(), Eye) < DropNear)) Leaking.Add(N.Truck.Get());
	for (ADITruck* T : Leaking) Dripping.FindOrAdd(T);
	for (auto It = Dripping.CreateIterator(); It; ++It)
	{
		ADITruck* T = It.Key().Get();
		FDripping& D = It.Value();
		if (!T || (!Leaking.Contains(T) && D.Source[0].Falling().empty() && D.Source[1].Falling().empty() && D.Source[2].Falling().empty() && D.Source[3].Falling().empty()))
		{
			It.RemoveCurrent();
			continue;
		}
		const LeakRates R = RatesOf(T);
		const FVector V = T->GetVelocity();
		D.GroundClock -= Dt;
		const bool bLook = D.GroundClock <= 0.f;
		if (bLook) D.GroundClock = 0.25f;
		for (int32 I = 0; I < FluidCount; ++I)
		{
			DripSource& S = D.Source[I];
			FVector From;
			const bool bFrom = LeakFrom(T, EFluid(I), From);
			if (!bFrom && S.Falling().empty()) continue;
			const double Rate = bFrom ? R.Of[I] : 0.0;
			if (bLook && Rate > 0)
			{
				FHitResult Hit;
				D.GroundZ[I] = GroundBelow(From, T, Hit) ? float(Hit.ImpactPoint.Z) : float(From.Z - 200.f);
			}
			const uint32 Before = S.Released();
			S.Step(L, EFluid(I), Rate, From.X / 100.0, From.Y / 100.0, From.Z / 100.0, V.X / 100.0, V.Y / 100.0, D.GroundZ[I] / 100.0, Dt);
			Released += S.Released() - Before;
			const double Across = DropDiameter(L, EFluid(I)); // m; the sphere is a metre across at scale 1
			// The bead swelling where it leaks.
			if (S.Bead() > 0.05 && Rate > 0)
			{
				const double B = Across * S.BeadScale() * FMath::Pow(S.Bead(), 1.0 / 3.0);
				Each[I].Add(FTransform(FQuat::Identity, From - FVector(0, 0, B * 40.0), FVector(B, B, B * 0.85)));
			}
			// The drops falling, drawn a little drawn out by their speed.
			for (const Drop& Dr : S.Falling())
			{
				const double A = Across * Dr.Scale;
				const double Stretch = 1.0 + FMath::Min(1.0, FMath::Abs(Dr.Vz) / 4.0) * 0.8;
				Each[I].Add(FTransform(FQuat::Identity, FVector(Dr.X, Dr.Y, Dr.Z) * 100.0, FVector(A * 0.85, A * 0.85, A * Stretch)));
			}
		}
	}
	int32 Count = 0;
	for (int32 I = 0; I < FluidCount; ++I) Count += FMath::Min(Each[I].Num(), DropPool);
	DropsNow = Count;
	// (Nothing to move, and nothing shown last frame: no update at all.)
	if (Count == 0 && DropsDrawnLast == 0) return;
	DropsDrawnLast = Count;
	for (int32 I = 0; I < FluidCount; ++I)
	{
		UInstancedStaticMeshComponent* C = DropMeshes[I];
		if (!C) continue;
		TArray<FTransform>& X = Each[I];
		if (X.Num() > DropPool) X.SetNum(DropPool);
		while (X.Num() < DropPool) X.Add(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector));
		C->BatchUpdateInstancesTransforms(0, X, true, true, true);
	}
}

// ---- the hands-off check (-DILeakTest) -----------------------------------------------------------

void UDILeakSubsystem::TestStep(float Dt)
{
	UWorld* World = GetWorld();
	TestAge += Dt;
	auto Pass = [](const TCHAR* Step, const FString& What) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s: %s"), Step, *What); };
	auto Fail = [this](const TCHAR* Step, const FString& Why) {
		bTestOk = false;
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), Step, *Why);
	};
	auto Quit = [this, World]() {
		bTestDone = true;
		if (bTestOk) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS leak")); }
		else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED leak: see the lines above")); }
		UKismetSystemLibrary::QuitGame(World, World->GetFirstPlayerController(), EQuitPreference::Quit, false);
	};
	if (TestAge > 180.0)
	{
		Fail(TEXT("leak"), TEXT("timed out"));
		Quit();
		return;
	}
	// Her own Ranger stood in front of the player, settled on her wheels.
	if (!TestTruck.IsValid())
	{
		if (TestAge < 4.0) return;
		APlayerController* PC = World->GetFirstPlayerController();
		const APawn* Me = PC ? PC->GetPawn() : nullptr;
		UDITruckSubsystem* S = UDITruckSubsystem::Get(this);
		if (!Me || !S) return;
		const FVector Fwd = Me->GetActorForwardVector().GetSafeNormal2D();
		for (float Out : {1200.f, 2000.f, 3500.f, 5000.f})
		{
			const FVector At = Me->GetActorLocation() + Fwd * Out;
			if (!S->ClearFor(TEXT("ranger"), At, float(Fwd.Rotation().Yaw + 90.0))) continue;
			TestTruck = S->Spawn(TEXT("ranger"), At + FVector(0, 0, 50.f), float(Fwd.Rotation().Yaw + 90.0));
			if (TestTruck.IsValid()) break;
		}
		if (!TestTruck.IsValid()) TestTruck = S->Spawn(TEXT("ranger"), Me->GetActorLocation() + Fwd * 1200.f + FVector(0, 0, 100.f), float(Fwd.Rotation().Yaw + 90.0));
		if (TestTruck.IsValid()) { UE_LOG(LogDeadIron, Display, TEXT("leak test: stood a Ranger at %s"), *TestTruck->GetActorLocation().ToString()); }
		TestDealtAt = -1;
		return;
	}
	ADITruck* T = TestTruck.Get();
	const double Since = T->GetGameTimeSinceCreation();
	// Three seconds with nothing leaking (the frame time without), then her sump plug weeps and her radiator leaks.
	if (Since > 3.0 && Since < 6.0 && TestDealtAt < 0) TestTimes.Add(Dt * 1000.f);
	if (TestDealtAt < 0 && Since >= 6.0)
	{
		DeadIronSim::TruckState* S = T->SimState();
		if (!S)
		{
			Fail(TEXT("leak:deal"), TEXT("no sim state"));
			Quit();
			return;
		}
		S->Systems.OilLevel = 1;
		S->Systems.Coolant = 1;
		S->SetFault("engine", "leak", 1);
		S->SetFault("radiator", "leak", 1);
		TestDealtAt = TestAge;
		const double Without = TestTimes.Num() ? [this]() { double A = 0; for (float X : TestTimes) A += X; return A / TestTimes.Num(); }() : 0.0;
		TestTimes.Reset();
		TestTimes.Add(float(Without)); // (kept first)
		UE_LOG(LogDeadIron, Display, TEXT("leak test: her sump plug weeps and her radiator leaks (%.2f ms a frame before)"), Without);
		return;
	}
	if (TestDealtAt < 0) return;
	const double On = TestAge - TestDealtAt;
	TestMostDrops = FMath::Max(TestMostDrops, DropsShown());
	if (On > 22.0) TestTimes.Add(Dt * 1000.f);
	if (On < 25.0) return;

	const LeakRates R = RatesOf(T);
	if (R[EFluid::Oil] > 0 && R[EFluid::Coolant] > 0) Pass(TEXT("leak:rates"), FString::Printf(TEXT("oil %.1f ml/s, coolant %.1f ml/s sent"), R[EFluid::Oil] * 1000, R[EFluid::Coolant] * 1000));
	else Fail(TEXT("leak:rates"), FString::Printf(TEXT("oil %.4f l/s, coolant %.4f l/s sent"), R[EFluid::Oil], R[EFluid::Coolant]));
	if (World->GetNetMode() != NM_DedicatedServer)
	{
		if (Released > 0 && TestMostDrops > 0) Pass(TEXT("leak:drops"), FString::Printf(TEXT("%d drops let go, up to %d drawn at once"), DropsReleased(), TestMostDrops));
		else Fail(TEXT("leak:drops"), FString::Printf(TEXT("%d drops let go, %d drawn"), DropsReleased(), TestMostDrops));
	}
	FVector OilAt, WaterAt;
	const bool bOil = LeakFrom(T, EFluid::Oil, OilAt), bWater = LeakFrom(T, EFluid::Coolant, WaterAt);
	const float OilL = bOil ? LitresNear(OilAt, 60.f, EFluid::Oil) : 0.f, WaterL = bWater ? LitresNear(WaterAt, 60.f, EFluid::Coolant) : 0.f;
	if (OilL > 0.01f) Pass(TEXT("leak:oil"), FString::Printf(TEXT("%.2f l of oil under her engine"), OilL));
	else Fail(TEXT("leak:oil"), FString::Printf(TEXT("%.3f l of oil under her engine (%s)"), OilL, bOil ? TEXT("leaks from her sump") : TEXT("NO SUMP OR ENGINE DRAWN")));
	if (WaterL > 0.01f) Pass(TEXT("leak:coolant"), FString::Printf(TEXT("%.2f l of coolant under her nose"), WaterL));
	else Fail(TEXT("leak:coolant"), FString::Printf(TEXT("%.3f l of coolant under her nose (%s)"), WaterL, bWater ? TEXT("leaks from her radiator") : TEXT("NO RADIATOR DRAWN")));
	if (bOil && bWater && FVector::Dist2D(OilAt, WaterAt) > 20.f) Pass(TEXT("leak:apart"), FString::Printf(TEXT("the oil and the coolant drip %.0f cm apart (a clue to which is which)"), FVector::Dist2D(OilAt, WaterAt)));
	else Fail(TEXT("leak:apart"), TEXT("the oil and the coolant drip in the same place"));
	// What it costs: the frame time with her dripping against before (under a millisecond).
	if (TestTimes.Num() > 2)
	{
		const double Without = TestTimes[0];
		double With = 0;
		for (int32 I = 1; I < TestTimes.Num(); ++I) With += TestTimes[I];
		With /= (TestTimes.Num() - 1);
		const FString Says = FString::Printf(TEXT("%.2f ms a frame dripping against %.2f ms before (%.0f fps), %d puddles"), With, Without, 1000.0 / FMath::Max(With, 0.01), NumPuddles());
		if (With - Without < 1.0) Pass(TEXT("leak:perf"), Says);
		else Fail(TEXT("leak:perf"), Says);
	}
	Quit();
}
