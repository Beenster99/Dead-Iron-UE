#include "Fx/DIWorkFxCheck.h"

#include "Camera/CameraActor.h"
#include "Components/PointLightComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Kit/DIOilSquirt.h"
#include "Leak/DIOilSpots.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIWorkshopLook.h"
#include "DeadIron.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fx/DIAuthoredFx.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sim/Jet/Jet.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

bool ADIWorkFxCheck::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DIWorkFxCheck")); }

ADIWorkFxCheck::ADIWorkFxCheck()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Cases = {
		{TEXT("blast"), TEXT("NS_DIBlast"), 1.5, 220.0},
		{TEXT("paint"), TEXT("NS_DIPaintSpray"), 1.0, 220.0},
		{TEXT("oil"), TEXT("NS_DIOilSpray"), 1.0, 120.0},
		{TEXT("weld"), TEXT("NS_DIWeld"), 1.0, 140.0},
		{TEXT("drip"), TEXT("NS_DIDrip"), 1.0, 160.0},
		{TEXT("spray"), TEXT("NS_DIWheelSpray"), 1.0, 400.0},
		{TEXT("sand"), TEXT("NS_DISandDust"), 1.0, 180.0},
		{TEXT("oilwet"), TEXT("NS_DIOilSpray"), 1.5, 120.0},
	};
}

void ADIWorkFxCheck::Pass(const FString& Step) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *Step); }

void ADIWorkFxCheck::Fail(const FString& Step, const FString& Why)
{
	bAllOk = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *Step, *Why);
}

void ADIWorkFxCheck::Quit()
{
	bDone = true;
	if (Fx) Fx->DestroyComponent();
	if (bAllOk) Pass(TEXT("workfx"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED workfx: see the lines above")); }
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

double ADIWorkFxCheck::Mean(const TArray<float>& T)
{
	if (T.Num() == 0) return 0;
	double S = 0;
	for (float V : T) S += V;
	return S / T.Num();
}

bool ADIWorkFxCheck::FindTruck()
{
	// A Ranger stood in the open in front of the player: the effects are shown against her side, as in a bay.
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Me = PC ? PC->GetPawn() : nullptr;
	if (!Truck.IsValid() && Me)
		if (UDITruckSubsystem* S = UDITruckSubsystem::Get(this))
		{
			const FVector Fwd = Me->GetActorForwardVector().GetSafeNormal2D();
			for (float Away : {1200.f, 2000.f, 3500.f})
			{
				const FVector At = Me->GetActorLocation() + Fwd * Away;
				if (!S->ClearFor(TEXT("ranger"), At, float(Fwd.Rotation().Yaw + 90.0))) continue;
				Truck = S->Spawn(TEXT("ranger"), At + FVector(0, 0, 50.f), float(Fwd.Rotation().Yaw + 90.0));
				if (Truck.IsValid()) break;
			}
			if (!Truck.IsValid()) Truck = S->Spawn(TEXT("ranger"), Me->GetActorLocation() + Fwd * 1200.f + FVector(0, 0, 100.f), float(Fwd.Rotation().Yaw + 90.0));
		}
	ADITruck* T = Truck.Get();
	if (!T || T->GetGameTimeSinceCreation() < 3.f) return false;   // (settled on her wheels first)
	// Her flank, about door height, and the ground under it.
	Out = T->GetActorRightVector();
	FVector Mid, Half;
	T->GetActorBounds(true, Mid, Half);
	const FVector Side = Mid + Out * FMath::Abs(FVector::DotProduct(Half, Out.GetAbs())) * 0.92;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkFxSide), false);
	FHitResult Hit;
	// (The real surface: from outside her straight in.)
	Subject = GetWorld()->LineTraceSingleByChannel(Hit, Side + Out * 150.0, Side - Out * 150.0, ECC_Visibility, Q) && Hit.GetActor() == T ? Hit.ImpactPoint : Side;
	Floor = Subject - FVector(0, 0, 300.0);
	FHitResult Down;
	Q.AddIgnoredActor(T);
	if (GetWorld()->LineTraceSingleByChannel(Down, Subject + Out * 80.0, Subject + Out * 80.0 - FVector(0, 0, 500.0), ECC_Visibility, Q)) Floor = Down.ImpactPoint;
	UE_LOG(LogDeadIron, Display, TEXT("workfx check: her side at %s, the ground at z %.0f"), *Subject.ToString(), Floor.Z);
	return true;
}

void ADIWorkFxCheck::Start(int32 Index)
{
	Case = Index;
	CaseAt = Age;
	Clock = Owed = 0;
	bShot = false;
	Times.Reset();
	if (Fx)
	{
		Fx->DestroyComponent();
		Fx = nullptr;
	}
	if (Index < 0 || Index >= Cases.Num()) return;
	const FCase& C = Cases[Index];
	bBare = true;   // (its view timed empty first, then the effect shown: Tick)
	if (C.Name == TEXT("oilwet") && !LayWing()) bWingFailed = true;
	// From beside the work, a little above it, looking at it (as the player's eye would be).
	const FVector Look = C.Name == TEXT("drip") ? Subject - FVector(0, 0, 60.0) : C.Name == TEXT("spray") ? FVector(Subject.X, Subject.Y, Floor.Z + 60.0) : Subject;
	const FVector Along = FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal();
	const bool bWet = C.Name == TEXT("oilwet") && Wing.IsValid();
	const FVector Eye = bWet ? WetEye : Look + Out * C.CameraCm * 0.8 + Along * C.CameraCm * 0.55 + FVector(0, 0, 35.0);
	const FVector At = bWet ? WetAt : Look;
	if (!Camera)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, (At - Eye).Rotation(), P);
	}
	else Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
	if (Camera && Camera->GetCameraComponent())
	{
		// The oiled wing filling the middle of the view, at a fixed exposure so before and after compare.
		UCameraComponent* Cam = Camera->GetCameraComponent();
		Cam->SetFieldOfView(bWet ? 20.f : 90.f);
		// (The eye adapts to the dry wing during the bare seconds; Ask freezes it there.)
		Cam->PostProcessSettings.bOverride_AutoExposureSpeedUp = false;
		Cam->PostProcessSettings.bOverride_AutoExposureSpeedDown = false;
		Cam->PostProcessBlendWeight = 1.f;
		// (No prompt over the middle of the view.)
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
			if (PC->MyHUD) PC->MyHUD->bShowHUD = !bWet;
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (Camera) PC->SetViewTargetWithBlend(Camera, 0.f);
}

void ADIWorkFxCheck::Feed(const FCase& C, float Dt)
{
	UNiagaraComponent* N = Fx;
	if (!N) return;
	Clock += Dt;
	const FLinearColor Rust(0.32f, 0.16f, 0.07f), Olive(0.17f, 0.19f, 0.10f);
	if (C.Name == TEXT("oilwet"))
	{
		// The can held 3 s over the wing's top from 25 cm, as a hand would; where it lands, wetted as the game does.
		const bool bOn = Clock < 3.0;
		const FVector Nozzle = WetAt + (WetNormal + Out * 0.4).GetSafeNormal() * 25.0;
		const DeadIronJet::JetTuning T = DeadIronJet::JetTuning::Of(DeadIronJet::EJet::Oil);
		N->SetVariablePosition(TEXT("User.Nozzle"), Nozzle);
		N->SetVariableVec3(TEXT("User.Aim"), (WetAt - Nozzle).GetSafeNormal());
		N->SetVariableFloat(TEXT("User.Firing"), bOn ? 1.f : 0.f);
		N->SetVariableFloat(TEXT("User.Rate"), float(T.Rate));
		N->SetVariableFloat(TEXT("User.Speed"), float(T.Speed));
		N->SetVariableFloat(TEXT("User.Cone"), float(T.Cone));
		N->SetVariableFloat(TEXT("User.Reach"), float(T.Reach));
		N->SetVariableFloat(TEXT("User.Hit"), 1.f);
		N->SetVariablePosition(TEXT("User.HitAt"), WetAt);
		N->SetVariableVec3(TEXT("User.HitNormal"), WetNormal);
		N->SetVariableFloat(TEXT("User.FloorZ"), float(Floor.Z));
		N->SetVariableLinearColor(TEXT("User.Colour"), FDIOilSquirt::OilColour());
		DIAuthoredFx::Cover(N, FBox(WetAt - FVector(150.0), WetAt + FVector(150.0)));
		if (FMath::FloorToInt(Clock) != FMath::FloorToInt(Clock - Dt))
			UE_LOG(LogDeadIron, Display, TEXT("workfx check: oilwet: %.0f s, spots on the wing %d"), Clock, UDIOilSpots::Get(this) && UDIOilSpots::Get(this)->On(WingFace.Get()) ? UDIOilSpots::Get(this)->On(WingFace.Get())->Count() : 0);
		if (bOn && !bWingFailed)
			if (UDIOilSpots* Spots = UDIOilSpots::Get(this))
			{
				// (A little scatter round the aim, as the jet wanders.)
				const FVector Side = FVector::CrossProduct(WetNormal, Out).GetSafeNormal();
				const FVector Hit = WetAt + Side * (1.5 * FMath::Sin(Clock * 5.0)) + FVector::CrossProduct(WetNormal, Side) * (1.5 * FMath::Cos(Clock * 3.0));
				if (!Spots->Land(WingFace.Get(), Hit, WetNormal, FDIOilSquirt::MlPerSecond * Dt))
				{
					bWingFailed = true;
					Fail(TEXT("workfx:oilwet"), TEXT("the wing's material can't show sprayed oil: no OilSpot parameters (run Tools/ue_build_vehicle_materials.py and Tools/ue_build_workshop.py with graphics)"));
				}
			}
		return;
	}
	if (C.Name == TEXT("blast") || C.Name == TEXT("paint") || C.Name == TEXT("oil"))
	{
		const DeadIronJet::EJet K = C.Name == TEXT("blast") ? DeadIronJet::EJet::Grit : C.Name == TEXT("paint") ? DeadIronJet::EJet::Paint : DeadIronJet::EJet::Oil;
		const DeadIronJet::JetTuning T = DeadIronJet::JetTuning::Of(K);
		const double Stand = K == DeadIronJet::EJet::Oil ? 30.0 : 55.0;
		// The nozzle swept slowly along her side, as a hand would.
		const FVector Along = FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal();
		const FVector Nozzle = Subject + Out * Stand + Along * (12.0 * FMath::Sin(Clock * 1.3)) + FVector(0, 0, 8.0);
		N->SetVariablePosition(TEXT("User.Nozzle"), Nozzle);
		N->SetVariableVec3(TEXT("User.Aim"), (Subject - Nozzle).GetSafeNormal());
		N->SetVariableFloat(TEXT("User.Firing"), Clock < 4.5 ? 1.f : 0.f);
		N->SetVariableFloat(TEXT("User.Rate"), float(T.Rate));
		N->SetVariableFloat(TEXT("User.Speed"), float(T.Speed));
		N->SetVariableFloat(TEXT("User.Cone"), float(T.Cone));
		N->SetVariableFloat(TEXT("User.Reach"), float(T.Reach));
		N->SetVariableFloat(TEXT("User.Hit"), 1.f);
		N->SetVariablePosition(TEXT("User.HitAt"), Subject);
		N->SetVariableVec3(TEXT("User.HitNormal"), Out);
		N->SetVariableFloat(TEXT("User.FloorZ"), float(Floor.Z));
		N->SetVariableLinearColor(TEXT("User.Colour"), K == DeadIronJet::EJet::Grit ? Rust : K == DeadIronJet::EJet::Paint ? Olive : FDIOilSquirt::OilColour());
		FBox Box(EForceInit::ForceInit);
		Box += Nozzle;
		Box += Subject;
		Box = Box.ExpandBy(FMath::Max(150.0, 0.5 * double(T.Reach)));
		Box.Min.Z = FMath::Min(Box.Min.Z, double(Floor.Z) - 20.0);
		DIAuthoredFx::Cover(N, Box);
	}
	else if (C.Name == TEXT("weld"))
	{
		// Runs laid in bursts (struck 1.6 s, a breath, again), as a welder tacks and runs.
		const bool bArc = (Clock < 1.6 || Clock >= 2.0) && Clock < 5.0;   // (one rest, to see it struck again; lit when its picture is taken)
		const FVector Torch = (-Out + FVector(0, 0, -0.35)).GetSafeNormal();
		N->SetVariablePosition(TEXT("User.Arc"), Subject + FVector(0, 0, -6.0 + 4.0 * FMath::Fmod(Clock, 2.0)));
		N->SetVariableVec3(TEXT("User.Normal"), Out);
		N->SetVariableVec3(TEXT("User.Torch"), Torch);
		N->SetVariableFloat(TEXT("User.Arcing"), bArc ? 1.f : 0.f);
		N->SetVariableFloat(TEXT("User.Heat"), float(FMath::Clamp(Clock / 3.0, 0.0, 1.0)));
		N->SetVariableFloat(TEXT("User.FloorZ"), float(Floor.Z));
		DIAuthoredFx::Cover(N, FBox(FVector(Subject.X - 250.0, Subject.Y - 250.0, FMath::Min(Floor.Z, Subject.Z) - 20.0), FVector(Subject.X + 250.0, Subject.Y + 250.0, Subject.Z + 220.0)));
	}
	else if (C.Name == TEXT("sand"))
	{
		// The sander worked in small circles over filler on her side for 4.5 s, then lifted off: the dust hangs and settles.
		const FVector Along = FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal();
		const FVector Pad = Subject + Along * (6.0 * FMath::Cos(Clock * 4.0)) + FVector(0, 0, 6.0 * FMath::Sin(Clock * 4.0));
		N->SetVariablePosition(TEXT("User.At"), Pad);
		N->SetVariableVec3(TEXT("User.Normal"), Out);
		N->SetVariableFloat(TEXT("User.Sanding"), Clock < 4.5 ? 1.f : 0.f);
		N->SetVariableLinearColor(TEXT("User.Colour"), FLinearColor(0.64f, 0.62f, 0.57f));
		N->SetVariableFloat(TEXT("User.FloorZ"), float(Floor.Z));
		DIAuthoredFx::Cover(N, FBox(FVector(Subject.X - 200.0, Subject.Y - 200.0, FMath::Min(Floor.Z, Subject.Z) - 20.0), FVector(Subject.X + 200.0, Subject.Y + 200.0, Subject.Z + 150.0)));
	}
	else if (C.Name == TEXT("drip"))
	{
		// Oil off her sump: a bead swelling and a drop let go every 0.35 s, a puddle under it; coolant beside.
		const FVector From = Subject - Out * 40.0 - FVector(0, 0, 40.0);
		const FVector From2 = From + FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal() * 60.0;
		const float Bead = float(FMath::Fmod(Clock, 0.35) / 0.35);
		const FVector4f OilLook(0.04f, 0.03f, 0.015f, 0.f), WaterLook(0.1f, 0.45f, 0.2f, 1.f);
		TArray<FVector4f> BeadAt = {FVector4f(float(From.X), float(From.Y), float(From.Z), 0.25f + 0.2f * Bead), FVector4f(float(From2.X), float(From2.Y), float(From2.Z), 0.2f + 0.2f * Bead)};
		TArray<FVector4f> BeadLook = {OilLook, WaterLook};
		TArray<FVector4f> BornAt, BornVel, BornLook;
		Owed += Dt;
		if (Owed >= 0.35)
		{
			Owed -= 0.35;
			BornAt = {FVector4f(float(From.X), float(From.Y), float(From.Z), 0.3f), FVector4f(float(From2.X), float(From2.Y), float(From2.Z), 0.3f)};
			BornVel = {FVector4f(0.f, 0.f, -10.f, float(Floor.Z)), FVector4f(0.f, 0.f, -10.f, float(Floor.Z))};
			BornLook = BeadLook;
		}
		const FVector Pud(From.X, From.Y, Floor.Z + 0.3);
		const FVector Pud2(From2.X, From2.Y, Floor.Z + 0.4);
		TArray<FVector4f> PudAt = {FVector4f(float(Pud.X), float(Pud.Y), float(Pud.Z), 22.f + float(Clock)), FVector4f(float(Pud2.X), float(Pud2.Y), float(Pud2.Z), 15.f)};
		TArray<FVector4f> PudShape = {FVector4f(0.f, 0.f, 1.f, 0.3f), FVector4f(0.f, 0.f, 1.f, 0.7f)};
		TArray<FVector4f> Finish = {FVector4f(0.9f, 0.08f, 0.8f, 0.f), FVector4f(0.55f, 0.05f, 0.f, 1.f), FVector4f(0.7f, 0.06f, 0.5f, 1.f), FVector4f(0.4f, 0.04f, 0.f, 1.f)};
		using L = UNiagaraDataInterfaceArrayFunctionLibrary;
		L::SetNiagaraArrayVector4(N, TEXT("User.BeadAt"), TConstArrayView<FVector4f>(BeadAt));
		L::SetNiagaraArrayVector4(N, TEXT("User.BeadLook"), TConstArrayView<FVector4f>(BeadLook));
		L::SetNiagaraArrayVector4(N, TEXT("User.BornAt"), TConstArrayView<FVector4f>(BornAt));
		L::SetNiagaraArrayVector4(N, TEXT("User.BornVel"), TConstArrayView<FVector4f>(BornVel));
		L::SetNiagaraArrayVector4(N, TEXT("User.BornLook"), TConstArrayView<FVector4f>(BornLook));
		L::SetNiagaraArrayVector4(N, TEXT("User.PuddleAt"), TConstArrayView<FVector4f>(PudAt));
		L::SetNiagaraArrayVector4(N, TEXT("User.PuddleShape"), TConstArrayView<FVector4f>(PudShape));
		L::SetNiagaraArrayVector4(N, TEXT("User.PuddleLook"), TConstArrayView<FVector4f>(BeadLook));
		L::SetNiagaraArrayVector4(N, TEXT("User.FluidFinish"), TConstArrayView<FVector4f>(Finish));
		N->SetVariableInt(TEXT("User.Beads"), BeadAt.Num());
		N->SetVariableInt(TEXT("User.Born"), BornAt.Num());
		N->SetVariableInt(TEXT("User.Puddles"), PudAt.Num());
		FBox Box(EForceInit::ForceInit);
		for (const FVector4f& B : BeadAt) Box += FVector(B.X, B.Y, B.Z);
		for (const FVector4f& P : PudAt) Box += FBox::BuildAABB(FVector(P.X, P.Y, P.Z), FVector(P.W, P.W, 5.0));
		Box = Box.ExpandBy(60.0);
		Box.Min.Z = FMath::Min(Box.Min.Z, Floor.Z - 20.0);
		DIAuthoredFx::Cover(N, Box, false);
	}
	else if (C.Name == TEXT("spray"))
	{
		// A wheel running through water 30 cm deep at 3 m/s: drops up and back off the tread, mist with them.
		const FVector Fwd = FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal();
		const FVector At(Subject.X, Subject.Y, Floor.Z + 2.0);
		TArray<FVector4f> BornAt, BornVel, MistAt, MistVel;
		TArray<float> BornWater;
		const int32 Drops = FMath::RoundToInt32(420.0 * Dt);
		for (int32 I = 0; I < Drops; ++I)
		{
			const FVector P = At + Fwd * FMath::FRandRange(-25.0, 5.0) + Out * FMath::FRandRange(-20.0, 20.0);
			const FVector V = -Fwd * FMath::FRandRange(150.0, 420.0) + Out * FMath::FRandRange(-90.0, 90.0) + FVector(0, 0, FMath::FRandRange(180.0, 520.0));
			BornAt.Add(FVector4f(float(P.X), float(P.Y), float(P.Z), float(FMath::FRandRange(2.0, 7.5))));
			BornVel.Add(FVector4f(float(V.X), float(V.Y), float(V.Z), 1.1f));
			BornWater.Add(float(At.Z));
		}
		if (FMath::FRand() < 30.0 * Dt)
		{
			MistAt.Add(FVector4f(float(At.X), float(At.Y), float(At.Z + 30.0), 0.7f));
			MistVel.Add(FVector4f(float(-Fwd.X * 120.0), float(-Fwd.Y * 120.0), 40.f, 1.1f));
		}
		using L = UNiagaraDataInterfaceArrayFunctionLibrary;
		L::SetNiagaraArrayVector4(N, TEXT("User.BornAt"), TConstArrayView<FVector4f>(BornAt));
		L::SetNiagaraArrayVector4(N, TEXT("User.BornVel"), TConstArrayView<FVector4f>(BornVel));
		L::SetNiagaraArrayFloat(N, TEXT("User.BornWater"), BornWater);
		L::SetNiagaraArrayVector4(N, TEXT("User.MistAt"), TConstArrayView<FVector4f>(MistAt));
		L::SetNiagaraArrayVector4(N, TEXT("User.MistVel"), TConstArrayView<FVector4f>(MistVel));
		N->SetVariableInt(TEXT("User.Born"), BornAt.Num());
		N->SetVariableInt(TEXT("User.Mist"), MistAt.Num());
		// Drops fly up to ~3 m back and ~2.5 m up; mist drifts further.
		DIAuthoredFx::Cover(N, FBox(At - FVector(450.0, 450.0, 30.0), At + FVector(450.0, 450.0, 350.0)));
	}
}

void ADIWorkFxCheck::Judge(const FCase& C)
{
	const FString Step = TEXT("workfx:") + C.Name;
	if (!Fx) return Fail(Step, FString::Printf(TEXT("%s is missing"), *DIAuthoredFx::PathOf(C.System)));
	const double Ms = Mean(Times) * 1000.0;
	const double Cost = Ms - BaseMs;
	UE_LOG(LogDeadIron, Display, TEXT("workfx check: %s %.2f ms a frame (%.2f with nothing shown): costs %.2f ms, %.0f fps (its picture took %.0f ms, left out)"), *C.Name, Ms, BaseMs, Cost, Ms > 0 ? 1000.0 / Ms : 0.0, PictureMs);
	PictureMs = 0;
	if (C.Name == TEXT("oilwet"))
	{
		// (The look judged first, whatever the frame rate: the frame rate is judged after it.)
		if (bWingFailed || DryMean <= 0 || WetMean < 0) return Fail(Step, TEXT("couldn't lay the rusty wing or measure it (see the lines above)"));
		const double Dark = WetMean / DryMean, Gloss = WetPeak / FMath::Max(DryPeak, 1e-6);
		UE_LOG(LogDeadIron, Display, TEXT("workfx check: oilwet: dry rust mean %.4f peak %.4f; oiled mean %.4f peak %.4f (%.2f as bright, glint x%.2f)"), DryMean, DryPeak, WetMean, WetPeak, Dark, Gloss);
		if (Dark > OilDarkWant) return Fail(Step, FString::Printf(TEXT("oiled rust is %.2f as bright as dry (at most %.2f wanted): it doesn't read as wet"), Dark, OilDarkWant));
		if (Gloss < OilGlossWant) return Fail(Step, FString::Printf(TEXT("the lamp's glint on the oil is only x%.2f the dry rust's (x%.1f wanted): no sheen"), Gloss, OilGlossWant));
		Pass(FString::Printf(TEXT("workfx:oilwet:look (oiled rust %.2f as bright as dry, glint x%.1f; workfx_oilwet_dry.png, _wet.png)"), Dark, Gloss));
	}
	if (Ms > 1000.0 / MinFps) return Fail(Step, FString::Printf(TEXT("%.1f fps while it shows (%.1f without)"), 1000.0 / Ms, BaseMs > 0 ? 1000.0 / BaseMs : 0.0));
	if (Cost > C.BudgetMs) return Fail(Step, FString::Printf(TEXT("costs %.2f ms a frame (budget %.1f)"), Cost, C.BudgetMs));
	Pass(FString::Printf(TEXT("%s (%.2f ms, picture workfx_%s.png)"), *Step, Cost, *C.Name));
}

bool ADIWorkFxCheck::LayWing()
{
	// A Ranger's rear wing, fully rusted, laid flat on the ground in front of her side (as the blaster's check
	// lays one), top up.
	UStaticMesh* Mesh = ADITruck::PartMeshOf(TEXT("Ranger"), TEXT("rearWingL"));
	if (!Mesh)
	{
		Fail(TEXT("workfx:oilwet"), TEXT("no Ranger rearWingL mesh under /Game/Vehicles/Ranger (Tools/vehicles/ue_import_vehicles.py)"));
		return false;
	}
	const FVector Ground = Floor + Out * 70.0;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADILoosePart* L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(Ground + FVector(0, 0, 5.0)), SP);
	if (!L)
	{
		Fail(TEXT("workfx:oilwet"), TEXT("couldn't lay a wing"));
		return false;
	}
	FDIPartFinish F = DIWorkshopLook::Starting(TEXT("rearWingL"), 1.0f);
	F.Rust = 1.f;
	L->HostInit(TEXT("ranger"), TEXT("rearWingL"), Mesh, 8.f, F);
	L->HostPutDown(FTransform(FRotator::ZeroRotator, Ground));
	Wing = L;
	// Its top, straight down onto its middle.
	FVector Mid, Half;
	L->GetActorBounds(false, Mid, Half);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkFxWing), true);
	FHitResult Hit;
	bool bTop = false;
	for (int32 Try = 0; Try < 9 && !bTop; ++Try)
	{
		const FVector From = Mid + FVector(Half.X * 0.3 * ((Try % 3) - 1), Half.Y * 0.3 * ((Try / 3) - 1), Half.Z + 60.0);
		bTop = GetWorld()->LineTraceSingleByChannel(Hit, From, From - FVector(0, 0, Half.Z * 2.0 + 120.0), ECC_Visibility, Q) && Hit.GetActor() == L && Hit.ImpactNormal.Z > 0.5;
	}
	if (!bTop)
	{
		Fail(TEXT("workfx:oilwet"), TEXT("couldn't find the laid wing's top face"));
		return false;
	}
	WetAt = Hit.ImpactPoint;
	WetNormal = Hit.ImpactNormal;
	WingFace = Hit.GetComponent();
	// The eye 60 cm off, 40 degrees up from the face; the lamp where the eye sees its reflection (the mirror of
	// the eye in the face's normal), 80 cm off: a dry, rough rust scatters it, a wet film shines it back.
	const FVector Side = FVector::CrossProduct(WetNormal, FVector::CrossProduct(Out, WetNormal)).GetSafeNormal();
	const FVector ToEye = (WetNormal * FMath::Sin(FMath::DegreesToRadians(40.0)) + Side * FMath::Cos(FMath::DegreesToRadians(40.0))).GetSafeNormal();
	WetEye = WetAt + ToEye * 60.0;
	const FVector ToLamp = (2.0 * FVector::DotProduct(ToEye, WetNormal) * WetNormal - ToEye).GetSafeNormal();
	if (!Glint)
	{
		Glint = NewObject<UPointLightComponent>(this);
		Glint->SetupAttachment(RootComponent);
		Glint->RegisterComponent();
	}
	Glint->SetIntensityUnits(ELightUnits::Lumens);
	Glint->SetIntensity(1200.f);
	Glint->SetSourceRadius(1.5f);
	Glint->SetCastShadows(false);   // (its glint is all it is for)
	Glint->SetAttenuationRadius(400.f);
	Glint->SetWorldLocation(WetAt + ToLamp * 80.0);
	UE_LOG(LogDeadIron, Display, TEXT("workfx check: oilwet: a rusty wing laid at %s, its top at %s (normal %s)"), *Ground.ToString(), *WetAt.ToString(), *WetNormal.ToString());
	return true;
}

void ADIWorkFxCheck::Ask(int32 Which)
{
	// The exposure held where it is, so the dry and the oiled pictures compare.
	if (Which == 1 && Camera && Camera->GetCameraComponent())
	{
		FPostProcessSettings& PP = Camera->GetCameraComponent()->PostProcessSettings;
		PP.bOverride_AutoExposureSpeedUp = PP.bOverride_AutoExposureSpeedDown = true;
		PP.AutoExposureSpeedUp = PP.AutoExposureSpeedDown = 0.01f;
	}
	Asked = Which;
	bGot = false;
	CaptureHook = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &ADIWorkFxCheck::Captured);
	FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("workfx_oilwet_capture.png"), false, false);
}

void ADIWorkFxCheck::Captured(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	UGameViewportClient::OnScreenshotCaptured().Remove(CaptureHook);
	Got = Colors;
	GotSize = FIntPoint(Width, Height);
	bGot = true;
}

bool ADIWorkFxCheck::Measure(const TArray<FColor>& Raw, FIntPoint Size, double& OutMean, double& OutPeak, const TCHAR* Shot)
{
	if (Raw.Num() != Size.X * Size.Y || Size.X < 256 || Size.Y < 256)
	{
		Fail(TEXT("workfx:oilwet"), FString::Printf(TEXT("the screen's picture came back %d x %d with %d pixels"), Size.X, Size.Y, Raw.Num()));
		return false;
	}
	// The middle 256 x 256, as linear light (the screen's sRGB undone).
	const int32 X0 = Size.X / 2 - 128, Y0 = Size.Y / 2 - 128;
	if (X0 < 0 || Y0 < 0) return false;
	TArray<FLinearColor> Px;
	Px.Reserve(256 * 256);
	for (int32 Y = 0; Y < 256; ++Y)
		for (int32 X = 0; X < 256; ++X) Px.Add(FLinearColor::FromSRGBColor(Raw[(Y0 + Y) * Size.X + X0 + X]));
	// The middle of the view, where the lamp's reflection falls: a disc half its width (inside the spot).
	TArray<double> Lum;
	double Sum = 0;
	for (int32 Y = 0; Y < 256; ++Y)
		for (int32 X = 0; X < 256; ++X)
		{
			if (FMath::Square(X - 127.5) + FMath::Square(Y - 127.5) > FMath::Square(64.0)) continue;
			const FLinearColor& C = Px[Y * 256 + X];
			const double L = 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B;
			if (!FMath::IsFinite(L)) continue;
			Lum.Add(L);
			Sum += L;
		}
	if (Lum.Num() < 100) return false;
	Lum.Sort();
	OutMean = Sum / Lum.Num();
	OutPeak = Lum[FMath::Min(Lum.Num() - 1, int32(Lum.Num() * 0.98))];
	// (A picture of what was measured: the middle of the screen as it showed.)
	TArray<FColor> Pic;
	Pic.Reserve(256 * 256);
	for (int32 Y = 0; Y < 256; ++Y)
		for (int32 X = 0; X < 256; ++X) Pic.Add(Raw[(Y0 + Y) * Size.X + X0 + X]);
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(256, 256, Pic, Png);
	FFileHelper::SaveArrayToFile(Png, *(FPaths::ScreenShotDir() / FString::Printf(TEXT("workfx_oilwet_%s.png"), Shot)));
	return true;
}

void ADIWorkFxCheck::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	if (Age > Timeout)
	{
		Fail(TEXT("workfx"), TEXT("timed out"));
		return Quit();
	}
	if (Case == -2)
	{
		if (Age < 3.0) return;
		// The contracts first: every authored system there, with every parameter the game sets.
		if (CaseAt == 0)
		{
			for (const DIAuthoredFx::FContract& C : DIAuthoredFx::Contracts())
			{
				const FString Step = FString::Printf(TEXT("workfx:contract:%s"), C.System);
				const FString Why = DIAuthoredFx::Check(DIAuthoredFx::Load(C.System), C);
				if (Why.IsEmpty()) Pass(Step);
				else Fail(Step, Why);
			}
			CaseAt = Age;
			// (Uncapped and VSync off, so a frame's cost reads as itself, not the screen's 60.)
			GEngine->Exec(GetWorld(), TEXT("r.VSync 0"));
			GEngine->Exec(GetWorld(), TEXT("t.MaxFPS 0"));
		}
		if (!FindTruck())
		{
			if (Age > 60.0)
			{
				Fail(TEXT("workfx"), TEXT("couldn't stand a Ranger to show the effects against"));
				Quit();
			}
			return;
		}
		Start(-1);
		// (The cost of nothing shown, from where the blaster is filmed.)
		const FVector Eye = Subject + Out * 180.0 + FVector(0, 0, 35.0);
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, (Subject - Eye).Rotation(), P);
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
			if (Camera) PC->SetViewTargetWithBlend(Camera, 0.f);
		return;
	}
	const double In = Age - CaseAt;
	// (Not the frames that take and save the picture: that hitch is the check's, not the effect's.)
	const bool bPicture = !bBare && Case >= 0 && In > 3.45 && In < 4.2;
	if (In > Settle && !bPicture) Times.Add(DeltaSeconds);
	else if (bPicture) PictureMs = FMath::Max(PictureMs, double(DeltaSeconds) * 1000.0);
	if (Case == -1)
	{
		if (In < Each * 0.5) return;
		BaseMs = Mean(Times) * 1000.0;
		return Start(0);
	}
	const FCase& C = Cases[Case];
	if (bBare)
	{
		// What this view costs with nothing shown: some look out over the estate, so one view can't stand for all.
		if (In < Each * 0.5) return;
		BaseMs = Mean(Times) * 1000.0;
		if (C.Name == TEXT("oilwet") && !bWingFailed)
		{
			// (The dry picture first: the jet starts once it has come back.)
			if (Asked == 0) Ask(1);
			if (!bGot)
			{
				if (In > Each * 0.5 + 5.0) { Fail(TEXT("workfx:oilwet"), TEXT("the dry picture never came back")); bWingFailed = true; }
				else return;
			}
			else if (!Measure(Got, GotSize, DryMean, DryPeak, TEXT("dry"))) bWingFailed = true;
			Asked = 0;
			bGot = false;
		}
		bBare = false;
		CaseAt = Age;
		Times.Reset();
		Fx = DIAuthoredFx::Make(this, C.System, FName(*(TEXT("Check_") + C.Name)));
		if (Fx) Fx->Activate(true);
		return;
	}
	Feed(C, DeltaSeconds);
	if (!bShot && In > 3.5)
	{
		bShot = true;
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("workfx_%s.png"), *C.Name), false, false);
	}
	if (C.Name == TEXT("oilwet") && Fx && In > Each - 1.2 && Fx->IsActive()) Fx->DeactivateImmediate();   // (nothing in the air over it)
	if (C.Name == TEXT("oilwet") && WetMean < 0 && In > Each - 0.6 && !bWingFailed)
	{
		if (Asked == 0)
		{
			UE_LOG(LogDeadIron, Display, TEXT("workfx check: oilwet: measuring the oiled wing"));
			Ask(2);
		}
		if (bGot)
		{
			if (!Measure(Got, GotSize, WetMean, WetPeak, TEXT("wet"))) bWingFailed = true;
			Asked = 0;
			bGot = false;
		}
		else if (In > Each + 5.0) { Fail(TEXT("workfx:oilwet"), TEXT("the oiled picture never came back")); bWingFailed = true; }
		if (WetMean < 0 && !bWingFailed) return;
	}
	if (In < Each) return;
	Judge(C);
	if (Case + 1 < Cases.Num()) return Start(Case + 1);
	Quit();
}

void UDIWorkFxCheckSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!ADIWorkFxCheck::IsAsked() || InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADIWorkFxCheck>(ADIWorkFxCheck::StaticClass(), FTransform::Identity, P);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: workfx on %s"), *InWorld.GetMapName());
}

bool UDIWorkFxCheckSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
