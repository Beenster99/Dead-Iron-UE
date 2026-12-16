#include "Weld/DIWeldTest.h"

#include "Components/CapsuleComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Gear/DIGearSubsystem.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Lights/DIWorkPower.h"
#include "Lights/Power.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Weld/Plate.h"
#include "Sim/Workshop/Finish.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Weld/DIWeldFx.h"
#include "Weld/DIWeldHands.h"
#include "Weld/DIWeldSubsystem.h"
#include "Weld/DIWelder.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopTypes.h"

namespace DIWeldTestDetail
{
const TCHAR* TestTag = TEXT("weld");
constexpr double MostSeconds = 420.0;
const FName Door(TEXT("doorL"));
} // namespace DIWeldTestDetail
using namespace DIWeldTestDetail;

ADIWeldTest::ADIWeldTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIWeldTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIWeldTest"))) return;
	for (TActorIterator<ADIWeldTest> It(World); It; ++It) return;
	World->SpawnActor<ADIWeldTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weld check started"));
}

ADICharacter* ADIWeldTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIWeldHands* ADIWeldTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIWeldHands>() : nullptr;
}

UDITeardownComponent* ADIWeldTest::Teardown() const
{
	return Truck.IsValid() ? Truck->FindComponentByClass<UDITeardownComponent>() : nullptr;
}

void ADIWeldTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADIWeldTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADIWeldTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIWeldTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADIWeldTest::StandPlayer(const FVector& At, float Yaw)
{
	ADICharacter* P = Player();
	if (!P) return;
	// On the ground under At.
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWeldTestStand), false, P);
	if (Truck.IsValid()) Q.AddIgnoredActor(Truck.Get());
	const float Ground = GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 150), At - FVector(0, 0, 400), ECC_WorldStatic, Q) ? float(Hit.ImpactPoint.Z) : float(At.Z);
	const float Half = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	P->SetActorLocationAndRotation(FVector(At.X, At.Y, Ground + Half + 2.f), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = P->GetController()) C->SetControlRotation(FRotator(-10.f, Yaw, 0.f));
}

void ADIWeldTest::EmptyHands()
{
	ADICharacter* P = Player();
	if (UDIWeldHands* H = Hands())
	{
		H->ServerHangTorch();
		if (ADIWelder* W = Welder.Get())
			if (W->PlugHolder() == P) W->HostCoil();
	}
	if (UDIKitComponent* K = UDIKitComponent::Of(P))
	{
		if (!K->InHand().IsNone()) K->HostSetTool(NAME_None);
		if (K->Carrying()) K->HostDropCarried();
	}
}

bool ADIWeldTest::CarryTo(AActor* A, const FVector& At, FString& Why)
{
	ADICharacter* P = Player();
	UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	if (!P || !G || !A) return false;
	// (Equipment is taken with empty hands: 0.9.0's check still held the torch from the trip test.)
	EmptyHands();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWeldTestCarry), false, A);
	Q.AddIgnoredActor(P);
	// (The floor, not her: her body's box answered and the cart was set on her roof, 9 Dec.)
	if (Truck.IsValid()) Q.AddIgnoredActor(Truck.Get());
	auto Floor = [&](const FVector& X) {
		return GetWorld()->LineTraceSingleByChannel(Hit, X + FVector(0, 0, 120), X - FVector(0, 0, 400), ECC_WorldStatic, Q) ? double(Hit.ImpactPoint.Z) : X.Z;
	};
	const double Up = A->GetActorLocation().Z - Floor(A->GetActorLocation());
	StandPlayer(A->GetActorLocation() - FVector(110, 0, 0), 0.f);
	if (!G->HostTake(P, A, Why)) return false;
	// Tried round the place a little, until it goes down.
	const FVector Tries[] = {FVector(0, 0, 0), FVector(60, 0, 0), FVector(0, 60, 0), FVector(-60, 0, 0), FVector(0, -60, 0), FVector(120, 120, 0)};
	for (const FVector& D : Tries)
	{
		const FVector To = At + D;
		StandPlayer(To - FVector(110, 0, 0), 0.f);
		if (G->HostPutDown(P, FVector(To.X, To.Y, Floor(To) + Up), 0.f, Why)) return true;
	}
	G->HostLetGo(P);
	return false;
}

bool ADIWeldTest::FillAndStart(AActor* Gen, FString& Why)
{
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!Pw || !Gen) return false;
	// (A new one comes dry: petrol in its tank and engine oil in its sump.)
	ADIKitItem* Can = ADIKitItem::SpawnKind(GetWorld(), TEXT("petrol"), FTransform(Gen->GetActorLocation() + FVector(0, 80, 30)));
	ADIKitItem* Oil = ADIKitItem::SpawnKind(GetWorld(), TEXT("engineOil"), FTransform(Gen->GetActorLocation() + FVector(0, -80, 30)));
	if (!Can || !Oil)
	{
		Why = TEXT("no can of petrol or engine oil");
		return false;
	}
	FString Say;
	// (Its filler caps off first: 0.13.0.)
	for (const bool bFuel : {true, false})
		if (!ADIWorkPower::CapOff(Pw->StateOf(Gen), bFuel)) Pw->HostCap(Gen, bFuel, Say);
	for (int32 I = 0; I < 12; ++I) Pw->HostPour(Gen, Can, 0.5f, Say);
	for (int32 I = 0; I < 12; ++I) Pw->HostPour(Gen, Oil, 0.5f, Say);
	Can->Destroy();
	Oil->Destroy();
	const FDIGenerator* S = Pw->StateOf(Gen);
	if (!S || S->FuelL <= 0.f || S->OilL <= 0.f)
	{
		Why = TEXT("no petrol or oil went in");
		return false;
	}
	if (!S->bRunning && S->Starting <= 0.f && !Pw->HostToggle(Gen, Say))
	{
		Why = TEXT("it won't start: ") + Say;
		return false;
	}
	return true;
}

bool ADIWeldTest::PlugInto(AActor* Gen, FString& Why)
{
	ADIWelder* W = Welder.Get();
	UDIWeldHands* H = Hands();
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!W || !H || !Pw) return false;
	EmptyHands();
	if (W->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled)) W->HostCoil();
	FVector At;
	FRotator Rot;
	W->PlugPlace(At, Rot);
	StandPlayer(At - FVector(80, 0, 0), 0.f);
	H->ServerTakePlug(W);
	if (W->PlugHolder() != Player())
	{
		Why = TEXT("the plug wasn't taken in hand");
		return false;
	}
	if (!Pw->GenOutlet(Gen, 0, At, Rot))
	{
		Why = TEXT("the generator has no outlets");
		return false;
	}
	StandPlayer(At + Rot.Vector() * 90.f, float((-Rot.Vector()).Rotation().Yaw));
	H->ServerPlug(W, -1, Gen);
	if (W->PlugAt() != uint8(DeadIronLights::EPlugAt::Generator) || W->PlugGenerator() != Gen)
	{
		Why = FString::Printf(TEXT("it didn't go into the generator (its lead short, or no outlet free?): the cart is %.0f cm from the outlet, at %s, the plug %s (refused: %s)"),
			float(FVector::Dist(W->GetActorLocation(), At)), *W->GetActorLocation().ToCompactString(),
			W->PlugHolder() == Player() ? TEXT("still in hand") : TEXT("not in hand"), H->LastRefusal.IsEmpty() ? TEXT("nothing said") : *H->LastRefusal);
		return false;
	}
	return true;
}

bool ADIWeldTest::BiggestHole(FVector& At, FVector& Out) const
{
	UDITeardownComponent* T = Teardown();
	const FDIPartFinish* FF = T ? T->FinishOf(Door) : nullptr;
	const UStaticMeshComponent* C = T ? T->MeshOf(Door) : nullptr;
	if (!FF || !C) return false;
	const DeadIronWorkshop::PartFinish F = FF->ToSim();
	const std::vector<DeadIronWeld::Spot>& Open = UDIWeldSubsystem::SpotsOf(T->Kind(), Door, F, C->GetStaticMesh());
	const std::vector<DeadIronWeld::OpenHole> Holes = DeadIronWeld::HolesLeft(Open, F.Plates, false, UDIWeldSubsystem::Tune());
	const std::vector<bool> Under = DeadIronWeld::UnderPlates(Open, F.Plates, false, UDIWeldSubsystem::LinkM());
	const FVector Mid = Truck->GetActorLocation();
	const FTransform& Xf = C->GetComponentTransform();
	// Each hole, biggest first: a spot of it not under a plate, on the face looking out of her (stood outside, the look meets it).
	for (const DeadIronWeld::OpenHole& H : Holes)
	{
		const DeadIronSim::V3 Rep = Open[H.Spot].P;
		double Best = H.AcrossM + 0.05;
		int64 Pick = -1;
		for (size_t I = 0; I < Open.size(); ++I)
		{
			if (Under[I]) continue;
			const double D = (Open[I].P - Rep).Length();
			if (D > Best) continue;
			const FVector W = Xf.TransformPosition(DIPartShapes::ToMesh(T->Kind(), Open[I].P));
			const FVector N = Xf.TransformVectorNoScale(DIPartShapes::DirToMesh(T->Kind(), Open[I].N));
			if (FVector::DotProduct(N.GetSafeNormal2D(), (W - Mid).GetSafeNormal2D()) < 0.2) continue;
			Best = D;
			Pick = int64(I);
		}
		if (Pick < 0) continue;
		At = Xf.TransformPosition(DIPartShapes::ToMesh(T->Kind(), Open[size_t(Pick)].P));
		Out = Xf.TransformVectorNoScale(DIPartShapes::DirToMesh(T->Kind(), Open[size_t(Pick)].N)).GetSafeNormal();
		return true;
	}
	return false;
}

TArray<TPair<FVector, FVector>> ADIWeldTest::HoleSpots() const
{
	TArray<TPair<FVector, FVector>> Got;
	UDITeardownComponent* T = Teardown();
	const FDIPartFinish* FF = T ? T->FinishOf(Door) : nullptr;
	const UStaticMeshComponent* C = T ? T->MeshOf(Door) : nullptr;
	if (!FF || !C) return Got;
	const DeadIronWorkshop::PartFinish F = FF->ToSim();
	const std::vector<DeadIronWeld::Spot>& Open = UDIWeldSubsystem::SpotsOf(T->Kind(), Door, F, C->GetStaticMesh());
	const std::vector<DeadIronWeld::OpenHole> Holes = DeadIronWeld::HolesLeft(Open, F.Plates, false, UDIWeldSubsystem::Tune());
	const std::vector<bool> Under = DeadIronWeld::UnderPlates(Open, F.Plates, false, UDIWeldSubsystem::LinkM());
	const FVector Mid = Truck->GetActorLocation();
	const FTransform& Xf = C->GetComponentTransform();
	for (const DeadIronWeld::OpenHole& H : Holes)
	{
		// Up to four of its spots, spread through it (every so many), facing out of her and not much up or down.
		const DeadIronSim::V3 Rep = Open[H.Spot].P;
		TArray<size_t> Mine;
		for (size_t I = 0; I < Open.size(); ++I)
		{
			if (Under[I] || (Open[I].P - Rep).Length() > H.AcrossM + 0.05) continue;
			const FVector W = Xf.TransformPosition(DIPartShapes::ToMesh(T->Kind(), Open[I].P));
			const FVector N = Xf.TransformVectorNoScale(DIPartShapes::DirToMesh(T->Kind(), Open[I].N)).GetSafeNormal();
			if (FMath::Abs(N.Z) > 0.75f || FVector::DotProduct(N.GetSafeNormal2D(), (W - Mid).GetSafeNormal2D()) < 0.2) continue;
			Mine.Add(I);
		}
		const int32 Every = FMath::Max(1, Mine.Num() / 4);
		for (int32 J = 0; J < Mine.Num() && J / Every < 4; J += Every)
			Got.Add(TPair<FVector, FVector>(Xf.TransformPosition(DIPartShapes::ToMesh(T->Kind(), Open[Mine[J]].P)),
				Xf.TransformVectorNoScale(DIPartShapes::DirToMesh(T->Kind(), Open[Mine[J]].N)).GetSafeNormal()));
		if (Got.Num() >= 24) break;
	}
	return Got;
}

bool ADIWeldTest::StickNext(FString& Why)
{
	ADICharacter* P = Player();
	UDIWeldHands* H = Hands();
	UDIKitComponent* K = UDIKitComponent::Of(P);
	if (!P || !H || !K) return false;
	const TArray<TPair<FVector, FVector>> Spots = HoleSpots();
	if (Spots.Num() == 0)
	{
		Why = TEXT("no hole spot on her outside to stick it from");
		return false;
	}
	EmptyHands();
	ADIKitItem* Plate = ADIKitItem::SpawnKind(GetWorld(), TEXT("plate"), FTransform(P->GetActorLocation()));
	if (!Plate || !K->HostTake(Plate))
	{
		Why = TEXT("no steel plate to have in hand (Data/Kit/items.json \"plate\")");
		return false;
	}
	const int32 Before = Teardown()->FinishOf(Door)->Plates.Num();
	// (A spot whose look is blocked by another of her parts, or whose hole won't take a plate from there, gives way to the next:
	// 0.10.0's second plate was refused at the one spot the check tried. The host logs each refusal.)
	// (A hole by the door's edge can sit behind her cab's back or side from straight out: 0.11.0's plate 11. The plate goes to the
	// nearest hole within the weld's reach of where the look meets the door, so the look may meet the door a little in from the
	// hole, toward the door's middle, and come in slanted that way. Only looks that meet the door first are tried.)
	// (Build 23's plate 12: no look from the spot's own way out met the door at all. So the door's own way out, from her middle
	// to its middle, is tried too, at points round the hole within the plate's reach, and from further off; and the parts the
	// looks met instead are counted for the failing line.)
	// (Build 26's plate 12: every look at the last holes, by the door's back edge, met her cab's back first. A player opens
	// the door to get at its edge: so, with nothing met from outside, the door is opened and the holes tried again.)
	int32 Tried = 0;
	TMap<FString, int32> Met;
	// (Nearest the welder's torch first, as a player plates what the torch reaches before wheeling the cart round:
	// build 30's rerun stuck its first plate 5.5 m from the torch, past its 4 m lead.)
	TArray<TPair<FVector, FVector>> Now = Spots;
	if (Welder.IsValid())
	{
		const FVector Hook = Welder->TorchHook();
		Now.StableSort([&Hook](const TPair<FVector, FVector>& A, const TPair<FVector, FVector>& B) { return FVector::DistSquared(A.Key, Hook) < FVector::DistSquared(B.Key, Hook); });
	}
	{
	const FVector Ctr = Teardown()->MeshOf(Door)->Bounds.Origin;
	const FVector DoorOut = FVector(Ctr - Truck->GetActorLocation()).GetSafeNormal2D();
	const double In = FMath::Max(0.0, UDIWeldSubsystem::Tune().ReachCm - 4.0);
	for (const TPair<FVector, FVector>& S : Now)
	{
		const FVector N = S.Value;
		const FVector U = FVector::VectorPlaneProject(Ctr - S.Key, N).GetSafeNormal();
		const FVector V = FVector::CrossProduct(N, U).GetSafeNormal();
		for (const FVector2D Across : {FVector2D(0.0, 0.0), FVector2D(0.5, 0.0), FVector2D(1.0, 0.0), FVector2D(0.5, 0.5), FVector2D(0.5, -0.5), FVector2D(0.0, 0.7), FVector2D(0.0, -0.7)})
			for (const FVector& Way : {N, (N + U * 0.6).GetSafeNormal(), DoorOut, (DoorOut + U * 0.6).GetSafeNormal()})
				for (const float Off : {45.f, 25.f, 90.f})
				{
					if (FVector::DotProduct(Way, N) < 0.2) continue;
					const FVector Aim = S.Key + (U * Across.X + V * Across.Y) * In;
					const FVector Eye = Aim + Way * Off;
					double D = 0;
					const FName Hit = Teardown()->PartAt(Eye, -Way, Off + 60.0, D);
					if (Hit != Door)
					{
						++Met.FindOrAdd(Hit.IsNone() ? FString(TEXT("nothing")) : Hit.ToString());
						continue;
					}
					++Tried;
					StandPlayer(Aim + FVector(Way.X, Way.Y, 0.f).GetSafeNormal() * 110.f, float((-Way).Rotation().Yaw));
					H->ServerStick(Teardown(), Door, nullptr, Eye, -Way, 0.f, 0.f, 0.f);   // (0 size: cut to the hole looked at, as the first click does)
					if (Teardown()->FinishOf(Door)->Plates.Num() > Before) return true;
				}
	}
	}
	// (Left open while the rest go on and are welded: shut, the plates there are behind her cab's back again.)
	if (Tried == 0 && !Teardown()->IsOpen(Door) && Teardown()->HostSetOpen(Door, true).IsEmpty())
	{
		UE_LOG(LogDeadIron, Log, TEXT("weld test: no look met the door's holes from outside; the door opened to get at its edge"));
		EmptyHands();
		bDoorOpening = true;
		return false;
	}
	FString Others;
	for (const TPair<FString, int32>& M : Met) Others += FString::Printf(TEXT("%s%s %d"), Others.IsEmpty() ? TEXT("") : TEXT(", "), *M.Key, M.Value);
	const FTransform& Xf = Teardown()->MeshOf(Door)->GetComponentTransform();
	const FVector First = Xf.InverseTransformPosition(Spots[0].Key);
	Why = FString::Printf(TEXT("plate %d wouldn't stick from any of %d spots of the holes left (%d looks met the door first; the others met: %s; the first spot is at %.0f, %.0f, %.0f in the door's mesh, facing %s; the log's \"weld: stick refused\" lines say why)"),
		Before + 1, Spots.Num(), Tried, Others.IsEmpty() ? TEXT("none") : *Others, First.X, First.Y, First.Z, *Spots[0].Value.ToCompactString());
	EmptyHands();
	return false;
}

bool ADIWeldTest::CartInReach(int32 Ix, FString& Why)
{
	UDITeardownComponent* T = Teardown();
	const FDIPartFinish* F = T ? T->FinishOf(Door) : nullptr;
	const UStaticMeshComponent* C = T ? T->MeshOf(Door) : nullptr;
	ADIWelder* W = Welder.Get();
	if (!F || !C || !W || !Truck.IsValid() || Ix < 0 || Ix >= F->Plates.Num())
	{
		Why = TEXT("no plate to bring the welder to");
		return false;
	}
	const double Lead = UDIWeldSubsystem::Tune().TorchLeadCm;
	auto RunAt = [&]() { return UDIWeldHands::RunWorld(T->Kind(), Door, C, F->Plates[Ix].ToSim(), 0); };
	if (FVector::Dist(RunAt(), W->TorchHook()) <= Lead - 50.0) return true;
	// (As a player wheels it round: beside her, out from the plate.)
	const FVector Run = RunAt();
	const FVector Out = FVector(Run - Truck->GetActorLocation()).GetSafeNormal2D();
	const FVector Want = Run + Out * 180.f;
	if (!CarryTo(W->CartOf(), Want, Why))
	{
		Why = TEXT("the cart couldn't be wheeled round to the plate: ") + Why;
		return false;
	}
	if (FVector::Dist(RunAt(), W->TorchHook()) > Lead - 20.0)
	{
		Why = FString::Printf(TEXT("the cart wheeled round, the plate is still %.1f m from its torch (lead %.1f m; the run at %s, the cart at %s (put down for %s), the torch hook at %s, the door at %s)"),
			FVector::Dist(RunAt(), W->TorchHook()) / 100.0, Lead / 100.0, *RunAt().ToCompactString(), *W->CartOf()->GetActorLocation().ToCompactString(), *Want.ToCompactString(),
			*W->TorchHook().ToCompactString(), *C->Bounds.Origin.ToCompactString());
		return false;
	}
	UE_LOG(LogDeadIron, Log, TEXT("weld test: the cart wheeled round to plate %d"), Ix);
	return true;
}

bool ADIWeldTest::WeldAll(int32 Ix, FString& Why)
{
	UDITeardownComponent* T = Teardown();
	UDIWeldHands* H = Hands();
	if (!T || !H) return false;
	HandRuns = 0;
	for (int32 Seg = 0; Seg < 4 * DeadIronWeld::EdgeSegs; ++Seg)
	{
		const FDIPartFinish* F = T->FinishOf(Door);
		if (!F || Ix >= F->Plates.Num())
		{
			Why = TEXT("the plate has gone");
			return false;
		}
		if ((F->Plates[Ix].Welded >> Seg) & 1u) continue;
		++HandRuns;
		// (Held left mouse: the first send strikes the arc, the next lays the run.)
		for (int32 Try = 0; Try < 3 && !((T->FinishOf(Door)->Plates[Ix].Welded >> Seg) & 1u); ++Try) H->ServerWeld(T, Door, nullptr, Ix, Seg, 0.5f);
		if (!((T->FinishOf(Door)->Plates[Ix].Welded >> Seg) & 1u))
		{
			Why = FString::Printf(TEXT("run %d wasn't laid (the welder %s, %s)"), Seg, Welder->HasPower() ? TEXT("has power") : TEXT("has no power"),
				Welder->TorchHolder() == Player() ? TEXT("the torch in hand") : TEXT("the torch not in hand"));
			return false;
		}
	}
	return true;
}

void ADIWeldTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	if (GetWorld()->GetTimeSeconds() > MostSeconds)
	{
		Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
		return;
	}
	ADICharacter* P = Player();
	UDIWeldHands* H = Hands();
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this);
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	UDIKitComponent* K = UDIKitComponent::Of(P);
	FString Why;
	switch (Step)
	{
	case 0:   // settle; the welder and both generators owned
	{
		if (StepAge < 8.0 || !P || !H || !Up || !Pw || !K) return;
		FString Say;
		for (const TCHAR* Id : {TEXT("welder"), TEXT("generator"), TEXT("field_generator")})
			if (!Up->Owns(Id) && !Up->HostGrant(Id, Say)) return Fail(TEXT("welder"), FString::Printf(TEXT("couldn't have the %s upgrade: %s"), Id, *Say));
		Next();
		return;
	}
	case 1:   // a welder stands with the cart
	{
		if (UDIWeldSubsystem* S = UDIWeldSubsystem::Get(this))
			for (ADIWelder* W : S->Welders())
				if (W->IsInUse()) Welder = W;
		for (AActor* G : Pw->Generators())
		{
			if (ADIWorkPower::KindOf(G) == 0) Small = G;
			if (ADIWorkPower::KindOf(G) == ADIWorkPower::Rules().KindById("field")) Field = G;
		}
		if (!Welder.IsValid() || !Small.IsValid() || !Field.IsValid())
		{
			if (StepAge < 12.0) return;
			return Fail(TEXT("welder"), FString::Printf(TEXT("once owned: %s welder, %s small generator, %s field generator (the shed's props: Prop:portable_welding_cart, small_generator, field_generator)"),
				Welder.IsValid() ? TEXT("a") : TEXT("no"), Small.IsValid() ? TEXT("a") : TEXT("no"), Field.IsValid() ? TEXT("a") : TEXT("no")));
		}
		ADIWelder* W = Welder.Get();
		if (W->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled) || W->HasPower() || W->TorchHolder())
			return Fail(TEXT("welder"), TEXT("it doesn't start unplugged with its torch hung up"));
		if (!W->PlugMesh()->GetStaticMesh()) return Fail(TEXT("welder"), TEXT("its plug has no mesh (/Game/Lights/SM_DIPlug)"));
		if (FVector::Dist(W->GetActorLocation(), W->CartOf()->GetActorLocation()) > 1.f) return Fail(TEXT("welder"), TEXT("it isn't with its cart"));
		// A ranger to weld: the nearest (the shed's, not a contract's out on the estate: build 30's reruns took
		// the welder out to a bogged contract Ranger 1.4 km off and set it down on her roof).
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		{
			double Best = TNumericLimits<double>::Max();
			for (ADITruck* T : Trucks->All())
				if (IsValid(T) && !T->IsTrailer() && T->FindComponentByClass<UDITeardownComponent>() && T->FindComponentByClass<UDITeardownComponent>()->Kind() == FName(TEXT("ranger")))
				{
					const double D = FVector::DistSquared(T->GetActorLocation(), P->GetActorLocation());
					if (D < Best) { Best = D; Truck = T; }
				}
		}
		if (!Truck.IsValid()) Truck = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why);
		if (!Truck.IsValid()) return Fail(TEXT("welder"), TEXT("no ranger to weld: ") + Why);
		Pass(TEXT("welder (one with the cart, unplugged, its torch hung up)"));
		Next();
		return;
	}
	case 2:   // her door rusted through and blasted back to bare metal; the cart carried over to her
	{
		if (StepAge < 4.0) return;   // (she settles on her wheels)
		UDITeardownComponent* T = Teardown();
		DeadIronWorkshop::PartFinish* F = T ? T->HostFinishFor(Door) : nullptr;
		if (!F || !T->MeshOf(Door)) return Fail(TEXT("door"), TEXT("the ranger has no doorL"));
		*F = DeadIronWorkshop::PartFinish();
		F->Holes = 0.9;
		F->bBlasted = true;
		F->BlastQ = 1.0;
		F->Bare = 1.0;
		T->HostFinishChanged();
		const std::vector<DeadIronWeld::Spot>& Open = UDIWeldSubsystem::SpotsOf(T->Kind(), Door, *F, T->MeshOf(Door)->GetStaticMesh());
		FVector At, Out;
		if (Open.empty() || !BiggestHole(At, Out)) return Fail(TEXT("door"), FString::Printf(TEXT("%d open spots found on it, and no hole on its outside"), int32(Open.size())));
		Pass(FString::Printf(TEXT("door (%d open spots)"), int32(Open.size())));
		const FVector Side = FVector(Out.X, Out.Y, 0.f).GetSafeNormal();
		// (1.5 m out from the biggest hole, so its torch's 4 m lead reaches the whole door: build 30's reruns stuck
		// plates round the door that the torch couldn't reach from 2.5 m off.)
		if (!CarryTo(Welder->CartOf(), At + Side * 150.f, Why)) return Fail(TEXT("welder"), TEXT("the cart couldn't be carried to her: ") + Why);
		if (!CarryTo(Small.Get(), At + Side * 260.f - FVector(-Side.Y, Side.X, 0.f) * 60.f, Why)) return Fail(TEXT("small"), TEXT("the small generator couldn't be carried over: ") + Why);
		if (!FillAndStart(Small.Get(), Why)) return Fail(TEXT("small"), Why);
		Next();
		return;
	}
	case 3:   // the small generator runs: the welder plugged into it
	{
		const FDIGenerator* G = Pw->StateOf(Small.Get());
		if (!G || !G->bRunning)
		{
			if (StepAge < 15.0) return;
			return Fail(TEXT("small"), TEXT("the small generator didn't run"));
		}
		if (!PlugInto(Small.Get(), Why)) return Fail(TEXT("small"), Why);
		Next();
		return;
	}
	case 4:   // a steel plate stuck over the biggest hole
	{
		if (StepAge < 1.0) return;
		if (!Welder->HasPower()) return Fail(TEXT("small"), TEXT("plugged into the running small generator, it has no power"));
		FVector At, Out;
		if (!BiggestHole(At, Out)) return Fail(TEXT("stick"), TEXT("no hole to plate"));
		// (Stuck as the later plates are, from a spot whose look meets the door first: build 30's V2 Ranger has its
		// front wing in the way of the straight-out look at the biggest hole ("the look meets wingL, not doorL").)
		if (StepAge < DoorWaitUntil) return;   // (the door swinging open)
		if (!StickNext(Why))
		{
			if (!bDoorOpening) return Fail(TEXT("stick"), Why);
			bDoorOpening = false;
			DoorWaitUntil = StepAge + 2.0;
			return;
		}
		// (Where it was stuck from: the torch is brought back there to weld it.)
		const FVector StuckFrom = P->GetActorLocation();
		const float StuckYaw = float(P->GetActorRotation().Yaw);
		const FDIPartFinish* F = Teardown()->FinishOf(Door);
		if (F->Plates.Num() != 1)
			return Fail(TEXT("stick"), FString::Printf(TEXT("%d plates on the door after sticking one (refused: %s)"), F->Plates.Num(),
				H->LastRefusal.IsEmpty() ? TEXT("nothing said") : *H->LastRefusal));
		if (K->Carrying()) return Fail(TEXT("stick"), TEXT("the plate is still in hand"));
		const DeadIronWeld::PartPlate S = F->Plates[0].ToSim();
		const double Steel = 4.0 * S.HalfU * S.HalfV * 1e4, Most = UDIWeldSubsystem::Tune().PlateCm * UDIWeldSubsystem::Tune().PlateCm;
		if (Steel > Most + 1.0) return Fail(TEXT("stick"), FString::Printf(TEXT("cut to %.0f cm2 of steel, more than a %.0f cm plate"), Steel, UDIWeldSubsystem::Tune().PlateCm));
		DeadIronWorkshop::Job Prime;
		Prime.Act = DeadIronWorkshop::EAct::Prime;
		if (DeadIronWorkshop::Check(F->ToSim(), Prime).empty()) return Fail(TEXT("stick"), TEXT("primer would go on over a plate not welded"));
		Stuck = 1;
		Pass(FString::Printf(TEXT("stick (cut to %.0f x %.0f cm; primer waits for the weld)"), S.HalfU * 200.0, S.HalfV * 200.0));
		// The torch taken, and a run tried on the small generator (the cart wheeled round first if the plate went
		// on past its lead: build 30's rerun put it 5.5 m from the torch).
		if (!CartInReach(0, Why)) return Fail(TEXT("small"), Why);
		StandPlayer(Welder->TorchHook() + FVector(Out.X, Out.Y, 0.f).GetSafeNormal() * -60.f, float((-Out).Rotation().Yaw));
		EmptyHands();
		H->ServerTakeTorch(Welder.Get());
		if (Welder->TorchHolder() != P) return Fail(TEXT("small"), TEXT("the torch wasn't taken in hand"));
		if (K->HandsBusyWith() != ADIWelder::TorchBusyName) return Fail(TEXT("small"), TEXT("the kit doesn't know their hand holds the torch"));
		StandPlayer(StuckFrom, StuckYaw);
		H->ServerWeld(Teardown(), Door, nullptr, 0, 0, 0.2f);
		DoorWaitUntil = 0.0;
		Next();
		return;
	}
	case 5:   // the arc trips the small generator
	{
		// (Held on: a send every 0.2 s, as held left mouse; the generator trips on the first power step after the arc.)
		if (StepAge < 1.5)
		{
			if (FMath::FloorToInt(StepAge / 0.2) != FMath::FloorToInt((StepAge - DeltaSeconds) / 0.2)) H->ServerWeld(Teardown(), Door, nullptr, 0, 0, 0.2f);
			return;
		}
		const FDIGenerator* G = Pw->StateOf(Small.Get());
		if (G && G->bRunning)
		{
			// (Build 30's rerun: held, with nothing to say why. The torch, the arc, the power and the lead's reach.)
			const FDIPartFinish* PF = Teardown()->FinishOf(Door);
			const UStaticMeshComponent* DC = Teardown()->MeshOf(Door);
			double Lead = -1.0;
			if (PF && DC && PF->Plates.Num() > 0)
				Lead = FVector::Dist(UDIWeldHands::RunWorld(Teardown()->Kind(), Door, DC, PF->Plates[0].ToSim(), 0), Welder->TorchHook()) / 100.0;
			return Fail(TEXT("small"), FString::Printf(TEXT("the small generator held the welder's arc (torch %s, arc %s, welder %s, the run %.2f m from the torch hook (lead %.1f m), the generator's load %.0f W)"),
				Welder->TorchHolder() == P ? TEXT("in hand") : TEXT("not in hand"), Welder->IsArcing() ? TEXT("struck") : TEXT("not struck"),
				Welder->HasPower() ? TEXT("powered") : TEXT("unpowered"), Lead, UDIWeldSubsystem::Tune().TorchLeadCm / 100.0, G->LoadW));
		}
		if (Welder->HasPower()) return Fail(TEXT("small"), TEXT("the welder still has power with the small generator tripped"));
		if (Teardown()->FinishOf(Door)->Plates[0].Welded != 0) return Fail(TEXT("small"), TEXT("a run was laid on the small generator"));
		Pass(TEXT("small (the arc trips the small generator: no power, no weld)"));
		const FVector Cart = Welder->CartOf()->GetActorLocation();
		// (Beside the cart along her side, away from the small generator: set at +Y, with the cart 1.5 m off her
		// door, it stood across the welder's lead to the small one and the plug pulled out.)
		const FVector Side = FVector(Cart - Truck->GetActorLocation()).GetSafeNormal2D();
		const FVector Along(-Side.Y, Side.X, 0.f);
		if (!CarryTo(Field.Get(), Cart + Along * 160.f + Side * 40.f, Why)) return Fail(TEXT("field"), TEXT("the field generator couldn't be carried over: ") + Why);
		if (!FillAndStart(Field.Get(), Why)) return Fail(TEXT("field"), Why);
		Next();
		return;
	}
	case 6:   // into the field generator
	{
		const FDIGenerator* G = Pw->StateOf(Field.Get());
		if (!G || !G->bRunning)
		{
			if (StepAge < 15.0) return;
			return Fail(TEXT("field"), TEXT("the field generator didn't run"));
		}
		// (The torch hung up to have the hands free for the plug.)
		H->ServerHangTorch();
		if (!PlugInto(Field.Get(), Why)) return Fail(TEXT("field"), Why);
		Next();
		return;
	}
	case 7:   // the plate welded all round
	{
		if (StepAge < 1.0) return;
		if (!Welder->HasPower()) return Fail(TEXT("field"), TEXT("plugged into the running field generator, it has no power"));
		StandPlayer(Welder->TorchHook() - FVector(70, 0, 0), 0.f);
		EmptyHands();
		H->ServerTakeTorch(Welder.Get());
		const FDIPartPlate& Pl = Teardown()->FinishOf(Door)->Plates[0];
		const FVector At = Teardown()->MeshOf(Door)->GetComponentTransform().TransformPosition(DIPartShapes::ToMesh(Teardown()->Kind(), DeadIronSim::V3(Pl.C.X, Pl.C.Y, Pl.C.Z)));
		const FVector Out = Teardown()->MeshOf(Door)->GetComponentTransform().TransformVectorNoScale(DIPartShapes::DirToMesh(Teardown()->Kind(), DeadIronSim::V3(Pl.N.X, Pl.N.Y, Pl.N.Z)));
		StandPlayer(At + FVector(Out.X, Out.Y, 0.f).GetSafeNormal() * 110.f, float((-Out).Rotation().Yaw));
		if (!WeldAll(0, Why)) return Fail(TEXT("weld"), Why);
		const FDIGenerator* G = Pw->StateOf(Field.Get());
		if (!G || !G->bRunning) return Fail(TEXT("field"), TEXT("the field generator tripped on the arc"));
		if (!Teardown()->FinishOf(Door)->Plates[0].ToSim().IsWelded()) return Fail(TEXT("weld"), TEXT("every run laid, the plate isn't welded"));
		Pass(TEXT("field (the field generator holds the arc)"));
		// (The person, 0.16.0: "when we start welding it can autocomplete at 90%".)
		{
			const int32 All = 4 * DeadIronWeld::EdgeSegs;
			const int32 Most = FMath::CeilToInt32(UDIWeldSubsystem::Tune().AutoDoneShare * All);
			if (HandRuns > Most) return Fail(TEXT("weld"), FString::Printf(TEXT("%d of %d runs laid by hand: it should finish itself at %.0f%% (%d)"), HandRuns, All, UDIWeldSubsystem::Tune().AutoDoneShare * 100.0, Most));
			Pass(FString::Printf(TEXT("weld (%d of %d runs by hand, the rest ran in at %.0f%%)"), HandRuns, All, UDIWeldSubsystem::Tune().AutoDoneShare * 100.0));
		}
		bHeardDue = true;
		Next();
		return;
	}
	case 8:   // plate after plate until the door is sound (one a frame)
	{
		// (The person, 0.16.0: "the welder has no sound". The last run's arc is still struck for 0.4 s: heard now.)
		if (bHeardDue)
		{
			if (StepAge < 0.15) return;
			bHeardDue = false;
			const UDIWeldFx* Fx = Welder->FindComponentByClass<UDIWeldFx>();
			if (!Fx) return Fail(TEXT("arc sound"), TEXT("the welder has no UDIWeldFx"));
			if (!Fx->IsHeard()) return Fail(TEXT("arc sound"), TEXT("the arc struck and nothing heard (weld_arc_0 in /Game/Workshop/Sounds? Tools/ue_build_workshop.py)"));
			Pass(TEXT("arc sound (weld_arc_0 playing at the arc)"));
		}
		const FDIPartFinish* F = Teardown()->FinishOf(Door);
		if (F->Holes <= 0.f)
		{
			DeadIronWorkshop::Job Prime;
			Prime.Act = DeadIronWorkshop::EAct::Prime;
			const std::string No = DeadIronWorkshop::Check(F->ToSim(), Prime);
			if (!No.empty()) return Fail(TEXT("sound"), FString(TEXT("primer won't go on the sound door: ")) + UTF8_TO_TCHAR(No.c_str()));
			Pass(FString::Printf(TEXT("sound (%d plates, the door has no holes; primer goes on)"), F->Plates.Num()));
			Next();
			return;
		}
		if (F->Plates.Num() >= UDIWeldSubsystem::Tune().MostPlates) return Fail(TEXT("sound"), FString::Printf(TEXT("%d plates on and still holes"), F->Plates.Num()));
		// The torch hung up, a plate in hand, stuck on, the torch again, welded.
		const int32 Before = F->Plates.Num();
		if (StepAge < DoorWaitUntil) return;   // (the door swinging open)
		if (!StickNext(Why))
		{
			if (!bDoorOpening) return Fail(TEXT("sound"), Why);
			bDoorOpening = false;
			DoorWaitUntil = StepAge + 2.0;
			return;
		}
		// (The torch taken from its hook, within reach of the cart, then back where the plate was stuck from:
		// build 30's rerun stuck a plate further round the door and reached for the torch from there.)
		const FVector StuckFrom = P->GetActorLocation();
		const float StuckYaw = float(P->GetActorRotation().Yaw);
		EmptyHands();
		if (!CartInReach(Before, Why)) return Fail(TEXT("sound"), Why);
		// (Stood beside the hook on the side away from the cart: stood toward it, they were stood on its deck and
		// counted as lying on it, and the cart wouldn't wheel round for the next plate.)
		const FVector Away = FVector(Welder->TorchHook() - Welder->CartOf()->GetActorLocation()).GetSafeNormal2D();
		StandPlayer(Welder->TorchHook() + Away * 60.f, float((-Away).Rotation().Yaw));
		H->ServerTakeTorch(Welder.Get());
		StandPlayer(StuckFrom, StuckYaw);
		if (!WeldAll(Before, Why)) return Fail(TEXT("sound"), Why);
		return;
	}
	case 9:   // drawn on the door
	{
		if (StepAge < 0.5) return;
		// One mesh of the door's plates (Condition/DIConditionLook DrawPlates): two sections a plate, the plate draped
		// flush on the panel and its weld's rippled beads.
		const UStaticMeshComponent* C = Teardown()->MeshOf(Door);
		UProceduralMeshComponent* Pm = nullptr;   // (not const: the engine's GetProcMeshSection isn't)
		TArray<USceneComponent*> Kids;
		C->GetChildrenComponents(false, Kids);
		for (USceneComponent* Kid : Kids)
			if (UProceduralMeshComponent* M = Cast<UProceduralMeshComponent>(Kid))
				if (M->GetName().StartsWith(TEXT("WeldPlates"))) Pm = M;
		const int32 Want = Teardown()->FinishOf(Door)->Plates.Num();
		if (!Pm) return Fail(TEXT("drawn"), TEXT("no WeldPlates mesh on the door"));
		int32 Plates = 0, Beads = 0, Glowing = 0;
		for (int32 I = 0; I < Want; ++I)
		{
			const FProcMeshSection* Pl = Pm->GetProcMeshSection(2 * I);
			const FProcMeshSection* Bd = Pm->GetProcMeshSection(2 * I + 1);
			Plates += Pl && Pl->ProcIndexBuffer.Num() > 0 ? 1 : 0;
			Beads += Bd && Bd->ProcIndexBuffer.Num() > 0 ? 1 : 0;
			// (Just laid, still hot: its bead's time stamps are recent, UV1.x past the cold -30000.)
			if (Bd)
				for (const FProcMeshVertex& V : Bd->ProcVertexBuffer)
					if (V.UV1.X > -20000.f) { ++Glowing; break; }
		}
		if (Plates != Want || Beads != Want)
			return Fail(TEXT("drawn"), FString::Printf(TEXT("%d plates and %d weld beads drawn (want %d of each)"), Plates, Beads, Want));
		if (Glowing == 0) return Fail(TEXT("drawn"), TEXT("no bead carries the time it was laid: it can't glow and cool"));
		Pass(FString::Printf(TEXT("drawn (%d plates draped on the door, each welded round with a rippled bead; %d still cooling)"), Plates, Glowing));
		Next();
		return;
	}
	case 10:   // the torch's lead won't reach 10 m off
	{
		if (StepAge < 0.2)
		{
			if (Welder->TorchHolder() != P) H->ServerTakeTorch(Welder.Get());
			StandPlayer(Welder->TorchHook() + FVector(1000, 0, 0), 180.f);
			return;
		}
		if (StepAge < 1.0) return;
		if (Welder->TorchHolder())
			return Fail(TEXT("lead"), FString::Printf(TEXT("the torch stayed in hand %.1f m from the welder's hook (lead %.1f m; them at %s, the hook at %s, the cart at %s, in use %s, ticking %s)"),
				FVector::Dist(P->GetActorLocation(), Welder->TorchHook()) / 100.0, UDIWeldSubsystem::Tune().TorchLeadCm / 100.0, *P->GetActorLocation().ToCompactString(),
				*Welder->TorchHook().ToCompactString(), Welder->CartOf() ? *Welder->CartOf()->GetActorLocation().ToCompactString() : TEXT("none"),
				Welder->IsInUse() ? TEXT("yes") : TEXT("no"), Welder->IsActorTickEnabled() ? TEXT("yes") : TEXT("no")));
		if (K && !K->HandsBusyWith().IsNone()) return Fail(TEXT("lead"), TEXT("their hands are still busy"));
		Pass(TEXT("lead (10 m off, the torch hangs back on the welder)"));
		Quit();
		return;
	}
	default:
		return;
	}
}
