#include "VehicleUpgrades/DIRoleKitTest.h"

#include "Components/StaticMeshComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Lights/DIWorkPower.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Repair/DIRepairSubsystem.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DITruck.h"
#include "VehicleUpgrades/DIFieldPress.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopTypes.h"

namespace DIRoleKitTestDetail
{
const FName FitOut(TEXT("upg_workshopFitOut")), Blade(TEXT("upg_dozerBlade")), Spade(TEXT("upg_recoverySpade")), WingL(TEXT("wingL")),
           Stove(TEXT("upg_teaStove"));
} // namespace DIRoleKitTestDetail

using namespace DIRoleKitTestDetail;

ADIRoleKitTest::ADIRoleKitTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIRoleKitTest::StartIfAsked(UWorld* World)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("DIRoleKitTest"))) return;
	if (!World || World->GetNetMode() == NM_Client || TActorIterator<ADIRoleKitTest>(World)) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	World->SpawnActor<ADIRoleKitTest>(ADIRoleKitTest::StaticClass(), FTransform::Identity, P);
}

void ADIRoleKitTest::Pass(const FString& What) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS rolekit:%s"), *What); }

void ADIRoleKitTest::Fail(const FString& What, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED rolekit:%s: %s"), *What, *Why);
	Quit();
}

void ADIRoleKitTest::Quit()
{
	Step = 1000;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIRoleKitTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Step >= 1000) return;
	if (Age > 600.0) { Fail(TEXT("time"), FString::Printf(TEXT("stuck at step %d after 10 minutes"), Step)); return; }
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	const double In = Age - StepAt;
	UDIVehicleUpgradeSubsystem* Up = UDIVehicleUpgradeSubsystem::Get(this);
	UDIRepairSubsystem* Rep = UDIRepairSubsystem::Get(this);
	ADITruck* Tr = Trailer.Get();
	ADITruck* T = Dozer.Get();
	UDITeardownComponent* TrTear = Tr ? Tr->FindComponentByClass<UDITeardownComponent>() : nullptr;
	UDITeardownComponent* Tear = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	if (!Up || !Rep) { Fail(TEXT("start"), TEXT("no vehicle upgrade or repair subsystem")); return; }
	// (No one sits in the Drover: her controls are set as the host applies a driver's. TestControls is what
	// a seated driver's own machine would send, and is only used while she is driven: 0.11.0 build 22's
	// "her engine didn't start" was the starter held there, never applied.)
	if (T && Step >= 6 && !T->IsLocallyControlled()) T->HostSetControls(T->TestControls());
	switch (Step)
	{
	case 0:
	{
		if (In < 10.0 || !Me) return;
		// (A team with money: the trailer and the Drover are bought from the order sheet.)
		if (UDIContractSubsystem* C = UDIContractSubsystem::Get(this)) C->HostMaxPurse();
		FString Said;
		Trailer = UDIShedSubsystem::HostOrder(this, TEXT("boxtrailer"), Me, &Said);
		if (!Trailer.IsValid()) { Fail(TEXT("order"), TEXT("no box trailer stood: ") + Said); return; }
		Next();
		return;
	}
	case 1:
		if (!Tr || !TrTear || !TrTear->HasStarted() || !Tr->Sim() || In < 3.0) { if (In > 30.0) Fail(TEXT("order"), TEXT("the trailer's teardown hadn't started after 30 s")); return; }
		if (Up->FieldPressOn(Tr)) { Fail(TEXT("order"), TEXT("a bare trailer has a field press")); return; }
		Pass(TEXT("order"));
		TrTear->HostPutOn(FitOut);
		Next();
		return;
	case 2:
	{
		// The fit-out on: a press rides in her, and a look at its bed lands on it.
		AActor* P = Up->FieldPressOn(Tr);
		if (!P) { if (In > 10.0) Fail(TEXT("press-rides"), TEXT("the fit-out is on but there's no field press in her")); return; }
		if (P->GetAttachParentActor() != Tr) { Fail(TEXT("press-rides"), TEXT("the field press isn't riding on her")); return; }
		if (!UDIRepairSubsystem::IsPress(P) || !Rep->Presses().Contains(P)) { Fail(TEXT("press-rides"), TEXT("the field press isn't found as a press")); return; }
		const FVector Bed = UDIRepairSubsystem::BedOf(P).GetLocation();
		FHitResult H;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRoleKitTestPress), false);
		if (Me) Q.AddIgnoredActor(Me);
		// (As the repair hands look: the trucks themselves are met by their own part shapes, not the world's
		// collision, so her body, whose collision holds the whole trailer, is passed through.)
		Q.AddIgnoredActor(Tr);
		// (From over the press's box, under her roof: the drawn press's cross head is over the bed, inside the box.)
		const FVector From = Bed + FVector(0, 0, ADIFieldPress::BoxTop + 16.f);
		if (!W->LineTraceSingleByChannel(H, From, Bed - FVector(0, 0, 5), ECC_Visibility, Q) || H.GetActor() != P)
		{
			Fail(TEXT("press-rides"), FString::Printf(TEXT("a look down at its bed lands on %s (%s) %.0f cm over the bed"),
				H.GetActor() ? *H.GetActor()->GetName() : TEXT("nothing"), H.GetComponent() ? *H.GetComponent()->GetName() : TEXT("-"),
				H.bBlockingHit ? H.ImpactPoint.Z - Bed.Z : 0.0));
			return;
		}
		// The shed's own press, if the level has one, is somewhere else: this one is hers.
		double Far = 1e9;
		for (const TWeakObjectPtr<AActor>& O : Rep->Presses())
			if (O.IsValid() && O.Get() != P) Far = FMath::Min(Far, double(FVector::Dist(O->GetActorLocation(), P->GetActorLocation())));
		Pass(FString::Printf(TEXT("press-rides (bed %.0f cm up her, the shed's press %s)"), Bed.Z - Tr->GetActorLocation().Z,
			Far < 1e8 ? *FString::Printf(TEXT("%.0f m off"), Far / 100.0) : TEXT("not in this level")));
		// A bent wing (a trailer's mudguard), as a player would carry one to it, laid in it.
		UStaticMeshComponent* G = TrTear->MeshOf(WingL);
		const DeadIronWorkshop::Register* Reg = DIPartShapes::RegisterOf(Tr->Kind);
		const DeadIronWorkshop::Place* Pl = Reg ? Reg->Find("wingL") : nullptr;
		if (!G || !G->GetStaticMesh() || !Pl) { Fail(TEXT("press-lay"), TEXT("no wing to press")); return; }
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADILoosePart* L = W->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), UDIRepairSubsystem::BedOf(P), SP);
		if (!L) { Fail(TEXT("press-lay"), TEXT("couldn't make a loose wing")); return; }
		FDIPartFinish F;
		F.Bend = 0.6f;
		L->HostInit(Tr->Kind, WingL, G->GetStaticMesh(), float(Pl->Mass), F);
		FString Why;
		if (!Rep->HostLayInPress(P, L, Why)) { Fail(TEXT("press-lay"), TEXT("the wing wouldn't go in the field press: ") + Why); return; }
		if (Rep->InPress(P) != L) { Fail(TEXT("press-lay"), TEXT("laid in, the press doesn't have it")); return; }
		Wing = L;
		Pass(TEXT("press-lay"));
		Next();
		return;
	}
	case 3:
	{
		// Pumped straight there, a pump every half second.
		AActor* P = Up->FieldPressOn(Tr);
		ADILoosePart* L = Wing.Get();
		if (!P || !L) { Fail(TEXT("press-straight"), TEXT("the press or the wing went")); return; }
		if (L->Finish().Bend <= 0.f)
		{
			Pass(FString::Printf(TEXT("press-straight in %.1f s, in the trailer"), In));
			L->Destroy();
			Next();
			return;
		}
		if (In > 60.0) { Fail(TEXT("press-straight"), FString::Printf(TEXT("the wing still %.0f%% bent after a minute's pumping"), 100.f * L->Finish().Bend)); return; }
		if (Age - PumpAt >= 0.5)
		{
			PumpAt = Age;
			bool bStraight = false, bPumped = false;
			Rep->HostPumpPress(P, bStraight, bPumped);
			if (!bPumped) { Fail(TEXT("press-straight"), TEXT("the press wouldn't pump")); return; }
		}
		return;
	}
	case 4:
	{
		// Off again: the press goes with it.
		ADILoosePart* Out = nullptr;
		if (!GenChecked)
		{
			// Before it comes off: the fit-out's generator rides in her, found as a generator (the work power
			// looks for them every few seconds), its tank empty (no free supplies: filled from a jerry can).
			AActor* G = Up->GeneratorOn(Tr);
			const ADIWorkPower* WP = ADIWorkPower::Find(this);
			const FDIGenerator* GS = WP && G ? WP->StateOf(G) : nullptr;
			if (!G || !WP || !GS || !WP->Generators().Contains(G))
			{
				if (In > 12.0)
					Fail(TEXT("generator"), !G ? TEXT("the fit-out is on but no generator rides in her") : TEXT("her generator isn't found as a generator"));
				return;
			}
			if (G->GetAttachParentActor() != Tr) { Fail(TEXT("generator"), TEXT("her generator isn't riding on her")); return; }
			if (GS->FuelL > 0.f) { Fail(TEXT("generator"), FString::Printf(TEXT("her generator came with %.1f l in it"), GS->FuelL)); return; }
			Pass(FString::Printf(TEXT("generator (%s)"), *ADIWorkPower::KeyOf(G).ToString()));
			GenChecked = true;
			StepAt = Age;
			return;
		}
		if (!bFitOutOff)
		{
			// As a player takes it off: its bolts out (it's bolted down), then lifted off by hand (145 kg).
			const DeadIronWorkshop::Register* Reg = DIPartShapes::RegisterOf(Tr->Kind);
			const DeadIronWorkshop::Place* Pl = Reg ? Reg->Find("workshopFitOut") : nullptr;
			if (!Pl) Pl = Reg ? Reg->Find("upg_workshopFitOut") : nullptr;
			if (!Pl) { Fail(TEXT("press-off"), TEXT("no place for the fit-out in her register")); return; }
			for (int32 B = 0; B < int32(Pl->Bolts.size()); ++B)
				TrTear->HostTurnBolt(FitOut, B, true, DeadIronWorkshop::ToolFor(*Pl));
			const FString Why = TrTear->HostTakeOff(FitOut, false, Out);
			if (!Why.IsEmpty() || !Out) { Fail(TEXT("press-off"), TEXT("the fit-out wouldn't come off: ") + Why); return; }
			Out->Destroy();
			bFitOutOff = true;
			StepAt = Age;
			return;
		}
		if (Up->FieldPressOn(Tr) || Up->GeneratorOn(Tr)) { if (In > 6.0) Fail(TEXT("press-off"), TEXT("the fit-out is off but the press or generator is still in her")); return; }
		Pass(TEXT("press-off"));
		FString Said;
		Dozer = UDIShedSubsystem::HostOrder(this, TEXT("drover"), Me, &Said);
		if (!Dozer.IsValid()) { Fail(TEXT("drover"), TEXT("no Drover stood: ") + Said); return; }
		Next();
		return;
	}
	case 5:
		if (!T || !Tear || !Tear->HasStarted() || !T->Sim() || In < 3.0) { if (In > 30.0) Fail(TEXT("drover"), TEXT("the Drover's teardown hadn't started after 30 s")); return; }
		Tear->HostPutOn(Blade);
		Tear->HostPutOn(Spade);
		Next();
		return;
	case 6:
	{
		// Both on: her own sim, the switches in her cab.
		if (In < 1.5) return;
		const DeadIronSim::CabSeat* S = T->Seat();
		if (!T->HasOwnSim() || !S || !S->Find("blade") || !S->Find("spade")) { if (In > 8.0) Fail(TEXT("drover"), TEXT("blade and spade on, but no switches for them in her cab")); return; }
		UStaticMeshComponent* M = T->PartMesh(Blade);
		if (!M || !M->IsVisible()) { Fail(TEXT("drover"), TEXT("the blade isn't drawn on her")); return; }
		BladeRest = M->GetRelativeLocation();
		Pass(TEXT("drover"));
		FDITruckControls& C = T->TestControls();
		C.bMaster = true;
		C.bStarter = true;
		Next();
		return;
	}
	case 7:
	{
		const DeadIronSim::TruckState* St = T->SimState();
		if (!St || !St->Engine.Running) { if (In > 15.0) Fail(TEXT("blade"), TEXT("her engine didn't start")); return; }
		FDITruckControls& C = T->TestControls();
		C.bStarter = false;
		C.bHandbrake = false;
		C.Gear = 1;
		C.Throttle = 0.5f;
		C.bBlade = true;
		Next();
		return;
	}
	case 8:
	{
		// Forward with the blade down: let down on her, levelling as she goes (and dragging).
		if (In < 10.0) return;
		const DeadIronVehicleUpgrades::GroundKitState* K = Up->GroundKitStateOf(T);
		UStaticMeshComponent* M = T->PartMesh(Blade);
		const double Down = M ? BladeRest.Z - M->GetRelativeLocation().Z : 0.0;
		if (!K || K->Passes < 3) { Fail(TEXT("blade"), FString::Printf(TEXT("ten seconds forward with the blade down: %d levelling strokes"), K ? K->Passes : -1)); return; }
		if (Down < 15.0) { Fail(TEXT("blade"), FString::Printf(TEXT("the blade is drawn only %.0f cm down"), Down)); return; }
		Pass(FString::Printf(TEXT("blade %d strokes, drawn %.0f cm down"), K->Passes, Down));
		FDITruckControls& C = T->TestControls();
		C.Throttle = 0.f;
		C.Brake = 1.f;
		C.Gear = 0;
		C.bHandbrake = true;
		C.bBlade = false;
		Next();
		return;
	}
	case 9:
		if (In < 4.0) return;
		T->TestControls().bSpade = true;
		Next();
		return;
	case 10:
	{
		// Stopped, the spade let down: its teeth in.
		if (In < 3.0) return;
		const DeadIronVehicleUpgrades::GroundKitState* K = Up->GroundKitStateOf(T);
		if (!K || !K->Dug) { Fail(TEXT("spade"), TEXT("the spade let down, its teeth aren't in")); return; }
		Pass(TEXT("spade"));
		T->TestControls().bSpade = false;
		FString Said;
		Wayfarer = UDIShedSubsystem::HostOrder(this, TEXT("wayfarer"), Me, &Said);
		if (!Wayfarer.IsValid()) { Fail(TEXT("stove"), TEXT("no Wayfarer stood: ") + Said); return; }
		Next();
		return;
	}
	case 11:
	{
		ADITruck* Wf = Wayfarer.Get();
		UDITeardownComponent* WfTear = Wf ? Wf->FindComponentByClass<UDITeardownComponent>() : nullptr;
		if (!Wf || !WfTear || !WfTear->HasStarted() || !Wf->Sim() || In < 3.0) { if (In > 30.0) Fail(TEXT("stove"), TEXT("the Wayfarer's teardown hadn't started after 30 s")); return; }
		WfTear->HostPutOn(Stove);
		Next();
		return;
	}
	case 12:
	{
		// The tea stove in her bed: something to press Interact at ("wait here for morning").
		ADITruck* Wf = Wayfarer.Get();
		bool bFound = false;
		for (const UDIVehicleUpgradeSubsystem::FUsable& U : Up->Usables())
			if (U.Truck.Get() == Wf && U.Part == Stove && U.Use == TEXT("morning")) bFound = true;
		if (!bFound) { if (In > 8.0) Fail(TEXT("stove"), TEXT("the tea stove is on but nothing in her can be used")); return; }
		Pass(TEXT("stove"));
		Pass(TEXT("done"));
		Quit();
		return;
	}
	default:
		return;
	}
}
