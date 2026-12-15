#include "Vehicle/DITruckSaves.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "Game/DISaveGames.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Fix/Service.h"
#include "Sim/Front/TruckSave.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"

namespace
{
// (1: the first. A save from before had no trucks section at all: its yard as a new game's.)
constexpr int32 SaveVersion = 1;
// How long a stood truck may wait for its fixing and teardown before its state goes on without them (s).
constexpr float MostWait = 10.f;

FString Str(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }
std::string Std(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
} // namespace

UDITruckSaves* UDITruckSaves::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDITruckSaves>() : nullptr;
}

bool UDITruckSaves::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDITruckSaves::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDITruckSaves, STATGROUP_Tickables); }

void UDITruckSaves::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	UDISaveGames::RegisterSection(TEXT("trucks"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDITruckSaves* S = Get(W)) S->SaveTo(Bytes);
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDITruckSaves* S = Get(W)) S->LoadFrom(Bytes);
		});
}

void UDITruckSaves::SaveTo(TArray<uint8>& Out) const
{
	UWorld* W = GetWorld();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!W || !Trucks) return;
	TArray<FSaved> List;
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		ADITruck* T = *It;
		if (!IsValid(T) || !T->ActorHasTag(ADITruck::OwnedTag) || !T->SimState()) continue;
		// (One still waiting for its saved state saves that state, not what was dealt it meanwhile.)
		if (const FPending* P = Pending.FindByPredicate([T](const FPending& Q) { return Q.Truck.Get() == T; }))
		{
			List.Add(P->Saved);
			continue;
		}
		FSaved S;
		S.Name = T->GetName();
		S.Kind = T->Kind.ToString();
		S.Variant = T->Variant.IsNone() ? FString() : T->Variant.ToString();
		S.At = T->GetActorLocation();
		S.Yaw = float(T->GetActorRotation().Yaw);
		S.bOrdered = true;
		S.Sim = Str(DeadIronSave::SaveTruck(*T->SimState()));
		if (const UDIFixComponent* F = T->FindComponentByClass<UDIFixComponent>())
		{
			S.Condition = F->Condition;
			if (F->HostReady()) S.Fix = Str(DeadIronSave::SaveFix(*F->HostFixState()));
		}
		if (const UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>())
		{
			S.Age = Td->Age;
			if (Td->HasStarted())
			{
				S.Teardown = Td->HostSaveText();
				S.Finishes = Td->HostSaveFinishes();
			}
		}
		if (const ADITruck* Tug = Trucks->TugOf(T)) S.Tug = Tug->GetName();
		List.Add(MoveTemp(S));
	}
	FMemoryWriter Ar(Out);
	int32 Version = SaveVersion, N = List.Num();
	Ar << Version << N;
	for (FSaved& S : List)
	{
		Ar << S.Name << S.Kind << S.Variant << S.Condition << S.Tug << S.At << S.Yaw << S.Age << S.bOrdered << S.Sim << S.Fix << S.Teardown;
		int32 NF = S.Finishes.Num();
		Ar << NF;
		for (TPair<FName, FString>& F : S.Finishes)
		{
			FString Part = F.Key.ToString();
			Ar << Part << F.Value;
		}
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: %d truck(s) saved"), N);
}

void UDITruckSaves::LoadFrom(const TArray<uint8>& In)
{
	UWorld* W = GetWorld();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!W || W->GetNetMode() == NM_Client || !Trucks || In.Num() == 0) return;
	FMemoryReader Ar(In);
	int32 Version = 0, N = 0;
	Ar << Version << N;
	if (Version != SaveVersion || N < 0 || N > 64)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: the trucks section is version %d (this build reads %d): the yard as a new game's"), Version, SaveVersion);
		return;
	}
	TArray<FSaved> List;
	for (int32 I = 0; I < N && !Ar.IsError(); ++I)
	{
		FSaved S;
		Ar << S.Name << S.Kind << S.Variant << S.Condition << S.Tug << S.At << S.Yaw << S.Age << S.bOrdered << S.Sim << S.Fix << S.Teardown;
		int32 NF = 0;
		Ar << NF;
		for (int32 J = 0; J < NF && !Ar.IsError(); ++J)
		{
			FString Part, Text;
			Ar << Part << Text;
			S.Finishes.Add(FName(*Part), Text);
		}
		if (!Ar.IsError()) List.Add(MoveTemp(S));
	}
	if (Ar.IsError()) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: the trucks section reads short: %d of %d trucks"), List.Num(), N); }

	// The owned trucks the level stood that the save hasn't got (a yard's start Ranger): the save's yard is the yard.
	TSet<FString> Names;
	for (const FSaved& S : List) Names.Add(S.Name);
	TArray<ADITruck*> Gone;
	for (TActorIterator<ADITruck> It(W); It; ++It)
		if (It->ActorHasTag(ADITruck::OwnedTag) && !Names.Contains(It->GetName())) Gone.Add(*It);
	for (ADITruck* T : Gone)
	{
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: %s (%s) isn't in the save: taken away"), *T->GetName(), *T->Kind.ToString());
		T->Destroy();
	}

	UDIWorkshopSubsystem* Work = UDIWorkshopSubsystem::Get(this);
	UDIFixSubsystem* Fix = UDIFixSubsystem::Get(this);
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	RestoredCount = 0;
	Pending.Reset();
	Hitches.Reset();
	for (FSaved& S : List)
	{
		const FName Kind(*S.Kind);
		// (A kind taken out of the game is left out of an old save, not stood again: the Thane, 14 Dec 2026.)
		if (UDITruckSubsystem::IsRetiredKind(Kind))
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: %s (a %s) is no longer in the game: left out"), *S.Name, *S.Kind);
			continue;
		}
		ADITruck* T = nullptr;
		// (The same truck stood already, by name and kind: that one. Else stood again under its own name.)
		for (TActorIterator<ADITruck> It(W); It; ++It)
			if (It->GetName() == S.Name && It->Kind == Kind && !It->IsActorBeingDestroyed()) T = *It;
		if (!T) T = Trucks->Spawn(Kind, S.At, S.Yaw, FName(*S.Name));
		if (!T)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: %s (a %s) couldn't be stood again"), *S.Name, *S.Kind);
			continue;
		}
		if (T->GetName() != S.Name)
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: %s stood as %s (its name was taken): its upgrades and leaks may not find it"), *S.Name, *T->GetName()); }
		if (!S.Variant.IsEmpty() && T->Variant.ToString() != S.Variant) T->HostSetVariant(FName(*S.Variant));
		T->bRightIfPlacedOver = !T->IsTrailer();
		// (Fitted out as the shed fits one out: its teardown at its age, its fixing found as it was found.)
		if (Work) Work->HostFitOutAged(T, S.Age);
		if (Fix) Fix->HostFitOutAs(T, S.Condition.IsEmpty() ? FString(TEXT("healthy")) : S.Condition);
		if (Shed && S.bOrdered) Shed->HostAdopt(T);
		T->Tags.AddUnique(ADITruck::OwnedTag);
		if (!S.Tug.IsEmpty()) Hitches.Add({T->GetName(), S.Tug});
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: %s (a %s) stood again at %s"), *T->GetName(), *S.Kind, *S.At.ToString());
		FPending P;
		P.Truck = T;
		P.Saved = MoveTemp(S);
		Pending.Add(MoveTemp(P));
	}
}

bool UDITruckSaves::Apply(FPending& P)
{
	ADITruck* T = P.Truck.Get();
	if (!T) return true;
	DeadIronSim::TruckState* S = T->SimState();
	UDIFixComponent* Fix = T->FindComponentByClass<UDIFixComponent>();
	UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>();
	const bool bFixReady = !Fix || Fix->HostReady();
	const bool bTdReady = !Td || Td->HasStarted();
	if (!S || ((!bFixReady || !bTdReady) && P.Waited < MostWait)) return false;
	const FSaved& Sv = P.Saved;
	// Her teardown first (it writes the parts gone into her sim), then her sim's state over what was dealt,
	// then her fixing's caps and taps.
	if (Td && Td->HasStarted() && !Sv.Teardown.IsEmpty() && !Td->HostLoad(Sv.Teardown, Sv.Finishes))
		{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: %s's teardown didn't read"), *T->GetName()); }
	if (!Sv.Sim.IsEmpty() && !DeadIronSave::LoadTruck(Std(Sv.Sim), *S))
		{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: %s's state didn't read"), *T->GetName()); }
	if (Fix && Fix->HostReady() && !Sv.Fix.IsEmpty())
	{
		DeadIronFix::FixState& F = *Fix->HostFixState();
		DeadIronSave::LoadFix(Std(Sv.Fix), F);
		// (The kit isn't saved: a booster pack's leads and batteries lifted out can't come back with it, so
		// her batteries are back in her and no booster across them.)
		F.bBooster = false;
		F.bBatteriesOut = false;
		S->Systems.Boost = false;
		Fix->HostRepublish();
	}
	T->HostControlsFromState();
	RestoredCount++;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: %s is back as it was (%s, tank %.0f L, battery %.0f%%)"), *T->GetName(),
		Sv.Condition.IsEmpty() ? TEXT("sound") : *Sv.Condition, S->Systems.Tank, S->Systems.Charge * 100.0);
	return true;
}

void UDITruckSaves::HitchUp()
{
	UWorld* W = GetWorld();
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!W || !Trucks) return;
	for (const TPair<FString, FString>& H : Hitches)
	{
		ADITruck* Trailer = nullptr;
		ADITruck* Tug = nullptr;
		for (TActorIterator<ADITruck> It(W); It; ++It)
		{
			if (It->GetName() == H.Key) Trailer = *It;
			if (It->GetName() == H.Value) Tug = *It;
		}
		if (!Trailer || !Tug || Trucks->TugOf(Trailer) == Tug) continue;
		if (!Trucks->ToggleHitch(Trailer))
			{ UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: %s couldn't be hitched to %s again (it stands unhitched)"), *H.Key, *H.Value); }
	}
	Hitches.Reset();
}

void UDITruckSaves::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Pending.Num() == 0) return;
	for (int32 I = Pending.Num() - 1; I >= 0; --I)
	{
		Pending[I].Waited += DeltaTime;
		if (Apply(Pending[I])) Pending.RemoveAt(I);
	}
	if (Pending.Num() == 0 && Hitches.Num() > 0) HitchUp();
}
