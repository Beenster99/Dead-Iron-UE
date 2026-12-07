#include "Fix/DIDrainTest.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIDrainLook.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixHands.h"
#include "Fix/DIFixSubsystem.h"
#include "Gear/DICarryHands.h"
#include "Gear/DICarryPlace.h"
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
	case 2:   // tub: an empty drain tub, carried and put down under her sump plug at the orange square
	{
		// As a player does it (0.11.0: the tub couldn't be put down under a car, and was thrown about when
		// it was put down; laid straight under her by the test, this step never saw either): in their hands,
		// stood beside her looking at the floor under the plug, the square worked out by the hands' own
		// FDICarryPlace, put down by the put-down's own call, then left to settle.
		UDIKitComponent* K = UDIKitComponent::Of(P);
		UDICarryHands* C = P->FindComponentByClass<UDICarryHands>();
		APlayerController* PC = Cast<APlayerController>(P->GetController());
		if (!K || !C || !PC || !PC->PlayerCameraManager) return Fail(TEXT("tub"), TEXT("no hands, no controller or no camera"));
		FVector From;
		if (!F->DrainAt(true, From)) return Fail(TEXT("tub"), TEXT("her sump plug's hole isn't found"));
		const FVector Floor = Ground(From);
		auto Aim = [&]() { PC->SetControlRotation((Floor - PC->PlayerCameraManager->GetCameraLocation()).Rotation()); };
		if (!Tub.IsValid())
		{
			Tub = Cast<ADIDrainTub>(ADIKitItem::SpawnKind(GetWorld(), ADIDrainTub::TubKind, FTransform(P->GetActorLocation() + FVector(0, 0, 50)), -1.f));
			if (!Tub.IsValid()) return Fail(TEXT("tub"), TEXT("no drain tub made (Data/Kit/items.json drainTub, actor DIDrainTub)"));
			if (Tub->Amount() > 0.f) return Fail(TEXT("tub"), FString::Printf(TEXT("a new tub comes with %.1f l in it"), Tub->Amount()));
			if (!K->HostTake(Tub.Get())) return Fail(TEXT("tub"), TEXT("the tub wouldn't go into their hands"));
			// Beside her, a long pace out from her side, level with the plug.
			const FVector Side = T->GetActorRightVector().GetSafeNormal2D();
			P->SetActorLocation(FVector(From.X, From.Y, P->GetActorLocation().Z) + Side * 140.0, false, nullptr, ETeleportType::TeleportPhysics);
			Aim();
			Tries = 0;
			Steps = 0;
			BestOff = 1e9;
			bLaid = false;
			return;
		}
		if (!bLaid)
		{
			if (StepAge < 0.3) return;   // (their eye where they now stand, looking at the floor under the plug)
			StepAge = 0.0;
			FDICarryPlace Place;
			Place.Update(P, PC, Tub.Get(), FDICarryPlace::KitBox(Tub.Get()), Tub->GetActorScale3D(), 0.f, 0, {Tub.Get()});
			if (!Place.bShown) return Fail(TEXT("tub"), TEXT("no square shown, looking at the floor under her with the tub in hand"));
			// (Short of the plug or past it: they step that much nearer or further once, as a player would. Still off,
			// they try another spot: either side of her, nearer or further out. Build 28 stepped ten times from
			// one spot and the square ran away to 336 cm off.)
			const FVector Off = FVector(Place.Foot.X - Floor.X, Place.Foot.Y - Floor.Y, 0.0);
			if (Off.Size() < BestOff)
			{
				BestOff = Off.Size();
				BestFrom = FString::Printf(TEXT("square at %s from %s, %.0f cm from the plug"), *Place.Foot.ToCompactString(), *P->GetActorLocation().ToCompactString(), FVector::Dist2D(P->GetActorLocation(), Floor));
			}
			// (Close enough when the plug is well inside the tub's mouth: b29's nearest was 13 cm off a 12 cm limit.
			// The oil caught in it is checked below all the same.)
			const double Near = FMath::Max(12.0, Tub->MouthRadius() * 0.6);
			if (Off.Size() > 6.0 && Off.Size() < 80.0 && Steps < 3)
			{
				++Steps;
				P->SetActorLocation(P->GetActorLocation() - Off, false, nullptr, ETeleportType::TeleportPhysics);
				Aim();
				return;
			}
			if (Off.Size() > Near && ++Tries < 8)
			{
				static const double Outs[] = {140.0, 110.0, 170.0, 90.0};
				const FVector Side = T->GetActorRightVector().GetSafeNormal2D() * (Tries < 4 ? 1.0 : -1.0);
				P->SetActorLocation(FVector(From.X, From.Y, P->GetActorLocation().Z) + Side * Outs[Tries % 4], false, nullptr, ETeleportType::TeleportPhysics);
				Steps = 0;
				Aim();
				return;
			}
			if (Off.Size() > Near)
				return Fail(TEXT("tub"), FString::Printf(TEXT("the square won't come under her plug from 8 spots either side of her: nearest %.0f cm off (%s; the floor under the plug %s)"),
					BestOff, *BestFrom, *Floor.ToCompactString()));
			if (!Place.bOk)
				return Fail(TEXT("tub"), FString::Printf(TEXT("the square under her plug is red (foot %s, %.0f cm below the hole)"), *Place.Foot.ToCompactString(), From.Z - Place.Foot.Z));
			if (FMath::Abs(Place.Foot.Z - Floor.Z) > 3.0)
				return Fail(TEXT("tub"), FString::Printf(TEXT("the square is %.0f cm above the floor under her, on something of hers"), Place.Foot.Z - Floor.Z));
			C->ServerLayKit(Place.ActorAt.GetLocation(), Place.Yaw);
			if (K->Carrying()) return Fail(TEXT("tub"), TEXT("put down at the square, it stayed in their hands"));
			TubLaidAt = Tub->GetActorLocation();
			bLaid = true;
			return;
		}
		if (StepAge < 3.0) return;   // (it settles)
		const double Moved = FVector::Dist(Tub->GetActorLocation(), TubLaidAt);
		if (Moved > 4.0) return Fail(TEXT("tub"), FString::Printf(TEXT("put down, it was thrown %.0f cm"), Moved));
		if (Tub->GetActorUpVector().Z < 0.97) return Fail(TEXT("tub"), TEXT("put down, it didn't stay upright"));
		if (ADIDrainTub::UnderPoint(GetWorld(), From) != Tub.Get())
			return Fail(TEXT("tub"), FString::Printf(TEXT("the tub isn't found under her plug (hole %s, tub's mouth %s, %.0f cm across)"), *From.ToString(), *Tub->MouthWorld().ToString(),
				2.f * Tub->MouthRadius()));
		Pass(FString::Printf(TEXT("tub (put down at the square under her, %.0f cm under the hole; settled within %.1f cm)"), From.Z - Tub->MouthWorld().Z, Moved));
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
