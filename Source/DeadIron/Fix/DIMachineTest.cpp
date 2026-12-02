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
	UDIMachineLook* TL = Thane.IsValid() ? UDIMachineLook::Of(Thane.Get()) : nullptr;
	DeadIronSim::TruckState* TS = Thane.IsValid() ? Thane->SimState() : nullptr;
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
		FString Why;
		Thane = UDIShedSubsystem::HostOrder(this, TEXT("thane"), P, &Why);
		if (!Thane.IsValid()) return Fail(TEXT("thane"), TEXT("no Thane: ") + Why);
		Next();
		return;
	}
	case 1:   // thane: tracks on and tight, sprockets square
	{
		if (StepAge < 4.0) return;
		if (!TL || !TS) return Fail(TEXT("thane"), TEXT("she has no machine look or sim"));
		TL->HostPublishNow();
		for (const TCHAR* Side : {TEXT("L"), TEXT("R")})
		{
			const FDIMachineReading* Tr = TL->ReadingAt(FName(FString(TEXT("track")) + Side));
			const FDIMachineReading* Sp = TL->ReadingAt(FName(FString(TEXT("sprocket")) + Side));
			if (!Tr || !Sp) return Fail(TEXT("thane"), TEXT("no track or sprocket readings for her"));
			if (Tr->Answer != FName(TEXT("on")) || Sp->Answer != FName(TEXT("square")))
				return Fail(TEXT("thane"), FString::Printf(TEXT("a new Thane's %s side reads %s / %s"), Side, *Tr->Answer.ToString(), *Sp->Answer.ToString()));
		}
		Pass(TEXT("thane"));
		Next();
		return;
	}
	case 2:   // sprocket
	{
		Set(TS, TL, "sprocketL", "worn", 1);
		if (AnsAt(TL, TEXT("sprocketL")) != FName(TEXT("hooked"))) return Fail(TEXT("sprocket"), TEXT("a worn sprocket isn't seen hooked"));
		const FString Said = Fit(TL, TEXT("sprocketRing"), TEXT("sprocketL"));
		if (AnsAt(TL, TEXT("sprocketL")) != FName(TEXT("square"))) return Fail(TEXT("sprocket"), TEXT("a new ring fitted, still hooked: ") + Said);
		if (K->Carrying()) return Fail(TEXT("sprocket"), TEXT("the ring is still in their hands after fitting"));
		Pass(TEXT("sprocket"));
		Next();
		return;
	}
	case 3:   // tensioner
	{
		Set(TS, TL, "tensionerL", "leaking", 1);
		TS->Slack[0] = true;
		TL->HostPublishNow();
		if (TL->AnswerTo(TEXT("tensioner-holds")) != FName(TEXT("weeps"))) return Fail(TEXT("tensioner"), TEXT("a leaking tensioner doesn't weep"));
		Fit(TL, TEXT("tensioner"), TEXT("tensionerL"));
		K->HostReleaseCarried();
		K->HostSetTool(TEXT("spanner"));
		StandBy(TL, TEXT("tensionerL"));
		const FString Said = H->HostTension(TL, TEXT("tensionerL"));
		const FDIMachineReading* Tr = TL->ReadingAt(TEXT("trackL"));
		if (!Tr || !Tr->Seen.Contains(TEXT("few centimetres"))) return Fail(TEXT("tensioner"), TEXT("a new tensioner taken up, still slack: ") + Said);
		Pass(TEXT("tensioner"));
		Next();
		return;
	}
	case 4:   // thrown
	{
		Set(TS, TL, "trackR", "thrown", 1);
		if (AnsAt(TL, TEXT("trackR")) != FName(TEXT("off-whole"))) return Fail(TEXT("thrown"), TEXT("a thrown track isn't seen off in one piece"));
		K->HostSetTool(TEXT("spanner"));
		StandBy(TL, TEXT("tensionerR"));
		H->HostTension(TL, TEXT("tensionerR"));
		if (!TS->Slack[1]) return Fail(TEXT("thrown"), TEXT("its tensioner wouldn't slacken with the track off"));
		Set(TS, TL, "trackR", "thrown", 0);
		Pass(TEXT("thrown"));
		Next();
		return;
	}
	case 5:   // wheels
	{
		Set(TS, TL, "trackL", "seized", 1);
		if (AnsAt(TL, TEXT("wheelsL")) != FName(TEXT("one-side-hot"))) return Fail(TEXT("wheels"), TEXT("a seized road wheel's hub isn't hot"));
		K->HostSetTool(TEXT("oilcan"));
		StandBy(TL, TEXT("wheelsL"));
		const FString Said = H->HostOil(TL, TEXT("wheelsL"));
		if (TS->FaultIn("trackL", "oiled") <= 0) return Fail(TEXT("wheels"), TEXT("the oil can didn't oil her hubs: ") + Said);
		Set(TS, TL, "trackL", "seized", 0);
		K->HostSetTool(NAME_None);
		Pass(TEXT("wheels"));
		// (Her bay is wanted for the next: the shed's yard may have no other clear place, as on the Estate.)
		Thane->Destroy();
		Next();
		return;
	}
	case 6:   // winch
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
	case 7:   // trailer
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
