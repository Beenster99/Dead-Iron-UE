#include "Contracts/DIContractSubsystem.h"
#include "Wreck/DIWreckSubsystem.h"

#include "Contracts/DIContractPinboard.h"

#include "Contracts/DIContractTest.h"
#include "Contracts/SDIContractsPage.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Sim/Diagnosis/Board.h"
#include "DeadIron.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DIPlayerController.h"
#include "Game/DISaveGames.h"
#include "Game/DISettings.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Loop/DIEarnSubsystem.h"
#include "Sim/Loop/Jobs.h"
#include "Map/DIEstate.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Net/DISession.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DINoticeboardHands.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/DIShopSubsystem.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Sim/Recovery/Recovery.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Vehicle/Truck.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"

namespace DIContractDetail
{
// How often the host checks the contracts, and how often it writes the clock to everyone (s).
constexpr float ConStepEvery = 0.5f;
constexpr float ConWriteEvery = 2.f;
// How near the truck bay counts as home (m), and how near a player finds a truck when a goal gives none.
constexpr double ConHomeRadius = 30.0;
constexpr double ConFoundRadius = 35.0;
// The banner stays this long (s).
constexpr double ConBannerFor = 6.0;

FString ConStr(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }
std::string ConStd(const FString& S) { return TCHAR_TO_UTF8(*S); }

bool ConReadJson(const TCHAR* Rel, DeadIronSim::Json& Out)
{
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Rel);
	std::string Err;
	if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), Out, &Err)) return true;
	UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] contracts: %s did not read: %s"), *Path, UTF8_TO_TCHAR(Err.c_str()));
	return false;
}

// The recovery job's key in Data/Recovery/estate_jobs.json for a job.
const char* ConJobKey(DeadIronSim::EJob J)
{
	switch (J)
	{
	case DeadIronSim::EJob::Bogged: return "bogged";
	case DeadIronSim::EJob::OverTheEdge: return "edge";
	default: return "hill";
	}
}
} // namespace DIContractDetail
using namespace DIContractDetail;

// The world's answers to the book's goals.
struct FDIContractFacts : DeadIronContracts::IFacts
{
	UDIContractSubsystem* Sub = nullptr;
	virtual bool Holds(const DeadIronContracts::Contract& C, const DeadIronContracts::Goal& G) const override { return Sub && Sub->Holds(C, G); }
	// (Closing the game loop L1) The team's truck it was done with, and the own-restoration bonus.
	virtual DeadIronContracts::Credit CreditFor(const DeadIronContracts::Contract& C) const override
	{
		const UDIEarnSubsystem* E = Sub ? UDIEarnSubsystem::Get(Sub) : nullptr;
		return E ? E->HostCredit(C) : DeadIronContracts::Credit();
	}
};

UDIContractSubsystem* UDIContractSubsystem::Get(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIContractSubsystem>() : nullptr;
}

bool UDIContractSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIContractSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIContractSubsystem, STATGROUP_Tickables); }

FString UDIContractSubsystem::TestRole()
{
	FString R;
	FParse::Value(FCommandLine::Get(), TEXT("DIContractTest="), R);
	return R.ToLower();
}

void UDIContractSubsystem::ReadData()
{
	if (bDataRead) return;
	bDataRead = true;
	DeadIronSim::Json J;
	if (ConReadJson(TEXT("Data/Contracts/types.json"), J)) TypeList = DeadIronContracts::ReadTypes(J);
	if (ConReadJson(TEXT("Data/Contracts/prices.json"), J)) PriceList = DeadIronContracts::Prices::Read(J);
}

const std::vector<DeadIronContracts::TypeDef>& UDIContractSubsystem::Types()
{
	ReadData();
	return TypeList;
}

void UDIContractSubsystem::RegisterSave()
{
	static bool bDone = false;
	if (bDone) return;
	bDone = true;
	UDISaveGames::RegisterSection(
		TEXT("contracts"),
		[](UWorld* W, TArray<uint8>& Out) {
			UDIContractSubsystem* S = UDIContractSubsystem::Get(W);
			if (!S || !S->Book) return;
			const std::string Text = S->Book->Save();
			Out.Append(reinterpret_cast<const uint8*>(Text.data()), int32(Text.size()));
		},
		[](UWorld* W, const TArray<uint8>& In) {
			UDIContractSubsystem* S = UDIContractSubsystem::Get(W);
			if (!S) return;
			// (Kept until the book is made, if the save comes first.)
			S->PendingLoad = In;
			S->bHasPendingLoad = true;
		});
}

void UDIContractSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	RegisterSave();
	// The noticeboard's Contracts page, on every machine (Shed/DIBoardPages.h).
	DIBoardPages::Register({TEXT("contracts"), FText::FromString(TEXT("Contracts")), 20,
		[](UDINoticeboardHands* Hands) -> TSharedRef<SWidget> { return SNew(SDIContractsPage).Hands(Hands); }});
	if (InWorld.GetNetMode() != NM_DedicatedServer) HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIContractSubsystem::DrawHud);
	if (InWorld.GetNetMode() == NM_Client) return;
	ReadData();
	DeadIronSim::Json J;
	DeadIronContracts::Tuning T;
	if (ConReadJson(TEXT("Data/Contracts/tuning.json"), J)) T = DeadIronContracts::Tuning::Read(J);
	BaseTune = T;
	// (On the default level until a new game begins on the player's, or a saved game's book loads with its own.)
	Book = MakeUnique<DeadIronContracts::Book>(DeadIronContracts::OnLevel(T, EconomyLevels().Find(EconomyLevels().Default)));
	// Hands-off checks order what they like for nothing, except the contracts' own check.
	bCharging = !UDISession::IsTestRun() || !TestRole().IsEmpty();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	State = InWorld.SpawnActor<ADIContractState>(ADIContractState::StaticClass(), FTransform::Identity, P);
	if (TestRole() == TEXT("host")) InWorld.SpawnActor<ADIContractTest>(ADIContractTest::StaticClass(), FTransform::Identity, P);
	Write();
	// (Which world, and which state: a purse that reads nothing mid-session is a new world's new book.)
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: a new book for world %s, state %s."), *InWorld.GetName(), State ? *State->GetName() : TEXT("none"));
	ApplyDebugAsks(TEXT("to a new book"));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] contracts: %d kinds of contract; the purse starts at %d; the board %s."), int32(TypeList.size()), Book->Purse(),
		bCharging ? TEXT("charges for everything") : TEXT("charges nothing (a test run)"));
	UseLevel();
}

const DeadIronContracts::Economy& UDIContractSubsystem::EconomyLevels()
{
	static DeadIronContracts::Economy E;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronSim::Json J;
		if (ConReadJson(TEXT("Data/Contracts/economy.json"), J)) { E = DeadIronContracts::Economy::Read(J); }
		else { UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] contracts: Data/Contracts/economy.json did not read: every game plays at list prices")); }
	}
	return E;
}

const DeadIronContracts::EconomyLevel& UDIContractSubsystem::Level() const
{
	std::string Id;
	if (Book) Id = DeadIronContracts::EconomyOf(*Book);
	else if (const ADIContractState* S = FindState()) Id = ConStd(S->Economy);
	return EconomyLevels().Find(Id);
}

int32 UDIContractSubsystem::Dear(int32 ListPrice, bool bFuel) const
{
	return DeadIronContracts::Dear(ListPrice, Level(), bFuel);
}

void UDIContractSubsystem::UseLevel()
{
	const DeadIronContracts::EconomyLevel& L = Level();
	if (Book) Book->SetTuning(DeadIronContracts::OnLevel(BaseTune, L));
	UDIShopSubsystem::UseEconomy(L);
	UDIUpgradeSubsystem::UseEconomy(L.Prices);
	const FString Id = ConStr(L.Id);
	if (PricedFor != Id) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: the economy is %s (pay x%.2f, prices x%.2f, fuel x%.2f, rent %d)."), *ConStr(L.Name), L.Pay, L.Prices, L.Prices * L.Fuel, L.Rent); }
	PricedFor = Id;
}

void UDIContractSubsystem::HostBeginNewGame(APawn* For)
{
	if (!Book) return;
	const DeadIronContracts::EconomyLevel& L = EconomyLevels().Find(ConStd(FDISettings::Get().Economy));
	if (!Book->Begin(DeadIronContracts::OnLevel(BaseTune, L), L.Id))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] contracts: a new game, but its book had begun already: the economy stays as it was."));
		return;
	}
	UseLevel();
	ApplyDebugAsks(TEXT("to the new game"));
	// The start (the person, 9 Dec 2026): a rough old Scout and some money. It is the team's own, for nothing.
	if (!Book->WasAwarded(DeadIronContracts::StartTruckId()))
		if (UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this))
		{
			FString Said;
			if (Shed->HostStandStart(FName(TEXT("scout")), For, FName(ConStr(L.StartCondition)), ConStr(L.StartFix), Said))
			{
				Book->Award(DeadIronContracts::StartTruckId(), "", 0, Now());
				HostMarkSurveyed(FName(TEXT("scout")), true);
			}
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: a new %s game, %d in the purse. The start Scout: %s"), *ConStr(L.Name), Book->Purse(), *Said);
		}
	Write();
}

bool UDIContractSubsystem::EveryKindKnownForTests()
{
	// (The contracts' co-op check is the discovery check: it sees the rule as a player does.)
	return UDISession::IsTestRun() && TestRole().IsEmpty();
}

bool UDIContractSubsystem::HostMarkSurveyed(FName Kind, bool bQuiet)
{
	if (!Book || Kind.IsNone()) return false;
	const FName Lower(*Kind.ToString().ToLower());
	if (!Book->Award(DeadIronContracts::SurveyedAward(ConStd(Lower.ToString())), "", 0, Now())) return false;
	Write();
	if (!bQuiet && State && Level().bBooksNeedDiscovery)
	{
		// (Its name as the parts book prints it: "Ranger".)
		FString Name = Lower.ToString();
		for (const std::pair<std::string, std::string>& K : UDIShopSubsystem::Catalogue().Kinds())
			if (ConStr(K.first) == Name) Name = ConStr(K.second);
		State->MulticastFound(Name);
	}
	return true;
}

bool UDIContractSubsystem::Discovered(FName Kind) const
{
	const FName Lower(*Kind.ToString().ToLower());
	if (Book) return Book->WasAwarded(DeadIronContracts::SurveyedAward(ConStd(Lower.ToString())));
	const ADIContractState* S = FindState();
	return S && S->SurveyedKinds.Contains(Lower);
}

bool UDIContractSubsystem::Known(FName Kind) const
{
	if (!Level().bBooksNeedDiscovery || EveryKindKnownForTests()) return true;
	// (Before the host's state reaches a guest, nothing is known yet: the book fills in a moment later.)
	return Discovered(Kind);
}

TArray<FName> UDIContractSubsystem::UnknownKinds(const TArray<FName>& AllKinds) const
{
	TArray<FName> Out;
	for (const FName K : AllKinds)
		if (!Known(K)) Out.Add(K);
	return Out;
}

void UDIContractSubsystem::Deinitialize()
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	Super::Deinitialize();
}

ADIContractState* UDIContractSubsystem::FindState() const
{
	if (State) return State;
	return ADIContractState::Find(this);
}

double UDIContractSubsystem::Now() const
{
	const UWorld* W = GetWorld();
	if (W && W->GetNetMode() != NM_Client)
	{
		// The book's own clock: seconds of play, whatever the day length (a job is as long to do at any
		// time scale), carried in the save.
		return Book ? Book->Clock() : 0.0;
	}
	const ADIContractState* S = FindState();
	return S ? S->Now : 0.0;
}

void UDIContractSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W) return;
	// The pinned notes: one set on each noticeboard, on every machine that draws (boards arrive with the
	// level, and with a guest's copy of it, so they are looked for now and then).
	SincePins += DeltaTime;
	if (SincePins >= 1.f && W->GetNetMode() != NM_DedicatedServer)
	{
		SincePins = 0.f;
		if (UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this))
			for (const TWeakObjectPtr<AActor>& B : Shed->Boards())
				if (B.IsValid() && !ADIContractPinboard::Of(B.Get()))
				{
					FActorSpawnParameters PP;
					PP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					ADIContractPinboard* Pins = W->SpawnActor<ADIContractPinboard>(ADIContractPinboard::StaticClass(), FTransform::Identity, PP);
					if (Pins && !Pins->Hang(B.Get())) Pins->Destroy();
				}
	}
	// (The check's guest gives up if the host's check never reaches it.)
	if (W->GetNetMode() == NM_Client && TestRole() == TEXT("guest"))
	{
		FixedWaited += DeltaTime;
		if (FixedWaited > 300.f && !TActorIterator<ADIContractTest>(W))
		{
			FixedWaited = -1e9f;
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED contract:guest-joined: no contract check from the host after 5 minutes"));
			FPlatformMisc::RequestExit(false);
		}
	}
	// (A guest prices the shop on the host's level once it arrives.)
	if (W->GetNetMode() == NM_Client)
		if (const ADIContractState* GS = FindState(); GS && !GS->Economy.IsEmpty() && GS->Economy != PricedFor) UseLevel();
	if (W->GetNetMode() == NM_Client || !Book) return;
	if (bHasPendingLoad)
	{
		bHasPendingLoad = false;
		std::string Why;
		const std::string Text(reinterpret_cast<const char*>(PendingLoad.GetData()), size_t(PendingLoad.Num()));
		if (!Text.empty() && !Book->Load(Text, &Why)) { UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] contracts: the saved contracts did not load: %s"), UTF8_TO_TCHAR(Why.c_str())); }
		else if (!Text.empty()) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: loaded %d contracts, the purse at %d."), int32(Book->All().size()), Book->Purse()); }
		PendingLoad.Reset();
		// (The saved game's own Economy level: a game from before the setting plays on the default.)
		UseLevel();
		ApplyDebugAsks(TEXT("after the saved game loaded"));
	}
	// What every machine reads must outlive anything that clears actors out of the level: if the state
	// has gone (the person, 0.5.0: the purse read 999,352, then 0 minutes later in one session, with the
	// book's money never touched), make it again from the book and say so.
	if (!IsValid(State))
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		State = W->SpawnActor<ADIContractState>(ADIContractState::StaticClass(), FTransform::Identity, SP);
		WrittenVersion = -1;
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] contracts: the state every machine reads had gone from the level; made again, the purse at %d."), Book->Purse());
		Write();
	}
	// And there is one state only: another in the level (one baked into a map, or left by a level coming
	// back in) would stand at its defaults, a purse of nothing and every truck free, and a reader could
	// find it first. Looked for once a second.
	SinceStates += DeltaTime;
	if (SinceStates >= 1.f)
	{
		SinceStates = 0.f;
		for (TActorIterator<ADIContractState> It(W); It; ++It)
			if (*It != State)
			{
				UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] contracts: a second contract state (%s, purse %d) was in the level; removed."), *It->GetName(), It->Purse);
				It->Destroy();
			}
		HostDiscoverFromYard();
	}
	Book->Advance(DeltaTime);
	PostFixed(DeltaTime);
	SinceStep += DeltaTime;
	SinceWrite += DeltaTime;
	if (SinceStep < ConStepEvery) return;
	SinceStep = 0.f;
	const size_t LinesBefore = Book->Ledger().size();
	FDIContractFacts Facts;
	Facts.Sub = this;
	Book->Step(Now(), Facts);
	// What was paid just now goes to everyone as a banner.
	for (size_t I = LinesBefore; I < Book->Ledger().size(); ++I)
	{
		const DeadIronContracts::LedgerLine& L = Book->Ledger()[I];
		if (State) State->MulticastPaid(ConStr(L.Label), L.Amount, Book->Purse());
	}
	Book->Forget();
	if (Book->Version() != WrittenVersion || SinceWrite >= ConWriteEvery) Write();
}

void UDIContractSubsystem::Write()
{
	if (!State || !Book) return;
	SinceWrite = 0.f;
	const bool bChanged = Book->Version() != WrittenVersion;
	WrittenVersion = Book->Version();
	State->Now = Now();
	State->Purse = Book->Purse();
	State->Reputation = Book->Reputation();
	State->TierOpen = Book->TierOpen();
	State->NextTierAt = Book->NextTierAt();
	State->bFreeTruckUsed = Book->WasAwarded(DeadIronContracts::FreeTruckId());
	State->bCharging = bCharging;
	State->Economy = ConStr(Level().Id);
	State->SurveyedKinds.Reset();
	for (const std::string& G : Book->Awards())
		if (G.rfind("surveyed:", 0) == 0) State->SurveyedKinds.Add(FName(ConStr(G.substr(9))));
	if (!bChanged) return;
	TArray<FDIContractView> Out;
	for (const DeadIronContracts::Contract& C : Book->All())
	{
		if (C.At == DeadIronContracts::Stage::Withdrawn) continue;
		const DeadIronContracts::Offer& O = C.What;
		FDIContractView V;
		V.Id = C.Id;
		V.Type = ConStr(O.Type);
		V.Source = uint8(O.From);
		V.Stage = uint8(C.At);
		V.Tier = uint8(O.Tier);
		V.Title = ConStr(O.Title);
		V.Brief = ConStr(O.Brief);
		V.Caller = ConStr(O.Caller);
		V.Place = ConStr(O.PlaceName);
		V.bHasWedge = O.bHasWedge;
		// (A CB call's true place stays with the host: finding her is the job.)
		if (!O.bHasWedge)
		{
			V.X = float(O.X);
			V.Z = float(O.Z);
		}
		V.WedgeFromX = float(O.Where.FromX);
		V.WedgeFromZ = float(O.Where.FromZ);
		V.BearingMin = float(O.Where.BearingMin);
		V.BearingMax = float(O.Where.BearingMax);
		V.DistMin = float(O.Where.DistMin);
		V.DistMax = float(O.Where.DistMax);
		V.Pay = O.Pay;
		V.Parts = DeadIronContracts::PartsDue(O, Book->GetTuning());
		V.Paid = C.Paid;
		V.Posted = C.Posted;
		V.Taken = C.Taken;
		V.BoardSeconds = O.BoardSeconds;
		V.WorkSeconds = O.WorkSeconds;
		V.TakenBy = ConStr(C.TakenBy);
		V.Seed = ConStr(O.Seed);
		for (const std::string& N : O.Needs) V.Needs.Add(ConStr(N));
		V.NeedsLine = ConStr(DeadIronLoop::NeedsLine(O.Needs));
		// [Bikes M6] The job sheet of the wreck it is about, once surveyed.
		if (UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this))
			for (const DeadIronContracts::Goal& G : O.Goals)
				if (const ADITruck* T = G.Who.empty() ? nullptr : HostTruckOf(ConStr(G.Who)))
				{
					V.JobSheet = Wr->HostJobLines(T);
					if (V.JobSheet.Num() > 0) break;
				}
		V.WorkedWith = ConStr(C.WorkedWith);
		V.Bonus = C.Bonus;
		V.Standing = ConStr(O.Standing);
		Out.Add(MoveTemp(V));
	}
	State->Contracts = MoveTemp(Out);
	++State->Seen;
	State->ForceNetUpdate();
	OnChanged.Broadcast();
}

// The map's own cards go on the board once its recovery jobs' trucks stand (they are what the cards are about).
void UDIContractSubsystem::PostFixed(float Dt)
{
	if (bFixedPosted || !Book) return;
	// (The contracts' own check posts its own card and wants no others.)
	if (!TestRole().IsEmpty() || !ADIEstate::Find(this))
	{
		bFixedPosted = true;
		return;
	}
	FixedWaited += Dt;
	const UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	if ((!R || R->Jobs().Num() == 0) && FixedWaited < 120.f) return;
	bFixedPosted = true;
	DeadIronSim::Json J;
	if (!ConReadJson(TEXT("Data/Contracts/estate_board.json"), J)) return;
	std::vector<std::string> Skipped;
	int32 N = 0;
	for (const DeadIronContracts::FixedCard& C : DeadIronContracts::ReadFixed(J, Types(), &Skipped))
	{
		// (Once a game: a loaded game that has had the card doesn't get it again.)
		if (!Book->Award("posted:" + C.What.Seed, "", 0, Now())) continue;
		bool bStands = false;
		if (R)
			for (const UDIRecoverySubsystem::FJob& Job : R->Jobs())
				if (C.Job == ConJobKey(Job.Job)) bStands = true;
		if (!bStands)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] contracts: no recovery job '%s' stands here: its card is left off the board."), UTF8_TO_TCHAR(C.Job.c_str()));
			continue;
		}
		// (The map's own cards are up whatever the team's reputation: they are the first work there is.)
		if (HostPost(C.What, true)) ++N;
	}
	for (const std::string& S : Skipped) UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] contracts: estate_board.json names a type that isn't in types.json: %s"), UTF8_TO_TCHAR(S.c_str()));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: %d card(s) put on the estate's noticeboard."), N);
}

bool UDIContractSubsystem::Holds(const DeadIronContracts::Contract& C, const DeadIronContracts::Goal& G)
{
	const FName Kind(UTF8_TO_TCHAR(G.Kind.c_str()));
	static const FName NCustom(TEXT("custom")), NFixed(TEXT("fixed")), NDelivered(TEXT("delivered"));
	if (Kind == NCustom || Kind == NFixed || Kind == NDelivered)
	{
		const FName Key = Kind == NCustom ? FName(UTF8_TO_TCHAR(G.Arg.c_str())) : Kind;
		if (const auto* Fn = Custom.Find(Key)) return (*Fn)(C, G);
		// The map's own cards: the recovery job is done (Recovery's own check).
		if (Kind == NCustom && G.Arg == DeadIronContracts::RecoveryJobKey())
		{
			if (const UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
				for (const UDIRecoverySubsystem::FJob& Job : R->Jobs())
					if (G.Who == ConJobKey(Job.Job)) return Job.bDone;
		}
		return false;
	}
	const ADITruck* T = HostTruckOf(ConStr(G.Who));
	const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!T || !S) return false;
	// Sim metres: x east, z south (Unreal's X and Y, in cm).
	const FVector At = T->GetActorLocation();
	const double X = At.X / 100.0, Z = At.Y / 100.0;
	const bool bUpright = DeadIronSim::Upright(*S) > 0.9;
	const bool bStopped = S->Vel.Length() < 0.3;
	if (G.Kind == "running") return T->ShownRunning();
	if (G.Kind == "upright") return bUpright;
	if (G.Kind == "stopped") return bStopped;
	if (G.Kind == "at") return bUpright && bStopped && FMath::Square(X - G.X) + FMath::Square(Z - G.Z) <= FMath::Square(G.R);
	if (G.Kind == "home")
	{
		static const FName Bay(TEXT("DITruckBay"));
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			if (It->ActorHasTag(Bay))
			{
				const double R = G.R > 0.0 ? G.R : ConHomeRadius;
				return bUpright && bStopped && !T->ShownRunning() && FVector::Dist2D(It->GetActorLocation(), At) <= R * 100.0;
			}
		return false;
	}
	if (G.Kind == "found")
	{
		const FString Key = FString::Printf(TEXT("%d:%s"), C.Id, UTF8_TO_TCHAR(G.Who.c_str()));
		if (FoundOnce.Contains(Key)) return true;
		const double R = (G.R > 0.0 ? G.R : ConFoundRadius) * 100.0;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (const APawn* P = It->IsValid() ? It->Get()->GetPawn() : nullptr)
				if (FVector::Dist(P->GetActorLocation(), At) <= R)
				{
					FoundOnce.Add(Key);
					return true;
				}
		return false;
	}
	return false;
}

int32 UDIContractSubsystem::HostPost(const DeadIronContracts::Offer& O, bool bEvenIfLocked)
{
	if (!Book) return 0;
	const int32 Id = Book->Post(O, Now(), bEvenIfLocked);
	if (Id) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: posted %d '%s' (%s, tier %d, pays %d)."), Id, UTF8_TO_TCHAR(O.Title.c_str()),
		UTF8_TO_TCHAR(DeadIronContracts::Name(O.From)), O.Tier, O.Pay); }
	return Id;
}

bool UDIContractSubsystem::HostTake(int32 Id, APawn* By, FString* Why)
{
	if (!Book) return false;
	const FString Who = By && By->GetPlayerState() ? By->GetPlayerState()->GetPlayerName() : FString(TEXT("the team"));
	std::string W;
	const bool bOk = Book->Take(Id, ConStd(Who), Now(), &W);
	if (Why) *Why = ConStr(W);
	if (bOk)
	{
		const DeadIronContracts::Contract* C = Book->Find(Id);
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: %s took %d '%s'."), *Who, Id, C ? UTF8_TO_TCHAR(C->What.Title.c_str()) : TEXT(""));
		Write();
	}
	return bOk;
}

bool UDIContractSubsystem::HostWithdraw(int32 Id) { return Book && Book->Withdraw(Id, Now()); }
bool UDIContractSubsystem::HostGiveUp(int32 Id) { return Book && Book->GiveUp(Id, Now()); }
bool UDIContractSubsystem::HostAmend(int32 Id, const DeadIronContracts::Wedge& Where, int32 NewPay)
{
	// Written at once, as every other change is: the CB's call back is heard in the same frame, and the card
	// must not lag it (the 0.10.0 director check read the old wedge and pay on the host).
	if (!Book || !Book->Amend(Id, Where, NewPay)) return false;
	Write();
	return true;
}

bool UDIContractSubsystem::HostRebrief(int32 Id, const FString& Brief)
{
	if (!Book || !Book->Rebrief(Id, ConStd(Brief))) return false;
	Write();
	return true;
}

bool UDIContractSubsystem::HostHold(int32 Id, double Seconds)
{
	if (!Book || !Book->Hold(Id, Seconds)) return false;
	Write();
	return true;
}

bool UDIContractSubsystem::HostCharge(const FString& Label, int32 Amount, FString* Why)
{
	if (!Book) return false;
	std::string W;
	const bool bOk = Book->Charge(ConStd(Label), Amount, Now(), &W);
	if (Why) *Why = ConStr(W);
	if (bOk && Amount > 0 && State) State->MulticastPaid(Label, -Amount, Book->Purse());
	if (bOk) Write();
	return bOk;
}

void UDIContractSubsystem::HostRefund(const FString& Label, int32 Amount)
{
	if (!Book || Amount <= 0) return;
	Book->Refund(ConStd(Label), Amount, Now());
	if (State) State->MulticastPaid(Label, Amount, Book->Purse());
	Write();
}

// Settings > Debug's two buttons hold for the rest of this run of the game, not only for the book they
// were pressed on: a saved game loaded afterwards, or a new game or another map started, would otherwise
// put the purse back to what it was (the person, 0.5.0: "Max my money", then the parts book said £0).
// So the ask is remembered here, applied again to every book made or loaded later, and saved at once.
bool UDIContractSubsystem::bDebugPurseAsked = false;
bool UDIContractSubsystem::bDebugRepAsked = false;

void UDIContractSubsystem::ApplyDebugAsks(const TCHAR* When)
{
	if (!Book || (!bDebugPurseAsked && !bDebugRepAsked)) return;
	const int32 Was = Book->Purse(), RepWas = Book->Reputation();
	if (bDebugPurseAsked) Book->MaxPurse(DebugPurse, Now());
	if (bDebugRepAsked) Book->MaxReputation();
	if (Book->Purse() != Was || Book->Reputation() != RepWas)
	{
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: Settings > Debug asked earlier in this run, applied %s: purse %d to %d, reputation %d to %d."), When, Was, Book->Purse(), RepWas, Book->Reputation());
	}
	Write();
}

void UDIContractSubsystem::HostMaxPurse()
{
	if (!Book) return;
	bDebugPurseAsked = true;
	const int32 Was = Book->Purse();
	Book->MaxPurse(DebugPurse, Now());
	if (Book->Purse() != Was && State) State->MulticastPaid(TEXT("Debug: max my money"), Book->Purse() - Was, Book->Purse());
	Write();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] contracts: Debug: max my money: purse %d to %d."), Was, Book->Purse());
	if (UDISaveGames* Saves = UDISaveGames::Get(this)) Saves->SaveNow(TEXT("Debug: max my money"));
}

void UDIContractSubsystem::HostMaxReputation()
{
	if (!Book) return;
	bDebugRepAsked = true;
	Book->MaxReputation();
	Write();
	if (UDISaveGames* Saves = UDISaveGames::Get(this)) Saves->SaveNow(TEXT("Debug: max my rep"));
}

bool UDIContractSubsystem::HostAward(const FString& Id, const FString& Label, int32 Amount)
{
	if (!Book || !Book->Award(ConStd(Id), ConStd(Label), Amount, Now())) return false;
	if (Amount != 0 && State) State->MulticastPaid(Label, Amount, Book->Purse());
	Write();
	return true;
}

void UDIContractSubsystem::HostTagTruck(ADITruck* T, const FString& Tag)
{
	if (T && !Tag.IsEmpty()) Tagged.Add(Tag, T);
}

ADITruck* UDIContractSubsystem::HostTruckOf(const FString& Tag) const
{
	const TWeakObjectPtr<ADITruck>* T = Tagged.Find(Tag);
	return T ? T->Get() : nullptr;
}

void UDIContractSubsystem::SetCustomFacts(FName Key, TFunction<bool(const DeadIronContracts::Contract&, const DeadIronContracts::Goal&)> Fn)
{
	Custom.Add(Key, MoveTemp(Fn));
}

void UDIContractSubsystem::HostDiscoverFromYard()
{
	// What the team has in front of it is discovered (Docs/Discovery.md): a truck of its own (quietly: a
	// game saved before the rule already had them), and any truck brought into one of the shed's bays,
	// a customer's included, which the board is about to read.
	UWorld* W = GetWorld();
	if (!W || !Book) return;
	for (TActorIterator<ADITruck> It(W); It; ++It)
		if (It->Tags.Contains(ADITruck::OwnedTag)) HostMarkSurveyed(It->Kind, true);
	if (const UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this))
		for (int32 B = 1; B <= DeadIronDiagnosis::Board::Bays; ++B)
			if (const ADITruck* T = D->TruckInBay(B)) HostMarkSurveyed(T->Kind);
}

int32 UDIContractSubsystem::PriceOf(FName Kind, bool bTruck) const
{
	const ADIContractState* S = FindState();
	// (The host asks its own book, as Purse does; a guest what the host last sent.)
	const bool bCharges = Book ? bCharging : (S && S->bCharging);
	if ((!Book && !S) || !bCharges) return 0;
	const bool bFreeUsed = Book ? Book->WasAwarded(DeadIronContracts::FreeTruckId()) : S->bFreeTruckUsed;
	const_cast<UDIContractSubsystem*>(this)->ReadData();
	return Dear(DeadIronContracts::PriceNow(PriceList, ConStd(Kind.ToString()), bTruck, bFreeUsed));
}

void UDIContractSubsystem::HostBought(FName Kind, bool bTruck, const FString& Name)
{
	if (!Book) return;
	const int32 Price = PriceOf(Kind, bTruck);
	if (bTruck && bCharging) Book->Award(DeadIronContracts::FreeTruckId(), "", 0, Now());
	if (Price > 0) HostCharge(Name, Price);
	// (A truck's papers come with it: buying one discovers its kind, Docs/Discovery.md.)
	if (bTruck) HostMarkSurveyed(Kind, true);
	Write();
}

int32 UDIContractSubsystem::Purse() const
{
	// On the host the book itself: it is what HostCharge takes from, so nothing that asks "can the purse
	// cover it" (the parts book, the order sheet, upgrades) can be a step behind the money or read a state
	// that was never written (0.5.0: the parts book read 0 with 999,352 on the screen's own line).
	if (Book) return Book->Purse();
	const ADIContractState* S = FindState();
	return S ? S->Purse : 0;
}
int32 UDIContractSubsystem::Reputation() const
{
	const ADIContractState* S = FindState();
	return S ? S->Reputation : 0;
}
int32 UDIContractSubsystem::TierOpen() const
{
	const ADIContractState* S = FindState();
	return S ? S->TierOpen : 1;
}
const TArray<FDIContractView>& UDIContractSubsystem::Contracts() const
{
	static const TArray<FDIContractView> None;
	const ADIContractState* S = FindState();
	return S ? S->Contracts : None;
}
const FDIContractView* UDIContractSubsystem::Find(int32 Id) const
{
	for (const FDIContractView& V : Contracts())
		if (V.Id == Id) return &V;
	return nullptr;
}

// What was just paid goes in the band of prompts above the hot bar (UI/DIPrompts.h), as everything said to
// the player does. The top left of the screen used to list the purse and what the team has on, each with
// its time left; the person had them taken off (2026-11-30: "please remove the tiny notes in the top left
// corner except for FPS"). The purse is on the parts book, the order book and the
// noticeboard; the clocks are on the noticeboard's cards.
void UDIContractSubsystem::DrawHud(AHUD* Hud, UCanvas* Canvas)
{
	UWorld* W = GetWorld();
	if (!Hud || !Canvas || !W || Hud->GetWorld() != W) return;
	const ADIPlayerController* PC = Cast<ADIPlayerController>(Hud->GetOwningPlayerController());
	if (!PC || PC->IsTitleUp() || PC->IsMenuUp()) return;
	const ADIContractState* S = FindState();
	if (!S) return;
	if (W->GetTimeSeconds() - S->LastLineAt < ConBannerFor && !S->LastLine.IsEmpty()) FDIPrompts::Said(S->LastLine);
}
