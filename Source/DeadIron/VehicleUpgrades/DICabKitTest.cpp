#include "VehicleUpgrades/DICabKitTest.h"

#include "Camera/CameraActor.h"
#include "DeadIron.h"
#include "Dash/DIDashSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Vehicle/Cab.h"
#include "Sim/Vehicle/Truck.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckLamps.h"
#include "VehicleUpgrades/DICabMist.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DITeardownComponent.h"

namespace DICabKitTestDetail
{
const FName Kit(TEXT("upg_tyrePressureKit")), Air(TEXT("upg_compressor")), Horns(TEXT("upg_airHorns"));
const FName Tilt(TEXT("upg_tiltGauge")), OilT(TEXT("upg_oilTempGauge")), Wade(TEXT("upg_wadeGauge"));
const FName Heater(TEXT("upg_heaterDemister")), Wireless(TEXT("upg_wirelessSet")), Lockers(TEXT("upg_lockers")), Rack(TEXT("upg_roofRack"));
const FName Search(TEXT("upg_searchlight")), Beacons(TEXT("upg_amberBeacons"));
const FName Spots(TEXT("upg_spotLamps")), Floods(TEXT("upg_floodLamps")), Bar(TEXT("upg_roofLampBar")), Work(TEXT("upg_workLamps"));
// Each picture: its name, the lamp sets on her for it, and whether it looks back at her tail.
struct FShot
{
	const TCHAR* Name;
	TArray<FName> On;
	bool bBehind;
};
const TArray<FShot>& Shots()
{
	static const TArray<FShot> S = {
		{TEXT("headlamps"), {}, false},
		{TEXT("spotLamps"), {Spots}, false},
		{TEXT("floodLamps"), {Floods}, false},
		{TEXT("roofLampBar"), {Bar}, false},
		{TEXT("workLamps"), {Work}, true},
	};
	return S;
}
} // namespace DICabKitTestDetail

using namespace DICabKitTestDetail;

ADICabKitTest::ADICabKitTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADICabKitTest::StartIfAsked(UWorld* World)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("DICabKitTest"))) return;
	if (!World || World->GetNetMode() == NM_Client || TActorIterator<ADICabKitTest>(World)) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	World->SpawnActor<ADICabKitTest>(ADICabKitTest::StaticClass(), FTransform::Identity, P);
}

void ADICabKitTest::Pass(const FString& What) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS cabkit:%s"), *What); }

void ADICabKitTest::Fail(const FString& What, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED cabkit:%s: %s"), *What, *Why);
	Quit();
}

void ADICabKitTest::Quit()
{
	Step = 1000;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADICabKitTest::OnlyLamps(const TArray<FName>& Keep)
{
	ADITruck* T = Her.Get();
	UDITeardownComponent* Tear = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	if (!Tear) return;
	for (const FName P : {Spots, Floods, Bar, Work})
	{
		const bool bWant = Keep.Contains(P);
		if (bWant && Tear->IsGone(P)) Tear->HostPutOn(P);
		else if (!bWant && !Tear->IsGone(P))
		{
			ADILoosePart* Out = nullptr;
			Tear->HostTakeOff(P, false, Out);
			if (Out) Out->Destroy();
		}
	}
}

void ADICabKitTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Step >= 1000) return;
	if (Age > 600.0) { Fail(TEXT("time"), FString::Printf(TEXT("stuck at step %d after 10 minutes"), Step)); return; }
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	const double In = Age - StepAt;
	ADITruck* T = Her.Get();
	UDITeardownComponent* Tear = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronSim::TruckSim* Sim = T ? T->Sim() : nullptr;
	switch (Step)
	{
	case 0:
	{
		if (In < 10.0 || !Me) return;
		FString Said;
		Her = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), Me, &Said);
		if (!Her.IsValid()) { Fail(TEXT("order"), TEXT("no Ranger stood: ") + Said); return; }
		Next();
		return;
	}
	case 1:
		if (!T || !Tear || !Tear->HasStarted() || !Sim || In < 3.0) { if (In > 30.0) Fail(TEXT("order"), TEXT("the Ranger's teardown hadn't started after 30 s")); return; }
		if (T->Seat() && T->Seat()->Find("ctis")) { Fail(TEXT("order"), TEXT("a bare Ranger already has a tyre pressure valve")); return; }
		if (Sim->Spec().Ctis.On) { Fail(TEXT("order"), TEXT("a bare Ranger already has tyre pressure control")); return; }
		for (const FName P : {Kit, Air, Horns, Spots, Floods, Bar, Work, Tilt, OilT, Wade, Heater, Wireless, Lockers, Rack})
			if (!Tear->IsGone(P)) { Fail(TEXT("order"), TEXT("she came with ") + P.ToString() + TEXT(" on")); return; }
		Pass(TEXT("order"));
		Tear->HostPutOn(Kit);
		Next();
		return;
	case 2:
	{
		// The kit alone: its valve in her cab, saying what it lacks, and her tuning untouched.
		if (In < 1.5) return;
		const DeadIronSim::CabControl* V = T->Seat() ? T->Seat()->Find("ctis") : nullptr;
		if (!V) { Fail(TEXT("valve"), TEXT("the kit is on but there's no tyre pressure valve in her cab")); return; }
		const DeadIronSim::V3 Off = V->At - T->Seat()->Eye;
		if (Off.Length() > 1.0) { Fail(TEXT("valve"), FString::Printf(TEXT("the valve is %.2f m from her driver's eye"), Off.Length())); return; }
		if (T->Sim()->Spec().Ctis.On) { Fail(TEXT("valve"), TEXT("the kit works with no compressor on her")); return; }
		Pass(FString::Printf(TEXT("valve %.2f m from her driver's eye, idle without air"), Off.Length()));
		Tear->HostPutOn(Air);
		Next();
		return;
	}
	case 3:
		if (In < 1.5) return;
		if (!T->HasOwnSim() || !T->Sim()->Spec().Ctis.On || !T->Sim()->Spec().HasAir)
		{
			if (In > 6.0) Fail(TEXT("air"), TEXT("with the compressor on, her own sim has no air or tyre pressure control"));
			return;
		}
		Pass(TEXT("air"));
		if (!T->Board(Me)) { Fail(TEXT("seat"), TEXT("couldn't get in")); return; }
		Next();
		return;
	case 4:
		if (In < 1.0) return;
		T->TestControls().Ctis = -1;   // (the valve at DOWN, as her driver's drag sets it)
		Next();
		return;
	case 5:
	{
		const DeadIronSim::TruckState* St = T->SimState();
		const double P = St && !St->Wheels.empty() ? St->Wheels[0].Pressure : 1.0;
		if (P > 0.7) { if (In > 20.0) Fail(TEXT("tyres-down"), FString::Printf(TEXT("her tyres at %.2f of road pressure after 20 s at DOWN"), P)); return; }
		Pass(FString::Printf(TEXT("tyres-down %.2f of road pressure, from her seat"), P));
		T->TestControls().Ctis = 0;
		Tear->HostPutOn(Horns);
		Next();
		return;
	}
	case 6:
		if (In < 1.5) return;
		if (!T->Sim()->Spec().Horn.Air) { if (In > 6.0) Fail(TEXT("horns"), TEXT("air horns on, but her horn isn't")); return; }
		Pass(TEXT("horns"));
		// Night, dry, and her lamp sets on (spot and flood lamps share her bumper's top: one set at a time).
		GEngine->Exec(W, TEXT("di.Weather dry 2"));
		GEngine->Exec(W, TEXT("di.Clock 23"));
		OnlyLamps({Spots, Bar, Work});
		Next();
		return;
	case 7:
	{
		if (In < 2.0) return;
		FDITruckControls& C = T->TestControls();
		C.bMaster = true;
		C.bLights = true;
		C.bWorkLights = true;
		C.bStarter = false;
		Next();
		return;
	}
	case 8:
	{
		if (In < 2.0) return;
		const UDITruckLamps* L = T->FindComponentByClass<UDITruckLamps>();
		int32 Want = 0;
		for (const FDIUpgradeBeam& B : T->UpgradeBeams()) Want += B.Part == Spots || B.Part == Bar || B.Part == Work ? 1 : 0;
		if (!L || Want == 0 || L->UpgradeBeamsLit() != Want || L->WorkBeamsLit() < 1)
		{
			if (In > 6.0) Fail(TEXT("lamps-lit"), FString::Printf(TEXT("%d of her %d upgrade lamps shine (%d work lamps)"), L ? L->UpgradeBeamsLit() : 0, Want, L ? L->WorkBeamsLit() : 0));
			return;
		}
		Pass(FString::Printf(TEXT("lamps-lit %d upgrade lamps, %d of them work lamps"), L->UpgradeBeamsLit(), L->WorkBeamsLit()));
		ChargeBefore = T->SimState() ? T->SimState()->Systems.Charge : 0.0;
		Next();
		return;
	}
	case 9:
	{
		if (In < 20.0) return;
		const double Now = T->SimState() ? T->SimState()->Systems.Charge : 0.0;
		if (T->ShownRunning() || ChargeBefore - Now < 0.001)
		{
			Fail(TEXT("lamps-drain"), FString::Printf(TEXT("20 s lit with the engine off took %.4f of her charge"), ChargeBefore - Now));
			return;
		}
		Pass(FString::Printf(TEXT("lamps-drain %.4f of her charge in 20 s, engine off"), ChargeBefore - Now));
		Shot = 0;
		Next();
		return;
	}
	case 10:
	{
		// Each set's picture: only it on her (her headlamps always), from above and behind her looking
		// down the road ahead (the work lamps: from ahead, looking back at her tail).
		if (Shot >= Shots().Num()) { Step = 13; StepAt = Age; return; }
		const FShot& S = Shots()[Shot];
		OnlyLamps(S.On);
		const FTransform F = T->GetActorTransform();
		const FVector Fwd = -F.GetUnitAxis(EAxis::Y);   // (her nose is her -Y: Vehicle/DITruckFrame.h)
		const FVector From = T->GetActorLocation() + FVector(0, 0, 450) - Fwd * (S.bBehind ? -1400.0 : 900.0);
		const FVector To = T->GetActorLocation() + Fwd * (S.bBehind ? -600.0 : 2500.0);
		if (!Cam) Cam = W->SpawnActor<ACameraActor>(From, (To - From).Rotation());
		else Cam->SetActorLocationAndRotation(From, (To - From).Rotation());
		if (PC && Cam) PC->SetViewTargetWithBlend(Cam, 0.f);
		Next();
		return;
	}
	case 11:
		if (In < 3.0) return;
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("cabkit_night_%s.png"), Shots()[Shot].Name), false, false);
		Next();
		return;
	case 12:
		if (In < 2.0) return;
		Pass(FString::Printf(TEXT("night-%s"), Shots()[Shot].Name));
		++Shot;
		Step = 10;
		StepAt = Age;
		return;
	case 13:
	{
		// (V4 part 2) Back in her cab on a wet night: her gauges, heater and demister, wireless set,
		// lockers and roof rack go on.
		if (PC) PC->SetViewTarget(T);
		GEngine->Exec(W, TEXT("di.Weather heavy 2"));
		for (const FName P : {Tilt, OilT, Wade, Heater, Wireless, Lockers, Rack}) Tear->HostPutOn(P);
		Next();
		return;
	}
	case 14:
	{
		if (In < 2.0) return;
		const UDIDashSubsystem* Dash = UDIDashSubsystem::Get(this);
		const int32 Gauges = Dash ? Dash->UpgradeGaugeCount(T) : 0;
		// (She stands near level: the tilt gauge near its middle; no water: the wading gauge at nought.)
		const float TiltAt = Dash ? Dash->UpgradeGaugeShare(T, 6) : -1.f;
		const float WadeAt = Dash ? Dash->UpgradeGaugeShare(T, 8) : -1.f;
		if (Gauges != 3 || FMath::Abs(TiltAt - 0.5f) > 0.15f || WadeAt < 0.f || WadeAt > 0.1f)
		{
			if (In > 8.0) Fail(TEXT("gauges"), FString::Printf(TEXT("%d of 3 gauges on her pods; tilt at %.2f, wading at %.2f of their scales"), Gauges, TiltAt, WadeAt));
			return;
		}
		Pass(FString::Printf(TEXT("gauges 3 on her pods; tilt at %.2f, wading at %.2f of their scales"), TiltAt, WadeAt));
		Next();
		return;
	}
	case 15:
	{
		if (!T->HasOwnSim() || T->Sim()->Spec().Cooling.Heater <= 0.0 || T->Sim()->Spec().RadioBearing >= 1.0)
		{
			if (In > 6.0) Fail(TEXT("heater-wireless"), TEXT("with the heater and wireless set on, her own sim has no heater or sharper bearing"));
			return;
		}
		const DeadIronSim::CabControl* H = T->Seat() ? T->Seat()->Find("heater") : nullptr;
		if (!H) { Fail(TEXT("heater-wireless"), TEXT("no heater switch in her cab")); return; }
		Pass(FString::Printf(TEXT("heater-wireless heater %.2f, bearing x%.2f, switch %.2f m from her eye"), T->Sim()->Spec().Cooling.Heater, T->Sim()->Spec().RadioBearing, (H->At - T->Seat()->Eye).Length()));
		const UDICabMistSubsystem* Mist = UDICabMistSubsystem::Get(this);
		ChargeBefore = Mist ? Mist->MistOf(T) : 0.0;
		Next();
		return;
	}
	case 16:
	{
		// Someone in her on a wet night: her glass mists.
		if (In < 20.0) return;
		const UDICabMistSubsystem* Mist = UDICabMistSubsystem::Get(this);
		const float Now = Mist ? Mist->MistOf(T) : -1.f;
		if (Now - ChargeBefore < 0.02)
		{
			Fail(TEXT("mist"), FString::Printf(TEXT("20 s in her on a wet night: her mist went from %.3f to %.3f"), ChargeBefore, Now));
			return;
		}
		// (0.8.0: misted panes went to 0.6 opaque a face and her windscreen filled white with the sky.)
		const float Pane = Mist->PaneOpacityOf(T);
		if (Pane > float(Mist->GetTuning().PaneMost) + 0.001f)
		{
			Fail(TEXT("mist"), FString::Printf(TEXT("her misted glass drawn %.2f opaque a face (at most %.2f, or it whites out)"), Pane, Mist->GetTuning().PaneMost));
			return;
		}
		Pass(FString::Printf(TEXT("mist %.3f to %.3f in 20 s on a wet night, her panes at most %.2f opaque a face"), ChargeBefore, Now, Pane));
		T->TestControls().bHeater = true;
		Next();
		return;
	}
	case 17:
		if (In < 2.0) return;
		if (!T->AppliedControls().bHeater) { if (In > 6.0) Fail(TEXT("heater-on"), TEXT("her heater switch didn't reach her")); return; }
		Pass(TEXT("heater-on"));
		Next();
		return;
	case 18:
	{
		// (0.13.0 playtest) A searchlight and amber beacons on her roof, each on its own switch: the searchlight
		// turned to her right and a little up, as her driver's look sets it.
		T->TestControls().bHeater = false;
		for (const FName P : {Search, Beacons}) Tear->HostPutOn(P);
		GEngine->Exec(W, TEXT("di.Weather dry 2"));
		FDITruckControls& C = T->TestControls();
		C.bMaster = true;
		C.bSearchlight = true;
		C.bBeacons = true;
		T->bTestAim = true;
		C.SearchYaw = 90;
		C.SearchTilt = 6;
		Next();
		return;
	}
	case 19:
	{
		if (In < 2.0) return;
		const UDITruckLamps* L = T->FindComponentByClass<UDITruckLamps>();
		// (60 degrees a second: round to her right in a second and a half.)
		const bool bTurned = L && FMath::Abs(L->SearchYawShown() - 90.f) < 3.f && FMath::Abs(L->SearchTiltShown() - 6.f) < 2.f;
		if (!L || !L->SearchLit() || !L->BeaconsLit() || !bTurned)
		{
			if (In > 8.0)
				Fail(TEXT("search-beacons"), FString::Printf(TEXT("searchlight %s, turned to %.0f / %.0f deg (asked 90 / 6); beacons %s"), L && L->SearchLit() ? TEXT("lit") : TEXT("dark"),
					L ? L->SearchYawShown() : 0.f, L ? L->SearchTiltShown() : 0.f, L && L->BeaconsLit() ? TEXT("turning") : TEXT("dark")));
			return;
		}
		Pass(FString::Printf(TEXT("search-beacons searchlight lit and turned to %.0f / %.0f deg, beacons turning"), L->SearchYawShown(), L->SearchTiltShown()));
		// Its picture: from behind and to her left, the beam across to her right, the beacons sweeping.
		const FTransform F = T->GetActorTransform();
		const FVector Fwd = -F.GetUnitAxis(EAxis::Y), Right = F.GetUnitAxis(EAxis::X);
		const FVector From = T->GetActorLocation() + FVector(0, 0, 400) - Fwd * 1100.0 - Right * 700.0;
		const FVector To = T->GetActorLocation() + Right * 1500.0;
		if (!Cam) Cam = W->SpawnActor<ACameraActor>(From, (To - From).Rotation());
		else Cam->SetActorLocationAndRotation(From, (To - From).Rotation());
		if (PC && Cam) PC->SetViewTargetWithBlend(Cam, 0.f);
		Next();
		return;
	}
	case 20:
		if (In < 3.0) return;
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("cabkit_night_search_beacons.png"), false, false);
		Next();
		return;
	case 21:
		if (In < 2.0) return;
		Pass(TEXT("night-search-beacons"));
		Pass(TEXT("done"));
		Next();
		return;
	case 22:
		if (In > 2.0) Quit();
		return;
	default:
		return;
	}
}
