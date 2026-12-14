#include "Loop/DICommissionSubsystem.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Director/DIDirectorSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "Game/DICharacter.h"
#include "Game/DISaveGames.h"
#include "GameFramework/Pawn.h"
#include "Haul/DIHaulSubsystem.h"
#include "Loop/DICommissionHands.h"
#include "Loop/DICommissionSheet.h"
#include "Loop/DICommissionTest.h"
#include "Loop/DILoopSubsystem.h"
#include "Loop/DITruckLoop.h"
#include "Misc/Paths.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Fix/Faults.h"
#include "Sim/Shop/TruckSale.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Workshop/DITeardownComponent.h"
#include "Wreck/DIWreckSubsystem.h"

#include <algorithm>
#include <sstream>

const FName UDICommissionSubsystem::CustomerTag(TEXT("DICustomer"));
const FName UDICommissionSubsystem::GoalKey(TEXT("commission"));
TFunction<ADITruck*(ADITruck*, FName)> UDICommissionSubsystem::StandHitched;
TFunction<bool(const ADITruck*, const ADITruck*, FString&)> UDICommissionSubsystem::Lashed;
float UDICommissionSubsystem::ComeAfter = 600.f;

namespace DICommissionDetail
{
using DeadIronLoop::Commission;
using EStep = DeadIronLoop::Commission::EStep;

FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }

constexpr float StepEvery = 0.5f;
constexpr float ArriveCm = 2500.f;      // a truck this near the customer's place is delivered (when stopped)
constexpr float LookerCm = 3000.f;      // ... with someone this near it, for the customer to show it to
constexpr double StoppedMs = 0.5;       // m/s: stopped
constexpr float YardCm = 9000.f;        // a truck this near the yard's middle is "in the yard" (collected)
constexpr float GoneCm = 15000.f;       // what has gone to the customer goes once nobody is this near
constexpr float GoneAfter = 20.f;       // ... for this long (s)
constexpr float DriveMost = 240.f;      // a rig that can't get away goes once nobody is near after this long (s)
constexpr double PathM = 450.0;         // how far down the way out of the yard the rig drives (m)
constexpr int32 KeepGone = 12;          // ended commissions kept (the save, the log)
constexpr uint32 SaveVersion = 1;

const DeadIronSim::Json& CommissionJson()
{
	static DeadIronSim::Json J;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		std::string Err;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Loop/commissions.json"));
		if (!DeadIronSim::Json::ParseFile(U8(Path), J, &Err))
		{
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] commissions: can't read Data/Loop/commissions.json (%s): none will be dealt"), *S(Err));
		}
	}
	return J;
}

bool Has(const std::vector<std::string>& L, const std::string& X) { return std::find(L.begin(), L.end(), X) != L.end(); }

// A small stream of the game's own (as the director's), for where a customer's place is.
uint32 Mix(uint32 A, uint32 B)
{
	uint32 H = (A * 2654435761u) ^ ((B + 0x632BE5ABu) * 2246822519u);
	H ^= H >> 16;
	H *= 3266489917u;
	H ^= H >> 13;
	return H ? H : 1u;
}
} // namespace DICommissionDetail
using namespace DICommissionDetail;

UDICommissionSubsystem* UDICommissionSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDICommissionSubsystem>() : nullptr;
}

const DeadIronLoop::CommissionTuning& UDICommissionSubsystem::Tune()
{
	static DeadIronLoop::CommissionTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		if (!T.Load(CommissionJson()))
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] commissions: commissions.json is missing a customer: those aren't dealt"));
		}
	}
	return T;
}

bool UDICommissionSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }
TStatId UDICommissionSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDICommissionSubsystem, STATGROUP_Tickables); }

bool UDICommissionSubsystem::IsHost() const
{
	const UWorld* W = GetWorld();
	return W && W->GetNetMode() != NM_Client;
}

double UDICommissionSubsystem::Now() const
{
	const UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	return C ? C->Now() : 0.0;
}

void UDICommissionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	UDISaveGames::RegisterSection(TEXT("commission"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDICommissionSubsystem* Sub = Get(W))
			{
				const FTCHARToUTF8 T(*Sub->SaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDICommissionSubsystem* Sub = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				Sub->LoadText(FString(T.Length(), T.Get()));
			}
		});
}

void UDICommissionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADICommissionTest::StartIfAsked(&InWorld);
	// The hands on every machine's players (their own pawn's ticks there), the sheets drawn where they replicate.
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { FitOut(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) FitOut(*It);
	if (InWorld.GetNetMode() == NM_Client) return;
	if (UDIContractSubsystem* C = UDIContractSubsystem::Get(this))
		C->SetCustomFacts(GoalKey, [this](const DeadIronContracts::Contract& Co, const DeadIronContracts::Goal& G) { return Holds(Co, G); });
	(void)Tune();
}

void UDICommissionSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDICommissionSubsystem::FitOut(AActor* A)
{
	ADICharacter* P = Cast<ADICharacter>(A);
	if (!P || P->FindComponentByClass<UDICommissionHands>()) return;
	UDICommissionHands* H = NewObject<UDICommissionHands>(P, TEXT("CommissionHands"));
	P->AddInstanceComponent(H);
	H->RegisterComponent();
}

bool UDICommissionSubsystem::Holds(const DeadIronContracts::Contract& Co, const DeadIronContracts::Goal& G) const
{
	(void)G;
	const Commission* C = FindByContract(Co.Id);
	return C && C->Step == EStep::Accepted;
}

const DeadIronLoop::Commission* UDICommissionSubsystem::FindByContract(int32 Contract) const
{
	for (const Commission& C : List)
		if (C.Contract == Contract) return &C;
	return nullptr;
}

ADITruck* UDICommissionSubsystem::RigOf(int32 Contract) const
{
	const FLive* L = Lives.Find(Contract);
	return L ? L->Rig.Get() : nullptr;
}

ADITruck* UDICommissionSubsystem::TrailerOf(int32 Contract) const
{
	const FLive* L = Lives.Find(Contract);
	return L ? L->Trailer.Get() : nullptr;
}

bool UDICommissionSubsystem::RigDriving(int32 Contract) const
{
	const FLive* L = Lives.Find(Contract);
	return L && L->Driving >= 0.f;
}

void UDICommissionSubsystem::HostTestLoaded(int32 Contract) { Lives.FindOrAdd(Contract).bTestLoaded = true; }

// ----- every tick -----

void UDICommissionSubsystem::Tick(float DeltaTime)
{
	if (!IsHost()) return;
	DriveRigs(DeltaTime);
	SinceStep += DeltaTime;
	if (SinceStep < StepEvery) return;
	HostStep(SinceStep);
	SinceStep = 0.f;
}

void UDICommissionSubsystem::HostStep(float Dt)
{
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (!Con || !Con->HostBook()) return;
	Sync();
	DealIfDue();
	StampRunning();
	for (Commission& C : List) Work(C, Dt);
	Leads();
	// (Ended ones kept a while, the newest last.)
	int32 GoneCount = 0;
	for (const Commission& C : List) GoneCount += C.Step == EStep::Gone ? 1 : 0;
	for (auto It = List.begin(); GoneCount > KeepGone && It != List.end();)
		if (It->Step == EStep::Gone && !Lives.Contains(It->Contract))
		{
			It = List.erase(It);
			--GoneCount;
		}
		else ++It;
}

// The book's word on each commission's card: taken, or over.
void UDICommissionSubsystem::Sync()
{
	DeadIronContracts::Book* B = UDIContractSubsystem::Get(this)->HostBook();
	for (Commission& C : List)
	{
		if (C.Step == EStep::Gone) continue;
		const DeadIronContracts::Contract* K = B->Find(C.Contract);
		const DeadIronContracts::Stage At = K ? K->At : DeadIronContracts::Stage::Expired;
		if (At == DeadIronContracts::Stage::Taken)
		{
			if (C.Step == EStep::Offered)
			{
				C.Step = EStep::Taken;
				C.StepAt = Now();
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: %d (%s for %s) taken."), C.N, *S(C.Kind), *S(C.Person));
			}
			continue;
		}
		if (At == DeadIronContracts::Stage::Offered) continue;
		// Paid, handed back, or the card came down.
		const bool bPaid = At == DeadIronContracts::Stage::Done || At == DeadIronContracts::Stage::Late;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: %d (%s for %s) over: %s."), C.N, *S(C.Kind), *S(C.Person), *S(DeadIronContracts::Name(At)));
		if (!bPaid && (C.Step == EStep::Called || C.Step == EStep::Arrived))
			Tell(FString::Printf(TEXT("%s has heard the commission is off, and goes home"), *S(C.Person)));
		const bool bRigGoes = !bPaid;
		C.Step = EStep::Gone;
		C.StepAt = Now();
		Clear(C.Contract, bRigGoes);
	}
}

void UDICommissionSubsystem::Clear(int32 Contract, bool bRigToo)
{
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
		if (UDICommissionSheet* Sh = UDICommissionSheet::Of(*It))
			if (Sh->Contract() == Contract) Sh->HostClear();
	FLive* L = Lives.Find(Contract);
	if (!L || !bRigToo) return;
	// A rig that never got its truck drives away empty (or goes at once if nobody is about to see it).
	if (L->Rig.IsValid() && L->Driving < 0.f) L->Driving = 0.f;
	if (!L->Rig.IsValid()) Lives.Remove(Contract);
}

void UDICommissionSubsystem::StampRunning()
{
	const double T = Now();
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
		if (It->ActorHasTag(ADITruck::OwnedTag) && It->ShownRunning()) LastRan.Add(It->GetName(), T);
}

// ----- dealing -----

void UDICommissionSubsystem::DealIfDue()
{
	const DeadIronLoop::CommissionTuning& T = Tune();
	UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
	if (!Dir || !Dir->IsReady() || Dir->GetDirector().Pool().empty()) return;
	// (A test deals its own.)
	if (!ADICommissionTest::Role().IsEmpty()) return;
	if (Seed == 0) Seed = Mix(Dir->GetDirector().Seed(), 0xC0FFEEu);
	const double At = Now();
	if (NextDeal < 0.0) NextDeal = At + T.First;
	if (At < NextDeal) return;
	int32 Open = 0;
	for (const Commission& C : List) Open += C.Step == EStep::Offered ? 1 : 0;
	if (Open >= T.Open) return;
	Commission C;
	if (Deal(Dealt + 1, C, nullptr, false))
	{
		++Dealt;
		Post(C, false);
	}
	// The next one some time on, whether or not this one fitted (times 0.7 .. 1.3).
	const double Luck = double(Mix(Seed, uint32(Dealt) + 101u) % 1000u) / 1000.0;
	NextDeal = At + T.Every * (0.7 + 0.6 * Luck);
}

bool UDICommissionSubsystem::Deal(int32 N, Commission& C, const FVector* Place, bool bAnyTier)
{
	const DeadIronLoop::CommissionTuning& T = Tune();
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
	if (!Con || !Dir) return false;
	std::map<std::string, int> Prices;
	for (const auto& KV : T.Tiers) Prices[KV.first] = UDIShopSubsystem::ListPrice(FName(S(KV.first)));
	// The rigs the game can stand: the Lomond Carrier always, the car trailer once its thread has wired it.
	std::vector<std::string> Rigs = {"carrier"};
	if (StandHitched && Lashed) Rigs.push_back("cartrailer");
	if (!DeadIronLoop::DealCommission(T, Seed ? Seed : 1u, N, bAnyTier ? 5 : Con->TierOpen(), Prices, Rigs, C)) return false;
	if (C.How == DeadIronLoop::EHandover::Collect)
	{
		const DeadIronDirector::Point Y = Dir->Yard();
		C.X = Y.X;
		C.Z = Y.Z;
		C.PlaceName = "the yard";
		return true;
	}
	if (Place)
	{
		C.X = Place->X / 100.0;
		C.Z = Place->Y / 100.0;
		C.PlaceName = "here";
		return true;
	}
	// The customer's place: a firm, level spot by a track the trucks can reach (the director's pool), as far
	// out as the commission's tier lets the team go, the same from the seed on every machine and after a save.
	const DeadIronDirector::Director& D = Dir->GetDirector();
	const int32 Tier = DeadIronLoop::TierOf(T, C);
	const double Far = D.Tuning().TierFar[FMath::Clamp(Tier, 1, 5) - 1];
	std::vector<const DeadIronDirector::Site*> Fit;
	for (const DeadIronDirector::Site& Si : D.Pool())
		if (Si.Kind == DeadIronDirector::Spot::Track && Si.FromYard >= 500.0 && Si.FromYard <= Far) Fit.push_back(&Si);
	if (Fit.empty()) return false;
	const DeadIronDirector::Site& At = *Fit[Mix(Seed ? Seed : 1u, uint32(N) * 31u + 7u) % Fit.size()];
	C.X = At.X;
	C.Z = At.Z;
	C.PlaceName = U8(Dir->NameOfPlace(At));
	return true;
}

FString UDICommissionSubsystem::KindName(const std::string& Kind) const
{
	FString K = S(Kind);
	if (K.Len() > 0) K[0] = FChar::ToUpper(K[0]);
	return K;
}

int32 UDICommissionSubsystem::Post(Commission& C, bool bAnyTier)
{
	const DeadIronLoop::CommissionTuning& T = Tune();
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (!Con) return 0;
	const DeadIronLoop::CommissionTuning::Customer& Cu = T.Of(C.Who);
	DeadIronContracts::Offer O;
	O.Type = U8(GoalKey.ToString());
	O.From = DeadIronContracts::Source::Board;
	O.Tier = DeadIronLoop::TierOf(T, C);
	O.Title = C.Title(U8(KindName(C.Kind)));
	O.Caller = C.Person;
	O.PlaceName = C.PlaceName;
	O.X = C.X;
	O.Z = C.Z;
	O.Pay = C.Base;
	O.BoardSeconds = T.BoardMinutes * 60.0;
	// A rough date: hours of play, an hour a working day.
	const double Luck = double(Mix(Seed ? Seed : 1u, uint32(C.N) * 13u + 3u) % 1000u) / 1000.0;
	O.WorkSeconds = (Cu.Hours[0] + (Cu.Hours[1] - Cu.Hours[0]) * Luck) * 3600.0;
	O.bNeverLost = true;
	O.LateFloor = Cu.LateFloor;
	O.Seed = "commission:" + std::to_string(C.N);
	DeadIronContracts::Goal G;
	G.Kind = "custom";
	G.Arg = U8(GoalKey.ToString());
	O.Goals.push_back(G);
	O.Brief = C.Brief(U8(KindName(C.Kind)));
	const int32 Id = Con->HostPost(O, bAnyTier);
	if (Id <= 0) return 0;
	// (The book pays on the game's Economy level: the card's pay is the base from now on.)
	if (const DeadIronContracts::Contract* K = Con->HostBook()->Find(Id)) C.Base = K->What.Pay;
	C.Contract = Id;
	C.Step = EStep::Offered;
	C.StepAt = Now();
	List.push_back(C);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: %d posted (contract %d): %s, %s customer, %s, pays %d (%d with every extra). %s"), C.N, Id, *S(O.Title),
		*S(DeadIronLoop::CustomerWord(C.Who)), C.How == DeadIronLoop::EHandover::Collect ? TEXT("collected") : *S("delivered to " + C.PlaceName), C.Base, C.Most(T), *S(O.Brief));
	return Id;
}

int32 UDICommissionSubsystem::HostDealFor(DeadIronLoop::ECustomer Who, FName Kind, DeadIronLoop::EHandover How, const std::vector<DeadIronLoop::BriefItem>& Items, const FVector* Place)
{
	const DeadIronLoop::CommissionTuning& T = Tune();
	if (Seed == 0) Seed = 77u;
	Commission C;
	// (Deal one of that customer for the people and words, then set what the test asks.)
	bool bGot = false;
	for (int32 Try = 0; Try < 40 && !bGot; ++Try)
	{
		Commission Tmp;
		if (Deal(Dealt + 1 + Try * 1000, Tmp, Place, true) && Tmp.Who == Who)
		{
			C = Tmp;
			bGot = true;
		}
	}
	if (!bGot) return 0;
	++Dealt;
	C.Kind = DIPartIds::Std(Kind);
	C.Items = Items;
	C.How = How;
	const auto Co = T.Collect.find(C.Kind);
	C.Rig = How == DeadIronLoop::EHandover::Collect && Co != T.Collect.end() ? Co->second : std::string();
	if (How == DeadIronLoop::EHandover::Collect)
	{
		if (UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this))
		{
			C.X = Dir->Yard().X;
			C.Z = Dir->Yard().Z;
		}
		C.PlaceName = "the yard";
	}
	else if (Place)
	{
		C.X = Place->X / 100.0;
		C.Z = Place->Y / 100.0;
		C.PlaceName = "here";
	}
	C.Base = std::max(5, int(FMath::RoundToInt(UDIShopSubsystem::ListPrice(Kind) * T.Of(Who).Share / 5.0)) * 5);
	return Post(C, true);
}

// ----- the world -----

TArray<ADITruck*> UDICommissionSubsystem::TrucksOf(const FString& Kind) const
{
	TArray<ADITruck*> Out;
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
		if (It->ActorHasTag(ADITruck::OwnedTag) && !It->ActorHasTag(CustomerTag) && DIPartIds::Canon(It->Kind) == Kind) Out.Add(*It);
	return Out;
}

TArray<APawn*> UDICommissionSubsystem::Players() const
{
	TArray<APawn*> Out;
	for (TActorIterator<ADICharacter> It(GetWorld()); It; ++It)
		if (It->GetController()) Out.Add(*It);
	return Out;
}

bool UDICommissionSubsystem::AnyoneWithin(const FVector& At, float Cm) const
{
	for (APawn* P : Players())
		if (FVector::Dist(P->GetActorLocation(), At) <= Cm) return true;
	// (Someone driving: their pawn rides in the cab, but the truck's place is the one that counts.)
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
		if (It->GetController() && FVector::Dist(It->GetActorLocation(), At) <= Cm) return true;
	return false;
}

void UDICommissionSubsystem::Tell(const FString& Line, const FVector* Near, float Within) const
{
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: said: %s"), *Line);
	for (APawn* P : Players())
	{
		if (Near && FVector::Dist(P->GetActorLocation(), *Near) > Within) continue;
		if (UDICommissionHands* H = P->FindComponentByClass<UDICommissionHands>()) H->ClientSay(Line);
	}
}

FVector UDICommissionSubsystem::PlaceOf(const Commission& C) const
{
	if (const UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this)) return Dir->GroundAt(C.X, C.Z);
	return FVector(C.X * 100.0, C.Z * 100.0, 0.0);
}

DeadIronLoop::TruckLook UDICommissionSubsystem::HostLook(ADITruck* Truck) const
{
	DeadIronLoop::TruckLook L;
	if (!Truck) return L;
	L.Kind = DIPartIds::Std(Truck->Kind);
	UDITeardownComponent* Td = Truck->FindComponentByClass<UDITeardownComponent>();
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	// Its history: bought refurbished off the board, and how much of it the team has had a hand in.
	if (const UDITruckLoop* Lp = UDITruckLoop::Of(Truck))
	{
		const DeadIronLoop::History& H = Lp->GetHistory();
		L.bDealer = H.Origin == DeadIronLoop::EOrigin::Bought && H.Condition == "new";
		if (R) L.Restored = H.Count(*R, UDILoopSubsystem::GoneOf(Truck), UDILoopSubsystem::HistoryTune()).Restored();
		L.Can = Lp->GetCapabilities();
	}
	// Running now, or seen running lately.
	const double* Ran = LastRan.Find(Truck->GetName());
	L.bRuns = Truck->ShownRunning() || (Ran && Now() - *Ran <= Tune().RanWithin);
	if (const UDIFixComponent* Fix = Truck->FindComponentByClass<UDIFixComponent>())
		for (const FString& Id : Fix->HostFaults())
			if (const DeadIronFix::FaultDef* F = DeadIronFix::FaultById(U8(Id))) L.FaultSystems.push_back(DeadIronLoop::FaultSystemWord(int(F->System)));
	// Its counted parts as a buyer surveys them, with their paint.
	if (const UDIWreckSubsystem* W = UDIWreckSubsystem::Get(this))
	{
		DeadIronShop::SaleLook SL;
		int32 Off = 0;
		W->HostSaleLook(Truck, SL.Parts, Off);
		SL.Off = Off;
		L.Missing = Off;
		L.BodyScore = DeadIronShop::BodyScore(SL, W->SurveyRules());
		for (const DeadIronSurvey::PartLook& P : SL.Parts)
		{
			DeadIronLoop::LookedPart LP;
			LP.Id = P.Id;
			LP.Label = P.Label;
			LP.Grime = P.Grime;
			LP.Holes = P.Holes;
			const DeadIronWorkshop::Place* Pl = R ? R->Find(P.Id) : nullptr;
			LP.bPaintable = Pl && Pl->Paintable();
			if (Td)
				if (const DeadIronWorkshop::PartFinish* F = Td->HostFinishFor(FName(S(P.Id))))
				{
					LP.bRepainted = !F->Finish.empty();
					LP.Colour = F->Colour;
					// (Holes under filler count as closed as the filler goes in; plates close them outright.)
					LP.Holes = F->Holes * (1.0 - FMath::Clamp(F->Filled, 0.0, 1.0));
				}
			L.Parts.push_back(LP);
		}
	}
	if (R && Td)
		for (const DeadIronWorkshop::Place& P : R->Places)
			if (P.Wheel >= 0 && P.Upgrade.empty() && Td->IsGone(FName(S(P.Id)))) ++L.WheelsOff;
	if (const UDIVehicleUpgradeSubsystem* U = UDIVehicleUpgradeSubsystem::Get(this))
		for (const auto& E : U->FittedOn(Truck)) L.Upgrades.push_back(E.first);
	return L;
}

// The sheet on the truck nearest the brief, off every other.
void UDICommissionSubsystem::Sheets(const Commission& C, ADITruck* Best, const std::vector<DeadIronLoop::CheckLine>& Lines)
{
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
	{
		UDICommissionSheet* Sh = UDICommissionSheet::Of(*It);
		if (*It == Best) continue;
		if (Sh && Sh->Contract() == C.Contract) Sh->HostClear();
	}
	if (!Best) return;
	UDICommissionSheet* Sh = UDICommissionSheet::Of(Best);
	if (!Sh)
	{
		Sh = NewObject<UDICommissionSheet>(Best, TEXT("CommissionSheet"));
		Best->AddInstanceComponent(Sh);
		Sh->RegisterComponent();
	}
	// (Another commission's sheet already on it keeps it: one sheet a truck.)
	if (Sh->Contract() != 0 && Sh->Contract() != C.Contract) return;
	const FString Head = FString::Printf(TEXT("%s: %s"), *KindName(C.Kind), *S(C.Customer()));
	FString Foot;
	if (C.How == DeadIronLoop::EHandover::Collect)
		Foot = C.Step == EStep::Taken ? TEXT("Collected at the yard: they come once it's ready")
			 : C.Step == EStep::Called ? TEXT("They're on their way")
									   : (C.Rig == "carrier" ? TEXT("Winch it up their deck, home at the headboard, ramps up") : TEXT("Load it on their trailer and strap it down"));
	else Foot = FString::Printf(TEXT("Deliver to %s (%s)"), *S(C.At), *S(C.PlaceName));
	Sh->HostSet(C.Contract, Head, S(DeadIronLoop::Sheet(Lines)) + Foot);
}

void UDICommissionSubsystem::Work(Commission& C, float Dt)
{
	if (C.Step == EStep::Offered || C.Step == EStep::Gone)
	{
		(void)Dt;
		return;
	}
	const DeadIronLoop::CommissionTuning& T = Tune();
	FLive& L = Lives.FindOrAdd(C.Contract);
	if (C.Step == EStep::Accepted)
	{
		// Handed over: it goes once nobody is near (a collected one drives off: DriveRigs).
		ADITruck* H = L.Handed.Get();
		if (C.How == DeadIronLoop::EHandover::Deliver && H)
		{
			L.Quiet = AnyoneWithin(H->GetActorLocation(), GoneCm) ? 0.f : L.Quiet + StepEvery;
			if (L.Quiet >= GoneAfter && !H->GetController())
			{
				H->Destroy();
				Lives.Remove(C.Contract);
			}
		}
		return;
	}
	// The team's trucks of that kind, the one nearest the brief first.
	ADITruck* Best = nullptr;
	std::vector<DeadIronLoop::CheckLine> BestLines;
	int32 BestScore = -1;
	const FVector Place = PlaceOf(C);
	for (ADITruck* Tr : TrucksOf(S(C.Kind)))
	{
		const std::vector<DeadIronLoop::CheckLine> Lines = DeadIronLoop::Check(C.Items, HostLook(Tr), T);
		int32 Score = 0;
		for (const DeadIronLoop::CheckLine& Li : Lines) Score += Li.bMet ? (Li.Item.bMust ? 100 : 1) : 0;
		// (A tie: the one nearer where it is going.)
		if (Score > BestScore || (Score == BestScore && Best && FVector::DistSquared(Tr->GetActorLocation(), Place) < FVector::DistSquared(Best->GetActorLocation(), Place)))
		{
			Best = Tr;
			BestLines = Lines;
			BestScore = Score;
		}
	}
	Sheets(C, Best, BestLines);
	UDICommissionSheet* Sh = UDICommissionSheet::Of(Best);

	if (C.How == DeadIronLoop::EHandover::Deliver)
	{
		// At the customer's place, stopped, with someone there to show it: they look it over.
		bool bThere = false;
		for (ADITruck* Tr : TrucksOf(S(C.Kind)))
		{
			const DeadIronSim::TruckState* St = Tr->SimState();
			if (FVector::Dist2D(Tr->GetActorLocation(), Place) > ArriveCm || (St && FMath::Abs(St->Speed) > StoppedMs) || !AnyoneWithin(Tr->GetActorLocation(), LookerCm)) continue;
			bThere = true;
			const std::vector<DeadIronLoop::CheckLine> Lines = DeadIronLoop::Check(C.Items, HostLook(Tr), T);
			UDICommissionSheet* TS = UDICommissionSheet::Of(Tr);
			if (DeadIronLoop::MustsMet(Lines))
			{
				if (Tr != Best) Sheets(C, Tr, Lines);
				TS = UDICommissionSheet::Of(Tr);
				const int32 Price = C.PriceFor(Lines, T);
				if (TS && !TS->Ready())
				{
					const FVector At = Tr->GetActorLocation();
					Tell(FString::Printf(TEXT("%s looks the %s over: \"That'll do nicely.\" Click it to hand it over for %s pounds"), *S(C.Person), *KindName(C.Kind), *FString::FormatAsNumber(Price)), &At, LookerCm);
				}
				if (TS) TS->HostReady(true, S(C.Person), Price);
				C.Told.clear();
			}
			else
			{
				if (TS) TS->HostReady(false);
				const std::string Short = DeadIronLoop::Shortfall(Lines);
				if (Short != C.Told)
				{
					C.Told = Short;
					const FVector At = Tr->GetActorLocation();
					Tell(FString::Printf(TEXT("%s looks the %s over: \"%s\""), *S(C.Person), *KindName(C.Kind), *S(Short)), &At, LookerCm);
				}
			}
			break;
		}
		if (!bThere)
			for (ADITruck* Tr : TrucksOf(S(C.Kind)))
				if (UDICommissionSheet* TS = UDICommissionSheet::Of(Tr))
					if (TS->Contract() == C.Contract) TS->HostReady(false);
		(void)Sh;
		return;
	}

	// Collected at the yard.
	const UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
	const FVector Yard = Dir ? Dir->GroundAt(Dir->Yard().X, Dir->Yard().Z) : Place;
	if (C.Step == EStep::Taken)
	{
		// Ready in the yard: they're told, and come.
		for (ADITruck* Tr : TrucksOf(S(C.Kind)))
			if (FVector::Dist2D(Tr->GetActorLocation(), Yard) <= YardCm && DeadIronLoop::MustsMet(DeadIronLoop::Check(C.Items, HostLook(Tr), T)))
			{
				C.Step = EStep::Called;
				C.StepAt = Now();
				const int32 Mins = FMath::Max(1, FMath::RoundToInt(ComeAfter / 60.f));
				Tell(FString::Printf(TEXT("You ring %s: the %s is ready. \"I'll be round for it in about %d minutes, with %s.\""), *S(C.Person), *KindName(C.Kind), Mins,
					C.Rig == "carrier" ? TEXT("the lorry") : TEXT("a car trailer")));
				break;
			}
		return;
	}
	if (C.Step == EStep::Called)
	{
		if (Now() - C.StepAt < ComeAfter) return;
		if (StandRig(C))
		{
			C.Step = EStep::Arrived;
			C.StepAt = Now();
			C.Told.clear();
			Tell(FString::Printf(TEXT("%s is in the yard for the %s: %s"), *S(C.Person), *KindName(C.Kind),
				C.Rig == "carrier" ? TEXT("let the lorry's ramps down, winch it up the deck and home to the headboard, then put the ramps up") : TEXT("load it on the car trailer and strap it down")));
		}
		return;
	}
	if (C.Step == EStep::Arrived)
	{
		if (!L.Rig.IsValid())
		{
			// (Their rig went: they'll be back.)
			C.Step = EStep::Called;
			C.StepAt = Now() - ComeAfter + 60.0;
			return;
		}
		for (ADITruck* Tr : TrucksOf(S(C.Kind)))
		{
			FString Why;
			if (!IsLoaded(C, L, Tr, Why)) continue;
			const std::vector<DeadIronLoop::CheckLine> Lines = DeadIronLoop::Check(C.Items, HostLook(Tr), T);
			if (DeadIronLoop::MustsMet(Lines))
			{
				Accept(C, Tr, Lines);
				L.Driving = 0.f;
				Tell(FString::Printf(TEXT("%s checks the straps and pays: \"Grand job.\" Off it goes"), *S(C.Person)));
				return;
			}
			const std::string Short = DeadIronLoop::Shortfall(Lines);
			if (Short != C.Told)
			{
				C.Told = Short;
				Tell(FString::Printf(TEXT("%s looks it over on the %s: \"%s\" Take it off and put it right; they'll wait"), *S(C.Person), C.Rig == "carrier" ? TEXT("lorry") : TEXT("trailer"), *S(Short)));
			}
			return;
		}
	}
}

bool UDICommissionSubsystem::IsLoaded(const Commission& C, FLive& L, ADITruck* Truck, FString& Why) const
{
	if (L.bTestLoaded)
	{
		L.Loaded = Truck;
		return true;
	}
	ADITruck* Rig = L.Rig.Get();
	if (!Rig || !Truck) return false;
	if (C.Rig == "carrier")
	{
		const UDIHaulSubsystem* H = UDIHaulSubsystem::Get(this);
		if (!H || H->CarriedOn(Truck) != Rig) return false;
		if (!H->IsHome(Truck))
		{
			Why = TEXT("winch it right up, home at the headboard");
			return false;
		}
		if (H->RampsOpen(Rig) > 0.02)
		{
			Why = TEXT("put the lorry's ramps up");
			return false;
		}
		L.Loaded = Truck;
		return true;
	}
	ADITruck* Trailer = L.Trailer.Get();
	if (!Trailer || !Lashed || !Lashed(Trailer, Truck, Why)) return false;
	L.Loaded = Truck;
	return true;
}

void UDICommissionSubsystem::Accept(Commission& C, ADITruck* Truck, const std::vector<DeadIronLoop::CheckLine>& Lines)
{
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	C.Price = C.PriceFor(Lines, Tune());
	if (Con && Con->HostBook()) Con->HostBook()->Reprice(C.Contract, C.Price);
	C.Step = EStep::Accepted;
	C.StepAt = Now();
	C.Truck = U8(Truck->GetName());
	C.Told.clear();
	// The customer's now: not the team's to save, sell or send away.
	Truck->Tags.Remove(ADITruck::OwnedTag);
	Truck->Tags.AddUnique(CustomerTag);
	if (UDICommissionSheet* Sh = UDICommissionSheet::Of(Truck)) Sh->HostClear();
	FLive& L = Lives.FindOrAdd(C.Contract);
	L.Handed = Truck;
	L.Quiet = 0.f;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: %d accepted: %s handed to %s for %d (%d extras met)."), C.N, *Truck->GetName(), *S(C.Person), C.Price, DeadIronLoop::ExtrasMet(Lines));
}

bool UDICommissionSubsystem::HostHandOver(ADITruck* Truck, APawn* By, FString& Said)
{
	if (!Truck || !Truck->ActorHasTag(ADITruck::OwnedTag))
	{
		Said = TEXT("That isn't the team's to hand over");
		return false;
	}
	const FString Kind = DIPartIds::Canon(Truck->Kind);
	for (Commission& C : List)
	{
		if (C.Step != EStep::Taken || C.How != DeadIronLoop::EHandover::Deliver || S(C.Kind) != Kind) continue;
		if (FVector::Dist2D(Truck->GetActorLocation(), PlaceOf(C)) > ArriveCm) continue;
		if (Truck->GetController())
		{
			Said = TEXT("Get out of it first");
			return false;
		}
		const std::vector<DeadIronLoop::CheckLine> Lines = DeadIronLoop::Check(C.Items, HostLook(Truck), Tune());
		if (!DeadIronLoop::MustsMet(Lines))
		{
			Said = FString::Printf(TEXT("%s: \"%s\""), *S(C.Person), *S(DeadIronLoop::Shortfall(Lines)));
			return false;
		}
		Accept(C, Truck, Lines);
		Said = FString::Printf(TEXT("%s takes the %s: \"Just what I wanted.\""), *S(C.Person), *KindName(C.Kind));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: %s handed the %s over at %s."), By ? *By->GetName() : TEXT("someone"), *KindName(C.Kind), *S(C.PlaceName));
		return true;
	}
	Said = FString::Printf(TEXT("Nobody here has a commission for a %s"), *KindName(U8(Kind)));
	return false;
}

// ----- the customer's rig -----

bool UDICommissionSubsystem::StandRig(Commission& C)
{
	const DeadIronLoop::CommissionTuning& T = Tune();
	UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const auto R = T.Rigs.find(C.Rig);
	if (!Dir || !Trucks || R == T.Rigs.end()) return false;
	const FName TowKind(S(R->second.Tow));
	// Its way out: the way nearest the yard, walked off along its longer end.
	std::vector<std::vector<DeadIronLoop::P2>> Ways;
	for (const DeadIronDirector::Line& W : Dir->MapFeatures().Ways)
	{
		std::vector<DeadIronLoop::P2> Pts;
		for (const DeadIronDirector::Point& P : W.Pts) Pts.push_back({P.X, P.Z});
		Ways.push_back(Pts);
	}
	const DeadIronDirector::Point Y = Dir->Yard();
	// A clear spot about the yard, facing the way out.
	ADITruck* Rig = nullptr;
	FVector At = FVector::ZeroVector;
	for (int32 Try = 0; Try < 48 && !Rig; ++Try)
	{
		const double Rad = 20.0 + 6.0 * (Try / 12), A = (Try % 12) * PI / 6.0;
		const double X = Y.X + Rad * FMath::Cos(A), Z = Y.Z + Rad * FMath::Sin(A);
		const std::vector<DeadIronLoop::P2> Out = DeadIronLoop::PathOut(Ways, {X, Z}, 30.0);
		double SimYaw = 0.0;
		if (Out.size() >= 2) SimYaw = FMath::Atan2(Out[1].X - X, -(Out[1].Z - Z));
		const float Yaw = UDIRecoverySubsystem::UnrealYaw(SimYaw);
		At = Dir->GroundAt(X, Z);
		if (!Trucks->ClearFor(TowKind, At, Yaw)) continue;
		Rig = Trucks->Spawn(TowKind, At, Yaw);
	}
	if (!Rig)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] commissions: %d: no clear spot in the yard for %s's %s; tries again in a minute."), C.N, *S(C.Person), *S(R->second.Tow));
		C.StepAt = Now() - ComeAfter + 60.0;
		return false;
	}
	Rig->Tags.AddUnique(CustomerTag);
	if (UDIFixSubsystem* Fix = UDIFixSubsystem::Get(this)) Fix->HostFitOutAs(Rig, TEXT("healthy"));
	FLive& L = Lives.FindOrAdd(C.Contract);
	L.Rig = Rig;
	L.Driving = -1.f;
	L.Quiet = 0.f;
	if (!R->second.Trailer.empty())
	{
		ADITruck* Tr = StandHitched ? StandHitched(Rig, FName(S(R->second.Trailer))) : nullptr;
		if (!Tr)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] commissions: %d: %s's %s couldn't be stood behind the %s."), C.N, *S(C.Person), *S(R->second.Trailer), *S(R->second.Tow));
			Rig->Destroy();
			Lives.Remove(C.Contract);
			C.StepAt = Now() - ComeAfter + 60.0;
			return false;
		}
		Tr->Tags.AddUnique(CustomerTag);
		L.Trailer = Tr;
	}
	const FVector P = Rig->GetActorLocation();
	L.Path = DeadIronLoop::PathOut(Ways, {P.X / 100.0, P.Y / 100.0}, PathM);
	L.Along = 0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: %d: %s's %s stood in the yard at %s (way out %d points)."), C.N, *S(C.Person), *Rig->GetName(), *P.ToCompactString(), int32(L.Path.size()));
	return true;
}

void UDICommissionSubsystem::DriveRigs(float Dt)
{
	TArray<int32> Done;
	for (TPair<int32, FLive>& KV : Lives)
	{
		FLive& L = KV.Value;
		ADITruck* Rig = L.Rig.Get();
		if (!Rig || L.Driving < 0.f) continue;
		L.Driving += Dt;
		FDITruckControls Ctl;
		Ctl.bMaster = true;
		const DeadIronSim::TruckState* St = Rig->SimState();
		const double Speed = St ? St->Speed : 0.0;
		if (!Rig->ShownRunning())
		{
			// Started in neutral, handbrake on.
			Ctl.bStarter = true;
			Ctl.Gear = 0;
			Ctl.bHandbrake = true;
		}
		else
		{
			const FTransform F = Rig->DesignFrame();
			const FVector Fwd = F.TransformVector(FVector(0, -1, 0)).GetSafeNormal2D();
			const FVector Right = F.TransformVector(FVector(1, 0, 0)).GetSafeNormal2D();
			const FVector P = Rig->GetActorLocation();
			const DeadIronLoop::DriveCmd Cmd = DeadIronLoop::Follow(L.Path, {P.X / 100.0, P.Y / 100.0}, {Fwd.X, Fwd.Y}, {Right.X, Right.Y}, Speed, L.Along);
			Ctl.Throttle = float(Cmd.Throttle);
			Ctl.Brake = float(Cmd.Brake);
			Ctl.Steer = float(Cmd.Steer);
			Ctl.Gear = Cmd.bDone ? 0 : 1;
			Ctl.Range = 1;
			Ctl.bHandbrake = Cmd.bDone;
		}
		Rig->HostSetControls(Ctl);
		// Gone once out of everyone's sight for a while (or stuck, and nobody about).
		const bool bSeen = AnyoneWithin(Rig->GetActorLocation(), 10000.f);
		L.Quiet = bSeen ? 0.f : L.Quiet + Dt;
		if ((L.Quiet >= GoneAfter && L.Driving > 10.f) || (L.Driving > DriveMost && !bSeen)) Done.Add(KV.Key);
	}
	for (int32 Id : Done)
	{
		FLive L = Lives.FindAndRemoveChecked(Id);
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: contract %d: the customer's rig has gone."), Id);
		if (ADITruck* T = L.Loaded.Get())
			if (T->ActorHasTag(CustomerTag)) T->Destroy();
		if (ADITruck* T = L.Handed.Get())
			if (T->ActorHasTag(CustomerTag) && !T->GetController()) T->Destroy();
		if (ADITruck* T = L.Trailer.Get()) T->Destroy();
		if (ADITruck* T = L.Rig.Get()) T->Destroy();
	}
}

// ----- leads -----

void UDICommissionSubsystem::Leads()
{
	std::vector<std::string> Owned;
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
		if (It->ActorHasTag(ADITruck::OwnedTag) && !It->ActorHasTag(CustomerTag)) Owned.push_back(DIPartIds::Std(It->Kind));
	const DeadIronLoop::CommissionTuning& T = Tune();
	const std::vector<std::string> W = DeadIronLoop::Wanted(List, Owned, T);
	if (W == LeadsSent) return;
	LeadsSent = W;
	if (UDIDirectorSubsystem* Dir = UDIDirectorSubsystem::Get(this)) Dir->HostSetLeads(W, T.LeadChance, T.LeadWeight);
	FString Words;
	for (const std::string& K : W) Words += (Words.IsEmpty() ? TEXT("") : TEXT(", ")) + S(K);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: listening out for %s."), Words.IsEmpty() ? TEXT("nothing") : *Words);
}

// ----- the save -----

FString UDICommissionSubsystem::SaveText() const
{
	std::ostringstream O;
	O << "commissions " << SaveVersion << " " << Seed << " " << Dealt << " " << NextDeal << "\n";
	for (const Commission& C : List) O << C.Save() << "\n";
	return S(O.str());
}

bool UDICommissionSubsystem::LoadText(const FString& Text)
{
	std::istringstream In(U8(Text));
	std::string Line;
	if (!std::getline(In, Line)) return false;
	std::istringstream Head(Line);
	std::string Word;
	uint32 Version = 0, InSeed = 0;
	int32 InDealt = 0;
	double InNext = -1.0;
	Head >> Word >> Version >> InSeed >> InDealt >> InNext;
	if (Word != "commissions" || Version == 0) return false;
	std::vector<Commission> Got;
	while (std::getline(In, Line))
	{
		if (Line.empty()) continue;
		Commission C;
		if (C.Load(Line)) Got.push_back(C);
	}
	for (TPair<int32, FLive>& KV : Lives)
	{
		if (ADITruck* T = KV.Value.Rig.Get()) T->Destroy();
		if (ADITruck* T = KV.Value.Trailer.Get()) T->Destroy();
	}
	Lives.Reset();
	List = Got;
	Seed = InSeed;
	Dealt = InDealt;
	NextDeal = InNext;
	LeadsSent.clear();
	// (A rig on its way or in the yard comes again a minute after the load; one handed over has gone.)
	for (Commission& C : List)
	{
		if (C.Step == EStep::Called || C.Step == EStep::Arrived)
		{
			C.Step = EStep::Called;
			C.StepAt = Now() - ComeAfter + 60.0;
		}
	}
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commissions: %d read from the save."), int32(List.size()));
	return true;
}
