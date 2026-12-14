#include "Haul/DIHaulSubsystem.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Haul/DIHaulHands.h"
#include "Haul/DIHaulTest.h"
#include "Haul/DITruckRamps.h"
#include "Misc/Paths.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Sim/Recovery/Recovery.h"
#include "Vehicle/DITruck.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"

UDIHaulSubsystem* UDIHaulSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIHaulSubsystem>() : nullptr;
}

bool UDIHaulSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIHaulSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIHaulSubsystem, STATGROUP_Tickables); }

void UDIHaulSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<AActor> It(&InWorld); It; ++It)
		if (Cast<ADITruck>(*It) || Cast<ADICharacter>(*It)) Arrived.Add(*It);
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
	{
		Trucks->AddPulls(this);
		Trucks->AddAfterTick(this);
		bHooked = true;
	}
	ADIHaulTest::StartIfAsked(&InWorld);
}

void UDIHaulSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
	{
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
		if (bHooked)
			if (UDITruckSubsystem* Trucks = W->GetSubsystem<UDITruckSubsystem>())
			{
				Trucks->RemovePulls(this);
				Trucks->RemoveAfterTick(this);
			}
	}
	bHooked = false;
	Members.clear();
	MemberTrucks.Reset();
	States.Reset();
	Super::Deinitialize();
}

void UDIHaulSubsystem::Tick(float)
{
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
		if (A.IsValid()) FitOut(A.Get());
}

void UDIHaulSubsystem::FitOut(AActor* A)
{
	if (ADITruck* T = Cast<ADITruck>(A))
	{
		// (Her sim comes with her first tick: wait for it.)
		if (!T->Sim())
		{
			Arrived.Add(T);
			return;
		}
		if (!KindHaul(T->Kind) || UDITruckRamps::Of(T)) return;
		UDITruckRamps* R = NewObject<UDITruckRamps>(T, TEXT("Ramps"));
		T->AddInstanceComponent(R);
		R->RegisterComponent();
	}
	else if (ADICharacter* P = Cast<ADICharacter>(A))
	{
		if (P->FindComponentByClass<UDIHaulHands>()) return;
		UDIHaulHands* H = NewObject<UDIHaulHands>(P, TEXT("HaulHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

const DeadIronSim::HaulSpec* UDIHaulSubsystem::KindHaul(FName Kind)
{
	if (const TOptional<DeadIronSim::HaulSpec>* Have = Kinds.Find(Kind)) return Have->IsSet() ? &Have->GetValue() : nullptr;
	TOptional<DeadIronSim::HaulSpec>& Slot = Kinds.Add(Kind);
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / FString::Printf(TEXT("Data/Sim/Vehicles/%s.json"), *Kind.ToString()));
	DeadIronSim::HaulSpec H;
	std::string Err;
	if (DeadIronSim::HaulSpec::LoadFile(TCHAR_TO_UTF8(*Path), H, &Err) && H.Deck.Has)
	{
		Slot = H;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] haul: %s has a deck (%.1f t, ramps %.2f m)"), *Kind.ToString(), H.Deck.Capacity / 1000.0, H.Deck.RampLength);
		return &Slot.GetValue();
	}
	return nullptr;
}

const DeadIronSim::HaulSpec* UDIHaulSubsystem::HaulFor(const ADITruck* Truck)
{
	if (!Truck) return nullptr;
	if (const UDIVehicleUpgradeSubsystem* U = UDIVehicleUpgradeSubsystem::Get(this))
		if (const DeadIronSim::HaulSpec* Own = U->HaulOf(Truck)) return Own->Deck.Has ? Own : nullptr;
	return KindHaul(Truck->Kind);
}

void UDIHaulSubsystem::BuildMembers(bool bForce)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return;
	if (!bForce && MembersTick == Trucks->Ticks()) return;
	MembersTick = Trucks->Ticks();
	UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
	Members.clear();
	MemberTrucks.Reset();
	TSet<const DeadIronSim::TruckState*> Live;
	for (ADITruck* T : Trucks->All())
		if (IsValid(T) && T->SimState() && T->Sim()) Live.Add(T->SimState());
	for (auto It = States.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
			continue;
		}
		// (Her lorry gone: she is a truck again where she stands.)
		DeadIronSim::CarriedState& C = It.Value()->C;
		if (C.Lorry && !Live.Contains(C.Lorry)) C = DeadIronSim::CarriedState();
	}
	for (ADITruck* T : Trucks->All())
	{
		if (!IsValid(T) || !T->SimState() || !T->Sim()) continue;
		TUniquePtr<FHaulTruck>& H = States.FindOrAdd(T);
		if (!H) H = MakeUnique<FHaulTruck>();
		const DeadIronSim::HaulSpec* Haul = HaulFor(T);
		DeadIronSim::DeckMember M;
		M.S = T->SimState();
		M.Sim = T->Sim();
		M.Haul = Haul;
		M.Deck = Haul ? &H->Deck : nullptr;
		M.C = &H->C;
		M.Slot = Rec ? Rec->SlotOf(T) : -1;
		Members.push_back(M);
		MemberTrucks.Add(T);
	}
}

const UDIHaulSubsystem::FHaulTruck* UDIHaulSubsystem::StateOf(const ADITruck* T) const
{
	const TUniquePtr<FHaulTruck>* H = T ? States.Find(const_cast<ADITruck*>(T)) : nullptr;
	return H && *H ? H->Get() : nullptr;
}

void UDIHaulSubsystem::AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out)
{
	// (Physics thread with Chaos bodies: only what PrepareStep made ready. Only a lorry with ramps has
	// anything to add.)
	const int32* I = DeckLorries.Find(Truck);
	if (!I || *I < 0 || size_t(*I) >= PhysMembers.size()) return;
	DeadIronSim::DeckLoads(PhysMembers, size_t(*I), Out);
}

void UDIHaulSubsystem::PrepareStep()
{
	BuildMembers();
	PhysMembers = Members;
	DeckLorries.Reset();
	for (int32 I = 0; I < MemberTrucks.Num(); I++)
	{
		const ADITruck* T = MemberTrucks[I];
		if (IsValid(T) && StateOf(T) && UDITruckRamps::Of(T)) DeckLorries.Add(T, I);
	}
}

void UDIHaulSubsystem::AfterTick(double TickDt)
{
	BuildMembers();
	UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
	const std::vector<DeadIronSim::DeckEvent> E = DeadIronSim::DeckTick(Members, Rec ? Rec->World() : nullptr, TickDt);
	for (const DeadIronSim::DeckEvent& Ev : E)
	{
		Events.push_back(Ev);
		ADITruck* L = Ev.Lorry >= 0 && Ev.Lorry < MemberTrucks.Num() ? MemberTrucks[Ev.Lorry] : nullptr;
		ADITruck* T = Ev.Truck >= 0 && Ev.Truck < MemberTrucks.Num() ? MemberTrucks[Ev.Truck] : nullptr;
		const UDITruckRamps* R = UDITruckRamps::Of(L);
		FString Line;
		switch (Ev.Kind)
		{
		case DeadIronSim::EDeckEvent::Taken:
			Line = Ev.Why == "driven on" ? TEXT("She's on the bed. Strap her wheels to the rings, then pump the bed level.") : TEXT("The ramps have her: wind her up to the headboard.");
			break;
		case DeadIronSim::EDeckEvent::Home: Line = TEXT("Home at the headboard. Fold the ramps up before you drive."); break;
		case DeadIronSim::EDeckEvent::LetGo: Line = TEXT("Set down off the ramps: she's a truck again."); break;
		case DeadIronSim::EDeckEvent::SlidOff:
			Line = TEXT("She slid off the deck: nothing held her (lashing points hold her whatever the lean).");
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] haul: slid off: %s"), UTF8_TO_TCHAR(Ev.Why.c_str()));
			break;
		case DeadIronSim::EDeckEvent::RolledBack: Line = TEXT("She's rolling back along the deck: leave the winch hook on her, or put her handbrake on."); break;
		case DeadIronSim::EDeckEvent::Stalled: Line = TEXT("The winch can't hold her weight on the slope."); break;
		case DeadIronSim::EDeckEvent::Refused: Line = UTF8_TO_TCHAR(Ev.Why.c_str()); break;
		case DeadIronSim::EDeckEvent::RampsMoved: Line = R && R->Wanted() ? TEXT("Her ramps are down.") : TEXT("Her ramps are up."); break;
		default: break;
		}
		if (Ev.Kind != DeadIronSim::EDeckEvent::Stalled || !R || R->Line() != Line) Tell(L, Line);
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] haul: %s, %s: %s"), L ? *L->GetName() : TEXT("-"), T ? *T->GetName() : TEXT("-"), *Line);
	}
	// (Kept for the test only: a long game doesn't grow it.)
	if (Events.size() > 256) Events.erase(Events.begin(), Events.end() - 256);
	for (int32 i = 0; i < MemberTrucks.Num(); i++)
		if (Members[size_t(i)].Deck) ShowRamps(MemberTrucks[i], Members[size_t(i)]);
	// A truck on the rails or home is the deck's to place (DeckPlace, each tick): her body kinematic while she
	// is, back to Chaos where it lets her go (at the ramps' foot, or tipped off), at the speed it left her with.
	TArray<TWeakObjectPtr<ADITruck>> Now;
	for (int32 i = 0; i < MemberTrucks.Num(); i++)
	{
		const DeadIronSim::DeckMember& M = Members[size_t(i)];
		if (!M.C || !M.C->Lorry || !IsValid(MemberTrucks[i])) continue;
		MemberTrucks[i]->HoldOnDeck(true);
		if (MemberTrucks[i]->OnDeck()) Now.Add(MemberTrucks[i]);
	}
	for (const TWeakObjectPtr<ADITruck>& W : OnDecks)
		if (ADITruck* T = W.Get(); T && !Now.Contains(W)) T->HoldOnDeck(false);
	OnDecks = MoveTemp(Now);
}

void UDIHaulSubsystem::ShowRamps(ADITruck* T, const DeadIronSim::DeckMember& M)
{
	UDITruckRamps* R = UDITruckRamps::Of(T);
	if (!R || !M.Deck || !M.Haul) return;
	bool bLoaded = false;
	ADITruck* Carried = nullptr;
	int32 Straps = 0;
	for (int32 i = 0; i < int32(Members.size()); i++)
	{
		const DeadIronSim::DeckMember& O = Members[size_t(i)];
		if (!O.C || O.C->Lorry != M.S) continue;
		bLoaded = true;
		if (!Carried && i < MemberTrucks.Num())
		{
			Carried = MemberTrucks[i];
			Straps = int32(O.C->Straps);
		}
	}
	const DeadIronSim::DeckSpec& D = M.Haul->Deck;
	R->HostSet(float(M.Deck->Open), M.Deck->Want, float(D.RampLength), D.Tilt, D.Powered, bLoaded);
	R->HostCarry(Carried, Straps);
}

void UDIHaulSubsystem::Tell(ADITruck* Lorry, const FString& Line)
{
	if (UDITruckRamps* R = UDITruckRamps::Of(Lorry); R && !Line.IsEmpty()) R->HostSay(Line);
}

bool UDIHaulSubsystem::Apart(const ADITruck* A, const ADITruck* B) const
{
	const FHaulTruck* HA = StateOf(A);
	const FHaulTruck* HB = StateOf(B);
	return (HA && HA->C.Lorry && B && HA->C.Lorry == B->SimState()) || (HB && HB->C.Lorry && A && HB->C.Lorry == A->SimState());
}

FString UDIHaulSubsystem::HostToggleRamps(ADITruck* Lorry)
{
	BuildMembers(true);
	const int32 I = MemberTrucks.IndexOfByKey(Lorry);
	if (I == INDEX_NONE) return TEXT("She has no ramps.");
	const std::string Why = DeadIronSim::DeckToggleRamps(Members, size_t(I));
	if (!Why.empty()) return UTF8_TO_TCHAR(Why.c_str());
	ShowRamps(Lorry, Members[size_t(I)]);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] haul: %s's ramps %s"), *Lorry->GetName(), Members[size_t(I)].Deck && Members[size_t(I)].Deck->Want ? TEXT("going down") : TEXT("folding up"));
	return FString();
}

ADITruck* UDIHaulSubsystem::CarriedOn(const ADITruck* Truck) const
{
	const FHaulTruck* H = StateOf(Truck);
	if (!H || !H->C.Lorry) return nullptr;
	for (ADITruck* T : MemberTrucks)
		if (IsValid(T) && T->SimState() == H->C.Lorry) return T;
	return nullptr;
}

bool UDIHaulSubsystem::IsHome(const ADITruck* Truck) const
{
	const FHaulTruck* H = StateOf(Truck);
	return H && H->C.Lorry && H->C.Home;
}

FString UDIHaulSubsystem::WhyNotTaken(ADITruck* Lorry)
{
	BuildMembers(true);
	const int32 I = MemberTrucks.IndexOfByKey(Lorry);
	if (I == INDEX_NONE) return TEXT("she isn't one of the trucks");
	UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
	return UTF8_TO_TCHAR(DeadIronSim::DeckTakeWhy(Members, size_t(I), Rec ? Rec->World() : nullptr).c_str());
}

double UDIHaulSubsystem::RampsOpen(const ADITruck* Lorry) const
{
	const UDITruckRamps* R = UDITruckRamps::Of(Lorry);
	return R ? double(R->Open()) : -1.0;
}

FString UDIHaulSubsystem::HostStrap(ADITruck* Truck, int32 Wheel, bool bOn)
{
	BuildMembers(true);
	const int32 I = MemberTrucks.IndexOfByKey(Truck);
	if (I == INDEX_NONE) return TEXT("She isn't one of the trucks.");
	const std::string Why = DeadIronSim::DeckStrap(Members, size_t(I), int(Wheel), bOn);
	if (!Why.empty()) return UTF8_TO_TCHAR(Why.c_str());
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] haul: %s wheel %d strap %s"), *Truck->GetName(), Wheel, bOn ? TEXT("on") : TEXT("off"));
	return FString();
}

bool UDIHaulSubsystem::StrapsOn(const ADITruck* Truck, int32& Done, int32& Need) const
{
	Done = 0;
	Need = 0;
	const FHaulTruck* H = StateOf(Truck);
	const ADITruck* L = CarriedOn(Truck);
	if (!H || !L || !Truck->SimState()) return false;
	Done = H->C.StrapCount();
	const DeadIronSim::HaulSpec* Haul = const_cast<UDIHaulSubsystem*>(this)->HaulFor(L);
	const int32 Wheels = int32(Truck->SimState()->Wheels.size());
	Need = Haul && Haul->Deck.LashRings > 0 ? FMath::Max(1, FMath::Min(Haul->Deck.StrapsToLash, Wheels)) : 0;
	return true;
}

bool UDIHaulSubsystem::IsStrapped(const ADITruck* Truck, int32 Wheel) const
{
	const FHaulTruck* H = StateOf(Truck);
	return H && H->C.Lorry && Wheel >= 0 && Wheel < 32 && (H->C.Straps & (1u << unsigned(Wheel))) != 0;
}

bool UDIHaulSubsystem::IsLashed(const ADITruck* Truck) const
{
	const FHaulTruck* H = StateOf(Truck);
	return H && H->C.Lorry && H->C.Lashed;
}

std::vector<DeadIronSim::DeckEvent> UDIHaulSubsystem::TakeEvents()
{
	std::vector<DeadIronSim::DeckEvent> Out;
	Out.swap(Events);
	return Out;
}
