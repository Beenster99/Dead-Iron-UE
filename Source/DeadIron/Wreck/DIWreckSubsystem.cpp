#include "Wreck/DIWreckSubsystem.h"

#include "Loop/DIStoresSubsystem.h"

#include <algorithm>
#include <cmath>

#include "Components/StaticMeshComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Director/DIDirectorSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "Game/DICharacter.h"
#include "Game/DISaveGames.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Map/DIEstate.h"
#include "Misc/Paths.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Condition/Condition.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Map/EstateGround.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Workshop/Finish.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"
#include "Wreck/DIBeacon.h"
#include "Wreck/DISurveyHands.h"
#include "Wreck/DIWreckLog.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Sim/Recovery/Recovery.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Vehicle/DITruckFrame.h"

const FName UDIWreckSubsystem::SurveyedKey(TEXT("surveyed"));

namespace
{
FString Un(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
std::string Std(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
// How near (cm) a surveyor must be to the part they survey.
constexpr float SurveyNear = 450.f;
} // namespace

// The barns' walls, as the estate's ground hands them to the trucks.
class UDIWreckSubsystem::FWalls final : public DeadIronSim::IObstacleSource
{
public:
	explicit FWalls(const UDIWreckSubsystem& In) : Owner(In) {}
	virtual void ObstaclesNear(double X, double Z, double R, std::vector<DeadIronSim::Obstacle>& Out) const override
	{
		for (const FBarn& B : Owner.Barns)
			for (const DeadIronWreck::Circle& C : B.Walls)
				if (std::fabs(C.X - X) < R + C.R && std::fabs(C.Z - Z) < R + C.R) Out.push_back({C.X, C.Z, C.R});
	}

private:
	const UDIWreckSubsystem& Owner;
};

UDIWreckSubsystem::~UDIWreckSubsystem() = default;

UDIWreckSubsystem* UDIWreckSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIWreckSubsystem>() : nullptr;
}

bool UDIWreckSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIWreckSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWreckSubsystem, STATGROUP_Tickables); }

void UDIWreckSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	std::string Err;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Wreck/wreck.json"));
	DeadIronSim::Json J;
	if (DeadIronSim::Json::ParseFile(Std(Path), J, &Err))
	{
		Tu.Read(J);
		if (const DeadIronSim::Json* S = J.Get("survey")) St.Read(*S);
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] wreck: %s"), *Un(Err));
	}
	{
		std::string JErr;
		const FString JobPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Wreck/jobsheet.json"));
		if (!JobTu.LoadFile(Std(JobPath), &JErr))
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] job sheet: %s"), *Un(JErr));
		}
	}
	Walls = MakeShared<FWalls>(*this);
	// The surveys of the director's wrecks, in the host's save (section "wreck").
	static bool bSection = false;
	if (!bSection)
	{
		bSection = true;
		UDISaveGames::RegisterSection(TEXT("wreck"),
			[](UWorld* W, TArray<uint8>& Out) { if (UDIWreckSubsystem* S = Get(W)) S->SaveTo(Out); },
			[](UWorld* W, const TArray<uint8>& In) { if (UDIWreckSubsystem* S = Get(W)) S->LoadFrom(In); });
		// [Bikes M6] The team's beacons and route notes.
		UDISaveGames::RegisterSection(TEXT("beacons"), [](UWorld* W, TArray<uint8>& Out) { ADIBeacon::SaveAll(W, Out); },
			[](UWorld* W, const TArray<uint8>& In) { ADIBeacon::LoadAll(W, In); });
	}
}

void UDIWreckSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<AActor> It(&InWorld); It; ++It) Arrived.Add(*It);
	if (InWorld.GetNetMode() != NM_Client)
		if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(&InWorld))
		{
			// The rumoured wreck's goal (Data/Director "rumouredWreck"): enough of it surveyed.
			TWeakObjectPtr<UDIWreckSubsystem> Self(this);
			TWeakObjectPtr<UDIContractSubsystem> ConW(Con);
			Con->SetCustomFacts(SurveyedKey, [Self, ConW](const DeadIronContracts::Contract&, const DeadIronContracts::Goal& G) {
				const ADITruck* T = ConW.IsValid() ? ConW->HostTruckOf(Un(G.Who)) : nullptr;
				return Self.IsValid() && T && Self->HostSurveyed(T);
			});
		}
}

void UDIWreckSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
	{
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
		if (bWallsHooked)
			if (ADIEstate* E = ADIEstate::Find(W))
				if (DeadIronSim::FEstateGround* G = E->MutableGround()) G->RemoveObstacleSource(Walls.Get());
	}
	bWallsHooked = false;
	Super::Deinitialize();
}

void UDIWreckSubsystem::FitOut(AActor* A)
{
	if (ADICharacter* P = Cast<ADICharacter>(A))
	{
		if (P->FindComponentByClass<UDISurveyHands>()) return;
		UDISurveyHands* H = NewObject<UDISurveyHands>(P, TEXT("SurveyHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
		// [Bikes M6] Beacons and route notes, from the clipboard too.
		UDIBeaconHands* B = NewObject<UDIBeaconHands>(P, TEXT("BeaconHands"));
		P->AddInstanceComponent(B);
		B->RegisterComponent();
	}
}

void UDIWreckSubsystem::Tick(float DeltaTime)
{
	if (Arrived.Num() > 0)
	{
		TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
		Arrived.Reset();
		for (const TWeakObjectPtr<AActor>& A : Now)
			if (A.IsValid()) FitOut(A.Get());
	}
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	for (FMade& M : Made)
		if (!M.bDone && M.Truck.IsValid()) HostApply(M);
	Made.RemoveAll([](const FMade& M) { return !M.Truck.IsValid(); });
	HostTickLogs(DeltaTime);
}

double UDIWreckSubsystem::FoundWithin(const FString& Lie) const
{
	DeadIronWreck::Lie L;
	DeadIronWreck::LieByName(Std(Lie), L);
	return Tu.Of(L).FoundWithin;
}

void UDIWreckSubsystem::HookWalls()
{
	if (bWallsHooked) return;
	if (ADIEstate* E = ADIEstate::Find(this))
		if (DeadIronSim::FEstateGround* G = E->MutableGround())
		{
			G->AddObstacleSource(Walls.Get());
			bWallsHooked = true;
		}
	if (!bWallsHooked)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] wreck: no estate ground here; a barn's walls won't stop a truck."));
	}
}

void UDIWreckSubsystem::HostMake(ADITruck* Truck, int32 Deal, const FString& Lie, uint32 Seed, double OutX, double OutZ)
{
	if (!Truck) return;
	FMade M;
	M.Truck = Truck;
	M.Deal = Deal;
	M.Seed = Seed;
	DeadIronWreck::LieByName(Std(Lie), M.Lie);
	// Old, whatever its lie (before her teardown starts: her rust, and how long her bolts take).
	// (Her teardown is fitted a tick after she's stood: build 29's director:wreck-dealt found her at the yard's
	// new-truck age, as this found none to age yet. Fitted out now, aged, if she has none.)
	if (UDITeardownComponent* T = Truck->FindComponentByClass<UDITeardownComponent>())
	{
		if (!T->HasStarted()) T->Age = float(Tu.Age);
	}
	else if (UDIWorkshopSubsystem* Work = UDIWorkshopSubsystem::Get(this))
		Work->HostFitOutAged(Truck, float(Tu.Age));
	// A barn over it, its open front to the track (she was stood facing out of it: the director's Stand).
	if (M.Lie == DeadIronWreck::Lie::Barn && !BarnOf(Deal))
	{
		const FVector At = Truck->GetActorLocation();
		const DeadIronWreck::Barn B = DeadIronWreck::BarnFor(At.X / 100.0, At.Y / 100.0, OutX, OutZ, Tu.Barn);
		FBarn Bn;
		Bn.Deal = Deal;
		Bn.Walls = B.Walls;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Un(Tu.Barn.Asset), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
		const double GroundZ = Dir ? Dir->GroundAt(B.X, B.Z).Z : At.Z;
		if (Mesh)
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const FTransform Where(FRotator(0.0, B.Yaw, 0.0), FVector(B.X * 100.0, B.Z * 100.0, GroundZ - Tu.Barn.Sink * 100.0));
			if (AStaticMeshActor* A = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Where, SP))
			{
				UStaticMeshComponent* C = A->GetStaticMeshComponent();
				C->SetMobility(EComponentMobility::Movable);
				C->SetStaticMesh(Mesh);
				C->SetCollisionProfileName(TEXT("BlockAll"));
				C->SetIsReplicated(true);
				A->SetReplicates(true);
				A->Tags.Add(FName(TEXT("DIWreckBarn")));
				Bn.Actor = A;
			}
		}
		else
		{
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] wreck: %s is missing (Tools/env/ue_import_env.py farm.lean_to): no shed over deal %d's wreck."), *Un(Tu.Barn.Asset), Deal);
		}
		Barns.Add(Bn);
		HookWalls();
	}
	Made.Add(M);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] wreck: deal %d lies %s."), Deal, *Lie);
	// A fallen tree across it, on some (by its lie's chance).
	if (DeadIronWreck::HasLog(M.Lie, Seed, Tu.Log)) HostDropLog(Truck, Deal, Seed);
}

bool UDIWreckSubsystem::HostIsDone(const ADITruck* Truck) const
{
	for (const FMade& M : Made)
		if (M.Truck.Get() == Truck) return M.bDone;
	return false;
}

AActor* UDIWreckSubsystem::BarnOf(int32 Deal) const
{
	for (const FBarn& B : Barns)
		if (B.Deal == Deal) return B.Actor.Get();
	return nullptr;
}

void UDIWreckSubsystem::HostForget(int32 Deal)
{
	for (FLog& L : Logs)
		if (L.Deal == Deal) L.bForgotten = true;
	Surveys.erase("dir-" + std::to_string(Deal));
	Made.RemoveAll([Deal](const FMade& M) { return M.Deal == Deal; });
}

void UDIWreckSubsystem::HostApply(FMade& M)
{
	ADITruck* Truck = M.Truck.Get();
	UDITeardownComponent* T = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = T ? T->Reg() : nullptr;
	if (T && !T->HasStarted()) T->Age = float(Tu.Age);
	if (!T || !R || !T->HasStarted() || !Truck->SimState()) return;
	M.bDone = true;
	using DeadIronWreck::Lie;
	const FVector At = Truck->GetActorLocation();
	const double X = At.X / 100.0, Z = At.Y / 100.0;
	std::vector<std::string> Gone;
	for (const DeadIronWorkshop::Place& P : R->Places)
		if (T->IsGone(FName(Un(P.Id)))) Gone.push_back(P.Id);
	auto Counted = [this, R](const std::string& Id) {
		const DeadIronWorkshop::Place* P = R->Find(Id);
		return P && P->Mass >= St.MinKg;
	};
	// In sections: some parts lying round about, some gone.
	if (M.Lie == Lie::Sections)
	{
		const UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
		for (const DeadIronWreck::Piece& P : DeadIronWreck::Sections(*R, Gone, M.Seed, Tu.Of(Lie::Sections), Tu, X, Z))
		{
			ADILoosePart* L = nullptr;
			if (!T->HostStrip(FName(Un(P.Id)), P.bLying, L).IsEmpty()) continue;
			if (Counted(P.Id)) ++M.Off;
			if (L)
			{
				const FVector Ground = Dir ? Dir->GroundAt(P.X, P.Z) : FVector(P.X * 100.0, P.Z * 100.0, At.Z);
				L->HostPutDown(FTransform(FRotator(0.0, P.Yaw, 0.0), Ground));
			}
		}
	}
	// Burnt out: the glass, rubber and canvas gone.
	if (M.Lie == Lie::Fire)
		for (const std::string& Id : DeadIronWreck::BurntAway(*R, Gone, Tu))
		{
			ADILoosePart* L = nullptr;
			if (T->HostStrip(FName(Un(Id)), false, L).IsEmpty() && Counted(Id)) ++M.Off;
		}
	// Every part's finish as it lay.
	if (M.Lie == Lie::Fire || M.Lie == Lie::Flood || M.Lie == Lie::Buried)
	{
		for (const FName Part : T->HostFinishedParts())
			if (DeadIronWorkshop::PartFinish* F = T->HostFinishFor(Part))
			{
				const std::string Id = DIPartIds::Std(Part);
				const double U = DeadIronWreck::PartLuck(M.Seed, Id);
				if (M.Lie == Lie::Fire) DeadIronWreck::Burn(*F, U, DeadIronCondition::Holey(Id, "paint"));
				else if (M.Lie == Lie::Flood) DeadIronWreck::Silt(*F, U, DeadIronWreck::Low(Id));
				else DeadIronWreck::Bury(*F, U, DeadIronWreck::Low(Id));
			}
		T->HostFinishChanged();
	}
	// Buried: sunk to her axles (rolling her out brings her up: the truck sim's own sinking).
	if (M.Lie == Lie::Buried)
		for (DeadIronSim::WheelState& Wh : Truck->SimState()->Wheels) Wh.Sink = std::max(Wh.Sink, Tu.Of(Lie::Buried).Sink);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] wreck: deal %d is %s (%d parts off it)."), M.Deal, *Un(DeadIronWreck::LieWords(M.Lie)), M.Off);
}

// ---- a fallen tree ----

bool UDIWreckSubsystem::HostDropLog(ADITruck* Truck, int32 Deal, uint32 Seed)
{
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if (!Truck || !R || LogOf(Truck)) return false;
	// A spare anchor nobody's tree has.
	int32 Free = -1;
	for (int32 I = 0; I < UDIRecoverySubsystem::SpareAnchors && Free < 0; I++)
	{
		bool bUsed = false;
		for (const FLog& L : Logs)
			if (L.Actor.IsValid() && L.Actor->Anchor == I) bUsed = true;
		if (!bUsed) Free = I;
	}
	if (Free < 0)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] wreck: no spare anchor left for a fallen tree on deal %d's wreck."), Deal);
		return false;
	}
	const FString Asset = Un(Tu.Log.Asset);
	if (!LoadObject<UStaticMesh>(nullptr, *Asset, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] wreck: %s is missing (Tools/map/ue_foliage.py): no fallen tree on deal %d's wreck."), *Asset, Deal);
		return false;
	}
	const FVector At = Truck->GetActorLocation();
	FLog L;
	L.Deal = Deal;
	L.Truck = Truck;
	L.WreckX = At.X / 100.0;
	L.WreckZ = At.Y / 100.0;
	L.G = DeadIronWreck::LogOver(L.WreckX, L.WreckZ, FMath::DegreesToRadians(Truck->GetActorRotation().Yaw), Seed, Tu.Log);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIWreckLog* A = GetWorld()->SpawnActor<ADIWreckLog>(ADIWreckLog::StaticClass(), FTransform(At), SP);
	if (!A) return false;
	A->HostSet(Free, Asset);
	L.Actor = A;
	HostPutLog(L);
	Logs.Add(L);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] wreck: a fallen tree lies across deal %d's wreck (anchor %d)."), Deal, Free);
	return true;
}

void UDIWreckSubsystem::HostPutLog(FLog& L)
{
	ADIWreckLog* A = L.Actor.Get();
	if (!A) return;
	const DeadIronWreck::LogTuning& T = Tu.Log;
	const UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
	auto GroundZ = [Dir](double X, double Z, double Else) { return Dir ? Dir->GroundAt(X, Z).Z : Else; };
	const double RootZ = GroundZ(L.G.X, L.G.Z, L.Truck.IsValid() ? L.Truck->GetActorLocation().Z : A->GetActorLocation().Z);
	const double Pitch = DeadIronWreck::LogPitch(L.G, L.WreckX, L.WreckZ, T);
	// The tree's mesh stands up its +Z from its root: laid down along its yaw, raised by its pitch.
	A->SetActorLocationAndRotation(FVector(L.G.X * 100.0, L.G.Z * 100.0, RootZ - 10.0),
		FRotator(-90.0 + FMath::RadiansToDegrees(Pitch), FMath::RadiansToDegrees(L.G.Yaw), 0.0));
	const double HookY = (RootZ / 100.0) + T.HookHeight + L.G.Hook * std::tan(Pitch);
	A->HookAt = FVector(L.G.HookX(), HookY, L.G.HookZ());
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this)) R->PlaceAnchor(A->Anchor, A->HookAt.X, A->HookAt.Z, A->HookAt.Y);
}

UDIWreckSubsystem::FLog* UDIWreckSubsystem::LogOf(const ADITruck* Truck)
{
	for (FLog& L : Logs)
		if (L.Truck.Get() == Truck && L.Actor.IsValid()) return &L;
	return nullptr;
}

const UDIWreckSubsystem::FLog* UDIWreckSubsystem::LogOf(const ADITruck* Truck) const
{
	for (const FLog& L : Logs)
		if (L.Truck.Get() == Truck && L.Actor.IsValid()) return &L;
	return nullptr;
}

bool UDIWreckSubsystem::HostPinned(const ADITruck* Truck) const
{
	const FLog* L = Truck ? LogOf(Truck) : nullptr;
	return L && L->bAcross;
}

ADIWreckLog* UDIWreckSubsystem::LogOn(const ADITruck* Truck) const
{
	const FLog* L = Truck ? LogOf(Truck) : nullptr;
	return L ? L->Actor.Get() : nullptr;
}

double UDIWreckSubsystem::HostPullLog(const ADITruck* Truck, double FromX, double FromZ, double Tension, double Dt)
{
	FLog* L = LogOf(Truck);
	if (!L) return 0;
	const double Moved = DeadIronWreck::Drag(L->G, FromX, FromZ, Tension, Dt, Tu.Log);
	if (Moved > 0)
	{
		const bool bWas = L->bAcross;
		L->bAcross = DeadIronWreck::Across(L->G, L->WreckX, L->WreckZ, Tu.Log);
		HostPutLog(*L);
		if (bWas && !L->bAcross) { UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] wreck: the fallen tree is off deal %d's wreck."), L->Deal); }
	}
	return Moved;
}

void UDIWreckSubsystem::HostTickLogs(float Dt)
{
	if (Logs.Num() == 0) return;
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	DeadIronSim::RecoveryWorld* RW = R ? R->World() : nullptr;
	for (FLog& L : Logs)
	{
		ADITruck* Wreck = L.Truck.Get();
		ADIWreckLog* A = L.Actor.Get();
		if (!A) continue;
		// A winch's hook on it (or the block of a strap round it) drags it toward her fairlead.
		if (RW && Trucks)
			for (ADITruck* T : Trucks->All())
				for (int32 Which = 0; IsValid(T) && Which < 2; Which++)
				{
					const int32 Slot = R->WinchSlot(T, Which);
					const DeadIronSim::WinchState* W = Slot >= 0 ? RW->Winch(Slot) : nullptr;
					if (!W || W->Hook != DeadIronSim::EHook::Anchored || W->On.Anchor != A->Anchor || W->Tension <= 0) continue;
					FVector F;
					if (W->Via >= 0) F = FVector(W->ViaAt.x * 100.0, W->ViaAt.z * 100.0, 0.0);
					else if (!R->Fairlead(T, F, Which)) continue;
					HostPullLog(Wreck, F.X / 100.0, F.Y / 100.0, W->Tension, Dt);
				}
		// While it lies across her, she stays where she is (up and down she still settles).
		DeadIronSim::TruckState* S = Wreck ? Wreck->SimState() : nullptr;
		if (S && L.bAcross)
		{
			if (!L.bPinSet)
			{
				L.bPinSet = true;
				L.PinX = S->Pos.x;
				L.PinZ = S->Pos.z;
			}
			S->Pos.x = L.PinX;
			S->Pos.z = L.PinZ;
			S->Vel.x = 0;
			S->Vel.z = 0;
			S->AngVel.y = 0;
		}
	}
	// A tree whose wreck is gone, or that's off a wreck the director has finished with, goes (its anchor freed).
	for (int32 I = Logs.Num() - 1; I >= 0; I--)
	{
		FLog& L = Logs[I];
		if (L.Actor.IsValid() && L.Truck.IsValid() && !(L.bForgotten && !L.bAcross)) continue;
		if (ADIWreckLog* A = L.Actor.Get()) A->Destroy();
		Logs.RemoveAt(I);
	}
}

// ---- surveying ----

FString UDIWreckSubsystem::HostKeyOf(const ADITruck* Truck) const { return Un(KeyOf(Truck)); }

ADITruck* UDIWreckSubsystem::HostTruckOfKey(const FString& Key) const
{
	for (const FMade& M : Made)
		if (M.Truck.IsValid() && Un("dir-" + std::to_string(M.Deal)) == Key) return M.Truck.Get();
	if (const UDITruckSubsystem* TS = UDITruckSubsystem::Get(this))
		for (ADITruck* T : TS->AllTrucks())
			if (IsValid(T) && T->GetName() == Key) return T;
	return nullptr;
}

std::string UDIWreckSubsystem::KeyOf(const ADITruck* Truck) const
{
	for (const FMade& M : Made)
		if (M.Truck.Get() == Truck) return "dir-" + std::to_string(M.Deal);
	return Truck ? Std(Truck->GetName()) : std::string();
}

int32 UDIWreckSubsystem::OffOf(const ADITruck* Truck) const
{
	for (const FMade& M : Made)
		if (M.Truck.Get() == Truck) return M.Off;
	return 0;
}

bool UDIWreckSubsystem::Counts(const ADITruck* Truck, FName Part) const
{
	const UDITeardownComponent* T = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = T ? T->Reg() : nullptr;
	const DeadIronWorkshop::Place* P = R ? R->Find(DIPartIds::Std(Part)) : nullptr;
	return P && !T->IsGone(Part) && P->Upgrade.empty() && !P->bLeftOff && P->Mass >= St.MinKg;
}

bool UDIWreckSubsystem::LookOf(ADITruck* Truck, FName Part, DeadIronSurvey::PartLook& Out) const
{
	UDITeardownComponent* T = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = T ? T->Reg() : nullptr;
	const std::string Id = DIPartIds::Std(Part);
	const DeadIronWorkshop::Place* P = R ? R->Find(Id) : nullptr;
	if (!P || !Counts(Truck, Part)) return false;
	Out = DeadIronSurvey::PartLook();
	Out.Id = Id;
	Out.Label = P->Label.empty() ? Id : P->Label;
	Out.Mass = P->Mass;
	if (const DeadIronWorkshop::PartFinish* F = T->HostFinishFor(Part))
	{
		Out.Rust = F->Rust;
		Out.Holes = F->Holes;
		Out.Bend = F->Bend;
		Out.Grime = F->Grime;
		for (const DeadIronCondition::PartDent& D : F->Dents) Out.DentDepth += D.Depth;
	}
	if (const DeadIronSim::TruckState* S = Truck->SimState())
		if (const DeadIronSim::FittedPart* Fp = S->FitIn(R->SimSlot(Id).c_str()))
		{
			Out.Wear = Fp->Wear;
			for (const auto& Fa : Fp->Faults)
				if (Fa.Amount > 0) ++Out.Faults;
		}
	const DeadIronShop::Item* It = UDIShopSubsystem::Catalogue().ForPlace(Std(T->Kind().ToString().ToLower()), Id);
	Out.New = It ? It->Price : std::max(2, int(std::lround(P->Mass * 0.5)));
	return true;
}

void UDIWreckSubsystem::LooksOf(ADITruck* Truck, std::vector<DeadIronSurvey::PartLook>& Out) const
{
	Out.clear();
	const UDITeardownComponent* T = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = T ? T->Reg() : nullptr;
	if (!R) return;
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		DeadIronSurvey::PartLook L;
		if (LookOf(Truck, FName(Un(P.Id)), L)) Out.push_back(L);
	}
}

void UDIWreckSubsystem::HostSaleLook(ADITruck* Truck, std::vector<DeadIronSurvey::PartLook>& Parts, int32& Off) const
{
	LooksOf(Truck, Parts);
	Off = 0;
	const UDITeardownComponent* T = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = T ? T->Reg() : nullptr;
	if (!R) return;
	// (As Counts, but gone: a part the survey would count that is off her, lying apart, sold or never found.)
	for (const DeadIronWorkshop::Place& P : R->Places)
		if (P.Upgrade.empty() && !P.bLeftOff && P.Mass >= St.MinKg && T->IsGone(FName(Un(P.Id)))) ++Off;
}

DeadIronSurvey::Summary UDIWreckSubsystem::HostSummary(ADITruck* Truck) const
{
	std::vector<DeadIronSurvey::PartLook> Parts;
	LooksOf(Truck, Parts);
	const auto It = Surveys.find(KeyOf(Truck));
	static const std::map<std::string, DeadIronSurvey::Grade> None;
	return DeadIronSurvey::Sum(Parts, It != Surveys.end() ? It->second : None, OffOf(Truck), St);
}

FString UDIWreckSubsystem::HostShortLine(ADITruck* Truck) const
{
	const auto It = Surveys.find(KeyOf(Truck));
	if (It == Surveys.end() || It->second.empty()) return FString();
	FString Line = Un(DeadIronSurvey::ShortLine(HostSummary(Truck)));
	// (Game loop L3) The verdict's advice, once there is one.
	DeadIronLoop::Verdict V;
	if (const UDIStoresSubsystem* Stores = UDIStoresSubsystem::Get(this); Stores && Stores->HostVerdict(Truck, V)) Line += TEXT(", ") + Un(DeadIronLoop::ShortWords(V));
	return Line;
}

bool UDIWreckSubsystem::HostSurveyed(const ADITruck* Truck) const
{
	const auto It = Surveys.find(KeyOf(Truck));
	if (It == Surveys.end() || It->second.empty()) return false;
	return HostSummary(const_cast<ADITruck*>(Truck)).bAdvice;
}

bool UDIWreckSubsystem::HostGradeOf(const ADITruck* Truck, FName Part, DeadIronSurvey::Grade& Out) const
{
	const auto It = Surveys.find(KeyOf(Truck));
	if (It == Surveys.end()) return false;
	const auto G = It->second.find(DIPartIds::Std(Part));
	if (G == It->second.end()) return false;
	Out = G->second;
	return true;
}

TArray<FName> UDIWreckSubsystem::HostSurveyParts(ADITruck* Truck) const
{
	std::vector<DeadIronSurvey::PartLook> Parts;
	LooksOf(Truck, Parts);
	TArray<FName> Out;
	for (const DeadIronSurvey::PartLook& P : Parts) Out.Add(FName(Un(P.Id)));
	return Out;
}

bool UDIWreckSubsystem::HostSurvey(APawn* By, ADITruck* Truck, FName Part, FString& Said, bool bHandsOff)
{
	const UDIKitComponent* K = UDIKitComponent::Of(By);
	const ADIKitItem* Held = K ? K->Carrying() : nullptr;
	if (!bHandsOff && (!Held || Held->Kind() != UDIDiagnosisSubsystem::ClipboardKind))
	{
		Said = TEXT("Take the clipboard from beside the fault-finding board to survey a wreck.");
		return false;
	}
	UDITeardownComponent* T = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const UStaticMeshComponent* C = T ? T->MeshOf(Part) : nullptr;
	if (!C || (!bHandsOff && (!By || FVector::Dist(By->GetActorLocation(), C->Bounds.Origin) > SurveyNear + C->Bounds.SphereRadius)))
	{
		Said = TEXT("Get up close to it to survey it.");
		return false;
	}
	DeadIronSurvey::PartLook L;
	if (!LookOf(Truck, Part, L))
	{
		Said = TEXT("Too small to bother with on the survey: look at the bigger parts.");
		return false;
	}
	const DeadIronSurvey::Grade G = DeadIronSurvey::GradeOf(L, St);
	Surveys[KeyOf(Truck)][L.Id] = G;
	// (Surveyed enough for advice: its kind is discovered, so its section goes in the parts book, its manual on
	// the shelf and its chart on the board, and everyone is told if it is new. Docs/Discovery.md.)
	if (HostSurveyed(Truck))
		if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(this)) Con->HostMarkSurveyed(Truck->Kind);
	const DeadIronSurvey::Summary Sum = HostSummary(Truck);
	Said = Un(DeadIronSurvey::PartLine(L, G, St) + " " + DeadIronSurvey::SummaryLine(Sum));
	// (V3 M9, Docs/V3.md) Surveyed enough to read its story (the Surveyor III's wreck stories): "long dry storage".
	if (Sum.bAdvice)
		if (const UDIFixComponent* FC = Truck->FindComponentByClass<UDIFixComponent>(); FC && !FC->WreckStory.IsEmpty())
			Said += TEXT(" By the look of it: ") + FC->WreckStory.Left(1).ToLower() + FC->WreckStory.Mid(1) + TEXT(".");
	// (Game loop L3, Docs/RestoreOrBreak.md) Once enough is surveyed: restore it, break it for parts, or sell it as found.
	if (const UDIStoresSubsystem* Stores = UDIStoresSubsystem::Get(this))
		if (const FString Verdict = Stores->HostVerdictWords(Truck); !Verdict.IsEmpty()) Said += TEXT(" ") + Verdict;
	if (HostPinned(Truck)) Said += TEXT(" A fallen tree lies across it: winch the tree off before you move it.");
	// [Bikes M6] Surveyed enough: the job sheet is written (and pinned to its card on the noticeboard). Once, the first
	// time; it is rewritten as more is surveyed, quietly.
	if (Sum.bAdvice)
	{
		const std::string Key = KeyOf(Truck);
		const bool bNew = Sheets.find(Key) == Sheets.end();
		Sheets.erase(Key);
		const TArray<FString> Lines = HostJobLines(Truck);
		if (bNew && Lines.Num() > 2) Said += TEXT(" Job sheet written (on its card on the noticeboard): ") + Lines[1] + TEXT(".");
		if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(this)) Con->HostRefreshViews();
	}
	return true;
}

void UDIWreckSubsystem::ReadFleet()
{
	if (bFleetRead) return;
	bFleetRead = true;
	// Every kind a yard can order (a find-only kind only once the team has one: not on the sheet yet).
	DeadIronSim::Json K;
	const FString KindsPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles/kinds.json"));
	if (!DeadIronSim::Json::ParseFile(Std(KindsPath), K)) return;
	const DeadIronSim::Json* Kinds = K.Get("kinds");
	if (!Kinds || !Kinds->IsObject()) return;
	for (const auto& KV : Kinds->O)
	{
		DeadIronWreck::Hauler H;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sim/Vehicles") / (Un(KV.first) + TEXT(".json")));
		if (!DeadIronWreck::ReadHauler(Std(Path), KV.first, H)) continue;
		// (Its figures are kept even when find-only, so a found one's own weight and length are known; it is not
		// offered as a hauler.)
		if (KV.second.Bool("findOnly")) H.WinchPull = 0, H.bDeck = false;
		Fleet.push_back(H);
	}
}

DeadIronWreck::JobSite UDIWreckSubsystem::SiteOf(const ADITruck* Truck) const
{
	DeadIronWreck::JobSite S;
	S.Kind = Std(Truck->Kind.ToString());
	if (const DeadIronSim::TruckState* St0 = Truck->SimState())
	{
		if (St0->Spec) S.MassNow = St0->Spec->Mass - St0->MassOff;
		for (const DeadIronSim::WheelState& W : St0->Wheels)
		{
			S.SinkM = std::max(S.SinkM, W.Sink);
			if (W.Seized > 0.5) S.bWheelsTurn = false;
		}
	}
	for (const FMade& M : Made)
		if (M.Truck.Get() == Truck)
		{
			S.L = M.Lie;
			S.PartsApart = M.Off;
			if (M.Lie == DeadIronWreck::Lie::Buried) S.SinkM = std::max(S.SinkM, Tu.Of(M.Lie).Sink);
		}
	S.bLog = HostPinned(Truck);
	if (const UDITeardownComponent* TD = Truck->FindComponentByClass<UDITeardownComponent>())
		for (const FName& P : TD->GoneParts())
		{
			const FString N = P.ToString();
			if (N.StartsWith(TEXT("wheel")) && !N.Contains(TEXT("nut")) && !N.Contains(TEXT("Nut"))) ++S.WheelsOff;
		}
	const FRotator R = Truck->GetActorRotation();
	S.RollDeg = R.Roll;
	S.PitchDeg = R.Pitch;
	const DeadIronSim::V3 At = DITruckFrame::FromUnreal(Truck->GetActorLocation());
	S.X = At.x;
	S.Z = At.z;
	if (const UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this)) S.bWay = Dir->NearestWay(S.X, S.Z, S.WayX, S.WayZ);
	if (const UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this))
		for (const UDIRecoverySubsystem::FJob& J : Rec->Jobs())
			if (J.Truck.Get() == Truck)
				S.Job = J.Job == DeadIronSim::EJob::OverTheEdge ? "edge" : J.Job == DeadIronSim::EJob::DeadOnHill ? "hill" : "bogged";
	return S;
}

bool UDIWreckSubsystem::HostJobSheet(const ADITruck* Truck, DeadIronWreck::JobSheet& Out)
{
	if (!Truck) return false;
	ReadFleet();
	const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	Out = DeadIronWreck::MakeJobSheet(SiteOf(Truck), Fleet, Trucks ? Trucks->GetTerrain() : nullptr, JobTu);
	return true;
}

TArray<FString> UDIWreckSubsystem::HostJobLines(const ADITruck* Truck)
{
	if (!Truck || !HostSurveyed(Truck)) return {};
	const std::string Key = KeyOf(Truck);
	if (const auto It = Sheets.find(Key); It != Sheets.end()) return It->second;
	DeadIronWreck::JobSheet J;
	if (!HostJobSheet(Truck, J)) return {};
	TArray<FString> Lines;
	for (const std::string& L : DeadIronWreck::JobSheetLines(J)) Lines.Add(Un(L));
	Sheets[Key] = Lines;
	return Lines;
}

// ---- the save ----

void UDIWreckSubsystem::SaveTo(TArray<uint8>& Out) const
{
	// One line a part: key, part, grade (only the director's wrecks: another truck's name means nothing after a load).
	std::string S;
	for (const auto& KV : Surveys)
	{
		if (KV.first.rfind("dir-", 0) != 0) continue;
		for (const auto& P : KV.second) S += KV.first + "\t" + P.first + "\t" + std::to_string(int(P.second)) + "\n";
	}
	Out.Append(reinterpret_cast<const uint8*>(S.data()), int32(S.size()));
}

void UDIWreckSubsystem::LoadFrom(const TArray<uint8>& In)
{
	Surveys.clear();
	const std::string S(reinterpret_cast<const char*>(In.GetData()), size_t(In.Num()));
	size_t At = 0;
	while (At < S.size())
	{
		size_t End = S.find('\n', At);
		if (End == std::string::npos) End = S.size();
		const std::string Line = S.substr(At, End - At);
		At = End + 1;
		const size_t A = Line.find('\t'), B = A == std::string::npos ? A : Line.find('\t', A + 1);
		if (B == std::string::npos) continue;
		const int G = std::atoi(Line.c_str() + B + 1);
		if (G < 0 || G >= int(DeadIronSurvey::Grade::Count)) continue;
		Surveys[Line.substr(0, A)][Line.substr(A + 1, B - A - 1)] = DeadIronSurvey::Grade(G);
	}
}
