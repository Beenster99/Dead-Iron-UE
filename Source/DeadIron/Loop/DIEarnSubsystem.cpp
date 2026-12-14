#include "Loop/DIEarnSubsystem.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Director/DIDirectorSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DISaveGames.h"
#include "Loop/DIEarnTest.h"
#include "Loop/DITruckLoop.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Weather/DIWeather.h"

#include <algorithm>

namespace DIEarnDetail
{
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }
constexpr int32 SaveVersion = 1;
// How often the host looks at the standing work (s).
constexpr float StepEvery = 1.f;
// Snow this deep (m) anywhere on the estate counts as lying.
constexpr double SnowLying = 0.02;

const DeadIronSim::Json& LoopJson()
{
	static DeadIronSim::Json J;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		std::string Err;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Loop/loop.json"));
		if (!DeadIronSim::Json::ParseFile(U8(Path), J, &Err)) { UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] earn: can't read Data/Loop/loop.json (%s)"), *S(Err)); }
	}
	return J;
}

// A contract's place in the world (Unreal cm): its truck's, else the place it was posted for.
bool PlaceOf(const UDIContractSubsystem* Con, const DeadIronContracts::Contract& C, FVector& Out, const ADITruck*& Casualty)
{
	Casualty = nullptr;
	if (Con)
		for (const DeadIronContracts::Goal& G : C.What.Goals)
			if (!G.Who.empty())
				if (const ADITruck* T = Con->HostTruckOf(S(G.Who)))
				{
					Casualty = T;
					Out = T->GetActorLocation();
					return true;
				}
	if (C.What.X == 0.0 && C.What.Z == 0.0) return false;
	Out = FVector(C.What.X * 100.0, C.What.Z * 100.0, 0.0);
	return true;
}
} // namespace DIEarnDetail
using namespace DIEarnDetail;

UDIEarnSubsystem* UDIEarnSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIEarnSubsystem>() : nullptr;
}

const DeadIronLoop::BonusTuning& UDIEarnSubsystem::BonusTune()
{
	static DeadIronLoop::BonusTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		if (const DeadIronSim::Json* B = LoopJson().Get("bonus")) T.Load(*B);
	}
	return T;
}

const DeadIronLoop::StandingTuning& UDIEarnSubsystem::StandingTune()
{
	static DeadIronLoop::StandingTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const DeadIronSim::Json* St = LoopJson().Get("standing");
		if (!St || !T.Load(*St)) { UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] earn: loop.json's standing work doesn't read: none offered")); }
	}
	return T;
}

bool UDIEarnSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIEarnSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIEarnSubsystem, STATGROUP_Tickables); }

void UDIEarnSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Arrangements.Tune = StandingTune();
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	UDISaveGames::RegisterSection(TEXT("earn"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDIEarnSubsystem* E = Get(W)) E->SaveTo(Bytes);
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIEarnSubsystem* E = Get(W)) E->LoadFrom(Bytes);
		});
}

void UDIEarnSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADIEarnTest::StartIfAsked(&InWorld);   // (the guest's copy too)
}

// ---- the fleet (every machine) ----

DeadIronLoop::FleetTruck UDIEarnSubsystem::AsFleet(const ADITruck* T)
{
	DeadIronLoop::FleetTruck F;
	const UDITruckLoop* L = UDITruckLoop::Of(T);
	if (!T || !L) return F;
	F.Name = U8(T->GetName());
	F.Kind = DIPartIds::Std(T->Kind);
	F.Title = U8(T->KindTitle());
	F.Caps = L->GetCapabilities();
	F.bOwnRestoration = L->OwnRestoration();
	F.Lie = L->GetHistory().Lie;
	return F;
}

DeadIronLoop::Fleet UDIEarnSubsystem::Fleet(TArray<ADITruck*>* Trucks) const
{
	DeadIronLoop::Fleet Out;
	if (Trucks) Trucks->Reset();
	const UWorld* W = GetWorld();
	if (!W) return Out;
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		const UDITruckLoop* L = UDITruckLoop::Of(*It);
		if (!L || !L->GetHistory().IsTeams() || !IsValid(*It) || It->IsActorBeingDestroyed()) continue;
		Out.push_back(AsFleet(*It));
		if (Trucks) Trucks->Add(*It);
	}
	return Out;
}

bool UDIEarnSubsystem::FleetCan(const std::vector<std::string>& Needs) const { return DeadIronLoop::FleetCan(Fleet(), Needs); }

FString UDIEarnSubsystem::Missing(const TArray<FString>& Needs) const
{
	if (Needs.Num() == 0) return FString();
	std::vector<std::string> N;
	for (const FString& X : Needs) N.push_back(U8(X));
	return S(DeadIronLoop::FleetMissing(Fleet(), N));
}

bool UDIEarnSubsystem::SnowLies(const UObject* WorldContext)
{
	const ADIWeather* Wx = ADIWeather::Get(WorldContext);
	if (!Wx) return false;
	for (const double D : Wx->GetState().Snow)
		if (D >= SnowLying) return true;
	return false;
}

// ---- the bonus (host) ----

DeadIronContracts::Credit UDIEarnSubsystem::HostCredit(const DeadIronContracts::Contract& C) const
{
	DeadIronContracts::Credit Out;
	const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	FVector At;
	const ADITruck* Casualty = nullptr;
	if (!PlaceOf(Con, C, At, Casualty)) return Out;
	TArray<ADITruck*> Trucks;
	const DeadIronLoop::Fleet All = Fleet(&Trucks);
	DeadIronLoop::Fleet Near;
	const double R = BonusTune().Near * 100.0;
	for (int32 I = 0; I < Trucks.Num(); ++I)
		if (Trucks[I] != Casualty && FVector::Dist2D(Trucks[I]->GetActorLocation(), At) <= R) Near.push_back(All[size_t(I)]);
	const int Pick = DeadIronLoop::CreditPick(Near, C.What.Needs);
	if (Pick < 0) return Out;
	const DeadIronLoop::FleetTruck& T = Near[size_t(Pick)];
	Out.Truck = DeadIronLoop::TruckWords(T);
	if (T.bOwnRestoration)
	{
		Out.PayShare = BonusTune().PayShare;
		Out.Rep = BonusTune().Rep;
		Out.Why = "Done with " + Out.Truck;
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn: contract %d done with %s%s"), C.Id, *S(Out.Truck), T.bOwnRestoration ? TEXT(" (the yard's own restoration: bonus)") : TEXT(""));
	return Out;
}

// ---- standing work (host) ----

uint32 UDIEarnSubsystem::Seed() const
{
	const UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this);
	return D ? D->GetDirector().Seed() : 1u;
}

void UDIEarnSubsystem::HostShapeRun(const FString& For, DeadIronContracts::Offer& O) const
{
	const DeadIronLoop::Arrangement* A = Arrangements.Find(DeadIronLoop::Standing::RunId(U8(For)));
	const DeadIronLoop::StandingKind* K = A ? Arrangements.Tune.Find(A->Kind) : nullptr;
	if (!A || !K) return;
	O.Standing = U8(For);
	O.Pay = K->RunPay;
	O.Title = "Standing work: " + O.Title;
	if (!K->Caller.empty()) O.Caller = K->Caller;
	O.Brief = Arrangements.RunWords(*A) + " " + O.Brief;
	// (A run waits on the board as long as the arrangement's interval: the caller rings again after that.)
	O.BoardSeconds = std::max(O.BoardSeconds, K->EveryMinutes * 60.0);
}

void UDIEarnSubsystem::HostTruckLeaving(const ADITruck* T, const FString& Why)
{
	if (!T) return;
	const DeadIronLoop::Arrangement* A = Arrangements.HeldBy(U8(T->GetName()));
	if (!A) return;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn: %s ends: %s"), *S(Arrangements.HoldWords(*A)), *Why);
	const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	Arrangements.TruckGone(U8(T->GetName()), Con ? Con->Now() : 0.0, U8(Why));
}

FString UDIEarnSubsystem::SaleWords(const ADITruck* T) const
{
	if (!T) return FString();
	FString Out;
	if (const DeadIronLoop::Arrangement* A = Arrangements.HeldBy(U8(T->GetName()))) Out = S(Arrangements.HoldWords(*A)) + TEXT(" Selling it ends that.");
	// Work on the board, or on, that it alone of the team's trucks can do.
	TArray<ADITruck*> Trucks;
	DeadIronLoop::Fleet All = Fleet(&Trucks);
	const int32 Me = Trucks.IndexOfByKey(const_cast<ADITruck*>(T));
	if (Me == INDEX_NONE) return Out;
	DeadIronLoop::Fleet Others = All;
	Others.erase(Others.begin() + Me);
	TArray<FString> Lost;
	if (const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this))
		for (const FDIContractView& V : Con->Contracts())
		{
			if (V.Needs.Num() == 0 || (V.Stage != uint8(DeadIronContracts::Stage::Offered) && V.Stage != uint8(DeadIronContracts::Stage::Taken))) continue;
			std::vector<std::string> N;
			for (const FString& X : V.Needs) N.push_back(U8(X));
			if (DeadIronLoop::MeetsAll(All[size_t(Me)].Caps, DeadIronLoop::ParseNeeds(N)) && !DeadIronLoop::FleetCan(Others, N)) Lost.AddUnique(V.Title);
		}
	if (Lost.Num() > 0)
	{
		if (!Out.IsEmpty()) Out += TEXT(" ");
		Out += TEXT("Only it of your trucks can do: ") + FString::Join(Lost, TEXT(", ")) + TEXT(".");
	}
	return Out;
}

int32 UDIEarnSubsystem::HostOfferNow(const FString& Kind)
{
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	const DeadIronLoop::StandingKind* K = Arrangements.Tune.Find(U8(Kind));
	if (!Con || !K) return 0;
	return Con->HostPost(DeadIronLoop::Standing::CardFor(*K, Arrangements.Tune.BoardMinutes), true);
}

void UDIEarnSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	Every += DeltaTime;
	if (Every < StepEvery) return;
	Every = 0.f;
	HostStep();
}

void UDIEarnSubsystem::HostStep()
{
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	DeadIronContracts::Book* B = Con ? Con->HostBook() : nullptr;
	if (!B) return;
	// The book asks before the team takes a card: a truck of the team's that can do its needs (an
	// arrangement's card: one that holds nothing else). (Set again each time: a loaded book is a new one.)
	TWeakObjectPtr<UDIEarnSubsystem> Weak(this);
	B->SetCanDo([Weak](const DeadIronContracts::Offer& O) -> std::string {
		const UDIEarnSubsystem* E = Weak.Get();
		if (!E) return std::string();
		DeadIronLoop::Fleet F = E->Fleet();
		if (!DeadIronLoop::Standing::OfferedKind(O.Standing).empty())
			F.erase(std::remove_if(F.begin(), F.end(), [E](const DeadIronLoop::FleetTruck& T) { return E->Arrangements.HeldBy(T.Name) != nullptr; }), F.end());
		return DeadIronLoop::FleetMissing(F, O.Needs);
	});
	HostAgreements();
	HostOffers();
	HostRuns();
}

void UDIEarnSubsystem::HostAgreements()
{
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	DeadIronContracts::Book* B = Con ? Con->HostBook() : nullptr;
	if (!B) return;
	TArray<int32> Agreed;
	for (const DeadIronContracts::Contract& C : B->All())
		if (C.At == DeadIronContracts::Stage::Taken && !DeadIronLoop::Standing::OfferedKind(C.What.Standing).empty()) Agreed.Add(C.Id);
	for (const int32 Id : Agreed)
	{
		const DeadIronContracts::Contract* C = B->Find(Id);
		const std::string Kind = DeadIronLoop::Standing::OfferedKind(C->What.Standing);
		// The truck that holds it: one that can do it and holds nothing else, the yard's own restoration first.
		const DeadIronLoop::Fleet All = Fleet();
		DeadIronLoop::Fleet Free;
		for (const DeadIronLoop::FleetTruck& T : All)
			if (!Arrangements.HeldBy(T.Name)) Free.push_back(T);
		std::vector<size_t> Able = DeadIronLoop::Able(Free, C->What.Needs);
		std::stable_sort(Able.begin(), Able.end(), [&Free](size_t A, size_t Bi) { return Free[A].bOwnRestoration && !Free[Bi].bOwnRestoration; });
		if (Able.empty())
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] earn: standing work '%s' taken with no free truck that can hold it: handed back"), *S(C->What.Title));
			B->GiveUp(Id, Con->Now());
			continue;
		}
		const DeadIronLoop::FleetTruck& T = Free[Able.front()];
		const int A = Arrangements.Agree(Kind, T.Name, T.Title, Con->Now());
		B->Close(Id, Con->Now());
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn: standing work %d agreed: %s holds %s"), A, *S(T.Title), *S(Kind));
	}
}

void UDIEarnSubsystem::HostOffers()
{
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	DeadIronContracts::Book* B = Con ? Con->HostBook() : nullptr;
	// (The hands-off checks post what they need themselves.)
	if (!B || !UDIContractSubsystem::TestRole().IsEmpty()) return;
	int Open = 0;
	for (const DeadIronContracts::Contract& C : B->All())
		if (C.At == DeadIronContracts::Stage::Offered && !DeadIronLoop::Standing::OfferedKind(C.What.Standing).empty()) ++Open;
	// (The fleet's free trucks: a kind one of them could hold leans in.)
	DeadIronLoop::Fleet Free;
	for (const DeadIronLoop::FleetTruck& T : Fleet())
		if (!Arrangements.HeldBy(T.Name)) Free.push_back(T);
	const std::string Kind = Arrangements.OfferDue(Con->Now(), Open, B->TierOpen(), [&Free](const std::vector<std::string>& N) { return DeadIronLoop::FleetCan(Free, N); }, Seed());
	if (Kind.empty()) return;
	Arrangements.Offered(Con->Now(), Seed());
	if (const DeadIronLoop::StandingKind* K = Arrangements.Tune.Find(Kind))
	{
		const int32 Id = Con->HostPost(DeadIronLoop::Standing::CardFor(*K, Arrangements.Tune.BoardMinutes));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn: standing work offered: %s (%d)"), *S(K->Name), Id);
	}
}

void UDIEarnSubsystem::HostRuns()
{
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	DeadIronContracts::Book* B = Con ? Con->HostBook() : nullptr;
	if (!B) return;
	const double Now = Con->Now();
	const bool bSnow = SnowLies(this);
	// Runs out: done, or missed.
	for (const DeadIronLoop::Arrangement& A : std::vector<DeadIronLoop::Arrangement>(Arrangements.All()))
	{
		if (A.bEnded || A.Run == 0) continue;
		const DeadIronContracts::Contract* C = B->Find(A.Run);
		if (C && (C->At == DeadIronContracts::Stage::Offered || C->At == DeadIronContracts::Stage::Taken)) continue;
		const bool bDone = C && (C->At == DeadIronContracts::Stage::Done || C->At == DeadIronContracts::Stage::Late);
		Arrangements.RunEnded(A.Id, bDone, C ? C->Paid + C->Bonus : 0, Now, bSnow);
		const DeadIronLoop::Arrangement* After = Arrangements.Find(A.Id);
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn: standing work %d's run %s. %s"), A.Id, bDone ? TEXT("done") : TEXT("missed"), After ? *S(Arrangements.HoldWords(*After)) : TEXT(""));
	}
	// Runs due: dealt by the director as its own kind of job, posted as the arrangement's.
	UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
	for (const int Id : Arrangements.RunsDue(Now))
	{
		const DeadIronLoop::Arrangement* A = Arrangements.Find(Id);
		const DeadIronLoop::StandingKind* K = A ? Arrangements.Tune.Find(A->Kind) : nullptr;
		if (!K) continue;
		const int32 N = Dir ? Dir->HostDealNow(DeadIronDirector::Source::Board, S(K->Type), K->Variant.empty() ? FString(TEXT("-")) : S(K->Variant), S(DeadIronLoop::Standing::RunKey(Id))) : 0;
		const int32 Contract = N > 0 ? Dir->ContractOf(N) : 0;
		Arrangements.RunPosted(Id, Contract, Now);
		if (Contract > 0) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn: standing work %d's run posted (contract %d)."), Id, Contract); }
	}
}

// ---- the save ----

void UDIEarnSubsystem::SaveTo(TArray<uint8>& Out) const
{
	FMemoryWriter Ar(Out);
	int32 Version = SaveVersion;
	FString Text = S(Arrangements.Save());
	Ar << Version << Text;
}

void UDIEarnSubsystem::LoadFrom(const TArray<uint8>& In)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || In.Num() == 0) return;
	FMemoryReader Ar(In);
	int32 Version = 0;
	FString Text;
	Ar << Version << Text;
	if (Ar.IsError() || Version != SaveVersion || !Arrangements.Load(U8(Text)))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: the earn section didn't read (version %d): no standing work kept"), Version);
		return;
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: %d standing arrangements held"), Arrangements.Held());
}
