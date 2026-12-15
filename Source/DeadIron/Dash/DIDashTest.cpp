// The cab dials' and driving panel's hands-off check (DIDashTest.h).
#include "Dash/DIDashTest.h"

#include "DeadIron.h"
#include "Camera/PlayerCameraManager.h"
#include "Dash/DIDashSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixSubsystem.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/Cab.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Workshop/DITeardownComponent.h"

ADIDashTest::ADIDashTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIDashTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIDashTest"))) return;
	for (TActorIterator<ADIDashTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADIDashTest>()) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: dash on %s"), *World->GetMapName()); }
}

void ADIDashTest::Pass(const FString& Name) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Name); }

void ADIDashTest::Fail(const FString& Name, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Name, *Why);
	Quit();
}

void ADIDashTest::Quit()
{
	bDone = true;
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIDashTest::Shot(const FString& Name)
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("DashTest");
	IFileManager::Get().MakeDirectory(*Dir, true);
	FScreenshotRequest::RequestScreenshot(Dir / (Name + TEXT(".png")), true, false);   // (with the HUD)
	UE_LOG(LogDeadIron, Display, TEXT("dash: picture %s"), *(Dir / (Name + TEXT(".png"))));
}

float ADIDashTest::Swung(const ADITruck* T, const FString& Id, const FQuat& Before) const
{
	FQuat Now;
	if (!T || !T->LeverTurnNow(Id, Now)) return -1.f;
	return float(Now.AngularDistance(Before));
}

void ADIDashTest::Next(EStep S)
{
	Step = S;
	StepAge = 0.0;
	bShot = false;
	Sub = 0;
}

bool ADIDashTest::PanelSays(const TArray<FString>& Want, FString& Why) const
{
	const UDIDashSubsystem* D = UDIDashSubsystem::Get(this);
	if (!D) { Why = TEXT("no dash subsystem"); return false; }
	const TArray<FString>& Said = D->LastCells();
	for (const FString& W : Want)
		if (!Said.Contains(W))
		{
			Why = FString::Printf(TEXT("wanted \"%s\"; it says: %s"), *W, Said.Num() ? *FString::Join(Said, TEXT(", ")) : TEXT("nothing (not drawn)"));
			return false;
		}
	return true;
}

bool ADIDashTest::PanelCentred(FString& Why) const
{
	const UDIDashSubsystem* D = UDIDashSubsystem::Get(this);
	FVector2D Size(0.0, 0.0);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
	if (!D || Size.X <= 0.0) { Why = TEXT("no viewport"); return false; }
	const FBox2D B = D->LastPanel();
	const double Mid = (B.Min.X + B.Max.X) * 0.5;
	if (!B.bIsValid || FMath::Abs(Mid - Size.X * 0.5) > Size.X * 0.01 || B.Max.Y < Size.Y * 0.8)
	{
		Why = FString::Printf(TEXT("the panel spans x %.0f..%.0f, y %.0f..%.0f on a %.0f x %.0f screen"), B.Min.X, B.Max.X, B.Min.Y, B.Max.Y, Size.X, Size.Y);
		return false;
	}
	return true;
}

void ADIDashTest::LookAtDial(int32 Dial)
{
	// In the cab the look is the controller's rotation taken relative to her nose (Vehicle/DITruck CabFrame).
	ADITruck* T = Truck.Get();
	const UDIDashSubsystem* D = UDIDashSubsystem::Get(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	FVector Middle, Tip;
	if (!T || !D || !PC || !PC->PlayerCameraManager || !D->NeedleWorld(T, Dial, Middle, Tip)) return;
	const FVector Dir = T->GetActorQuat().Inverse().RotateVector(Middle - PC->PlayerCameraManager->GetCameraLocation());
	const FRotator R = Dir.Rotation();
	PC->SetControlRotation(FRotator(R.Pitch, FRotator::NormalizeAxis(R.Yaw + 90.f), 0.f));
}

void ADIDashTest::LookAtDesign(const FVector& World)
{
	// As LookAtDial: the look relative to her nose.
	ADITruck* T = Truck.Get();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!T || !PC || !PC->PlayerCameraManager) return;
	const FVector Dir = T->GetActorQuat().Inverse().RotateVector(World - PC->PlayerCameraManager->GetCameraLocation());
	const FRotator R = Dir.Rotation();
	PC->SetControlRotation(FRotator(R.Pitch, FRotator::NormalizeAxis(R.Yaw + 90.f), 0.f));
}

void ADIDashTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > Timeout) return Fail(TEXT("dash"), FString::Printf(TEXT("timed out at step %d"), int32(Step)));
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	UDIDashSubsystem* Dash = UDIDashSubsystem::Get(this);
	if (!Dash) return Fail(TEXT("dash"), TEXT("no dash subsystem"));
	ADITruck* T = Truck.Get();
	FString Why;

	switch (Step)
	{
	case EStep::Settle:
	{
		if (StepAge < 3.0) return;
		ADICharacter* M = PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
		if (!M)
		{
			if (StepAge > 25.0) return Fail(TEXT("dash"), TEXT("no player character"));
			return;
		}
		Me = M;
		return Next(EStep::Truck);
	}
	case EStep::Truck:
	{
		ADICharacter* M = Me.Get();
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
		if (!M || !Trucks) return Fail(TEXT("dash:fitted"), TEXT("no character or no trucks on this map"));
		if (!T)
		{
			const FName Kind = TEXT("ranger");
			for (int32 R = 0; R < 5 && !T; ++R)
				for (int32 I = 0; I < 12 && !T; ++I)
				{
					const float Yaw = M->GetActorRotation().Yaw + I * 30.f;
					const FVector At = M->GetActorLocation() + FRotator(0.f, Yaw, 0.f).Vector() * (700.f + R * 500.f);
					if (Trucks->ClearFor(Kind, At, Yaw + 90.f)) T = Trucks->Spawn(Kind, At, Yaw + 90.f);
				}
			if (!T) return Fail(TEXT("dash:fitted"), TEXT("nowhere clear to stand a truck"));
			// (A healthy one, so she starts.)
			if (UDIFixSubsystem* F = UDIFixSubsystem::Get(this)) F->HostFitOutAs(T, TEXT("healthy"));
			Truck = T;
			return;
		}
		if (StepAge < 3.0) return;
		if (!Dash->HasDials(T, Why))
		{
			if (StepAge > 10.0) return Fail(TEXT("dash:fitted"), Why);
			return;
		}
		Pass(TEXT("dash:fitted five dials and three lamps on her dash"));
		return Next(EStep::Seat);
	}
	case EStep::Seat:
	{
		if (!T) return Fail(TEXT("dash:panel"), TEXT("the truck went"));
		if (!bShot)
		{
			if (!T->Board(Me.Get())) return Fail(TEXT("dash:panel"), TEXT("couldn't get in"));
			bShot = true;
			return;
		}
		if (StepAge < 2.0) return;
		T->TestView(true);
		return Next(EStep::Panel);
	}
	case EStep::Panel:
	{
		if (!T) return Fail(TEXT("dash:panel"), TEXT("the truck went"));
		if (StepAge < 1.5) return;
		if (!PanelSays({TEXT("SPEED 0 MPH"), TEXT("GEAR N"), TEXT("RATIO HIGH"), TEXT("DRIVE 2WD"), TEXT("DIFF OPEN"), TEXT("HANDBRAKE ON")}, Why)) return Fail(TEXT("dash:panel"), Why);
		if (!PanelCentred(Why)) return Fail(TEXT("dash:panel"), Why);
		Pass(TEXT("dash:panel centred: N, HIGH, 2WD, OPEN, ON"));
		FDITruckControls& C = T->TestControls();
		C.Range = 0;
		C.bFourWD = true;
		C.bDiffLock = true;
		C.bHandbrake = false;
		return Next(EStep::Switches);
	}
	case EStep::Switches:
	{
		if (!T) return Fail(TEXT("dash:switches"), TEXT("the truck went"));
		if (StepAge < 1.5) return;
		if (!PanelSays({TEXT("RATIO LOW"), TEXT("DRIVE 4WD"), TEXT("DIFF LOCKED"), TEXT("HANDBRAKE OFF")}, Why)) return Fail(TEXT("dash:switches"), Why);
		Pass(TEXT("dash:switches LOW, 4WD, LOCKED, OFF"));
		// Back as she was, the master on.
		FDITruckControls& C = T->TestControls();
		C.Range = 1;
		C.bFourWD = false;
		C.bDiffLock = false;
		C.bHandbrake = true;
		C.bMaster = true;
		return Next(EStep::Mouse);
	}
	case EStep::Mouse:
	{
		// The person (30 Nov 2026): "hold for all knobs, gear knob, high ration, 4WD, Diff... Holding on to the
		// steering wheel is the same - hold LClick and drag mouse."
		if (!T) return Fail(TEXT("dash:mouse"), TEXT("the truck went"));
		const DeadIronSim::CabSeat* S = T->Seat();
		const DeadIronSim::CabControl* Range = S ? S->Find("range") : nullptr;
		if (!S || !Range || !S->Wheel.bHas) return Fail(TEXT("dash:mouse"), TEXT("no range lever or wheel in her seat (Data/Vehicles/cabs.json)"));
		auto World = [T](const DeadIronSim::V3& P) { return T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(P)); };
		const DeadIronDash::GripTuning Tune;
		switch (Sub)
		{
		case 0:   // look at the range lever (its knob where it stands), and take it
		{
			DeadIronSim::CabControl Now = *Range;
			T->CabControlNow("range", Now);
			LookAtDesign(World(Now.At));
		}
			if (StepAge < 1.0) return;
			if (!T->AimedCabControl() || T->AimedCabControl()->Id != "range")
				return Fail(TEXT("dash:mouse"), FString::Printf(TEXT("looking at the range lever, the dot is on %s"), T->AimedCabControl() ? UTF8_TO_TCHAR(T->AimedCabControl()->Label.c_str()) : TEXT("nothing")));
			bRangeLever = T->LeverTurnNow(TEXT("range"), RangeBefore);
			T->TestGrip(true);
			++Sub, StepAge = 0.0;
			return;
		case 1:   // dragged back
			if (StepAge < 0.3) return;
			if (T->CabGripped() != TEXT("range")) return Fail(TEXT("dash:mouse"), TEXT("the click didn't take the range lever in hand"));
			T->TestGrip(true, FVector2D(0.0, Tune.Notch * 1.5));
			++Sub, StepAge = 0.0;
			return;
		case 2:   // let go
			if (StepAge < 0.3) return;
			T->TestGrip(false);
			++Sub, StepAge = 0.0;
			return;
		case 3:
			if (StepAge < 0.3) return;
			if (T->TestControls().Range != 0) return Fail(TEXT("dash:mouse"), TEXT("the range lever dragged back didn't go into LOW"));
			if (!T->CabGripped().IsEmpty()) return Fail(TEXT("dash:mouse"), TEXT("let go, the lever is still in hand"));
			Pass(TEXT("dash:mouse range lever held and dragged back: LOW"));
			// The person (30 Nov 2026): "the levers that I click on should move".
			if (!bRangeLever) return Fail(TEXT("dash:lever-moves"), TEXT("her range lever has no mesh of its own (vehicle.json levers; Tools/vehicles/ue_import_vehicles.py)"));
			{
				const float By = Swung(T, TEXT("range"), RangeBefore);
				if (By < 0.3f) return Fail(TEXT("dash:lever-moves"), FString::Printf(TEXT("the range lever dragged into LOW, but its mesh swung only %.2f rad"), By));
				Pass(FString::Printf(TEXT("dash:lever-moves range lever's mesh swung %.2f rad into LOW"), By));
			}
			StepAge = 0.0;
			++Sub;
			return;
		case 4:   // the wheel's rim at ten o'clock
			LookAtDesign(World(S->Wheel.Rim(-0.8)));
			if (StepAge < 1.0) return;
			T->TestGrip(true);
			++Sub, StepAge = 0.0;
			return;
		case 5:
			if (StepAge < 0.3) return;
			if (T->CabGripped() != TEXT("wheel")) return Fail(TEXT("dash:mouse"), TEXT("looking at the wheel's rim, a click didn't take it"));
			T->TestGrip(true, FVector2D(0.5 / Tune.Steer, 0.0));
			++Sub, StepAge = 0.0;
			return;
		case 6:
			if (StepAge < 0.3) return;
			T->TestGrip(false);
			++Sub, StepAge = 0.0;
			return;
		default:
		{
			if (StepAge < 0.3) return;
			const float Steer = T->TestControls().Steer;
			if (Steer < 0.3f) return Fail(TEXT("dash:mouse"), FString::Printf(TEXT("the wheel dragged right steers %.2f"), Steer));
			Pass(FString::Printf(TEXT("dash:mouse wheel held and dragged right: steering %.2f"), Steer));
			T->TestPedals(0.f, 0.f, 0.f);
			T->TestControls().Steer = 0.f;
			T->TestControls().Range = 1;
			return Next(EStep::Levers);
		}
		}
	}
	case EStep::Levers:
	{
		// Every lever's mesh turns as it is set: the gear stick, range, front axle, diff lock, handbrake, hand
		// throttle, AIR; the winch lever while the mouse holds it back (it springs to its middle).
		if (!T) return Fail(TEXT("dash:levers"), TEXT("the truck went"));
		FDITruckControls& C = T->TestControls();
		switch (Sub)
		{
		case 0:
			if (StepAge < 1.0) return;   // (the range lever back in HIGH)
			LeverBefore.Reset();
			for (const FString& Id : T->LeverIds())
			{
				FQuat Q;
				if (T->LeverTurnNow(Id, Q)) LeverBefore.Add(Id, Q);
			}
			if (LeverBefore.Num() < 5) return Fail(TEXT("dash:levers"), FString::Printf(TEXT("she has %d levers of her own (vehicle.json levers; imported?)"), LeverBefore.Num()));
			C.Gear = 2;
			C.Range = 0;
			C.bFourWD = !C.bFourWD;
			C.bDiffLock = !C.bDiffLock;
			C.bHandbrake = !C.bHandbrake;
			C.HandThrottle = 1.f;
			C.Ctis = 1;
			// (Her dash switches move too, Docs/CabInteriors.md: the ones that don't stop or start her.)
			C.bLights = !C.bLights;
			C.bCabLight = !C.bCabLight;
			C.bWipers = !C.bWipers;
			C.bWorkLights = !C.bWorkLights;
			C.bSearchlight = !C.bSearchlight;
			C.bBeacons = !C.bBeacons;
			++Sub, StepAge = 0.0;
			return;
		case 1:
		{
			if (StepAge < 1.0) return;
			TArray<FString> Still, Moved;
			for (const TPair<FString, FQuat>& B : LeverBefore)
			{
				if (B.Key == TEXT("winch") || B.Key.StartsWith(TEXT("lever"))) continue;
				// (Not set here: the master switch, the engine stop and the starter, which would stop or start her;
				// a pull knob slides rather than turns.)
				if (B.Key == TEXT("master") || B.Key == TEXT("stop") || B.Key == TEXT("starter") || B.Key == TEXT("heater")) continue;
				float Cm = 0.f;
				if (T->LeverSlideNow(B.Key, Cm))
				{
					if (Cm < 0.3f) Still.Add(FString::Printf(TEXT("%s (slid %.1f cm)"), *B.Key, Cm));
					else Moved.Add(FString::Printf(TEXT("%s %.1f cm"), *B.Key, Cm));
					continue;
				}
				const float By = Swung(T, B.Key, B.Value);
				if (By < 0.1f) Still.Add(FString::Printf(TEXT("%s (swung %.2f rad)"), *B.Key, By));
				else Moved.Add(FString::Printf(TEXT("%s %.2f"), *B.Key, By));
			}
			C.Gear = 0;
			C.Range = 1;
			C.bFourWD = !C.bFourWD;
			C.bDiffLock = !C.bDiffLock;
			C.bHandbrake = !C.bHandbrake;
			C.HandThrottle = 0.f;
			C.Ctis = 0;
			C.bLights = !C.bLights;
			C.bCabLight = !C.bCabLight;
			C.bWipers = !C.bWipers;
			C.bWorkLights = !C.bWorkLights;
			C.bSearchlight = !C.bSearchlight;
			C.bBeacons = !C.bBeacons;
			if (!Still.IsEmpty()) return Fail(TEXT("dash:levers"), TEXT("set, these levers' meshes didn't move: ") + FString::Join(Still, TEXT(", ")));
			Pass(TEXT("dash:levers meshes turned as set: ") + FString::Join(Moved, TEXT(", ")));
			if (!LeverBefore.Contains(TEXT("winch"))) return Next(EStep::Door);
			++Sub, StepAge = 0.0;
			return;
		}
		case 2:   // look at the winch lever, and take it
		{
			const DeadIronSim::CabSeat* S = T->Seat();
			const DeadIronSim::CabControl* W = S ? S->Find("winch") : nullptr;
			if (!W) return Fail(TEXT("dash:levers"), TEXT("a winch lever but no place to click it (Data/Vehicles/cabs.json)"));
			DeadIronSim::CabControl Now = *W;
			T->CabControlNow("winch", Now);
			LookAtDesign(T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(Now.At)));
			if (StepAge < 1.0) return;
			{
				FQuat Q;
				T->LeverTurnNow(TEXT("winch"), Q);
				LeverBefore.Add(TEXT("winch"), Q);
			}
			T->TestGrip(true);
			++Sub, StepAge = 0.0;
			return;
		}
		case 3:
			if (StepAge < 0.3) return;
			if (T->CabGripped() != TEXT("winch")) return Fail(TEXT("dash:levers"), TEXT("looking at the winch lever, a click didn't take it"));
			T->TestGrip(true, FVector2D(0.0, DeadIronDash::GripTuning().Notch * 1.5));
			++Sub, StepAge = 0.0;
			return;
		default:
		{
			if (StepAge < 0.6) return;
			const float By = Swung(T, TEXT("winch"), LeverBefore.FindRef(TEXT("winch")));
			T->TestGrip(false);
			if (By < 0.2f) return Fail(TEXT("dash:levers"), FString::Printf(TEXT("the winch lever held back, but its mesh swung only %.2f rad"), By));
			Pass(FString::Printf(TEXT("dash:levers winch lever's mesh held back %.2f rad"), By));
			return Next(EStep::Door);
		}
		}
	}
	case EStep::Door:
	{
		// Her driver's door from the seat (Docs/CabDoors.md): looked at, a click opens it, the next shuts it.
		const UDITeardownComponent* TD = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
		const DeadIronWorkshop::Register* R = TD ? TD->Reg() : nullptr;
		if (!R || !TD->HasStarted())
		{
			if (StepAge > 10.0) return Fail(TEXT("dash:door"), TEXT("her teardown (her parts register) isn't ready"));
			return;
		}
		FName Door;
		for (const DeadIronWorkshop::Place& P : R->Places)
			if (P.Drawn == DeadIronWorkshop::EDrawn::Door && P.Label.rfind("Driver", 0) == 0) Door = FName(UTF8_TO_TCHAR(P.Id.c_str()));
		const UStaticMeshComponent* M = Door.IsNone() ? nullptr : T->PartMesh(Door);
		if (!M) return Fail(TEXT("dash:door"), TEXT("she has no driver's door drawn"));
		// (Its middle where it is drawn now, shut or swung open, a little low: its inside panel, under the glass.)
		LookAtDesign(M->Bounds.Origin - FVector(0.0, 0.0, M->Bounds.BoxExtent.Z * 0.3));
		const bool bWantOpen = Sub < 2;
		switch (Sub)
		{
		case 0:
		case 2:
			if (StepAge < (Sub == 0 ? 1.0 : 2.0)) return;
			if (T->AimedCabDoor() != Door)
				return Fail(TEXT("dash:door"), FString::Printf(TEXT("looking at her %s door from the seat, the look took %s"), bWantOpen ? TEXT("shut") : TEXT("open"),
					T->AimedCabDoor().IsNone() ? TEXT("nothing") : *T->AimedCabDoor().ToString()));
			T->TestGrip(true);
			++Sub, StepAge = 0.0;
			return;
		case 1:
		case 3:
			if (StepAge < 0.3) return;
			T->TestGrip(false);
			if (StepAge < 1.0) return;
			if (TD->IsOpen(Door) != bWantOpen) return Fail(TEXT("dash:door"), FString::Printf(TEXT("a click on her driver's door didn't %s it"), bWantOpen ? TEXT("open") : TEXT("shut")));
			if (Sub == 1) Shot(TEXT("door_open"));
			Pass(FString::Printf(TEXT("dash:door %s %s by a click from the seat"), *Door.ToString(), bWantOpen ? TEXT("opened") : TEXT("shut")));
			if (Sub == 3) return Next(EStep::Volts);
			++Sub, StepAge = 0.0;
			return;
		default:
			return Next(EStep::Volts);
		}
	}
	case EStep::Volts:
	{
		if (!T) return Fail(TEXT("dash:volts"), TEXT("the truck went"));
		LookAtDial(2);
		if (StepAge < 3.0) return;
		const float V = Dash->NeedleShare(T, 2);
		if (!Dash->PanelLit(T)) return Fail(TEXT("dash:volts"), TEXT("the master switch is on but her faces aren't lit"));
		if (V < 0.35f) return Fail(TEXT("dash:volts"), FString::Printf(TEXT("the volts needle stands at %.2f of its scale (a healthy 24 V is 0.5)"), V));
		Pass(FString::Printf(TEXT("dash:volts needle at %.2f, faces lit"), V));
		T->TestControls().bStarter = true;
		return Next(EStep::Revs);
	}
	case EStep::Revs:
	{
		if (!T) return Fail(TEXT("dash:revs"), TEXT("the truck went"));
		LookAtDial(4);
		if (T->ShownRunning()) T->TestControls().bStarter = false;
		else if (StepAge > 12.0) return Fail(TEXT("dash:revs"), TEXT("she wouldn't start in 12 s"));
		if (!T->ShownRunning() || StepAge < 6.0) return;
		const float Revs = Dash->NeedleShare(T, 4), Oil = Dash->NeedleShare(T, 0);
		if (Revs < 0.1f) return Fail(TEXT("dash:revs"), FString::Printf(TEXT("running at %.0f rpm but the rev counter's needle stands at %.2f"), T->ShownRpm(), Revs));
		if (Oil < 0.05f) return Fail(TEXT("dash:revs"), FString::Printf(TEXT("running but the oil needle stands at %.2f"), Oil));
		if (!bShot)
		{
			Shot(TEXT("dash_cab"));
			bShot = true;
			return;
		}
		if (StepAge < 7.0) return;
		Pass(FString::Printf(TEXT("dash:revs rev counter at %.2f (%.0f rpm), oil at %.2f"), Revs, T->ShownRpm(), Oil));
		T->TestView(false);
		return Next(EStep::Outside);
	}
	case EStep::Outside:
	{
		if (!T) return Fail(TEXT("dash:outside"), TEXT("the truck went"));
		if (StepAge < 2.0) return;
		if (!PanelSays({TEXT("GEAR N"), TEXT("RATIO HIGH"), TEXT("HANDBRAKE ON")}, Why)) return Fail(TEXT("dash:outside"), Why);
		if (!PanelCentred(Why)) return Fail(TEXT("dash:outside"), Why);
		if (!bShot)
		{
			Shot(TEXT("dash_outside"));
			bShot = true;
			return;
		}
		if (StepAge < 3.0) return;
		Pass(TEXT("dash:outside the panel centred from behind her too"));
		// Turned round to her side and left alone.
		if (PC) PC->SetControlRotation(FRotator(-10.f, FRotator::NormalizeAxis((T->GetActorQuat() * FVector(0.f, -1.f, 0.f)).Rotation().Yaw + 120.f), 0.f));
		T->TestLooked();
		return Next(EStep::Chase);
	}
	case EStep::Chase:
	{
		if (!T || !PC) return Fail(TEXT("dash:chase"), TEXT("the truck went"));
		const float Behind = (T->GetActorQuat() * FVector(0.f, -1.f, 0.f)).Rotation().Yaw;
		const float Off = FMath::Abs(FRotator::NormalizeAxis(PC->GetControlRotation().Yaw - Behind));
		if (StepAge < 1.5 && Off < 100.f) return Fail(TEXT("dash:chase"), FString::Printf(TEXT("turned 120 degrees round her, it came back to %.0f within %.1f s: too soon"), Off, StepAge));
		if (StepAge < 10.0) return;
		if (Off > 15.f)
			return Fail(TEXT("dash:chase"), FString::Printf(TEXT("left 10 s, the camera is still %.0f degrees round from behind her (still for %.1f s; turned by the mouse %d times, the pad %d times; in the cab view: %s)"),
				Off, T->LookIdle(), T->MouseLooks(), T->PadLooks(), T->InCabView() ? TEXT("yes") : TEXT("no")));
		Pass(FString::Printf(TEXT("dash:chase back behind her (%.0f degrees off) after being turned round and left"), Off));
		Pass(TEXT("dash"));
		Step = EStep::Done;
		return Quit();
	}
	default: return;
	}
}
