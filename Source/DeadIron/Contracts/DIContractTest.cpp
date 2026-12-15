#include "Contracts/DIContractTest.h"

#include "Contracts/DIContractPinboard.h"

#include "Contracts/DIContractState.h"
#include "Components/SceneComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Net/UnrealNetwork.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DINoticeboardHands.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/DIShopSubsystem.h"
#include "Shop/SDIShopBook.h"
#include "Sim/Shop/Catalogue.h"
#include "Sim/Contracts/Contracts.h"
#include "Vehicle/DITruck.h"
#include "Fix/DIFixComponent.h"
#include "Workshop/DITeardownComponent.h"

namespace DIContractTestDetail
{
const FName ConTestFact(TEXT("contractTest"));
constexpr int32 ConTestPay = 300;
constexpr double ConStageTimeout = 90.0;
} // namespace DIContractTestDetail
using namespace DIContractTestDetail;

ADIContractTest::ADIContractTest()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIContractTest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIContractTest, Phase);
	DOREPLIFETIME(ADIContractTest, Card);
	DOREPLIFETIME(ADIContractTest, PurseAtEnd);
}

void ADIContractTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIContractTest::Fail(const FString& S, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *S, *Why);
	bFailed = true;
	Quit();
}

void ADIContractTest::Quit()
{
	UWorld* W = GetWorld();
	UKismetSystemLibrary::QuitGame(this, W ? W->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIContractTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	StageAge += DeltaSeconds;
	if (bFailed) return;
	if (HasAuthority()) TickHost(DeltaSeconds);
	else if (UDIContractSubsystem::TestRole() == TEXT("guest")) TickGuest();
}

void ADIContractTest::TickHost(float)
{
	UWorld* W = GetWorld();
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	DeadIronContracts::Book* Book = Con ? Con->HostBook() : nullptr;
	if (!Con || !Shed || !Book) return Fail(TEXT("contract:setup"), TEXT("no contract or shed subsystem on the host"));
	APlayerController* MyPC = W->GetFirstPlayerController();
	APawn* Me = MyPC ? MyPC->GetPawn() : nullptr;
	if (StageAge > ConStageTimeout && Stage < 9) return Fail(FString::Printf(TEXT("contract:stage-%d"), Stage), TEXT("nothing happened for a minute and a half"));

	switch (Stage)
	{
	case 0: // The guest is in, with a body.
	{
		if (Age > 300.0) return Fail(TEXT("contract:joined"), TEXT("no guest after 5 minutes"));
		StageAge = 0.0;
		for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
			if (It->IsValid() && It->Get() != MyPC && It->Get()->GetPawn()) Guest = It->Get()->GetPawn();
		if (!Me || !Guest.IsValid() || Shed->Boards().Num() == 0) return;
		if (!Guest->FindComponentByClass<UDINoticeboardHands>()) return;
		Pass(TEXT("contract:joined"));
		bool bPage = false;
		for (const FDIBoardPage& P : DIBoardPages::All())
			if (P.Id == FName(TEXT("contracts"))) bPage = true;
		if (!bPage) return Fail(TEXT("contract:board-page"), TEXT("the noticeboard has no Contracts page"));
		Pass(TEXT("contract:board-page"));
		// The board is kept for contracts: every other page opens from the parts book's contents (the old order
		// book under the board went on 15 Dec 2026; one still in the level is hidden).
		for (const TWeakObjectPtr<AActor>& Old : Shed->Books())
			if (Old.IsValid() && !Old->IsHidden()) return Fail(TEXT("contract:order-book"), TEXT("the old order book under the noticeboard is still to be seen"));
		if (DIBoardPages::BookPages() < 1) return Fail(TEXT("contract:order-book"), TEXT("no pages kept off the board for the parts book"));
		Pass(FString::Printf(TEXT("contract:order-book gone; %d page(s) kept off the board, in the parts book"), DIBoardPages::BookPages()));
		Next();
		return;
	}
	case 1: // Tiers, a new game's start (money and a Scout), and no free truck.
	{
		DeadIronContracts::Offer Hard;
		Hard.Type = "recceFix";
		Hard.Tier = 3;
		Hard.Title = "A tier 3 card";
		Hard.Pay = 400;
		if (Con->HostPost(Hard) != 0) return Fail(TEXT("contract:tiers"), TEXT("a tier 3 card went up with tier 1 open"));
		if (Con->TierOpen() != 1) return Fail(TEXT("contract:tiers"), FString::Printf(TEXT("tier %d open at the start"), Con->TierOpen()));
		Pass(TEXT("contract:tiers"));
		// A new game (the Economy setting, Sim/Contracts/Economy.h): the book begins on Settings > Gameplay's
		// level with its start money, and a rough Scout stands in the yard for nothing. No truck is free.
		{
			Con->HostBeginNewGame(Me);
			const DeadIronContracts::EconomyLevel& L = Con->Level();
			if (Con->Purse() != L.StartMoney) return Fail(TEXT("contract:start"), FString::Printf(TEXT("the purse starts at %d, the %s level's start money is %d"), Con->Purse(), UTF8_TO_TCHAR(L.Name.c_str()), L.StartMoney));
			const ADITruck* Scout = UDIShedSubsystem::LastStood(this);
			if (!Book->WasAwarded(DeadIronContracts::StartTruckId()) || !Scout || Scout->Kind != FName(TEXT("scout")) || !Scout->Tags.Contains(ADITruck::OwnedTag))
				return Fail(TEXT("contract:start"), TEXT("no start Scout stood in the yard as the team's own"));
			if (!Con->ManualOpen(TEXT("scout"))) return Fail(TEXT("contract:start"), TEXT("the start Scout's manual isn't on the shelf"));
			Pass(FString::Printf(TEXT("contract:start %s, %d in the purse and a Scout"), UTF8_TO_TCHAR(L.Name.c_str()), Con->Purse()));
			// The book shows only what you have discovered (new vehicles plan N0b, Docs/Discovery.md): a new
			// game's parts book, shelf and board hold the Scout alone; a survey of another kind adds it, and
			// everyone is told.
			if (L.bBooksNeedDiscovery)
			{
				if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this)) Shop->KeepBookToKnown();
				const std::vector<std::pair<std::string, std::string>> Shown = UDIShopSubsystem::Catalogue().ShownKinds();
				if (Con->Known(TEXT("ranger")) || Shown.size() != 1 || Shown.front().first != "scout")
					return Fail(TEXT("contract:discovery-start"), FString::Printf(TEXT("a new game's book shows %d kinds (want the Scout alone), the Ranger %s"), int32(Shown.size()), Con->Known(TEXT("ranger")) ? TEXT("known") : TEXT("not known")));
				for (const DeadIronShop::Chapter& Ch : UDIShopSubsystem::Catalogue().Contents(SDIShopBook::LinesPerPage))
					if (!Ch.Kind.empty() && Ch.Kind != "scout") return Fail(TEXT("contract:discovery-start"), FString::Printf(TEXT("the contents have a chapter for the %s"), UTF8_TO_TCHAR(Ch.Kind.c_str())));
				Pass(TEXT("contract:discovery-start the Scout alone"));
				if (!Con->HostMarkSurveyed(TEXT("ranger")) || !Con->Known(TEXT("ranger")) || Con->HostMarkSurveyed(TEXT("ranger")))
					return Fail(TEXT("contract:discovery-survey"), TEXT("a survey of a Ranger didn't add it once (and once only)"));
				const ADIContractState* St = ADIContractState::Find(this);
				if (!St || !St->LastLine.Contains(TEXT("Ranger"))) return Fail(TEXT("contract:discovery-survey"), FString::Printf(TEXT("no line about the Ranger on the host: '%s'"), St ? *St->LastLine : TEXT("")));
				Pass(TEXT("contract:discovery-survey"));
			}
			else Pass(TEXT("contract:discovery-start skipped: this level shows every vehicle"));
		}
		FString Why;
		if (Con->PriceOf(TEXT("ranger"), true) <= Con->Purse()) return Fail(TEXT("contract:cant-afford"), FString::Printf(TEXT("a Ranger costs %d, under the start money"), Con->PriceOf(TEXT("ranger"), true)));
		if (UDIShedSubsystem::HostOrder(this, TEXT("ranger"), Me, &Why)) return Fail(TEXT("contract:cant-afford"), TEXT("a Ranger was stood that the purse can't pay for (no truck is free)"));
		if (!Why.Contains(TEXT("purse"))) return Fail(TEXT("contract:cant-afford"), FString::Printf(TEXT("refused, but it said: %s"), *Why));
		Pass(TEXT("contract:cant-afford"));
		Next();
		return;
	}
	case 2: // A card on the board; the guest is stood at the board and asked to take it.
	{
		Con->SetCustomFacts(ConTestFact, [this](const DeadIronContracts::Contract&, const DeadIronContracts::Goal&) { return bTrue; });
		DeadIronContracts::Offer O;
		O.Type = "jumpStart";
		O.Tier = 1;
		O.Title = "The check's card";
		O.Brief = "Taken by the guest, made true by the host.";
		O.Caller = "The check";
		O.PlaceName = "The yard";
		O.Pay = ConTestPay;
		O.WorkSeconds = 600.0;
		DeadIronContracts::Goal G;
		G.Kind = "custom";
		G.Arg = "contractTest";
		O.Goals.push_back(G);
		Card = Con->HostPost(O);
		if (!Card) return Fail(TEXT("contract:posted"), TEXT("a tier 1 card was refused"));
		Pass(TEXT("contract:posted"));
		AActor* Board = Shed->Boards()[0].Get();
		if (!Board || !Guest.IsValid()) return Fail(TEXT("contract:posted"), TEXT("the board or the guest went"));
		// (Stood where the host is, if that's near the board, else a pace in front of it: both start in the shed.)
		FVector At = Me->GetActorLocation();
		if (FVector::Dist(At, Board->GetActorLocation()) > UDINoticeboardHands::HostNear * 0.8f) At = Board->GetActorLocation() + (Me->GetActorLocation() - Board->GetActorLocation()).GetSafeNormal2D() * 200.f;
		Guest->TeleportTo(At + FVector(0.f, 0.f, 40.f), Guest->GetActorRotation(), false, true);
		Phase = 1;
		Next();
		return;
	}
	case 3: // The guest took it, from its own machine.
	{
		const DeadIronContracts::Contract* C = Book->Find(Card);
		if (!C) return Fail(TEXT("contract:guest-took"), TEXT("the card went"));
		if (C->At != DeadIronContracts::Stage::Taken) return;
		const FString GuestName = Guest.IsValid() && Guest->GetPlayerState() ? Guest->GetPlayerState()->GetPlayerName() : FString();
		if (FString(UTF8_TO_TCHAR(C->TakenBy.c_str())) != GuestName) return Fail(TEXT("contract:guest-took"), FString::Printf(TEXT("taken by '%s', not the guest '%s'"), UTF8_TO_TCHAR(C->TakenBy.c_str()), *GuestName));
		// What hangs on the board in the shed is this contract: its note is up, with its title, stamped TAKEN.
		ADIContractPinboard* Pins = Shed->Boards().Num() ? ADIContractPinboard::Of(Shed->Boards()[0].Get()) : nullptr;
		if (!Pins || !Pins->Shows(Card, TEXT("check's card")) || !Pins->ShowsTaken(Card))
		{
			const double T = GetWorld()->GetTimeSeconds();
			if (PinWaitFrom < 0.0) PinWaitFrom = T;
			if (T - PinWaitFrom > 20.0)
				return Fail(TEXT("contract:pinned"), !Pins ? FString(TEXT("no pinned notes on the noticeboard")) : FString::Printf(TEXT("%d note(s) up, but none for the taken card with its title and TAKEN on it"), Pins->Pinned()));
			return;
		}
		if (!bTookPassed)
		{
			bTookPassed = true;
			Pass(TEXT("contract:guest-took"));
			Pass(FString::Printf(TEXT("contract:pinned %d note(s) on the board, the check's stamped TAKEN"), Pins->Pinned()));
		}
		PurseBefore = Con->Purse();
		Next();
		return;
	}
	case 4: // Paid, with the early bonus, into the one purse.
	{
		// (Left taken for two seconds first: nothing is paid for work not done.)
		if (!bTrue)
		{
			if (Book->Purse() != PurseBefore) return Fail(TEXT("contract:paid"), TEXT("paid before the work was done"));
			if (StageAge > 2.0) bTrue = true;
			return;
		}
		const DeadIronContracts::Contract* C = Book->Find(Card);
		if (!C || C->At == DeadIronContracts::Stage::Taken) return;
		if (C->At != DeadIronContracts::Stage::Done) return Fail(TEXT("contract:paid"), FString::Printf(TEXT("it ended %s"), UTF8_TO_TCHAR(DeadIronContracts::Name(C->At))));
		const int32 Most = ConTestPay + int32(ConTestPay * Book->GetTuning().EarlyBonus);
		if (C->Paid < ConTestPay || C->Paid > Most) return Fail(TEXT("contract:paid"), FString::Printf(TEXT("paid %d, wanted %d to %d"), C->Paid, ConTestPay, Most));
		if (Book->Purse() != PurseBefore + C->Paid) return Fail(TEXT("contract:paid"), FString::Printf(TEXT("the purse holds %d after %d was paid into %d"), Book->Purse(), C->Paid, PurseBefore));
		if (Book->Reputation() < 1) return Fail(TEXT("contract:paid"), TEXT("no reputation for it"));
		Pass(TEXT("contract:paid"));
		Next();
		return;
	}
	case 5: // The purse buys a trailer.
	{
		if (StageAge < 1.5) return;
		const int32 Price = Con->PriceOf(TEXT("boxtrailer"), false);
		const int32 Had = Book->Purse();
		if (Price <= 0 || Price > Had) return Fail(TEXT("contract:bought"), FString::Printf(TEXT("the trailer costs %d with %d in the purse"), Price, Had));
		FString Why;
		if (!UDIShedSubsystem::HostOrder(this, TEXT("boxtrailer"), Me, &Why)) return Fail(TEXT("contract:bought"), Why);
		if (Book->Purse() != Had - Price) return Fail(TEXT("contract:bought"), FString::Printf(TEXT("the purse holds %d after a %d trailer from %d"), Book->Purse(), Price, Had));
		Pass(TEXT("contract:bought"));
		{
			// A second-hand Ranger from Mr Hughes (Shed Shop stage S5, Docs/Shop.md): a share of the board's
			// price through the purse, and she comes old and with a fault to find whatever the settings say.
			const int32 Full = Con->PriceOf(TEXT("ranger"), true);
			const int32 Used = Shed ? Shed->UsedPriceOf(TEXT("ranger")) : 0;
			if (Used <= 0 || Used >= Full) return Fail(TEXT("contract:second-hand"), FString::Printf(TEXT("a second-hand Ranger costs %d, a new one %d"), Used, Full));
			Con->HostAward(TEXT("test-second-hand"), TEXT("Second-hand check"), Used);
			const int32 Before = Book->Purse();
			FString Told;
			if (!Shed->HostOrderAny(TEXT("ranger"), Me, Told, true)) return Fail(TEXT("contract:second-hand"), Told);
			if (Book->Purse() != Before - Used) return Fail(TEXT("contract:second-hand"), FString::Printf(TEXT("the purse holds %d after a %d second-hand Ranger from %d"), Book->Purse(), Used, Before));
			ADITruck* Her = UDIShedSubsystem::LastStood(this);
			const UDITeardownComponent* TD = Her ? Her->FindComponentByClass<UDITeardownComponent>() : nullptr;
			const UDIFixComponent* Fix = Her ? Her->FindComponentByClass<UDIFixComponent>() : nullptr;
			if (!TD || !Fix || TD->Age < 0.7f || Fix->Condition == TEXT("healthy"))
				return Fail(TEXT("contract:second-hand"), FString::Printf(TEXT("she came at age %.2f (wanted over 0.7), found '%s' (wanted one of the yard's faults)"), TD ? TD->Age : -1.f, Fix ? *Fix->Condition : TEXT("no fix component")));
			Pass(FString::Printf(TEXT("contract:second-hand %d of %d: %s"), Used, Full, *Told));
		}
		// Saved and loaded the same.
		DeadIronContracts::Book Copy(Book->GetTuning());
		std::string Bad;
		const std::string Text = Book->Save();
		if (!Copy.Load(Text, &Bad) || Copy.Save() != Text || Copy.Purse() != Book->Purse()) return Fail(TEXT("contract:saved"), UTF8_TO_TCHAR(Bad.c_str()));
		Pass(TEXT("contract:saved"));
		PurseAtEnd = Book->Purse();
		Next();
		return;
	}
	case 6: // What every machine sees is written; then the guest checks its own.
	{
		const ADIContractState* S = ADIContractState::Find(this);
		if (!S || S->Purse != PurseAtEnd) return;
		if (StageAge < 3.0) return;
		Phase = 9;
		Stage = 9;
		StageAge = 0.0;
		Pass(TEXT("contract:host-done"));
		return;
	}
	default:
		if (StageAge > 12.0) Quit();
		return;
	}
}

void ADIContractTest::TickGuest()
{
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (!Me || !Con) return;
	if (Phase == 1 && !bGuestAsked)
	{
		// (Once the card has reached this machine.)
		const FDIContractView* V = Con->Find(Card);
		if (!V) return;
		UDINoticeboardHands* H = Me->FindComponentByClass<UDINoticeboardHands>();
		if (!H) return Fail(TEXT("contract:guest-asked"), TEXT("no hands for the noticeboard on the guest"));
		bGuestAsked = true;
		H->TakeContract(Card);
		Pass(TEXT("contract:guest-asked"));
	}
	if (Phase == 9 && !bGuestChecked)
	{
		const ADIContractState* S = ADIContractState::Find(this);
		const FDIContractView* V = Con->Find(Card);
		// (Given a few seconds to arrive.)
		const bool bSees = S && V && V->Stage == uint8(DeadIronContracts::Stage::Done) && V->Paid >= ConTestPay && S->Purse == PurseAtEnd && PurseAtEnd > 0;
		if (!bSees)
		{
			if (Age > 600.0) Fail(TEXT("contract:guest-saw-pay"), TEXT("the guest never saw the card done and the purse as the host has it"));
			return;
		}
		bGuestChecked = true;
		Pass(TEXT("contract:guest-saw-pay"));
		if (S->LastLine.IsEmpty()) return Fail(TEXT("contract:guest-banner"), TEXT("no paid line reached the guest"));
		Pass(TEXT("contract:guest-banner"));
		const UDINoticeboardHands* H = Me->FindComponentByClass<UDINoticeboardHands>();
		if (!H || !H->LastSaid().Contains(TEXT("Taken"))) return Fail(TEXT("contract:guest-told"), TEXT("the guest wasn't told its card was taken"));
		Pass(TEXT("contract:guest-told"));
		// What the team discovered is the guest's too (Docs/Discovery.md): the Scout and the surveyed Ranger in
		// its own book, on its own shelf and board; a Colossus nobody has found, not.
		if (Con->Level().bBooksNeedDiscovery)
		{
			if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this)) Shop->KeepBookToKnown();
			bool bRanger = false, bColossus = false;
			for (const std::pair<std::string, std::string>& K : UDIShopSubsystem::Catalogue().ShownKinds())
			{
				bRanger |= K.first == "ranger";
				bColossus |= K.first == "colossus";
			}
			if (!Con->Known(TEXT("scout")) || !Con->Known(TEXT("ranger")) || Con->Known(TEXT("colossus")) || !bRanger || bColossus)
				return Fail(TEXT("contract:guest-discovery"), FString::Printf(TEXT("the guest knows the Scout %d, the Ranger %d (book %d), the Colossus %d (book %d)"),
					int32(Con->Known(TEXT("scout"))), int32(Con->Known(TEXT("ranger"))), int32(bRanger), int32(Con->Known(TEXT("colossus"))), int32(bColossus)));
			Pass(TEXT("contract:guest-discovery"));
		}
		Pass(TEXT("contract:guest-done"));
		StageAge = 0.0;
		Stage = 99;
	}
	if (Stage == 99 && StageAge > 4.0) Quit();
}
