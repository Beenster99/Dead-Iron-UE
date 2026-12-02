#include "VehicleUpgrades/DIVehicleUpgradeTest.h"

#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Game/DICharacter.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Shed/DIShedSubsystem.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "VehicleUpgrades/DITruckCrane.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Workshop/DIPartShapes.h"
#include "Engine/StaticMesh.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"

namespace DIVehicleUpgradeTestDetail
{
const FName Part(TEXT("upg_helperSprings"));
const FName CranePart(TEXT("upg_loadingCrane"));
const FName LegsPart(TEXT("upg_stabiliserLegs"));
const TCHAR* Sku = TEXT("upgrade/helperSprings");
constexpr double Stiffer = 1.35;

double RearOf(const ADITruck* T) { return T && T->Sim() ? T->Sim()->Spec().Suspension.Rear.Stiffness : 0.0; }
} // namespace DIVehicleUpgradeTestDetail

using namespace DIVehicleUpgradeTestDetail;

ADIVehicleUpgradeTest::ADIVehicleUpgradeTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIVehicleUpgradeTest::StartIfAsked(UWorld* World)
{
	FString R;
	const TCHAR* Cmd = FCommandLine::Get();
	if (!FParse::Value(Cmd, TEXT("DIVehicleUpgradeTest="), R))
	{
		if (!FParse::Param(Cmd, TEXT("DIVehicleUpgradeTest"))) return;
		R = TEXT("solo");
	}
	if (!World || TActorIterator<ADIVehicleUpgradeTest>(World)) return;
	const bool bClient = World->GetNetMode() == NM_Client;
	if ((R == TEXT("guest")) != bClient) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADIVehicleUpgradeTest* T = World->SpawnActor<ADIVehicleUpgradeTest>(ADIVehicleUpgradeTest::StaticClass(), FTransform::Identity, P)) T->Role = R;
}

void ADIVehicleUpgradeTest::Pass(const FString& What) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS vupgrades:%s"), *What); }

void ADIVehicleUpgradeTest::Fail(const FString& What, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED vupgrades:%s: %s"), *What, *Why);
	bFailed = true;
	Quit();
}

void ADIVehicleUpgradeTest::Quit()
{
	Step = 1000;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIVehicleUpgradeTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Step >= 1000) return;
	if (Age > 600.0) { Fail(TEXT("time"), FString::Printf(TEXT("stuck at step %d after 10 minutes"), Step)); return; }
	if (Role == TEXT("guest")) TickGuest();
	else TickHost();
}

void ADIVehicleUpgradeTest::TickHost()
{
	UWorld* W = GetWorld();
	UDIVehicleUpgradeSubsystem* Ups = UDIVehicleUpgradeSubsystem::Get(this);
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	UDIContractSubsystem* Money = UDIContractSubsystem::Get(this);
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	const double In = Age - StepAt;
	if (!Ups || !Shop || !Money) { Fail(TEXT("subsystems"), TEXT("no vehicle upgrades, shop or contract subsystem")); return; }
	ADITruck* T = Her.Get();
	UDITeardownComponent* Tear = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	switch (Step)
	{
	case 0:
		if (In < 10.0 || !Me) return;
		if (Role == TEXT("host"))
		{
			int32 Players = 0;
			for (TActorIterator<ADICharacter> It(W); It; ++It) Players += It->GetController() ? 1 : 0;
			if (Players < 2) { if (In > 120.0) Fail(TEXT("joined"), TEXT("no guest after 2 minutes")); return; }
			Pass(TEXT("joined"));
		}
		Next();
		return;
	case 1:
	{
		if (!UDIVehicleUpgradeSubsystem::Upgrades().Find("helperSprings")) { Fail(TEXT("list"), TEXT("no helper springs in Data/VehicleUpgrades/upgrades.json")); return; }
		const DeadIronShop::Item* I = UDIShopSubsystem::Catalogue().Find(TCHAR_TO_UTF8(Sku));
		if (!I || I->Aisle != DeadIronShop::EAisle::Upgrades || !I->bSold) { Fail(TEXT("book"), TEXT("the parts book has no helper springs for sale in its Vehicle upgrades chapter")); return; }
		FString Why;
		if (!UDIShopSubsystem::CanDeliver(*I, &Why)) { Fail(TEXT("book"), TEXT("they can't be delivered: ") + Why + TEXT(" (Tools/vehicles/ue_import_vehicles.py)")); return; }
		Pass(TEXT("book"));
		FString Said;
		Her = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), Me, &Said);
		if (!Her.IsValid()) { Fail(TEXT("order"), TEXT("no Ranger stood: ") + Said); return; }
		Next();
		return;
	}
	case 2:
		if (!T || !Tear || !Tear->HasStarted() || !T->Sim() || In < 3.0) { if (In > 30.0) Fail(TEXT("order"), TEXT("the Ranger's teardown hadn't started after 30 s")); return; }
		if (!Tear->IsGone(Part)) { Fail(TEXT("order"), TEXT("a new Ranger came with helper springs on her")); return; }
		BaseRear = RearOf(T);
		if (T->HasOwnSim() || BaseRear <= 0.0) { Fail(TEXT("order"), TEXT("a bare Ranger is on a sim of her own")); return; }
		Pass(TEXT("order"));
		Next();
		return;
	case 3:
	{
		Money->HostAward(TEXT("vupgrades-test"), TEXT("Vehicle upgrades check"), 500);
		PurseBefore = Money->Purse();
		FDIShopLine L;
		L.Sku = Sku;
		FString Say;
		if (!Shop->HostOrder({L}, Me, Say)) { Fail(TEXT("bought"), Say); return; }
		if (Money->Purse() != PurseBefore - 140) { Fail(TEXT("bought"), FString::Printf(TEXT("the purse went from %d to %d, not down by 140"), PurseBefore, Money->Purse())); return; }
		Pass(TEXT("bought"));
		Next();
		return;
	}
	case 4:
	{
		ADILoosePart* Got = nullptr;
		for (TActorIterator<ADILoosePart> It(W); It; ++It)
			if (It->Part().ToString().Equals(Part.ToString(), ESearchCase::IgnoreCase)) Got = *It;
		if (!Got) { if (In > 10.0) Fail(TEXT("delivered"), TEXT("no helper springs on the delivery spot")); return; }
		Pass(TEXT("delivered"));
		const FString Why = Tear->HostFit(Got);
		if (!Why.IsEmpty()) { Fail(TEXT("fitted"), TEXT("they wouldn't go on her: ") + Why); return; }
		Next();
		return;
	}
	case 5:
		if (In < 1.0) return;
		if (!T->HasOwnSim() || FMath::Abs(RearOf(T) - BaseRear * Stiffer) > 1.0)
		{
			if (In > 5.0) Fail(TEXT("fitted"), FString::Printf(TEXT("her rear springs %.0f N/m, wanted %.0f"), RearOf(T), BaseRear * Stiffer));
			return;
		}
		Pass(FString::Printf(TEXT("fitted %.0f -> %.0f N/m"), BaseRear, RearOf(T)));
		Next();
		return;
	case 6:
	{
		// (The guest watches her stiffen meanwhile.)
		if (In < 15.0) return;
		const FString No = UDIVehicleUpgradeSubsystem::WhyNotOn(TEXT("thane"), Part);
		if (!No.Contains(TEXT("no axle"))) { Fail(TEXT("refused"), TEXT("a Thane wasn't told why: '") + No + TEXT("'")); return; }
		Pass(TEXT("refused: ") + No);
		ADILoosePart* Out = nullptr;
		const FString Why = Tear->HostTakeOff(Part, false, Out);
		if (!Why.IsEmpty() || !Out) { Fail(TEXT("removed"), TEXT("they wouldn't come off: ") + Why); return; }
		Next();
		return;
	}
	case 7:
		if (In < 1.0) return;
		if (T->HasOwnSim() || FMath::Abs(RearOf(T) - BaseRear) > 1.0)
		{
			if (In > 5.0) Fail(TEXT("removed"), FString::Printf(TEXT("her rear springs %.0f N/m after, wanted her own %.0f"), RearOf(T), BaseRear));
			return;
		}
		Pass(TEXT("removed"));
		Next();
		return;
	case 8:
	{
		if (In < 15.0) return;
		Tear->HostPutOn(Part);
		const FString Text = Ups->SaveText();
		if (!Text.Contains(T->GetName()) || !Text.Contains(Part.ToString())) { Fail(TEXT("save"), TEXT("the save doesn't name them on her: '") + Text + TEXT("'")); return; }
		Ups->HostLoad(Text);
		if (Ups->SaveText() != Text) { Fail(TEXT("save"), TEXT("the save didn't read back the same")); return; }
		Pass(TEXT("save"));
		// (V1) Mud tyres on her: a tread drawn on each of her four wheels, her tyres' tuning hers.
		const FString Why = Tear->HostPutOn(TEXT("upg_mudTyres"));
		if (!Why.IsEmpty()) { Fail(TEXT("tyres"), TEXT("mud tyres wouldn't go on her: ") + Why); return; }
		Next();
		return;
	}
	case 9:
	{
		if (In < 1.0) return;
		const int32 Shown = T->RidersShown(TEXT("upg_mudTyres"));
		const double Soft = T->Sim() ? T->Sim()->Spec().Tyre.SoftLoss : 1.0;
		if (Shown != 4 || Soft > 0.61)
		{
			if (In > 5.0) Fail(TEXT("tyres"), FString::Printf(TEXT("mud tyres on: %d of her 4 wheels show a tread, her tread's mud loss %.2f (wanted 0.60)"), Shown, Soft));
			return;
		}
		const FString Two = Tear->FitRefusal(T->Kind, TEXT("upg_roadTyres"));
		if (Two.IsEmpty()) { Fail(TEXT("tyres"), TEXT("road tyres would go on over the mud tyres")); return; }
		Pass(TEXT("tyres: 4 treads drawn; road tyres refused: ") + Two);
		// Recovery gear (V3): a heavy winch on her, and the recovery world winds with her own numbers.
		Tear->HostPutOn(FName(TEXT("upg_winchHeavy")));
		Next();
		return;
	}
	case 10:
	{
		if (In < 1.0) return;
		UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
		const DeadIronSim::RecoverySpec* Hers = Rec ? Rec->SpecFor(T) : nullptr;
		const DeadIronSim::RecoverySpec* Kinds = Rec ? Rec->SpecOf(T->Kind) : nullptr;
		if (!Hers || !Kinds || Hers == Kinds || FMath::Abs(Hers->Winch.Pull - 2.0 * Kinds->Winch.Pull) > 1.0)
		{
			if (In > 5.0) Fail(TEXT("winch"), FString::Printf(TEXT("her winch pulls %.0f N, wanted twice her kind's %.0f"), Hers ? Hers->Winch.Pull : 0.0, Kinds ? Kinds->Winch.Pull : 0.0));
			return;
		}
		Pass(FString::Printf(TEXT("winch %.0f -> %.0f N"), Kinds->Winch.Pull, Hers->Winch.Pull));
		// (V5) Cranes: a loading crane is refused on a Scout (no room on her bed); on the Ranger, with her
		// stabiliser legs, it is made a crane on her.
		const FString No = UDIVehicleUpgradeSubsystem::WhyNotOn(TEXT("scout"), CranePart);
		if (No.IsEmpty() || No == TEXT("Won't go on her")) { Fail(TEXT("crane-refused"), TEXT("a Scout wasn't told why a loading crane won't go on her: '") + No + TEXT("'")); return; }
		Pass(TEXT("crane-refused: ") + No);
		FString Why = Tear->HostPutOn(CranePart);
		if (Why.IsEmpty()) Why = Tear->HostPutOn(LegsPart);
		if (!Why.IsEmpty()) { Fail(TEXT("crane"), TEXT("the loading crane and its legs wouldn't go on her: ") + Why); return; }
		Next();
		return;
	}
	case 11:
	{
		ADITruckCrane* C = Ups->CraneOn(T);
		if (!C || C->RatedNow() <= 0.f) { if (In > 10.0) Fail(TEXT("crane"), TEXT("no crane made on her 10 s after it went on")); return; }
		// The boom straight back, out to 3 m, its hook a metre down; her own engine's like (560 kg) hung on it.
		C->HostTestSet(3.f, 0.f, 1.f);
		const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(T->Kind, TEXT("engine"));
		UStaticMesh* M = ADITruck::PartMeshOf(T->KindTitle(), TEXT("engine"));
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADILoosePart* L = P && M ? W->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(C->HookWorld() - FVector(0, 0, 60)), SP) : nullptr;
		if (!L) { Fail(TEXT("crane"), TEXT("couldn't make an engine to lift")); return; }
		L->HostInit(T->Kind, TEXT("engine"), M, 560.f, FDIPartFinish());
		const FString Why = C->HostTestHang(L);
		if (!Why.IsEmpty()) { Fail(TEXT("crane"), TEXT("the engine wouldn't hang on its hook: ") + Why); return; }
		Lifted = L;
		Pass(FString::Printf(TEXT("crane: on her, %.0f kg at 3 m with its legs up"), C->RatedNow()));
		Next();
		return;
	}
	case 12:
	{
		// Legs up: the hook asked up for four seconds; its limiter won't lift 560 kg at 3 m.
		ADITruckCrane* C = Ups->CraneOn(T);
		ADILoosePart* L = Lifted.Get();
		if (!C || !L) { Fail(TEXT("crane-legs-up"), TEXT("the crane or the engine went")); return; }
		if (In < 0.5) { LiftFrom = L->GetActorLocation().Z; return; }
		C->HostControl(0, 1, 0);
		if (In < 4.5) return;
		const double Up = L->GetActorLocation().Z - LiftFrom;
		if (Up > 5.0 || !C->Overloaded()) { Fail(TEXT("crane-legs-up"), FString::Printf(TEXT("560 kg at 3 m came up %.0f cm with her legs up (it lifts %.0f kg there)"), Up, C->RatedNow())); return; }
		Pass(FString::Printf(TEXT("crane-legs-up: refused (%.0f kg at 3 m)"), C->RatedNow()));
		C->HostTestLegs(true);
		LiftFrom = -1.0;
		Next();
		return;
	}
	case 13:
	{
		// Her legs down: it lifts it.
		ADITruckCrane* C = Ups->CraneOn(T);
		ADILoosePart* L = Lifted.Get();
		if (!C || !L) { Fail(TEXT("crane-lifts"), TEXT("the crane or the engine went")); return; }
		if (!C->LegsDown()) { if (In > 12.0) Fail(TEXT("crane-lifts"), FString::Printf(TEXT("her legs weren't down after 12 s (%.2f out)"), C->LegsOut())); return; }
		if (LiftFrom < 0.0) { LiftFrom = L->GetActorLocation().Z; return; }
		C->HostControl(0, 1, 0);
		const double Up = L->GetActorLocation().Z - LiftFrom;
		if (Up < 20.0) { if (In > 20.0) Fail(TEXT("crane-lifts"), FString::Printf(TEXT("with her legs down 560 kg at 3 m came up only %.0f cm (it lifts %.0f kg there)"), Up, C->RatedNow())); return; }
		Pass(FString::Printf(TEXT("crane-lifts: %.0f cm with her legs down (%.0f kg at 3 m)"), Up, C->RatedNow()));
		C->HostLetGo();
		C->HostTestLegs(false);
		Pass(TEXT("host-done"));
		Next();
		return;
	}
	case 14:
		if (In < (Role == TEXT("host") ? 10.0 : 1.0)) return;
		Quit();
		return;
	default:
		return;
	}
}

void ADIVehicleUpgradeTest::TickGuest()
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const double In = Age - StepAt;
	if (!Trucks) return;
	const DeadIronSim::TruckSim* Kinds = Trucks->SimOf(TEXT("ranger"));
	const double Base = Kinds ? Kinds->Spec().Suspension.Rear.Stiffness : 0.0;
	ADITruck* Stiff = nullptr;
	for (ADITruck* T : Trucks->AllTrucks())
	{
		if (!IsValid(T) || !T->Kind.ToString().Equals(TEXT("ranger"), ESearchCase::IgnoreCase)) continue;
		if (T->HasOwnSim() && FMath::Abs(RearOf(T) - Base * Stiffer) < 1.0) Stiff = T;
	}
	switch (Step)
	{
	case 0:
		if (!Stiff) { if (In > 300.0) Fail(TEXT("guest-sees-on"), TEXT("no Ranger here on stiffer rear springs after 5 minutes")); return; }
		Her = Stiff;
		Pass(TEXT("guest-sees-on"));
		Next();
		return;
	case 1:
		if (!Her.IsValid() || Her->HasOwnSim()) { if (In > 120.0) Fail(TEXT("guest-sees-off"), TEXT("her springs didn't go back to her own after 2 minutes")); return; }
		if (FMath::Abs(RearOf(Her.Get()) - Base) > 1.0) { Fail(TEXT("guest-sees-off"), TEXT("off, but her rear springs aren't her own")); return; }
		Pass(TEXT("guest-sees-off"));
		Pass(TEXT("guest-done"));
		Next();
		return;
	case 2:
		if (In > 3.0) Quit();
		return;
	default:
		return;
	}
}
