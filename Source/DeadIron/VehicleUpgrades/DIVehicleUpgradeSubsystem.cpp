#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DISaveGames.h"
#include "Misc/Paths.h"
#include "Sim/VehicleUpgrades/RecoveryGear.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "VehicleUpgrades/DIVehicleUpgradeTest.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopTypes.h"

namespace DIVehicleUpgradesDetail
{
FString Full(const FString& Rel) { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data") / Rel); }
std::string U8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
// (Ids that came through the network as FNames may come back in another case: compare ignoring it.)
FString Low(FName N) { return N.ToString().ToLower(); }
} // namespace DIVehicleUpgradesDetail

using namespace DIVehicleUpgradesDetail;

UDIVehicleUpgradeSubsystem* UDIVehicleUpgradeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIVehicleUpgradeSubsystem>() : nullptr;
}

const DeadIronVehicleUpgrades::Book& UDIVehicleUpgradeSubsystem::Upgrades()
{
	static DeadIronVehicleUpgrades::Book B;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		std::string Err;
		if (!B.LoadFile(U8(Full(TEXT("VehicleUpgrades/upgrades.json"))), &Err))
		{
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] vehicle upgrades: can't read Data/VehicleUpgrades/upgrades.json: %s"), *S(Err));
		}
	}
	return B;
}

const DeadIronVehicleUpgrades::Points* UDIVehicleUpgradeSubsystem::PointsOf(FName Kind)
{
	static TMap<FString, TUniquePtr<DeadIronVehicleUpgrades::Points>> Read;
	const FString K = Low(Kind);
	if (TUniquePtr<DeadIronVehicleUpgrades::Points>* Found = Read.Find(K)) return Found->Get();
	TUniquePtr<DeadIronVehicleUpgrades::Points> P = MakeUnique<DeadIronVehicleUpgrades::Points>();
	if (!P->LoadFile(U8(Full(TEXT("Vehicles") / K / TEXT("points.json"))))) P.Reset();
	return Read.Add(K, MoveTemp(P)).Get();
}

bool UDIVehicleUpgradeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIVehicleUpgradeSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIVehicleUpgradeSubsystem, STATGROUP_Tickables); }

void UDIVehicleUpgradeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Upgrades();
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	// The save: one truck a line, "<truck name> <place> <place>...".
	UDISaveGames::RegisterSection(TEXT("vehicleupgrades"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDIVehicleUpgradeSubsystem* Sub = Get(W))
			{
				const FTCHARToUTF8 T(*Sub->SaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIVehicleUpgradeSubsystem* Sub = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				Sub->HostLoad(FString(T.Length(), T.Get()));
			}
		});
}

void UDIVehicleUpgradeSubsystem::Deinitialize()
{
	ReleaseAll();
	Super::Deinitialize();
}

void UDIVehicleUpgradeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADIVehicleUpgradeTest::StartIfAsked(&InWorld);
}

void UDIVehicleUpgradeSubsystem::ReleaseAll()
{
	// (Each truck back on her kind's sim before hers goes: nothing may step with a freed one.)
	for (auto& KV : Own)
		if (ADITruck* T = KV.Key.Get()) T->UseSim(nullptr);
	Own.Reset();
	Retired.Reset();
}

void UDIVehicleUpgradeSubsystem::Retire(ADITruck* Truck)
{
	TUniquePtr<FOwnSim>* Have = Own.Find(Truck);
	if (!Have) return;
	if (*Have)
	{
		const UWorld* W = GetWorld();
		Retired.Emplace(W ? W->GetTimeSeconds() : 0.0, MoveTemp(*Have));
	}
	Own.Remove(Truck);
}

const DeadIronSim::RecoverySpec* UDIVehicleUpgradeSubsystem::RecoveryOf(const ADITruck* Truck) const
{
	const TUniquePtr<FOwnSim>* Have = Truck ? Own.Find(const_cast<ADITruck*>(Truck)) : nullptr;
	return Have && *Have && (*Have)->bRecovery ? &(*Have)->Recovery : nullptr;
}

const DeadIronSim::Json* UDIVehicleUpgradeSubsystem::BaseOf(FName Kind)
{
	if (const DeadIronSim::Json* J = Base.Find(Kind)) return J;
	if (NoBase.Contains(Kind)) return nullptr;
	DeadIronSim::Json J;
	std::string Err;
	if (!DeadIronSim::Json::ParseFile(U8(Full(TEXT("Sim/Vehicles") / (Low(Kind) + TEXT(".json")))), J, &Err))
	{
		NoBase.Add(Kind);
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] vehicle upgrades: no tuning for %s (%s): her upgrades change nothing"), *Kind.ToString(), *S(Err));
		return nullptr;
	}
	return &Base.Add(Kind, MoveTemp(J));
}

DeadIronVehicleUpgrades::Fitted UDIVehicleUpgradeSubsystem::FittedOn(const ADITruck* Truck) const
{
	DeadIronVehicleUpgrades::Fitted F;
	const UDITeardownComponent* C = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = C ? C->Reg() : nullptr;
	if (!R) return F;
	const DeadIronVehicleUpgrades::Book& B = Upgrades();
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (P.Upgrade.empty()) continue;
		const FName Part(S(P.Id));
		if (C->IsGone(Part)) continue;
		const FDIPartFinish* Fin = C->FinishOf(Part);
		const double W = Fin ? DeadIronVehicleUpgrades::Wear(Fin->Holes, Fin->Bend) : 0.0;
		F.push_back({P.Upgrade, DeadIronVehicleUpgrades::EffectOf(B.Tune, W)});
	}
	return F;
}

void UDIVehicleUpgradeSubsystem::Tick(float DeltaTime)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return;
	// Trucks gone: their own sims go with them (nothing steps a truck that has gone).
	for (auto It = Own.CreateIterator(); It; ++It)
		if (!It.Key().IsValid())
		{
			// (Kept a moment: the recovery world lets her go on its next tick.)
			if (It.Value()) Retired.Emplace(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0, MoveTemp(It.Value()));
			It.RemoveCurrent();
		}
	// Replaced ones, freed once everything has moved to the new (two seconds is many ticks).
	if (const UWorld* W = GetWorld())
		Retired.RemoveAll([Now = W->GetTimeSeconds()](const TPair<double, TUniquePtr<FOwnSim>>& R) { return Now - R.Key > 2.0; });
	const bool bHost = GetWorld() && GetWorld()->GetNetMode() != NM_Client;
	for (ADITruck* T : Trucks->AllTrucks())
	{
		if (!IsValid(T) || !T->Sim()) continue;
		if (bHost && PendingLoad.Num())
			if (TArray<FName>* Want = PendingLoad.Find(T->GetName()))
				if (UDITeardownComponent* C = T->FindComponentByClass<UDITeardownComponent>())
				{
					for (FName P : *Want) C->HostPutOn(P);
					PendingLoad.Remove(T->GetName());
				}
		const DeadIronVehicleUpgrades::Fitted F = FittedOn(T);
		const std::string Sig = DeadIronVehicleUpgrades::Signature(F);
		const TUniquePtr<FOwnSim>* Have = Own.Find(T);
		const std::string HaveSig = Have ? (*Have)->Signature : std::string();
		// (A truck someone else gave her own sim is left alone; ours is made again only on a change.)
		if (Sig == HaveSig && (Have || !T->HasOwnSim())) continue;
		if (!Have && T->HasOwnSim()) continue;
		Retune(T, F, Sig);
	}
}

void UDIVehicleUpgradeSubsystem::Retune(ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F, const std::string& Signature)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const DeadIronSim::TruckSim* Kinds = Trucks ? Trucks->SimOf(Truck->Kind) : nullptr;
	const DeadIronSim::Json* B = BaseOf(Truck->Kind);
	if (F.empty() || !Kinds || !B)
	{
		Truck->UseSim(nullptr);
		Retire(Truck);
		if (!F.empty() && Kinds && !B) Own.Add(Truck, MakeUnique<FOwnSim>())->Signature = Signature;   // (no tuning: noted, not tried again)
		return;
	}
	DeadIronSim::Json J = *B;
	std::string Err;
	for (const auto& E : F)
	{
		const DeadIronVehicleUpgrades::Upgrade* U = Upgrades().Find(E.first);
		if (U && !DeadIronVehicleUpgrades::ApplyEdits(J, *U, E.second, &Err))
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] vehicle upgrades: %s on %s: %s"), *S(E.first), *Truck->GetName(), *S(Err));
		}
	}
	TUniquePtr<FOwnSim> New = MakeUnique<FOwnSim>();
	if (!New->Spec.FromJson(J, &Err))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] vehicle upgrades: %s's tuning with her upgrades doesn't read (%s): her kind's kept"), *Truck->GetName(), *S(Err));
		Truck->UseSim(nullptr);
		Retire(Truck);
		return;
	}
	// Her own winch and tow numbers, and the kit her upgrades carry (a worn mount carries none).
	New->bRecovery = New->Recovery.FromJson(J, &Err);
	if (New->bRecovery)
		for (const auto& E : F)
			if (const DeadIronVehicleUpgrades::Upgrade* U = Upgrades().Find(E.first))
				if (E.second >= 0.5)
					for (const auto& KV : U->Kit) New->Recovery.ExtraKit[KV.first] += KV.second;
	New->Sim = MakeUnique<DeadIronSim::TruckSim>(New->Spec, Kinds->World());
	New->Sim->SetWater(Kinds->Water());
	New->Signature = Signature;
	// (Hers first, then the old one goes: she is never left pointing at a freed one.)
	Truck->UseSim(New->Sim.Get());
	Retire(Truck);
	Own.Add(Truck, MoveTemp(New));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] vehicle upgrades: %s retuned for %s"), *Truck->GetName(), *S(Signature.empty() ? std::string("nothing") : Signature));
}

double UDIVehicleUpgradeSubsystem::HostGuard(ADITruck* Truck, const DeadIronSim::V3& At, const DeadIronSim::V3& Into, double Depth, FName& Guard)
{
	Guard = NAME_None;
	const DeadIronSim::Json* B = Truck ? BaseOf(Truck->Kind) : nullptr;
	DeadIronVehicleUpgrades::Outline O;
	if (!B || !O.Read(*B)) return 0.0;
	const DeadIronVehicleUpgrades::Guarded G = DeadIronVehicleUpgrades::GuardKnock(Upgrades(), FittedOn(Truck), O, At, Into);
	if (G.Taken <= 0) return 0.0;
	Guard = FName(S("upg_" + G.By));
	if (UDITeardownComponent* C = Truck->FindComponentByClass<UDITeardownComponent>())
		if (DeadIronWorkshop::PartFinish* F = C->HostFinishFor(Guard))
			F->Bend = FMath::Min(1.0, F->Bend + DeadIronVehicleUpgrades::GuardBend(Depth * G.Taken));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] vehicle upgrades: %s's %s took %.0f %% of a knock"), *Truck->GetName(), *S(G.By), 100.0 * G.Taken);
	return G.Taken;
}

FString UDIVehicleUpgradeSubsystem::WhyNotOn(FName Kind, FName Part)
{
	const DeadIronVehicleUpgrades::Book& B = Upgrades();
	const DeadIronVehicleUpgrades::Upgrade* U = B.OfPlace(U8(Part.ToString()));
	if (!U || DIPartShapes::PlaceOf(Kind, Part)) return FString();
	const DeadIronVehicleUpgrades::Points* P = PointsOf(Kind);
	if (!P) return TEXT("Won't go on her: she has no fitting points");
	const DeadIronWorkshop::Register* R = DIPartShapes::RegisterOf(Kind);
	const bool bEngine = (R && R->Find("engine")) || Low(Kind) == TEXT("thane");
	// (Her kind's tuning, for one that would only set what she has already.)
	static TMap<FString, TUniquePtr<DeadIronSim::Json>> Tunings;
	TUniquePtr<DeadIronSim::Json>* Tn = Tunings.Find(Low(Kind));
	if (!Tn)
	{
		TUniquePtr<DeadIronSim::Json> J = MakeUnique<DeadIronSim::Json>();
		if (!DeadIronSim::Json::ParseFile(U8(Full(TEXT("Sim/Vehicles") / (Low(Kind) + TEXT(".json")))), *J)) J.Reset();
		Tn = &Tunings.Add(Low(Kind), MoveTemp(J));
	}
	const DeadIronVehicleUpgrades::FitResult F = DeadIronVehicleUpgrades::Fits(*U, U8(Low(Kind)), *P, bEngine, Tn->Get());
	return F ? TEXT("Won't go on her") : TEXT("Won't go on her: ") + S(F.Why);
}

FString UDIVehicleUpgradeSubsystem::HostArrival(ADITruck* Truck, float Age)
{
	UDITeardownComponent* C = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = C ? C->Reg() : nullptr;
	if (!R) return FString();
	std::vector<std::string> Takes;
	for (const DeadIronWorkshop::Place& P : R->Places)
		if (!P.Upgrade.empty()) Takes.push_back(P.Upgrade);
	const std::string Id = DeadIronVehicleUpgrades::Arrival(Upgrades(), Takes, Age, uint32(GetTypeHash(Truck->GetName())));
	if (Id.empty()) return FString();
	C->HostPutOn(FName(S("upg_" + Id)));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] vehicle upgrades: %s arrives with her old %s on"), *Truck->GetName(), *S(Id));
	return S(Id);
}

FString UDIVehicleUpgradeSubsystem::SaveText() const
{
	FString Out;
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (ADITruck* T : Trucks->AllTrucks())
		{
			if (!IsValid(T)) continue;
			const DeadIronVehicleUpgrades::Fitted F = FittedOn(T);
			if (F.empty()) continue;
			Out += T->GetName();
			for (const auto& E : F) Out += TEXT(" upg_") + S(E.first);
			Out += TEXT("\n");
		}
	return Out;
}

void UDIVehicleUpgradeSubsystem::HostLoad(const FString& Text)
{
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (const FString& L : Lines)
	{
		TArray<FString> W;
		L.ParseIntoArrayWS(W);
		if (W.Num() < 2) continue;
		TArray<FName>& Want = PendingLoad.FindOrAdd(W[0]);
		for (int32 I = 1; I < W.Num(); ++I) Want.AddUnique(FName(*W[I]));
	}
}
