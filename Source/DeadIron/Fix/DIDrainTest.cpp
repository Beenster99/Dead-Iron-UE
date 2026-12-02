#include "Fix/DIDrainTest.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIDrainLook.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixHands.h"
#include "Fix/DIFixSubsystem.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIDrainTub.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Fix/Drain.h"
#include "Sim/Fix/Service.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DITeardownComponent.h"

namespace DIDrainTestDetail
{
const TCHAR* DrainTag = TEXT("drain");
// (Her sump takes about two minutes to drain dry: the whole check in five.)
constexpr double DrainMostSeconds = 300.0;
const FName Plug(TEXT("sumpPlug"));
} // namespace DIDrainTestDetail
using namespace DIDrainTestDetail;

ADIDrainTest::ADIDrainTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetReplicates(false);
}

void ADIDrainTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIDrainTest"))) return;
	for (TActorIterator<ADIDrainTest> It(World); It; ++It) return;
	World->SpawnActor<ADIDrainTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] drain check started"));
}

ADICharacter* ADIDrainTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIFixComponent* ADIDrainTest::Fix() const
{
	const ADITruck* T = Ranger.Get();
	return T ? T->FindComponentByClass<UDIFixComponent>() : nullptr;
}

FVector ADIDrainTest::Ground(const FVector& Above) const
{
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIDrainTestGround), false);
	if (Ranger.IsValid()) Q.AddIgnoredActor(Ranger.Get());
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Above + FVector(0, 0, 5), Above - FVector(0, 0, 500), ECC_WorldStatic, Q)) return Hit.ImpactPoint;
	return Above;
}

void ADIDrainTest::StandOn(ADIKitItem* K, const FVector& Floor) const
{
	// (Its root is a box round it, centred on the actor: stood with its foot on the floor, not sunk in it.
	// 0.11.0 build 20: a drum laid 10 cm above the yard, half under it, was thrown off the delivery spot.)
	UPrimitiveComponent* Box = K ? Cast<UPrimitiveComponent>(K->GetRootComponent()) : nullptr;
	if (!Box) return;
	const double Half = 50.0 * Box->GetComponentScale().Z;
	K->HostLay(FTransform(Floor + FVector(0, 0, Half + 2.0)));
	if (Box->IsSimulatingPhysics())
	{
		Box->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Box->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
}

void ADIDrainTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), DrainTag, *S); }

void ADIDrainTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), DrainTag, *S, *Why);
	Quit();
}

void ADIDrainTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), DrainTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIDrainTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADIDrainTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	if (GetWorld()->GetTimeSeconds() > DrainMostSeconds)
		return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), DrainMostSeconds, Step));
	ADICharacter* P = Player();
	if (!P) return;
	ADITruck* T = Ranger.Get();
	UDIFixComponent* F = Fix();
	UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	DeadIronSim::TruckState* Sim = T ? T->SimState() : nullptr;
	UDIDrainLook* Look = F ? F->DrainLook() : nullptr;
	if (Step > 0 && (!T || !F || !Td || !Sim || !Look)) return Fail(TEXT("truck"), TEXT("the Ranger, her fixing or her teardown is gone"));

	switch (Step)
	{
	case 0:   // a Ranger to the bay
	{
		if (StepAge < 2.0) return;
		FString Why;
		Ranger = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why);
		if (!Ranger.IsValid()) return Fail(TEXT("models"), TEXT("no Ranger: ") + Why);
		Next();
		return;
	}
	case 1:   // models: her sump plug and tap drawn; spent oil says so
	{
		if (StepAge < 4.0) return;   // (she settles on her wheels, her fixing deals her)
		if (!F->HostReady()) return;
		const UStaticMeshComponent* M = Td->MeshOf(Plug);
		if (!M || !M->GetStaticMesh()) return Fail(TEXT("models"), TEXT("her sump plug isn't drawn (Tools/vehicles/ue_import_vehicles.py ranger)"));
		FVector At;
		if (!F->PointAt(EDIServicePoint::RadTap, At) || !F->DrainAt(true, At)) return Fail(TEXT("models"), TEXT("no radiator tap or sump hole for her (Data/Fix/drains.json)"));
		if (Look->TapShownOpen()) return Fail(TEXT("models"), TEXT("her radiator's tap is drawn open"));
		Sim->Systems.OilAge = 0.9;
		Sim->Systems.CoolantAge = 0.9;
		F->HostRepublish();
		if (F->View().OilDirt < 0.8f) return Fail(TEXT("models"), FString::Printf(TEXT("spent oil shows as %.2f worn"), F->View().OilDirt));
		Pass(FString::Printf(TEXT("models (dipstick: %s)"), UTF8_TO_TCHAR(DeadIronFix::OilWords(F->View().OilDirt))));
		Next();
		return;
	}
	case 2:   // tub: an empty drain tub under her sump plug
	{
		if (StepAge < 0.5) return;
		if (!Tub.IsValid())
		{
			FVector From;
			F->DrainAt(true, From);
			const FVector Floor = Ground(From);
			Tub = Cast<ADIDrainTub>(ADIKitItem::SpawnKind(GetWorld(), ADIDrainTub::TubKind, FTransform(T->GetActorRotation(), Floor + FVector(0, 0, 10)), -1.f));
			if (!Tub.IsValid()) return Fail(TEXT("tub"), TEXT("no drain tub made (Data/Kit/items.json drainTub, actor DIDrainTub)"));
			if (Tub->Amount() > 0.f) return Fail(TEXT("tub"), FString::Printf(TEXT("a new tub comes with %.1f l in it"), Tub->Amount()));
			return;
		}
		if (StepAge < 3.0) return;   // (it settles)
		FVector From;
		F->DrainAt(true, From);
		if (ADIDrainTub::UnderPoint(GetWorld(), From) != Tub.Get())
			return Fail(TEXT("tub"), FString::Printf(TEXT("the tub isn't found under her plug (hole %s, tub's mouth %s, %.0f cm across)"), *From.ToString(), *Tub->MouthWorld().ToString(),
				2.f * Tub->MouthRadius()));
		Pass(TEXT("tub"));
		Next();
		return;
	}
	case 3:   // undo: the sump plug undone with the torque wrench
	{
		OilWas = float(Sim->Systems.OilLevel * F->KindFix()->Spec.Tools.Sump);
		const FString Why = Td->HostTurnBolt(Plug, 0, true, DeadIronWorkshop::ETool::Spanner);
		if (!Why.IsEmpty()) return Fail(TEXT("undo"), Why);
		if (!DeadIronFix::SumpOpen(*Sim)) return Fail(TEXT("undo"), TEXT("undone, but her sim's sump isn't open (TruckState.Loosened)"));
		Pass(FString::Printf(TEXT("undo (%.1f l in her sump)"), OilWas));
		Next();
		return;
	}
	case 4:   // caught: she drains dry into the tub
	{
		bSawStream |= F->View().OilRun > 0.f && Look->StreamShown(true);
		if (Sim->Systems.OilLevel > 0.002) return;
		if (StepAge < 2.0) return;
		if (!bSawStream) return Fail(TEXT("caught"), TEXT("no stream of oil was drawn as she drained"));
		const float In = Tub.IsValid() ? Tub->Amount() : 0.f;
		if (FMath::Abs(In - OilWas) > 0.3f) return Fail(TEXT("caught"), FString::Printf(TEXT("%.1f l came out, the tub has %.1f l"), OilWas, In));
		if (Look->HostSpilt(true) > 0.3f) return Fail(TEXT("caught"), FString::Printf(TEXT("%.1f l of oil spilt beside the tub"), Look->HostSpilt(true)));
		if (Tub->OilShare() < 0.95f) return Fail(TEXT("caught"), TEXT("the tub's catch isn't oil"));
		Pass(FString::Printf(TEXT("caught (%.1f l in the tub after %.0f s)"), In, StepAge));
		TubHad = In;
		Next();
		return;
	}
	case 5:   // refill: the plug done up, fresh oil in
	{
		FString Why = Td->HostTurnBolt(Plug, 0, false, DeadIronWorkshop::ETool::Spanner);
		if (!Why.IsEmpty()) return Fail(TEXT("refill"), Why);
		if (DeadIronFix::SumpOpen(*Sim)) return Fail(TEXT("refill"), TEXT("done up, but her sump is still open"));
		DeadIronFix::FixState* Fs = F->HostFixState();
		if (!Fs || !F->KindFix()) return Fail(TEXT("refill"), TEXT("no fixing state"));
		Fs->bOilCap = true;
		const double In = DeadIronFix::Pour(F->KindFix()->Spec, *Sim, *Fs, "engineOil", 20);
		Fs->bOilCap = false;
		F->HostRepublish();
		if (Sim->Systems.OilLevel < 0.99 || F->View().OilDirt > 0.05f)
			return Fail(TEXT("refill"), FString::Printf(TEXT("%.1f l poured: level %.2f, oil %.2f worn"), In, Sim->Systems.OilLevel, F->View().OilDirt));
		Pass(FString::Printf(TEXT("refill (%.1f l of fresh oil: %s)"), In, UTF8_TO_TCHAR(DeadIronFix::OilWords(F->View().OilDirt))));
		Next();
		return;
	}
	case 6:   // tip: the tub tipped into the waste drum by the real hands' call
	{
		UDIKitComponent* K = UDIKitComponent::Of(P);
		UDIFixHands* H = P->FindComponentByClass<UDIFixHands>();
		if (!K || !H) return Fail(TEXT("tip"), TEXT("no hands"));
		if (!Drum.IsValid())
		{
			const FVector Front = P->GetActorLocation() + P->GetActorForwardVector().GetSafeNormal2D() * 120.f;
			const FVector Floor = Ground(Front + FVector(0, 0, 100));
			Drum = Cast<ADIDrainTub>(ADIKitItem::SpawnKind(GetWorld(), ADIDrainTub::DrumKind, FTransform(Floor + FVector(0, 0, 100)), -1.f));
			if (!Drum.IsValid()) return Fail(TEXT("tip"), TEXT("no waste drum made (Data/Kit/items.json wasteDrum)"));
			StandOn(Drum.Get(), Floor);
			if (!K->HostTake(Tub.Get())) return Fail(TEXT("tip"), TEXT("the tub wouldn't go into their hands"));
			return;
		}
		if (StepAge < 1.0) return;
		if (Tub->Amount() > 0.01f)
		{
			if (StepAge > 20.0) return Fail(TEXT("tip"), FString::Printf(TEXT("the tub still has %.1f l after 20 s"), Tub->Amount()));
			H->ServerTipWaste_Implementation(Drum.Get(), DeltaSeconds);
			return;
		}
		if (FMath::Abs(Drum->Amount() - TubHad) > 0.2f) return Fail(TEXT("tip"), FString::Printf(TEXT("the tub had %.1f l, the drum has %.1f l"), TubHad, Drum->Amount()));
		Pass(FString::Printf(TEXT("tip (%.1f l in the drum)"), Drum->Amount()));
		// (The tub put down out of the way: the next step wants nothing under her radiator.)
		K->HostDropCarried();
		Next();
		return;
	}
	case 7:   // van: the drum by the delivery spot, the van calls
	{
		UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
		FTransform Spot;
		if (!Shop || !Shop->DeliverySpot(Spot)) return Fail(TEXT("van"), TEXT("no delivery spot on this map"));
		if (StepAge < 0.5)
		{
			StandOn(Drum.Get(), Ground(Spot.GetLocation() + FVector(0, 0, 100)));
			StepAge = 0.5;
			return;
		}
		if (StepAge < 3.0) return;
		const float Took = Shop->HostVanTakesWaste();
		if (Took < TubHad - 0.2f || Drum->Amount() > 0.01f)
			return Fail(TEXT("van"), FString::Printf(TEXT("the van took %.1f l, %.1f l left in the drum (drum at %s, %.0f cm from the spot %s; held %d, fitted %d)"), Took, Drum->Amount(),
				*Drum->GetComponentsBoundingBox().GetCenter().ToCompactString(), FVector::Dist2D(Drum->GetComponentsBoundingBox().GetCenter(), Spot.GetLocation()),
				*Spot.GetLocation().ToCompactString(), Drum->Holder() != nullptr, Drum->FittedTo() != nullptr));
		Pass(FString::Printf(TEXT("van (took %.1f l)"), Took));
		Next();
		return;
	}
	case 8:   // spill: her radiator's tap by hand with no tub under it
	{
		if (StepAge < 0.1)
		{
			if (Tub.IsValid()) Tub->Destroy();
			const FString Said = F->HostSetRadTap(true);
			if (!F->View().bRadTap) return Fail(TEXT("spill"), TEXT("the tap wouldn't open: ") + Said);
			StepAge = 0.1;
			return;
		}
		if (StepAge < 6.0) return;
		const float Spilt = Look->HostSpilt(false);
		if (Spilt < 0.5f || Look->HostCaught(false) > 0.f) return Fail(TEXT("spill"), FString::Printf(TEXT("%.1f l spilt, %.1f l caught"), Spilt, Look->HostCaught(false)));
		if (!Look->TapShownOpen()) return Fail(TEXT("spill"), TEXT("the tap isn't drawn open"));
		F->HostSetRadTap(false);
		Pass(FString::Printf(TEXT("spill (%.1f l of coolant on the ground)"), Spilt));
		Quit();
		return;
	}
	default:
		return;
	}
}
