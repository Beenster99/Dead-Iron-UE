#include "Recovery/DIRecoveryTest.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Net/UnrealNetwork.h"
#include "Ground/GroundMemorySubsystem.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Recovery/DIProvingGround.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Sim/Ground/DigMap.h"
#include "Vehicle/DITruckFrame.h"
#include "Recovery/DIRecoveryHands.h"
#include "Recovery/DIRecoveryState.h"
#include "Sim/Recovery/Recovery.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

using DeadIronSim::EHook;

ADIRecoveryTest::ADIRecoveryTest()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
}

void ADIRecoveryTest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIRecoveryTest, Phase);
	DOREPLIFETIME(ADIRecoveryTest, Step);
	DOREPLIFETIME(ADIRecoveryTest, Truck);
	DOREPLIFETIME(ADIRecoveryTest, Target);
}

FString ADIRecoveryTest::Role()
{
	FString R;
	FParse::Value(FCommandLine::Get(), TEXT("DIRecoveryTest="), R);
	return R.ToLower();
}

void ADIRecoveryTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIRecoveryTest::Fail(UObject* Ctx, const FString& S, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *S, *Why);
	Quit(Ctx);
}

void ADIRecoveryTest::Quit(UObject* Ctx)
{
	UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	UKismetSystemLibrary::QuitGame(Ctx, W ? W->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIRecoveryTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	PhaseAge += DeltaSeconds;
	if (bFailed) return;
	if (HasAuthority()) TickHost(DeltaSeconds);
	else if (Role() == TEXT("guest")) TickGuest();
}

void ADIRecoveryTest::Ask(int32 InPhase)
{
	Phase = InPhase;
	Step++;
	PhaseAge = 0;
}

bool ADIRecoveryTest::Place(APawn* P, const FVector& At)
{
	if (!P) return false;
	// Standing there, a little above the ground (the character's middle).
	return P->TeleportTo(At + FVector(0, 0, 100.f), FRotator(0.f, P->GetActorRotation().Yaw, 0.f), false, true);
}

void ADIRecoveryTest::Next()
{
	Run++;
	Stage = 0;
	PhaseAge = 0;
}

void ADIRecoveryTest::LooseShovel()
{
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDIKitComponent* K = UDIKitComponent::Of(Me);
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	UGroundMemorySubsystem* M = UGroundMemorySubsystem::Get(this);
	if (!Me || !K || !R || !M || !K->HandsEmpty())
	{
		Fail(this, TEXT("recovery:loose-shovel"), TEXT("no host player on foot with empty hands"));
		return;
	}
	// As the shop's delivery or a shelf has one: a shovel no truck's kit ever had.
	ADIKitItem* I = ADIKitItem::SpawnKind(W, TEXT("shovel"), Me->GetActorTransform());
	if (!I || !K->HostTake(I))
	{
		Fail(this, TEXT("recovery:loose-shovel"), TEXT("the shovel could not be taken in hand"));
		return;
	}
	const FVector At = Me->GetActorLocation() + FRotator(0.f, Me->GetActorRotation().Yaw, 0.f).Vector() * 150.f;
	const DeadIronSim::V3 S = DITruckFrame::FromUnreal(At);
	const double Before = M->Map().HeightAt(S.x, S.z);
	FString Why;
	const bool bDug = R->HostShovel(Me, At, &Why);
	const double After = M->Map().HeightAt(S.x, S.z);
	if (bDug && After < Before - 0.05) Pass(TEXT("recovery:loose-shovel-digs"));
	else Fail(this, TEXT("recovery:loose-shovel-digs"), FString::Printf(TEXT("dug %d, ground %.3f m to %.3f m: %s"), bDug ? 1 : 0, Before, After, *Why));
	K->HostDropCarried();
}

void ADIRecoveryTest::TickHost(float Dt)
{
	(void)Dt;
	UWorld* W = GetWorld();
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const ADIProvingGround* PG = ADIProvingGround::Find(W);
	if (!W || !R || !Trucks)
	{
		bFailed = true;
		Fail(this, TEXT("recovery:setup"), TEXT("no recovery or truck subsystem"));
		return;
	}
	if (!PG)
	{
		bFailed = true;
		Fail(this, TEXT("recovery:setup"), TEXT("not on the proving ground (/Game/Maps/Proving)"));
		return;
	}
	// All three done: the guest is told to finish (and may leave before the host does: no join check now).
	if (Runs.Num() > 0 && Run >= Runs.Num())
	{
		if (Phase != 9)
		{
			Pass(TEXT("recovery:all-three"));
			LooseShovel();
			Ask(9);
		}
		else if (PhaseAge > 10.0)
		{
			Pass(TEXT("recovery:host-done"));
			SetActorTickEnabled(false);
			Quit(this);
		}
		return;
	}
	// The guest: a player whose controller is on another machine.
	if (!Guest.IsValid())
	{
		for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
			if (APlayerController* PC = It->Get())
				if (!PC->IsLocalController() && PC->GetPawn() && !Cast<ADITruck>(PC->GetPawn())) Guest = PC->GetPawn();
		if (!Guest.IsValid())
		{
			if (Age > 240.0)
			{
				bFailed = true;
				Fail(this, TEXT("recovery:joined"), TEXT("no guest after 4 minutes"));
			}
			return;
		}
		Pass(TEXT("recovery:joined"));
	}
	APawn* G = Guest.Get();
	// The runs, once the jobs are stood and set up.
	if (Run < 0)
	{
		if (R->Jobs().Num() < 3 || Age < 5.0) return;
		for (const UDIRecoverySubsystem::FJob& J : R->Jobs())
		{
			const ADITruck* T = J.Truck.Get();
			if (!T || !T->SimState()) return;
			const DeadIronSim::V3 At = T->SimState()->Pos;
			FJobRun N;
			N.Name = J.Job == DeadIronSim::EJob::Bogged ? TEXT("bogged") : (J.Job == DeadIronSim::EJob::OverTheEdge ? TEXT("over-the-edge") : TEXT("dead-on-hill"));
			// As the traces Dead Iron's model was checked on (Tools/recovery_sim): from the firm track
			// behind her by her rear hook; from beside her by her uppermost rail; from the hill's top by
			// her front hook.
			switch (J.Job)
			{
			case DeadIronSim::EJob::Bogged:
				N.Point = TEXT("rear"), N.X = At.x, N.Z = At.z + 26.0, N.Yaw = PI, N.bBrake = true, N.bFreeHer = true;
				break;
			case DeadIronSim::EJob::OverTheEdge:
				N.Point = TEXT("left"), N.X = At.x - 13.0, N.Z = At.z, N.Yaw = -PI / 2, N.bBrake = false, N.bFreeHer = false;
				break;
			default:
				N.Point = TEXT("front"), N.X = At.x, N.Z = At.z - 28.0, N.Yaw = PI, N.bBrake = true, N.bFreeHer = true;
				break;
			}
			Runs.Add(N);
		}
		Next();
	}
	FJobRun& J = Runs[Run];
	const UDIRecoverySubsystem::FJob& Job = R->Jobs()[Run];
	ADITruck* Her = Job.Truck.Get();
	ADITruck* By = J.By.Get();
	const ADIRecoveryState* S = R->State();
	auto Failed = [this, &J](const FString& Why) {
		bFailed = true;
		Fail(this, TEXT("recovery:") + J.Name, Why);
	};
	if (!Her || !S)
	{
		Failed(TEXT("her truck has gone"));
		return;
	}
	switch (Stage)
	{
	case 0:
		if (!By)
		{
			By = Trucks->Spawn(TEXT("ranger"), PG->OnGround(J.X, J.Z), ADIProvingGround::UnrealYaw(J.Yaw));
			J.By = By;
			if (!By)
			{
				Failed(TEXT("no room to stand a truck to recover her with"));
				return;
			}
		}
		if (PhaseAge < 3.0 || R->SlotOf(By) < 0) return;
		if (J.bFreeHer)
		{
			// (Someone has been in her and let her handbrake off, as the traces do.)
			FDITruckControls C = Her->AppliedControls();
			C.bHandbrake = false;
			Her->HostSetControls(C);
		}
		{
			FVector Rest;
			R->HookRest(By, Rest);
			const FVector Ahead = (Rest - By->GetActorLocation()).GetSafeNormal2D();
			Place(G, Rest + Ahead * 120.f - FVector(0, 0, Rest.Z - PG->OnGround(Rest.X / 100.0, Rest.Y / 100.0).Z));
		}
		Truck = By;
		Ask(1);
		Stage = 1;
		break;
	case 1:
		if (R->HookHeldBy(G) == By)
		{
			Pass(TEXT("recovery:") + J.Name + TEXT(":hook-taken"));
			Target = FDIHookTarget();
			Target.Truck = Her;
			const DeadIronSim::RecoverySpec* Spec = R->SpecOf(Her->Kind);
			Target.Point = Spec ? Spec->Point(TCHAR_TO_UTF8(*J.Point)) : -1;
			FVector At, F;
			if (!R->TargetAt(Target, At) || !R->Fairlead(By, F))
			{
				Failed(TEXT("her tow point is not there: ") + J.Point);
				return;
			}
			const FVector Back = FVector(F.X - At.X, F.Y - At.Y, 0.0).GetSafeNormal();
			const FVector Stand = At + Back * 120.f;
			Place(G, PG->OnGround(Stand.X / 100.0, Stand.Y / 100.0));
			Ask(2);
			Stage = 2;
		}
		else if (PhaseAge > 8.0)
		{
			if (Step > 8)
			{
				Failed(TEXT("the guest never had the hook"));
				return;
			}
			Ask(1);
		}
		break;
	case 2:
	{
		const FDIWinchSnap* W2 = S->WinchOf(By);
		if (W2 && EHook(W2->Hook) == EHook::Anchored)
		{
			Pass(TEXT("recovery:") + J.Name + TEXT(":hook-on"));
			// Out of the cable's way.
			const FVector Side = FVector::CrossProduct((Her->GetActorLocation() - By->GetActorLocation()).GetSafeNormal2D(), FVector::UpVector);
			const FVector Away = G->GetActorLocation() + Side * 800.f;
			Place(G, PG->OnGround(Away.X / 100.0, Away.Y / 100.0));
			Stage = 3;
			PhaseAge = 0;
		}
		else if (PhaseAge > 8.0)
		{
			if (Step > 16)
			{
				Failed(TEXT("the hook never went on"));
				return;
			}
			Ask(2);
		}
		break;
	}
	case 3:
	case 4:
	{
		// Her rescuer driven from her seat: started, on her brake, a fast idle, the winch wound in.
		const DeadIronSim::TruckState* BS = By->SimState();
		FDITruckControls C = By->AppliedControls();
		C.bMaster = true;
		C.bStarter = BS && !BS->Engine.Running && PhaseAge < 18.0 && FMath::Fmod(PhaseAge, 6.0) < 4.0; // (cranked in bursts, as a driver would)
		C.Brake = J.bBrake ? 1.f : 0.f;
		C.HandThrottle = BS && BS->Engine.Running ? 0.75f : 0.f;
		By->HostSetControls(C);
		const double Off = FVector::Dist2D(Her->GetActorLocation(), Job.Goal);
		if (Stage == 3 && BS && BS->Engine.Running) R->HostLever(By, By, 1);
		if (Stage == 3 && PhaseAge > 20.0 && !(BS && BS->Engine.Running))
		{
			// (The winch is driven by her engine: a fault dealt to her stops the job before it starts.)
			Failed(TEXT("her rescuer's engine never started (run with -DIFault=healthy)"));
			return;
		}
		// Where it's wanted, and on its wheels: a truck over the edge is wanted where it lies, so being
		// there is not enough (the winch would never wind); it has to be righted first.
		const DeadIronSim::TruckState* HerState = Her->SimState();
		const bool bUpright = HerState && DeadIronSim::Upright(*HerState) > 0.9; // (as Recovered asks)
		if (Stage == 3 && Off < Job.Radius * 0.8 && bUpright)
		{
			// The winch held, its handbrake on.
			R->HostLever(By, By, 0);
			FDITruckControls H = Her->AppliedControls();
			H.bHandbrake = true;
			Her->HostSetControls(H);
			Stage = 4;
			PhaseAge = 0;
		}
		if (Job.bDone)
		{
			R->HostLever(By, By, 0);
			Pass(TEXT("recovery:") + J.Name);
			Next();
			return;
		}
		if ((Stage == 3 && PhaseAge > 150.0) || (Stage == 4 && PhaseAge > 30.0))
		{
			const DeadIronSim::TruckState* HS = Her->SimState();
			const FDIWinchSnap* WS = R->State() ? R->State()->WinchOf(By) : nullptr;
			Failed(FString::Printf(TEXT("not out: %.1f m from where she's wanted, upright %.2f, speed %.2f m/s; her rescuer's engine %s at %.0f rpm, winch lever %d, cable %.1f m, tension %.0f N"),
				Off / 100.0, HS ? DeadIronSim::Upright(*HS) : 0.0, HS ? HS->Vel.Length() : 0.0, BS && BS->Engine.Running ? TEXT("running") : TEXT("stopped"), BS ? BS->Engine.Rpm : 0.0,
				WS ? int32(WS->Lever) : -9, WS ? WS->Cable : -1.0, WS ? WS->Tension : -1.0));
			return;
		}
		break;
	}
	default:
		break;
	}
}

void ADIRecoveryTest::TickGuest()
{
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDIRecoveryHands* Hands = PC ? PC->FindComponentByClass<UDIRecoveryHands>() : nullptr;
	UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	const ADIRecoveryState* S = R ? R->State() : nullptr;
	if (!Me || !Hands || !S)
	{
		if (Age > 120.0)
		{
			bFailed = true;
			Fail(this, TEXT("recovery:guest-hands"), TEXT("no character, recovery hands or recovery state on the guest"));
		}
		return;
	}
	for (const FDIWinchSnap& Wn : S->Winches)
	{
		if (!bSawHook && EHook(Wn.Hook) == EHook::Held && Wn.Holder == Me)
		{
			bSawHook = true;
			Pass(TEXT("recovery:guest-held-hook"));
		}
		if (!bSawPull && Wn.Tension > 2000.f)
		{
			bSawPull = true;
			Pass(TEXT("recovery:guest-saw-pull"));
		}
	}
	if (Step == DoneStep) return;
	if (Phase == 1 && IsValid(Truck))
	{
		FVector Rest;
		if (R->HookRest(Truck, Rest) && FVector::Dist(Me->GetActorLocation(), Rest) < 400.f)
		{
			Hands->ServerTakeHook(Truck, 0);
			DoneStep = Step;
		}
	}
	else if (Phase == 2)
	{
		FVector At;
		if (R->TargetAt(Target, At) && FVector::Dist(Me->GetActorLocation(), At) < 400.f)
		{
			Hands->ServerAttachHook(Target);
			DoneStep = Step;
		}
	}
	else if (Phase == 9)
	{
		DoneStep = Step;
		if (bSawHook && bSawPull) Pass(TEXT("recovery:guest-done"));
		else
		{
			bFailed = true;
			Fail(this, TEXT("recovery:guest-done"), FString::Printf(TEXT("saw the hook in hand %d, saw the cable pull %d"), bSawHook ? 1 : 0, bSawPull ? 1 : 0));
			return;
		}
		Quit(this);
	}
	if (Age > 1200.0)
	{
		bFailed = true;
		Fail(this, TEXT("recovery:guest"), TEXT("still going after 20 minutes"));
	}
}
