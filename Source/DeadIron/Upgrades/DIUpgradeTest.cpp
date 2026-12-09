#include "Upgrades/DIUpgradeTest.h"
#include "Components/StaticMeshComponent.h"
#include "Bench/DIAirCompressor.h"
#include "Bench/DIPartsWasher.h"
#include "Bench/DITyreChanger.h"
#include "Sim/Bench/Tyres.h"
#include "Upgrades/DIShedRadio.h"
#include "Upgrades/DIUpgradeState.h"

#include "Charger/DIBatteryCharger.h"
#include "Components/LightComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitItem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedLights.h"
#include "Upgrades/DIRollerDoor.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Washer/DIPressureWasher.h"
#include "Washer/DIWashSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Upgrades/SDIUpgradesPage.h"
#include "Weather/DIWeather.h"
#include "Engine/StaticMesh.h"
#include "Workshop/DILoosePart.h"

namespace
{
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }

bool AllShown(UDIUpgradeSubsystem* Sub, const FString& Id, bool bShown)
{
	// (The work lights have no prop in the layout: Lights/DIWorkLightSubsystem stands them. The trucks' CB
	// sets hang in their cabs: Director/DIDirectorSubsystem::ShowCabSets.)
	if (Id == TEXT("work_lights") || Id == TEXT("truck_cb")) return true;
	TArray<AActor*> L = Sub->PropsOf(Id);
	for (AActor* A : L)
		if (A->IsHidden() == bShown || A->GetActorEnableCollision() != bShown) return false;
	// An upgrade with nothing of its own, only what stands in its place until it's bought (the inspection
	// pit: its chequer-plate cover, DIUpgradeNot_): that is what changes, the other way round.
	TArray<AActor*> Not = Sub->NotPropsOf(Id);
	for (AActor* A : Not)
		if (A->IsHidden() != bShown || A->GetActorEnableCollision() == bShown) return false;
	return L.Num() + Not.Num() > 0;
}
} // namespace

ADIUpgradeTest::ADIUpgradeTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIUpgradeTest::StartIfAsked(UWorld* World)
{
	FString R;
	const TCHAR* Cmd = FCommandLine::Get();
	if (!FParse::Value(Cmd, TEXT("DIUpgradeTest="), R))
	{
		if (!FParse::Param(Cmd, TEXT("DIUpgradeTest"))) return;
		R = TEXT("solo");
	}
	if (!World || TActorIterator<ADIUpgradeTest>(World)) return;
	const bool bClient = World->GetNetMode() == NM_Client;
	if ((R == TEXT("guest")) != bClient) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADIUpgradeTest* T = World->SpawnActor<ADIUpgradeTest>(ADIUpgradeTest::StaticClass(), FTransform::Identity, P)) T->Role = R;
}

void ADIUpgradeTest::Pass(const FString& What) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS upgrades:%s"), *What); }

void ADIUpgradeTest::Fail(const FString& What, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED upgrades:%s: %s"), *What, *Why);
	bFailed = true;
	Quit();
}

void ADIUpgradeTest::Quit()
{
	Step = 1000;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIUpgradeTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Step >= 1000) return;
	if (Age > 600.0) { Fail(TEXT("time"), FString::Printf(TEXT("stuck at step %d after 10 minutes"), Step)); return; }
	if (Role == TEXT("guest")) TickGuest();
	else TickHost();
}

void ADIUpgradeTest::TickHost()
{
	UDIUpgradeSubsystem* Sub = UDIUpgradeSubsystem::Get(this);
	UDIContractSubsystem* Money = UDIContractSubsystem::Get(this);
	const DeadIronUpgrades::FCatalogue& C = UDIUpgradeSubsystem::Catalogue();
	const double In = Age - StepAt;
	if (!Sub) { Fail(TEXT("subsystem"), TEXT("no upgrades subsystem")); return; }
	switch (Step)
	{
	case 0:
		// Settled; a guest has joined if hosting.
		if (In < 10.0) return;
		if (Role == TEXT("host"))
		{
			int32 Players = 0;
			for (TActorIterator<ADICharacter> It(GetWorld()); It; ++It) Players += It->GetController() ? 1 : 0;
			if (Players < 2) { if (In > 120.0) Fail(TEXT("joined"), TEXT("no guest after 2 minutes")); return; }
			Pass(TEXT("joined"));
		}
		Next();
		return;
	case 1:
	{
		if (C.All().size() != 41) { Fail(TEXT("catalogue"), FString::Printf(TEXT("%d upgrades, not 41"), int32(C.All().size()))); return; }
		if (Sub->PropCount() == 0) { Fail(TEXT("props"), TEXT("no upgrade props in this level (run Tools/shed/ue_shed.py)")); return; }
		for (const DeadIronUpgrades::FUpgrade& U : C.All())
			if (U.bBuilt && !AllShown(Sub, S(U.Id), false)) { Fail(TEXT("hidden"), S(U.Id) + TEXT(": its props aren't all there and hidden")); return; }
		// What stands in a bought-later upgrade's place (the pit's plates): there and solid.
		for (const TCHAR* Id : {TEXT("inspection_pit")})
		{
			TArray<AActor*> Not = Sub->NotPropsOf(Id);
			bool bUp = Not.Num() > 0;
			for (AActor* A : Not) bUp = bUp && !A->IsHidden() && A->GetActorEnableCollision();
			if (!bUp) { Fail(TEXT("instead"), FString(Id) + TEXT(": nothing standing in its place before it's bought")); return; }
		}
		Pass(FString::Printf(TEXT("hidden %d props"), Sub->PropCount()));
		Next();
		return;
	}
	case 2:
	{
		if (!Money) { Fail(TEXT("purse"), TEXT("no contract subsystem (the purse)")); return; }
		Cost = 0;
		for (const DeadIronUpgrades::FUpgrade& U : C.All()) Cost += U.bBuilt ? U.Price : 0;
		// The settings' Debug button's own call ("max my money"), then everything on sale must be bought.
		Money->HostMaxPurse();
		PurseBefore = Money->Purse();
		if (PurseBefore < Cost) { Fail(TEXT("purse"), FString::Printf(TEXT("paid %d but the purse is %d"), Cost, PurseBefore)); return; }
		{
			// The board's page, built as the board builds it: only what is on sale (nothing that can't be
			// bought is listed), and every one on sale needing nothing yet has its Buy.
			TSharedRef<SDIUpgradesPage> Page = SNew(SDIUpgradesPage).Hands(nullptr).Context(this);
			int32 Free = 0, OnSale = 0;
			for (const DeadIronUpgrades::FUpgrade& U : C.All())
			{
				Free += (U.bBuilt && U.Needs.empty()) ? 1 : 0;
				OnSale += U.bBuilt ? 1 : 0;
			}
			if (Page->Rows() != OnSale || Page->Buyable() != Free) { Fail(TEXT("page"), FString::Printf(TEXT("%d rows (%d on sale), %d to buy (%d)"), Page->Rows(), OnSale, Page->Buyable(), Free)); return; }
			Pass(FString::Printf(TEXT("page %d rows, %d to buy"), Page->Rows(), Page->Buyable()));
		}
		APawn* By = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
		{
			FString No;
			if (Sub->HostBuy(TEXT("df_loop"), By, No)) { Fail(TEXT("needs"), TEXT("the direction-finding loop was sold before the base CB")); return; }
		}
		for (const DeadIronUpgrades::FUpgrade& U : C.All())
		{
			if (!U.bBuilt) continue;
			FString Say;
			if (!Sub->HostBuy(S(U.Id), By, Say)) { Fail(TEXT("buy"), S(U.Id) + TEXT(": ") + Say); return; }
			++Bought;
		}
		FString Say;
		if (Sub->HostBuy(TEXT("workbench"), By, Say)) { Fail(TEXT("buy-twice"), TEXT("the workbench was bought twice")); return; }
		if (PurseBefore - Money->Purse() != Cost) { Fail(TEXT("charged"), FString::Printf(TEXT("the purse went down by %d, not %d"), PurseBefore - Money->Purse(), Cost)); return; }
		Pass(FString::Printf(TEXT("bought %d for %d"), Bought, Cost));
		Next();
		return;
	}
	case 3:
	{
		if (In < 2.0) return;
		for (const DeadIronUpgrades::FUpgrade& U : C.All())
			if (U.bBuilt && !AllShown(Sub, S(U.Id), true)) { Fail(TEXT("shown"), S(U.Id) + TEXT(": its props aren't all shown with collision")); return; }
		for (const TCHAR* Id : {TEXT("inspection_pit")})
			for (AActor* A : Sub->NotPropsOf(Id))
				if (!A->IsHidden() || A->GetActorEnableCollision()) { Fail(TEXT("instead"), FString(Id) + TEXT(": its cover still stands once bought")); return; }
		// The lamps light, and go off with the switch.
		auto LitOf = [&](const FString& Id) {
			int32 N = 0;
			for (AActor* A : Sub->PropsOf(Id))
			{
				TArray<ULightComponent*> L;
				A->GetComponents<ULightComponent>(L);
				for (ULightComponent* Lc : L) N += Lc->IsVisible() ? 1 : 0;
			}
			return N;
		};
		if (LitOf(TEXT("better_lamps")) < 8 || LitOf(TEXT("floodlight")) < 2)
		{
			Fail(TEXT("lit"), FString::Printf(TEXT("tubes %d of 8, floodlights %d of 2 lit"), LitOf(TEXT("better_lamps")), LitOf(TEXT("floodlight"))));
			return;
		}
		// The yard floodlights are on their own switch, beside the shed's: off with it, the tubes still on.
		if (!Sub->YardSwitch()) { Fail(TEXT("yard switch"), TEXT("the floodlights have no switch of their own (a prop tagged DIYardSwitch)")); return; }
		Sub->HostFlipYardLights();
		if (ADIShedLights* Sw = ADIShedLights::Find(this)) Sw->HostSet(false);
		// The hardstanding shows (the person, 2026-12-03: "nothing happened when I upgraded hardstanding"):
		// looking straight down at its middle, the first thing met is its slab, not the yard's ground over it.
		for (AActor* Slab : Sub->PropsOf(TEXT("hardstanding")))
		{
			FVector Mid, Half;
			Slab->GetActorBounds(true, Mid, Half);
			FHitResult Hit;
			FCollisionQueryParams Q(TEXT("UpgradeTestSlab"), true);
			const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Mid + FVector(0, 0, 300), Mid - FVector(0, 0, 100), ECC_Visibility, Q);
			if (!bHit || Hit.GetActor() != Slab)
			{
				// (b27: "StaticMeshActor_1", nothing more to go on: what it is, and how far over the slab's top.)
				const AActor* Met = bHit ? Hit.GetActor() : nullptr;
				FString MetTags;
				if (Met) for (const FName& T : Met->Tags) MetTags += (MetTags.IsEmpty() ? TEXT("") : TEXT(" ")) + T.ToString();
				const UStaticMeshComponent* MC = Met ? Met->FindComponentByClass<UStaticMeshComponent>() : nullptr;
				Fail(TEXT("hardstanding"), FString::Printf(TEXT("looking down at its middle (%s), the first thing met is %s (mesh %s, tags [%s], collision %s) at z %.1f, %.1f cm over the slab's top"),
					*Mid.ToCompactString(), Met ? *Met->GetName() : TEXT("nothing"), MC && MC->GetStaticMesh() ? *MC->GetStaticMesh()->GetName() : TEXT("none"), *MetTags,
					MC ? *MC->GetCollisionProfileName().ToString() : TEXT("-"), bHit ? Hit.ImpactPoint.Z : 0.0, bHit ? Hit.ImpactPoint.Z - (Mid.Z + Half.Z) : 0.0));
				return;
			}
		}
		Pass(TEXT("shown and lit"));
		Next();
		return;
	}
	case 4:
	{
		if (In < 1.0) return;
		if (ADIShedLights::Find(this))
		{
			int32 On = 0;
			for (AActor* A : Sub->PropsOf(TEXT("better_lamps")))
			{
				TArray<ULightComponent*> L;
				A->GetComponents<ULightComponent>(L);
				for (ULightComponent* Lc : L) On += Lc->IsVisible() ? 1 : 0;
			}
			if (On > 0) { Fail(TEXT("switch"), TEXT("the better lamps stayed on with the switch off")); return; }
			int32 Flood = 0;
			for (AActor* A : Sub->PropsOf(TEXT("floodlight")))
			{
				TArray<ULightComponent*> L;
				A->GetComponents<ULightComponent>(L);
				for (ULightComponent* Lc : L) Flood += Lc->IsVisible() ? 1 : 0;
			}
			if (Flood > 0 || Sub->YardLightsOn()) { Fail(TEXT("yard switch"), TEXT("the floodlights stayed on with their own switch off")); return; }
			Sub->HostFlipYardLights();
			ADIShedLights::Find(this)->HostSet(true);
			Pass(TEXT("on the switch"));
		}
		// Faster by their props, not far off.
		TArray<AActor*> Jack = Sub->PropsOf(TEXT("trolley_jack")), Comp = Sub->PropsOf(TEXT("compressor"));
		if (Jack.Num() == 0 || Comp.Num() == 0) { Fail(TEXT("boost"), TEXT("no trolley jack or compressor")); return; }
		const FVector JAt = Jack[0]->GetActorLocation() + FVector(300, 0, 0), CAt = Comp[0]->GetActorLocation() + FVector(0, -400, 0);
		// The air tools want air: none until the compressor is on and full (3 Dec: "needs to be plugged in").
		ADIAirCompressor* Air = ADIAirCompressor::HostEnsure(GetWorld());
		if (!Air) { Fail(TEXT("boost"), TEXT("no compressor actor on the compressor's prop")); return; }
		if (!Air->HasAir() && UDIUpgradeSubsystem::Boost(this, TEXT("tyrePump"), Comp[0]->GetActorLocation()) > 1.01f)
			{ Fail(TEXT("boost"), TEXT("the tyre pump is faster with no air in the compressor")); return; }
		Air->HostTestFill();
		// (The trolley jack is rated by weight now, 20 t, not a faster pump: 3 Dec.)
		const float J = UDIUpgradeSubsystem::Boost(this, TEXT("jackTonnes"), JAt), P = UDIUpgradeSubsystem::Boost(this, TEXT("tyrePump"), CAt);
		const float JFar = UDIUpgradeSubsystem::Boost(this, TEXT("jackTonnes"), JAt + FVector(10000, 0, 0));
		if (J < 19.9f || P < 3.99f || JFar > 1.01f) { Fail(TEXT("boost"), FString::Printf(TEXT("jack %.1f t, pump x%.2f, jack 100 m off %.1f"), J, P, JFar)); return; }
		// The tool board's bolts and the axle stands' four places.
		TArray<AActor*> Board = Sub->PropsOf(TEXT("tool_board")), Stands = Sub->PropsOf(TEXT("axle_stands"));
		if (Board.Num() == 0 || Stands.Num() == 0) { Fail(TEXT("boost"), TEXT("no tool board or axle stands")); return; }
		// (At the board, the tool board's x2 at least; by the impact wrench, its x6 on air.)
		TArray<AActor*> Gun = Sub->PropsOf(TEXT("impact_wrench"));
		if (Gun.Num() == 0) { Fail(TEXT("boost"), TEXT("no impact wrench")); return; }
		const float B = UDIUpgradeSubsystem::Boost(this, TEXT("bolt"), Board[0]->GetActorLocation() + FVector(0, -300, 0));
		const float BGun = UDIUpgradeSubsystem::Boost(this, TEXT("boltOut"), Gun[0]->GetActorLocation() + FVector(-300, 0, 0));
		const float St = UDIUpgradeSubsystem::Boost(this, TEXT("stands"), Stands[0]->GetActorLocation() + FVector(400, 0, 0));
		if (B < 1.99f || BGun < 5.99f || St < 1.99f)
		{
			Fail(TEXT("boost"), FString::Printf(TEXT("bolts x%.2f at the tool board (2 or more), x%.2f by the impact wrench (6), stands x%.2f"), B, BGun, St));
			return;
		}
		// The shed tools: the panel beating kit's dents. (The welder is a machine of its own now, plates welded
		// over holes: Weld/, Docs/Weld.md. The tyre rack went on 2026-12-03: "tyres - do nothing - please remove".)
		auto By = [&](const TCHAR* Id, const TCHAR* What) {
			TArray<AActor*> P = Sub->PropsOf(Id);
			return P.Num() ? UDIUpgradeSubsystem::Boost(this, What, P[0]->GetActorLocation() + FVector(0, -300, 0)) : 0.f;
		};
		const float Dent = By(TEXT("panel_kit"), TEXT("dent"));
		if (Dent < 2.99f) { Fail(TEXT("boost"), FString::Printf(TEXT("dents x%.2f"), Dent)); return; }
		// Out of the weather: the fourth wall's shed and the lean-to keep bare steel from flash-rusting.
		const float Wall = By(TEXT("fourth_wall"), TEXT("dry")), Lean = By(TEXT("lean_to"), TEXT("dry"));
		if (Wall < 3.99f || Lean < 3.99f) { Fail(TEXT("boost"), FString::Printf(TEXT("dry: the fourth wall x%.2f, the lean-to x%.2f"), Wall, Lean)); return; }
		Pass(TEXT("faster by their props"));
		Next();
		return;
	}
	case 5:
	{
		// Every kit kept to hand is there: at its spot, or (one of each, the person 2026-12-03: "creates a new
		// booster pack") already somewhere in the world, as the shed's own supplies lay a jerry, oil and water
		// before any upgrade (build 29 failed on those five: none was laid as one already lay elsewhere).
		int32 Missing = 0;
		FString Which, Elsewhere;
		for (const UDIUpgradeSubsystem::FTap& T : Sub->Taps())
		{
			bool bThere = false, bAny = false;
			for (TActorIterator<ADIKitItem> It(GetWorld()); It && !bThere; ++It)
			{
				if (It->Kind() != T.Kind) continue;
				bAny = true;
				bThere = FVector::Dist(It->GetActorLocation(), T.At) < 150.0;
			}
			if (!bThere && bAny) Elsewhere += T.Kind.ToString() + TEXT(" ");
			else if (!bThere) { ++Missing; Which += T.Kind.ToString() + TEXT(" "); }
		}
		if (Missing == 0 && !Elsewhere.IsEmpty()) { UE_LOG(LogDeadIron, Log, TEXT("upgrade test: to hand already, elsewhere: %s"), *Elsewhere); }
		if (Missing > 0) { if (In > 25.0) Fail(TEXT("to-hand"), TEXT("not laid: ") + Which); return; }
		if (Sub->Taps().Num() < 8) { Fail(TEXT("to-hand"), FString::Printf(TEXT("only %d spots"), Sub->Taps().Num())); return; }
		// Every jerry can gone (lost out on a job): only then is another laid. (Carried off, none is: one of each.)
		for (TActorIterator<ADIKitItem> It(GetWorld()); It; ++It)
			if (It->Kind() == FName(TEXT("jerry"))) It->Destroy();
		TakenKind = FName(TEXT("jerry"));
		Pass(FString::Printf(TEXT("to-hand %d"), Sub->Taps().Num()));
		Next();
		return;
	}
	case 6:
	{
		for (const UDIUpgradeSubsystem::FTap& T : Sub->Taps())
			if (T.Kind == TakenKind)
				for (TActorIterator<ADIKitItem> It(GetWorld()); It; ++It)
					if (It->Kind() == T.Kind && FVector::Dist(It->GetActorLocation(), T.At) < 150.0)
					{
						if (In < 4.0) { Fail(TEXT("laid-again"), TEXT("laid again before 5 s")); return; }
						if (ChargerPhase == 0) Pass(TEXT("laid-again"));
						// Then the battery charger: a flat pair clamped, switched on, charging on its display.
						if (ChargerStep() && !bFailed) Next();
						return;
					}
		if (In > 15.0) Fail(TEXT("laid-again"), TEXT("the jerry can wasn't laid again"));
		return;
	}
	case 7:
	{
		APawn* Me = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
		TArray<AActor*> Radio = Sub->PropsOf(TEXT("radio")), Stove = Sub->PropsOf(TEXT("wall_clock"));
		ADIWeather* Wx = ADIWeather::Get(this);
		if (!Me || Radio.Num() == 0 || Stove.Num() == 0 || !Wx) { Fail(TEXT("use"), TEXT("no player, radio, wall clock or weather")); return; }
		FString Say;
		// (In front of it, out from the wall its back is to, as ADIShedRadio faces: on the office desk since 2026-12-09.)
		FVector RadioMid, RadioHalf;
		Radio[0]->GetActorBounds(true, RadioMid, RadioHalf);
		const FVector RadioOut = (RadioMid - Radio[0]->GetActorLocation()).GetSafeNormal2D();
		Me->SetActorLocation(Radio[0]->GetActorLocation() + RadioOut * 150.0 + FVector(0.0, 0.0, 60.0), false, nullptr, ETeleportType::TeleportPhysics);
		// The radio: on (the forecast first), the next station, off; its actor stands on the prop.
		const ADIUpgradeState* RSt = ADIUpgradeState::Find(this);
		if (!Sub->HostUse(TEXT("radio"), Me, Say) || Say.IsEmpty() || !RSt || !RSt->RadioOn()) { Fail(TEXT("forecast"), TEXT("the radio didn't come on with the forecast: ") + Say); return; }
		Pass(TEXT("forecast: ") + Say.Left(80));
		const int32 WasStation = RSt->RadioStation();
		Say.Reset();
		if (!Sub->HostUse(TEXT("radio:next"), Me, Say) || RSt->RadioStation() == WasStation) { Fail(TEXT("radio"), TEXT("E didn't tune to the next station: ") + Say); return; }
		bool bRadioActor = false;
		for (TActorIterator<ADIShedRadio> It(GetWorld()); It; ++It) bRadioActor = bRadioActor || It->Prop() == Radio[0];
		Say.Reset();
		Sub->HostUse(TEXT("radio"), Me, Say);
		if (!bRadioActor || RSt->RadioOn()) { Fail(TEXT("radio"), bRadioActor ? TEXT("it didn't switch off") : TEXT("no radio stands on the shed_radio prop")); return; }
		Pass(TEXT("radio: on, the next station, off"));
		// The parts washer: a dirty part laid by it comes out clean.
		if (TArray<AActor*> Washer = Sub->PropsOf(TEXT("parts_washer")); Washer.Num())
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const FVector By = Washer[0]->GetActorLocation() + FVector(0, -120, 40);
			ADILoosePart* Part = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(By), SP);
			FDIPartFinish Dirty;
			Dirty.Grime = 0.6f;
			if (Part) Part->HostInit(TEXT("ranger"), TEXT("upgrades_test_part"), LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), 10.f, Dirty);
			Me->SetActorLocation(Washer[0]->GetActorLocation() + FVector(0, -200, 60), false, nullptr, ETeleportType::TeleportPhysics);
			// (Laid in its tray, its pump on and scrubbed past 80 %: the rest comes off. 3 Dec 2026: "parts need to
			// be placed in the tray".)
			ADIPartsWasher* Wa = ADIPartsWasher::HostEnsure(GetWorld());
			FString Why;
			const bool bLaid = Wa && Part && Wa->HostLay(Part, Why) && Wa->InTray() == Part;
			if (Wa && !Wa->PumpOn()) Wa->HostSwitch();
			if (bLaid) Wa->HostScrubbed(Part, 0.5f);
			const bool bHalf = Part && Part->Finish().Grime > 0.5f;
			if (bLaid) Wa->HostScrubbed(Part, 0.85f);
			const bool bWashed = bLaid && bHalf && Part->Finish().Grime <= 0.01f;
			if (Wa && Wa->PumpOn()) Wa->HostSwitch();
			if (Part) Part->Destroy();
			if (!Wa) { Fail(TEXT("wash"), TEXT("no parts washer actor on its prop")); return; }
			if (!bLaid) { Fail(TEXT("wash"), TEXT("a part wouldn't go in the parts washer's tray: ") + Why); return; }
			if (!bWashed) { Fail(TEXT("wash"), TEXT("scrubbed past 80% in the parts washer's tray, the part is still dirty (or came clean at 50%)")); return; }
			Pass(TEXT("wash (laid in the tray, clean at 80%)"));
		}
		else { Fail(TEXT("wash"), TEXT("no parts washer")); return; }
		// The tyre changer: a worn, perished wheel laid on it, clamped, beads broken, old off, new on, blown up, let go:
		// a good wheel (the person, 7 Dec 2026: tyres wear and the changer puts new ones on).
		if (TArray<AActor*> Changer = Sub->PropsOf(TEXT("tyre_changer")); Changer.Num())
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ADILoosePart* Wheel = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(Changer[0]->GetActorLocation() + FVector(0, -120, 40)), SP);
			if (Wheel)
			{
				Wheel->HostInit(TEXT("ranger"), TEXT("wheel2"), LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")), 30.f, FDIPartFinish());
				TArray<FDIPartFault> Worn;
				FDIPartFault A, B;
				A.Name = TEXT("tread"), A.Amount = 0.95f;
				B.Name = TEXT("perished"), B.Amount = 0.5f;
				Worn.Add(A), Worn.Add(B);
				Wheel->HostSetRecord(0.f, Worn);
			}
			ADITyreChanger* Ch = ADITyreChanger::HostEnsure(GetWorld());
			FString Why;
			const bool bLaid = Ch && Wheel && Ch->HostLay(Wheel, Why) && Ch->OnTable() == Wheel;
			const bool bEarly = bLaid && !Ch->HostButton(2, 1.f, Why);   // (Turn before it's clamped: nothing)
			// Clamp; Bead 3 s; Turn 4 s (off); Turn 4 s (on); Inflate 3 s; Clamp.
			const int32 Seq[6] = {0, 1, 2, 2, 3, 0};
			bool bAll = bLaid;
			for (int32 B = 0; B < 6 && bAll; ++B)
				for (int32 Tick = 0; Tick < 20 && bAll; ++Tick)
				{
					const int32 Was = Ch->Step();
					bAll = Ch->HostButton(Seq[B], 0.5f, Why);
					if (Ch->Step() != Was) break;
				}
			const bool bGood = bAll && Wheel->FaultOf(TEXT("tread")) <= 0.f && Wheel->FaultOf(TEXT("perished")) <= 0.f && Wheel->FaultOf(TEXT("noTyre")) <= 0.f
				&& Ch->Step() == int32(DeadIronBench::Tyres::EStep::Laid);
			if (Wheel) Wheel->Destroy();
			if (!Ch) { Fail(TEXT("tyres"), TEXT("no tyre changer actor on its prop")); return; }
			if (!bLaid) { Fail(TEXT("tyres"), TEXT("a wheel wouldn't go on the tyre changer: ") + Why); return; }
			if (!bEarly) { Fail(TEXT("tyres"), TEXT("Turn worked before the wheel was clamped")); return; }
			if (!bGood) { Fail(TEXT("tyres"), TEXT("clamp, bead, turn, turn, inflate, clamp didn't leave a good wheel: ") + Why); return; }
			Pass(TEXT("tyres (a bald, perished wheel through the changer: a good wheel)"));
		}
		else { Fail(TEXT("tyres"), TEXT("no tyre changer")); return; }
		// The wash-down bay: its pressure washer works (Washer/: plugged in, its gun taken, the jet held on a truck;
		// the whole of it is -DIWashTest's), standing with its machine.
		if (TArray<AActor*> Bay = Sub->PropsOf(TEXT("wash_bay")); Bay.Num())
		{
			bool bWasher = false;
			if (UDIWashSubsystem* Wash = UDIWashSubsystem::Get(this))
				for (ADIPressureWasher* W : Wash->Washers())
					bWasher = bWasher || (W->IsInUse() && Bay.Contains(W->MachineOf()));
			if (!bWasher) { Fail(TEXT("washer"), TEXT("the wash bay's pressure washer has no washer with it (Washer/UDIWashSubsystem)")); return; }
			Pass(TEXT("washer: the wash bay's pressure washer is ready to plug in"));
		}
		else { Fail(TEXT("washer"), TEXT("no wash-down bay")); return; }
		// The wall clock: anyone at it puts the estate's clock on an hour, or on a day at the same hour.
		Say.Reset();
		Wx->SetClockHour(22.0);
		Me->SetActorLocation(Stove[0]->GetActorLocation() + FVector(150, 0, 60), false, nullptr, ETeleportType::TeleportPhysics);
		if (!Sub->HostUse(TEXT("wall_clock"), Me, Say) || FMath::Abs(Wx->ClockHour() - 23.0) > 0.05)
		{
			Fail(TEXT("clock"), FString::Printf(TEXT("on an hour from 22:00, the clock reads %.2f: %s"), Wx->ClockHour(), *Say));
			return;
		}
		const int32 DayWas = Wx->GetClock().DayOfYear(DeadIronSim::EstateCalendar());
		if (!Sub->HostUse(TEXT("wall_clock:day"), Me, Say) || Wx->GetClock().DayOfYear(DeadIronSim::EstateCalendar()) == DayWas || FMath::Abs(Wx->ClockHour() - 23.0) > 0.05)
		{
			Fail(TEXT("clock"), FString::Printf(TEXT("on a day from day %d at 23:00, it is day %d at %.2f: %s"), DayWas, Wx->GetClock().DayOfYear(DeadIronSim::EstateCalendar()), Wx->ClockHour(), *Say));
			return;
		}
		Pass(TEXT("clock: ") + Say.Left(80));
		Next();
		return;
	}
	case 8:
	{
		if (In < 1.0) return;
		// The save.
		const FString Text = Sub->SaveText();
		DeadIronUpgrades::FOwned Back;
		Back.Load(UDIUpgradeSubsystem::Catalogue(), TCHAR_TO_UTF8(*Text));
		if (Back.Ids() != Sub->Owned().Ids()) { Fail(TEXT("save"), TEXT("the save's text loads back different")); return; }
		Pass(FString::Printf(TEXT("save %d"), int32(Back.Ids().size())));
		Next();
		return;
	}
	case 9:
	{
		// The fourth wall's roller doors (Docs/RollerDoors.md): the west one, clear of the truck bay.
		TArray<ADIRollerDoor*> Doors = ADIRollerDoor::All(this);
		if (Doors.Num() != 2) { Fail(TEXT("doors"), FString::Printf(TEXT("%d roller doors, not 2 (no DIRollerDoors marker? run Tools/shed/ue_shed.py)"), Doors.Num())); return; }
		ADIRollerDoor* D = Doors[0]->Index() == 0 ? Doors[0] : Doors[1];
		APawn* Me = GetWorld()->GetFirstPlayerController()->GetPawn();
		if (!Me) { Fail(TEXT("doors"), TEXT("no player")); return; }
		const double Run = DeadIronRollerDoor::RunSeconds;
		const double At = Age - PhaseAt;
		auto Phase = [this](int32 P) { DoorPhase = P; PhaseAt = Age; };
		auto Put = [Me](const FVector& Where) { Me->SetActorLocation(Where, false, nullptr, ETeleportType::TeleportPhysics); };
		const FVector Under = D->DoorwayMid() - FVector(0.0, 0.0, 5.0);
		FString Say, What;
		switch (DoorPhase)
		{
		case 0:
			if (In < 1.0) return;
			MeWas = Me->GetActorLocation();
			if (!D->Working() || D->IsHidden()) { Fail(TEXT("doors"), TEXT("bought, but the door isn't there")); return; }
			if (!D->Door().IsOpen() || D->IsSolid()) { Fail(TEXT("doors"), TEXT("it doesn't start up and open")); return; }
			if (D->HostBlocked(&What)) { Fail(TEXT("doors"), TEXT("something in the west doorway before it starts: ") + What); return; }
			if (!D->HostPress(Me, Say)) { Fail(TEXT("door-down"), TEXT("refused: ") + Say); return; }
			Phase(1);
			return;
		case 1:
			if (At < Run + 1.5) return;
			if (!D->Door().IsShut()) { Fail(TEXT("door-down"), FString::Printf(TEXT("not shut after %.0f s (%.2f up)"), Run + 1.5, D->Door().Up)); return; }
			if (!D->IsSolid()) { Fail(TEXT("door-down"), TEXT("shut, but players walk through it")); return; }
			if (D->SlatsDrawn() < 40) { Fail(TEXT("door-down"), FString::Printf(TEXT("shut, but only %d slats drawn"), D->SlatsDrawn())); return; }
			if (D->TruckCircles() == 0) { Fail(TEXT("door-down"), TEXT("shut, but trucks drive through it")); return; }
			Pass(FString::Printf(TEXT("door-down %d slats, %d truck circles"), D->SlatsDrawn(), D->TruckCircles()));
			if (!D->HostPress(Me, Say)) { Fail(TEXT("door-up"), TEXT("refused: ") + Say); return; }
			Phase(2);
			return;
		case 2:
			if (At < Run + 1.5) return;
			if (!D->Door().IsOpen() || D->IsSolid() || D->TruckCircles() != 0) { Fail(TEXT("door-up"), TEXT("not back up and open")); return; }
			Pass(TEXT("door-up"));
			Put(Under);
			Phase(3);
			return;
		case 3:
			if (At < 0.5) return;
			if (D->HostPress(Me, Say) || !D->Door().IsOpen()) { Fail(TEXT("door-refuses"), TEXT("it started down on a player in the doorway")); return; }
			Pass(TEXT("door-refuses: ") + Say);
			Put(MeWas);
			Phase(4);
			return;
		case 4:
			if (At < 0.5) return;
			if (!D->HostPress(Me, Say)) { Fail(TEXT("door-reverses"), TEXT("refused with the doorway clear: ") + Say); return; }
			Phase(5);
			return;
		case 5:
			if (At < 3.0) return;
			Put(Under);
			Phase(6);
			return;
		case 6:
			if (At < 0.5) return;
			if (D->Door().Dir <= 0 || D->Door().Up < 0.3) { Fail(TEXT("door-reverses"), FString::Printf(TEXT("it kept coming down on a player (%.2f up, going %d)"), D->Door().Up, D->Door().Dir)); return; }
			Pass(TEXT("door-reverses"));
			Put(MeWas);
			Phase(7);
			return;
		default:
			if (!D->Door().IsOpen())
			{
				if (At > Run + 2.0) Fail(TEXT("door-reverses"), TEXT("not back up after turning round"));
				return;
			}
			Pass(TEXT("doors"));
			Next();
			break;
		}
		return;
	}
	case 10:
		// Give the guest time to see it all, then done.
		if (Role == TEXT("host") && In < 30.0) return;
		Pass(TEXT("host-done"));
		Quit();
		return;
	default:
		return;
	}
}

bool ADIUpgradeTest::ChargerStep()
{
	// (The person, 0.11.0: pick up the cable ends, put them on the battery, switch it on, the display shows the charge.)
	APawn* Me = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
	UDIChargerHands* Hands = Me ? Me->FindComponentByClass<UDIChargerHands>() : nullptr;
	ADIBatteryCharger* Ch = ADIBatteryCharger::HostEnsure(GetWorld());
	const auto Bad = [this](const FString& Why) {
		Fail(TEXT("charger"), Why);
		return true;
	};
	if (!Me || !Hands) return Bad(TEXT("the player has no charger hands"));
	if (!Ch || !Ch->Prop()) return Bad(TEXT("no battery charger on its prop once the upgrade is owned"));
	switch (ChargerPhase)
	{
	case 0:
	{
		// A pair 40% charged on the floor a metre in front of the charger, the player beside it.
		const FVector Front = Ch->Middle() + (Ch->SwitchAt() - Ch->Middle()).GetSafeNormal2D() * 110.0;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIUpgradeTestCharger), false, Me);
		const double Floor = GetWorld()->LineTraceSingleByChannel(Hit, Front, Front - FVector(0, 0, 300), ECC_WorldStatic, Q) ? Hit.ImpactPoint.Z : Front.Z - 100.0;
		ADIKitItem* Pair = ADIKitItem::SpawnKind(GetWorld(), TEXT("batteries"), FTransform(FVector(Front.X, Front.Y, Floor + 20.0)));
		if (!Pair) return Bad(TEXT("couldn't lay a pair of batteries"));
		ADIBatteryCharger::HostSetCharge(Pair, 40.f);
		Pair->HostStandAt(FVector(Front.X, Front.Y, Floor), 0.f);
		ChargerPair = Pair;
		Me->SetActorLocation(FVector(Front.X, Front.Y, Me->GetActorLocation().Z) + (Front - Ch->Middle()).GetSafeNormal2D() * 80.0, false, nullptr, ETeleportType::TeleportPhysics);
		if (Ch->Reading() != TEXT("OFF") && !Ch->IsOn()) return Bad(TEXT("off, its display doesn't read OFF"));
		Hands->ServerTakeClamps();
		ChargerPhase = 1;
		ChargerAt = Age;
		return false;
	}
	case 1:
		if (Age - ChargerAt < 0.5) return false;
		if (Ch->Clamps() != EDIChargerClamps::Hand || Ch->ClampHolder() != Me) return Bad(TEXT("the clamps weren't taken in hand (hands not empty?)"));
		Hands->ServerClampOn(ChargerPair.Get());
		ChargerPhase = 2;
		ChargerAt = Age;
		return false;
	case 2:
		if (Age - ChargerAt < 0.5) return false;
		if (Ch->Clamps() != EDIChargerClamps::Battery || Ch->Charging() != ChargerPair.Get()) return Bad(TEXT("the clamps didn't go on the pair"));
		if (FMath::Abs(ADIBatteryCharger::ChargeOf(ChargerPair.Get()) - 40.f) > 0.5f) return Bad(TEXT("the pair charged with the charger switched off"));
		if (!Ch->IsOn()) Hands->ServerSwitch();
		ChargerPhase = 3;
		ChargerAt = Age;
		return false;
	case 3:
	{
		if (Age - ChargerAt < 6.0) return false;
		const float Now = ADIBatteryCharger::ChargeOf(ChargerPair.Get());
		if (!Ch->IsOn() || Now < 43.f) return Bad(FString::Printf(TEXT("switched on and clamped for 6 s, the pair is at %.1f%% (from 40)"), Now));
		if (Ch->Reading() != FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Now)) && Ch->Reading() != FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Now) - 1) && Ch->Reading() != FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Now) + 1))
			return Bad(FString::Printf(TEXT("its display reads %s with the pair at %.1f%%"), *Ch->Reading(), Now));
		Hands->ServerPark();
		Hands->ServerSwitch();
		if (ChargerPair.IsValid()) ChargerPair->Destroy();
		Pass(FString::Printf(TEXT("charger (a pair clamped and switched on went from 40%% to %.0f%% in 6 s, shown on its display)"), Now));
		ChargerPhase = 4;
		return true;
	}
	default:
		return true;
	}
}

void ADIUpgradeTest::TickGuest()
{
	UDIUpgradeSubsystem* Sub = UDIUpgradeSubsystem::Get(this);
	if (!Sub) return;
	const DeadIronUpgrades::FCatalogue& C = UDIUpgradeSubsystem::Catalogue();
	int32 Built = 0, Seen = 0;
	FString NotYet;
	for (const DeadIronUpgrades::FUpgrade& U : C.All())
	{
		if (!U.bBuilt) continue;
		++Built;
		if (Sub->Owns(S(U.Id)) && AllShown(Sub, S(U.Id), true)) ++Seen;
		else NotYet += S(U.Id) + TEXT(" ");
	}
	// (The fourth wall's two roller doors, shown here too.)
	int32 Doors = 0;
	for (const ADIRollerDoor* D : ADIRollerDoor::All(this)) Doors += D->IsHidden() ? 0 : 1;
	if (Doors != 2) NotYet += FString::Printf(TEXT("roller doors (%d of 2) "), Doors);
	if (Seen == Built && Built > 0 && Doors == 2)
	{
		Pass(FString::Printf(TEXT("guest-sees %d"), Seen));
		Pass(TEXT("guest-done"));
		Quit();
	}
	else if (Age > 300.0) Fail(TEXT("guest-sees"), TEXT("not shown here: ") + NotYet);
}
