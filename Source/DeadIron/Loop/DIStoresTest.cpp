#include "Loop/DIStoresTest.h"

#include "DeadIron.h"
#include <algorithm>
#include "Contracts/DIContractSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Loop/DIStoresSubsystem.h"
#include "Loop/DITruckLoop.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Loop/Verdict.h"
#include "Sim/Shop/Catalogue.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"
#include "Wreck/DIWreckSubsystem.h"

namespace DIStoresTestDetail
{
const TCHAR* TestTag = TEXT("stores");
constexpr double MostSeconds = 360.0;
constexpr double GuestWaitSeconds = 120.0;
constexpr double StepMost = 30.0;
// How long the host leaves the gearbox in stores for the guest to count it (s).
constexpr double GuestLook = 15.0;

FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }
const FName GearboxId(TEXT("gearbox"));
const FName DoorId(TEXT("doorL"));
} // namespace DIStoresTestDetail
using namespace DIStoresTestDetail;

ADIStoresTest::ADIStoresTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIStoresTest::StartIfAsked(UWorld* World)
{
	if (!World) return;
	FString Value;
	const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("DIStoresTest")) || FParse::Value(FCommandLine::Get(), TEXT("-DIStoresTest="), Value);
	if (!bAsked) return;
	for (TActorIterator<ADIStoresTest> It(World); It; ++It) return;
	const EMode M = Value.Equals(TEXT("guest"), ESearchCase::IgnoreCase) ? EMode::Guest : (Value.Equals(TEXT("host"), ESearchCase::IgnoreCase) ? EMode::Host : EMode::Solo);
	if ((M == EMode::Guest) != (World->GetNetMode() == NM_Client)) return;
	ADIStoresTest* T = World->SpawnActor<ADIStoresTest>();
	if (!T) return;
	T->Mode = M;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: stores %s"), M == EMode::Guest ? TEXT("guest") : (M == EMode::Host ? TEXT("host") : TEXT("solo")));
}

UDITeardownComponent* ADIStoresTest::Teardown(ADITruck* T) { return T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr; }

void ADIStoresTest::Pass(const FString& Step_) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *Step_); }

void ADIStoresTest::Fail(const FString& Step_, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *Step_, *Why);
	Quit();
}

void ADIStoresTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (UWorld* W = GetWorld())
		for (TActorIterator<ADITruck> It(W); It; ++It)
			if (*It == Fixed.Get())
			{
				FDITruckControls C = It->AppliedControls();
				C.Throttle = 0.f;
				C.bHandbrake = true;
				It->HostSetControls(C);
			}
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIStoresTest::Next()
{
	++Step;
	StepAge = 0.0;
}

void ADIStoresTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > MostSeconds)
	{
		Fail(FString::Printf(TEXT("step%d"), Step), TEXT("ran out of time"));
		return;
	}
	if (Mode == EMode::Guest) GuestWatch();
	else HostSteps();
}

FTransform ADIStoresTest::YardSpot(int32 N) const
{
	FTransform Spot;
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	if (!Shop || !Shop->DeliverySpot(Spot)) return FTransform::Identity;
	// (Beside the delivery spot, a metre and a half apart, clear of what the van lays there.)
	return FTransform(Spot.GetRotation(), Spot.GetLocation() + Spot.GetRotation().GetRightVector() * (300.0 + 150.0 * N) + FVector(0, 0, 10));
}

ADILoosePart* ADIStoresTest::StripDown(ADITruck* T, FName Part, bool bKeepOver, FString& Why)
{
	UDITeardownComponent* Td = Teardown(T);
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	const DeadIronWorkshop::Place* P = R ? R->Find(DIPartIds::Std(Part)) : nullptr;
	if (!P) { Why = TEXT("no ") + Part.ToString() + TEXT(" in its register"); return nullptr; }
	// What is over it first, and what is over those.
	for (const std::string& U : P->Under)
	{
		const FName Id(S(U));
		if (Td->IsGone(Id)) continue;
		ADILoosePart* Off = StripDown(T, Id, bKeepOver, Why);
		if (!Off) return nullptr;
		if (bKeepOver) Over.Add(TPair<FName, TWeakObjectPtr<ADILoosePart>>(Id, Off));
		else Off->Destroy();
	}
	ADILoosePart* L = nullptr;
	Why = Td->HostStrip(Part, true, L);
	if (!Why.IsEmpty() || !L)
	{
		if (Why.IsEmpty()) Why = Part.ToString() + TEXT(" came off with no loose part");
		return nullptr;
	}
	return L;
}

void ADIStoresTest::DoUp(ADITruck* T, FName Part)
{
	UDITeardownComponent* Td = Teardown(T);
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	const DeadIronWorkshop::Place* P = R ? R->Find(DIPartIds::Std(Part)) : nullptr;
	if (!P) return;
	for (int32 B = 0; B < int32(P->Bolts.size()); ++B) Td->HostTurnBolt(Part, B, false, DeadIronWorkshop::ToolFor(*P));
}

void ADIStoresTest::HostSteps()
{
	UWorld* W = GetWorld();
	// (Hosting: the guest in first, so it sees every step.)
	if (Mode == EMode::Host && Step == 0 && W->GetGameState() && W->GetGameState()->PlayerArray.Num() < 2 && StepAge < 60.0) return;
	UDIStoresSubsystem* St = UDIStoresSubsystem::Get(this);
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	APlayerController* PC = W->GetFirstPlayerController();
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	if (!St || !Shop || !Con || !Me) return;
	switch (Step)
	{
	case 0:
	{
		// Money enough for the steps, then a scarce part the makers haven't got today.
		Con->HostRefund(TEXT("Stores check"), 100000);
		const DeadIronShop::Item* Out = nullptr;
		for (const DeadIronShop::Item& I : UDIShopSubsystem::Catalogue().All())
			if (I.bScarce && I.bSold && UDIShopSubsystem::CanDeliver(I) && Shop->CanOrderIn(I))
			{
				Out = &I;
				break;
			}
		if (!Out) return Fail(TEXT("scarce"), TEXT("no scarce big part is out today (every rare kind's parts in? the scarcity rules not read?)"));
		FDIShopLine L;
		L.Sku = S(Out->Sku);
		FString Say;
		if (Shop->HostOrder({L}, Me, Say)) return Fail(TEXT("scarce"), FString::Printf(TEXT("the %s %s was sold new though none is in: %s"), *S(Out->KindName), *S(Out->Name), *Say));
		if (!Say.Contains(TEXT("ordered in"))) return Fail(TEXT("scarce"), TEXT("refused without offering the order: ") + Say);
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] stores test: %s"), *Say);
		Pass(TEXT("scarce"));
		const int32 Due = Shop->OnOrder();
		L.bToOrder = true;
		if (!Shop->HostOrder({L}, Me, Say)) return Fail(TEXT("orderin"), TEXT("ordering it in was refused: ") + Say);
		if (Shop->OnOrder() != Due + 1) return Fail(TEXT("orderin"), FString::Printf(TEXT("ordered in, %d on the van (was %d)"), Shop->OnOrder(), Due));
		Pass(TEXT("orderin"));
		// The donor (a wreck) and the Ranger to fix (sound).
		UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
		if (!Shed || !Shed->HostOrderIn(TEXT("ranger"), Me, Say, TEXT("wreck"))) return Fail(TEXT("verdict"), TEXT("no Ranger wreck stood: ") + Say);
		Donor = UDIShedSubsystem::LastStood(this);
		if (!Shed->HostOrderIn(TEXT("ranger"), Me, Say, TEXT("new"))) return Fail(TEXT("wanted"), TEXT("no second Ranger stood: ") + Say);
		Fixed = UDIShedSubsystem::LastStood(this);
		if (!Donor.IsValid() || !Fixed.IsValid() || Donor == Fixed) return Fail(TEXT("verdict"), TEXT("the two Rangers aren't both in the world"));
		Next();
		return;
	}
	case 1:
	{
		UDITeardownComponent* Dt = Teardown(Donor.Get());
		UDITeardownComponent* Ft = Teardown(Fixed.Get());
		UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this);
		if (!Dt || !Ft || !Dt->HasStarted() || !Ft->HasStarted() || !Wr)
		{
			if (StepAge > StepMost) Fail(TEXT("verdict"), TEXT("their teardowns never started"));
			return;
		}
		// Surveyed part by part until the clipboard can advise.
		FString Said;
		for (const FName P : Wr->HostSurveyParts(Donor.Get()))
		{
			Wr->HostSurvey(Me, Donor.Get(), P, Said, true);
			if (Wr->HostSummary(Donor.Get()).bAdvice) break;
		}
		if (!Wr->HostSummary(Donor.Get()).bAdvice) return Fail(TEXT("verdict"), TEXT("surveyed every part and still no advice"));
		DeadIronLoop::Verdict V;
		if (!St->HostVerdict(Donor.Get(), V)) return Fail(TEXT("verdict"), TEXT("advice, but no verdict"));
		if (!Said.Contains(TEXT("Restore it:")) || !Said.Contains(TEXT("Break it for parts:")) || !Said.Contains(TEXT("Sell it as found:")) || !Said.Contains(TEXT("Advice:")))
			return Fail(TEXT("verdict"), TEXT("the clipboard didn't give all three: ") + Said);
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] stores test: the clipboard: %s"), *Said);
		if (!Wr->HostShortLine(Donor.Get()).Contains(TEXT("best: "))) return Fail(TEXT("verdict"), TEXT("the CB's line has no advice: ") + Wr->HostShortLine(Donor.Get()));
		Pass(TEXT("verdict"));
		// The second Ranger's gearbox out (what is over it kept to go back on).
		FString Why;
		ADILoosePart* Own = StripDown(Fixed.Get(), GearboxId, true, Why);
		if (!Own) return Fail(TEXT("wanted"), TEXT("its gearbox wouldn't come out: ") + Why);
		Own->Destroy();
		for (int32 K = 0; K < Over.Num(); ++K)
			if (ADILoosePart* L = Over[K].Value.Get()) L->HostPutDown(YardSpot(6 + K));
		St->Recount();
		Next();
		return;
	}
	case 2:
	{
		const std::vector<std::string> Lines = St->BookLines("ranger", "gearbox");
		bool bWanted = false;
		for (const std::string& L : Lines) bWanted = bWanted || L.find("Wanted by: your Ranger") != std::string::npos;
		if (!bWanted)
		{
			if (StepAge > StepMost) Fail(TEXT("wanted"), TEXT("the book doesn't say a Ranger wants a gearbox: ") + S(Lines.empty() ? std::string() : Lines.back()));
			return;
		}
		Pass(TEXT("wanted"));
		// The donor broken: its gearbox and driver's door into the yard.
		FString Why;
		ADILoosePart* G = StripDown(Donor.Get(), GearboxId, false, Why);
		if (!G) return Fail(TEXT("break"), TEXT("the donor's gearbox wouldn't come out: ") + Why);
		G->HostPutDown(YardSpot(0));
		Gearbox = G;
		ADILoosePart* D = StripDown(Donor.Get(), DoorId, false, Why);
		if (!D) return Fail(TEXT("break"), TEXT("the donor's door wouldn't come off: ") + Why);
		D->HostPutDown(YardSpot(1));
		Next();
		return;
	}
	case 3:
	{
		St->Recount();
		const DeadIronLoop::Held G = DeadIronLoop::HeldOf(St->Stores(), "ranger", "gearbox");
		const DeadIronLoop::Held D = DeadIronLoop::HeldOf(St->Stores(), "ranger", "doorL");
		if (G.Count < 1 || D.Count < 1)
		{
			if (StepAge > StepMost) Fail(TEXT("break"), FString::Printf(TEXT("in stores: %d gearbox, %d door (the yard's parts: %d)"), G.Count, D.Count, int32(St->Stores().size())));
			return;
		}
		for (const DeadIronLoop::StoredPart& P : St->Stores())
			if (P.Tag.Place == "gearbox" && (!P.Tag.bFromWreck || P.Tag.From != U8(Donor->GetName()))) return Fail(TEXT("break"), TEXT("the gearbox in stores isn't tagged off the donor wreck: ") + S(P.Tag.Save()));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] stores test: the stores: %s"), *S(DeadIronLoop::Summary(St->Stores(), St->Fleet(), {{"ranger", "Ranger"}}).front()));
		Pass(TEXT("break"));
		// A yard that wants a Ranger driver's door, in any state.
		DeadIronLoop::YardWant Y;
		Y.Id = 999001;
		Y.Kind = "ranger";
		Y.KindTitle = "Ranger";
		Y.Place = "doorL";
		Y.Label = "Driver's door";
		Y.Caller = "the check's yard";
		Y.AtLeast = DeadIronSurvey::Grade::FullRestoration;
		Y.Pay = 77;
		Y.From = St->Day();
		Y.Until = Y.From + 3;
		St->HostTestWant(Y);
		PurseWas = Shop->Purse();
		FString Say;
		if (!St->HostSellToWant(Y.Id, Me, Say)) return Fail(TEXT("sold"), TEXT("the door wasn't sold: ") + Say);
		if (Shop->Purse() != PurseWas + 77) return Fail(TEXT("sold"), FString::Printf(TEXT("the purse went from %d to %d, not up 77"), PurseWas, Shop->Purse()));
		if (DeadIronLoop::HeldOf(St->Stores(), "ranger", "doorL").Count != D.Count - 1) return Fail(TEXT("sold"), TEXT("the door is still in stores"));
		Pass(TEXT("sold"));
		// Listening out for an engine.
		if (!St->HostAsk(TEXT("ranger"), TEXT("engine"), Me, Say)) return Fail(TEXT("ask"), TEXT("asking around was refused: ") + Say);
		if (St->Asks().empty()) return Fail(TEXT("ask"), TEXT("no ask kept"));
		if (St->HostBuyFound(St->Asks().back().Id, Me, Say)) return Fail(TEXT("ask"), TEXT("bought before anyone found one"));
		Pass(TEXT("ask"));
		Next();
		return;
	}
	case 4:
	{
		// (Hosting: time for the guest to count the stores.)
		if (Mode == EMode::Host && StepAge < GuestLook) return;
		// Saved, the gearbox taken away, and read back.
		SavedText = St->SaveText();
		if (!SavedText.Contains(TEXT("lying ranger gearbox"))) return Fail(TEXT("save"), TEXT("the gearbox isn't in the save:\n") + SavedText);
		if (ADILoosePart* G = Gearbox.Get()) G->Destroy();
		St->HostLoad(SavedText);
		Next();
		return;
	}
	case 5:
	{
		St->Recount();
		ADILoosePart* Found = nullptr;
		for (int32 K = 0; K < St->StoredActors().Num() && K < int32(St->Stores().size()); ++K)
			if (St->Stores()[size_t(K)].Tag.Place == "gearbox" && St->Stores()[size_t(K)].Tag.Kind == "ranger") Found = St->StoredActors()[K].Get();
		if (!Found)
		{
			if (StepAge > StepMost) Fail(TEXT("save"), TEXT("read back, there is no gearbox in stores"));
			return;
		}
		if (!Found->Tag().bFromWreck) return Fail(TEXT("save"), TEXT("read back, it lost its tag: ") + S(Found->Tag().Save()));
		Pass(TEXT("save"));
		Gearbox = Found;
		// Fitted to the second Ranger, done up, and what was over it back on.
		UDITeardownComponent* Ft = Teardown(Fixed.Get());
		FString Why = Ft->HostFit(Found, GearboxId);
		if (!Why.IsEmpty()) return Fail(TEXT("fit"), TEXT("the salvaged gearbox wouldn't go on: ") + Why);
		DoUp(Fixed.Get(), GearboxId);
		for (int32 K = Over.Num() - 1; K >= 0; --K)
		{
			ADILoosePart* L = Over[K].Value.Get();
			Why = L ? Ft->HostFit(L, Over[K].Key) : Ft->HostPutOn(Over[K].Key);
			if (!Why.IsEmpty()) return Fail(TEXT("fit"), Over[K].Key.ToString() + TEXT(" wouldn't go back on: ") + Why);
			DoUp(Fixed.Get(), Over[K].Key);
		}
		const UDITruckLoop* Lp = UDITruckLoop::Of(Fixed.Get());
		const DeadIronLoop::History* H = Lp ? &Lp->GetHistory() : nullptr;
		const DeadIronLoop::PlaceRecord* Rec = nullptr;
		if (H)
		{
			const auto It = H->Places.find("gearbox");
			if (It != H->Places.end()) Rec = &It->second;
		}
		if (!Rec || Rec->Fate != DeadIronLoop::EFate::Salvaged || !Rec->bFromWreck || Rec->From != U8(Donor->GetName()))
			return Fail(TEXT("fit"), TEXT("its history doesn't say its gearbox is salvaged off the donor wreck: ") + (Lp ? Lp->HistoryWords() : FString()));
		Pass(TEXT("fit"));
		DriveFrom = Fixed->GetActorLocation();
		Next();
		return;
	}
	case 6:
	{
		ADITruck* T = Fixed.Get();
		if (!T) return Fail(TEXT("drive"), TEXT("the second Ranger has gone"));
		const DeadIronSim::TruckState* BS = T->SimState();
		const bool bRunning = BS && BS->Engine.Running;
		FDITruckControls C = T->AppliedControls();
		C.bMaster = true;
		C.bStarter = !bRunning && FMath::Fmod(StepAge, 6.0) < 4.0;   // (cranked in bursts, as a driver would)
		C.bHandbrake = !bRunning;
		C.Brake = 0.f;
		C.Gear = bRunning ? 1 : 0;
		C.Throttle = bRunning ? 0.6f : 0.f;
		T->HostSetControls(C);
		const double Went = FVector::Dist2D(T->GetActorLocation(), DriveFrom) / 100.0;
		if (Went >= 3.0)
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] stores test: drove %.1f m on the salvaged gearbox in %.0f s"), Went, StepAge);
			Pass(TEXT("drive"));
			C.Throttle = 0.f;
			C.Gear = 0;
			C.bHandbrake = true;
			T->HostSetControls(C);
			Next();
			return;
		}
		if (StepAge > 45.0) Fail(TEXT("drive"), FString::Printf(TEXT("went %.1f m in 45 s (engine %s)"), Went, bRunning ? TEXT("running") : TEXT("not running")));
		return;
	}
	default:
	{
		// (Hosting: until the guest has gone.)
		const AGameStateBase* GS = W->GetGameState();
		if (Mode == EMode::Host && GS && GS->PlayerArray.Num() > 1 && StepAge < GuestWaitSeconds) return;
		Quit();
		return;
	}
	}
}

void ADIStoresTest::GuestWatch()
{
	UDIStoresSubsystem* St = UDIStoresSubsystem::Get(this);
	if (!St) return;
	if (!bSeenStores)
	{
		for (const DeadIronLoop::StoredPart& P : St->Stores())
			if (P.Tag.Kind == "ranger" && P.Tag.Place == "gearbox" && P.Tag.bFromWreck && !P.Tag.From.empty())
			{
				bSeenStores = true;
				Pass(TEXT("seestores"));
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] stores test (guest): %s"), *S(DeadIronLoop::TagWords(P, "Ranger")));
				StepAge = 0.0;
			}
		if (!bSeenStores)
		{
			if (Age > MostSeconds - 30.0) Fail(TEXT("seestores"), TEXT("never counted the host's gearbox in stores"));
			return;
		}
	}
	for (const DeadIronLoop::Ask& A : St->Asks())
		if (A.Kind == "ranger" && A.Place == "engine")
		{
			Pass(TEXT("seewants"));
			Quit();
			return;
		}
	if (StepAge > 90.0) Fail(TEXT("seewants"), TEXT("the host's ask never reached this machine's CB page"));
}
