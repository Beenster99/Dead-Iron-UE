#include "Diagnosis/DIDiagnosisTest.h"

#include "Components/CapsuleComponent.h"
#include "DeadIron.h"
#include "Diagnosis/DIClipboard.h"
#include "Diagnosis/DIDiagnosisBoardView.h"
#include "Diagnosis/DIDiagnosisHands.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Diagnosis/SDIDiagnosisPanel.h"
#include "Engine/World.h"
#include "Fix/DIFixComponent.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Game/DIPlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "Shed/DIShedSubsystem.h"
#include "Vehicle/DITruck.h"

#include <set>

using namespace DeadIronDiagnosis;

namespace DIDiagnosisTestDetail
{
// What a flat-battery Ranger gives at each test (the board never sees her faults: the test answers as a
// player who did each test would). Any other check: what a sound truck gives.
const char* TestFlatAnswer(const std::string& Check)
{
	if (Check == "volts-rest") return "low";
	if (Check == "volts-crank") return "collapses";
	if (Check == "crank") return "slow";
	if (Check == "starter-damp") return "dry";
	if (Check == "smoke-crank") return "none";
	return nullptr;
}
FString TestUtf(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
std::string TestU8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
const double TestStepTimeout = 60.0, TestJoinTimeout = 300.0;
} // namespace DIDiagnosisTestDetail
using namespace DIDiagnosisTestDetail;

ADIDiagnosisTest::ADIDiagnosisTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIDiagnosisTest::StartIfAsked(UWorld* World)
{
	if (!World || World->IsPlayInEditor()) return;
	FString R;
	if (!FParse::Value(FCommandLine::Get(), TEXT("DIDiagnosisTest="), R)) return;
	const ENetMode Mode = World->GetNetMode();
	if (R == TEXT("host") && Mode == NM_Client) return;
	if (R == TEXT("guest") && Mode != NM_Client) return;
	for (TActorIterator<ADIDiagnosisTest> It(World); It; ++It) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIDiagnosisTest* T = World->SpawnActor<ADIDiagnosisTest>(ADIDiagnosisTest::StaticClass(), FTransform::Identity, P);
	if (!T) return;
	T->Role = R;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: diagnosis %s on %s"), *R, *World->GetMapName());
}

ADICharacter* ADIDiagnosisTest::Me() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIDiagnosisHands* ADIDiagnosisTest::Hands() const
{
	ADICharacter* C = Me();
	return C ? C->FindComponentByClass<UDIDiagnosisHands>() : nullptr;
}

ADICharacter* ADIDiagnosisTest::Other() const
{
	for (TActorIterator<ADICharacter> It(GetWorld()); It; ++It)
		if (*It != Me()) return *It;
	return nullptr;
}

void ADIDiagnosisTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS diag:%s"), *S); }

void ADIDiagnosisTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED diag:%s: %s"), *S, *Why);
	Quit();
}

void ADIDiagnosisTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS diag:%s-done"), *Role); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIDiagnosisTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADIDiagnosisTest::StandAtBoard(ADICharacter* C, float Across)
{
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	const ADIDiagnosisBoardView* V = nullptr;
	if (D)
		for (const TWeakObjectPtr<AActor>& B : D->Boards())
			if (B.IsValid() && !V) V = ADIDiagnosisBoardView::Of(B.Get());
	if (!C || !V) return;
	const float Half = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	const FVector At = V->Foot() + V->Facing() * 170.f + V->Across() * Across + FVector(0, 0, Half + 2.f);
	const FRotator Face = (-V->Facing()).Rotation();
	C->SetActorLocationAndRotation(At, FRotator(0.f, Face.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Ctl = C->GetController()) Ctl->SetControlRotation(FRotator(-10.f, Face.Yaw, 0.f));
}

bool ADIDiagnosisTest::AnswerIfMine(bool bEven)
{
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	UDIDiagnosisHands* H = Hands();
	const ADITruck* T = D ? D->TruckInBay(2) : nullptr;
	const BoardCard* Card = D ? D->CardOf(T) : nullptr;
	if (!Card || Card->K.Symptom.empty()) return false;
	const int32 N = int32(Card->K.Answers.size());
	if ((N % 2 == 0) != bEven || AnsweredAt == N) return false;
	const CardView View = Evaluate(UDIDiagnosisSubsystem::Charts(), Card->K, UDIDiagnosisSubsystem::VehicleOf(T));
	if (View.State != ECardState::Asking || !View.Next) return false;
	const char* A = TestFlatAnswer(View.Next->Id);
	const std::string Ans = A ? std::string(A) : (View.Next->Ok() ? View.Next->Ok()->Id : std::string());
	AnsweredAt = N;
	H->Send(TestUtf(Command({"answer", Card->Truck, View.Next->Id, Ans})));
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] diagnosis test: %s answers '%s' = %s"), *Role, *TestUtf(View.Next->Ask), *TestUtf(Ans));
	return true;
}

void ADIDiagnosisTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Role == TEXT("guest")) GuestTick();
	else HostTick();
}

void ADIDiagnosisTest::HostTick()
{
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	ADICharacter* C = Me();
	UDIDiagnosisHands* H = Hands();
	if (!D || !C || !H) return;
	const double Timeout = Step == 2 ? TestJoinTimeout : TestStepTimeout;
	if (StepAge > Timeout)
	{
		Fail(FString::Printf(TEXT("step%d"), Step), TEXT("timed out"));
		return;
	}
	ADITruck* T = D->TruckInBay(2);
	const BoardCard* Card = D->CardOf(T);
	switch (Step)
	{
	case 0:   // the board, its writing, the charts, the clipboard on its hook
	{
		const AActor* B = D->Boards().Num() > 0 ? D->Boards()[0].Get() : nullptr;
		const ADIDiagnosisBoardView* V = B ? ADIDiagnosisBoardView::Of(B) : nullptr;
		const ADIClipboard* Clip = Cast<ADIClipboard>(D->Clipboard());
		if (!V || !Clip || StepAge < 3.0) return;
		if (UDIDiagnosisSubsystem::Charts().Symptoms.empty()) return Fail(TEXT("board"), TEXT("no charts read from Data/Diagnosis"));
		if (!V->Written().Contains(TEXT("FAULT FINDING"))) return Fail(TEXT("board"), TEXT("nothing written on the board"));
		if (!Clip->OnHook()) return Fail(TEXT("board"), TEXT("the clipboard isn't on its hook"));
		Pass(TEXT("board"));
		Next();
		return;
	}
	case 1:   // a Ranger in bay 2
		if (!T && StepAge > 2.0 && !bOrdered)
		{
			bOrdered = true;
			FString Why;
			UDIShedSubsystem::HostOrder(this, TEXT("ranger"), C, &Why);
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] diagnosis test: ordered a Ranger for the truck bay %s"), *Why);
		}
		if (!T) return;
		Truck = T;
		Pass(TEXT("truck"));
		Next();
		return;
	case 2:   // the guest
	{
		const AGameStateBase* GS = GetWorld()->GetGameState();
		ADICharacter* G = Other();
		if (!GS || GS->PlayerArray.Num() < 2 || !G || !G->FindComponentByClass<UDIDiagnosisHands>()) return;
		StandAtBoard(C, -60.f);
		StandAtBoard(G, 60.f);
		Pass(TEXT("joined"));
		Next();
		return;
	}
	case 3:   // the panel opens and closes
		if (StepAge < 1.0) return;
		if (ADIPlayerController* PC = Cast<ADIPlayerController>(C->GetController()))
		{
			if (StepAge < 1.5)
			{
				H->Open();
				return;
			}
			if (!PC->IsMenuUp()) return Fail(TEXT("panel"), TEXT("the board's panel didn't open"));
			PC->ClosePanel();
		}
		Pass(TEXT("panel"));
		H->Send(TEXT("bay\t2"));
		H->Send(TestUtf(Command({"symptom", TestU8(D->KeyOf(T)), "ranger", "flat-batteries"})));
		Next();
		return;
	case 4:   // the card is up
		if (D->Board().Bay != 2 || !Card || Card->K.Symptom != "flat-batteries") return;
		Pass(TEXT("card"));
		Next();
		return;
	case 5:   // turn about until it's found
	{
		if (AnswerIfMine(true) && AnsweredAt == 0) Pass(TEXT("host-answered"));
		if (!Card) return;
		const CardView View = Evaluate(UDIDiagnosisSubsystem::Charts(), Card->K, UDIDiagnosisSubsystem::VehicleOf(T));
		if (View.State == ECardState::Nothing || View.State == ECardState::Several) return Fail(TEXT("found"), TEXT("the card ran out of suspects without finding the batteries"));
		if (View.State != ECardState::Found) return;
		if (!View.Found || View.Found->Fault != "flatBatteries") return Fail(TEXT("found"), TEXT("the card blames ") + (View.Found ? TestUtf(View.Found->Fault) : FString(TEXT("nothing"))));
		std::set<std::string> Who;
		for (const Given& G : Card->K.Answers) Who.insert(G.Who);
		if (Who.size() < 2) return Fail(TEXT("found"), TEXT("only one player answered"));
		const ADIDiagnosisBoardView* V = D->Boards().Num() > 0 ? ADIDiagnosisBoardView::Of(D->Boards()[0].Get()) : nullptr;
		// (The board writes it up: two seconds from when the card was first seen found, not from the step's start,
		// which the turn-taking has long passed; the view redraws on the tick after the board changes.)
		if (FoundAt < 0.0) FoundAt = Age;
		if (Age - FoundAt < 2.0) return;
		if (!V || !V->Written().Contains(TEXT("FOUND"))) return Fail(TEXT("found"), TEXT("the board doesn't say so: ") + (V ? V->Written().Replace(TEXT("\n"), TEXT(" | ")) : FString()));
		Pass(TEXT("found"));
		H->Send(TestUtf(Command({"fixed", Card->Truck, "flatBatteries"})));
		Next();
		return;
	}
	case 6:   // the casebook
		if (D->Board().Casebook.empty()) return;
		if (D->Board().Casebook.back().Fault != "flatBatteries" || !Card || !Card->K.Answers.empty() || Card->K.Round != 1)
			return Fail(TEXT("casebook"), TEXT("the casebook or the card is wrong after 'fixed it'"));
		Pass(TEXT("casebook"));
		{
			const FString Before = D->HostSaveText();
			D->HostLoad(Before);
			if (D->HostSaveText() != Before) return Fail(TEXT("saved"), TEXT("the save didn't give the same board back"));
			Pass(TEXT("saved"));
		}
		Next();
		return;
	case 7:   // the clipboard, out to the Ranger
	{
		ADIClipboard* Clip = Cast<ADIClipboard>(D->Clipboard());
		UDIKitComponent* K = UDIKitComponent::Of(C);
		if (!Clip || !K || !Truck.IsValid()) return Fail(TEXT("field"), TEXT("no clipboard or no Ranger"));
		if (StepAge < 1.0) return;
		if (StepAge < 1.5)
		{
			K->HostTake(Clip);
			FVector Mid, Half;
			Truck->GetActorBounds(true, Mid, Half);
			const float CH = C->GetCapsuleComponent() ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
			const FVector Side = Truck->GetActorRightVector();
			C->SetActorLocation(FVector(Mid.X, Mid.Y, Mid.Z - Half.Z + CH + 5.f) + Side * 260.f, false, nullptr, ETeleportType::TeleportPhysics);
			return;
		}
		if (!H->HoldsClipboard()) return Fail(TEXT("field"), TEXT("the clipboard didn't come into the hands"));
		if (StepAge < 2.5)
		{
			H->Send(TestUtf(Command({"symptom", TestU8(D->KeyOf(Truck.Get())), "ranger", "wont-start"})));
			StepAge = 2.5;
			return;
		}
		if (!Card || Card->K.Symptom != "wont-start") return;
		Pass(TEXT("field"));
		Next();
		return;
	}
	case 8:   // back on its hook
	{
		ADIClipboard* Clip = Cast<ADIClipboard>(D->Clipboard());
		UDIKitComponent* K = UDIKitComponent::Of(C);
		if (!Clip || !K) return Fail(TEXT("clipboard-back"), TEXT("no clipboard"));
		if (StepAge < 1.0) return;
		if (StepAge < 1.5)
		{
			StandAtBoard(C, 0.f);
			FTransform Hook;
			if (D->Boards().Num() > 0 && ADIClipboard::HookOn(D->Boards()[0].Get(), Hook))
			{
				Hook.SetLocation(Hook.GetLocation() + FVector(0, 0, 20.f));
				K->HostLayCarried(Hook);
			}
			return;
		}
		if (!Clip->OnHook()) return Fail(TEXT("clipboard-back"), TEXT("put down by the hook, it didn't hang on it"));
		Pass(TEXT("clipboard-back"));
		Next();
		return;
	}
	case 9:   // D2: her batteries really flat now, and a new card for her
	{
		UDIFixComponent* F = Truck.IsValid() ? Truck->FindComponentByClass<UDIFixComponent>() : nullptr;
		if (!F) return Fail(TEXT("tests-wrote"), TEXT("the Ranger has no fixing"));
		if (StepAge < 1.0) return;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] diagnosis test: the Ranger %s"), *F->HostDeal(TEXT("batteries")));
		H->Send(TestUtf(Command({"symptom", TestU8(D->KeyOf(Truck.Get())), "ranger", "flat-batteries"})));
		Next();
		return;
	}
	case 10:   // D2: the tests done on her, nothing typed: the meter on her terminals, a hand on her starter, a crank
	{
		if (!Truck.IsValid() || !Card || Card->K.Symptom != "flat-batteries") return;
		const FString Name = C->GetPlayerState() ? C->GetPlayerState()->GetPlayerName() : FString(TEXT("host"));
		FDITruckControls& W = Truck->TestControls();
		// (The meter stays on her terminals all the while, as a player holding it would.)
		D->HostLookedAt(Truck.Get(), TEXT("terminals"), Name);
		if (StepAge < 1.0) return;
		if (StepAge < 1.5)
		{
			D->HostLookedAt(Truck.Get(), TEXT("starter"), Name);
			W.bMaster = true;
			W.bStop = false;
			W.bHandbrake = true;
			W.Gear = 0;
			W.bStarter = true;
			return;
		}
		if (StepAge < 7.5) return;
		W.bStarter = false;
		const CardView View = Evaluate(UDIDiagnosisSubsystem::Charts(), Card->K, UDIDiagnosisSubsystem::VehicleOf(Truck.Get()));
		if (View.State != ECardState::Found)
		{
			if (StepAge < 20.0) return;
			return Fail(TEXT("found-by-tests"), FString::Printf(TEXT("the tests wrote %d answers and the card still asks"), int32(Card->K.Answers.size())));
		}
		for (const Given& G : Card->K.Answers)
			if (!G.bByTest) return Fail(TEXT("tests-wrote"), TEXT("an answer on the card wasn't written by a test: ") + TestUtf(G.Check));
		if (Card->K.Answers.empty()) return Fail(TEXT("tests-wrote"), TEXT("no answers"));
		Pass(TEXT("tests-wrote"));
		if (!View.Found || View.Found->Fault != "flatBatteries") return Fail(TEXT("found-by-tests"), TEXT("the card blames ") + (View.Found ? TestUtf(View.Found->Fault) : FString(TEXT("nothing"))));
		Pass(TEXT("found-by-tests"));
		// (D6) A "find what's wrong" job on her would be done now: the card found a fault she really has.
		if (!D->HostDiagnosed(Truck.Get())) return Fail(TEXT("diagnosed"), TEXT("the contract's goal doesn't hold for a right diagnosis"));
		Pass(TEXT("diagnosed"));
		W.bMaster = false;
		Next();
		return;
	}
	default:
		// (Stays while the guest is here, so its last checks see the host's board.)
		if (Other() == nullptr || StepAge > 60.0) Quit();
		return;
	}
}

void ADIDiagnosisTest::GuestTick()
{
	UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	ADICharacter* C = Me();
	UDIDiagnosisHands* H = Hands();
	if (Age > TestJoinTimeout + 240.0) return Fail(TEXT("guest"), FString::Printf(TEXT("stuck at step %d"), Step));
	if (!D || !C || !H) return;
	const ADITruck* T = D->TruckInBay(2);
	const BoardCard* Card = D->CardOf(T);
	switch (Step)
	{
	case 0:
	{
		const AActor* B = D->Boards().Num() > 0 ? D->Boards()[0].Get() : nullptr;
		const ADIDiagnosisBoardView* V = B ? ADIDiagnosisBoardView::Of(B) : nullptr;
		if (D->Revision() == 0 || !V || !V->Written().Contains(TEXT("FAULT FINDING"))) return;
		Pass(TEXT("have-board"));
		Next();
		return;
	}
	case 1:
	{
		if (AnswerIfMine(false) && !bGuestAnswered)
		{
			bGuestAnswered = true;
			Pass(TEXT("guest-answered"));
		}
		if (!Card) return;
		const CardView View = Evaluate(UDIDiagnosisSubsystem::Charts(), Card->K, UDIDiagnosisSubsystem::VehicleOf(T));
		if (AnsweredAt < 0 || View.State != ECardState::Found) return;
		std::set<std::string> Who;
		for (const Given& G : Card->K.Answers) Who.insert(G.Who);
		if (!View.Found || View.Found->Fault != "flatBatteries" || Who.size() < 2) return Fail(TEXT("guest-sees-found"), TEXT("the guest's card is different"));
		H->Open();
		Next();
		return;
	}
	case 2:
	{
		ADIPlayerController* PC = Cast<ADIPlayerController>(C->GetController());
		if (StepAge < 1.0) return;
		if (PC && !PC->IsMenuUp()) return Fail(TEXT("guest-sees-found"), TEXT("the panel didn't open on the guest"));
		if (PC) PC->ClosePanel();
		Pass(TEXT("guest-sees-found"));
		Next();
		return;
	}
	default:
		if (StepAge > 5.0) Quit();
		return;
	}
}
