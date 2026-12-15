#include "Fix/DIMachineTest.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIMachineHands.h"
#include "Fix/DIMachineLook.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Repair/DIRepairSound.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Fix/MachineRules.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"

namespace DIMachineTestDetail
{
namespace M = DeadIronFix::Machine;
const TCHAR* TestTag = TEXT("machines");
constexpr double MostSeconds = 360.0;
const TCHAR* LayerSounds[] = {TEXT("sprocket_clack_0"), TEXT("sprocket_clack_1"), TEXT("coupling_clunk_0"), TEXT("coupling_clunk_1"),
	TEXT("winch_squeal_0"), TEXT("air_hiss_0"), TEXT("cable_ping_0")};
FName AnsAt(const UDIMachineLook* L, const TCHAR* Place)
{
	const FDIMachineReading* R = L ? L->ReadingAt(Place) : nullptr;
	return R ? R->Answer : FName(TEXT("(none)"));
}
} // namespace DIMachineTestDetail
using namespace DIMachineTestDetail;

ADIMachineTest::ADIMachineTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetReplicates(false);
}

void ADIMachineTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIMachineTest"))) return;
	for (TActorIterator<ADIMachineTest> It(World); It; ++It) return;
	World->SpawnActor<ADIMachineTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] machine check started"));
}

ADICharacter* ADIMachineTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

void ADIMachineTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADIMachineTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADIMachineTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIMachineTest::Next()
{
	Step++;
	StepAge = 0.0;
}

bool ADIMachineTest::StandBy(UDIMachineLook* L, FName Place)
{
	ADICharacter* P = Player();
	FVector At;
	if (!P || !L || !L->PlaceAt(Place, At)) return false;
	const AActor* T = L->GetOwner();
	FVector Out = At - T->GetActorLocation();
	Out.Z = 0.0;
	Out = Out.GetSafeNormal();
	if (Out.IsNearlyZero()) Out = T->GetActorRightVector();
	P->SetActorLocation(At + Out * 100.0 + FVector(0, 0, 60), false, nullptr, ETeleportType::TeleportPhysics);
	return true;
}

FString ADIMachineTest::Fit(UDIMachineLook* L, FName Item, FName Place)
{
	ADICharacter* P = Player();
	UDIKitComponent* K = UDIKitComponent::Of(P);
	UDIMachineHands* H = P ? P->FindComponentByClass<UDIMachineHands>() : nullptr;
	if (!K || !H || !StandBy(L, Place)) return TEXT("no player, kit or hands, or no such place on her");
	K->HostSetTool(NAME_None);
	if (ADIKitItem* Was = K->Carrying()) { K->HostReleaseCarried(); Was->Destroy(); }
	ADIKitItem* I = ADIKitItem::SpawnKind(GetWorld(), Item, FTransform(P->GetActorLocation() + FVector(0, 0, 50)), -1.f);
	if (!I || !K->HostTake(I)) return TEXT("the spare wouldn't go into their hands");
	const FString Said = H->HostFit(L, Place);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] machine check: %s at %s: %s"), *Item.ToString(), *Place.ToString(), *Said);
	return Said;
}

void ADIMachineTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	if (GetWorld()->GetTimeSeconds() > MostSeconds) return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
	ADICharacter* P = Player();
	if (!P) return;
	UDIKitComponent* K = UDIKitComponent::Of(P);
	UDIMachineHands* H = P->FindComponentByClass<UDIMachineHands>();
	auto Set = [](DeadIronSim::TruckState* S, UDIMachineLook* L, const char* Slot, const char* Cond, double V) {
		S->SetFault(Slot, Cond, V);
		L->HostPublishNow();
	};

	switch (Step)
	{
	case 0:   // models: every spare drawn from its own model; the layers' sounds there
	{
		if (StepAge < 2.0) return;
		if (!K || !H) return Fail(TEXT("models"), TEXT("the player has no kit or machine hands"));
		for (const M::SpareFor& S : M::Spares())
			if (!ADIKitItem::ModelOf(FName(UTF8_TO_TCHAR(S.Item))))
				return Fail(TEXT("models"), FString::Printf(TEXT("no model for %s (Tools/tools/ue_import_tools.py)"), UTF8_TO_TCHAR(S.Item)));
		for (const TCHAR* N : LayerSounds)
			if (!DIRepairSound::Load(N)) return Fail(TEXT("models"), FString::Printf(TEXT("no sound %s (Tools/ue_build_workshop.py)"), N));
		Pass(TEXT("models"));
		Next();
		return;
	}
	case 1:   // winch
	{
		if (!Ranger.IsValid())
		{
			if (StepAge < 1.0) return;
			FString Why;
			Ranger = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why);
			if (!Ranger.IsValid()) return Fail(TEXT("winch"), TEXT("no Ranger: ") + Why);
			StepAge = 0.0;
			return;
		}
		if (StepAge < 4.0) return;
		UDIMachineLook* RL = UDIMachineLook::Of(Ranger.Get());
		DeadIronSim::TruckState* RS = Ranger.IsValid() ? Ranger->SimState() : nullptr;
		if (!RL || !RS) return Fail(TEXT("winch"), TEXT("the Ranger has no machine look or sim"));
		Set(RS, RL, "winch", "shearPin", 1);
		if (RL->AnswerTo(TEXT("winch-drum")) != FName(TEXT("still"))) return Fail(TEXT("winch"), TEXT("a sheared pin: her drum doesn't read still"));
		const FString Said = Fit(RL, TEXT("shearPin"), TEXT("winch"));
		if (RL->AnswerTo(TEXT("winch-drum")) != FName(TEXT("turns"))) return Fail(TEXT("winch"), TEXT("a new pin fitted, still still: ") + Said);
		Pass(TEXT("winch"));
		Ranger->Destroy();
		Next();
		return;
	}
	case 2:   // trailer
	{
		if (!Sixty.IsValid())
		{
			if (StepAge < 1.0) return;
			FString Why;
			Sixty = UDIShedSubsystem::HostOrder(this, TEXT("sixty"), P, &Why);
			if (!Sixty.IsValid()) return Fail(TEXT("trailer"), TEXT("no Sixty: ") + Why);
			StepAge = 0.0;
			return;
		}
		if (StepAge < 4.0) return;
		UDIMachineLook* SL = UDIMachineLook::Of(Sixty.Get());
		DeadIronSim::TruckState* SS = Sixty.IsValid() ? Sixty->SimState() : nullptr;
		if (!SL || !SS) return Fail(TEXT("trailer"), TEXT("the Sixty has no machine look or sim"));
		Set(SS, SL, "trailerPlug", "corroded", 1);
		if (SL->PlugPasses()) return Fail(TEXT("trailer"), TEXT("green pins still pass her lamps"));
		Fit(SL, TEXT("trailerPlug"), TEXT("trailerPlug"));
		if (!SL->PlugPasses()) return Fail(TEXT("trailer"), TEXT("a new plug fitted, her lamps still don't pass"));
		Set(SS, SL, "coupling", "worn", 1);
		if (SL->AnswerTo(TEXT("drawbar-play")) != FName(TEXT("clunks"))) return Fail(TEXT("trailer"), TEXT("a worn towing eye doesn't clunk"));
		Fit(SL, TEXT("towEye"), TEXT("coupling"));
		if (SL->AnswerTo(TEXT("drawbar-play")) != FName(TEXT("tight"))) return Fail(TEXT("trailer"), TEXT("a new towing eye, still clunks"));
		Pass(TEXT("trailer"));
		Quit();
		return;
	}
	default: return;
	}
}
