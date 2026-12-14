#include "Loop/DIStoresSubsystem.h"

#include <algorithm>

#include "Components/PrimitiveComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DISaveGames.h"
#include "GameFramework/PlayerController.h"
#include "Loop/DIStoresTest.h"
#include "Loop/DIWantsRadio.h"
#include "Loop/SDIWantsPage.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Radio/DIRadioPages.h"
#include "Radio/DIRadioState.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Loop/Scarcity.h"
#include "Sim/Shop/Catalogue.h"
#include "Sim/Shop/Trade.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"
#include "Wreck/DIWreckSubsystem.h"

namespace DIStoresDetail
{
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }
FString Money(int32 Pounds) { return S(DeadIronContracts::Pounds(Pounds)); }
// How often the stores are counted and the wants looked at (s).
constexpr float CountEvery = 1.f;
constexpr float WantsEvery = 2.f;
// Open asks at once.
constexpr int32 MostAsks = 4;

const DeadIronSim::Json& ScarcityJson()
{
	static DeadIronSim::Json J;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		std::string Err;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Loop/scarcity.json"));
		if (!DeadIronSim::Json::ParseFile(U8(Path), J, &Err))
		{
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] stores: can't read Data/Loop/scarcity.json (%s): its numbers as built in"), *S(Err));
		}
	}
	return J;
}

// How far round the yard's middle counts as the yard (scarcity.json "stores" "yardM").
double YardM()
{
	const DeadIronSim::Json* St = ScarcityJson().Get("stores");
	return St ? St->Num("yardM", 60.0) : 60.0;
}

// The places on a truck the survey counts (heavy enough, its own, not for show).
bool Counted(const DeadIronWorkshop::Place& P, double MinKg) { return P.Upgrade.empty() && !P.bLeftOff && P.Mass >= MinKg; }
} // namespace DIStoresDetail
using namespace DIStoresDetail;

UDIStoresSubsystem* UDIStoresSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIStoresSubsystem>() : nullptr;
}

const DeadIronLoop::VerdictTuning& UDIStoresSubsystem::VerdictTune()
{
	static DeadIronLoop::VerdictTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		T.Read(ScarcityJson());
	}
	return T;
}

const DeadIronLoop::WantsTuning& UDIStoresSubsystem::WantsTune()
{
	static DeadIronLoop::WantsTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		T.Read(ScarcityJson());
	}
	return T;
}

bool UDIStoresSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIStoresSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIStoresSubsystem, STATGROUP_Tickables); }

bool UDIStoresSubsystem::IsHost() const
{
	const UWorld* W = GetWorld();
	return W && W->GetNetMode() != NM_Client;
}

void UDIStoresSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	UDISaveGames::RegisterSection(TEXT("stores"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (const UDIStoresSubsystem* St = Get(W))
			{
				const FTCHARToUTF8 T(*St->SaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIStoresSubsystem* St = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				St->HostLoad(FString(T.Length(), T.Get()));
			}
		});
	// The CB's "Parts wanted" page (Radio/DIRadioPages), on every machine.
	FDIRadioPage Page;
	Page.Id = TEXT("wants");
	Page.Title = NSLOCTEXT("DeadIron", "WantsRadioPage", "Parts wanted");
	Page.Order = 25;
	Page.Make = [](UDIRadioHands* Hands) -> TSharedRef<SWidget> { return SNew(SDIWantsPage).Hands(Hands); };
	DIRadioPages::Register(Page);
}

void UDIStoresSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADIStoresTest::StartIfAsked(&InWorld);   // (the guest's copy too)
}

// ---- the stores ----

FString UDIStoresSubsystem::KindTitle(const std::string& Kind)
{
	for (const DeadIronShop::Item& I : UDIShopSubsystem::Catalogue().All())
		if (I.Aisle == DeadIronShop::EAisle::Parts && I.Kind == Kind && !I.KindName.empty()) return S(I.KindName);
	FString T = S(Kind);
	if (T.Len() > 0) T[0] = FChar::ToUpper(T[0]);
	return T;
}

bool UDIStoresSubsystem::Yard(FVector& OutMiddle, double& OutRadius) const
{
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	FTransform Spot;
	if (!Shop || !Shop->DeliverySpot(Spot)) return false;
	OutMiddle = Spot.GetLocation();
	OutRadius = YardM() * 100.0;
	return true;
}

bool UDIStoresSubsystem::InStores(const ADILoosePart* L) const
{
	if (!IsValid(L) || L->Holder() || L->Hook() || L->StowedOn()) return false;
	const DeadIronLoop::PartTag& T = L->Tag();
	if (T.bNew || T.Kind.empty() || T.Place.empty()) return false;
	FVector Mid;
	double R = 0.0;
	return Yard(Mid, R) && FVector::Dist2D(L->GetActorLocation(), Mid) <= R;
}

DeadIronSurvey::Grade UDIStoresSubsystem::GradeOf(const ADILoosePart* L) const
{
	const UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this);
	if (!L || !Wr) return DeadIronSurvey::Grade::Repair;
	DeadIronSurvey::PartLook P;
	const FDIPartFinish& F = L->Finish();
	P.Rust = F.Rust;
	P.Holes = FMath::Max(0.f, F.Holes - F.Filled * F.Sanded);
	P.Bend = F.Bend;
	P.Grime = F.Grime;
	for (const FDIPartDent& D : F.Dents) P.DentDepth += D.Depth;
	P.Wear = L->Wear();
	for (const FDIPartFault& Fa : L->Faults())
		if (Fa.Amount > 0.f) ++P.Faults;
	P.Mass = L->Mass();
	return DeadIronSurvey::GradeOf(P, Wr->SurveyRules());
}

void UDIStoresSubsystem::Recount()
{
	UWorld* W = GetWorld();
	if (!W) return;
	StoreList.clear();
	StoreActors.Reset();
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	for (TActorIterator<ADILoosePart> It(W); It; ++It)
	{
		if (!InStores(*It)) continue;
		DeadIronLoop::StoredPart P;
		P.Tag = It->Tag();
		const DeadIronShop::Item* I = C.ForPlace(P.Tag.Kind, P.Tag.Place);
		P.Label = I ? I->Name : P.Tag.Place;
		P.Kg = It->Mass();
		P.G = GradeOf(*It);
		StoreList.push_back(P);
		StoreActors.Add(*It);
	}
	// What the team's trucks want: each owned truck's counted places with nothing in them.
	FleetList.clear();
	const UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this);
	const double MinKg = Wr ? Wr->SurveyRules().MinKg : 5.0;
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		if (!It->Tags.Contains(ADITruck::OwnedTag)) continue;
		const UDITeardownComponent* Td = It->FindComponentByClass<UDITeardownComponent>();
		const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
		if (!R) continue;
		DeadIronLoop::StoresTruck F;
		F.Name = U8(It->GetName());
		F.Kind = DIPartIds::Std(It->Kind);
		F.Title = U8(It->KindTitle());
		for (const DeadIronWorkshop::Place& P : R->Places)
			if (Counted(P, MinKg) && Td->IsGone(FName(S(P.Id)))) F.Wants.push_back(P.Id);
		FleetList.push_back(F);
	}
}

std::vector<std::string> UDIStoresSubsystem::BookLines(const std::string& Kind, const std::string& Place) const
{
	return DeadIronLoop::BookLines(StoreList, FleetList, Kind, Place);
}

void UDIStoresSubsystem::Tick(float DeltaTime)
{
	CountClock += DeltaTime;
	if (CountClock >= CountEvery)
	{
		CountClock = 0.f;
		Recount();
	}
	if (!IsHost()) return;
	WantClock += DeltaTime;
	if (WantClock < WantsEvery) return;
	WantClock = 0.f;
	// Every player's controller gets its side of the wants page (with them in a seat as on foot).
	if (UWorld* W = GetWorld())
		for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
			if (APlayerController* PC = It->Get())
				if (!PC->FindComponentByClass<UDIWantsRadio>())
				{
					UDIWantsRadio* R = NewObject<UDIWantsRadio>(PC, TEXT("WantsRadio"));
					PC->AddInstanceComponent(R);
					R->RegisterComponent();
					SentSerial = -1;
				}
	HostTickWants();
}

// ---- the verdict ----

bool UDIStoresSubsystem::HostVerdict(ADITruck* Truck, DeadIronLoop::Verdict& Out) const
{
	const UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this);
	const UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	const UDITeardownComponent* Td = Truck ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	if (!Wr || !Shop || !R || !Wr->HostSummary(Truck).bAdvice) return false;
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	const std::string Kind = DIPartIds::Std(Truck->Kind);
	const double MinKg = Wr->SurveyRules().MinKg;
	// The team's other trucks: what they want.
	std::vector<DeadIronLoop::StoresTruck> Others;
	for (const DeadIronLoop::StoresTruck& F : FleetList)
		if (F.Name != U8(Truck->GetName())) Others.push_back(F);
	DeadIronLoop::VerdictInput In;
	std::vector<DeadIronSurvey::PartLook> On;
	int32 Off = 0;
	Wr->HostSaleLook(Truck, On, Off);
	auto Fill = [&](DeadIronLoop::VerdictPart& V, const std::string& Id) {
		const DeadIronShop::Item* I = C.ForPlace(Kind, Id);
		V.bBig = I && I->bBig;
		V.bScarce = I && I->bScarce;
		V.Supply = I ? I->Supply : std::string();
		V.OrderDays = I ? I->OrderDays : 0;
		V.NeededBy = DeadIronLoop::WantedWords(DeadIronLoop::WantedBy(Others, Kind, Id));
	};
	double Kg = 0.0;
	for (const DeadIronSurvey::PartLook& L : On)
	{
		DeadIronLoop::VerdictPart V;
		V.Look = L;
		V.bSurveyed = Wr->HostGradeOf(Truck, FName(S(L.Id)), V.G);
		Fill(V, L.Id);
		In.Parts.push_back(V);
		Kg += L.Mass;
	}
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (!Counted(P, MinKg) || !Td->IsGone(FName(S(P.Id)))) continue;
		DeadIronLoop::VerdictPart V;
		V.bMissing = true;
		V.Look.Id = P.Id;
		V.Look.Label = P.Label.empty() ? P.Id : P.Label;
		V.Look.Mass = P.Mass;
		const DeadIronShop::Item* I = C.ForPlace(Kind, P.Id);
		V.Look.New = I ? I->Price : FMath::Max(2, FMath::RoundToInt(float(P.Mass * 0.5)));
		Fill(V, P.Id);
		In.Parts.push_back(V);
	}
	// What the whole of it weighs: its body, else what its counted parts add to.
	if (const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Truck->GetRootComponent()); Root && Root->IsSimulatingPhysics())
		Kg = FMath::Max(Kg, double(Root->GetMass()));
	In.Kg = Kg;
	In.Restored = FMath::RoundToInt(float(UDIShopSubsystem::ListPrice(Truck->Kind) * UDIShopSubsystem::TruckSaleLever));
	FString Ignored;
	In.AsFound = Shop->HostTruckOffer(Truck, Ignored);
	Out = DeadIronLoop::Judge(In, VerdictTune());
	return true;
}

FString UDIStoresSubsystem::HostVerdictWords(ADITruck* Truck) const
{
	DeadIronLoop::Verdict V;
	if (!HostVerdict(Truck, V)) return FString();
	FString Out;
	for (const std::string& L : DeadIronLoop::Lines(V)) Out += (Out.IsEmpty() ? TEXT("") : TEXT(" ")) + S(L);
	return Out;
}

// ---- wants on the CB ----

int32 UDIStoresSubsystem::Day() const
{
	if (const UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this)) return Shop->Day();
	return 0;
}

void UDIStoresSubsystem::HostSeed()
{
	if (bSeeded) return;
	bSeeded = true;
	int32 Given = 0;
	Seed = FParse::Value(FCommandLine::Get(), TEXT("DISeed="), Given) ? uint32(Given) * 2654435761u + 17u : uint32(FDateTime::Now().GetTicks() & 0x7fffffff);
}

std::vector<DeadIronLoop::WantablePart> UDIStoresSubsystem::Askable() const
{
	// The kinds the team has: its trucks' and its stores' (in a fixed order, so the deal is the same every time).
	TArray<FString> Kinds;
	for (const DeadIronLoop::StoresTruck& F : FleetList) Kinds.AddUnique(S(F.Kind));
	for (const DeadIronLoop::StoredPart& P : StoreList) Kinds.AddUnique(S(P.Tag.Kind));
	Kinds.Sort();
	std::vector<DeadIronLoop::WantablePart> Out;
	for (const DeadIronShop::Item& I : UDIShopSubsystem::Catalogue().All())
	{
		if (I.Aisle != DeadIronShop::EAisle::Parts || !I.bBig || !I.bSold || I.Places.empty() || !Kinds.Contains(S(I.Kind))) continue;
		DeadIronLoop::WantablePart W;
		W.Kind = I.Kind;
		W.KindTitle = I.KindName;
		W.Place = I.Places.front();
		W.Label = I.Name;
		W.New = I.Price;
		Out.push_back(W);
	}
	std::stable_sort(Out.begin(), Out.end(), [](const DeadIronLoop::WantablePart& A, const DeadIronLoop::WantablePart& B) { return A.Kind < B.Kind; });
	return Out;
}

void UDIStoresSubsystem::HostHear(const FString& Caller, const FString& Title, const FString& Text)
{
	ADIRadioState* State = ADIRadioState::Find(this);
	const UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (!State) return;
	FDIRadioCall C;
	C.Deal = 0;
	C.Caller = Caller;
	C.Title = Title;
	C.Text = Text;
	C.Clue = 0;
	C.Heard = Con ? float(Con->Now() / 3600.0) : 0.f;
	State->HostHear(C);
}

void UDIStoresSubsystem::HostTickWants()
{
	HostSeed();
	const int32 Today = Day();
	const DeadIronLoop::WantsTuning& T = WantsTune();
	const std::vector<DeadIronLoop::YardWant> Now = DeadIronLoop::YardWants(Seed, Today, Askable(), Filled, T);
	if (!(Now == WantList) || Today != WantDay)
	{
		WantList = Now;
		WantDay = Today;
		++WantSerial;
	}
	// A want called in once, when it first comes up (not the ones open when the game was loaded).
	for (const DeadIronLoop::YardWant& Y : WantList)
		if (!Heard.count(Y.Id))
		{
			Heard.insert(Y.Id);
			if (Y.From >= Today - 1) HostHear(S(Y.Caller), FString::Printf(TEXT("Wanted: a %s %s"), *S(Y.KindTitle), *S(Y.Label).ToLower()), S(Y.Words()));
		}
	// An ask found: the call, once.
	for (DeadIronLoop::Ask& A : AskList)
		if (!A.bBought && Today >= A.FoundDay && !Heard.count(-A.Id))
		{
			Heard.insert(-A.Id);
			HostHear(S(A.Caller), FString::Printf(TEXT("Found: a %s %s"), *S(A.KindTitle), *S(A.Label).ToLower()), S(A.FoundWords(T)));
			++WantSerial;
		}
	// Lapsed asks go after a day more.
	const size_t Before = AskList.size();
	AskList.erase(std::remove_if(AskList.begin(), AskList.end(), [&](const DeadIronLoop::Ask& A) { return A.Lapsed(Today - 1, T) || (A.bBought && Today > A.FoundDay + T.Hold); }), AskList.end());
	if (AskList.size() != Before) ++WantSerial;
	if (WantSerial != SentSerial) HostSendWants();
}

TArray<FString> UDIStoresSubsystem::WantLines() const
{
	TArray<FString> Lines;
	for (const DeadIronLoop::YardWant& Y : WantList) Lines.Add(S(Y.Save()));
	for (const DeadIronLoop::Ask& A : AskList) Lines.Add(S(A.Save()));
	return Lines;
}

void UDIStoresSubsystem::HostSendWants()
{
	SentSerial = WantSerial;
	UWorld* W = GetWorld();
	if (!W) return;
	const TArray<FString> Lines = WantLines();
	for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
		if (APlayerController* PC = It->Get(); PC && !PC->IsLocalController())
			if (UDIWantsRadio* R = UDIWantsRadio::Of(PC)) R->HostSend(Day(), Lines);
}

void UDIStoresSubsystem::HostTestWant(const DeadIronLoop::YardWant& W)
{
	if (!IsHost()) return;
	WantList.push_back(W);
	Heard.insert(W.Id);
	++WantSerial;
	HostSendWants();
}

void UDIStoresSubsystem::GuestSet(int32 OnDay, const TArray<FString>& Lines)
{
	if (IsHost()) return;
	WantList.clear();
	AskList.clear();
	WantDay = OnDay;
	for (const FString& L : Lines)
	{
		const std::string Line = U8(L);
		DeadIronLoop::YardWant Y;
		DeadIronLoop::Ask A;
		if (Y.Load(Line)) WantList.push_back(Y);
		else if (A.Load(Line)) AskList.push_back(A);
	}
	++WantSerial;
}

ADILoosePart* UDIStoresSubsystem::HostFillerFor(const DeadIronLoop::YardWant& W) const
{
	ADILoosePart* Best = nullptr;
	DeadIronSurvey::Grade BestG = DeadIronSurvey::Grade::FullRestoration;
	for (int32 K = 0; K < StoreActors.Num() && K < int32(StoreList.size()); ++K)
	{
		ADILoosePart* L = StoreActors[K].Get();
		const DeadIronLoop::StoredPart& P = StoreList[size_t(K)];
		// (Only a part off a truck: not one bought from the book or Mr Hughes.)
		if (!L || !InStores(L) || P.Tag.From.empty()) continue;
		if (!DeadIronLoop::Fills(W, P.Tag.Kind, P.Tag.Place, P.G)) continue;
		// The worst that still fills it (the team keeps its best).
		if (!Best || int(P.G) > int(BestG))
		{
			Best = L;
			BestG = P.G;
		}
	}
	return Best;
}

bool UDIStoresSubsystem::HostSellToWant(int32 WantId, APawn* By, FString& Say)
{
	if (!IsHost()) return false;
	Recount();
	const DeadIronLoop::YardWant* W = nullptr;
	for (const DeadIronLoop::YardWant& Y : WantList)
		if (Y.Id == WantId) W = &Y;
	if (!W) { Say = TEXT("That want has gone: someone else found one."); return false; }
	ADILoosePart* L = HostFillerFor(*W);
	if (!L)
	{
		Say = FString::Printf(TEXT("Nothing in your stores fills it: a %s %s off a truck, %s or better, lying in the yard."), *S(W->KindTitle), *S(W->Label).ToLower(), *S(DeadIronSurvey::GradeName(W->AtLeast)));
		return false;
	}
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (!Con) { Say = TEXT("The team's money isn't here."); return false; }
	const DeadIronLoop::YardWant Sold = *W;
	L->Destroy();
	Con->HostRefund(FString::Printf(TEXT("Sold to %s: %s %s"), *S(Sold.Caller), *S(Sold.KindTitle), *S(Sold.Label).ToLower()), Sold.Pay);
	Filled.insert(Sold.Id);
	WantList.erase(std::remove_if(WantList.begin(), WantList.end(), [&](const DeadIronLoop::YardWant& Y) { return Y.Id == Sold.Id; }), WantList.end());
	++WantSerial;
	Recount();
	Say = FString::Printf(TEXT("Sold: the %s %s to %s for %s. Their lorry has collected it from the yard."), *S(Sold.KindTitle), *S(Sold.Label).ToLower(), *S(Sold.Caller), *Money(Sold.Pay));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] stores: %s sold to want %d for %d"), By ? *By->GetName() : TEXT("someone"), Sold.Id, Sold.Pay);
	HostSendWants();
	return true;
}

bool UDIStoresSubsystem::HostAsk(const FString& Kind, const FString& Place, APawn* By, FString& Say)
{
	if (!IsHost()) return false;
	HostSeed();
	const DeadIronLoop::WantsTuning& T = WantsTune();
	const int32 Today = Day();
	int32 Open = 0;
	for (const DeadIronLoop::Ask& A : AskList)
	{
		if (A.bBought) continue;
		++Open;
		if (A.Kind == U8(Kind) && A.Place == U8(Place)) { Say = TEXT("You've already asked around for that one."); return false; }
	}
	if (Open >= MostAsks) { Say = FString::Printf(TEXT("You're listening out for %d parts already: wait for one to turn up."), Open); return false; }
	const DeadIronShop::Item* I = UDIShopSubsystem::Catalogue().ForPlace(U8(Kind), U8(Place));
	if (!I || !I->bBig || !I->bSold) { Say = TEXT("Only the big parts are worth asking around for: the rest are on the shelf."); return false; }
	DeadIronLoop::WantablePart P;
	P.Kind = I->Kind;
	P.KindTitle = I->KindName;
	P.Place = U8(Place);
	P.Label = I->Name;
	P.New = I->Price;
	const DeadIronLoop::Ask A = DeadIronLoop::MakeAsk(NextAsk++, P, UDIShopSubsystem::ScarcityRules().RarityOfKind(I->Kind), Today, Seed, T);
	AskList.push_back(A);
	++WantSerial;
	Say = FString::Printf(TEXT("Asked around for a %s %s. Someone will call when they find one: give it %s."), *S(A.KindTitle), *S(A.Label).ToLower(), *S(DeadIronLoop::DaysWords(A.FoundDay - Today)));
	HostSendWants();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] stores: %s asked for %s %s (found on day %d, %d)"), By ? *By->GetName() : TEXT("someone"), *Kind, *Place, A.FoundDay, A.Price);
	return true;
}

bool UDIStoresSubsystem::HostBuyFound(int32 AskId, APawn* By, FString& Say)
{
	if (!IsHost()) return false;
	const DeadIronLoop::WantsTuning& T = WantsTune();
	const int32 Today = Day();
	DeadIronLoop::Ask* A = nullptr;
	for (DeadIronLoop::Ask& Each : AskList)
		if (Each.Id == AskId) A = &Each;
	if (!A || A->bBought) { Say = TEXT("Nothing is held for you there."); return false; }
	if (!A->Held(Today, T)) { Say = Today < A->FoundDay ? TEXT("Nobody has found one yet.") : TEXT("They didn't hold it: it's gone. Ask around again."); return false; }
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	const DeadIronShop::Item* I = UDIShopSubsystem::Catalogue().ForPlace(A->Kind, A->Place);
	if (!Shop || !Con || !I) { Say = TEXT("The parts van can't bring it here."); return false; }
	FString Why;
	if (!Con->HostCharge(FString::Printf(TEXT("Found on the CB: %s %s"), *S(A->KindTitle), *S(A->Label).ToLower()), A->Price, &Why))
	{
		Say = Why.IsEmpty() ? FString::Printf(TEXT("That's %s: the purse won't run to it."), *Money(A->Price)) : Why;
		return false;
	}
	Shop->HostAddDue(*I, S(A->Place), DeadIronShop::EGrade::Used, A->Price, Today, Con->Now() + UDIShopSubsystem::TradeRules().RadioWait);
	A->bBought = true;
	++WantSerial;
	Say = FString::Printf(TEXT("Bought: the used %s %s for %s. It comes on the parts van in about %d minutes."), *S(A->KindTitle), *S(A->Label).ToLower(), *Money(A->Price),
		FMath::RoundToInt(float(UDIShopSubsystem::TradeRules().RadioWait / 60.0)));
	HostSendWants();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] stores: %s bought ask %d for %d"), By ? *By->GetName() : TEXT("someone"), AskId, A->Price);
	return true;
}

// ---- the save ----

FString UDIStoresSubsystem::SaveText() const
{
	FString Out = FString::Printf(TEXT("seed %u %d\n"), Seed, NextAsk);
	// Every stored part the shop didn't deliver (it keeps its own), lying in the yard.
	TSet<const AActor*> Shops;
	if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this))
		for (const UDIShopSubsystem::FGoods& G : Shop->Delivered())
			if (const AActor* A = G.Thing.Get()) Shops.Add(A);
	for (const TWeakObjectPtr<ADILoosePart>& Weak : StoreActors)
	{
		const ADILoosePart* L = Weak.Get();
		if (!L || Shops.Contains(L) || !InStores(L)) continue;
		DeadIronLoop::LyingPart P;
		P.Kind = DIPartIds::Std(L->Kind());
		P.Place = DIPartIds::Std(L->Part());
		const FVector At = L->GetActorLocation();
		const FRotator R = L->GetActorRotation();
		P.X = At.X;
		P.Y = At.Y;
		P.Z = At.Z;
		P.Pitch = R.Pitch;
		P.Yaw = R.Yaw;
		P.Roll = R.Roll;
		const FDIPartFinish& F = L->Finish();
		P.Rust = F.Rust;
		P.Grime = F.Grime;
		P.Holes = F.Holes;
		P.Bend = F.Bend;
		P.Wear = L->Wear();
		P.Tag = L->Tag();
		Out += S(P.Save()) + TEXT("\n");
	}
	for (const DeadIronLoop::Ask& A : AskList) Out += S(A.Save()) + TEXT("\n");
	for (const int Id : Filled) Out += FString::Printf(TEXT("filled %d\n"), Id);
	for (const int Id : Heard) Out += FString::Printf(TEXT("heard %d\n"), Id);
	return Out;
}

void UDIStoresSubsystem::HostLoad(const FString& Text)
{
	if (!IsHost()) return;
	UWorld* W = GetWorld();
	if (!W) return;
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	AskList.clear();
	Filled.clear();
	Heard.clear();
	int32 Made = 0;
	const DeadIronShop::Catalogue& C = UDIShopSubsystem::Catalogue();
	for (const FString& Line : Lines)
	{
		const std::string L8 = U8(Line);
		if (Line.StartsWith(TEXT("seed ")))
		{
			TArray<FString> F;
			Line.ParseIntoArrayWS(F);
			if (F.Num() >= 3)
			{
				Seed = uint32(FCString::Strtoui64(*F[1], nullptr, 10));
				NextAsk = FMath::Max(1, FCString::Atoi(*F[2]));
				bSeeded = true;
			}
			continue;
		}
		if (Line.StartsWith(TEXT("filled "))) { Filled.insert(FCString::Atoi(*Line.Mid(7))); continue; }
		if (Line.StartsWith(TEXT("heard "))) { Heard.insert(FCString::Atoi(*Line.Mid(6))); continue; }
		DeadIronLoop::Ask A;
		if (A.Load(L8))
		{
			AskList.push_back(A);
			continue;
		}
		DeadIronLoop::LyingPart P;
		if (!P.Load(L8)) continue;
		const DeadIronShop::Item* I = C.ForPlace(P.Kind, P.Place);
		// (The meshes are under the kind's id with a capital, as the shop makes its parts.)
		FString Title = S(P.Kind);
		if (Title.Len() > 0) Title[0] = FChar::ToUpper(Title[0]);
		UStaticMesh* Mesh = ADITruck::PartMeshOf(Title, S(P.Place));
		if (!Mesh) continue;
		const FTransform At(FRotator(P.Pitch, P.Yaw, P.Roll), FVector(P.X, P.Y, P.Z));
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADILoosePart* Part = W->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), At, SP);
		if (!Part) continue;
		FDIPartFinish Fin;
		Fin.Rust = float(P.Rust);
		Fin.Grime = float(P.Grime);
		Fin.Holes = float(P.Holes);
		Fin.Bend = float(P.Bend);
		Part->HostInit(FName(S(P.Kind)), FName(S(P.Place)), Mesh, float(I ? I->Kg : 10.0), Fin);
		Part->HostSetRecord(float(P.Wear), TArray<FDIPartFault>());
		Part->HostSetTag(P.Tag);
		Part->HostDrop();
		++Made;
	}
	++WantSerial;
	Recount();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] stores: %d stored part(s) and %d ask(s) from the saved game"), Made, int32(AskList.size()));
}
