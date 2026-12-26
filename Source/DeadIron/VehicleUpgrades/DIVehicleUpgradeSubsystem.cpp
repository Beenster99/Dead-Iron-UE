#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"

#include "Fix/DIMachineLook.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DISaveGames.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/Paths.h"
#include "Contracts/DIContractSubsystem.h"
#include "Repair/DIRepairSubsystem.h"
#include "Sim/Vehicle/EngineSwap.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Sim/VehicleUpgrades/RecoveryGear.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "VehicleUpgrades/DICabKitTest.h"
#include "VehicleUpgrades/DITruckCrane.h"
#include "VehicleUpgrades/DIFieldPress.h"
#include "VehicleUpgrades/DIFitGenerator.h"
#include "VehicleUpgrades/DIRoleKitTest.h"
#include "VehicleUpgrades/DIVehicleUpgradeTest.h"
#include "EngineUtils.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DILoosePart.h"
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
	if (bPulling)
		if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this)) T->RemovePulls(this);
	bPulling = false;
	ReleaseAll();
	Super::Deinitialize();
}

void UDIVehicleUpgradeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// (V5) The blade's and spade's pulls, on the host (where the trucks are stepped: StepAll asks every machine's
	// sources, but only the host steps).
	if (UDITruckSubsystem* T = UDITruckSubsystem::Get(&InWorld))
	{
		T->AddPulls(this);
		bPulling = true;
	}
	// (Docs/DieselConversion.md) The Scout conversion's goal: converted and proved.
	if (InWorld.GetNetMode() != NM_Client)
		if (UDIContractSubsystem* C = UDIContractSubsystem::Get(&InWorld))
		{
			TWeakObjectPtr<UDIVehicleUpgradeSubsystem> Self(this);
			TWeakObjectPtr<UDIContractSubsystem> Con(C);
			C->SetCustomFacts(ConvertedKey(), [Self, Con](const DeadIronContracts::Contract&, const DeadIronContracts::Goal& G) {
				const ADITruck* T = Con.IsValid() ? Con->HostTruckOf(FString(UTF8_TO_TCHAR(G.Who.c_str()))) : nullptr;
				return Self.IsValid() && T && Self->HostConverted(T);
			});
		}
	ADIVehicleUpgradeTest::StartIfAsked(&InWorld);
	ADICabKitTest::StartIfAsked(&InWorld);
	ADIRoleKitTest::StartIfAsked(&InWorld);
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

const DeadIronSim::HaulSpec* UDIVehicleUpgradeSubsystem::HaulOf(const ADITruck* Truck) const
{
	const TUniquePtr<FOwnSim>* Have = Truck ? Own.Find(const_cast<ADITruck*>(Truck)) : nullptr;
	return Have && *Have ? &(*Have)->Haul : nullptr;
}

const DeadIronSim::HitchSpec* UDIVehicleUpgradeSubsystem::HitchOf(const ADITruck* Truck) const
{
	const TUniquePtr<FOwnSim>* Have = Truck ? Own.Find(const_cast<ADITruck*>(Truck)) : nullptr;
	return Have && *Have && (*Have)->bHitch ? &(*Have)->Hitch : nullptr;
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
	// (D5) A part that can't work for a fault (a lamp kit's fuse blown, the compressor's coupling split)
	// gives nothing, on every machine alike (Fix/DIMachineLook's DeadParts): what needs it can't work either.
	const UDIMachineLook* ML = UDIMachineLook::Of(Truck);
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (P.Upgrade.empty()) continue;
		const FName Part(S(P.Id));
		if (C->IsGone(Part)) continue;
		const FDIPartFinish* Fin = C->FinishOf(Part);
		const double W = Fin ? DeadIronVehicleUpgrades::Wear(Fin->Holes, Fin->Bend) : 0.0;
		const bool bDead = ML && ML->DeadParts().Contains(Part);
		F.push_back({P.Upgrade, bDead ? 0.0 : DeadIronVehicleUpgrades::EffectOf(B.Tune, W)});
	}
	return F;
}

DeadIronVehicleUpgrades::Sheet UDIVehicleUpgradeSubsystem::SheetOf(const ADITruck* Truck) const
{
	const DeadIronVehicleUpgrades::Points* P = Truck ? PointsOf(Truck->Kind) : nullptr;
	return DeadIronVehicleUpgrades::BuildSheet(Upgrades(), FittedOn(Truck), P ? P->AllowanceKg : 0.0);
}

TSet<FName> UDIVehicleUpgradeSubsystem::WorkingParts(const ADITruck* Truck) const
{
	TSet<FName> Out;
	for (const auto& E : DeadIronVehicleUpgrades::Working(Upgrades(), FittedOn(Truck)))
		if (E.second > 0) Out.Add(FName(S("upg_" + E.first)));
	return Out;
}

void UDIVehicleUpgradeSubsystem::Recab(ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F)
{
	// Her cab with the controls of the upgrades on her (even one that can't work yet: the valve is there,
	// and its line says what it lacks).
	const DeadIronVehicleUpgrades::Book& B = Upgrades();
	TArray<FName> On;
	TMap<FString, FString> Lacking;
	for (const auto& E : F)
	{
		On.Add(FName(S("upg_" + E.first)));
		const DeadIronVehicleUpgrades::Upgrade* U = B.Find(E.first);
		if (!U || U->Controls.empty()) continue;
		std::string Why = DeadIronVehicleUpgrades::Lacks(B, *U, F);
		if (Why.empty() && E.second <= 0) Why = "worn out: put it right";
		if (!Why.empty())
			for (const DeadIronVehicleUpgrades::UpgradeControl& C : U->Controls) Lacking.Add(S(C.Id), S(Why));
	}
	Truck->SetUpgradeCab(On, Lacking);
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
	for (auto It = CabSigs.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	for (auto It = Cranes.CreateIterator(); It; ++It)
		if (!It.Key().IsValid() || !It.Value().IsValid()) It.RemoveCurrent();
	for (auto It = OwnCranes.CreateIterator(); It; ++It)
		if (!It.Key().IsValid() || !It.Value().IsValid()) It.RemoveCurrent();
	for (auto It = KitStates.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	for (auto It = Lowered.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	for (auto It = FitGenerators.CreateIterator(); It; ++It)
		if (!It.Key().IsValid())
		{
			if (AActor* G = It.Value().Get()) G->Destroy();
			It.RemoveCurrent();
		}
	// (A trailer gone: her field press goes with her.)
	for (auto It = FieldPresses.CreateIterator(); It; ++It)
		if (!It.Key().IsValid())
		{
			if (AActor* P = It.Value().Get()) P->Destroy();
			It.RemoveCurrent();
			if (UDIRepairSubsystem* R = UDIRepairSubsystem::Get(this)) R->PressesChanged();
		}
	const bool bHost = GetWorld() && GetWorld()->GetNetMode() != NM_Client;
	for (ADITruck* T : Trucks->AllTrucks())
	{
		if (!IsValid(T) || !T->Sim()) continue;
		if (bHost && PendingLoad.Num())
			if (TArray<FName>* Want = PendingLoad.Find(T->GetName()))
				if (UDITeardownComponent* C = T->FindComponentByClass<UDITeardownComponent>())
				{
					for (FName P : *Want)
					{
						const FString W = P.ToString();
						if (W.StartsWith(TEXT("engine="))) C->HostSetEngine(FName(*W.Mid(7)));
						else C->HostPutOn(P);
					}
					PendingLoad.Remove(T->GetName());
				}
		// Until HostStart publishes Gone, every optional upgrade appears fitted.
		// Leave pending load requests above intact, then wait for the actual parts
		// before mounting a crane, loading its assets or rebuilding the truck sim.
		// Guests use replicated parts and never run HostStart.
		if (bHost)
			if (const UDITeardownComponent* Parts = T->FindComponentByClass<UDITeardownComponent>())
				if (Parts->Reg() && !Parts->HasStarted()) continue;
		const DeadIronVehicleUpgrades::Fitted F = FittedOn(T);
		// (The engine in her bay changes her tuning too: Docs/DieselConversion.md.)
		const FName Engine = EngineIn(T);
		std::string Sig = DeadIronVehicleUpgrades::Signature(F);
		if (!Engine.IsNone()) Sig += std::string("|engine:") + TCHAR_TO_UTF8(*Engine.ToString());
		if (bHost)
		{
			const FName* Ran = RanOn.Find(T);
			if (Ran && *Ran != Engine) RanOn.Remove(T);
			if (!Engine.IsNone() && T->ShownRunning()) RanOn.Add(T, Engine);
		}
		if (bHost) HostCrane(T, F);
		// (V5) Her blade and spade drawn let down or up, and a trailer's field press.
		{
			TSet<FName> Work;
			for (const auto& E : DeadIronVehicleUpgrades::Working(Upgrades(), F))
				if (E.second > 0) Work.Add(FName(S("upg_" + E.first)));
			DrawGroundKit(T, Work, DeltaTime);
			if (bHost) HostFieldPress(T, Work);
			if (bHost) HostFitGenerator(T, Work);
		}
		// (V4) Her cab's controls follow what is on her.
		{
			// (Her model's list of upgrade controls may come after her sim on a guest: counted in.)
			const std::string CabSig = Sig + "#" + std::to_string(T->UpgradeControls().Num());
			std::string* Cab = CabSigs.Find(T);
			if (!Cab || *Cab != CabSig)
			{
				CabSigs.Add(T, CabSig);
				Recab(T, F);
			}
		}
		const TUniquePtr<FOwnSim>* Have = Own.Find(T);
		const std::string HaveSig = Have ? (*Have)->Signature : std::string();
		// (A truck someone else gave her own sim is left alone; ours is made again only on a change.)
		if (Sig == HaveSig && (Have || !T->HasOwnSim())) continue;
		if (!Have && T->HasOwnSim()) continue;
		Retune(T, F, Sig, Engine);
	}
	for (auto It = RanOn.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
}

void UDIVehicleUpgradeSubsystem::Retune(ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F, const std::string& Signature, FName Engine)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const DeadIronSim::TruckSim* Kinds = Trucks ? Trucks->SimOf(Truck->Kind) : nullptr;
	const DeadIronSim::Json* B = BaseOf(Truck->Kind);
	const bool bOwn = !F.empty() || !Engine.IsNone();
	if (!bOwn || !Kinds || !B)
	{
		Truck->UseSim(nullptr);
		Retire(Truck);
		if (bOwn && Kinds && !B) Own.Add(Truck, MakeUnique<FOwnSim>())->Signature = Signature;   // (no tuning: noted, not tried again)
		return;
	}
	DeadIronSim::Json J = *B;
	std::string Err;
	// The engine in her bay first (its own block and her slots), then her upgrades' edits on it.
	if (!Engine.IsNone() && !DeadIronSim::WithEngine(J, TCHAR_TO_UTF8(*Engine.ToString()), &Err))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] engine swap: %s's %s: %s"), *Truck->GetName(), *Engine.ToString(), *S(Err));
	}
	// (V4) What works of what is on her: an upgrade lacking what it needs changes nothing.
	for (const auto& E : DeadIronVehicleUpgrades::Working(Upgrades(), F))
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
	// (V5) Her own deck: the hauling kits' edits are in J too.
	New->Haul.FromJson(J);
	New->bHitch = New->Hitch.FromJson(J);
	New->Sim = MakeUnique<DeadIronSim::TruckSim>(New->Spec, Kinds->World());
	New->Sim->SetWater(Kinds->Water());
	New->Signature = Signature;
	// (V5) Her blade and spade, and how high a load stacks under a tilt or a body.
	New->Ground.Read(J);
	if (const DeadIronSim::Json* L = J.Get("loadFloor"); L && L->IsObject()) New->FloorHigh = L->Num("high", 0.0);
	// (Hers first, then the old one goes: she is never left pointing at a freed one.)
	Truck->UseSim(New->Sim.Get());
	Retire(Truck);
	Own.Add(Truck, MoveTemp(New));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] vehicle upgrades: %s retuned for %s"), *Truck->GetName(), *S(Signature.empty() ? std::string("nothing") : Signature));
}

bool UDIVehicleUpgradeSubsystem::TuningFor(const ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F, FName Engine, DeadIronSim::Json& Out)
{
	const DeadIronSim::Json* B = Truck ? BaseOf(Truck->Kind) : nullptr;
	if (!B) return false;
	Out = *B;
	std::string Err;
	if (!Engine.IsNone()) DeadIronSim::WithEngine(Out, TCHAR_TO_UTF8(*Engine.ToString()), &Err);
	for (const auto& E : DeadIronVehicleUpgrades::Working(Upgrades(), F))
		if (const DeadIronVehicleUpgrades::Upgrade* U = Upgrades().Find(E.first)) DeadIronVehicleUpgrades::ApplyEdits(Out, *U, E.second, &Err);
	return true;
}

void UDIVehicleUpgradeSubsystem::HostOwnCrane(ADITruck* Truck)
{
	// Her own crane (the Drover's): on her from the start, with its remote, as an upgrade's.
	const FDIUpgradeRig* R = Truck ? Truck->OwnCraneRig() : nullptr;
	if (!R || !GetWorld()) return;
	if (const TWeakObjectPtr<ADITruckCrane>* Have = OwnCranes.Find(Truck); Have && Have->IsValid()) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADITruckCrane* New = GetWorld()->SpawnActor<ADITruckCrane>(ADITruckCrane::StaticClass(), Truck->GetActorTransform(), P);
	if (!New) return;
	New->HostMount(Truck, R->Part);
	OwnCranes.Add(Truck, New);
}

void UDIVehicleUpgradeSubsystem::HostCrane(ADITruck* Truck, const DeadIronVehicleUpgrades::Fitted& F)
{
	HostOwnCrane(Truck);
	// The crane upgrade on her, if any (worn or not: a worn one lifts less, ADITruckCrane).
	FName Want;
	for (const auto& E : F)
		if (const DeadIronVehicleUpgrades::Upgrade* U = Upgrades().Find(E.first))
			if (U->bCrane && Truck->UpgradeRig(FName(S(U->PlaceId())))) Want = FName(S(U->PlaceId()));
	TWeakObjectPtr<ADITruckCrane>* Have = Cranes.Find(Truck);
	ADITruckCrane* C = Have ? Have->Get() : nullptr;
	if (C && C->Part() == Want) return;
	if (C)
	{
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] vehicle upgrades: %s's crane comes off"), *Truck->GetName());
		C->HostLetGo();
		C->Destroy();
	}
	Cranes.Remove(Truck);
	if (Want.IsNone() || !GetWorld()) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADITruckCrane* New = GetWorld()->SpawnActor<ADITruckCrane>(ADITruckCrane::StaticClass(), Truck->GetActorTransform(), P);
	if (!New) return;
	New->HostMount(Truck, Want);
	Cranes.Add(Truck, New);
}

ADITruckCrane* UDIVehicleUpgradeSubsystem::CraneOn(const ADITruck* Truck) const
{
	if (!Truck || !GetWorld()) return nullptr;
	// (An upgrade's first: her own crane, the Drover's, only if she has no other.)
	ADITruckCrane* OwnCrane = nullptr;
	const FDIUpgradeRig* OwnRig = Truck->OwnCraneRig();
	for (TActorIterator<ADITruckCrane> It(GetWorld()); It; ++It)
		if (It->Truck() == Truck)
		{
			if (OwnRig && It->Part() == OwnRig->Part) OwnCrane = *It;
			else return *It;
		}
	return OwnCrane;
}

void UDIVehicleUpgradeSubsystem::AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out)
{
	const TUniquePtr<FOwnSim>* Have = Truck ? Own.Find(Truck) : nullptr;
	if (!Have || !*Have || !(*Have)->Ground.Any()) return;
	// (Physics thread with Chaos bodies: her kit's state made in PrepareStep, never added here.)
	DeadIronVehicleUpgrades::GroundKitState* K = KitStates.Find(Truck);
	if (!K) return;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	DeadIronVehicleUpgrades::StepGroundKit((*Have)->Ground, *K, S, S.Blade, S.Spade, 0.0, Trucks ? Trucks->GetDig() : nullptr, Out);
}

void UDIVehicleUpgradeSubsystem::PrepareStep()
{
	for (const auto& Pair : Own)
		if (Pair.Value && Pair.Value->Ground.Any()) KitStates.FindOrAdd(Pair.Key);
}

double UDIVehicleUpgradeSubsystem::FloorHigh(const ADITruck* Truck) const
{
	const TUniquePtr<FOwnSim>* Have = Truck ? Own.Find(const_cast<ADITruck*>(Truck)) : nullptr;
	return Have && *Have ? (*Have)->FloorHigh : 0.0;
}

std::vector<std::array<double, 4>> UDIVehicleUpgradeSubsystem::FloorTakes(const ADITruck* Truck) const
{
	// (What is bolted to her floor takes its room however worn it is.)
	std::vector<std::array<double, 4>> Out;
	for (const auto& E : FittedOn(Truck))
		if (const DeadIronVehicleUpgrades::Upgrade* U = Upgrades().Find(E.first)) Out.insert(Out.end(), U->Takes.begin(), U->Takes.end());
	return Out;
}

AActor* UDIVehicleUpgradeSubsystem::FieldPressOn(const ADITruck* Truck) const
{
	const TWeakObjectPtr<AActor>* P = Truck ? FieldPresses.Find(const_cast<ADITruck*>(Truck)) : nullptr;
	return P ? P->Get() : nullptr;
}

TArray<UDIVehicleUpgradeSubsystem::FUsable> UDIVehicleUpgradeSubsystem::Usables() const
{
	TArray<FUsable> Out;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return Out;
	for (ADITruck* T : Trucks->AllTrucks())
	{
		if (!IsValid(T)) continue;
		for (const auto& E : DeadIronVehicleUpgrades::Working(Upgrades(), FittedOn(T)))
		{
			const DeadIronVehicleUpgrades::Upgrade* U = Upgrades().Find(E.first);
			if (!U || U->Use.empty() || E.second <= 0) continue;
			const FName Part(S("upg_" + E.first));
			const UStaticMeshComponent* M = T->PartMesh(Part);
			if (!M || !M->IsVisible()) continue;
			Out.Add({T, Part, S(U->Use), M->Bounds.Origin});
		}
	}
	return Out;
}

bool UDIVehicleUpgradeSubsystem::HostUse(ADITruck* Truck, FName Part, APawn* By, FString& Say)
{
	for (const FUsable& U : Usables())
	{
		if (U.Truck.Get() != Truck || U.Part != Part) continue;
		if (!By || FVector::Dist(By->GetActorLocation(), U.Mid) > 600.0) return false;
		if (U.Use == TEXT("morning")) return UDIUpgradeSubsystem::HostWaitForMorning(this, {U.Mid}, Say);
	}
	return false;
}

AActor* UDIVehicleUpgradeSubsystem::GeneratorOn(const ADITruck* Truck) const
{
	const TWeakObjectPtr<AActor>* G = Truck ? FitGenerators.Find(const_cast<ADITruck*>(Truck)) : nullptr;
	return G ? G->Get() : nullptr;
}

void UDIVehicleUpgradeSubsystem::HostFitGenerator(ADITruck* Truck, const TSet<FName>& Working)
{
	// The fit-out's generator where its model has it, while it works on her: the work lights' power takes
	// it as a generator (Lights/ADIWorkPower, by its Key). Gone with the fit-out: what was plugged into it
	// loses its power (the power pulls a plug whose generator has gone).
	const DeadIronSim::V3* At = nullptr;
	for (const auto& KV : Truck->UpgradeGenerators())
		if (Working.Contains(KV.Key)) At = &KV.Value;
	TWeakObjectPtr<AActor>* Have = FitGenerators.Find(Truck);
	AActor* G = Have ? Have->Get() : nullptr;
	if (!At || !Truck->Sim())
	{
		if (!Have) return;
		if (G) G->Destroy();
		FitGenerators.Remove(Truck);
		return;
	}
	if (G) return;
	UWorld* W = GetWorld();
	if (!W) return;
	FActorSpawnParameters Sp;
	Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIFitGenerator* New = W->SpawnActor<ADIFitGenerator>(ADIFitGenerator::StaticClass(), Truck->GetActorTransform(), Sp);
	if (!New) return;
	New->Key = FName(*(TEXT("fitgen_") + Truck->GetName()));
	const DeadIronSim::V3 Design(-At->x, At->y, -At->z);
	New->AttachToComponent(Truck->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	New->SetActorRelativeTransform(FTransform(DITruckFrame::ToUnreal(Design - Truck->Sim()->Kit().Com)));
	FitGenerators.Add(Truck, New);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] vehicle upgrades: a generator in %s's fit-out"), *Truck->GetName());
}

const DeadIronVehicleUpgrades::GroundKitState* UDIVehicleUpgradeSubsystem::GroundKitStateOf(const ADITruck* Truck) const
{
	return Truck ? KitStates.Find(const_cast<ADITruck*>(Truck)) : nullptr;
}

void UDIVehicleUpgradeSubsystem::DrawGroundKit(ADITruck* Truck, const TSet<FName>& Working, float DeltaTime)
{
	// The blade and spade let down while their switches are down (her shown controls: a guest's too),
	// eased at 40 cm a second; drawn from where her model has each.
	const TUniquePtr<FOwnSim>* Have = Own.Find(Truck);
	const DeadIronVehicleUpgrades::GroundKit* K = Have && *Have ? &(*Have)->Ground : nullptr;
	const FDITruckControls& C = Truck->ShownControls();
	const auto Draw = [&](const TCHAR* Part, bool bDown, double Drop) {
		UStaticMeshComponent* M = Truck->PartMesh(FName(Part));
		if (!M) return;
		FLowered* L = Lowered.Find(M);
		if (!L)
		{
			if (!bDown) return;   // (Never let down yet: nothing to draw.)
			L = &Lowered.Add(M);
			L->Rest = M->GetRelativeLocation();
		}
		const float Want = bDown && Working.Contains(FName(Part)) ? float(Drop * 100.0) : 0.f;
		if (FMath::IsNearlyEqual(L->Down, Want, 0.01f)) return;
		L->Down = FMath::FInterpConstantTo(L->Down, Want, DeltaTime, 40.f);
		M->SetRelativeLocation(L->Rest - FVector(0, 0, L->Down));
	};
	Draw(TEXT("upg_dozerBlade"), K && K->Blade && C.bBlade, K ? K->BladeDrop : 0.0);
	Draw(TEXT("upg_recoverySpade"), K && K->Spade && C.bSpade, K ? K->SpadeDrop : 0.0);
}

void UDIVehicleUpgradeSubsystem::HostFieldPress(ADITruck* Truck, const TSet<FName>& Working)
{
	// The fit-out's press where its model has the bed, while it works on her.
	const DeadIronSim::V3* At = nullptr;
	for (const auto& KV : Truck->UpgradePresses())
		if (Working.Contains(KV.Key)) At = &KV.Value;
	TWeakObjectPtr<AActor>* Have = FieldPresses.Find(Truck);
	AActor* P = Have ? Have->Get() : nullptr;
	UDIRepairSubsystem* R = UDIRepairSubsystem::Get(this);
	if (!At || !Truck->Sim())
	{
		if (!Have) return;
		if (P)
		{
			// (What lay in it is let down where it is.)
			if (ADILoosePart* L = R ? R->InPress(P) : nullptr) L->HostDrop();
			P->Destroy();
		}
		FieldPresses.Remove(Truck);
		if (R) R->PressesChanged();
		return;
	}
	if (P) return;
	UWorld* W = GetWorld();
	if (!W) return;
	FActorSpawnParameters Sp;
	Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIFieldPress* New = W->SpawnActor<ADIFieldPress>(ADIFieldPress::StaticClass(), Truck->GetActorTransform(), Sp);
	if (!New) return;
	// (Her root hangs about her centre of mass; her model's frame is glTF's, x left and z forward.)
	const DeadIronSim::V3 Design(-At->x, At->y, -At->z);
	const FVector Rel = DITruckFrame::ToUnreal(Design - Truck->Sim()->Kit().Com) - FVector(0, 0, ADIFieldPress::BedHeight);
	New->AttachToComponent(Truck->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	New->SetActorRelativeTransform(FTransform(Rel));
	FieldPresses.Add(Truck, New);
	if (R) R->PressesChanged();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] vehicle upgrades: a field press in %s"), *Truck->GetName());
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
	const bool bEngine = R && R->Find("engine");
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
		if (!P.Upgrade.empty() && P.bAddon) Takes.push_back(P.Upgrade);   // (not one her kind comes with: the Carrier's lashing points)
	const std::string Id = DeadIronVehicleUpgrades::Arrival(Upgrades(), Takes, Age, uint32(GetTypeHash(Truck->GetName())));
	if (Id.empty()) return FString();
	C->HostPutOn(FName(S("upg_" + Id)));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] vehicle upgrades: %s arrives with her old %s on"), *Truck->GetName(), *S(Id));
	return S(Id);
}

FName UDIVehicleUpgradeSubsystem::EngineIn(const ADITruck* Truck)
{
	const UDITeardownComponent* C = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	return C ? C->EngineOn() : NAME_None;
}

FString UDIVehicleUpgradeSubsystem::FuelOf(const ADITruck* Truck)
{
	const DeadIronSim::Json* B = Truck ? BaseOf(Truck->Kind) : nullptr;
	if (!B) return FString();
	const FName Engine = EngineIn(Truck);
	return S(DeadIronSim::EngineFuel(*B, Engine.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Engine.ToString()))));
}

bool UDIVehicleUpgradeSubsystem::HostConverted(const ADITruck* Truck)
{
	const FName Engine = EngineIn(Truck);
	if (Engine.IsNone() || FuelOf(Truck) != TEXT("diesel")) return false;
	const UDITeardownComponent* C = Truck->FindComponentByClass<UDITeardownComponent>();
	const FName* Ran = RanOn.Find(const_cast<ADITruck*>(Truck));
	return C && C->FuelPartsOn() && Ran && *Ran == Engine;
}

FString UDIVehicleUpgradeSubsystem::SaveText() const
{
	FString Out;
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (ADITruck* T : Trucks->AllTrucks())
		{
			if (!IsValid(T)) continue;
			const DeadIronVehicleUpgrades::Fitted F = FittedOn(T);
			const FName Engine = EngineIn(T);
			if (F.empty() && Engine.IsNone()) continue;
			Out += T->GetName();
			// (The engine first: it goes in before the upgrades that hang on it.)
			if (!Engine.IsNone()) Out += TEXT(" engine=") + Engine.ToString();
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
