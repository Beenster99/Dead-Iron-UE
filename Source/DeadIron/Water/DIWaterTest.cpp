// The water's hands-off check (DIWaterTest.h).
#include "Water/DIWaterTest.h"

#include "DeadIron.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Sim/Water/EstateWater.h"
#include "Fix/DIFixComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Map/DIEstate.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "EngineUtils.h"
#include "Water/DIWaterBodies.h"
#include "Water/DIWaterRipples.h"
#include "Water/DIWaterSound.h"
#include "Water/DIWaterSpray.h"
#include "Water/DIWaterSubsystem.h"

ADIWaterTest::ADIWaterTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	bReplicates = false;
}

bool ADIWaterTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DIWaterTest")); }

void ADIWaterTest::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADIWaterTest::Fail(const FString& Step, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
	Quit();
}

void ADIWaterTest::Quit()
{
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIWaterTest::CheckMatch()
{
	// Over and round the yard's ford (Saddell Water, a Water plugin river), every 2 m out to 16 m: where the
	// sim has water and a river body is drawn, the two surfaces agree within 1 cm (Tools/water/water_bodies.py
	// keeps the river's points on the sim's own line to 5 mm).
	bMatchDone = true;
	// (A failure here is logged, not the end: the ford's other checks still run.)
	auto Fail = [](const TCHAR* Step, const FString& Why) { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), Step, *Why); };
	ADIWaterBodies* WB = ADIWaterBodies::Find(this);
	const DeadIronSim::IWater* W = UDIWaterSubsystem::WaterOf(this);
	if (!WB || WB->BodyCount() == 0) return Fail(TEXT("water:match"), TEXT("no Water plugin bodies in the level (run Tools/water/ue_build_water_bodies.py, or the estate builder)"));
	if (!W) return Fail(TEXT("water:match"), TEXT("no sim water"));
	int32 N = 0;
	double Worst = 0.0;
	FVector WorstAt = FordAt;
	for (int32 I = -8; I <= 8; ++I)
		for (int32 J = -8; J <= 8; ++J)
		{
			const FVector P = FordAt + FVector(I * 200.0, J * 200.0, 0.0);
			DeadIronSim::WaterHere H;
			if (!W->At(P.X / 100.0, P.Y / 100.0, H) || H.Depth < 0.05) continue;
			double Z = 0.0;
			if (!WB->DrawnSurface(P, Z)) continue;
			const double D = FMath::Abs(Z - H.Surface * 100.0);
			++N;
			if (D > Worst) Worst = D, WorstAt = P;
		}
	if (N < 10) return Fail(TEXT("water:match"), FString::Printf(TEXT("only %d points of the ford have both drawn and felt water (want 10)"), N));
	if (Worst > 1.0) return Fail(TEXT("water:match"), FString::Printf(TEXT("the drawn river is %.1f cm off the water the trucks wade in, at %s (%d points)"), Worst, *WorstAt.ToString(), N));
	Pass(FString::Printf(TEXT("water:match %d points at the ford, worst %.2f cm"), N, Worst));
}

// How far past the ford's middle she is, cm (- short of it): along the way into it on the near side,
// along the way out of it on the far side (the way bends at the ford).
double ADIWaterTest::PastFord(const FVector& At) const
{
	// How far along the way she is from the ford's middle, cm: - on the way in, + on the way out. Measured
	// along whichever leg she is nearer: the yard's way turns nearly a right angle at the ford, and judged
	// by the way out alone her start was already "past" it (build 17: she was steered straight for the
	// far side from the first second, skirted the ford on the bank, and her mid-ford look came 18.6 m short).
	auto SegDist = [](const FVector& P, const FVector& A, const FVector& B) {
		const FVector2D Ab(B.X - A.X, B.Y - A.Y), Ap(P.X - A.X, P.Y - A.Y);
		const double L2 = Ab.SizeSquared();
		const double T = L2 > 1.0 ? FMath::Clamp(FVector2D::DotProduct(Ap, Ab) / L2, 0.0, 1.0) : 0.0;
		return (Ap - Ab * T).Size();
	};
	const FVector Out = (To - FordAt).GetSafeNormal2D(), Into = (FordAt - From).GetSafeNormal2D();
	const FVector R(At.X - FordAt.X, At.Y - FordAt.Y, 0.0);
	if (SegDist(At, From, FordAt) <= SegDist(At, FordAt, To)) return FMath::Min(0.0, FVector::DotProduct(R, Into));
	return FMath::Max(0.0, FVector::DotProduct(R, Out));
}

bool ADIWaterTest::FindWay()
{
	// The yard's ford: the ford track's crossing of Saddell Water nearest the yard (features.json).
	const UDIWaterSubsystem* S = UDIWaterSubsystem::Get(this);
	const DeadIronSim::FEstateWater* W = S ? S->Estate() : nullptr;
	const ADIEstate* Estate = ADIEstate::Find(this);
	if (!W || !Estate || W->Fords.empty()) return false;
	const double Yx = 3060.0, Yz = -1870.0;   // the yard (Docs/Map.md)
	const DeadIronSim::FWaterFord* F = nullptr;
	for (const DeadIronSim::FWaterFord& Fo : W->Fords)
		if (!F || FMath::Square(Fo.X - Yx) + FMath::Square(Fo.Z - Yz) < FMath::Square(F->X - Yx) + FMath::Square(F->Z - Yz)) F = &Fo;
	DeadIronSim::Json J;
	std::string Err;
	const FString Path = Estate->DataDir() / TEXT("features.json");
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err)) return false;
	const DeadIronSim::Json* Ways = J.Get("ways");
	if (!Ways || !Ways->IsArray()) return false;
	// Along that way's line: the point nearest the ford, then 18 m back and 22 m on.
	for (const DeadIronSim::Json& Way : Ways->A)
	{
		if (Way.Str("id") != F->Way) continue;
		const DeadIronSim::Json* L = Way.Get("line");
		if (!L || L->Size() < 2) continue;
		TArray<FVector2D> P;
		for (const DeadIronSim::Json& Q : L->A) P.Add(FVector2D(Q.At(0), Q.At(1)));
		int32 K = 0;
		for (int32 I = 1; I < P.Num(); ++I)
			if (FVector2D::DistSquared(P[I], FVector2D(F->X, F->Z)) < FVector2D::DistSquared(P[K], FVector2D(F->X, F->Z))) K = I;
		auto Walk = [&](int32 Dir, double Metres) {
			int32 I = K;
			double Gone = 0;
			while (I + Dir >= 0 && I + Dir < P.Num() && Gone < Metres) Gone += FVector2D::Distance(P[I], P[I + Dir]), I += Dir;
			return P[I];
		};
		// Whichever end is the yard's side is where she starts.
		FVector2D A = Walk(-1, 18.0), B = Walk(+1, 22.0);
		if (FVector2D::DistSquared(B, FVector2D(Yx, Yz)) < FVector2D::DistSquared(A, FVector2D(Yx, Yz))) A = Walk(+1, 18.0), B = Walk(-1, 22.0);
		auto Up = [&](const FVector2D& Q) { return FVector(Q.X * 100.0, Q.Y * 100.0, Estate->GroundZ(FVector(Q.X * 100.0, Q.Y * 100.0, 0.0))); };
		From = Up(A);
		To = Up(B);
		FordAt = FVector(F->X * 100.0, F->Z * 100.0, F->Water * 100.0);
		return true;
	}
	return false;
}

void ADIWaterTest::Watch()
{
	// The player on the bank, 9 m to the side of the ford and a little back, looking at it.
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ACharacter* Me = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	const ADIEstate* Estate = ADIEstate::Find(this);
	if (!PC || !Me || !Estate) return;
	const FVector Along = (To - From).GetSafeNormal2D();
	const FVector Side(-Along.Y, Along.X, 0.0);
	FVector Stand = FordAt + Side * 900.0 - Along * 300.0;
	Stand.Z = Estate->GroundZ(Stand) + 100.0;
	Me->SetActorLocation(Stand, false, nullptr, ETeleportType::TeleportPhysics);
	PC->SetControlRotation((FordAt - (Stand + FVector(0, 0, 70))).Rotation());
}

void ADIWaterTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (bHeld && FPlatformTime::Seconds() - PicStartAt > 5.0)
	{
		// (The world held still for the ripple pictures never stays so: whatever stopped them, it runs on.)
		UE_LOG(LogDeadIron, Warning, TEXT("water test: the world held still at picture step %d for 5 s: let go"), PicStep);
		UGameplayStatics::SetGlobalTimeDilation(this, PicDilation);
		bHeld = false;
		if (PicStep < PicDone) PicWhy = FString::Printf(TEXT("the pictures stopped at step %d"), PicStep), PicStep = PicDone;
	}
	const double In = Age - StageAt;
	auto Next = [&](int32 S) { Stage = S, StageAt = Age; };
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	ADIWaterRipples* Ripples = ADIWaterRipples::Find(this);
	switch (Stage)
	{
	case 0:   // the estate, its water and a player
		if (Age > 120.0) return Fail(TEXT("water:setup"), TEXT("no estate water after 2 minutes (is this the Estate level?)"));
		if (In < 5.0 || !Trucks || !Ripples || !FindWay() || !GetWorld()->GetFirstPlayerController() || !GetWorld()->GetFirstPlayerController()->GetPawn()) return;
		if (!bClearDone) return Next(10);   // first, the plain burn: clear water over its bed
		if (!bMatchDone) CheckMatch();
		{
			const FVector D = FordAt - From;   // (the way bends at the ford: she faces the ford)
			// (Spawn's yaw is where her nose heads (Vehicle/DITruckFrame SimYawOf: Unreal's +X turned by it), not
			// her actor's yaw: 9 Dec, her nose came out square across the way, and the check below turned her away.)
			const float Yaw = (float)D.Rotation().Yaw;
			Truck = Trucks->Spawn(TEXT("ranger"), From + FVector(0, 0, 60), Yaw);
			// The worst place: heavy rain over the ford, and nothing capping the frame rate.
			// (Q2 lighting check) -DIWaterTestClock=<hour> and -DIWaterTestWeather=<preset> put the run at another
			// time and weather (the clock first: moving it steps the weather); with a clock given, her headlamps
			// are on, for the beams on the track (cut-off, kick-up, fog).
			{
				const TCHAR* Cmd = FCommandLine::Get();
				float Hour = -1.f;
				FString Spell = TEXT("heavy");
				if (FParse::Value(Cmd, TEXT("DIWaterTestClock="), Hour) && Hour >= 0.f)
				{
					bLampsOn = true;
					GEngine->Exec(GetWorld(), *FString::Printf(TEXT("di.Clock %.2f"), Hour));
				}
				FParse::Value(Cmd, TEXT("DIWaterTestWeather="), Spell);
				GEngine->Exec(GetWorld(), *FString::Printf(TEXT("di.Weather %s 6"), *Spell));
				UE_LOG(LogDeadIron, Display, TEXT("water test: weather %s, clock %s, headlamps %s"), *Spell,
					Hour >= 0.f ? *FString::SanitizeFloat(Hour) : TEXT("as it is"), bLampsOn ? TEXT("on") : TEXT("off"));
			}
			GEngine->Exec(GetWorld(), TEXT("r.VSync 0"));
			GEngine->Exec(GetWorld(), TEXT("t.MaxFPS 0"));
			if (!Truck.IsValid()) return Fail(TEXT("water:setup"), TEXT("couldn't spawn a ranger"));
			UE_LOG(LogDeadIron, Display, TEXT("water test: ford at %s, ranger from %s to %s"), *FordAt.ToString(), *From.ToString(), *To.ToString());
			Watch();
			Next(1);
		}
		return;
	case 1:   // facing the ford (the yaw's sense is checked on her wheels, turned once if wrong), started
	{
		ADITruck* T = Truck.Get();
		if (!T) return Fail(TEXT("water:drive"), TEXT("the ranger went"));
		if (In > 1.0 && !bFlipped && T->Wheels().Num() > 0)
		{
			bFlipped = true;
			// (Her nose, her actor's -Y (Vehicle/DITruckFrame.h), not a drawn wheel's Forward: on Chaos that read
			// backwards and she was turned round to drive away from the ford, 9 Dec, water:drive.)
			const FVector Nose = (-T->GetActorQuat().GetAxisY()).GetSafeNormal2D();
			UE_LOG(LogDeadIron, Display, TEXT("water test: her nose %s, the ford's way %s, wheel 0 forward %s"), *Nose.ToCompactString(),
				*(FordAt - From).GetSafeNormal2D().ToCompactString(), *T->Wheels()[0].Forward.ToCompactString());
			if (FVector::DotProduct(Nose, FordAt - From) < 0)
			{
				const float Yaw = T->GetActorRotation().Yaw + 180.f;
				T->Destroy();
				Truck = Trucks->Spawn(TEXT("ranger"), From + FVector(0, 0, 60), Yaw);
				StageAt = Age;
				return;
			}
		}
		// She is dealt a condition as found (she may not start): this test is about the water, so she is
		// made healthy first (as DI.Fault healthy), once she has her fix component.
		if (!bHealed && bFlipped)
			if (UDIFixComponent* F = T->FindComponentByClass<UDIFixComponent>())
			{
				bHealed = true;
				UE_LOG(LogDeadIron, Display, TEXT("water test: the ranger made healthy: %s"), *F->HostDeal(TEXT("healthy")));
				StageAt = Age;
				return;
			}
		if (!bHealed && In > 10.0) return Fail(TEXT("water:setup"), TEXT("the ranger has no fix component to make her healthy"));
		if (!bHealed) return;
		const DeadIronSim::TruckState* S = T->SimState();
		FDITruckControls C = T->AppliedControls();
		C.bMaster = true;
		C.bLights = bLampsOn;
		C.bStarter = S && !S->Engine.Running && In > 1.5;
		C.bHandbrake = true;
		C.Gear = 0;
		T->HostSetControls(C);
		if (S && S->Engine.Running && In > 4.0) Next(2);
		else if (In > 25.0) return Fail(TEXT("water:drive"), TEXT("the ranger wouldn't start"));
		return;
	}
	case 2:   // through the ford in first
	{
		ADITruck* T = Truck.Get();
		if (!T) return Fail(TEXT("water:drive"), TEXT("the ranger went"));
		FDITruckControls C = T->AppliedControls();
		const DeadIronSim::TruckState* S = T->SimState();
		C.bMaster = true;
		C.bLights = bLampsOn;
		if (bLampsOn && FParse::Param(FCommandLine::Get(), TEXT("DIWaterTestBeamView")))
		{
			// (Q2) The beams on the track: a camera 3.5 m over her cab and 4 m back, looking down the way she faces
			// (cut-off level, the kick-up on the left, the pool's reach).
			const FVector Nose = (-T->GetActorQuat().GetAxisY()).GetSafeNormal2D();
			const FVector Eye = T->GetActorLocation() - Nose * 400.0 + FVector(0, 0, 350);
			const FRotator Look(-14.f, Nose.Rotation().Yaw, 0.f);
			if (!BeamCam.IsValid())
			{
				BeamCam = GetWorld()->SpawnActor<ACameraActor>(Eye, Look);
				if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
					if (BeamCam.IsValid()) PC->SetViewTargetWithBlend(BeamCam.Get(), 0.f);
			}
			else BeamCam->SetActorLocationAndRotation(Eye, Look);
		}
		// (Stalled: cranked again, in neutral, as a driver would.)
		const bool bStalled = S && !S->Engine.Running;
		C.bStarter = bStalled;
		C.bHandbrake = false;
		C.Gear = bStalled ? 0 : 1;
		C.Throttle = bStalled ? 0.f : (In > 20.0 ? 0.7f : 0.45f);   // (harder if she has been held up)
		C.bFourWD = true;
		C.bDiffLock = In > 20.0;
		C.Range = In > 20.0 ? 0 : 1;   // (low range too)
		C.Brake = 0.f;
		{
			// Steered along the way: to the ford, then on along the far side (the way bends at the ford).
			const FVector Here = T->GetActorLocation();
			const FVector On = (To - FordAt).GetSafeNormal2D();
			const FVector Aim = PastFord(Here) < -100.0 ? FordAt : To + On * 2000.0;   // (into the ford's middle, then turn)
			const FVector Nose = (-T->GetActorQuat().GetAxisY()).GetSafeNormal2D();   // (her nose is her actor's -Y: Vehicle/DITruckFrame.h)
			const FVector D = (Aim - Here).GetSafeNormal2D();
			const double Turn = FMath::Atan2(Nose.X * D.Y - Nose.Y * D.X, FVector::DotProduct(Nose, D));   // rad, + to her right
			C.Steer = (float)FMath::Clamp(Turn * 2.0, -1.0, 1.0);
		}
		if (In >= NextSay && S)
		{
			// What she is doing, every 5 s (so a run that stalls here says why).
			NextSay = In + 5.0;
			int32 Contact = 0;
			float Sink = 0.f;
			for (const FDIDrawnWheel& W : T->Wheels()) Contact += W.bContact ? 1 : 0, Sink = FMath::Max(Sink, W.Sink);
			FHitResult Hit;
			FCollisionQueryParams Q(TEXT("DIWaterTestAhead"), false, T);
			const FVector Eye = T->GetActorLocation() + FVector(0, 0, 80);
			const FVector Ahead = (-T->GetActorQuat().GetAxisY()).GetSafeNormal2D();
			const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Ahead * 600.0, ECC_Visibility, Q);
			UE_LOG(LogDeadIron, Display, TEXT("water test: %s at %.0f s: %s, %.0f rpm, gear %d range %d, %.2f m/s, %d of %d wheels down, sunk %.2f m, past the ford %.1f m, ahead: %s"),
				*T->GetName(), In, S->Engine.Running ? TEXT("running") : TEXT("stopped"), S->Engine.Rpm, (int32)C.Gear, (int32)C.Range, S->Speed, Contact, T->Wheels().Num(), Sink,
				PastFord(T->GetActorLocation()) / 100.0,
				bHit && Hit.GetActor() ? *FString::Printf(TEXT("%s %.1f m"), *Hit.GetActor()->GetName(), Hit.Distance / 100.0) : TEXT("clear"));
		}
		T->HostSetControls(C);
		const double Past = PastFord(T->GetActorLocation());   // cm, + beyond the ford
		if (Ripples->IsOn()) MaxEnergy = FMath::Max(MaxEnergy, Ripples->LastEnergy());
		for (const FDIDrawnWheel& W : T->Wheels())
			for (double Ahead = 30.0; Ahead <= 90.0; Ahead += 15.0)   // (the crest's place ahead of her tyre varies with speed)
				BestBow = FMath::Max(BestBow, Ripples->HeightAt(W.Foot + W.Forward * Ahead));
		if (FMath::Abs(Past) < 1000.0)   // within 10 m of the ford's middle
		{
			Frame(DeltaSeconds);
			FordSpeed = FMath::Max(FordSpeed, T->GetVelocity().Size2D() / 100.0);
			// (14 Dec) The ripples must reach the river that is drawn, not just the field: until then the plugin's
			// material had no ripple parameters, and this test passed with a river that showed none.
			if (!bRiverShows && Ripples->IsOn() && FMath::Abs(Past) < 300.0)
				if (const ADIWaterBodies* WB = ADIWaterBodies::Find(this))
					bRiverShows = WB->RiverShowsRipples(FordAt, Ripples->RippleTexture(), RiverWhy);
			if (PicStep > 0 || (Ripples->IsOn() && FMath::Abs(Past) < 250.0)) RipplePictures(Ripples);   // (once begun, on to the end: held still, the ripples may let go of her)
			for (const FDIDrawnWheel& W : T->Wheels()) FordSlip = FMath::Max(FordSlip, (double)FMath::Abs(W.Slip));
		}
		for (TActorIterator<ADIWaterSound> It(GetWorld()); It; ++It) MostBurn = FMath::Max(MostBurn, It->BurnLevel());
		if (!bShotMid && FMath::Abs(Past) < 150.0)
		{
			bShotMid = true;
			FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("water_ford_mid.png"), false, false);
			UE_LOG(LogDeadIron, Display, TEXT("water test: mid-ford, ripples %s, energy %.4f, bow %.3f m; the field's middle %.1f m from her, %.2f m/s, front wheel %.2f m deep, height there %.3f m"),
				Ripples->IsOn() ? TEXT("on") : TEXT("off"), Ripples->LastEnergy(), BestBow, FVector::Dist2D(Ripples->FieldCentre(), T->GetActorLocation()) / 100.0,
				T->GetVelocity().Size() / 100.0, T->Wheels().Num() ? T->Wheels()[0].WaterDepth : 0.f, T->Wheels().Num() ? Ripples->HeightAt(T->Wheels()[0].Foot) : 0.f);
			// (0.4.0 and build 8 read 0.00 m at her wheel mid-ford: what the water says there, wheel by wheel.)
			const DeadIronSim::IWater* Wt = UDIWaterSubsystem::WaterOf(this);
			FString Each;
			for (const FDIDrawnWheel& W : T->Wheels())
			{
				DeadIronSim::WaterHere H;
				const bool bWet = Wt && Wt->At(UDIWaterSubsystem::SimX(W.Foot), UDIWaterSubsystem::SimZ(W.Foot), H);
				Each += FString::Printf(TEXT(" [foot z %.2f, drawn depth %.2f, water %s]"), W.Foot.Z / 100.0, W.WaterDepth,
					bWet ? *FString::Printf(TEXT("surface %.2f depth %.2f"), H.Surface, H.Depth) : TEXT("none"));
			}
			DeadIronSim::WaterHere F;
			const bool bFord = Wt && Wt->At(FordAt.X / 100.0, FordAt.Y / 100.0, F);
			UE_LOG(LogDeadIron, Display, TEXT("water test: mid-ford water: at the ford's middle %s, its design %.2f m; wheels%s"),
				bFord ? *FString::Printf(TEXT("surface %.2f m, %.2f m deep"), F.Surface, F.Depth) : TEXT("NO WATER"), FordAt.Z / 100.0, *Each);
			// (Build 9: her feet stood 0.5 m above the ford's water. What is under the ford's middle and under
			// her: the drawn ground (a trace down, and what it hit) and the estate's own ground heights.)
			auto Under = [&](const FVector& P) {
				FHitResult Hit;
				FCollisionQueryParams Q(TEXT("DIWaterTestUnder"), true, T);
				const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, P.Z + 1000.0), FVector(P.X, P.Y, P.Z - 2000.0), ECC_Visibility, Q);
				const ADIEstate* Est = ADIEstate::Find(this);
				return FString::Printf(TEXT("traced %s, estate ground %.2f m"),
					bHit ? *FString::Printf(TEXT("%.2f m on %s"), Hit.ImpactPoint.Z / 100.0, Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?")) : TEXT("nothing"),
					Est ? Est->GroundZ(P) / 100.0 : -1.0);
			};
			UE_LOG(LogDeadIron, Display, TEXT("water test: mid-ford ground: the ford's middle %s; under her %s; the way here %s to %s"),
				*Under(FordAt), *Under(T->GetActorLocation()), *From.ToString(), *To.ToString());
		}
		if (!bShotWake && Past > 700.0)
		{
			bShotWake = true;
			FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("water_ford_wake.png"), false, false);
		}
		if (Past > 1200.0 || In > 90.0)
		{
			UE_LOG(LogDeadIron, Display, TEXT("water test: drove %.1f m past the ford in %.0f s, most ripple energy %.4f, best bow wave %.3f m"), Past / 100.0, In, MaxEnergy, BestBow);
			if (Past < 600.0) return Fail(TEXT("water:drive"), FString::Printf(TEXT("she only got %.1f m past the ford in 90 s"), Past / 100.0));
			if (MaxEnergy < 1e-3 || BestBow < 0.015f)
				return Fail(TEXT("water:ripples"), FString::Printf(TEXT("energy %.5f, bow %.3f m (want 0.001 and 0.015 m)"), MaxEnergy, BestBow));
			Ripples->SetRipplesDrawn(true);
			if (!bRiverShows) return Fail(TEXT("water:ripples"), FString::Printf(TEXT("the drawn river doesn't show them: %s"), *RiverWhy));
			if (!bPicSeen) return Fail(TEXT("water:ripples"), FString::Printf(TEXT("they aren't seen in the picture: %s"), *PicWhy));
			Pass(FString::Printf(TEXT("water:ripples energy %.4f bow %.3f m, drawn on %s; seen: %s"), MaxEnergy, BestBow, *RiverWhy, *PicWhy));
			{
				int32 MostDrops = -1;
				for (TActorIterator<ADIWaterSpray> It(GetWorld()); It; ++It) MostDrops = FMath::Max(MostDrops, It->MostFlying());
				if (MostDrops < 0) return Fail(TEXT("water:spray"), TEXT("no spray actor on the estate"));
				// (The tyres throw in proportion to her speed (FWaterSpray::Wheel): 15 drops in the air per m/s through
				// the ford, 15 to 40. Until 9 Dec a flat 40, set on Dead Iron's own sim, which took the ford faster than
				// Chaos's Ranger at a steady 1.7 m/s in first, low: 33 drops, a fair spray for that pace.)
				const int32 Want = FMath::Clamp(FMath::RoundToInt(15.0 * FordSpeed), 15, 40);
				UE_LOG(LogDeadIron, Display, TEXT("water test: spray: most %d drops in the air; through the ford %.2f m/s, wheel slip up to %.2f m/s; want %d"),
					MostDrops, FordSpeed, FordSlip, Want);
				if (MostDrops < Want) return Fail(TEXT("water:spray"), FString::Printf(TEXT("at most %d drops flew through the ford at %.2f m/s (want %d)"), MostDrops, FordSpeed, Want));
				Pass(FString::Printf(TEXT("water:spray most %d drops in the air at %.2f m/s"), MostDrops, FordSpeed));
			}
			{
				const ADIWaterSound* Snd = nullptr;
				for (TActorIterator<ADIWaterSound> It(GetWorld()); It; ++It) Snd = *It;
				if (!Snd) return Fail(TEXT("water:sound"), TEXT("no water sound actor on the estate"));
				UE_LOG(LogDeadIron, Display, TEXT("water test: sound: most burn level %.3f, most wash (depth x speed) %.2f, %d plunges"), MostBurn, Snd->MostWash(), Snd->Plunges());
				if (MostBurn < 0.01f) return Fail(TEXT("water:sound"), FString::Printf(TEXT("the burn at the ford was not heard (level %.4f)"), MostBurn));
				if (Snd->MostWash() < 0.05f) return Fail(TEXT("water:sound"), FString::Printf(TEXT("no wash round her wheels (swash %.3f)"), Snd->MostWash()));
				Pass(FString::Printf(TEXT("water:sound burn %.3f wash %.2f plunges %d"), MostBurn, Snd->MostWash(), Snd->Plunges()));
			}
			C.Throttle = 0.f;
			C.Brake = 1.f;
			C.bHandbrake = true;
			C.Gear = 0;
			T->HostSetControls(C);
			Next(3);
		}
		return;
	}
	case 3:   // 20 s watching the ford, ripples running, rain falling (after 3 s settling)
		if (In < 3.0) return;
		if (In < 23.0)
		{
			Frame(DeltaSeconds);
			return;
		}
		{
			// The rule is 60 fps at the least, in the worst place: so the 1% low (the slowest 1% of frames,
			// driving through and watching the ford) is held to 60, not just the average.
			TArray<float> Sorted = FrameTimes;
			Sorted.Sort();
			double Sum = 0;
			for (float F : Sorted) Sum += F;
			const int32 N = Sorted.Num();
			const double Avg = N / FMath::Max(Sum, 1e-6);
			const double Low1 = N > 0 ? 1.0 / FMath::Max<double>(Sorted[FMath::Clamp(FMath::FloorToInt32(N * 0.99), 0, N - 1)], 1e-6) : 0.0;
			const double Worst = N > 0 ? Sorted.Last() * 1000.0 : 0.0;
			UE_LOG(LogDeadIron, Display, TEXT("water test: %d frames at the ford in heavy rain, %.1f fps average, 1%% low %.1f fps, worst frame %.1f ms, ripples %s"),
				N, Avg, Low1, Worst, Ripples->IsOn() ? TEXT("on") : TEXT("off"));
			if (N < 300) return Fail(TEXT("water:perf"), FString::Printf(TEXT("only %d frames measured"), N));
			if (Low1 < 60.0)
			{
				// (Where the slow frames fall: a hitch or two in a burst (loading, a shader) or slow all through.)
				FString Slow;
				int32 NSlow = 0;
				double T = 0.0;
				for (float F : FrameTimes)
				{
					T += F;
					if (F > 1.0 / 60.0 && ++NSlow <= 12) Slow += FString::Printf(TEXT(" %.1fs:%.0fms"), T, F * 1000.0);
				}
				return Fail(TEXT("water:perf"), FString::Printf(TEXT("1%% low %.1f fps at the ford (want 60), average %.1f; %d frames over 16.7 ms, the first at%s"), Low1, Avg, NSlow, *Slow));
			}
			Pass(FString::Printf(TEXT("water:perf 1%% low %.1f fps, average %.1f, worst %.1f ms"), Low1, Avg, Worst));
			Quit();
		}
		return;
	case 10:   // a plain burn, from just above: the camera over it, a dry midday, the water hidden
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		FVector At, Along;
		if (!PickBurn(At, Along))
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST FAILED water:clear: no plain burn 15 to 60 cm deep near the yard"));
			bClearDone = true;
			return Next(0);
		}
		// The clock first, then the weather: moving the clock on steps the weather with it, so dry set
		// before it had run out by 13:00 (builds 26 to 28 shot the burn under cloud and rain rings, the
		// bed near black at 17 of 255, so the water's own glints were all the camera saw).
		GEngine->Exec(GetWorld(), TEXT("di.Clock 13"));
		GEngine->Exec(GetWorld(), TEXT("di.Weather dry 3"));
		const FRotator Look(-80.f, Along.Rotation().Yaw, 0.f);
		ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(At + FVector(0, 0, 250) - Along * 40.0, Look);
		ClearCam = Cam;
		ClearAt = At, ClearAlong = Along;
		if (PC && Cam) PC->SetViewTargetWithBlend(Cam, 0.f);
		Ripples->SetWaterShown(false);
		UE_LOG(LogDeadIron, Display, TEXT("water test: clear water: a burn at %s, %d water meshes"), *At.ToString(), Ripples->WaterMeshCount());
		return Next(11);
	}
	case 11:   // the bed alone: its picture to a file, then its pixels
		if (In < 4.0) return;
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("water_burn_bed.png"), false, false);
		return Next(12);
	case 12:
		if (In < 1.0) return;
		if (!bAsked) return Capture();
		if (!bGot && In < 10.0) return;
		BedShot = MoveTemp(Got);   // (empty if nothing came: the comparison then says so)
		Got.Reset();
		ShotSize = GotSize;
		bAsked = bGot = false;
		Ripples->SetWaterShown(true);
		return Next(13);
	case 13:   // the water over it: its picture, then its pixels
		if (In < 4.0) return;
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("water_burn_clear.png"), false, false);
		return Next(14);
	case 14:   // the bed must show through, tinted
	{
		if (In < 1.0) return;
		if (!bAsked) return Capture();
		if (!bGot && In < 10.0) return;
		double R = 0, Change = 0, BedLum = 0, WetLum = 0, PixelR = 0;
		const bool bHave = bGot && Compare(BedShot, Got, R, Change, BedLum, WetLum, PixelR);
		bAsked = bGot = false;
		UE_LOG(LogDeadIron, Display, TEXT("water test: clear water: %d x %d captured; bed and water agree r = %.2f in 12 px squares (how much of the bed shows through; %.2f pixel by pixel), they differ by %.1f of 255, brightness %.0f bare, %.0f under water"),
			ShotSize.X, ShotSize.Y, R, PixelR, Change, BedLum, WetLum);
		if (!bHave) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST FAILED water:clear: no picture captured to compare")); }
		else if (BedLum < 5.0) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST FAILED water:clear: the picture is black (brightness %.0f)"), BedLum); }
		else if (R < 0.45) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST FAILED water:clear: the bed doesn't show through the water (r %.2f, want 0.45): it draws as a solid surface"), R); }
		else if (Change < 2.0) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST FAILED water:clear: the water changes nothing (%.1f of 255): is it drawn at all?"), Change); }
		else Pass(FString::Printf(TEXT("water:clear r %.2f, tint %.1f"), R, Change));
		double Detail = 0, Repeat = 0;
		if (bHave && Surface(BedShot, Got, Detail, Repeat))
		{
			UE_LOG(LogDeadIron, Display, TEXT("water test: surface: the water's own small detail %.2f of 255, its strongest repeat across the view %.2f"), Detail, Repeat);
			if (Detail < 0.6) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST FAILED water:surface: the water is a flat sheet (detail %.2f, want 0.6): no small waves drawn"), Detail); }
			else if (Repeat > 0.8) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST FAILED water:surface: the waves repeat in a pattern (%.2f, want under 0.8)"), Repeat); }
			else Pass(FString::Printf(TEXT("water:surface detail %.2f, repeat %.2f"), Detail, Repeat));
		}
		else { UE_LOG(LogDeadIron, Display, TEXT("DI TEST FAILED water:surface: no picture captured to look at")); }
		Got.Reset();
		// Then the burn as a player sees it, low down and looking along it, for the record.
		if (ClearCam.IsValid()) ClearCam->SetActorLocationAndRotation(ClearAt - ClearAlong * 900.0 + FVector(0, 0, 170), FRotator(-9.f, ClearAlong.Rotation().Yaw, 0.f));
		return Next(15);
	}
	case 15:
		if (In < 3.0) return;
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("water_burn_look.png"), false, false);
		return Next(16);
	case 16:
		if (In < 1.0) return;
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetViewTargetWithBlend(PC->GetPawn(), 0.f);
		if (ClearCam.IsValid()) ClearCam->Destroy();
		bClearDone = true;
		return Next(0);
	default:
		return;
	}
}

// A plain burn near the yard, away from the fords, 15 to 60 cm deep as designed: where (on its water,
// Unreal cm) and which way it runs.
bool ADIWaterTest::PickBurn(FVector& OutAt, FVector& OutAlong) const
{
	const UDIWaterSubsystem* Sub = UDIWaterSubsystem::Get(this);
	const DeadIronSim::FEstateWater* W = Sub ? Sub->Estate() : nullptr;
	if (!W) return false;
	const double Fx = FordAt.X / 100.0, Fz = FordAt.Y / 100.0;
	double Best = 1e18;
	for (const DeadIronSim::FWaterStream& St : W->Streams)
	{
		if (St.Width < 1.5 || St.Bed.size() != St.Water.size()) continue;
		// (The rivers are the Water plugin's now: the clear-water check is on a hill burn's ribbon.)
		if (St.Kind == "river") continue;
		for (size_t P = 1; P + 1 < St.X.size(); ++P)
		{
			const double Depth = St.Water[P] - St.Bed[P];
			if (Depth < 0.15 || Depth > 0.6) continue;
			bool bNearFord = false;
			for (const DeadIronSim::FWaterFord& F : W->Fords)
				bNearFord |= FMath::Square(F.X - St.X[P]) + FMath::Square(F.Z - St.Z[P]) < 40.0 * 40.0;
			if (bNearFord) continue;
			// Nor where a burn runs under a plugin river (its body draws over the ribbon there).
			bool bNearRiver = false;
			for (const DeadIronSim::FWaterStream& Rv : W->Streams)
			{
				if (Rv.Kind != "river") continue;
				for (size_t Q = 0; Q < Rv.X.size() && !bNearRiver; ++Q)
					bNearRiver = FMath::Square(Rv.X[Q] - St.X[P]) + FMath::Square(Rv.Z[Q] - St.Z[P]) < 40.0 * 40.0;
				if (bNearRiver) break;
			}
			if (bNearRiver) continue;
			const double D = FMath::Square(St.X[P] - Fx) + FMath::Square(St.Z[P] - Fz);
			if (D >= Best) continue;
			Best = D;
			OutAt = FVector(St.X[P] * 100.0, St.Z[P] * 100.0, St.Water[P] * 100.0);
			OutAlong = FVector((St.X[P + 1] - St.X[P - 1]) * 100.0, (St.Z[P + 1] - St.Z[P - 1]) * 100.0, 0.0).GetSafeNormal();
		}
	}
	return Best < 1e18;
}

// The view's pixels, as the screenshot takes them (the viewport's own read-back is black on some
// machines): one screenshot is asked for with the capture hooked, which hands its pixels here instead
// of to a file.
void ADIWaterTest::Capture()
{
	bAsked = true;
	bGot = false;
	CaptureHook = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &ADIWaterTest::Captured);
	FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("water_capture.png"), false, false);
}

void ADIWaterTest::Captured(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHook);
	Got = Colors;
	GotSize = FIntPoint(Width, Height);
	bGot = true;
}

// The middle of the view (a third each way), bare bed against the water over it: how alike their
// patterns are (the correlation of their brightness, 1 the bed seen plainly, 0 nothing of it), how
// much the water changes it (mean difference, of 255), and each one's mean brightness. The pattern is
// compared in 12 x 12 pixel squares: real water bends the bed's picture by a few pixels (refraction
// through its waves) and glints, which alone took pixel-by-pixel agreement down to 0.33 over a bed
// that plainly showed (build 17); a solid surface still shows none of the bed's stones at that size.
// OutPixelR: the pixel-by-pixel figure, for the log.
bool ADIWaterTest::Compare(const TArray<FColor>& A, const TArray<FColor>& B, double& OutR, double& OutChange, double& OutA, double& OutB, double& OutPixelR) const
{
	const int32 Wd = ShotSize.X, Ht = ShotSize.Y;
	if (Wd <= 0 || A.Num() != Wd * Ht || B.Num() != A.Num()) return false;
	auto Lum = [](const FColor& C) { return 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B; };
	auto Corr = [](double Sa, double Sb, double Saa, double Sbb, double Sab, int32 N) {
		const double Ma = Sa / N, Mb = Sb / N, Va = Saa / N - Ma * Ma, Vb = Sbb / N - Mb * Mb;
		return Va > 1e-6 && Vb > 1e-6 ? (Sab / N - Ma * Mb) / FMath::Sqrt(Va * Vb) : 0.0;
	};
	double Sa = 0, Sb = 0, Saa = 0, Sbb = 0, Sab = 0, Sd = 0;
	int32 N = 0;
	for (int32 Y = Ht / 3; Y < Ht * 2 / 3; Y += 3)
		for (int32 X = Wd / 3; X < Wd * 2 / 3; X += 3)
		{
			const double La = Lum(A[Y * Wd + X]), Lb = Lum(B[Y * Wd + X]);
			Sa += La, Sb += Lb, Saa += La * La, Sbb += Lb * Lb, Sab += La * Lb, Sd += FMath::Abs(La - Lb);
			++N;
		}
	if (N < 100) return false;
	OutA = Sa / N;
	OutB = Sb / N;
	OutPixelR = Corr(Sa, Sb, Saa, Sbb, Sab, N);
	OutChange = Sd / N;
	constexpr int32 Blk = 12;
	double Ba = 0, Bb = 0, Baa = 0, Bbb = 0, Bab = 0;
	int32 NB = 0;
	for (int32 Y0 = Ht / 3; Y0 + Blk <= Ht * 2 / 3; Y0 += Blk)
		for (int32 X0 = Wd / 3; X0 + Blk <= Wd * 2 / 3; X0 += Blk)
		{
			double Ma = 0, Mb = 0;
			for (int32 Y = Y0; Y < Y0 + Blk; Y += 2)
				for (int32 X = X0; X < X0 + Blk; X += 2)
					Ma += Lum(A[Y * Wd + X]), Mb += Lum(B[Y * Wd + X]);
			Ba += Ma, Bb += Mb, Baa += Ma * Ma, Bbb += Mb * Mb, Bab += Ma * Mb;
			++NB;
		}
	if (NB < 30) return false;
	OutR = Corr(Ba, Bb, Baa, Bbb, Bab, NB);
	return true;
}

// What the water adds over the bed (water minus bare bed, the middle third, every 2nd pixel), with its
// broad changes taken off (less a 9 x 9 average: the light falling across the view isn't the water's):
// its small detail (the mean size of its Laplacian: the waves' glints and bends; a flat sheet has next
// to none), and how strongly it repeats (its autocorrelation at shifts of 12 to 60 pixels, the most
// found: the old sums of sines drew a regular diamond pattern that matched itself one wave along).
bool ADIWaterTest::Surface(const TArray<FColor>& Bed, const TArray<FColor>& Wet, double& OutDetail, double& OutRepeat) const
{
	const int32 Wd = ShotSize.X, Ht = ShotSize.Y;
	if (Wd <= 0 || Bed.Num() != Wd * Ht || Wet.Num() != Bed.Num()) return false;
	auto Lum = [](const FColor& C) { return 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B; };
	const int32 X0 = Wd / 3, Y0 = Ht / 3, M = FMath::Min(Wd, Ht) / 3 / 2;
	if (M < 80) return false;
	TArray<double> Raw, D;
	Raw.SetNumZeroed(M * M);
	D.SetNumZeroed(M * M);
	for (int32 J = 0; J < M; ++J)
		for (int32 I = 0; I < M; ++I)
		{
			const int32 K = (Y0 + J * 2) * Wd + X0 + I * 2;
			Raw[J * M + I] = Lum(Wet[K]) - Lum(Bed[K]);
		}
	for (int32 J = 0; J < M; ++J)
		for (int32 I = 0; I < M; ++I)
		{
			double Sum = 0;
			int32 N = 0;
			for (int32 B = FMath::Max(0, J - 4); B <= FMath::Min(M - 1, J + 4); ++B)
				for (int32 A = FMath::Max(0, I - 4); A <= FMath::Min(M - 1, I + 4); ++A)
					Sum += Raw[B * M + A], ++N;
			D[J * M + I] = Raw[J * M + I] - Sum / N;
		}
	double Lap = 0, Var = 0;
	int32 NL = 0;
	for (int32 J = 1; J + 1 < M; ++J)
		for (int32 I = 1; I + 1 < M; ++I)
		{
			const double V = D[J * M + I];
			Lap += FMath::Abs(4.0 * V - D[J * M + I - 1] - D[J * M + I + 1] - D[(J - 1) * M + I] - D[(J + 1) * M + I]);
			Var += V * V;
			++NL;
		}
	OutDetail = NL > 0 ? Lap / NL : 0.0;
	Var = NL > 0 ? Var / NL : 0.0;
	OutRepeat = 0;
	if (Var < 1e-6) return true;
	for (int32 Sy = 0; Sy <= 30; Sy += 2)
		for (int32 Sx = -30; Sx <= 30; Sx += 2)
		{
			if (Sx * Sx + Sy * Sy < 6 * 6 || (Sy == 0 && Sx < 0)) continue;
			double C = 0;
			int32 N = 0;
			for (int32 J = 1; J + Sy + 1 < M; J += 2)
				for (int32 I = FMath::Max(1, 1 - Sx); I + 1 < M && I + Sx + 1 < M; I += 2)
				{
					C += D[J * M + I] * D[(J + Sy) * M + I + Sx];
					++N;
				}
			if (N > 100) OutRepeat = FMath::Max(OutRepeat, C / N / Var);
		}
	return true;
}

// The ripples in the picture (16 Dec): three captures of the player's view mid-ford, with the world held still
// (its time dilation all but 0: the rain, the water's waves, the spray and her), several frames apart so the
// anti-aliasing has settled: ripples drawn, left out, drawn again. Each capture waits for its screenshot; a
// step that gets none in 3 s (real time) gives up (the reason stays in PicWhy). (The first try, the world
// running, saw 65% of the pixels round her change by themselves between two frames in the heavy rain.)
void ADIWaterTest::RipplePictures(ADIWaterRipples* Ripples)
{
	if (PicStep >= PicDone) return;
	auto Resume = [&]() { UGameplayStatics::SetGlobalTimeDilation(this, PicDilation); bHeld = false; };
	if (PicStep != PicSaid)
	{
		UE_LOG(LogDeadIron, Display, TEXT("water test: ripple pictures: step %d (%.2f s)"), PicStep, PicStep ? FPlatformTime::Seconds() - PicStartAt : 0.0);
		PicSaid = PicStep;
	}
	if (PicStep > 0 && FPlatformTime::Seconds() - PicStartAt > 3.0)
	{
		PicWhy = FString::Printf(TEXT("no screenshot came back at step %d"), PicStep);
		Ripples->SetRipplesDrawn(true);
		Resume();
		bAsked = bGot = false;
		PicStep = PicDone;
		return;
	}
	auto Take = [&](TArray<FColor>& Into) {
		if (!bGot) return false;
		Into = MoveTemp(Got);
		PicSize = GotSize;
		Got.Reset();
		bAsked = bGot = false;
		return true;
	};
	switch (PicStep)
	{
	case 0:
		PicStartAt = FPlatformTime::Seconds();
		PicDilation = UGameplayStatics::GetGlobalTimeDilation(this);
		UGameplayStatics::SetGlobalTimeDilation(this, 0.0001f);
		bHeld = true;
		PicWait = PicSettle;
		PicStep = 10;
		return;
	case 10:
		if (--PicWait > 0) return;
		Capture();
		PicStep = 1;
		return;
	case 1:
		if (!Take(PicOn)) return;
		Ripples->SetRipplesDrawn(false);
		PicWait = PicSettle;   // (a dynamic material's new value reaches the screen a frame or two later)
		PicStep = 2;
		return;
	case 2:
		if (--PicWait > 0) return;
		Capture();
		PicStep = 3;
		return;
	case 3:
		if (!Take(PicOff)) return;
		Ripples->SetRipplesDrawn(true);
		PicWait = PicSettle;
		PicStep = 4;
		return;
	case 4:
		if (--PicWait > 0) return;
		Capture();
		PicStep = 5;
		return;
	case 5:
		if (!Take(PicOn2)) return;
		Resume();
		PicStep = PicDone;
		bPicSeen = RipplesSeen(PicWhy);
		UE_LOG(LogDeadIron, Display, TEXT("water test: ripples in the picture: %s"), *PicWhy);
		for (const TPair<const TCHAR*, const TArray<FColor>*>& E : {TPair<const TCHAR*, const TArray<FColor>*>(TEXT("on"), &PicOn), TPair<const TCHAR*, const TArray<FColor>*>(TEXT("off"), &PicOff)})
		{
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(PicSize.X, PicSize.Y, TArrayView64<const FColor>(E.Value->GetData(), E.Value->Num()), Png);
			FFileHelper::SaveArrayToFile(Png, *(FPaths::ScreenShotDir() / FString::Printf(TEXT("water_ford_ripples_%s.png"), E.Key)));
		}
		return;
	default:
		return;
	}
}

// Brightness differences over the water round her (a window on her, half the view wide): the share of pixels
// the ripples change by more than 6 of 255 and the mean change, against those between the two pictures with
// them on (what changes by itself with the world held still: the anti-aliasing, what the off picture left in
// its history).
bool ADIWaterTest::RipplesSeen(FString& OutWhy) const
{
	const int32 Wd = PicSize.X, Ht = PicSize.Y;
	if (Wd <= 0 || PicOn.Num() != Wd * Ht || PicOff.Num() != PicOn.Num() || PicOn2.Num() != PicOn.Num())
	{
		OutWhy = TEXT("the three pictures don't match in size");
		return false;
	}
	FVector2D Mid(Wd * 0.5, Ht * 0.6);
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		FVector2D S;
		int32 Vx = 0, Vy = 0;
		PC->GetViewportSize(Vx, Vy);
		if (Truck.IsValid() && Vx > 0 && Vy > 0 && PC->ProjectWorldLocationToScreen(Truck->GetActorLocation(), S))
			Mid = FVector2D(S.X * Wd / Vx, S.Y * Ht / Vy);
	}
	const int32 X0 = FMath::Clamp(FMath::RoundToInt32(Mid.X - Wd * 0.25), 0, Wd / 2), Y0 = FMath::Clamp(FMath::RoundToInt32(Mid.Y - Ht * 0.2), 0, Ht * 3 / 5);
	const int32 X1 = FMath::Min(Wd, X0 + Wd / 2), Y1 = FMath::Min(Ht, Y0 + Ht * 2 / 5);
	auto Lum = [](const FColor& C) { return 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B; };
	int32 N = 0, NOff = 0, NSelf = 0;
	double SOff = 0, SSelf = 0;
	for (int32 Y = Y0; Y < Y1; Y += 2)
		for (int32 X = X0; X < X1; X += 2)
		{
			const int32 K = Y * Wd + X;
			const double A = Lum(PicOn[K]), D = FMath::Abs(A - Lum(PicOff[K])), E = FMath::Abs(A - Lum(PicOn2[K]));
			NOff += D > 6.0, NSelf += E > 6.0, SOff += D, SSelf += E, ++N;
		}
	if (N < 1000)
	{
		OutWhy = FString::Printf(TEXT("only %d pixels to compare"), N);
		return false;
	}
	const double FOff = double(NOff) / N, FSelf = double(NSelf) / N;
	OutWhy = FString::Printf(TEXT("%.1f%% of the pixels round her change with the ripples (mean %.2f of 255), %.1f%% by themselves between frames (mean %.2f); window %d,%d to %d,%d of %d x %d"),
		FOff * 100.0, SOff / N, FSelf * 100.0, SSelf / N, X0, Y0, X1, Y1, Wd, Ht);
	// (By how much as well as how many: held still, the anti-aliasing alone still moves a tenth of the pixels by
	// more than 6 between two pictures, by 2.5 of 255 on average; the ripples, mid-ford in heavy rain, 9.7.)
	return FOff >= 0.03 && FOff >= FSelf + 0.05 && SOff >= 2.5 * SSelf;
}
