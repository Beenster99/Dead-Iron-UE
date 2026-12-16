#include "Map/DIBarriersTest.h"
#include "DeadIron.h"
#include "Map/DIBarriers.h"
#include "Map/DIEstate.h"
#include "Sim/Map/EstateGround.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fix/DIFixComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeExit.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

namespace
{
constexpr double WalkFrom = 250.0;    // cm from the line she starts walking
constexpr double WalkFor = 6.0;       // s
constexpr double DriveFrom = 1500.0;  // cm from the line the ranger starts
constexpr double DriveFor = 40.0;     // s
constexpr double Reach = 300000.0;    // cm: sites this near where the player starts
}

bool ADIBarriersTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DIBarriersTest")); }

ADIBarriersTest::ADIBarriersTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;   // (as the other walking tests: her input before her movement ticks)
}

void ADIBarriersTest::Pass(const FString& Step, const FString& What)
{
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS barriers:%s %s"), *Step, *What);
}

void ADIBarriersTest::Fail(const FString& Step, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED barriers:%s: %s"), *Step, *Why);
}

bool ADIBarriersTest::Ground(const FVector& At, FVector& Out) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(TEXT("DIBarriersTestGround"), false);
	if (const ADIBarriers* B = ADIBarriers::Find(this)) Q.AddIgnoredActor(B);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->GetPawn()) Q.AddIgnoredActor(PC->GetPawn());
	if (!GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 5000), At - FVector(0, 0, 5000), ECC_Visibility, Q)) return false;
	Out = Hit.ImpactPoint;
	return true;
}

// The nearest piece to where the player started whose model's name holds Word, standing level, with level
// open ground Run either side of it (no tree, rock or building in the way at knee height and at 1.5 m).
bool ADIBarriersTest::PickSite(const TCHAR* Word, double Run, FSite& Out, bool bOwnCircles) const
{
	const ADIBarriers* B = ADIBarriers::Find(this);
	if (!B) return false;
	FCollisionQueryParams Q(TEXT("DIBarriersTestSite"), false);
	Q.AddIgnoredActor(B);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->GetPawn()) Q.AddIgnoredActor(PC->GetPawn());
	TArray<TPair<double, int32>> Near;
	for (int32 K = 0; K < B->PiecesRead(); ++K)
	{
		const FDIBarrierModel* M = B->PieceModel(K);
		if (!M || !M->Name.ToString().Contains(Word)) continue;
		const double D = FVector::Dist2D(B->PieceTransform(K).GetLocation(), Home);
		if (D < Reach) Near.Add({D, K});
	}
	Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& C) { return A.Key < C.Key; });
	int32 Tried = 0, NotLevel = 0, NoGround = 0, Slope = 0, InWay = 0, Rough = 0;
	ON_SCOPE_EXIT
	{
		if (Out.Piece == INDEX_NONE)
		{
			UE_LOG(LogDeadIron, Display, TEXT("barriers test: no %s site: %d within %.0f m, %d tried: %d not level, %d no ground, %d on a slope, %d a ditch or bank, %d something in the way"),
				Word, Near.Num(), Reach / 100.0, Tried, NotLevel, NoGround, Slope, Rough, InWay - Rough);
		}
	};
	for (const TPair<double, int32>& N : Near)
	{
		if (++Tried > 2000) break;
		const FTransform T = B->PieceTransform(N.Value);
		const FVector Along = T.GetUnitAxis(EAxis::X).GetSafeNormal2D();
		if (Along.IsNearlyZero() || FMath::Abs(T.GetUnitAxis(EAxis::X).Z) > 0.14) { ++NotLevel; continue; }   // (under 8 degrees along it)   // 
		FVector Across = FVector::CrossProduct(FVector::UpVector, Along).GetSafeNormal2D();
		if (FVector::DotProduct(Home - T.GetLocation(), Across) < 0) Across = -Across;
		FVector Mid, Near1, Far1;
		if (!Ground(T.GetLocation(), Mid) || !Ground(T.GetLocation() + Across * Run, Near1) || !Ground(T.GetLocation() - Across * Run, Far1)) { ++NoGround; continue; }
		if (FMath::Abs(Near1.Z - Mid.Z) > Run * 0.15 || FMath::Abs(Far1.Z - Mid.Z) > Run * 0.15) { ++Slope; continue; }   // (under 1 in 7)
		// Nothing in the way: the ground sampled every 2 m across, each step clear at 0.6 m and 1.5 m over it.
		bool bClear = true;
		FVector Last = Near1;
		for (double S = Run - 200.0; S >= -Run && bClear; S -= 200.0)
		{
			FVector G;
			if (!Ground(T.GetLocation() + Across * S, G)) { bClear = false; break; }
			// (No ditch or bank on the way: the ground within 50 cm of straight from one end to the other.)
			const double Line = Near1.Z + (Far1.Z - Near1.Z) * (Run - S) / (2.0 * Run);
			if (FMath::Abs(G.Z - Line) > 50.0) { bClear = false; ++Rough; break; }
			for (const double Up : {60.0, 150.0})
			{
				FHitResult Hit;
				if (GetWorld()->LineTraceSingleByChannel(Hit, Last + FVector(0, 0, Up), G + FVector(0, 0, Up), ECC_Visibility, Q)) { bClear = false; break; }
			}
			Last = G;
		}
		// Nor any of the trucks' solid circles (trees, walls) within 2 m of the way, but the line's own (a dyke's).
		if (bClear)
			if (const ADIEstate* E = ADIEstate::Find(this); E && E->Ground())
			{
				std::vector<DeadIronSim::Obstacle> Os;
				const FVector C = T.GetLocation();
				E->Ground()->ObstaclesNear(C.X / 100.0, C.Y / 100.0, Run / 100.0 + 4.0, Os);
				for (const DeadIronSim::Obstacle& O : Os)
				{
					const FVector D(O.X * 100.0 - C.X, O.Z * 100.0 - C.Y, 0.0);
					const double A = FVector::DotProduct(D, Along), X = FVector::DotProduct(D, Across);
					if (FMath::Abs(X) < 120.0 + O.R * 100.0 && bOwnCircles) continue;
					if (FMath::Abs(A) < 200.0 + O.R * 100.0 && FMath::Abs(X) < Run) { bClear = false; break; }
				}
			}
		if (!bClear) { ++InWay; continue; }
		UE_LOG(LogDeadIron, Display, TEXT("barriers test: %s site after %d tried (%d not level, %d on a slope, %d a ditch or bank, %d something in the way)"), Word, Tried, NotLevel, Slope, Rough, InWay - Rough);
		Out.Piece = N.Value;
		Out.At = FVector(T.GetLocation().X, T.GetLocation().Y, Mid.Z);
		Out.Across = Across;
		Out.What = FString::Printf(TEXT("%s at %s, %.0f m from the start"), *B->PieceModel(N.Value)->Name.ToString(), *Out.At.ToCompactString(), N.Key / 100.0);
		return true;
	}
	return false;
}

bool ADIBarriersTest::StartWalk(const FSite& S)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ACharacter* C = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	if (!C) return false;
	FVector Foot;
	if (!Ground(S.At + S.Across * WalkFrom, Foot)) return false;
	const FRotator Face(0, (-S.Across).Rotation().Yaw, 0);
	C->TeleportTo(Foot + FVector(0, 0, C->GetDefaultHalfHeight() + 10.0), Face, false, true);
	C->GetCharacterMovement()->StopMovementImmediately();
	C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	PC->SetControlRotation(Face);
	return true;
}

bool ADIBarriersTest::StartDrive(const FSite& S)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return false;
	if (Truck.IsValid()) Truck->Destroy();
	FVector From;
	if (!Ground(S.At + S.Across * DriveFrom, From)) return false;
	// (Spawn's yaw is where her nose heads: Vehicle/DITruckFrame SimYawOf.)
	Truck = Trucks->Spawn(TEXT("ranger"), From + FVector(0, 0, 60), (float)(-S.Across).Rotation().Yaw);
	bHealed = false;
	Nearest = 1e9;
	NextSay = 0;
	// The player out of the way, behind her.
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->GetPawn())
	{
		FVector Foot;
		if (Ground(S.At + S.Across * (DriveFrom + 800.0), Foot)) PC->GetPawn()->TeleportTo(Foot + FVector(0, 0, 120), FRotator(0, (-S.Across).Rotation().Yaw, 0), false, true);
	}
	return Truck.IsValid();
}

// One tick of a drive at the line: started, made healthy, then in first, low range, straight at it. True when done.
bool ADIBarriersTest::Drive(const FSite& S, bool bWantThrough, const FString& Step)
{
	const double In = Age - StageAt;
	ADITruck* T = Truck.Get();
	if (!T) { Fail(Step, TEXT("the ranger went")); return true; }
	if (!bHealed)
	{
		if (UDIFixComponent* F = T->FindComponentByClass<UDIFixComponent>())
		{
			bHealed = true;
			F->HostDeal(TEXT("healthy"));
		}
		else if (In > 10.0) { Fail(Step, TEXT("the ranger has no fix component")); return true; }
		return false;
	}
	const DeadIronSim::TruckState* St = T->SimState();
	FDITruckControls C = T->AppliedControls();
	C.bMaster = true;
	const bool bRunning = St && St->Engine.Running;
	C.bStarter = !bRunning;
	C.bHandbrake = !bRunning;
	C.Gear = bRunning ? 1 : 0;
	C.Range = 0;
	C.bFourWD = true;
	C.Throttle = bRunning ? 0.6f : 0.f;
	C.Brake = 0.f;
	const FVector Here = T->GetActorLocation();
	const FVector Nose = (-T->GetActorQuat().GetAxisY()).GetSafeNormal2D();   // (her nose is her actor's -Y)
	const FVector D = ((S.At - S.Across * 3000.0) - Here).GetSafeNormal2D();
	C.Steer = (float)FMath::Clamp(FMath::Atan2(Nose.X * D.Y - Nose.Y * D.X, FVector::DotProduct(Nose, D)) * 2.0, -1.0, 1.0);
	T->HostSetControls(C);
	const double Side = this->Side(S, Here);
	Nearest = FMath::Min(Nearest, FMath::Abs(Side));
	if (In >= NextSay && St)
	{
		NextSay = In + 5.0;
		FString Near;
		if (const ADIEstate* E = ADIEstate::Find(this); E && E->Ground())
		{
			std::vector<DeadIronSim::Obstacle> Os;
			E->Ground()->ObstaclesNear(Here.X / 100.0, Here.Y / 100.0, 6.0, Os);
			for (const DeadIronSim::Obstacle& O : Os) Near += FString::Printf(TEXT(" (%.1f, %.1f) r %.2f"), O.X - Here.X / 100.0, O.Z - Here.Y / 100.0, O.R);
		}
		// What her shape meets ahead (her parts block the truck channel's sweeps as the world's do), and her wheels.
		FString Ahead = TEXT("nothing");
		{
			FHitResult Hit;
			FCollisionQueryParams Q(TEXT("DIBarriersTestAhead"), false, T);
			const FVector Eye = Here + FVector(0, 0, 60);
			if (GetWorld()->SweepSingleByChannel(Hit, Eye, Eye + Nose * 400.0, FQuat::Identity, ECC_GameTraceChannel1, FCollisionShape::MakeSphere(60.f), Q))
			{
				const UPrimitiveComponent* HC = Hit.GetComponent();
				const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(HC);
				Ahead = FString::Printf(TEXT("%s (%s, %s, object type %d, to trucks %d, to pawns %d) at %.1f m"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"), HC ? *HC->GetName() : TEXT("?"),
					SM && SM->GetStaticMesh() ? *SM->GetStaticMesh()->GetName() : TEXT("?"), HC ? int32(HC->GetCollisionObjectType()) : -1,
					HC ? int32(HC->GetCollisionResponseToChannel(ECC_GameTraceChannel1)) : -1, HC ? int32(HC->GetCollisionResponseToChannel(ECC_Pawn)) : -1, Hit.Distance / 100.0);
			}
		}
		FString Wh;
		for (const FDIDrawnWheel& W : T->Wheels()) Wh += FString::Printf(TEXT(" %s%.2f"), W.bContact ? TEXT("") : TEXT("off "), W.Sink);
		UE_LOG(LogDeadIron, Display, TEXT("barriers test: %s at %.0f s: %s, %.2f m/s, %.1f m from the line (+ her side), at %s, gear %d, steer %.2f; ahead %s; wheels sunk%s; circles within 6 m:%s"), *Step, In,
			bRunning ? TEXT("running") : TEXT("not running"), St->Speed, Side / 100.0, *Here.ToCompactString(), int32(C.Gear), C.Steer, *Ahead, *Wh, Near.IsEmpty() ? TEXT(" none") : *Near);
	}
	if (Side < -600.0)
	{
		if (bWantThrough) Pass(Step, FString::Printf(TEXT("she went through, %.0f s (%s)"), In, *S.What));
		else Fail(Step, FString::Printf(TEXT("she drove through the line (%s)"), *S.What));
		return true;
	}
	if (In > DriveFor)
	{
		const double Speed = St ? St->Speed : 0.0;
		if (bWantThrough) Fail(Step, FString::Printf(TEXT("she never got through: %.1f m from the line, %.2f m/s, nearest %.1f m (%s)"), Side / 100.0, Speed, Nearest / 100.0, *S.What));
		else if (Nearest > 500.0) Fail(Step, FString::Printf(TEXT("she never reached it: nearest %.1f m (%s)"), Nearest / 100.0, *S.What));
		else Pass(Step, FString::Printf(TEXT("stopped %.1f m from the line's middle, %.2f m/s (%s)"), Side / 100.0, Speed, *S.What));
		return true;
	}
	return false;
}

void ADIBarriersTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const double In = Age - StageAt;
	ADIBarriers* B = ADIBarriers::Find(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ACharacter* Her = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	switch (Stage)
	{
	case 0:   // read and drawn
		if (Age > 180.0) { Fail(TEXT("drawn"), B ? TEXT("not all drawn after 3 minutes") : TEXT("no ADIBarriers in the level")); Next(100); return; }
		if (!B || !B->IsBuilt() || !Her || In < 5.0) return;
		Home = Her->GetActorLocation();
		if (B->PiecesRead() > 0 && B->PiecesDrawn() > 0) Pass(TEXT("drawn"), FString::Printf(TEXT("%d pieces read, %d drawn"), B->PiecesRead(), B->PiecesDrawn()));
		else Fail(TEXT("drawn"), FString::Printf(TEXT("%d pieces read, %d drawn"), B->PiecesRead(), B->PiecesDrawn()));
		if (!PickSite(TEXT("dry_stone_wall"), WalkFrom + 200.0, Dyke, true)) Fail(TEXT("walk_dyke"), TEXT("no level dyke with open ground both sides near the start"));
		if (!PickSite(TEXT("post_timber"), WalkFrom + 200.0, Post, false)) Fail(TEXT("walk_post"), TEXT("no level post with open ground both sides near the start"));
		if (!PickSite(TEXT("FenceWire_Deer"), DriveFrom + 600.0, Fence, false)) Fail(TEXT("drive_fence"), TEXT("no level deer fence with open ground both sides near the start"));
		if (!PickSite(TEXT("dry_stone_wall"), DriveFrom + 600.0, DykeCar, true)) Fail(TEXT("drive_dyke"), TEXT("no level dyke with open ground both sides near the start"));
		Next(FParse::Param(FCommandLine::Get(), TEXT("DIBarriersTestDrive")) ? 5 : Dyke.Piece != INDEX_NONE ? 1 : 3);   // (-DIBarriersTestDrive: the drives alone)
		return;
	case 1: case 3:   // walking at the dyke, then at the post
	{
		const FSite& S = Stage == 1 ? Dyke : Post;
		const FString Step = Stage == 1 ? TEXT("walk_dyke") : TEXT("walk_post");
		if (S.Piece == INDEX_NONE) { Next(Stage + 2); return; }
		if (!StartWalk(S)) { Fail(Step, TEXT("no player to walk")); Next(Stage + 2); return; }
		UE_LOG(LogDeadIron, Display, TEXT("barriers test: %s: %s"), *Step, *S.What);
		NextSay = 0;
		Next(Stage + 1);
		return;
	}
	case 2: case 4:
	{
		const FSite& S = Stage == 2 ? Dyke : Post;
		const FString Step = Stage == 2 ? TEXT("walk_dyke") : TEXT("walk_post");
		if (!Her) { Fail(Step, TEXT("the player went")); Next(Stage + 1); return; }
		if (In < 1.5) return;   // (the collision comes on in the chunks near her)
		Her->AddMovementInput(-S.Across, 1.0f);
		if (In >= NextSay)
		{
			NextSay = In + 1.0;
			const UCharacterMovementComponent* Mv = Her->GetCharacterMovement();
			UE_LOG(LogDeadIron, Display, TEXT("barriers test: %s at %.1f s: %.2f m from the line, %.2f m/s, mode %d, input ignored %d, tick %d, max %.0f, pending %s, last %s, local %d, at %s, %s"), *Step, In,
				Side(S, Her->GetActorLocation()) / 100.0, Her->GetVelocity().Size2D() / 100.0, Mv ? int32(Mv->MovementMode) : -1,
				PC && PC->IsMoveInputIgnored() ? 1 : 0, Mv && Mv->IsComponentTickEnabled() ? 1 : 0, Mv ? Mv->GetMaxSpeed() : -1.f,
				*Her->GetPendingMovementInputVector().ToCompactString(), *Her->GetLastMovementInputVector().ToCompactString(), Her->IsLocallyControlled() ? 1 : 0,
				*Her->GetActorLocation().ToCompactString(), *Her->GetName());
		}
		if (In < 1.5 + WalkFor) return;
		const double Side = this->Side(S, Her->GetActorLocation());
		if (Side < 0) Fail(Step, FString::Printf(TEXT("she walked through: %.2f m beyond (%s)"), -Side / 100.0, *S.What));
		else if (Side > WalkFrom - 80.0) Fail(Step, FString::Printf(TEXT("she hardly moved: %.2f m from the line (%s)"), Side / 100.0, *S.What));
		else Pass(Step, FString::Printf(TEXT("stopped %.2f m from its middle (%s)"), Side / 100.0, *S.What));
		Next(Stage + 1);
		return;
	}
	case 5:   // the ranger at the deer fence
		if (Fence.Piece == INDEX_NONE || !StartDrive(Fence)) { if (Fence.Piece != INDEX_NONE) Fail(TEXT("drive_fence"), TEXT("couldn't spawn a ranger")); Next(7); return; }
		UE_LOG(LogDeadIron, Display, TEXT("barriers test: drive_fence: %s"), *Fence.What);
		Next(6);
		return;
	case 6:
		if (Drive(Fence, true, TEXT("drive_fence"))) Next(7);
		return;
	case 7:   // and at a dyke
		if (DykeCar.Piece == INDEX_NONE || !StartDrive(DykeCar)) { if (DykeCar.Piece != INDEX_NONE) Fail(TEXT("drive_dyke"), TEXT("couldn't spawn a ranger")); Next(100); return; }
		UE_LOG(LogDeadIron, Display, TEXT("barriers test: drive_dyke: %s"), *DykeCar.What);
		Next(8);
		return;
	case 8:
		if (Drive(DykeCar, false, TEXT("drive_dyke"))) Next(100);
		return;
	default:
		if (bAll)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS barriers"));
		}
		SetActorTickEnabled(false);
		UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
}
