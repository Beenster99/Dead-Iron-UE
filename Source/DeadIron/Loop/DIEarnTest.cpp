#include "Loop/DIEarnTest.h"

#include "Contracts/DIContractState.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Loop/DIEarnSubsystem.h"
#include "Loop/DITruckLoop.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"

namespace DIEarnTestDetail
{
const TCHAR* TestTag = TEXT("earn");
constexpr double MostSeconds = 300.0;
constexpr double GuestWaitSeconds = 120.0;
constexpr double StepMost = 30.0;
const FName FactKey(TEXT("earnTest"));

FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }
} // namespace DIEarnTestDetail
using namespace DIEarnTestDetail;

ADIEarnTest::ADIEarnTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIEarnTest::StartIfAsked(UWorld* World)
{
	if (!World) return;
	FString Value;
	const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("DIEarnTest")) || FParse::Value(FCommandLine::Get(), TEXT("-DIEarnTest="), Value);
	if (!bAsked) return;
	for (TActorIterator<ADIEarnTest> It(World); It; ++It) return;
	const EMode M = Value.Equals(TEXT("guest"), ESearchCase::IgnoreCase) ? EMode::Guest : (Value.Equals(TEXT("host"), ESearchCase::IgnoreCase) ? EMode::Host : EMode::Solo);
	if ((M == EMode::Guest) != (World->GetNetMode() == NM_Client)) return;
	ADIEarnTest* T = World->SpawnActor<ADIEarnTest>();
	if (!T) return;
	T->Mode = M;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: earn %s"), M == EMode::Guest ? TEXT("guest") : (M == EMode::Host ? TEXT("host") : TEXT("solo")));
}

void ADIEarnTest::Pass(const FString& Step_) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *Step_); }

void ADIEarnTest::Fail(const FString& Step_, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *Step_, *Why);
	Quit();
}

void ADIEarnTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIEarnTest::Next()
{
	++Step;
	StepAge = 0.0;
}

void ADIEarnTest::Tick(float DeltaSeconds)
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

bool ADIEarnTest::Order(FName Kind, TWeakObjectPtr<ADITruck>& Out)
{
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Shed || !PC || !PC->GetPawn()) return false;
	FString Said;
	if (!Shed->HostOrderIn(Kind, PC->GetPawn(), Said, TEXT("rough")) && !UDIShedSubsystem::HostOrder(this, Kind, PC->GetPawn(), &Said))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] earn test: no %s stood: %s"), *Kind.ToString(), *Said);
		return false;
	}
	Out = UDIShedSubsystem::LastStood(this);
	return Out.IsValid();
}

int32 ADIEarnTest::PostJob(const FString& Title, const TArray<FString>& Needs, int32 Pay)
{
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	if (!Con || !Ranger.IsValid()) return 0;
	DeadIronContracts::Offer O;
	O.Type = "towHome";
	O.Title = U8(Title);
	O.Brief = "The earn check's own job.";
	O.Pay = Pay;
	O.Tier = 1;
	// (At the Ranger, so the team's truck that did it is found there.)
	const FVector At = Ranger->GetActorLocation();
	O.X = At.X / 100.0;
	O.Z = At.Y / 100.0;
	for (const FString& N : Needs) O.Needs.push_back(U8(N));
	DeadIronContracts::Goal G;
	G.Kind = "custom";
	G.Arg = U8(FactKey.ToString());
	O.Goals.push_back(G);
	O.Seed = "earn-test:" + U8(Title);
	return Con->HostPost(O, true);
}

void ADIEarnTest::HostSteps()
{
	UWorld* W = GetWorld();
	// (Hosting: the guest in first, so it sees every step.)
	if (Mode == EMode::Host && Step == 0 && W->GetGameState() && W->GetGameState()->PlayerArray.Num() < 2 && StepAge < 60.0) return;
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	UDIEarnSubsystem* Earn = UDIEarnSubsystem::Get(this);
	DeadIronContracts::Book* Book = Con ? Con->HostBook() : nullptr;
	APlayerController* PC = W->GetFirstPlayerController();
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	if (!Con || !Earn || !Book || !Me) return;
	const TWeakObjectPtr<ADIEarnTest> Self(this);
	auto Caps = [](const TWeakObjectPtr<ADITruck>& T) { const UDITruckLoop* L = UDITruckLoop::Of(T.Get()); return L ? L->GetCapabilities() : DeadIronLoop::Capabilities(); };
	FString Why;
	switch (Step)
	{
	case 0:
		Con->SetCustomFacts(FactKey, [Self](const DeadIronContracts::Contract& C, const DeadIronContracts::Goal&) { return Self.IsValid() && Self->Finished.Contains(C.Id); });
		if (!Order(TEXT("scout"), Scout)) return Fail(TEXT("fleet"), TEXT("no Scout stood at the shed"));
		Next();
		return;
	case 1:
		if (Caps(Scout).WinchKg <= 0 || Earn->Fleet().size() < 1)
		{
			if (StepAge > StepMost) Fail(TEXT("fleet"), TEXT("the Scout never joined the fleet with its list"));
			return;
		}
		Pass(TEXT("fleet"));
		// (A winch job's place is the Ranger's; until it comes, the Scout's.)
		Ranger = Scout;
		Card = PostJob(TEXT("Deep pull out"), {FString(TEXT("winch:6000"))}, 200);
		Ranger = nullptr;
		if (!Card) return Fail(TEXT("refused"), TEXT("the job wasn't posted"));
		Next();
		return;
	case 2:
	{
		if (Con->HostTake(Card, Me, &Why)) return Fail(TEXT("refused"), TEXT("taken with only the Scout's 2 t winch"));
		const FDIContractView* V = Con->Find(Card);
		const FString Miss = V ? Earn->Missing(V->Needs) : FString();
		if (!Why.Contains(TEXT("winch")) || !V || V->NeedsLine.IsEmpty() || Miss.IsEmpty())
			return Fail(TEXT("refused"), FString::Printf(TEXT("refused \"%s\"; the card says \"%s\", missing \"%s\""), *Why, V ? *V->NeedsLine : TEXT("(no card)"), *Miss));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn test: %s / %s"), *Why, *V->NeedsLine);
		Pass(TEXT("refused"));
		if (!Order(TEXT("ranger"), Ranger)) return Fail(TEXT("opens"), TEXT("no Ranger stood at the shed"));
		Next();
		return;
	}
	case 3:
		if (Caps(Ranger).WinchKg < 6000)
		{
			if (StepAge > StepMost) Fail(TEXT("opens"), TEXT("the Ranger's list never came (or its winch is under 6 t)"));
			return;
		}
		if (!Con->HostTake(Card, Me, &Why)) return Fail(TEXT("opens"), TEXT("a Ranger in the fleet and still refused: ") + Why);
		Pass(TEXT("opens"));
		{
			UDITeardownComponent* Td = Ranger->FindComponentByClass<UDITeardownComponent>();
			ADILoosePart* Off = nullptr;
			const FString Err = Td ? Td->HostStrip(TEXT("winch"), false, Off) : FString(TEXT("no teardown"));
			if (!Err.IsEmpty()) return Fail(TEXT("kitoff"), TEXT("its winch wouldn't come off: ") + Err);
			if (Off) Off->Destroy();
		}
		Next();
		return;
	case 4:
	{
		if (Caps(Ranger).WinchKg > 0)
		{
			if (StepAge > StepMost) Fail(TEXT("kitoff"), TEXT("its winch off, it still has one"));
			return;
		}
		const int32 Second = PostJob(TEXT("Another deep pull out"), {FString(TEXT("winch:6000"))}, 200);
		if (Con->HostTake(Second, Me, &Why)) return Fail(TEXT("kitoff"), TEXT("a winch job taken with the Ranger's winch off"));
		Book->Withdraw(Second, Con->Now());
		UDITeardownComponent* Td = Ranger->FindComponentByClass<UDITeardownComponent>();
		const FString Err = Td ? Td->HostPutOn(TEXT("winch")) : FString(TEXT("no teardown"));
		if (!Err.IsEmpty()) return Fail(TEXT("kitoff"), TEXT("its winch wouldn't go back on: ") + Err);
		Next();
		return;
	}
	case 5:
		if (Caps(Ranger).WinchKg < 6000)
		{
			if (StepAge > StepMost) Fail(TEXT("kitoff"), TEXT("its winch back on, it isn't counted"));
			return;
		}
		Pass(TEXT("kitoff"));
		// The first job done with the Ranger as bought.
		Purse0 = Con->Purse();
		Rep0 = Con->Reputation();
		Finished.Add(Card);
		Next();
		return;
	case 6:
	{
		const DeadIronContracts::Contract* C = Book->Find(Card);
		if (!C || C->At != DeadIronContracts::Stage::Done)
		{
			if (StepAge > StepMost) Fail(TEXT("nobonus"), TEXT("the job was never paid"));
			return;
		}
		if (C->Bonus != 0 || !S(C->WorkedWith).Contains(TEXT("Ranger")) || Con->Purse() - Purse0 != C->Paid)
			return Fail(TEXT("nobonus"), FString::Printf(TEXT("paid %d + %d with \"%s\" (purse up %d)"), C->Paid, C->Bonus, *S(C->WorkedWith), Con->Purse() - Purse0));
		RepPlain = Con->Reputation() - Rep0;
		Pass(TEXT("nobonus"));
		// The Ranger made the yard's own restoration: recovered from a barn, every place of it worked.
		UDITruckLoop* L = UDITruckLoop::Of(Ranger.Get());
		const UDITeardownComponent* Td = Ranger->FindComponentByClass<UDITeardownComponent>();
		if (!L || !Td || !Td->Reg()) return Fail(TEXT("bonus"), TEXT("no history or register on the Ranger"));
		DeadIronLoop::History& H = L->HostHistory();
		H.Origin = DeadIronLoop::EOrigin::Wreck;
		H.Condition = "wreck";
		H.Lie = "barn";
		for (const DeadIronWorkshop::Place& P : Td->Reg()->Places) H.Worked(P.Id);
		L->HostPublish();
		if (!L->OwnRestoration()) return Fail(TEXT("bonus"), TEXT("worked all over, a recovered Ranger isn't the yard's own restoration: ") + L->HistoryWords());
		Card = PostJob(TEXT("A pull out for the restored Ranger"), {FString(TEXT("winch:6000"))}, 200);
		if (!Con->HostTake(Card, Me, &Why)) return Fail(TEXT("bonus"), TEXT("not taken: ") + Why);
		Purse0 = Con->Purse();
		Rep0 = Con->Reputation();
		Finished.Add(Card);
		Next();
		return;
	}
	case 7:
	{
		const DeadIronContracts::Contract* C = Book->Find(Card);
		if (!C || C->At != DeadIronContracts::Stage::Done)
		{
			if (StepAge > StepMost) Fail(TEXT("bonus"), TEXT("the job was never paid"));
			return;
		}
		if (C->Bonus <= 0 || Con->Purse() - Purse0 != C->Paid + C->Bonus || Con->Reputation() - Rep0 <= RepPlain || !S(C->WorkedWith).Contains(TEXT("barn")))
			return Fail(TEXT("bonus"), FString::Printf(TEXT("paid %d + %d with \"%s\", purse up %d, reputation up %d (%d without)"), C->Paid, C->Bonus, *S(C->WorkedWith),
				Con->Purse() - Purse0, Con->Reputation() - Rep0, RepPlain));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn test: %d + %d bonus, done with %s"), C->Paid, C->Bonus, *S(C->WorkedWith));
		Pass(TEXT("bonus"));
		// Standing work: the farm's cover offered and taken.
		Card = Earn->HostOfferNow(TEXT("farmCover"));
		if (!Card) return Fail(TEXT("agree"), TEXT("the farm's standing work wasn't posted"));
		if (!Con->HostTake(Card, Me, &Why)) return Fail(TEXT("agree"), TEXT("not taken: ") + Why);
		Next();
		return;
	}
	case 8:
	{
		const DeadIronLoop::Standing& St = Earn->GetStanding();
		const DeadIronLoop::Arrangement* A = St.All().empty() ? nullptr : &St.All().back();
		if (!A)
		{
			if (StepAge > StepMost) Fail(TEXT("agree"), TEXT("taken, but nothing agreed"));
			return;
		}
		const DeadIronContracts::Contract* C = Book->Find(Card);
		if (A->Truck != U8(Ranger->GetName()) || !C || C->At != DeadIronContracts::Stage::Done || C->Paid != 0)
			return Fail(TEXT("agree"), FString::Printf(TEXT("held by %s (the restored Ranger is %s); its card %s"), *S(A->Truck), *Ranger->GetName(), C ? *S(DeadIronContracts::Name(C->At)) : TEXT("gone")));
		Arrangement = A->Id;
		Holder = Ranger;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn test: %s"), *S(St.HoldWords(*A)));
		Pass(TEXT("agree"));
		// (Its first run is minutes of play off: the clock moved on.)
		Book->Advance(St.Tune.FirstOfferMinutes * 60.0 + 900.0);
		Next();
		return;
	}
	case 9:
	{
		const DeadIronLoop::Arrangement* A = Earn->GetStanding().Find(Arrangement);
		const DeadIronContracts::Contract* C = A && A->Run ? Book->Find(A->Run) : nullptr;
		if (!C)
		{
			if (StepAge > 60.0) Fail(TEXT("run"), TEXT("its run never came round (the director never dealt it)"));
			return;
		}
		if (C->What.Standing != DeadIronLoop::Standing::RunKey(Arrangement) || C->What.Title.rfind("Standing work", 0) != 0)
			return Fail(TEXT("run"), FString::Printf(TEXT("the run's card reads \"%s\" (%s)"), *S(C->What.Title), *S(C->What.Standing)));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn test: run posted: %s: %s"), *S(C->What.Title), *S(C->What.Brief));
		Pass(TEXT("run"));
		Next();
		return;
	}
	case 10:
	{
		// What a sale says, then the sale.
		UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
		FString Said;
		if (!Shed || Shed->HostSellTruck(Holder.Get(), Me, false, Said) <= 0) return Fail(TEXT("sale"), TEXT("no offer for the Ranger: ") + Said);
		if (!Said.Contains(TEXT("Glen farm"))) return Fail(TEXT("sale"), TEXT("the offer doesn't say what selling it would lose: ") + Said);
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] earn test: the offer: %s"), *Said);
		// (Kept until the guest has read the bonus, which it reads off the book's card, not the truck.)
		TArray<uint8> Bytes;
		Earn->SaveTo(Bytes);
		const std::string Before = Earn->GetStanding().Save();
		Earn->LoadFrom(Bytes);
		if (Earn->GetStanding().Save() != Before) return Fail(TEXT("save"), TEXT("read back as:\n") + S(Earn->GetStanding().Save()) + TEXT("\nsaved as:\n") + S(Before));
		if (Shed->HostSellTruck(Holder.Get(), Me, true, Said) <= 0) return Fail(TEXT("sale"), TEXT("not sold: ") + Said);
		const DeadIronLoop::Arrangement* A = Earn->GetStanding().Find(Arrangement);
		if (!A || !A->bEnded) return Fail(TEXT("sale"), TEXT("sold, and its standing work goes on"));
		Pass(TEXT("sale"));
		Pass(TEXT("save"));
		// For the guest: a card nobody's truck can do.
		Ranger = Scout;
		PostJob(TEXT("Tracks wanted"), {FString(TEXT("tracks"))}, 300);
		Next();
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

void ADIEarnTest::GuestWatch()
{
	const ADIContractState* St = ADIContractState::Find(this);
	const UDIEarnSubsystem* Earn = UDIEarnSubsystem::Get(this);
	if (!St || !Earn) return;
	if (!bSeenNeeds)
	{
		const FDIContractView* Tracks = St->Contracts.FindByPredicate([](const FDIContractView& V) { return V.Needs.Contains(TEXT("tracks")); });
		if (!Tracks)
		{
			if (Age > MostSeconds - 30.0) Fail(TEXT("seeneeds"), TEXT("never saw the host's card that needs tracks"));
			return;
		}
		const FString Miss = Earn->Missing(Tracks->Needs);
		const FString Winch = Earn->Missing({FString(TEXT("winch:6000"))});
		// (The Ranger was sold: the Scout's 2 t winch is all the team has now.)
		if (Miss != TEXT("needs tracks") || Winch.IsEmpty())
			return Fail(TEXT("seeneeds"), FString::Printf(TEXT("the friend reads \"%s\" for tracks and \"%s\" for a 6 t winch"), *Miss, *Winch));
		bSeenNeeds = true;
		Pass(TEXT("seeneeds"));
		StepAge = 0.0;
	}
	const FDIContractView* Bonus = St->Contracts.FindByPredicate([](const FDIContractView& V) { return V.Bonus > 0; });
	if (!Bonus)
	{
		if (StepAge > StepMost) Fail(TEXT("seebonus"), TEXT("no job with the bonus on the friend's board"));
		return;
	}
	if (!Bonus->WorkedWith.Contains(TEXT("Ranger"))) return Fail(TEXT("seebonus"), TEXT("the bonus job says it was done with ") + Bonus->WorkedWith);
	Pass(TEXT("seebonus"));
	Quit();
}
