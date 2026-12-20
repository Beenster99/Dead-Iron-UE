#include "Vehicle/DITruckSubsystem.h"

#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "Misc/Paths.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckPhysics.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Water/DIWaterSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogDITruck, Log, All);

namespace DITruckSubsystemDetail
{
// After a long hitch the host catches up at most this many ticks in one frame (then lets the rest go),
// so a slow frame never snowballs.
constexpr int32 MostTicksAFrame = 8;

// Her jacks and axle stands summed into one number (each by its place, so one let down as another goes up still
// changes it): any change and she is woken to take it (StepGroup).
double JackSignature(const DeadIronSim::TruckState& S)
{
	double Sig = 0;
	for (size_t i = 0; i < S.Wheels.size(); i++)
		if (S.Wheels[i].Jack >= 0) Sig += double(i + 1) * (1.0 + S.Wheels[i].Jack);
	for (size_t p = 0; p < S.FrameJacks.size(); p++)
	{
		const DeadIronSim::FrameJack& J = S.FrameJacks[p];
		if (J.IsStand()) Sig += double(p + 101) * (2.0 + J.Head);
		else if (J.Lift >= 0) Sig += double(p + 51) * (1.0 + J.Lift);
	}
	return Sig;
}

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
	if (!bWorldLoaded) { UE_LOG(LogDITruck, Error, TEXT("The truck sim's world numbers did not load from %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str())); }
	const FString WaterPath = DataDir() / TEXT("_water.json");
	bWaterLoaded = DeadIronSim::WaterTuning::LoadFile(TCHAR_TO_UTF8(*WaterPath), WaterTune, &Err);
	if (!bWaterLoaded) { UE_LOG(LogDITruck, Warning, TEXT("The water model's numbers did not load from %s (%s): trucks wade as in Dead Iron."), *WaterPath, UTF8_TO_TCHAR(Err.c_str())); }
}

void UDITruckSubsystem::Deinitialize()
{
	DITruckPhysics::UnregisterCallback(GetWorld(), Callback);
	Callback = nullptr;
	if (PreloadWait.IsValid())
	{
		if (IAssetRegistry* R = IAssetRegistry::Get()) R->OnFilesLoaded().Remove(PreloadWait);
		PreloadWait.Reset();
	}
	Preload.Reset();
	if (StepTick.IsTickFunctionRegistered()) StepTick.UnRegisterTickFunction();
	Trucks.Reset();
	Kinds.Reset();
	Dig = nullptr;
	Terrain = nullptr;
	Hooks = nullptr;
	Super::Deinitialize();
}

void UDITruckSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Trace.SetWorld(&InWorld);
	if (InWorld.IsGameWorld() && !IsRunningDedicatedServer()) PreloadVehicles();
	// Each Chaos substep, the trucks (Vehicle/DITruckPhysics.h): both sides.
	if (!Callback) Callback = DITruckPhysics::RegisterCallback(&InWorld, this);
	if (!Callback) { UE_LOG(LogDITruck, Error, TEXT("No physics solver to hook the trucks into: they are stepped by the truck sim alone")); }
	// The trucks stepped and drawn at the head of each frame, before anything that follows them.
	if (!StepTick.IsTickFunctionRegistered() && InWorld.PersistentLevel)
	{
		StepTick.Owner = this;
		StepTick.bCanEverTick = true;
		StepTick.bStartWithTickEnabled = true;
		StepTick.bHighPriority = true;
		StepTick.bTickEvenWhenPaused = false;
		StepTick.TickGroup = TG_PrePhysics;
		StepTick.EndTickGroup = TG_PrePhysics;
		StepTick.RegisterTickFunction(InWorld.PersistentLevel);
		for (ADITruck* T : Trucks)
			if (IsValid(T)) T->PrimaryActorTick.AddPrerequisite(this, StepTick);
	}
	if (InWorld.GetNetMode() == NM_Client) return;
	// Until the first map places its own: a level with none gets a Ranger near the first player start
	// (not the title's camera), side on to it, on the first spot that is clear (a yard has things standing
	// about: a block on a truck's bed or under her tail is ground to her, and she would stand on it tipped).
	if (TActorIterator<ADITruck>(&InWorld)) return;
	// A lonely shed (Docs/Shed.md): a level with a noticeboard starts with an empty yard, and the players
	// order the vehicle they start in there (UDIShedSubsystem). Hands-off tests keep the start truck below,
	// all but the spawn and start checks, which order theirs at the board.
	if (UDIShedSubsystem::StartsEmpty(&InWorld))
	{
		UE_LOG(LogDITruck, Display, TEXT("[DeadIron] No truck at the start: the yard is empty until someone orders one at the shed's noticeboard."));
		return;
	}
	// A level with a truck bay (an actor tagged DITruckBay: the yard's barn) stands her there, her nose along
	// its +X, on whatever is under it. One truck only, always.
	static const FName Bay(TEXT("DITruckBay"));
	for (TActorIterator<AActor> It(&InWorld); It; ++It)
	{
		if (!It->ActorHasTag(Bay)) continue;
		const FVector At = It->GetActorLocation();
		const float Facing = float(It->GetActorRotation().Yaw);
		if (!ClearFor(TEXT("ranger"), At, Facing))
			{ UE_LOG(LogDITruck, Warning, TEXT("Something stands in the truck bay %s: the Ranger is placed there all the same."), *It->GetName()); }
		ADITruck* T = Spawn(TEXT("ranger"), At, Facing);
		if (T) T->bRightIfPlacedOver = true;
		if (T) T->Tags.AddUnique(ADITruck::OwnedTag);
		if (T) { UE_LOG(LogDITruck, Display, TEXT("[DeadIron] The Ranger stands in the truck bay at %s."), *At.ToString()); }
		if (T)
		{
			// (How she settles there, for the log: 9 Dec, a yard run found her stood on her nose against the shed's
			// back wall. Her pose at 1, 3 and 10 s, and what her body touched in the first 3 s.)
			DITruckPhysics::WatchContacts(T);
			TWeakObjectPtr<ADITruck> Weak = T;
			for (const float After : {1.f, 3.f, 10.f})
			{
				FTimerHandle H;
				InWorld.GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [Weak, After, At]() {
					const ADITruck* R = Weak.Get();
					if (!R) return;
					const FRotator Rot = R->GetActorRotation();
					UE_LOG(LogDITruck, Display, TEXT("[DeadIron] bay Ranger at %.0f s: %s (%+.0f cm from the bay's spot), pitch %.1f roll %.1f yaw %.1f"),
						After, *R->GetActorLocation().ToCompactString(), R->GetActorLocation().Z - At.Z, Rot.Pitch, Rot.Roll, Rot.Yaw);
					if (After < 2.f || After > 4.f) return;
					TMap<FString, DITruckPhysics::FContactSeen> Seen;
					DITruckPhysics::TakeContacts(Seen);
					DITruckPhysics::WatchContacts(nullptr);
					for (const TPair<FString, DITruckPhysics::FContactSeen>& C : Seen)
						UE_LOG(LogDITruck, Display, TEXT("[DeadIron] bay Ranger touched %s: %d points, deepest %.1f cm, normal %s at %s"),
							*C.Key, C.Value.Points, -C.Value.MinSeparationCm, *C.Value.Normal.ToCompactString(), *C.Value.Where.ToCompactString());
				}), After, false);
			}
		}
		return;
	}
	const APlayerStart* Start = nullptr;
	for (TActorIterator<APlayerStart> It(&InWorld); It; ++It)
		if (!Start || Start->PlayerStartTag == TEXT("Title")) Start = *It;
	if (!Start) return;
	const FRotator Yaw(0.f, Start->GetActorRotation().Yaw, 0.f);
	const FVector Ahead = Yaw.Vector(), Right = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
	const float Facing = Yaw.Yaw + 90.f;
	static const double Aheads[] = {10.0, 15.0, 6.0, 20.0, 25.0}, Sides[] = {3.0, -3.0, 8.0, -8.0, 0.0, 13.0, -13.0};
	for (const double A : Aheads)
		for (const double Sd : Sides)
		{
			const FVector At = Start->GetActorLocation() + Ahead * (A * 100.0) + Right * (Sd * 100.0);
			if (!ClearFor(TEXT("ranger"), At, Facing)) continue;
			if (ADITruck* T = Spawn(TEXT("ranger"), At, Facing))
			{
				T->bRightIfPlacedOver = true;
				T->Tags.AddUnique(ADITruck::OwnedTag);
			}
			return;
		}
	UE_LOG(LogDITruck, Warning, TEXT("No clear place for the yard's Ranger near the player start: none placed (DI.SpawnTruck stands one in front of you)."));
}

bool UDITruckSubsystem::ClearFor(FName Kind, const FVector& At, float Yaw, const AActor* Besides, FString* Blocker)
{
	UWorld* W = GetWorld();
	const DeadIronSim::TruckSim* Sim = SimOf(Kind);
	if (!W || !Sim) return false;
	const DeadIronSim::VehicleSpec& T = Sim->Spec();
	// Her footprint (design frame: x right, z back) from her body's points and wheels.
	double X0 = -T.Front.HalfTrack - T.Wheel.Width, X1 = -X0, Z0 = T.Front.Z - T.Wheel.Radius, Z1 = T.Rear.Z + T.Wheel.Radius, Top = 2.5;
	for (const DeadIronSim::V3& P : T.Body.Points)
	{
		X0 = FMath::Min(X0, P.x), X1 = FMath::Max(X1, P.x);
		Z0 = FMath::Min(Z0, P.z), Z1 = FMath::Max(Z1, P.z);
		Top = FMath::Max(Top, P.y);
	}
	// The ground there, so the box starts just above it whatever its height.
	const DeadIronSim::V3 S = DITruckFrame::FromUnreal(At);
	const double H = GroundAround(S.y).Height(S.x, S.z);
	const double Base = (H > FDITraceGround::NoGround ? H : S.y) + 0.15;
	const FRotator R(0.f, Yaw, 0.f);
	// Her nose (design -z) is along the actor's +X at Yaw, her right (design +x) along its +Y.
	const FVector Mid = At + R.RotateVector(FVector(-(Z0 + Z1) * 50.0, (X0 + X1) * 50.0, 0.0));
	const FVector Half((Z1 - Z0) * 50.0 + 30.0, (X1 - X0) * 50.0 + 30.0, (Top + 0.2 - 0.15) * 50.0);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DIClearFor), false);
	if (Besides)
	{
		// (15 Dec: a car transporter's box reached over a fully kitted Scout's rear winch, so it was
		// never "clear" behind it and stood beside it, out of its towbar's reach: haul:car-hitched.)
		Params.AddIgnoredActor(Besides);
		TArray<AActor*> Fitted;
		Besides->GetAttachedActors(Fitted, true, true);
		for (const AActor* A : Fitted) Params.AddIgnoredActor(A);
	}
	const FVector Centre(Mid.X, Mid.Y, Base * 100.0 + Half.Z);
	if (!Blocker) return !W->OverlapAnyTestByObjectType(Centre, R.Quaternion(), Objects, FCollisionShape::MakeBox(Half), Params);
	TArray<FOverlapResult> Hits;
	if (!W->OverlapMultiByObjectType(Hits, Centre, R.Quaternion(), Objects, FCollisionShape::MakeBox(Half), Params)) return true;
	Blocker->Reset();
	for (const FOverlapResult& O : Hits)
	{
		if (Blocker->Len() > 300) break;
		*Blocker += FString::Printf(TEXT("%s%s/%s"), Blocker->IsEmpty() ? TEXT("") : TEXT(", "), *GetNameSafe(O.GetActor()), *GetNameSafe(O.GetComponent()));
	}
	return Hits.Num() == 0;
}

bool UDITruckSubsystem::IsRetiredKind(FName Kind)
{
	static const FName Thane(TEXT("thane"));
	return Kind == Thane;
}

const DeadIronSim::TruckSim* UDITruckSubsystem::SimOf(FName Kind)
{
	if (IsRetiredKind(Kind)) return nullptr;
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
	DeadIronSim::HitchSpec::LoadFile(TCHAR_TO_UTF8(*Path), K->Hitch, &Err);
	// (A tracked kind drives on her tracks: Sim/Vehicle/Truck.cpp, Docs/VehicleSim.md "Tracks".)
	if (K->Spec.Trailer && !K->Hitch.IsTrailer)
	{
		UE_LOG(LogDITruck, Warning, TEXT("Truck kind %s is a trailer with no coupling: not ported to the sim yet."), *Kind.ToString());
		Missing.Add(Kind);
		return nullptr;
	}
	// (The kind's tuning and the world's numbers are kept here for as long as her sim is.)
	K->Sim = MakeUnique<DeadIronSim::TruckSim>(K->Spec, Tuning);
	// (Her buoyancy, drag, tyres, brakes, electrics and fuel in water: Sim/Vehicle/Wading.h.)
	if (bWaterLoaded) K->Sim->SetWater(&WaterTune);
	const DeadIronSim::TruckSim* S = K->Sim.Get();
	Kinds.Add(Kind, MoveTemp(K));
	return S;
}

const DeadIronSim::HitchSpec* UDITruckSubsystem::HitchOf(FName Kind)
{
	if (!SimOf(Kind)) return nullptr;
	const TUniquePtr<FKind>* Have = Kinds.Find(Kind);
	return Have ? &(*Have)->Hitch : nullptr;
}

void UDITruckSubsystem::HitchMembers()
{
	Members.clear();
	MemberTrucks.Reset();
	const UDIVehicleUpgradeSubsystem* Upgrades = UDIVehicleUpgradeSubsystem::Get(this);
	for (ADITruck* T : Trucks)
	{
		DeadIronSim::TruckState* S = IsValid(T) ? T->SimState() : nullptr;
		const DeadIronSim::HitchSpec* H = S && T->Sim() ? HitchOf(T->Kind) : nullptr;
		if (!H) continue;
		// (V5) Her own coupling numbers with her towing kits on (underlift, winch bar, tow pack, heavy
		// drawbar, trailer air brakes); on another's underlift or winch bar, her coupling for it.
		if (const DeadIronSim::HitchSpec* Own = Upgrades ? Upgrades->HitchOf(T) : nullptr) H = Own;
		if (T->Hitch.IsTowed) H = &T->Hitch.Towed;
		// (Every truck's own HitchState: a plain truck's is only read once she is put on a tow kit.)
		Members.push_back({S, T->Sim(), H, &T->Hitch});
		MemberTrucks.Add(T);
	}
}

bool UDITruckSubsystem::ToggleHitch(ADITruck* Trailer)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || !IsValid(Trailer)) return false;
	HitchMembers();
	const int32 I = MemberTrucks.IndexOfByKey(Trailer);
	return I != INDEX_NONE && DeadIronSim::HitchToggle(Members, size_t(I));
}

FString UDITruckSubsystem::ToggleTow(ADITruck* Truck)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || !IsValid(Truck)) return TEXT("She can't be towed.");
	HitchMembers();
	const int32 I = MemberTrucks.IndexOfByKey(Truck);
	if (I == INDEX_NONE) return TEXT("She can't be towed.");
	// (Her front tow points, from her kind's tuning: no upgrade moves them.)
	DeadIronSim::Json J;
	const FString Path = DataDir() / (Truck->Kind.ToString() + TEXT(".json"));
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J)) return TEXT("She can't be towed.");
	const std::string Why = DeadIronSim::TowToggle(Members, size_t(I), J);
	if (Why.empty())
	{
		UE_LOG(LogDITruck, Display, TEXT("[DeadIron] tow: %s %s"), *Truck->GetName(), Truck->Hitch.IsTowed ? TEXT("on a tow kit") : TEXT("let down off a tow kit"));
	}
	return UTF8_TO_TCHAR(Why.c_str());
}

ADITruck* UDITruckSubsystem::TowKitNear(const ADITruck* Truck, float Cm)
{
	const UDIVehicleUpgradeSubsystem* Upgrades = UDIVehicleUpgradeSubsystem::Get(this);
	if (!IsValid(Truck) || !Upgrades) return nullptr;
	ADITruck* Best = nullptr;
	double BestD = Cm;
	for (ADITruck* T : Trucks)
	{
		if (!IsValid(T) || T == Truck) continue;
		const DeadIronSim::HitchSpec* H = Upgrades->HitchOf(T);
		if (!H || !(H->HasUnderlift || H->HasWinchBar)) continue;
		const DeadIronSim::V3 P = H->HasUnderlift ? H->Underlift : H->Hook;
		const double D = FVector::Dist(T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(P)), Truck->GetActorLocation());
		if (D < BestD)
		{
			BestD = D;
			Best = T;
		}
	}
	return Best;
}

ADITruck* UDITruckSubsystem::TugOf(const ADITruck* Trailer) const
{
	if (!IsValid(Trailer) || !Trailer->Hitch.Tug) return nullptr;
	for (ADITruck* T : Trucks)
		if (IsValid(T) && T->SimState() == Trailer->Hitch.Tug) return T;
	return nullptr;
}

void UDITruckSubsystem::Register(ADITruck* Truck)
{
	Trucks.AddUnique(Truck);
	// (Her own tick, and so her chase camera and whatever follows her, after the frame's step and draw.)
	if (Truck) Truck->PrimaryActorTick.AddPrerequisite(this, StepTick);
}

void UDITruckSubsystem::Unregister(ADITruck* Truck)
{
	// (Removed in place: the others keep their order, so the stepping order stays the same.)
	Trucks.Remove(Truck);
	if (Truck) Truck->PrimaryActorTick.RemovePrerequisite(this, StepTick);
}

ADITruck* UDITruckSubsystem::Spawn(FName Kind, const FVector& At, float Yaw, FName Name)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || !SimOf(Kind)) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.bDeferConstruction = true;
	if (!Name.IsNone() && !FindObjectFast<AActor>(W->PersistentLevel, Name))
	{
		P.Name = Name;
		P.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(DITruck_Spawn);
	const double T0 = FPlatformTime::Seconds();
	ADITruck* T = W->SpawnActor<ADITruck>(ADITruck::StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), At), P);
	if (!T) return nullptr;
	T->Kind = Kind;
	const double T1 = FPlatformTime::Seconds();
	T->FinishSpawning(FTransform(FRotator(0.f, Yaw, 0.f), At));
	const double T2 = FPlatformTime::Seconds();
	// (Docs/Performance.md "Spawns": a truck stood out mid-play was a 150-170 ms frame in 0.20.2.)
	UE_LOG(LogDITruck, Display, TEXT("[DeadIron] stood a %s in %.1f ms: made %.1f, begun %.1f (built %.1f: model %.1f, body %.1f; the rest of her begin-play and her parts' %.1f)"),
		*Kind.ToString(), (T2 - T0) * 1000.0, (T1 - T0) * 1000.0, (T2 - T1) * 1000.0, T->BuildMs, T->ModelMs, T->BodyMs, (T2 - T1) * 1000.0 - T->BuildMs);
	return T;
}

void UDITruckSubsystem::PreloadVehicles()
{
	if (Preload.IsValid()) return;
	IAssetRegistry* Registry = IAssetRegistry::Get();
	if (!Registry) return;
	// An editor -game run begins play before the registry has scanned (sweep 2: done ~3 s later, so the list was
	// empty and nothing was preloaded; sweep 3: not even begun, so IsLoadingAssets was still false). Wait for the
	// scan to end, once. (A packaged game's registry is the cooked one, read whole at start: no scan to wait for.)
	bool bScanning = Registry->IsLoadingAssets();
#if WITH_EDITOR
	bScanning = bScanning || !Registry->IsSearchAllAssets();
#endif
	if (bScanning)
	{
		if (!PreloadWait.IsValid())
		{
			PreloadWait = Registry->OnFilesLoaded().AddWeakLambda(this, [this]() {
				if (IAssetRegistry* R = IAssetRegistry::Get()) R->OnFilesLoaded().Remove(PreloadWait);
				PreloadWait.Reset();
				PreloadVehicles();
			});
			UE_LOG(LogDITruck, Display, TEXT("[DeadIron] vehicle preload waits for the asset registry's scan"));
		}
		return;
	}
	// Every static mesh under the vehicles' folders (each kind's parts, upgrades, wheels: ADITruck::PartMeshAsset).
	TArray<FAssetData> List;
	Registry->GetAssetsByPath(FName(TEXT("/Game/Vehicles")), List, true);
	TArray<FSoftObjectPath> Paths;
	for (const FAssetData& A : List)
		if (A.AssetClassPath == UStaticMesh::StaticClass()->GetClassPathName()) Paths.Add(A.GetSoftObjectPath());
	if (Paths.IsEmpty())
	{
		UE_LOG(LogDITruck, Warning, TEXT("[DeadIron] vehicle preload found no meshes under /Game/Vehicles: first spawns will load theirs in the frame"));
		return;
	}
	PreloadFrom = FPlatformTime::Seconds();
	const int32 N = Paths.Num();
	Preload = Streamable.RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate::CreateWeakLambda(this, [this, N]() {
		UE_LOG(LogDITruck, Display, TEXT("[DeadIron] every vehicle's meshes loaded in the background: %d in %.1f s"), N, FPlatformTime::Seconds() - PreloadFrom);
	}), FStreamableManager::DefaultAsyncLoadPriority - 100, false); // (below everything else: UE 5.8 names no low priority)
	UE_LOG(LogDITruck, Display, TEXT("[DeadIron] loading every vehicle's meshes in the background (%d), kept while the level plays"), N);
}

TStatId UDITruckSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDITruckSubsystem, STATGROUP_Tickables);
}

void UDITruckSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// (Nothing more: the trucks are stepped and drawn by FDITruckStepTick at the head of the frame.)
}

void FDITruckStepTick::ExecuteTick(float DeltaTime, ELevelTick TickType, ENamedThreads::Type CurrentThread, const FGraphEventRef& MyCompletionGraphEvent)
{
	if (Owner && TickType != LEVELTICK_ViewportsOnly && TickType != LEVELTICK_TimeOnly) Owner->Frame(DeltaTime);
}

void UDITruckSubsystem::StepGroup(TArrayView<ADITruck* const> Group, double Dt, bool bChaos, int32 GroupIndex)
{
	// The water (the estate's burns, lochs and sea, floods in; null on dry levels): Water/DIWaterSubsystem.
	const DeadIronSim::IWater* Water = UDIWaterSubsystem::WaterOf(this);
	if (Water && !bSaidWater)
	{
		bSaidWater = true;
		UE_LOG(LogDITruck, Display, TEXT("[DeadIron] trucks wade in this level's water (%s)"), bWaterLoaded ? TEXT("Dead Iron UE's model, _water.json") : TEXT("Dead Iron's model"));
	}
	struct FStepper
	{
		ADITruck* T = nullptr;
		int32 M = INDEX_NONE;
		DeadIronSim::TruckState* S = nullptr;
		DeadIronSim::IBoards* Boards = nullptr;
		DeadIronSim::IWinch* Winch = nullptr;
		DITruckPhysics::FBodyAccess Body;
		std::vector<DeadIronSim::Obstacle> Others;
	};
	TArray<FStepper, TInlineAllocator<2>> St;
	for (int32 InGroup = 0; InGroup < Group.Num(); InGroup++)
	{
		ADITruck* T = Group[InGroup];
		if (!IsValid(T) || !T->SimState() || !T->Sim()) continue;
		FStepper& F = St.AddDefaulted_GetRef();
		F.T = T;
		// (Her place in Members: from the group's own list on the physics thread, MemberTrucks on the game thread's.)
		F.M = bChaos && StepMembers.IsValidIndex(GroupIndex) && StepMembers[GroupIndex].IsValidIndex(InGroup) ? StepMembers[GroupIndex][InGroup] : MemberTrucks.IndexOfByKey(T);
		F.S = T->SimState();
		if (bChaos)
		{
			F.Body = DITruckPhysics::BodyOf(T);
			// Her pose and velocities are the body's, unless the game has put her somewhere since the last
			// substep (righted, laid on a deck, set by a test): then the body goes there.
			ADITruck::FPhysSync& Sy = T->PhysSync;
			DeadIronSim::TruckState& S = *F.S;
			const bool bMoved = Sy.bWrite || (Sy.bSet && ((S.Pos - Sy.Pos).Length() > 1e-9 || (S.Vel - Sy.Vel).Length() > 1e-9 || (S.AngVel - Sy.AngVel).Length() > 1e-9 ||
											std::fabs(S.Rot.x - Sy.Rot.x) + std::fabs(S.Rot.y - Sy.Rot.y) + std::fabs(S.Rot.z - Sy.Rot.z) + std::fabs(S.Rot.w - Sy.Rot.w) > 1e-9));
			if (bMoved)
			{
				Sy.bWrite = false;
				F.Body.Write(S.Pos, S.Rot, S.Vel, S.AngVel);
				F.Body.Wake();
				T->bResting = false;
				T->StillSubsteps = 0;
			}
			else F.Body.Read(S.Pos, S.Rot, S.Vel, S.AngVel);
		}
		else
		{
			// (As posts: the others as they stand just then; not her own trailer or tug, nor a truck she carries.)
			for (ADITruck* O : Trucks)
			{
				if (O == T || !IsValid(O) || !O->SimState() || !O->Sim() || Group.Contains(O)) continue;
				bool bApart = false;
				for (const IDITruckAfterTick* A : AfterSources) bApart = bApart || A->Apart(T, O);
				if (!bApart) O->Sim()->AsPosts(*O->SimState(), F.Others);
			}
		}
	}
	// (Each small step her pulls start afresh. Recovery's hook sets its own for this small step, then the
	// other sources (the shed's hoist) add theirs; the hitch's are added after.)
	for (FStepper& F : St)
	{
		F.S->Pulls.clear();
		if (Hooks) Hooks->BeforeStep(F.T, F.Boards, F.Winch);
		for (IDITruckPulls* P : PullSources) P->AddPulls(F.T, *F.S, F.S->Pulls);
		if (F.M >= 0 && size_t(F.M) < Members.size() && Members[F.M].Spec) DeadIronSim::HitchForces(Members, size_t(F.M), GroundAround(F.S->Pos.y), F.S->Pulls);
	}
	const bool bGroupFar = bChaos && StepFar.IsValidIndex(GroupIndex) && StepFar[GroupIndex];
	for (FStepper& F : St)
	{
		DeadIronSim::TruckState& S = *F.S;
		if (!bChaos)
		{
			F.T->Sim()->Step(S, Dt, GroundAround(S.Pos.y), Dig, F.Others.empty() ? nullptr : &F.Others, F.Boards, F.Winch, Water);
			continue;
		}
		// Far from everyone: held asleep, her sim paused (no forces, no wheel sweeps, no engine), until someone
		// comes near or something pulls her. (Every truck the director put out on the estate was stepped
		// 240 times a second, 9 Dec: the PR 566 test build ran at 11 fps.)
		ADITruck& Tk = *F.T;
		if (bGroupFar && S.Pulls.empty())
		{
			if (!Tk.bResting || !F.Body.IsSleeping()) F.Body.Sleep();
			S.Vel = S.AngVel = DeadIronSim::V3();
			Tk.bResting = true;
			Tk.StillSubsteps = RestAfter;
			Tk.LastForce = Tk.LastTorque = DeadIronSim::V3();
			ADITruck::FPhysSync& Fs = Tk.PhysSync;
			Fs.Pos = S.Pos, Fs.Rot = S.Rot, Fs.Vel = S.Vel, Fs.AngVel = S.AngVel;
			Fs.bSet = true;
			continue;
		}
		FDITruckWheelProbe Probe;
		Probe.World = GetWorld();
		if (StepIgnores.IsValidIndex(GroupIndex)) Probe.Ignore = StepIgnores[GroupIndex];
		Probe.Ignore.AddUnique(F.T);
		for (const FStepper& O : St) Probe.Ignore.AddUnique(O.T);
		// Resting (Docs/TruckPhysics.md): a truck alone, parked and still for RestAfter substeps is held
		// asleep: Chaos leaves her out of its collision work, her wheels read their last findings, and her
		// sim steps on (engine, fluids, cooling) with her forces kept off her body. Anything that moves her
		// (her controls, a pull, a teleport, Chaos waking her at a touch) wakes her.
		// (Not coupled, towed or held by her drawbar. Every truck has a hitch spec, so the first test of this,
		// "no Spec", never let any truck rest, 9 Dec: park:<kind>:bolt waited for it.)
		const DeadIronSim::HitchState* Hs = F.M >= 0 && size_t(F.M) < Members.size() ? Members[size_t(F.M)].H : nullptr;
		// (Nor carried on a deck or carrying one: a truck kept apart from another (UDIHaulSubsystem::Apart) is in
		// her group's ignores. A Ranger winched home on the Carrier rested as she got there and the deck judged
		// her slid off, 9 Dec, haul:home.)
		const bool bApartFromOne = StepIgnores.IsValidIndex(GroupIndex) && StepIgnores[GroupIndex].Num() > St.Num();
		const bool bLoose = !bApartFromOne && (!Hs || (!Hs->Tug && !Hs->Hand && !Hs->IsTowed && Hs->Slide.Length() < 1e-3));
		const bool bParked = St.Num() == 1 && bLoose && S.Pulls.empty() &&
			S.Throttle < 0.01 && S.HandThrottle < 0.01 && !S.Starter && !S.Engine.Cranking && S.CtisLever == 0 &&
			(S.Handbrake || S.Brake > 0.3 || (!S.Engine.Running && S.Gear != 0));
		const bool bStill = S.Vel.Length() < 0.03 && S.AngVel.Length() < 0.03;
		// (A jack under her pumped, let down, set or taken away, or an axle stand set: her forces change with her standing
		// still. Resting, they were kept off her body: the jack's prompt counted up and she never rose, 17 Dec.)
		const double JackSig = JackSignature(S);
		const bool bJackMoved = std::fabs(JackSig - Tk.JackSig) > 1e-6;
		Tk.JackSig = JackSig;
		if (!bParked || bJackMoved || (Tk.bResting && !F.Body.IsSleeping()) || (!Tk.bResting && !bStill))
		{
			if (Tk.bResting) F.Body.Wake();
			Tk.bResting = false;
			Tk.StillSubsteps = 0;
		}
		else if (!Tk.bResting && ++Tk.StillSubsteps >= RestAfter)
		{
			Tk.bResting = true;
			F.Body.Sleep();
		}
		// (Awake, her body must be too: forces on a sleeping body are lost, and a truck driven off from rest sat
		// there with her engine stalled, 9 Dec, chaos:wayfarer:drive.)
		if (!Tk.bResting && F.Body.IsSleeping())
		{
			F.Body.Wake();
			if (!Tk.bSaidAsleep)
			{
				Tk.bSaidAsleep = true;
				UE_LOG(LogDITruck, Warning, TEXT("%s: her body was asleep while she was awake: woken (%s)"), *Tk.GetName(), F.Body.IsSleeping() ? TEXT("STILL ASLEEP") : TEXT("now awake"));
			}
		}
		Probe.Cache = &Tk.WheelHits;
		Probe.bFromCache = Tk.bResting;
		DeadIronSim::ExternalBody Ext;
		Ext.Probe = &Probe;
		F.T->Sim()->Step(S, Dt, GroundAround(S.Pos.y), Dig, nullptr, F.Boards, F.Winch, Water, &Ext);
		if (!Tk.bResting) F.Body.AddForceTorque(Ext.Force, Ext.Torque);
		// (What a guest's view of her is driven by between corrections: nothing while she rests.)
		F.T->LastForce = Tk.bResting ? DeadIronSim::V3() : Ext.Force;
		F.T->LastTorque = Tk.bResting ? DeadIronSim::V3() : Ext.Torque;
		ADITruck::FPhysSync& Sy = F.T->PhysSync;
		Sy.Pos = S.Pos, Sy.Rot = S.Rot, Sy.Vel = S.Vel, Sy.AngVel = S.AngVel;
		Sy.bSet = true;
	}
}

bool UDITruckSubsystem::AreApart(const AActor* A, const AActor* B) const
{
	FScopeLock Lock(&ApartLock);
	return ApartPairs.Contains(TPair<const AActor*, const AActor*>(A, B));
}

void UDITruckSubsystem::KeepApart()
{
	TSet<FString> Want;
	TSet<TPair<const AActor*, const AActor*>> WantPairs;
	auto Pair = [&](ADITruck* A, ADITruck* B) {
		// (Held kinematic on the deck, she is still a Chaos body, and must not meet her lorry's.)
		if (!IsValid(A) || !IsValid(B) || A == B || !A->InChaos() || !B->InChaos()) return;
		if (A->GetName() > B->GetName()) Swap(A, B);
		const FString Key = A->GetName() + TEXT("|") + B->GetName();
		Want.Add(Key);
		WantPairs.Add(TPair<const AActor*, const AActor*>(A, B));
		WantPairs.Add(TPair<const AActor*, const AActor*>(B, A));
		if (ApartJoints.Contains(Key)) return;
		UPrimitiveComponent* RA = Cast<UPrimitiveComponent>(A->GetRootComponent());
		UPrimitiveComponent* RB = Cast<UPrimitiveComponent>(B->GetRootComponent());
		if (!RA || !RB) return;
		UPhysicsConstraintComponent* J = NewObject<UPhysicsConstraintComponent>(A, FName(*(TEXT("Apart_") + B->GetName())));
		J->SetupAttachment(RA);
		J->RegisterComponent();
		J->SetLinearXLimit(LCM_Free, 0.f);
		J->SetLinearYLimit(LCM_Free, 0.f);
		J->SetLinearZLimit(LCM_Free, 0.f);
		J->SetAngularSwing1Limit(ACM_Free, 0.f);
		J->SetAngularSwing2Limit(ACM_Free, 0.f);
		J->SetAngularTwistLimit(ACM_Free, 0.f);
		J->SetDisableCollision(true);
		J->SetConstrainedComponents(RA, NAME_None, RB, NAME_None);
		ApartJoints.Add(Key, J);
	};
	// A truck and her trailer or tug (the coupling's forces keep them together: Sim/Vehicle/Hitch.h).
	for (const TArray<ADITruck*, TInlineAllocator<2>>& G : StepGroups)
		if (G.Num() == 2) Pair(G[0], G[1]);
	// A carried truck and her lorry (Haul), and anything else an after-tick part keeps apart.
	if (!AfterSources.IsEmpty())
		for (int32 i = 0; i < Trucks.Num(); i++)
			for (int32 k = i + 1; k < Trucks.Num(); k++)
			{
				bool bApart = false;
				for (const IDITruckAfterTick* A : AfterSources) bApart = bApart || A->Apart(Trucks[i].Get(), Trucks[k].Get());
				if (bApart) Pair(Trucks[i].Get(), Trucks[k].Get());
			}
	{
		FScopeLock Lock(&ApartLock);
		ApartPairs = MoveTemp(WantPairs);
	}
	for (auto It = ApartJoints.CreateIterator(); It; ++It)
		if (!Want.Contains(It.Key()))
		{
			if (It.Value()) It.Value()->DestroyComponent();
			It.RemoveCurrent();
		}
}

void UDITruckSubsystem::PhysicsSubstep(double Dt)
{
	UWorld* W = GetWorld();
	if (!W || Dt <= 0) return;
	if (W->GetNetMode() == NM_Client)
	{
		// A guest's view of each truck is a Chaos body too, corrected toward the host's by Unreal's physics
		// replication (predictive interpolation); between corrections it is driven by the host's last
		// forces from her snapshot, so a moving truck does not sag or slow between them.
		FScopeLock Lock(&GuestBodiesLock);
		for (const TWeakObjectPtr<ADITruck>& Wt : GuestBodies)
		{
			ADITruck* T = Wt.Get();
			if (!T || !T->UsesPhysicsBody()) continue;
			const DITruckPhysics::FBodyAccess B = DITruckPhysics::BodyOf(T);
			if (B.Valid() && B.IsDynamic() && (T->LastForce.LengthSq() > 0 || T->LastTorque.LengthSq() > 0)) B.AddForceTorque(T->LastForce, T->LastTorque);
		}
		return;
	}
	if (W->IsPaused())
	{
		// Paused (Esc, alone): her sim waits, but if Chaos still steps her body she is held by her last forces,
		// as a guest's view is, rather than left on gravity alone to sink onto her springs' stops and spring
		// back when play goes on (0.13.0, the person: "hitting esc and then esc again makes the scout bounce").
		for (const TArray<ADITruck*, TInlineAllocator<2>>& Group : StepGroups)
			for (ADITruck* T : Group)
			{
				if (!IsValid(T) || !T->UsesPhysicsBody() || T->bResting) continue;
				const DITruckPhysics::FBodyAccess B = DITruckPhysics::BodyOf(T);
				if (B.Valid() && B.IsDynamic() && !B.IsSleeping()) B.AddForceTorque(T->LastForce, T->LastTorque);
			}
		return;
	}
	for (int32 g = 0; g < StepGroups.Num(); g++)
	{
		const TArray<ADITruck*, TInlineAllocator<2>>& Group = StepGroups[g];
		bool bChaos = !Group.IsEmpty();
		for (ADITruck* T : Group)
		{
			const DITruckPhysics::FBodyAccess B = DITruckPhysics::BodyOf(IsValid(T) ? T : nullptr);
			bChaos = bChaos && IsValid(T) && T->UsesPhysicsBody() && B.Valid() && B.IsDynamic();
		}
		if (bChaos) StepGroup(Group, Dt, true, g);
	}
}

void UDITruckSubsystem::Frame(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (W && W->GetNetMode() == NM_Client)
	{
		FScopeLock Lock(&GuestBodiesLock);
		GuestBodies.Reset();
		for (ADITruck* T : Trucks)
			if (IsValid(T)) GuestBodies.Add(T);
		return;
	}
	if (!W || W->IsPaused()) return;
	const double Dt = 1.0 / TickRate();
	const int32 N = Clock.Advance(double(DeltaTime), Dt, MostTicksAFrame);
	for (int32 i = 0; i < N; i++) StepAll();
	// (0.17.0 playtest, "vehicles overheating so quickly": every 30 s, each running truck's cooling, so a playtest's
	// log says what heated her: "DI COOL" lines.)
	CoolLogIn -= double(DeltaTime);
	if (CoolLogIn <= 0)
	{
		CoolLogIn = 30.0;
		for (ADITruck* T : Trucks)
		{
			const DeadIronSim::TruckState* S = IsValid(T) ? T->SimState() : nullptr;
			if (!S || !S->Engine.Running) continue;
			const auto& Sy = S->Systems;
			UE_LOG(LogDITruck, Display, TEXT("DI COOL %s %s: %.1f C, coolant %.2f, %.0f rpm, %.1f km/h, throttle %.2f, gear %d, shaft %.1f kW, heat in %.1f kW, out %.1f kW, ua %.0f W/K, thermostat %.2f, radiator wear %.2f%s"),
				*T->GetName(), *T->Kind.ToString(), Sy.Temp, Sy.Coolant, S->Engine.Rpm, FMath::Abs(S->Speed) * 3.6, S->Throttle, int32(S->Gear), Sy.ShaftW / 1000.0, Sy.HeatIn / 1000.0,
				Sy.HeatOut / 1000.0, Sy.CoolUa, Sy.ThermoOpen, S->PartWear("radiator"), T->bResting ? TEXT(", resting") : TEXT(""));
		}
	}
	// Each drawn between her last two ticks, by how far into the next one this frame is (Sim/Smooth).
	const float Alpha = float(Clock.Alpha(Dt));
	for (ADITruck* T : Trucks)
		if (IsValid(T)) T->ShowHost(Alpha);
}

void UDITruckSubsystem::MarkFar()
{
	// Where the players are: each one's pawn and camera (the host's and every guest's controller).
	TArray<FVector, TInlineAllocator<8>> Eyes;
	if (UWorld* W = GetWorld())
		for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
			if (const APlayerController* PC = It->Get())
			{
				if (const APawn* P = PC->GetPawn()) Eyes.Add(P->GetActorLocation());
				if (PC->PlayerCameraManager) Eyes.Add(PC->PlayerCameraManager->GetCameraLocation());
			}
	for (ADITruck* T : Trucks)
	{
		if (!IsValid(T)) continue;
		// (No player at all, as in a test with none yet: nobody is far.)
		double Nearest = Eyes.IsEmpty() ? 0.0 : 1e18;
		for (const FVector& E : Eyes) Nearest = FMath::Min(Nearest, FVector::DistSquared(E, T->GetActorLocation()));
		const double M = FMath::Sqrt(Nearest) / 100.0;
		const bool bWas = T->bFar;
		T->bFar = bWas ? M > NearM : M > FarM;
		if (bWas != T->bFar)
		{
			UE_LOG(LogDITruck, Log, TEXT("%s: %s (%.0f m from the nearest player)"), *T->GetName(), T->bFar ? TEXT("far from everyone: held asleep") : TEXT("someone near: awake"), M);
		}
	}
}

void UDITruckSubsystem::StepAll()
{
	TickCount++;
	const int32 N = Substeps();
	const double Dt = 1.0 / (double(TickRate()) * N);
	for (ADITruck* T : Trucks)
		if (IsValid(T)) T->BeginSimTick();
	// The trailers (Sim/Vehicle/Hitch.h): coupled by nearness, their heads sliding home, their brakes
	// the towing truck's (after her controls are in, so the truck's pedal reaches her trailer).
	HitchMembers();
	DeadIronSim::HitchTick(Members, 1.0 / double(TickRate()));
	if (Hooks) Hooks->BeginTick(1.0 / double(TickRate()), Dig);
	// (Game thread: what the pulls read from the physics thread made ready: IDITruckPulls.)
	for (IDITruckPulls* P : PullSources) P->PrepareStep();
	// The hitch groups, in Dead Iron's order: a truck and the trailer she tows step together, small step by
	// small step, the coupling's force worked out for both from where both are before either moves
	// (HitchStepOrder). Kept for the physics substeps (PhysicsSubstep), which step the Chaos bodies.
	StepGroups.Reset();
	StepIgnores.Reset();
	StepMembers.Reset();
	StepFar.Reset();
	MarkFar();
	for (const std::vector<size_t>& G : DeadIronSim::HitchStepOrder(Members))
	{
		TArray<ADITruck*, TInlineAllocator<2>>& Group = StepGroups.AddDefaulted_GetRef();
		TArray<int32, TInlineAllocator<2>>& Ms = StepMembers.AddDefaulted_GetRef();
		bool bFar = true;
		for (size_t i : G)
		{
			Group.Add(MemberTrucks[int32(i)]);
			Ms.Add(int32(i));
			bFar = bFar && IsValid(MemberTrucks[int32(i)]) && MemberTrucks[int32(i)]->bFar;
		}
		StepFar.Add(bFar);
		TArray<const AActor*, TInlineAllocator<4>>& Ig = StepIgnores.AddDefaulted_GetRef();
		for (ADITruck* T : Group) Ig.AddUnique(T);
		if (!AfterSources.IsEmpty())
			for (ADITruck* T : Group)
				for (ADITruck* O : Trucks)
				{
					if (!IsValid(O) || O == T) continue;
					bool bApart = false;
					for (const IDITruckAfterTick* A : AfterSources) bApart = bApart || A->Apart(T, O);
					if (bApart) Ig.AddUnique(O);
				}
	}
	KeepApart();
	// Those with no Chaos body (no model built yet, or held still by a test) are stepped here, as Dead Iron
	// steps them: each takes her four small steps, meeting the others as posts.
	for (const TArray<ADITruck*, TInlineAllocator<2>>& Group : StepGroups)
	{
		bool bChaos = true;
		for (ADITruck* T : Group) bChaos = bChaos && IsValid(T) && T->UsesPhysicsBody();
		if (bChaos) continue;
		for (int32 k = 0; k < N; k++) StepGroup(Group, Dt, false);
	}
	if (Hooks) Hooks->EndTick(1.0 / double(TickRate()));
	for (IDITruckAfterTick* A : AfterSources) A->AfterTick(1.0 / double(TickRate()));
	// (Again: a truck taken onto a deck this tick is kept apart from her lorry before Chaos next steps, not a
	// tick later. Laid at the ramps' foot, in the ramps' boxes, the Carrier was thrown 290 m up, 9 Dec.)
	if (!AfterSources.IsEmpty()) KeepApart();
	for (ADITruck* T : Trucks)
		if (IsValid(T)) T->EndSimTick(int32(TickCount));
}
