#include "Workshop/DIDieselTest.h"

#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DITruck.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopLook.h"

namespace DIDieselTestDetail
{
const TCHAR* TestTag = TEXT("diesel");
constexpr double MostSeconds = 150.0;
const TCHAR* DieselParts[] = {TEXT("engineDiesel"), TEXT("injection"), TEXT("glow0"), TEXT("glow1"), TEXT("glow2"), TEXT("glow3"), TEXT("fuelPumpDiesel"), TEXT("fuelFilterDiesel")};
const TCHAR* PetrolParts[] = {TEXT("engine"), TEXT("carburettor"), TEXT("plug0"), TEXT("plug1"), TEXT("plug2"), TEXT("plug3"), TEXT("fuelPump"), TEXT("fuelFilter")};
} // namespace DIDieselTestDetail
using namespace DIDieselTestDetail;

ADIDieselTest::ADIDieselTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADIDieselTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIDieselTest"))) return;
	for (TActorIterator<ADIDieselTest> It(World); It; ++It) return;
	World->SpawnActor<ADIDieselTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] diesel conversion check started"));
}

UDITeardownComponent* ADIDieselTest::Teardown() const
{
	ADITruck* T = Scout.Get();
	return T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
}

ADILoosePart* ADIDieselTest::NewPart(FName Place, float Kg)
{
	ADITruck* T = Scout.Get();
	UStaticMesh* Mesh = ADITruck::PartMeshOf(TEXT("Scout"), Place.ToString());
	if (!T || !Mesh) return nullptr;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADILoosePart* L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(T->GetActorLocation() + FVector(0, 0, 250)), SP);
	if (L) L->HostInit(TEXT("scout"), Place, Mesh, Kg, DIWorkshopLook::Starting(Place, 0.f));
	return L;
}

void ADIDieselTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADIDieselTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADIDieselTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (ADITruck* T = Scout.Get())
	{
		T->TestControls().bStarter = false;
		T->TestControls().bMaster = false;
	}
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIDieselTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADIDieselTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	if (GetWorld()->GetTimeSeconds() > MostSeconds)
		return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
	ADITruck* T = Scout.Get();
	UDITeardownComponent* Td = Teardown();
	UDIVehicleUpgradeSubsystem* Up = UDIVehicleUpgradeSubsystem::Get(this);
	auto IsPetrol = [T]() { return T && T->Sim() && T->Sim()->Spec().Engine.Petrol; };
	auto FixPetrol = [this, T]() {
		UDIFixSubsystem* F = UDIFixSubsystem::Get(this);
		const FDIKindFix* K = F && T ? F->For(T) : nullptr;
		return K && K->Spec.Truck && K->Spec.Truck->Engine.Petrol;
	};

	switch (Step)
	{
	case 0:   // a Scout to the bay
	{
		if (StepAge < 2.0) return;
		FString Why;
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		Scout = UDIShedSubsystem::HostOrder(this, TEXT("scout"), PC ? PC->GetPawn() : nullptr, &Why);
		if (!Scout.IsValid()) return Fail(TEXT("models"), TEXT("no Scout: ") + Why);
		Next();
		return;
	}
	case 1:   // models
	{
		if (StepAge < 4.0) return;
		if (!Td || !Td->Reg() || !Td->HasStarted()) return Fail(TEXT("models"), TEXT("her teardown isn't ready"));
		for (const TCHAR* Id : DieselParts)
		{
			const UStaticMeshComponent* M = Td->MeshOf(Id);
			if (!M || !M->GetStaticMesh()) return Fail(TEXT("models"), FString::Printf(TEXT("the Scout's %s isn't drawn (Tools/vehicles/ue_import_vehicles.py scout)"), Id));
			if (!Td->IsGone(Id) || ADITruck::PartShown(M)) return Fail(TEXT("models"), FString::Printf(TEXT("%s is on her as she comes"), Id));
		}
		if (!IsPetrol() || !FixPetrol() || !Td->EngineOn().IsNone()) return Fail(TEXT("models"), TEXT("as she comes she isn't a petrol four to the sim and the fixing"));
		if (Up && Up->FuelOf(T) != TEXT("petrol")) return Fail(TEXT("models"), TEXT("her fuel isn't petrol: ") + Up->FuelOf(T));
		Pass(TEXT("models"));
		if (Td->Reg()->Find("lid")) Td->HostSetOpen(TEXT("lid"), true);
		Next();
		return;
	}
	case 2:   // refused: a glow plug where her spark plug is in
	{
		ADILoosePart* L = NewPart(TEXT("glow0"), 0.04f);
		if (!L) return Fail(TEXT("refused"), TEXT("no Scout glow0 mesh"));
		const FString Why = Td ? Td->HostFit(L, TEXT("glow0")) : FString(TEXT("she's gone"));
		const bool bIn = Td && !Td->IsGone(TEXT("glow0"));
		if (IsValid(L)) L->Destroy();
		if (Why.IsEmpty() || bIn) return Fail(TEXT("refused"), TEXT("a glow plug went into her petrol engine"));
		Pass(TEXT("refused (") + Why + TEXT(")"));
		Next();
		return;
	}
	case 3:   // convert
	{
		const FString Why = Td ? Td->HostSetEngine(TEXT("engineDiesel")) : FString(TEXT("she's gone"));
		if (!Why.IsEmpty()) return Fail(TEXT("convert"), Why);
		if (Td->EngineOn() != FName(TEXT("engineDiesel"))) return Fail(TEXT("convert"), TEXT("her engine isn't the diesel"));
		for (const TCHAR* Id : DieselParts)
			if (Td->IsGone(Id) || !ADITruck::PartShown(Td->MeshOf(Id))) return Fail(TEXT("convert"), FString::Printf(TEXT("%s isn't on her, drawn"), Id));
		for (const TCHAR* Id : PetrolParts)
			if (!Td->IsGone(Id) || ADITruck::PartShown(Td->MeshOf(Id))) return Fail(TEXT("convert"), FString::Printf(TEXT("her petrol %s is still on her"), Id));
		if (!Td->FuelPartsOn()) return Fail(TEXT("convert"), TEXT("not every diesel part is on her done up"));
		Pass(TEXT("convert"));
		Next();
		return;
	}
	case 4:   // tuning: her own sim, a diesel
	{
		if (IsPetrol() || FixPetrol())
		{
			if (StepAge > 5.0) return Fail(TEXT("tuning"), TEXT("still a petrol engine to the sim or the fixing"));
			return;
		}
		const DeadIronSim::VehicleSpec& Sp = T->Sim()->Spec();
		if (!Sp.Engine.Glow.On || !Sp.HasSlot("injection") || Sp.HasSlot("carburettor") || Sp.Engine.Cylinders != 4)
			return Fail(TEXT("tuning"), TEXT("her tuning isn't the diesel four's (glow plugs, injection pump, no carburettor)"));
		if (!T->HasOwnSim()) return Fail(TEXT("tuning"), TEXT("she isn't on tuning of her own"));
		if (Up && Up->FuelOf(T) != TEXT("diesel")) return Fail(TEXT("tuning"), TEXT("her fuel isn't diesel"));
		Pass(TEXT("tuning"));
		// In her seat first: what the test sets reaches her only through her driver (ADITruck::Tick).
		{
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			if (!PC || !PC->GetPawn() || !T->Board(PC->GetPawn())) return Fail(TEXT("runs"), TEXT("couldn't get in her"));
		}
		FDITruckControls& W = T->TestControls();
		W.bMaster = true;
		W.bStop = false;
		W.bHandbrake = true;
		W.Gear = 0;
		W.bStarter = true;
		Next();
		return;
	}
	case 5:   // runs
	{
		if (!T) return Fail(TEXT("runs"), TEXT("she's gone"));
		if (!T->ShownRunning())
		{
			if (StepAge > 25.0) return Fail(TEXT("runs"), TEXT("she wouldn't start on the diesel"));
			return;
		}
		T->TestControls().bStarter = false;
		if (StepAge < 1.0 || !Up) return;
		if (!Up->HostConverted(T))
		{
			if (StepAge > 4.0) return Fail(TEXT("runs"), TEXT("she runs, but the conversion contract's goal doesn't hold"));
			return;
		}
		Pass(TEXT("runs"));
		T->TestControls().bMaster = false;
		T->DriverLeavesGame();
		Next();
		return;
	}
	case 6:   // wrongfuel
	{
		if (StepAge < 3.0 || !Td) return;
		FString Why = Td->HostTurnBolt(TEXT("glow1"), 0, true, DeadIronWorkshop::ETool::Spanner);
		ADILoosePart* Glow = nullptr;
		if (Why.IsEmpty()) Why = Td->HostTakeOff(TEXT("glow1"), false, Glow);
		if (!Why.IsEmpty() || !Glow) return Fail(TEXT("wrongfuel"), TEXT("glow plug 2 wouldn't come out: ") + Why);
		if (Up && Up->HostConverted(T)) return Fail(TEXT("wrongfuel"), TEXT("a glow plug out, but the goal still holds"));
		ADILoosePart* Plug = NewPart(TEXT("plug1"), 0.06f);
		if (!Plug) return Fail(TEXT("wrongfuel"), TEXT("no Scout plug1 mesh"));
		Why = Td->HostFit(Plug, TEXT("plug1"));
		const bool bIn = !Td->IsGone(TEXT("plug1"));
		if (IsValid(Plug)) Plug->Destroy();
		if (Why.IsEmpty() || bIn) return Fail(TEXT("wrongfuel"), TEXT("a spark plug went into the diesel"));
		Pass(TEXT("wrongfuel refused (") + Why + TEXT(")"));
		Why = Td->HostFit(Glow, TEXT("glow1"));
		if (Why.IsEmpty()) Why = Td->HostTurnBolt(TEXT("glow1"), 0, false, DeadIronWorkshop::ETool::Spanner);
		if (!Why.IsEmpty()) return Fail(TEXT("wrongfuel"), TEXT("her glow plug wouldn't go back: ") + Why);
		if (Up && !Up->HostConverted(T)) return Fail(TEXT("wrongfuel"), TEXT("her glow plug back in, but the goal doesn't hold"));
		Pass(TEXT("wrongfuel"));
		Next();
		return;
	}
	case 7:   // back to petrol
	{
		// (Once, on the step's first tick. It was "while under 0.1 s", which a frame of 0.1 s or more skipped:
		// the PC ran build 30's reruns at about 6 fps and her own engine never went back in.)
		if (!bBackSet)
		{
			bBackSet = true;
			const FString Why = Td ? Td->HostSetEngine(TEXT("engine")) : FString(TEXT("she's gone"));
			if (!Why.IsEmpty()) return Fail(TEXT("back"), Why);
			return;
		}
		if (!IsPetrol() || !FixPetrol())
		{
			// (Build 30 failed here with nothing to say which half: the sim she is stepped with, or the fixing rules.)
			if (StepAge > 5.0)
				return Fail(TEXT("back"), FString::Printf(TEXT("her own engine in, but she isn't a petrol four again (the sim: %s, %s; the fixing: %s; engine on: %s; fuel by the upgrades: %s)"),
					IsPetrol() ? TEXT("petrol") : TEXT("not petrol"), T && T->HasOwnSim() ? TEXT("on a sim of her own") : TEXT("on her kind's"),
					FixPetrol() ? TEXT("petrol") : TEXT("not petrol"), Td && !Td->EngineOn().IsNone() ? *Td->EngineOn().ToString() : TEXT("her own"),
					Up ? *Up->FuelOf(T) : TEXT("-")));
			return;
		}
		if (!Td->EngineOn().IsNone() || !Td->FuelPartsOn()) return Fail(TEXT("back"), TEXT("her petrol parts aren't all back"));
		Pass(TEXT("back"));
		Quit();
		return;
	}
	default:
		return;
	}
}
