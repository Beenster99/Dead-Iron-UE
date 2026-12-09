#include "Workshop/DISprayFx.h"

#include "Sim/Workshop/HoldPose.h"

#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Jet/DIJetFx.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DISprayJob.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkPaint.h"
#include "Workshop/DIWorkshopHands.h"

UDISprayFxSubsystem* UDISprayFxSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDISprayFxSubsystem>() : nullptr;
}

bool UDISprayFxSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDISprayFxSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDISprayFxSubsystem, STATGROUP_Tickables); }

void UDISprayFxSubsystem::Tick(float DeltaTime)
{
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer) return;
	FeedJets(DeltaTime);
	Piles.Step(DeltaTime);
	DrawPile(DeltaTime);
}

ADIJetFx* UDISprayFxSubsystem::JetOf(const UDIWorkshopHands* H) const
{
	for (const TPair<TWeakObjectPtr<UDIWorkshopHands>, TWeakObjectPtr<ADIJetFx>>& KV : Jets)
		if (KV.Key.Get() == H) return KV.Value.Get();
	return nullptr;
}

bool UDISprayFxSubsystem::NozzleOf(const UDIWorkshopHands* H, FVector& OutNozzle, FVector& OutDir)
{
	const APawn* P = H ? Cast<APawn>(H->GetOwner()) : nullptr;
	if (!P) return false;
	FVector Eye;
	if (!H->LocalAim(Eye, OutDir))
	{
		Eye = P->GetPawnViewLocation();
		// (Held up to work on, the jet goes where its holder's cursor is, off their view's middle.)
		OutDir = (P->GetBaseAimRotation().Quaternion() * H->CursorTurn().Quaternion()).Vector();
	}
	// (The gun in the right hand, low and ahead of the eye; lower and further right while working a part
	// held up, HoldPose::GunAside, the nozzle with it.)
	namespace HP = DeadIronWorkshop::HoldPose;
	const bool bAside = H->WorkHolding();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, OutDir).GetSafeNormal();
	const FVector Look = OutDir;
	OutNozzle = Eye + Look * 42.0 + Right * (13.0 + (bAside ? HP::GunAside : 0.0)) - FVector(0, 0, 14.0 + (bAside ? HP::GunDown : 0.0));
	// The jet goes from the nozzle to where the reticle is, not along the look from beside it (0.13.0, the person:
	// "the aiming circle reticle does not match where the blaster hits the metal": the gun is 20 cm right of and
	// below the eye, so a jet parallel to the look landed that far off the ring, and the bare metal came up there).
	// Where the ring is: the job's own hit on the owner's machine (FeedJets), else what the look meets, else, for
	// a part held up, its middle's distance (everyone else's machines), else a working arm's length.
	double Dist = HP::Converge;
	if (bAside && H->HoldDistNow() > 1.f) Dist = H->HoldDistNow();
	FVector Target = Eye + Look * Dist;
	H->AimPoint(Target);   // (the owner's machine: what the look meets, when it meets something)
	const FVector To = Target - OutNozzle;
	if (FVector::DotProduct(To, Look) > 5.0) OutDir = To.GetSafeNormal();
	return true;
}

void UDISprayFxSubsystem::FeedJets(float Dt)
{
	UWorld* W = GetWorld();
	TSet<TWeakObjectPtr<UDIWorkshopHands>> Seen;
	for (TActorIterator<APawn> It(W); It; ++It)
	{
		UDIWorkshopHands* H = It->FindComponentByClass<UDIWorkshopHands>();
		if (!H) continue;
		const uint8 F = H->FiringNow();
		TWeakObjectPtr<ADIJetFx>* Have = Jets.Find(H);
		if (!F && (!Have || !Have->IsValid())) continue;
		Seen.Add(H);
		FVector Nozzle, Dir;
		if (!NozzleOf(H, Nozzle, Dir)) continue;
		ADIJetFx* Fx = Have ? Have->Get() : nullptr;
		if (!Fx && F)
		{
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			Fx = W->SpawnActor<ADIJetFx>(ADIJetFx::StaticClass(), FTransform(Nozzle), SP);
			Jets.Add(H, Fx);
		}
		if (!Fx) continue;
		// What it meets: the job's own hit on the sprayer's machine, else the world's (a part held up too).
		FDIJetAim A;
		A.Nozzle = Nozzle;
		A.Dir = Dir;
		A.bFiring = F != 0;
		A.bGrit = F == 2;
		A.Colour = H->JetColourNow();
		const FDISprayJob* J = H->LiveJob();
		FVector At;
		// (Whether the jet is on the work, a part or her: only then does anything come off to land.)
		bool bOnWork = false;
		if (J && J->Hit(At))
		{
			// (From the nozzle straight at the job's hit, the ring's middle: Dir as the fine mask and dust take it.)
			if (FVector::DotProduct(At - Nozzle, Dir) > 5.0) Dir = (At - Nozzle).GetSafeNormal();
			A.Dir = Dir;
			A.bHit = true;
			A.At = At;
			A.Normal = -Dir;
			bOnWork = true;
		}
		else
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIJetAim), false);
			Q.AddIgnoredActor(*It);
			FHitResult Hit;
			if (W->LineTraceSingleByChannel(Hit, Nozzle, Nozzle + Dir * 300.0, ECC_Visibility, Q))
			{
				A.bHit = true;
				A.At = Hit.ImpactPoint;
				A.Normal = Hit.ImpactNormal;
				const AActor* On = Hit.GetActor();
				bOnWork = On && (On->IsA<ADILoosePart>() || On->FindComponentByClass<UDITeardownComponent>());
			}
		}
		// (The floor under it, for the jet's dust to settle on.)
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIJetFloor), false);
			Q.AddIgnoredActor(*It);
			if (ADILoosePart* Up = H->WorkHolding() ? H->Carrying() : nullptr) Q.AddIgnoredActor(Up);
			const FVector From = A.bHit ? A.At : Nozzle;
			FHitResult Floor;
			if (W->LineTraceSingleByChannel(Floor, From, From - FVector(0, 0, 400.0), ECC_Visibility, Q)) A.FloorZ = Floor.ImpactPoint.Z;
		}
		Fx->Feed(A, Dt);
		// Its spot on the part's fine work mask (the look of the surface coming up, a millimetre at a time).
		if (F)
			if (UStaticMeshComponent* OnMesh = H->JetMeshNow())
				if (UDIWorkPaintSubsystem* Fine = UDIWorkPaintSubsystem::Get(W)) Fine->Brush(OnMesh, Nozzle, Dir, F, Dt);
		// What came off: grit with the old paint and rust it took off, or a little overspray, falls to the
		// ground right under the work. Never onto her, a part or a player (they move away and would leave it
		// hanging in the air: 0.9.0), and never from a jet that's off the work (that scattered it over the bays).
		const int32 NewHits = Fx->TakeNewHits();
		double GroundZ = 0.0;
		if (NewHits > 0 && A.bHit && bOnWork && (Fx->IsGrit() || Fx->IsPaint()) && GroundUnder(A.At, GroundZ))
		{
			const DeadIronSim::V3 HitAt(A.At.X, A.At.Y, A.At.Z);
			// (Each landing on the ground where it falls: the floor, under a bench, into the pit.)
			const double FromZ = A.At.Z;
			Piles.GroundAt = [this, FromZ](double X, double Y, double& Z) { return GroundUnder(FVector(X, Y, FromZ), Z); };
			if (Fx->IsGrit()) Piles.Drop(DeadIronJet::EPile::Grit, HitAt, GroundZ, NewHits, 0.62, 0.57, 0.49, 0.5);
			else
			{
				const FLinearColor C(A.Colour);
				Piles.Drop(DeadIronJet::EPile::Overspray, HitAt, GroundZ, NewHits, C.R, C.G, C.B);
			}
		}
	}
	// Jets whose tool has gone: let what's in the air settle, then away.
	for (auto It = Jets.CreateIterator(); It; ++It)
	{
		ADIJetFx* Fx = It.Value().Get();
		if (!Fx)
		{
			It.RemoveCurrent();
			continue;
		}
		if (!Seen.Contains(It.Key()))
		{
			FDIJetAim Off;
			Fx->Feed(Off, Dt);
		}
		if (!Fx->Busy() && (!It.Key().IsValid() || !It.Key()->FiringNow()))
		{
			Fx->Destroy();
			It.RemoveCurrent();
		}
	}
}

void UDISprayFxSubsystem::DrawPile(float Dt)
{
	PileWait -= Dt;
	if (!Piles.Changed() || PileWait > 0.f) return;
	PileWait = 0.25f;
	UWorld* W = GetWorld();
	if (!PileMesh && !bPileTried)
	{
		bPileTried = true;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rooms/M_JetPile.M_JetPile"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh || !Mat)
		{
			UE_LOG(LogTemp, Warning, TEXT("[DeadIron] spray: /Game/Rooms/M_JetPile missing (run Tools/jet/ue_jet.py): what comes off the work isn't drawn"));
			return;
		}
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		PileActor = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
		if (!PileActor) return;
		PileActor->Tags.Add(TEXT("DINotGround"));
		auto Make = [&](const TCHAR* Name, UMaterialInterface* M) {
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(PileActor, Name);
			C->SetMobility(EComponentMobility::Movable);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->NumCustomDataFloats = 7;   // colour, cover, and the disc's middle and radius (cm)
			C->ComponentTags.Add(TEXT("DINotGround"));
			C->SetStaticMesh(Mesh);
			C->SetMaterial(0, M);
			return C;
		};
		PileMesh = Make(TEXT("Piles"), Mat);
		PileActor->SetRootComponent(PileMesh);
		PileMesh->RegisterComponent();
		PileMesh->SetWorldTransform(FTransform::Identity);
		// Under the specks, a soft film of the finest dust (the clip's mat, dusted over where the work was).
		if (UMaterialInterface* DustMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rooms/M_JetDust.M_JetDust"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			DustMesh = Make(TEXT("PileDust"), DustMat);
			DustMesh->SetupAttachment(PileMesh);
			DustMesh->RegisterComponent();
		}
	}
	if (!PileMesh) return;
	Piles.Taken();
	// One flat disc a heap (the engine's 1 m plane), just over the floor; the material draws it as
	// specks DeadIronJet::Pile::Speck across, as many as its cover (custom data 3), thinning to its rim.
	// (Each a hair higher than the last, so overlapping discs never fight.)
	const std::vector<DeadIronJet::Heap>& Heaps = Piles.Heaps();
	TArray<FTransform> Xf;
	Xf.Reserve(int32(Heaps.size()));
	for (int32 I = 0; I < int32(Heaps.size()); ++I)
	{
		const DeadIronJet::Heap& H = Heaps[size_t(I)];
		const double D = 2.0 * H.Radius() / 100.0;
		const double Z = H.At.z + DeadIronJet::Pile::DrawLift + 0.002 * (I % 25);
		Xf.Add(FTransform(FQuat::Identity, FVector(H.At.x, H.At.y, Z), FVector(D, D, 1.0)));
	}
	// (Each disc's colour and cover, and its middle and radius in the world: the materials work out the
	// soft rim from those, not from the plane's UVs, which drew build 21's dust as hard squares.)
	auto Fill = [&Heaps](UInstancedStaticMeshComponent* C, const TArray<FTransform>& At) {
		C->ClearInstances();
		if (At.Num() > 0) C->AddInstances(At, false, true);
		for (int32 I = 0; I < At.Num(); ++I)
		{
			const DeadIronJet::Heap& H = Heaps[size_t(I)];
			const FVector Mid = At[I].GetLocation();
			const float Data[7] = {float(H.R), float(H.G), float(H.B), float(H.Cover()), float(Mid.X), float(Mid.Y), float(At[I].GetScale3D().X * 50.0)};
			C->SetCustomData(I, MakeArrayView(Data, 7), I + 1 == At.Num());
		}
	};
	Fill(PileMesh, Xf);
	PileMesh->SetVisibility(Xf.Num() > 0);
	Drawn = Xf.Num();
	if (DustMesh)
	{
		// (A little wider than the specks' disc and a hair under it, so the film runs out past them softly.)
		for (FTransform& T : Xf)
		{
			T.SetScale3D(T.GetScale3D() * FVector(1.25, 1.25, 1.0));
			T.AddToTranslation(FVector(0, 0, -0.03));
		}
		Fill(DustMesh, Xf);
		DustMesh->SetVisibility(Xf.Num() > 0);
	}
}

bool UDISprayFxSubsystem::GroundUnder(const FVector& At, double& OutZ) const
{
	// The shed's floor or the yard (the world's static ground, facing up), never anything that moves.
	const UWorld* W = GetWorld();
	if (!W) return false;
	FCollisionObjectQueryParams Obj;
	Obj.AddObjectTypesToQuery(ECC_WorldStatic);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPileGround), false);
	TArray<FHitResult> Hits;
	W->LineTraceMultiByObjectType(Hits, At + FVector(0, 0, 5.0), At - FVector(0, 0, MaxFall), Obj, Q);
	for (const FHitResult& H : Hits)
	{
		const AActor* On = H.GetActor();
		if (On && (On->IsA<APawn>() || On->IsA<ADILoosePart>() || On->FindComponentByClass<UDITeardownComponent>())) continue;
		if (H.ImpactNormal.Z < 0.7) continue;
		// (Started inside something, a bench or a shelf over the spot: not a surface it lands on.)
		if (H.bStartPenetrating) continue;
		OutZ = H.ImpactPoint.Z;
		return true;
	}
	return false;
}

bool UDISprayFxSubsystem::PileOnGround(FString& OutWhy) const
{
	OutWhy.Reset();
	for (const DeadIronJet::Heap& H : Piles.Heaps())
	{
		double Z = 0.0;
		const FVector P(H.At.x, H.At.y, H.At.z);
		// (From just over it: a bench or shelf over it isn't the ground it lies on.)
		if (!GroundUnder(P + FVector(0, 0, 5.0), Z) || FMath::Abs(Z - H.At.z) > 1.0)
		{
			OutWhy = FString::Printf(TEXT("a heap at (%.0f, %.0f, %.0f) isn't on the ground (the ground there: %.0f)"), P.X, P.Y, P.Z, Z);
			return false;
		}
	}
	return true;
}
