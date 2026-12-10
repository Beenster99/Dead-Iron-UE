#include "Loop/DICommissionTest.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Loop/DICommissionHands.h"
#include "Loop/DICommissionSheet.h"
#include "Loop/DICommissionSubsystem.h"
#include "Loop/DILoopSubsystem.h"
#include "Loop/DITruckLoop.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DITeardownComponent.h"

namespace DICommissionTestDetail
{
const TCHAR* TestTag = TEXT("commission");
constexpr double MostSeconds = 420.0;
constexpr double GuestWaitSeconds = 120.0;
constexpr double StepMost = 30.0;
// Hosting: how long the host waits for the guest's click before handing over itself (and failing the step).
constexpr double GuestClickMost = 45.0;

FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }

using DeadIronLoop::BriefItem;
using DeadIronLoop::Commission;
using DeadIronLoop::ECustomer;
using DeadIronLoop::EHandover;
using EStep = DeadIronLoop::Commission::EStep;

std::vector<BriefItem> Yours() { return {BriefItem{"yours", "", true}}; }
} // namespace DICommissionTestDetail
using namespace DICommissionTestDetail;

FString ADICommissionTest::RoleNow;

ADICommissionTest::ADICommissionTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

const FString& ADICommissionTest::Role() { return RoleNow; }

void ADICommissionTest::StartIfAsked(UWorld* World)
{
	if (!World) return;
	FString Value;
	const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("DICommissionTest")) || FParse::Value(FCommandLine::Get(), TEXT("-DICommissionTest="), Value);
	if (!bAsked) return;
	const EMode M = Value.Equals(TEXT("guest"), ESearchCase::IgnoreCase) ? EMode::Guest : (Value.Equals(TEXT("host"), ESearchCase::IgnoreCase) ? EMode::Host : EMode::Solo);
	// (Set before the world's first deal is due, whichever world this is.)
	RoleNow = M == EMode::Guest ? TEXT("guest") : (M == EMode::Host ? TEXT("host") : TEXT("solo"));
	for (TActorIterator<ADICommissionTest> It(World); It; ++It) return;
	if ((M == EMode::Guest) != (World->GetNetMode() == NM_Client)) return;
	ADICommissionTest* T = World->SpawnActor<ADICommissionTest>();
	if (!T) return;
	T->Mode = M;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: commission %s"), *RoleNow);
}

void ADICommissionTest::Pass(const FString& Step_) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *Step_); }

void ADICommissionTest::Fail(const FString& Step_, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *Step_, *Why);
	Quit();
}

void ADICommissionTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADICommissionTest::Next()
{
	++Step;
	StepAge = 0.0;
}

void ADICommissionTest::Tick(float DeltaSeconds)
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

APawn* ADICommissionTest::Me() const
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	return PC ? PC->GetPawn() : nullptr;
}

ADITruck* ADICommissionTest::Order(FName Kind, FString& Why)
{
	UDIShedSubsystem* Shed = UDIShedSubsystem::Get(this);
	APawn* P = Me();
	if (!Shed || !P)
	{
		Why = TEXT("no shed or no player yet");
		return nullptr;
	}
	if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(this))
		if (Con->Purse() < 20000) Con->HostMaxPurse();
	FString Said;
	if (!Shed->HostOrderIn(Kind, P, Said, TEXT("rough")) && !UDIShedSubsystem::HostOrder(this, Kind, P, &Said))
	{
		Why = Said;
		return nullptr;
	}
	return UDIShedSubsystem::LastStood(this);
}

void ADICommissionTest::StandBy(ADITruck* T)
{
	if (!T) return;
	const FVector At = T->GetActorLocation() + T->GetActorRightVector() * 350.0 + FVector(0, 0, 120.0);
	for (TActorIterator<ADICharacter> It(GetWorld()); It; ++It)
		if (It->GetController() && FVector::Dist(It->GetActorLocation(), At) > 400.0) It->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
}

void ADICommissionTest::PutHandIn(ADITruck* T)
{
	UDITruckLoop* L = UDITruckLoop::Of(T);
	UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	if (!L || !R) return;
	DeadIronLoop::History& H = L->HostHistory();
	// (Not a dealer's: a truck stood off the board as new counts as bought rough for this.)
	if (H.Condition == "new") H.Condition = "rough";
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (!P.Upgrade.empty() || P.bLeftOff || P.bAddon) continue;
		DeadIronLoop::PlaceRecord& Rec = H.Places[P.Id];
		Rec.Fate = DeadIronLoop::EFate::Reused;
		Rec.bWorked = true;
	}
	L->HostPublish();
}

void ADICommissionTest::HostSteps()
{
	UWorld* W = GetWorld();
	// (Hosting: the guest in first, so it sees every step.)
	if (Mode == EMode::Host && Step == 0 && W->GetGameState() && W->GetGameState()->PlayerArray.Num() < 2 && StepAge < 60.0) return;
	UDICommissionSubsystem* Cs = UDICommissionSubsystem::Get(this);
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	DeadIronContracts::Book* Book = Con ? Con->HostBook() : nullptr;
	const Commission* C = Cs && Contract ? Cs->FindByContract(Contract) : nullptr;
	const DeadIronContracts::Contract* K = Book && Contract ? Book->Find(Contract) : nullptr;
	ADITruck* T = Truck.Get();
	UDICommissionSheet* Sh = UDICommissionSheet::Of(T);
	switch (Step)
	{
	case 0:
	{
		if (!Cs || !Book || !Me()) return;
		FString Why;
		Truck = Order(TEXT("scout"), Why);
		if (!Truck.IsValid()) return Fail(TEXT("dealt"), TEXT("no Scout stood: ") + Why);
		Next();
		return;
	}
	case 1:
	{
		// (Settled where it stood: that is the customer's place.)
		if (StepAge < 3.0) return;
		const FVector At = T->GetActorLocation();
		Contract = Cs->HostDealFor(ECustomer::Working, TEXT("scout"), EHandover::Deliver, Yours(), &At);
		C = Contract ? Cs->FindByContract(Contract) : nullptr;
		K = Contract ? Book->Find(Contract) : nullptr;
		if (!C || !K) return Fail(TEXT("dealt"), TEXT("the commission wasn't posted"));
		if (K->At != DeadIronContracts::Stage::Offered || !K->What.bNeverLost) return Fail(TEXT("dealt"), TEXT("its card isn't on offer and never lost"));
		if (!S(K->What.Brief).Contains(TEXT("done up"))) return Fail(TEXT("dealt"), TEXT("its brief doesn't ask for one done up: ") + S(K->What.Brief));
		Base = K->What.Pay;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commission test: %s / %s"), *S(K->What.Title), *S(K->What.Brief));
		Pass(TEXT("dealt"));
		FString Why;
		if (!Con->HostTake(Contract, Me(), &Why)) return Fail(TEXT("take"), TEXT("couldn't take it: ") + Why);
		Next();
		return;
	}
	case 2:
		if (C->Step != EStep::Taken)
		{
			if (StepAge > StepMost) Fail(TEXT("take"), TEXT("the commission never heard it was taken"));
			return;
		}
		Pass(TEXT("take"));
		Next();
		return;
	case 3:
		if (!Sh || Sh->Contract() != Contract || !Sh->IsDrawn())
		{
			if (StepAge > StepMost) Fail(TEXT("sheet"), TEXT("the Scout has no job sheet drawn"));
			return;
		}
		if (!Sh->Lines().Contains(TEXT("[ ]"))) return Fail(TEXT("sheet"), TEXT("its line is already ticked:\n") + Sh->Lines());
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commission test: the sheet: %s\n%s"), *Sh->Title(), *Sh->Lines());
		Pass(TEXT("sheet"));
		StandBy(T);
		Next();
		return;
	case 4:
		StandBy(T);
		if (C->Told.empty())
		{
			if (StepAge > StepMost) Fail(TEXT("short"), TEXT("nobody was told what is short"));
			return;
		}
		if (!S(C->Told).Contains(TEXT("got it")) && !S(C->Told).Contains(TEXT("dealer"))) return Fail(TEXT("short"), TEXT("told the wrong thing: ") + S(C->Told));
		if (Sh && Sh->Ready()) return Fail(TEXT("short"), TEXT("the sheet says ready though it is short"));
		{
			// A click now is refused, and says why.
			FString Said;
			if (Cs->HostHandOver(T, Me(), Said)) return Fail(TEXT("short"), TEXT("handed over short"));
			if (!Said.Contains(TEXT("got it")) && !Said.Contains(TEXT("dealer"))) return Fail(TEXT("short"), TEXT("a click said: ") + Said);
		}
		Pass(TEXT("short"));
		PutHandIn(T);
		Pass(TEXT("fix"));
		Next();
		return;
	case 5:
		StandBy(T);
		if (!Sh || !Sh->Ready())
		{
			if (StepAge > StepMost) Fail(TEXT("ready"), TEXT("the sheet never said ready: ") + (Sh ? Sh->Lines() : FString(TEXT("(none)"))));
			return;
		}
		if (Sh->Lines().Contains(TEXT("[ ]"))) return Fail(TEXT("ready"), TEXT("ready with a line not ticked:\n") + Sh->Lines());
		Price = Sh->Price();
		if (Price != Base) return Fail(TEXT("ready"), FString::Printf(TEXT("ready at %d, its card says %d"), Price, Base));
		Pass(TEXT("ready"));
		Next();
		return;
	case 6:
		// Hosting, the guest's click hands it over; alone, the host's.
		if (C->Step != EStep::Accepted)
		{
			if (Mode == EMode::Host && StepAge < GuestClickMost) return;
			if (Mode == EMode::Host) return Fail(TEXT("handed"), TEXT("the guest's click never handed it over"));
			FString Said;
			if (!Cs->HostHandOver(T, Me(), Said)) return Fail(TEXT("handed"), TEXT("a click said: ") + Said);
		}
		if (T->ActorHasTag(ADITruck::OwnedTag) || !T->ActorHasTag(UDICommissionSubsystem::CustomerTag)) return Fail(TEXT("handed"), TEXT("handed over, it is still the team's"));
		Pass(TEXT("handed"));
		Next();
		return;
	case 7:
		if (!K || K->At == DeadIronContracts::Stage::Taken)
		{
			if (StepAge > StepMost) Fail(TEXT("paid"), TEXT("the card was never paid"));
			return;
		}
		if (K->At != DeadIronContracts::Stage::Done || K->Paid != Price) return Fail(TEXT("paid"), FString::Printf(TEXT("%s, paid %d of %d"), *S(DeadIronContracts::Name(K->At)), K->Paid, Price));
		Pass(TEXT("paid"));
		// (Its truck gone, so the next stands in its spot.)
		T->Destroy();
		Next();
		return;
	case 8:
	{
		// Late: a second Scout, its clock run well past.
		if (StepAge < 1.0) return;
		FString Why;
		Truck = Order(TEXT("scout"), Why);
		if (!Truck.IsValid()) return Fail(TEXT("late"), TEXT("no second Scout stood: ") + Why);
		Next();
		return;
	}
	case 9:
	{
		if (StepAge < 3.0) return;
		PutHandIn(T);
		const FVector At = T->GetActorLocation();
		Contract = Cs->HostDealFor(ECustomer::Working, TEXT("scout"), EHandover::Deliver, Yours(), &At);
		K = Contract ? Book->Find(Contract) : nullptr;
		FString Why;
		if (!K || !Con->HostTake(Contract, Me(), &Why)) return Fail(TEXT("late"), TEXT("the second commission wasn't posted or taken: ") + Why);
		if (K->What.WorkSeconds <= 0) return Fail(TEXT("late"), TEXT("it has no clock"));
		Base = K->What.Pay;
		Book->Advance(K->What.WorkSeconds * 1.5);
		StandBy(T);
		Next();
		return;
	}
	case 10:
		StandBy(T);
		if (K && K->At == DeadIronContracts::Stage::Lost) return Fail(TEXT("late"), TEXT("lost for being late"));
		if (!Sh || !Sh->Ready())
		{
			if (StepAge > StepMost) Fail(TEXT("late"), TEXT("the late one's sheet never said ready"));
			return;
		}
		{
			FString Said;
			if (!Cs->HostHandOver(T, Me(), Said)) return Fail(TEXT("late"), TEXT("a click said: ") + Said);
		}
		Next();
		return;
	case 11:
	{
		if (!K || K->At == DeadIronContracts::Stage::Taken)
		{
			if (StepAge > StepMost) Fail(TEXT("late"), TEXT("the late card was never paid"));
			return;
		}
		const double Floor = UDICommissionSubsystem::Tune().Of(ECustomer::Working).LateFloor;
		if (K->At == DeadIronContracts::Stage::Lost || K->Paid >= Base || K->Paid < FMath::FloorToInt(Base * Floor) - 1)
			return Fail(TEXT("late"), FString::Printf(TEXT("%s, paid %d of %d (floor %.0f%%)"), *S(DeadIronContracts::Name(K->At)), K->Paid, Base, Floor * 100.0));
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commission test: late, paid %d of %d"), K->Paid, Base);
		Pass(TEXT("late"));
		T->Destroy();
		Next();
		return;
	}
	case 12:
	{
		// Collected: a collector's Ranger, their own Lomond Carrier.
		if (StepAge < 1.0) return;
		FString Why;
		Truck = Order(TEXT("ranger"), Why);
		if (!Truck.IsValid()) return Fail(TEXT("collect"), TEXT("no Ranger stood: ") + Why);
		UDICommissionSubsystem::ComeAfter = 5.f;
		Next();
		return;
	}
	case 13:
	{
		if (StepAge < 3.0) return;
		PutHandIn(T);
		Contract = Cs->HostDealFor(ECustomer::Collector, TEXT("ranger"), EHandover::Collect, Yours());
		C = Contract ? Cs->FindByContract(Contract) : nullptr;
		K = Contract ? Book->Find(Contract) : nullptr;
		FString Why;
		if (!C || !K || C->Rig != "carrier") return Fail(TEXT("collect"), TEXT("the collected commission wasn't posted with a Carrier"));
		if (!Con->HostTake(Contract, Me(), &Why)) return Fail(TEXT("collect"), TEXT("couldn't take it: ") + Why);
		Next();
		return;
	}
	case 14:
		if (C->Step != EStep::Arrived)
		{
			if (StepAge > StepMost * 2) Fail(TEXT("collect"), FString::Printf(TEXT("the customer never came (%s)"), *S(DeadIronLoop::StepWord(C->Step))));
			return;
		}
		if (!Cs->RigOf(Contract)) return Fail(TEXT("collect"), TEXT("arrived with no lorry"));
		RigFrom = Cs->RigOf(Contract)->GetActorLocation();
		Cs->HostTestLoaded(Contract);
		Next();
		return;
	case 15:
		if (C->Step != EStep::Accepted || !Cs->RigDriving(Contract))
		{
			if (StepAge > StepMost) Fail(TEXT("collect"), TEXT("loaded, it was never taken"));
			return;
		}
		if (K->At == DeadIronContracts::Stage::Taken) return;
		if (K->At != DeadIronContracts::Stage::Done || K->Paid <= 0) return Fail(TEXT("collect"), FString::Printf(TEXT("%s, paid %d"), *S(DeadIronContracts::Name(K->At)), K->Paid));
		Next();
		return;
	case 16:
	{
		ADITruck* Rig = Cs->RigOf(Contract);
		if (Rig && FVector::Dist2D(Rig->GetActorLocation(), RigFrom) < 300.0)
		{
			if (StepAge > StepMost) Fail(TEXT("collect"), TEXT("the Carrier never drove off"));
			return;
		}
		Pass(TEXT("collect"));
		Next();
		return;
	}
	case 17:
	{
		SavedText = Cs->SaveText();
		if (!Cs->LoadText(SavedText)) return Fail(TEXT("save"), TEXT("its own save didn't read"));
		if (Cs->SaveText() != SavedText) return Fail(TEXT("save"), TEXT("read back as:\n") + Cs->SaveText() + TEXT("\nsaved as:\n") + SavedText);
		Pass(TEXT("save"));
		Next();
		return;
	}
	default:
	{
		const AGameStateBase* GS = W->GetGameState();
		if (Mode == EMode::Host && GS && GS->PlayerArray.Num() > 1 && StepAge < GuestWaitSeconds) return;
		Quit();
		return;
	}
	}
}

void ADICommissionTest::GuestWatch()
{
	UWorld* W = GetWorld();
	if (!bGuestSaw)
	{
		for (TActorIterator<ADITruck> It(W); It; ++It)
			if (const UDICommissionSheet* Sh = UDICommissionSheet::Of(*It); Sh && Sh->Contract() != 0 && Sh->IsDrawn() && Sh->Title().Contains(TEXT("Scout")))
			{
				Truck = *It;
				bGuestSaw = true;
				Pass(TEXT("seesheet"));
				UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] commission test (guest): the sheet: %s\n%s"), *Sh->Title(), *Sh->Lines());
				StepAge = 0.0;
				break;
			}
		if (!bGuestSaw && Age > MostSeconds - 60.0) Fail(TEXT("seesheet"), TEXT("never saw a Scout with a job sheet"));
		return;
	}
	ADITruck* T = Truck.Get();
	const UDICommissionSheet* Sh = UDICommissionSheet::Of(T);
	if (!bGuestAsked)
	{
		if (!Sh || !Sh->Ready())
		{
			if (StepAge > 120.0) Fail(TEXT("handover"), TEXT("the sheet never said ready here"));
			return;
		}
		APawn* P = Me();
		UDICommissionHands* H = P ? P->FindComponentByClass<UDICommissionHands>() : nullptr;
		if (!H) return Fail(TEXT("handover"), TEXT("no hands to hand it over with"));
		H->ServerHandOver(T);
		bGuestAsked = true;
		StepAge = 0.0;
		return;
	}
	// Handed over: the host takes the sheet off.
	if (T && Sh && Sh->Contract() != 0)
	{
		if (StepAge > StepMost) Fail(TEXT("handover"), TEXT("clicked, the sheet stayed on"));
		return;
	}
	Pass(TEXT("handover"));
	Quit();
}
