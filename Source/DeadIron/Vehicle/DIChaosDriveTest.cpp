#include "Vehicle/DIChaosDriveTest.h"

#include "Fix/DIFillerLook.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "DeadIron.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckPhysics.h"
#include "Vehicle/DITruckSubsystem.h"

bool ADIChaosDriveTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DIChaosDriveTest")); }

ADIChaosDriveTest::ADIChaosDriveTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;   // (her state is only touched outside the physics step)
	Kinds = {TEXT("ranger"), TEXT("scout"), TEXT("surveyor"), TEXT("wayfarer"), TEXT("carrier"), TEXT("drover"), TEXT("sixty"), TEXT("colossus")};
	// -DIChaosKinds=ranger,scout runs only those.
	FString Only;
	if (FParse::Value(FCommandLine::Get(), TEXT("DIChaosKinds="), Only, false))
	{
		TArray<FString> Names;
		Only.ParseIntoArray(Names, TEXT(","));
		Kinds.Reset();
		for (const FString& N : Names) Kinds.Add(FName(*N.TrimStartAndEnd()));
	}
}

FString ADIChaosDriveTest::Step(const TCHAR* What) const
{
	return FString::Printf(TEXT("chaos:%s:%s"), Kinds.IsValidIndex(KindAt) ? *Kinds[KindAt].ToString() : TEXT("?"), What);
}

void ADIChaosDriveTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIChaosDriveTest::Fail(const FString& S, const FString& Why)
{
	bAllOk = false;
	bKindOk = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s"), *S, *Why);
}

void ADIChaosDriveTest::Quit()
{
	if (Stage == EStage::Done) return;
	Stage = EStage::Done;
	if (Truck.IsValid()) Truck->Destroy();
	if (Parked.IsValid()) Parked->Destroy();
	if (Pad.IsValid()) Pad->Destroy();
	if (bAllOk) Pass(TEXT("chaos"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED chaos: see the lines above")); }
	SetActorTickEnabled(false);
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIChaosDriveTest::CapsAfterTick(UWorld* W, ELevelTick Kind, float Dt)
{
	if (W != GetWorld() || Stage != EStage::Drive) return;
	const ADITruck* T = Truck.Get();
	const UDIFillerLook* L = T ? T->FindComponentByClass<UDIFillerLook>() : nullptr;
	const USceneComponent* Root = T ? T->GetRootComponent() : nullptr;
	if (!L || !Root || !T->SimState() || FMath::Abs(T->SimState()->Speed) * 3.6 < 5.0)
	{
		CapWas.Reset();
		return;
	}
	TArray<const USceneComponent*> On;
	L->ShownOnHer(On);
	const FTransform Her = Root->GetComponentTransform();
	CapPieces = FMath::Max(CapPieces, On.Num());
	if (On.Num() > 0) CapFrames++;
	TMap<TWeakObjectPtr<const USceneComponent>, FVector> Now;
	for (const USceneComponent* C : On)
	{
		const FVector Rel = Her.InverseTransformPositionNoScale(C->GetComponentLocation());
		Now.Add(C, Rel);
		if (const FVector* Was = CapWas.Find(C))
		{
			const double D = FVector::Dist(*Was, Rel);
			if (D > CapMostCm)
			{
				CapMostCm = D;
				CapWorst = C->GetName();
			}
		}
	}
	CapWas = MoveTemp(Now);
}

void ADIChaosDriveTest::Go(EStage Next)
{
	// (Left the drive another way, say she fell through: the caps' watch ends with it.)
	if (Next != EStage::Drive && CapHook.IsValid())
	{
		FWorldDelegates::OnWorldPostActorTick.Remove(CapHook);
		CapHook.Reset();
	}
	Stage = Next;
	bEntered = false;
	StageAt = Age;
	RunFor = 0;
}

void ADIChaosDriveTest::Controls(float Throttle, float Brake, float Steer, int32 Gear, bool bHandbrake, bool bStarter)
{
	if (!Truck.IsValid()) return;
	FDITruckControls C;
	C.bMaster = true;
	C.bStarter = bStarter;
	C.Throttle = Throttle;
	C.Brake = Brake;
	C.Steer = Steer;
	C.Gear = int8(Gear);
	C.Range = 1;
	C.bHandbrake = bHandbrake;
	Truck->HostSetControls(C);
}

double ADIChaosDriveTest::EasedThrottle(double Want) const
{
	// As a driver pulls away on soft ground: foot eased off while the wheels spin (8 Dec: foot to the floor
	// in first, they dug their own holes and sat in them), never under a third.
	const DeadIronSim::TruckState* S = Truck.IsValid() ? Truck->SimState() : nullptr;
	if (!S || S->Wheels.empty()) return Want;
	double Slip = 0;
	for (const auto& Wh : S->Wheels) Slip += FMath::Abs(Wh.Slip);
	Slip /= double(S->Wheels.size());
	return Want * FMath::Clamp(1.0 - (Slip - 0.5) / 1.5, 0.33, 1.0);
}

double ADIChaosDriveTest::Pitch() const
{
	// Her nose is her -Y: up is + (nose up).
	return Truck.IsValid() ? FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Truck->GetActorQuat().RotateVector(FVector(0, -1, 0)).Z, -1.0, 1.0))) : 0.0;
}

double ADIChaosDriveTest::Roll() const
{
	// Her right is her +X: + is her right side up.
	return Truck.IsValid() ? FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Truck->GetActorQuat().RotateVector(FVector(1, 0, 0)).Z, -1.0, 1.0))) : 0.0;
}

double ADIChaosDriveTest::Up() const { return Truck.IsValid() ? Truck->GetActorQuat().GetUpVector().Z : 1.0; }

double ADIChaosDriveTest::Yaw() const
{
	if (!Truck.IsValid()) return 0.0;
	const FVector N = Truck->GetActorQuat().RotateVector(FVector(0, -1, 0));
	return FMath::RadiansToDegrees(FMath::Atan2(N.Y, N.X));
}

FBox ADIChaosDriveTest::Footprint(const ADITruck* T) const
{
	// Her part meshes' bounds (not every component's: 8 Dec, something on her had bounds kilometres long).
	FBox B(ForceInit);
	if (!T) return B;
	const FTransform Me = T->GetActorTransform();
	for (const auto& Pair : T->PartMeshes())
		if (Pair.Value && Pair.Value->IsVisible()) B += Pair.Value->CalcBounds(Pair.Value->GetComponentTransform().GetRelativeTransform(Me)).GetBox();
	return B;
}

double ADIChaosDriveTest::Length(const ADITruck* T) const
{
	const FBox B = Footprint(T);
	const double L = B.IsValid ? B.GetSize().Y : 0.0;
	return L > 100.0 && L < 2500.0 ? L : 500.0;
}

double ADIChaosDriveTest::Gap2D(const ADITruck* A, const ADITruck* B) const
{
	// Their boxes seen from above as two turned rectangles; separating axes: the largest gap along any of
	// their four sides' directions is the gap between them, and if none is open they overlap by the least.
	// (8 Dec: judged by centres, a Scout that shoved the parked Ranger round and stopped beside it, 2 m
	// between centres, read as having gone into it.)
	struct FRect { FVector2D C, Ax[2]; double H[2]; };
	auto RectOf = [this](const ADITruck* T, FRect& R) -> bool
	{
		const FBox Bx = Footprint(T);
		if (!Bx.IsValid || Bx.GetSize().X > 2500.0 || Bx.GetSize().Y > 2500.0) return false;
		const FTransform Xf = T->GetActorTransform();
		const FVector C = Xf.TransformPosition(Bx.GetCenter());
		R.C = FVector2D(C.X, C.Y);
		R.Ax[0] = FVector2D(Xf.GetUnitAxis(EAxis::X)).GetSafeNormal();
		R.Ax[1] = FVector2D(Xf.GetUnitAxis(EAxis::Y)).GetSafeNormal();
		R.H[0] = 0.5 * Bx.GetSize().X;
		R.H[1] = 0.5 * Bx.GetSize().Y;
		return true;
	};
	FRect Ra, Rb;
	if (!A || !B || !RectOf(A, Ra) || !RectOf(B, Rb)) return 1e9;
	auto Reach = [](const FRect& R, const FVector2D& Ax) { return R.H[0] * FMath::Abs(FVector2D::DotProduct(R.Ax[0], Ax)) + R.H[1] * FMath::Abs(FVector2D::DotProduct(R.Ax[1], Ax)); };
	double Gap = -1e9;
	for (const FRect* R : {&Ra, &Rb})
		for (const FVector2D& Ax : R->Ax)
			Gap = FMath::Max(Gap, FMath::Abs(FVector2D::DotProduct(Rb.C - Ra.C, Ax)) - Reach(Ra, Ax) - Reach(Rb, Ax));
	return Gap;
}

int32 ADIChaosDriveTest::PointsInside(const ADITruck* A, const ADITruck* B, double InsetCm) const
{
	// A's own outline (her body and bumper points), each pulled in toward her middle by InsetCm, tested
	// against B's real collision (its welded part hulls): any inside is A that far into B, not touching it.
	const UWorld* W = GetWorld();
	const DeadIronSim::TruckState* St = A ? A->SimState() : nullptr;
	const DeadIronSim::TruckSim* Sm = A ? A->Sim() : nullptr;
	if (!W || !St || !Sm || !B) return 0;
	const FVector Mid = DITruckFrame::ToUnreal(St->Pos);
	FCollisionObjectQueryParams Types;
	Types.AddObjectTypesToQuery(DITruckPhysics::TruckChannel);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DIChaosBumpInside), false);
	int32 Count = 0;
	TArray<FOverlapResult> Hits;
	auto Test = [&](const DeadIronSim::V3& P)
	{
		FVector X = DITruckFrame::ToUnreal(P.Rotated(St->Rot) + St->Pos);
		FVector ToMid = FVector(Mid.X - X.X, Mid.Y - X.Y, 0.0);
		const double L = ToMid.Size();
		X += L > InsetCm ? ToMid / L * InsetCm : ToMid;
		Hits.Reset();
		W->OverlapMultiByObjectType(Hits, X, FQuat::Identity, Types, FCollisionShape::MakeSphere(2.f), Params);
		// (Only points in her own real shape too: an outline point out in the air past her hulls, a
		// Wayfarer's, read as in the Ranger when she had only touched it, 8 Dec.)
		bool bMine = false, bTheirs = false;
		for (const FOverlapResult& H : Hits)
		{
			// (Only shapes Chaos collides: her old Body box and reach boxes are query-only, 8 Dec, and two
			// trucks touching overlap in those.)
			const UPrimitiveComponent* Pc = H.GetComponent();
			if (!Pc || !CollisionEnabledHasPhysics(Pc->GetCollisionEnabled())) continue;
			bMine |= H.GetActor() == A;
			bTheirs |= H.GetActor() == B;
		}
		if (bMine && bTheirs) Count++;
	};
	for (const DeadIronSim::V3& P : Sm->Kit().BodyPoints) Test(P);
	for (const DeadIronSim::V3& P : Sm->Kit().BumperPoints) Test(P);
	return Count;
}

double ADIChaosDriveTest::GroundZ(const FVector& At) const
{
	const UWorld* W = GetWorld();
	if (!W) return -1e9;
	FCollisionQueryParams P(SCENE_QUERY_STAT(DIChaosGround), true);
	P.AddIgnoredActor(Truck.Get());
	P.AddIgnoredActor(Parked.Get());
	FCollisionObjectQueryParams Types(ECC_WorldStatic);
	Types.AddObjectTypesToQuery(ECC_PhysicsBody);   // (the test pad)
	FHitResult H;
	if (W->LineTraceSingleByObjectType(H, At + FVector(0, 0, 3000), At - FVector(0, 0, 5000), Types, P)) return H.ImpactPoint.Z;
	return -1e9;
}

void ADIChaosDriveTest::PutHer(const FVector& At, const FQuat& Rot)
{
	// Through her state, as righting does (Docs/TruckPhysics.md: the next substep sees her moved and writes her
	// body there); an actor teleport alone is read straight back from her state.
	DeadIronSim::TruckState* St = Truck.IsValid() ? Truck->SimState() : nullptr;
	if (!St) return;
	St->Pos = DITruckFrame::FromUnreal(At);
	St->Rot = DITruckFrame::FromUnreal(Rot);
	St->Vel = DeadIronSim::V3(0, 0, 0);
	St->AngVel = DeadIronSim::V3(0, 0, 0);
	Truck->SetActorLocationAndRotation(At, Rot, false, nullptr, ETeleportType::ResetPhysics);
}

void ADIChaosDriveTest::OnParkedGone(AActor* Gone)
{
	if (Stage == EStage::Done || !Gone) return;
	const UPrimitiveComponent* B = Cast<UPrimitiveComponent>(Gone->GetRootComponent());
	UE_LOG(LogDeadIron, Warning, TEXT("chaos test: the parked Ranger was destroyed at %s (ground %.0f), moving %.0f cm/s, stage %d"), *Gone->GetActorLocation().ToString(), GroundZ(Gone->GetActorLocation()),
		B ? B->GetPhysicsLinearVelocity().Size() : 0.0, int32(Stage));
}

void ADIChaosDriveTest::OntoPad(ADITruck* T, const FVector& NoseWant)
{
	// A truck is stood on the estate's ground as she is made (ADITruck::BeginPlay): lifted onto the pad at
	// the same ride height, through her state (8 Dec: left there, every run was on the field under it).
	DeadIronSim::TruckState* St = T && Pad.IsValid() ? T->SimState() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!St || !Trucks) return;
	const DeadIronSim::ITerrain& G = Trucks->GroundAround(St->Pos.y);
	const double Ride = St->Pos.y - G.Height(St->Pos.x, St->Pos.z);
	FVector On = DITruckFrame::ToUnreal(St->Pos);
	On.Z = Home.Z + Ride * 100.0 + 5.0;
	// Turned so her nose (her -Y) points along NoseWant, whatever yaw she was made facing (8 Dec: made at the
	// pad's yaw + 90 they drove across it and off its side).
	FQuat Rot = DITruckFrame::ToUnreal(St->Rot);
	const FVector Cur = Rot.RotateVector(FVector(0, -1, 0)).GetSafeNormal2D();
	const FVector Want = NoseWant.GetSafeNormal2D();
	if (!Cur.IsNearlyZero() && !Want.IsNearlyZero())
	{
		const double Turn = FMath::Atan2(FVector::CrossProduct(Cur, Want).Z, FVector::DotProduct(Cur, Want));
		Rot = FQuat(FVector::UpVector, Turn) * Rot;
	}
	St->Rot = DITruckFrame::FromUnreal(Rot);
	St->Pos = DITruckFrame::FromUnreal(On);
	St->Vel = DeadIronSim::V3(0, 0, 0);
	St->AngVel = DeadIronSim::V3(0, 0, 0);
	T->SetActorLocationAndRotation(On, Rot, false, nullptr, ETeleportType::ResetPhysics);
}

bool ADIChaosDriveTest::Flat(const FVector& At, float YawDeg) const
{
	// Level open ground: the ground within 14 m along and 5 m across varies under 40 cm.
	const FQuat Q = FRotator(0.f, YawDeg, 0.f).Quaternion();
	double Lo = 1e9, Hi = -1e9;
	for (double A : {-1400.0, -700.0, 0.0, 700.0, 1400.0})
		for (double C : {-500.0, 0.0, 500.0})
		{
			const double Z = GroundZ(At + Q.RotateVector(FVector(C, A, 0)));
			if (Z < -1e8) return false;
			Lo = FMath::Min(Lo, Z);
			Hi = FMath::Max(Hi, Z);
		}
	return Hi - Lo < 40.0;
}

bool ADIChaosDriveTest::Watch()
{
	if (!Truck.IsValid())
	{
		Fail(Step(TEXT("watch")), TEXT("she went"));
		Go(EStage::Next);
		return false;
	}
	const FVector P = Truck->GetActorLocation();
	const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Truck->GetRootComponent());
	const FVector V = Body ? Body->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	const FVector W = Body ? Body->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
	const double G = GroundZ(P);
	if (Stage != EStage::Right && G > -1e8 && P.Z < G - 150.0)   // (righting stands her on the real ground, under the pad)
	{
		Fail(Step(TEXT("watch")), FString::Printf(TEXT("she is %.0f cm under the ground at %s"), G - P.Z, *P.ToString()));
		Go(EStage::Next);
		return false;
	}
	if (V.Size() > 6000.0 || W.Size() > 15.0)
	{
		Fail(Step(TEXT("watch")), FString::Printf(TEXT("she flew apart: %.1f m/s, %.1f rad/s at %s"), V.Size() / 100.0, W.Size(), *P.ToString()));
		Go(EStage::Next);
		return false;
	}
	if (Stage != EStage::Tip && Stage != EStage::Right && Stage != EStage::Place && Up() < 0.3)
	{
		Fail(Step(TEXT("watch")), FString::Printf(TEXT("she went over (up %.2f) at %s, stage %d"), Up(), *P.ToString(), int32(Stage)));
		Go(EStage::Next);
		return false;
	}
	return true;
}

void ADIChaosDriveTest::NextKind()
{
	if (Truck.IsValid()) Truck->Destroy();
	if (Parked.IsValid()) Parked->Destroy();
	Truck.Reset();
	Parked.Reset();
	KindAt++;
	bKindOk = true;
	if (!Kinds.IsValidIndex(KindAt))
	{
		Quit();
		return;
	}
	UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s"), *Kinds[KindAt].ToString());
	Go(EStage::Place);
}

void ADIChaosDriveTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Stage == EStage::Done) return;
	if (Age > Timeout)
	{
		Fail(TEXT("chaos"), FString::Printf(TEXT("timed out after %.0f s"), Timeout));
		Quit();
		return;
	}
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const double In = Age - StageAt;
	const DeadIronSim::TruckState* S = Truck.IsValid() ? Truck->SimState() : nullptr;
	UPrimitiveComponent* Body = Truck.IsValid() ? Cast<UPrimitiveComponent>(Truck->GetRootComponent()) : nullptr;

	switch (Stage)
	{
	case EStage::Wait:
		if (Me && Trucks && !Me->IsA<ADITruck>() && In > 3.0) NextKind();
		return;

	case EStage::Place:
	{
		// A test pad: a flat, hard slab 240 m by 100 m, set up in the air over open ground in front of the
		// player, clear of the trees (8 Dec: the estate has no level hard ground long enough, and on its soft
		// fields the trucks bog in with or without Chaos: that is the ground's model, Sim/Ground/MudContact,
		// judged by its own tests). Her wheels find it as a made thing (hard, undug), her body meets it.
		const FName K = Kinds[KindAt];
		if (!Pad.IsValid())
		{
			const FVector Fwd = Me ? Me->GetActorForwardVector().GetSafeNormal2D() : FVector::ForwardVector;
			const FVector From = Me ? Me->GetActorLocation() : FVector::ZeroVector;
			const FVector Mid = From + Fwd * 20000.0;
			const FQuat Q = Fwd.ToOrientationQuat();
			double Top = -1e9;
			for (double A = -PadLenCm / 2; A <= PadLenCm / 2; A += 1000.0)
				for (double C = -PadWideCm / 2; C <= PadWideCm / 2; C += 1000.0) Top = FMath::Max(Top, GroundZ(Mid + Q.RotateVector(FVector(A, C, 0))));
			const double PadZ = (Top > -1e8 ? Top : Mid.Z) + PadUpCm;
			UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			AActor* Slab = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Q, FVector(Mid.X, Mid.Y, PadZ - 50.0)), P);
			if (!Slab || !Cube)
			{
				Fail(TEXT("chaos"), TEXT("couldn't lay the test pad"));
				Quit();
				return;
			}
			// (Its mesh set up before it is registered: 8 Dec, a static mesh actor's component, already registered
			// as static, kept its 1 m size and the trucks fell past it.)
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Slab, TEXT("TestPad"));
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Cube);
			C->SetCollisionObjectType(ECC_PhysicsBody);
			C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			C->SetCollisionResponseToAllChannels(ECR_Block);
			C->SetSimulatePhysics(false);
			Slab->SetRootComponent(C);
			C->SetWorldTransform(FTransform(Q, FVector(Mid.X, Mid.Y, PadZ - 50.0), FVector(PadLenCm / 100.0, PadWideCm / 100.0, 1.0)));
			C->RegisterComponent();
			Pad = Slab;
			const FBox PadBox = C->Bounds.GetBox();
			if (PadBox.GetSize().X < 5000.0 && PadBox.GetSize().Y < 5000.0)
			{
				Fail(TEXT("chaos"), FString::Printf(TEXT("the test pad is only %s cm"), *PadBox.GetSize().ToString()));
				Quit();
				return;
			}
			Home = FVector(Mid.X, Mid.Y, PadZ) - Fwd * (PadLenCm / 2 - 2500.0);
			PadFwd = Fwd;
			HomeYaw = float(Fwd.Rotation().Yaw + 90.0);   // (her nose, her -Y, down the pad)
			bHome = true;
			const double Under = GroundZ(FVector(Home.X, Home.Y, PadZ + 1000.0));
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: the pad's top found at %.0f under her start (pad %s cm)"), Under, *PadBox.GetSize().ToString());
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: test pad laid at %s, %.0f m up over the highest ground under it; she starts at %s"), *Slab->GetActorLocation().ToString(), (PadZ - Top) / 100.0, *Home.ToString());
		}
		bShot = false;
		Truck = Trucks->Spawn(K, Home + FVector(0, 0, 60.f), HomeYaw);
		if (!Truck.IsValid())
		{
			Fail(Step(TEXT("body")), TEXT("couldn't be stood there"));
			Go(EStage::Next);
			return;
		}
		// Onto the pad: she is stood on the estate's ground as she is made (ADITruck::BeginPlay), so lifted by
		// the pad's height over it, at the same ride height (8 Dec: left there, every run was on the field).
		OntoPad(Truck.Get(), PadFwd);
		if (PC) PC->SetViewTargetWithBlend(Truck.Get());   // (her own chase camera, for the screenshots)
		Go(EStage::Rest);
		return;
	}

	case EStage::Rest:
	{
		if (!Watch()) return;
		if (In < 0.5) return;
		if (!bShot)
		{
			bShot = true;
			// Her body.
			const bool bSim = Body && Body->IsSimulatingPhysics();
			int32 Welded = 0;
			for (const auto& Pair : Truck->PartMeshes())
				if (Pair.Value && Pair.Value->GetAttachParent() == Body && Pair.Value->IsWelded()) Welded++;
			const double Kg = Body ? Body->GetMass() : 0.0;
			const double Want = S && Truck->Sim() ? Truck->Sim()->BodyMass(*S) : 0.0;
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s: Chaos body %s, %d parts welded, %.0f kg (her sim %.0f kg)"), *Kinds[KindAt].ToString(), bSim ? TEXT("simulating") : TEXT("NOT simulating"), Welded, Kg, Want);
			if (FParse::Param(FCommandLine::Get(), TEXT("DITrucksNoChaos"))) { UE_LOG(LogDeadIron, Display, TEXT("chaos test: -DITrucksNoChaos: her sim moves her, not Chaos (for comparison)")); }
			else if (!Truck->UsesPhysicsBody() || !bSim) Fail(Step(TEXT("body")), TEXT("her root isn't a simulating Chaos body"));
			else if (Welded < 3) Fail(Step(TEXT("body")), FString::Printf(TEXT("only %d part shapes welded to her body"), Welded));
			else if (Want > 0 && FMath::Abs(Kg - Want) > 0.05 * Want) Fail(Step(TEXT("body")), FString::Printf(TEXT("her body weighs %.0f kg, her sim %.0f kg"), Kg, Want));
			else Pass(Step(TEXT("body")) + FString::Printf(TEXT(" (%d parts, %.0f kg)"), Welded, Kg));
			ZMin = 1e9;
			ZMax = -1e9;
			return;
		}
		Controls(0.f, 0.f, 0.f, 0, true);
		if (In >= 4.0)
		{
			const double Z = Truck->GetActorLocation().Z;
			ZMin = FMath::Min(ZMin, Z);
			ZMax = FMath::Max(ZMax, Z);
		}
		if (In < 5.0) return;
		int32 On = 0;
		for (const auto& Wh : S->Wheels) On += Wh.Contact ? 1 : 0;
		const double Speed = Body ? Body->GetPhysicsLinearVelocity().Size() : 0.0;
		const FString N = FString::Printf(TEXT("%d of %d wheels down, %.1f cm/s, bobbed %.2f cm, pitch %.1f, roll %.1f"), On, int32(S->Wheels.size()), Speed, ZMax - ZMin, Pitch(), Roll());
		UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s rest: %s"), *Kinds[KindAt].ToString(), *N);
		if (On < int32(S->Wheels.size())) Fail(Step(TEXT("rest")), N);
		else if (Speed > 5.0) Fail(Step(TEXT("rest")), TEXT("not still: ") + N);
		else if (ZMax - ZMin > 1.5) Fail(Step(TEXT("rest")), TEXT("bobbing: ") + N);
		else Pass(Step(TEXT("rest")) + TEXT(" (") + N + TEXT(")"));
		// A trailer (the Sixty: a drawbar, no engine) is only stood, laid over and righted.
		Go(Truck->IsTrailer() ? EStage::Tip : EStage::Start);
		return;
	}

	case EStage::Start:
		if (!Watch()) return;
		// Running on her own for a second and a half, off the starter (9 Dec: the Wayfarer caught, the step passed
		// the same tick, and she died at once and sat in gear at 0 rpm for the whole drive).
		RunFor = S->Engine.Running && !S->Engine.Cranking ? RunFor + double(DeltaSeconds) : 0.0;
		if (S->Engine.Running && RunFor < 1.5)
		{
			Controls(0.f, 0.f, 0.f, 0, true, false);
			return;
		}
		if (S->Engine.Running)
		{
			Pass(Step(TEXT("start")) + FString::Printf(TEXT(" in %.1f s"), In));
			// (Drive and brake down her runway, then turn and bump where she stopped: never put back where she dug.)
			TopKmh = 0;
			Shifts = 0;
			LastGear = 1;
			ShiftAt = -10.0;
			AgreeAll = AgreeBad = 0;
			bShot = false;
			Go(EStage::Drive);
			return;
		}
		if (In > 15.0)
		{
			Fail(Step(TEXT("start")), TEXT("her engine didn't run within 15 s"));
			Go(EStage::Next);
			return;
		}
		Controls(0.f, 0.f, 0.f, 0, true, true);
		return;

	case EStage::Drive:
	{
		if (!CapHook.IsValid())
		{
			CapWas.Reset();
			CapMostCm = 0;
			CapPieces = CapFrames = 0;
			CapWorst.Reset();
			CapHook = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &ADIChaosDriveTest::CapsAfterTick);
		}
		if (!Watch()) return;
		const DeadIronSim::VehicleSpec& Sp = Truck->Sim()->Spec();
		const int32 Top = FMath::Max(1, int32(Sp.Gearbox.Gears.size()) - 2);
		int32 Gear = LastGear;
		// The wheels' grip as a driver feels it: change up only when she is really going, not spinning.
		double SlipSum = 0, LoadSum = 0, SinkSum = 0, SoftSum = 0, DugSum = 0;
		int32 NW = 0;
		for (const auto& Wh : S->Wheels)
		{
			SlipSum += FMath::Abs(Wh.Slip);
			LoadSum += Wh.Load;
			SinkSum += Wh.Sink;
			SoftSum += Wh.Soft;
			DugSum += Wh.Dug;
			NW++;
		}
		const double SlipMean = NW ? SlipSum / NW : 0.0;
		if (FMath::FloorToInt(In) != FMath::FloorToInt(In - DeltaSeconds))
		{
			// (What carries her: her wheels' loads against her weight; the rest is her body on the ground.)
			const double Weight = Truck->Sim()->BodyMass(*S) * 9.81;
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s drive %.0f s: %.1f km/h, %.0f rpm, gear %d, wheels carry %.0f %% of her weight, slip %.2f m/s, sink %.3f m, soft %.2f, dug %.3f m, pitch %.1f, up %.2f"),
				*Kinds[KindAt].ToString(), In, FMath::Abs(S->Speed) * 3.6, S->Engine.Rpm, Gear, Weight > 0 ? 100.0 * LoadSum / Weight : 0.0, SlipMean, NW ? SinkSum / NW : 0.0, NW ? SoftSum / NW : 0.0, NW ? DugSum / NW : 0.0, Pitch(), Up());
			// (0.17.0 playtest, "vehicles overheating so quickly": her cooling as the game steps her, to set beside
			// SimTest/Cooling's plain sim at the same revs.)
			const auto& Sy = S->Systems;
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s cooling %.0f s: %.1f C, coolant %.2f, throttle %.2f, shaft %.1f kW, heat in %.1f kW, out %.1f kW, ua %.0f W/K, thermostat %.2f"),
				*Kinds[KindAt].ToString(), In, Sy.Temp, Sy.Coolant, S->Throttle, Sy.ShaftW / 1000.0, Sy.HeatIn / 1000.0, Sy.HeatOut / 1000.0, Sy.CoolUa, Sy.ThermoOpen);
		}
		// (A change up is let settle, her clutch in and her revs down, before the next: b5's Thane went from
		// first to sixth inside a second, her revs read before the clutch had taken up, and lugged to a stop.)
		if (S->Engine.Rpm > 0.9 * Sp.Engine.MaxRpm && Gear < Top && In > 1.0 && In - ShiftAt > 1.0 && SlipMean < 0.5 &&
			S->Engine.Rpm * Truck->Sim()->OverallRatio(Gear + 1, S->Range) / FMath::Max(1e-6, Truck->Sim()->OverallRatio(Gear, S->Range)) > 0.6 * Sp.Engine.MaxRpm)
		{
			Gear++;
			Shifts++;
			ShiftAt = In;
		}
		LastGear = Gear;
		Controls(float(EasedThrottle(1.0)), 0.f, 0.f, Gear, false);
		// (Through each change up, a line every quarter second: how much she loses while out of gear.)
		if (In - ShiftAt < 2.0 && FMath::FloorToInt(In * 4) != FMath::FloorToInt((In - DeltaSeconds) * 4))
		{
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s change +%.2f s: %.2f km/h, %.0f rpm, lever %d, in mesh %d, soft %.2f, sink %.3f m"),
				*Kinds[KindAt].ToString(), In - ShiftAt, FMath::Abs(S->Speed) * 3.6, S->Engine.Rpm, Gear, S->Shift.InMesh, NW ? SoftSum / NW : 0.0, NW ? SinkSum / NW : 0.0);
		}
		const double Kmh = FMath::Abs(S->Speed) * 3.6;
		TopKmh = FMath::Max(TopKmh, Kmh);
		// Chaos's own speed for her against her sim's (her sim reads her body, so they agree if Chaos moves her).
		if (Body && FMath::Abs(S->Speed) > 2.0)
		{
			const double Chaos = Body->GetPhysicsLinearVelocity().Size() / 100.0;
			AgreeAll++;
			if (FMath::Abs(Chaos - FMath::Abs(S->Speed)) > 0.1 * FMath::Abs(S->Speed)) AgreeBad++;
		}
		if (!bShot && In > 6.0)
		{
			bShot = true;
			const FString Shot = FPaths::ProjectSavedDir() / TEXT("Screenshots") / FString::Printf(TEXT("chaos_%s.png"), *Kinds[KindAt].ToString());
			FScreenshotRequest::RequestScreenshot(Shot, false, false);
		}
		if (In < 10.0) return;
		const FString N = FString::Printf(TEXT("%.0f km/h top, %d changes up (gear %d of %d), %.0f rpm, Chaos speed off by over 10 %% on %d of %d ticks"), TopKmh, Shifts, Gear, Top, S->Engine.Rpm, AgreeBad, AgreeAll);
		UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s drive: %s"), *Kinds[KindAt].ToString(), *N);
		if (TopKmh < 15.0) Fail(Step(TEXT("drive")), TEXT("too slow: ") + N);
		else if (Shifts < 1 && Top > 1) Fail(Step(TEXT("drive")), TEXT("never changed up: ") + N);
		else if (Truck->UsesPhysicsBody() && (AgreeAll == 0 || AgreeBad > AgreeAll / 10)) Fail(Step(TEXT("drive")), TEXT("her body and her sim disagree: ") + N);
		else Pass(Step(TEXT("drive")) + TEXT(" (") + N + TEXT(")"));
		// Her caps rode with her: none moved over 0.5 cm in her frame from one frame to the next.
		FWorldDelegates::OnWorldPostActorTick.Remove(CapHook);
		CapHook.Reset();
		{
			const FString C = FString::Printf(TEXT("%d pieces over %d frames over 5 km/h, the most one moved in her frame %.2f cm a frame%s"), CapPieces, CapFrames, CapMostCm,
				CapWorst.IsEmpty() ? TEXT("") : *(TEXT(" (") + CapWorst + TEXT(")")));
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s caps: %s"), *Kinds[KindAt].ToString(), *C);
			if (CapPieces == 0 || CapFrames < 10) { UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s caps: none drawn on her to judge"), *Kinds[KindAt].ToString()); }
			else if (CapMostCm > 0.5) Fail(Step(TEXT("caps")), TEXT("her caps moved about as she drove: ") + C);
			else Pass(Step(TEXT("caps")) + TEXT(" (") + C + TEXT(")"));
		}
		PitchAt = Pitch();
		PitchMost = 0;
		CoastFromKmh = FMath::Abs(S->Speed) * 3.6;
		Go(EStage::Coast);
		return;
	}

	case EStage::Coast:
	{
		// Out of gear, foot off, for two seconds on the hard pad: what holds her back rolling free (her tyres'
		// rolling, her driveline, the air). A truck rolling free on a hard road loses well under 1 m/s each second.
		if (!Watch()) return;
		Controls(0.f, 0.f, 0.f, 0, false);
		const double Kmh = FMath::Abs(S->Speed) * 3.6;
		if (FMath::FloorToInt(In * 2) != FMath::FloorToInt((In - DeltaSeconds) * 2))
		{
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s coast %.1f s: %.2f km/h"), *Kinds[KindAt].ToString(), In, Kmh);
		}
		if (In < 2.0) return;
		const double Decel = (CoastFromKmh - Kmh) / 3.6 / In;
		const FString N = FString::Printf(TEXT("from %.1f to %.1f km/h in %.1f s out of gear: %.2f m/s2"), CoastFromKmh, Kmh, In, Decel);
		UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s coast: %s"), *Kinds[KindAt].ToString(), *N);
		if (Decel > 1.0) Fail(Step(TEXT("coast")), TEXT("she stops too fast rolling free on hard ground: ") + N);
		else Pass(Step(TEXT("coast")) + TEXT(" (") + N + TEXT(")"));
		BrakeFromKmh = Kmh;
		Go(EStage::Brake);
		return;
	}

	case EStage::Brake:
		if (!Watch()) return;
		Controls(0.f, 1.f, 0.f, 0, false);
		PitchMost = FMath::Min(PitchMost, Pitch() - PitchAt);
		if (FMath::Abs(S->Speed) < 0.3 && In > 0.5)
		{
			const FString N = FString::Printf(TEXT("from %.0f km/h, stopped in %.1f s, nose dipped %.2f deg"), BrakeFromKmh, In, -PitchMost);
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s brake: %s"), *Kinds[KindAt].ToString(), *N);
			// (On tracks her hull hardly pitches: the road wheels' arms are stiff.)
			const double Dip = Truck->Sim()->Spec().Tracked ? 0.05 : 0.1;   // (how much is right is judged on screen)
			if (BrakeFromKmh < 12.0) Fail(Step(TEXT("brake")), TEXT("she wasn't going fast enough to judge: ") + N);
			else if (-PitchMost < Dip) Fail(Step(TEXT("brake")), TEXT("her nose didn't dip: ") + N);
			else Pass(Step(TEXT("brake")) + TEXT(" (") + N + TEXT(")"));
			Go(EStage::Restart);
			return;
		}
		if (In > 6.0)
		{
			Fail(Step(TEXT("brake")), FString::Printf(TEXT("still doing %.1f km/h after 6 s on the brakes"), FMath::Abs(S->Speed) * 3.6));
			Go(EStage::Restart);
		}
		return;

	case EStage::Restart:
		// Out of gear, and started again if she stalled stopping in a high gear (as a driver would).
		if (!Watch()) return;
		if (In < 0.5) { Controls(0.f, 1.f, 0.f, 0, true); return; }
		// (Running and settled at her idle, not still catching: 8 Dec, "ready" at 165 rpm and the Thane died.)
		if ((!S->Engine.Running || S->Engine.Rpm < 0.8 * Truck->Sim()->Spec().Engine.IdleRpm) && In < 12.0) { Controls(0.f, 0.f, 0.f, 0, true, !S->Engine.Running); return; }
		if (!S->Engine.Running) Fail(Step(TEXT("turn")), TEXT("her engine wouldn't start again after stopping"));
		UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s ready to turn after %.1f s: engine %s, %.0f rpm"), *Kinds[KindAt].ToString(), In, S->Engine.Running ? TEXT("running") : TEXT("stopped"), S->Engine.Rpm);
		YawFrom = Yaw();
		Turned = 0;
		RollMost = 0;
		UpLeast = 1;
		Go(EStage::Turn);
		return;

	case EStage::Turn:
	{
		if (!Watch()) return;
		Controls(float(EasedThrottle(1.0)), 0.f, 0.6f, 1, false, !S->Engine.Running);
		const double Y = Yaw();
		Turned = FMath::Max(Turned, FMath::Abs(FMath::FindDeltaAngleDegrees(YawFrom, Y)));
		if (FMath::Abs(S->Speed) > 1.0) RollMost = FMath::Max(RollMost, FMath::Abs(Roll()));
		UpLeast = FMath::Min(UpLeast, Up());
		if (In < 8.0) return;
		const FString N = FString::Printf(TEXT("turned %.0f deg, leaned %.2f deg at most, up %.2f at least, %.0f km/h; engine %s at %.0f rpm, gear %d, clutch %.2f, engaged %d"), Turned, RollMost, UpLeast, FMath::Abs(S->Speed) * 3.6,
			S->Engine.Running ? TEXT("running") : TEXT("STOPPED"), S->Engine.Rpm, S->Gear, S->Engine.Clutch, S->Engine.Engaged ? 1 : 0);
		UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s turn: %s"), *Kinds[KindAt].ToString(), *N);
		// (A 20 t six-wheeler on a part lock at walking pace turns 30-35 degrees in 8 s: a 20 m circle.)
		if (Turned < 25.0) Fail(Step(TEXT("turn")), TEXT("hardly turned: ") + N);
		else if (UpLeast < 0.8) Fail(Step(TEXT("turn")), TEXT("nearly went over: ") + N);
		else if (RollMost < 0.1 && !Truck->Sim()->Spec().Tracked) Fail(Step(TEXT("turn")), TEXT("no lean at all: ") + N);
		else Pass(Step(TEXT("turn")) + TEXT(" (") + N + TEXT(")"));
		Go(EStage::BumpSet);
		return;
	}

	case EStage::BumpSet:
	{
		if (!Watch()) return;
		if (!bEntered)
		{
			bEntered = true;
			// Stopped where the turn left her, and a Ranger parked across her path 7 m ahead of her nose.
			Controls(0.f, 1.f, 0.f, 0, true);
			const FVector Nose = Truck->GetActorQuat().RotateVector(FVector(0, -1, 0)).GetSafeNormal2D();
			ParkedAt = Truck->GetActorLocation() + Nose * (700.0 + 0.5 * Length(Truck.Get()));
			ParkedAt.Z = GroundZ(ParkedAt);
			if (!Parked.IsValid())
			{
				Parked = Trucks->Spawn(TEXT("ranger"), ParkedAt + FVector(0, 0, 60.f), float(Nose.Rotation().Yaw + 180.0));
				// (8 Dec: the parked Ranger went within 3 s, with no line saying why.)
				if (Parked.IsValid())
				{
					Parked->OnDestroyed.AddDynamic(this, &ADIChaosDriveTest::OnParkedGone);
					OntoPad(Parked.Get(), FVector::CrossProduct(FVector::UpVector, Nose));   // (across her path)
				}
				UE_LOG(LogDeadIron, Display, TEXT("chaos test: a Ranger parked at %s (ground %.0f): %s"), *ParkedAt.ToString(), GroundZ(ParkedAt), Parked.IsValid() ? *Parked->GetName() : TEXT("NOT SPAWNED"));
			}
			if (!Parked.IsValid())
			{
				Fail(Step(TEXT("bump")), TEXT("no Ranger could be parked in front of her"));
				Go(EStage::Tip);
			}
			return;
		}
		if (In < 3.0) return;
		ParkedAt = Parked.IsValid() ? Parked->GetActorLocation() : ParkedAt;
		ParkedYawFrom = Parked.IsValid() ? Parked->GetActorRotation().Yaw : 0.0;
		NearestCm = GapLeastCm = 1e9;
		BumpPitchMost = BumpRiseMost = InsideMost = 0;
		BumpZFrom = Truck->GetActorLocation().Z;
		Go(EStage::Bump);
		return;
	}

	case EStage::Bump:
	{
		if (!Watch()) return;
		if (!Parked.IsValid())
		{
			Fail(Step(TEXT("bump")), TEXT("the parked Ranger went"));
			Go(EStage::Tip);
			return;
		}
		Controls(0.35f, 0.f, 0.f, 1, false);
		NearestCm = FMath::Min(NearestCm, FVector::Dist2D(Truck->GetActorLocation(), Parked->GetActorLocation()));
		GapLeastCm = FMath::Min(GapLeastCm, Gap2D(Truck.Get(), Parked.Get()));
		BumpPitchMost = FMath::Max(BumpPitchMost, FMath::Abs(Pitch()));
		BumpRiseMost = FMath::Max(BumpRiseMost, Truck->GetActorLocation().Z - BumpZFrom);
		InsideMost = FMath::Max(InsideMost, double(PointsInside(Truck.Get(), Parked.Get(), 30.0)));
		if (In < 10.0) return;
		// Into each other: any of her outline points, 30 cm in from her outline, inside the Ranger's real
		// shape. Climbing it: her nose up over 12 degrees or her middle up over 40 cm. Shoving it about is
		// fine (8 Dec: centres, then part boxes, read a Scout stopped beside a Ranger it had swung round, and
		// mirrors' corners, as going into it). Her part boxes judge whether she reached it at all.
		const double Shoved = FVector::Dist2D(Parked->GetActorLocation(), ParkedAt);
		const double Swung = FMath::Abs(FRotator::NormalizeAxis(Parked->GetActorRotation().Yaw - ParkedYawFrom));
		const FString N = FString::Printf(TEXT("%.0f of her points 30 cm in were inside it, her nose up %.1f deg and middle up %.0f cm at most, boxes %.0f cm apart at the closest, centres %.0f cm, the Ranger shoved %.0f cm and swung %.0f deg, she is doing %.1f km/h"),
			InsideMost, BumpPitchMost, BumpRiseMost, GapLeastCm, NearestCm, Shoved, Swung, FMath::Abs(S->Speed) * 3.6);
		UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s bump: %s"), *Kinds[KindAt].ToString(), *N);
		if (InsideMost > 0) Fail(Step(TEXT("bump")), TEXT("they went into each other: ") + N);
		else if (BumpPitchMost > 12.0 || BumpRiseMost > 40.0) Fail(Step(TEXT("bump")), TEXT("she climbed onto it: ") + N);
		else if (GapLeastCm > 300.0) Fail(Step(TEXT("bump")), TEXT("she never reached it: ") + N);
		else Pass(Step(TEXT("bump")) + TEXT(" (") + N + TEXT(")"));
		Controls(0.f, 1.f, 0.f, 0, true);
		Parked->OnDestroyed.RemoveDynamic(this, &ADIChaosDriveTest::OnParkedGone);
		Parked->Destroy();
		Parked.Reset();
		Go(EStage::Tip);
		return;
	}

	case EStage::Tip:
		if (!Watch()) return;
		if (!bEntered)
		{
			bEntered = true;
			// Laid on her roof, a little up off the ground (8 Dec: laid on her side, mirrors and arches rocked most
			// of them back onto their wheels, as they would).
			Controls(0.f, 0.f, 0.f, 0, true);
			const FQuat Side = FRotator(0.f, HomeYaw, 0.f).Quaternion() * FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(175.0));
			PutHer(Truck->GetActorLocation() + FVector(0, 0, 150.f), Side);   // (just clear of the pad: 8 Dec, dropped 3.5 m the light ones bounced back over)
			return;
		}
		if (In < 4.0) return;
		{
			const FString N = FString::Printf(TEXT("up %.2f after 4 s on her roof"), Up());
			if (Up() > 0.5) Fail(Step(TEXT("tip")), TEXT("she stood back up by herself: ") + N);
			else
			{
				UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s lying: %s"), *Kinds[KindAt].ToString(), *N);
				Truck->RightHer();
			}
		}
		Go(EStage::Right);
		return;

	case EStage::Right:
		if (!Watch()) return;
		if (In < 4.0) return;
		{
			int32 On = 0;
			for (const auto& Wh : S->Wheels) On += Wh.Contact ? 1 : 0;
			const FString N = FString::Printf(TEXT("up %.2f, %d of %d wheels down, %.1f cm/s"), Up(), On, int32(S->Wheels.size()), Body ? Body->GetPhysicsLinearVelocity().Size() : 0.0);
			UE_LOG(LogDeadIron, Display, TEXT("chaos test: %s righted: %s"), *Kinds[KindAt].ToString(), *N);
			// (Righting stands her on the pad she lay on, 8 Dec; before, on the estate's sloping ground under it.
			// Judged by her wheels: all down but one, and not past 30 degrees.)
			if (Up() < 0.85 || On < int32(S->Wheels.size()) - 1) Fail(Step(TEXT("tip")), TEXT("not back on her wheels: ") + N);
			else Pass(Step(TEXT("tip")) + TEXT(" (") + N + TEXT(")"));
		}
		Go(EStage::Next);
		return;

	case EStage::Next:
		if (bKindOk) Pass(Step(TEXT("all")));
		NextKind();
		return;

	default:
		return;
	}
}

void UDIChaosDriveTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!ADIChaosDriveTest::IsAsked() || InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADIChaosDriveTest>(ADIChaosDriveTest::StaticClass(), FTransform::Identity, P);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: chaos on %s"), *InWorld.GetMapName());
}

bool UDIChaosDriveTestSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
