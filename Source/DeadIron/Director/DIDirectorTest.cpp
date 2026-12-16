#include "Director/DIDirectorTest.h"

#include "Components/SceneComponent.h"
#include "Contracts/DIContractState.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Director/DIDirectorSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Net/UnrealNetwork.h"
#include "Radio/DIRadioHands.h"
#include "Radio/DIRadioState.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Radio/CallIn.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DITeardownComponent.h"
#include "Wreck/DIWreckSubsystem.h"
#include "Wreck/DIWreckLog.h"
#include "Recovery/DIRecoverySubsystem.h"

namespace DIDirectorTestDetail
{
constexpr double DirStageTimeout = 120.0;

DeadIronRadio::Wedge WedgeOf(const FDIContractView& V)
{
	DeadIronRadio::Wedge W;
	W.FromX = V.WedgeFromX;
	W.FromZ = V.WedgeFromZ;
	W.BearingMin = V.BearingMin;
	W.BearingMax = V.BearingMax;
	W.DistMin = V.DistMin;
	W.DistMax = V.DistMax;
	return W;
}

bool HasClue(const ADIRadioState* S, int32 Deal, int32 Clue)
{
	if (!S) return false;
	TArray<const FDIRadioCall*> Calls;
	S->CallsAbout(Deal, Calls);
	for (const FDIRadioCall* C : Calls)
		if (C && C->Clue == Clue) return true;
	return false;
}

// Despatch's own call to a cab about a deal (Source::Chance), heard.
bool HasDespatchCall(const ADIRadioState* S, int32 Deal)
{
	if (!S) return false;
	TArray<const FDIRadioCall*> Calls;
	S->CallsAbout(Deal, Calls);
	for (const FDIRadioCall* C : Calls)
		if (C && C->Clue == 0 && C->bDespatch && C->Text.Contains(TEXT("Despatch"))) return true;
	return false;
}

bool HasMark(const ADIRadioState* S, float X, float Z)
{
	if (!S) return false;
	for (const FDIPencilMark& M : S->Marks())
		if (FMath::Abs(M.X - X) < 5.f && FMath::Abs(M.Z - Z) < 5.f) return true;
	return false;
}

// A pace off from a truck, on the ground, standing (Unreal, cm).
FVector BesideHer(const UDIDirectorSubsystem* D, const ADITruck* T, double Metres)
{
	const DeadIronDirector::Point P = UDIDirectorSubsystem::ToSim(T->GetActorLocation());
	return D->GroundAt(P.X + Metres, P.Z) + FVector(0.f, 0.f, 120.f);
}
} // namespace DIDirectorTestDetail
using namespace DIDirectorTestDetail;

ADIDirectorTest::ADIDirectorTest()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIDirectorTest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIDirectorTest, Phase);
	DOREPLIFETIME(ADIDirectorTest, Deal);
	DOREPLIFETIME(ADIDirectorTest, ChanceDeal);
	DOREPLIFETIME(ADIDirectorTest, MarkX);
	DOREPLIFETIME(ADIDirectorTest, MarkZ);
}

void ADIDirectorTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIDirectorTest::Fail(const FString& S, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *S, *Why);
	bFailed = true;
	Quit();
}

void ADIDirectorTest::Quit()
{
	UWorld* W = GetWorld();
	UKismetSystemLibrary::QuitGame(this, W ? W->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIDirectorTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	StageAge += DeltaSeconds;
	if (bFailed) return;
	if (HasAuthority()) TickHost();
	else if (UDIDirectorSubsystem::TestRole() == TEXT("guest")) TickGuest();
}

void ADIDirectorTest::TickHost()
{
	UWorld* W = GetWorld();
	UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this);
	UDIContractSubsystem* Con = UDIContractSubsystem::Get(this);
	const ADIRadioState* S = ADIRadioState::Find(this);
	if (!D || !Con) return Fail(TEXT("director:setup"), TEXT("no director or contract subsystem on the host"));
	APlayerController* MyPC = W->GetFirstPlayerController();
	APawn* Me = MyPC ? MyPC->GetPawn() : nullptr;
	if (StageAge > DirStageTimeout && Stage < 19) return Fail(FString::Printf(TEXT("director:stage-%d"), Stage), TEXT("nothing happened for two minutes"));

	switch (Stage)
	{
	case 0: // The guest is in, with a body and a CB, and the paper map is printed.
	{
		if (Age > 400.0) return Fail(TEXT("director:joined"), TEXT("no guest, or no paper map, after 6 minutes"));
		StageAge = 0.0;
		APlayerController* GuestPC = nullptr;
		for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
			if (It->IsValid() && It->Get() != MyPC && It->Get()->GetPawn()) GuestPC = It->Get();
		if (!Me || !GuestPC || !D->IsReady() || !S || !UDIRadioHands::Of(GuestPC) || !UDIRadioHands::Of(MyPC)) return;
		Guest = GuestPC->GetPawn();
		Pass(TEXT("director:joined"));
		if (!D->SheetTexture()) return Fail(TEXT("director:paper-map"), TEXT("the paper map wasn't printed"));
		FVector Set;
		if (!D->SetAt(Set)) return Fail(TEXT("director:paper-map"), TEXT("no CB set by the shed's noticeboard"));
		if (D->GetDirector().Pool().empty()) return Fail(TEXT("director:paper-map"), TEXT("no places found on the estate to deal work to"));
		Pass(TEXT("director:paper-map"));
		Next();
		return;
	}
	case 1: // A CB call-in: dealt, stood, posted with a wedge round her, and heard.
	{
		if (Deal == 0)
		{
			const int32 N = D->HostDealNow(DeadIronDirector::Source::CB, TEXT("jumpStart"));
			if (N > 0) Deal = N;
			return;
		}
		const FDIContractView* V = Con->Find(D->ContractOf(Deal));
		if (!V || !S->Job(Deal) || !HasClue(S, Deal, 0)) return;
		const ADITruck* T = D->TruckOf(Deal);
		if (!T) return Fail(TEXT("director:cb-dealt"), TEXT("her truck wasn't stood"));
		if (!V->bHasWedge || V->Source != uint8(DeadIronContracts::Source::CB)) return Fail(TEXT("director:cb-dealt"), TEXT("the card has no wedge, or isn't a CB job"));
		const DeadIronDirector::Point Her = UDIDirectorSubsystem::ToSim(T->GetActorLocation());
		if (!DeadIronRadio::InWedge(WedgeOf(*V), Her.X, Her.Z))
			return Fail(TEXT("director:cb-dealt"), FString::Printf(TEXT("she is at %.0f, %.0f, outside her own wedge"), Her.X, Her.Z));
		if (S->Job(Deal)->bPlaceKnown) return Fail(TEXT("director:cb-dealt"), TEXT("her place is on everyone's map before she's found"));
		// The sets themselves: the shed's on its shelf, and one hung under her dash.
		FString NoSets;
		if (!D->HasSets(T, NoSets))
		{
			// (Her set is hung on every machine on the director's round; give it a few rounds before failing.)
			if (SetsSince < 0.0) SetsSince = Age;
			if (Age - SetsSince < 10.0) return;
			return Fail(TEXT("director:cb-sets"), NoSets);
		}
		Pass(TEXT("director:cb-sets"));
		FirstPay = V->Pay;
		FirstArea = float(DeadIronRadio::Area(WedgeOf(*V)));
		Pass(TEXT("director:cb-dealt"));
		FVector Set;
		D->SetAt(Set);
		if (Guest.IsValid()) Guest->TeleportTo(Set + FVector(0.f, 0.f, 40.f), Guest->GetActorRotation(), false, true);
		Phase = 1;
		Next();
		return;
	}
	case 2: // The guest called back: a narrower wedge, still round her, and a little less pay.
	{
		const FDIRadioJob* J = S->Job(Deal);
		const FDIContractView* V = Con->Find(D->ContractOf(Deal));
		if (!J || !V || J->CallBacks < 1) return;
		const ADITruck* T = D->TruckOf(Deal);
		const DeadIronDirector::Point Her = T ? UDIDirectorSubsystem::ToSim(T->GetActorLocation()) : DeadIronDirector::Point{0, 0};
		const float Area = float(DeadIronRadio::Area(WedgeOf(*V)));
		// (The card is written as the call back is heard; a few seconds' grace in case the two reach here apart.)
		if (BackSince < 0.0) BackSince = Age;
		if (Area >= FirstArea && Age - BackSince < 5.0) return;
		if (Area >= FirstArea) return Fail(TEXT("director:called-back"), FString::Printf(TEXT("the wedge went from %.0f to %.0f square metres"), FirstArea, Area));
		if (!T || !DeadIronRadio::InWedge(WedgeOf(*V), Her.X, Her.Z)) return Fail(TEXT("director:called-back"), TEXT("the narrower wedge misses her"));
		if (V->Pay >= FirstPay || V->Pay <= 0) return Fail(TEXT("director:called-back"), FString::Printf(TEXT("the pay went from %d to %d"), FirstPay, V->Pay));
		Pass(TEXT("director:called-back"));
		Phase = 2;
		Next();
		return;
	}
	case 3: // The guest took it over the air; the host walks out to her.
	{
		const FDIContractView* V = Con->Find(D->ContractOf(Deal));
		if (!V) return Fail(TEXT("director:guest-took"), TEXT("the card went"));
		if (V->Stage != uint8(DeadIronContracts::Stage::Taken)) return;
		const FString GuestName = Guest.IsValid() && Guest->GetPlayerState() ? Guest->GetPlayerState()->GetPlayerName() : FString();
		if (V->TakenBy != GuestName) return Fail(TEXT("director:guest-took"), FString::Printf(TEXT("taken by '%s', not the guest '%s'"), *V->TakenBy, *GuestName));
		Pass(TEXT("director:guest-took"));
		const ADITruck* T = D->TruckOf(Deal);
		if (!T || !Me) return Fail(TEXT("director:found"), TEXT("her truck or the host went"));
		Me->TeleportTo(BesideHer(D, T, 20.0), Me->GetActorRotation(), false, true);
		Next();
		return;
	}
	case 4: // Found: her place goes on everyone's map.
	{
		const FDIRadioJob* J = S->Job(Deal);
		if (!J || !J->bPlaceKnown) return;
		Pass(TEXT("director:found"));
		MarkX = J->X + 30.f;
		MarkZ = J->Z - 30.f;
		Phase = 3;
		Next();
		return;
	}
	case 5: // The guest's pencil mark is on the host's map.
	{
		if (!HasMark(S, MarkX, MarkZ)) return;
		Pass(TEXT("director:pencil"));
		Next();
		return;
	}
	case 6: // Despatch's call to a cab (the person, 2026-12-15: no more trucks come upon by the way): posted at
	        // once over the CB, with a wedge from where the team is and the place kept off the map, in her words.
	{
		if (ChanceDeal == 0)
		{
			const int32 N = D->HostDealNow(DeadIronDirector::Source::Chance, FString());
			if (N > 0) ChanceDeal = N;
			else if (StageAge > 30.0) return Fail(TEXT("director:cab-call"), TEXT("no call to a cab could be dealt"));
			return;
		}
		if (D->ContractOf(ChanceDeal) == 0) return;
		const FDIContractView* V = Con->Find(D->ContractOf(ChanceDeal));
		if (!V) return;
		if (V->Source != uint8(DeadIronContracts::Source::Chance) || !V->bHasWedge) return Fail(TEXT("director:cab-call"), TEXT("the card isn't Despatch's call, or has no wedge"));
		const FDIRadioJob* J = S ? S->Job(ChanceDeal) : nullptr;
		if (!J || J->bPlaceKnown) return Fail(TEXT("director:cab-call"), TEXT("the job isn't on the radio, or its place is given away"));
		if (!HasDespatchCall(S, ChanceDeal)) return;
		Pass(TEXT("director:cab-call"));
		FString Why;
		if (!D->HostSaveRoundTrip(Why)) return Fail(TEXT("director:saved"), Why);
		Pass(TEXT("director:saved"));
		Next();
		return;
	}
	case 7: // A rumoured wreck (Docs/Wreck.md): dealt with a lie, done to it, surveyed until the range is known, found.
	{
		UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this);
		if (!Wr) return Fail(TEXT("director:wreck-dealt"), TEXT("no wreck subsystem"));
		if (WreckDeal == 0)
		{
			WreckDeal = D->HostDealNow(DeadIronDirector::Source::CB, TEXT("rumouredWreck"));
			if (WreckDeal == 0 && StageAge > 30.0) return Fail(TEXT("director:wreck-dealt"), TEXT("no rumoured wreck could be dealt"));
			return;
		}
		ADITruck* T = D->TruckOf(WreckDeal);
		const DeadIronDirector::Deal* Dl = D->GetDirector().Find(WreckDeal);
		if (!T || !Dl || !Wr->HostIsDone(T) || D->ContractOf(WreckDeal) == 0) return;
		const UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>();
		const FDIContractView* V = Con->Find(D->ContractOf(WreckDeal));
		if (Dl->Lie.empty() || !Td || Td->Age < 0.95f) return Fail(TEXT("director:wreck-dealt"), TEXT("the wreck has no lie, or isn't old"));
		// (Its card is the contract state's copy, written on the contracts' next step (every 0.5 s), so it can
		// lag the deal by a step: build 30 failed here on the very tick the wreck was done. Waited for a while.)
		if (!V)
		{
			if (WreckCardWait <= 0.0) WreckCardWait = Age;
			if (Age - WreckCardWait < 5.0) return;
			return Fail(TEXT("director:wreck-dealt"), FString::Printf(TEXT("no card for its contract %d after 5 s"), D->ContractOf(WreckDeal)));
		}
		if (!V->Title.Contains(TEXT("Bearing "))) return Fail(TEXT("director:wreck-dealt"), FString::Printf(TEXT("its card doesn't give a bearing: %s"), V ? *V->Title : TEXT("(no card)")));
		const FString Lie(UTF8_TO_TCHAR(Dl->Lie.c_str()));
		if (Lie == TEXT("barn") && !Wr->BarnOf(WreckDeal)) return Fail(TEXT("director:wreck-lie"), TEXT("no shed stood over a wreck in a barn (is SM_context_farm_lean_to imported?)"));
		if (Lie == TEXT("buried") && T->SimState() && T->SimState()->Wheels.size() > 0 && T->SimState()->Wheels[0].Sink < 0.3)
			return Fail(TEXT("director:wreck-lie"), TEXT("a buried wreck isn't sunk"));
		if (Lie == TEXT("sections") && Td->GoneCount() == 0) return Fail(TEXT("director:wreck-lie"), TEXT("a wreck in sections has nothing off it"));
		Pass(FString::Printf(TEXT("director:wreck-lie (%s)"), *Lie));
		Pass(TEXT("director:wreck-dealt"));
		// Surveyed part by part: the range narrows, and once enough is known it says what to do and the goal is met.
		int32 Spread = MAX_int32;
		FString Said;
		for (const FName P : Wr->HostSurveyParts(T))
		{
			if (!Wr->HostSurvey(Me, T, P, Said, true)) return Fail(TEXT("director:survey"), Said);
			const DeadIronSurvey::Summary Sm = Wr->HostSummary(T);
			if (Sm.Total.High - Sm.Total.Low > Spread || Sm.Total.Low > Sm.Total.High) return Fail(TEXT("director:survey"), TEXT("the wreck's range didn't narrow"));
			Spread = Sm.Total.High - Sm.Total.Low;
			if (Sm.bAdvice) break;
		}
		if (!Wr->HostSurveyed(T) || !Said.Contains(TEXT("pounds"))) return Fail(TEXT("director:survey"), FString::Printf(TEXT("not surveyed after every part: %s"), *Said));
		Pass(TEXT("director:survey"));
		// A wreck surveyed is its kind discovered: its section in the parts book, its manual on the shelf and
		// its chart on the board (new vehicles plan N0b, Docs/Discovery.md).
		if (!Con->Discovered(T->Kind))
			return Fail(TEXT("director:survey-discovers"), FString::Printf(TEXT("the %s surveyed, but its kind isn't discovered"), *T->Kind.ToString()));
		Pass(TEXT("director:survey-discovers"));
		// A fallen tree across it (put one there if its lie didn't): it holds the wreck, takes a hook as a tree
		// does, and a winch's pull drags it off.
		if (!Wr->LogOn(T) && !Wr->HostDropLog(T, WreckDeal, 7u)) return Fail(TEXT("director:fallen-tree"), TEXT("no tree could be put across it (is /Game/Map/Trees/SM_Tree_ash_0_bare imported?)"));
		{
			const ADIWreckLog* Lg = Wr->LogOn(T);
			UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
			if (!Lg || !Rec || !Rec->Anchors().IsValidIndex(Lg->Anchor) || !Wr->HostPinned(T)) return Fail(TEXT("director:fallen-tree"), TEXT("the tree doesn't hold the wreck, or takes no hook"));
			const FVector Was = Rec->Anchors()[Lg->Anchor].At;
			if (FVector::Dist2D(Was, T->GetActorLocation()) > 800.0) return Fail(TEXT("director:fallen-tree"), TEXT("its hook isn't by the wreck"));
			const FVector From = Was + (Was - T->GetActorLocation()).GetSafeNormal2D() * 2500.0;
			Wr->HostPullLog(T, From.X / 100.0, From.Y / 100.0, 5000.0, 1.0);
			if (!Wr->HostPinned(T) || FVector::Dist2D(Rec->Anchors()[Lg->Anchor].At, Was) > 1.0) return Fail(TEXT("director:fallen-tree"), TEXT("a pull short of its drag moved it"));
			for (int32 I = 0; I < 60 * 120 && Wr->HostPinned(T); I++) Wr->HostPullLog(T, From.X / 100.0, From.Y / 100.0, 40000.0, 1.0 / 60.0);
			if (Wr->HostPinned(T)) return Fail(TEXT("director:fallen-tree"), TEXT("two minutes of winching didn't drag it off"));
			if (FVector::Dist2D(Rec->Anchors()[Lg->Anchor].At, Was) < 100.0) return Fail(TEXT("director:fallen-tree"), TEXT("its hook didn't move with it"));
			Pass(TEXT("director:fallen-tree"));
		}
		FString Why;
		if (!Con->HostTake(D->ContractOf(WreckDeal), Me, &Why)) return Fail(TEXT("director:wreck-found"), Why);
		if (Me) Me->TeleportTo(BesideHer(D, T, 3.0), Me->GetActorRotation(), false, true);
		Next();
		return;
	}
	case 8: // Walked up to it: found, and with its survey done the contract is.
	{
		const FDIContractView* V = Con->Find(D->ContractOf(WreckDeal));
		if (!V || V->Stage != uint8(DeadIronContracts::Stage::Done))
		{
			if (StageAge > 60.0) return Fail(TEXT("director:wreck-found"), TEXT("walked up to it with its survey done, but the contract isn't"));
			return;
		}
		Pass(TEXT("director:wreck-found"));
		Next();
		return;
	}
	case 9: // What every machine sees is written; then the guest checks its own.
	{
		const FDIRadioJob* J = S->Job(ChanceDeal);
		if (!J || !J->bTaken || StageAge < 3.0) return;
		Phase = 9;
		Stage = 19;
		StageAge = 0.0;
		Pass(TEXT("director:host-done"));
		return;
	}
	default:
		if (StageAge > 15.0) Quit();
		return;
	}
}

void ADIDirectorTest::TickGuest()
{
	UWorld* W = GetWorld();
	APlayerController* PC = W->GetFirstPlayerController();
	UDIRadioHands* H = UDIRadioHands::Of(PC);
	const ADIRadioState* S = ADIRadioState::Find(this);
	if (!PC || !H || !S || Deal == 0) return;
	if (Age > 900.0 && GuestDone < 4) return Fail(FString::Printf(TEXT("director:guest-step-%d"), GuestDone + 1), TEXT("the host's check never got there"));
	if (Phase >= 1 && GuestDone == 0)
	{
		// (Once the call and the guest's move to the shed have reached this machine.)
		if (!S->Job(Deal) || !HasClue(S, Deal, 0) || !H->AtSet()) return;
		Pass(TEXT("director:guest-heard"));
		H->CallBack(Deal);
		GuestDone = 1;
		StageAge = 0.0;
		return;
	}
	if (Phase >= 2 && GuestDone == 1)
	{
		if (!HasClue(S, Deal, 1) || !H->LastSaid().Contains(TEXT("pay"))) return;
		Pass(TEXT("director:guest-heard-back"));
		H->Take(Deal);
		GuestDone = 2;
		return;
	}
	if (Phase >= 3 && GuestDone == 2)
	{
		const FDIRadioJob* J = S->Job(Deal);
		if (!J || !J->bTaken || !J->bPlaceKnown) return;
		if (!H->LastSaid().Contains(TEXT("way"))) return Fail(TEXT("director:guest-saw-found"), FString::Printf(TEXT("taking it over the air said: %s"), *H->LastSaid()));
		Pass(TEXT("director:guest-saw-found"));
		H->Pencil(MarkX, MarkZ);
		GuestDone = 3;
		return;
	}
	if (Phase == 9 && GuestDone == 3)
	{
		const FDIRadioJob* J = S->Job(ChanceDeal);
		if (!J || !HasMark(S, MarkX, MarkZ) || !HasDespatchCall(S, ChanceDeal)) return;
		if (J->Source != uint8(DeadIronDirector::Source::Chance) || J->bPlaceKnown) return Fail(TEXT("director:guest-done"), TEXT("Despatch's call to a cab reached the guest wrong"));
		Pass(TEXT("director:guest-done"));
		GuestDone = 4;
		StageAge = 0.0;
	}
	if (GuestDone == 4 && StageAge > 4.0) Quit();
}
