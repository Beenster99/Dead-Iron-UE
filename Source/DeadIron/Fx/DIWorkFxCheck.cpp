#include "Fx/DIWorkFxCheck.h"

#include "Camera/CameraActor.h"
#include "DeadIron.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fx/DIAuthoredFx.h"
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
	// From beside the work, a little above it, looking at it (as the player's eye would be).
	const FVector Look = C.Name == TEXT("drip") ? Subject - FVector(0, 0, 60.0) : C.Name == TEXT("spray") ? FVector(Subject.X, Subject.Y, Floor.Z + 60.0) : Subject;
	const FVector Along = FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal();
	const FVector Eye = Look + Out * C.CameraCm * 0.8 + Along * C.CameraCm * 0.55 + FVector(0, 0, 35.0);
	if (!Camera)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, (Look - Eye).Rotation(), P);
	}
	else Camera->SetActorLocationAndRotation(Eye, (Look - Eye).Rotation());
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (Camera) PC->SetViewTargetWithBlend(Camera, 0.f);
}

void ADIWorkFxCheck::Feed(const FCase& C, float Dt)
{
	UNiagaraComponent* N = Fx;
	if (!N) return;
	Clock += Dt;
	const FLinearColor Rust(0.32f, 0.16f, 0.07f), Olive(0.17f, 0.19f, 0.10f), Amber(0.45f, 0.28f, 0.05f);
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
		N->SetVariableLinearColor(TEXT("User.Colour"), K == DeadIronJet::EJet::Grit ? Rust : K == DeadIronJet::EJet::Paint ? Olive : Amber);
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
	if (Ms > 1000.0 / MinFps) return Fail(Step, FString::Printf(TEXT("%.1f fps while it shows (%.1f without)"), 1000.0 / Ms, BaseMs > 0 ? 1000.0 / BaseMs : 0.0));
	if (Cost > C.BudgetMs) return Fail(Step, FString::Printf(TEXT("costs %.2f ms a frame (budget %.1f)"), Cost, C.BudgetMs));
	Pass(FString::Printf(TEXT("%s (%.2f ms, picture workfx_%s.png)"), *Step, Cost, *C.Name));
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
