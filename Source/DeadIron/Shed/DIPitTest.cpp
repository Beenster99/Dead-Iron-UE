#include "Shed/DIPitTest.h"
#include "Upgrades/DIUpgradeSubsystem.h"

#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/LightComponent.h"
#include "DeadIron.h"
#include "Engine/DecalActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Ground/RutPatch.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Map/DIEstate.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedLights.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Map/EstateGround.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

namespace DIPitTestDetail
{
const TCHAR* TestName = TEXT("pit");
constexpr double MostSeconds = 180.0;
const FName PitTag(TEXT("DIShedPit"));
const FName StepsTag(TEXT("DIPitSteps"));
const FName WorkTag(TEXT("DIPitWork"));
const FName PaintTag(TEXT("DIFloorPaint"));
// What the layout builds (Data/Shed/layout.json "pit", Tools/shed/bays.py): 4 walls, the floor, 7 steps.
constexpr int32 LeastBlocks = 12;
} // namespace DIPitTestDetail
using namespace DIPitTestDetail;

ADIPitTest::ADIPitTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADIPitTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIPitTest"))) return;
	for (TActorIterator<ADIPitTest> It(World); It; ++It) return;
	World->SpawnActor<ADIPitTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] pit check started on %s"), *World->GetMapName());
}

ADICharacter* ADIPitTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

void ADIPitTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestName, *S); }

void ADIPitTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestName, *S, *Why);
	Quit();
}

void ADIPitTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestName); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIPitTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADIPitTest::StandPlayer(const FVector& At, float Yaw)
{
	ADICharacter* P = Player();
	if (!P) return;
	const float Half = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	P->SetActorLocationAndRotation(FVector(At.X, At.Y, At.Z + Half + 2.f), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = P->GetController()) C->SetControlRotation(FRotator(0.f, Yaw, 0.f));
}

float ADIPitTest::FeetZ() const
{
	const ADICharacter* P = Player();
	if (!P) return 0.f;
	const float Half = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	return float(P->GetActorLocation().Z) - Half;
}

ADITruck* ADIPitTest::TruckOverPit() const
{
	UDITruckSubsystem* T = UDITruckSubsystem::Get(this);
	if (!T || !Work.IsValid()) return nullptr;
	ADITruck* Best = nullptr;
	double BestD = 400.0;
	for (ADITruck* Tr : T->All())
	{
		if (!IsValid(Tr)) continue;
		const double D = FVector::Dist2D(Tr->GetActorLocation(), Work->GetActorLocation());
		if (D < BestD) Best = Tr, BestD = D;
	}
	return Best;
}

void ADIPitTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	if (GetWorld()->GetTimeSeconds() > MostSeconds)
	{
		Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
		return;
	}
	UWorld* W = GetWorld();
	ADICharacter* P = Player();
	switch (Step)
	{
	case 0:   // settle: the level, the player, the truck
		if (StepAge < 8.0 || !P) return;
		if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this))
			for (const TCHAR* Id : {TEXT("inspection_pit")})
			{
				FString Say;
				U->HostGrant(Id, Say);   // (a shed upgrade: bought first, as a team would)
			}
		Next();
		return;
	case 1:   // built
	{
		int32 Blocks = 0, Lamps = 0, Paint = 0;
		FBox Pit(ForceInit);
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			if (It->ActorHasTag(PitTag))
			{
				++Blocks;
				Pit += It->GetComponentsBoundingBox(true);
			}
			if (It->ActorHasTag(StepsTag)) Steps = *It;
			if (It->ActorHasTag(WorkTag)) Work = *It;
			if (const ADecalActor* D = Cast<ADecalActor>(*It))
				if (D->ActorHasTag(PaintTag))
				{
					if (!D->GetDecal() || !D->GetDecal()->GetDecalMaterial()) return Fail(TEXT("built"), FString::Printf(TEXT("%s has no paint (run Tools/shed/ue_shed.py)"), *D->GetActorNameOrLabel()));
					++Paint;
				}
		}
		if (Blocks < LeastBlocks) return Fail(TEXT("built"), FString::Printf(TEXT("%d pit blocks (tagged DIShedPit), not %d: this map's shed has no pit (run Tools/shed/ue_shed.py)"), Blocks, LeastBlocks));
		if (!Steps.IsValid() || !Work.IsValid()) return Fail(TEXT("built"), TEXT("no DIPitSteps or DIPitWork spot"));
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			if (!It->ActorHasTag(ADIShedLights::LampTag) || !Pit.ExpandBy(10.0).IsInside(It->GetActorLocation())) continue;
			TArray<ULightComponent*> L;
			It->GetComponents<ULightComponent>(L);
			Lamps += L.Num();
		}
		if (Lamps < 2) return Fail(TEXT("built"), FString::Printf(TEXT("%d lamps in the pit, not 2"), Lamps));
		if (Paint < 5) return Fail(TEXT("built"), FString::Printf(TEXT("%d painted lines and edges (decals tagged DIFloorPaint), expected the bays' and the pit's"), Paint));
		FloorZ = float(Steps->GetActorLocation().Z);
		PitZ = float(Work->GetActorLocation().Z);
		if (FloorZ - PitZ < 120.f) return Fail(TEXT("built"), FString::Printf(TEXT("the pit is only %.0f cm deep"), FloorZ - PitZ));
		Pass(FString::Printf(TEXT("built (%d blocks, %d lamps, %d painted, %.0f cm deep)"), Blocks, Lamps, Paint, FloorZ - PitZ));
		Next();
		return;
	}
	case 2:   // open: nothing but its own floor in it
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPitTestOpen), false);
		if (P) Q.AddIgnoredActor(P);
		if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this))
			for (ADITruck* Tr : T->All()) Q.AddIgnoredActor(Tr);
		const FVector At = Work->GetActorLocation();
		if (!W->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, FloorZ + 150.0), FVector(At.X, At.Y, PitZ - 200.0), ECC_WorldStatic, Q))
			return Fail(TEXT("open"), TEXT("nothing under the pit: no floor"));
		const AActor* A = Hit.GetActor();
		if (FMath::Abs(Hit.ImpactPoint.Z - PitZ) > 3.0)
			return Fail(TEXT("open"), FString::Printf(TEXT("%s fills the pit %.0f cm over its floor (the map's ground not cut away? re-run Tools/map/make_terrain.py and the estate builder)"),
				A ? *A->GetActorNameOrLabel() : TEXT("something"), Hit.ImpactPoint.Z - PitZ));
		if (!A || !A->ActorHasTag(PitTag)) return Fail(TEXT("open"), FString::Printf(TEXT("the pit's floor is %s, not its own concrete"), A ? *A->GetActorNameOrLabel() : TEXT("nothing")));
		// Nothing drawn over it either: the rut patch draws the ground round the player (no collision, so the
		// trace can't see it) and filled the pit to the floor in 0.5.0. The map's ground says where it may draw.
		if (const ADIEstate* E = ADIEstate::Find(this))
			if (const DeadIronSim::FEstateGround* G = E->Ground())
			{
				const double Sx = At.X / 100.0, Sz = At.Y / 100.0;
				if (!G->InHole(Sx, Sz)) return Fail(TEXT("open"), TEXT("the ground's rut patch is drawn over the pit (no hole in the map's ground there: ADIEstate didn't find the DIShedPit blocks)"));
			}
		// The patch leaves its holes through its material's mask: drawn with the engine's checker (0.5.1, when the
		// ground's materials didn't compile) or an opaque material it fills the pit flush with the floor anyway.
		const UMaterial* Checker = UMaterial::GetDefaultMaterial(MD_Surface);
		for (TActorIterator<ARutPatch> It(W); It; ++It)
		{
			const UMaterialInstanceDynamic* M = It->PatchMaterial();
			if (!M) continue;   // (never shown without its material)
			UMaterial* Base = const_cast<UMaterialInstanceDynamic*>(M)->GetBaseMaterial();
			if (!Base || Base == Checker)
				return Fail(TEXT("open"), TEXT("the ground's rut patch draws the engine's grey checker, which can't leave the pit's hole: it fills the pit to the floor (Tools/ue_build_ground.py's M_GroundPatch)"));
			if (Base->GetBlendMode() != BLEND_Masked)
				return Fail(TEXT("open"), FString::Printf(TEXT("the ground's rut patch material %s isn't masked, so it can't leave the pit's hole: it fills the pit to the floor"), *Base->GetName()));
		}
		// And the map's own ground round the shed has its material, not the checker.
		const FBox Pit(FVector(At.X - 100.0, At.Y - 100.0, PitZ - 10.0), FVector(At.X + 100.0, At.Y + 100.0, FloorZ + 10.0));
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			TInlineComponentArray<UPrimitiveComponent*> Comps(*It);
			for (UPrimitiveComponent* C : Comps)
			{
				if (!C || !C->IsVisible() || !C->ComponentHasTag(TEXT("DIEstateGround")) || !C->Bounds.GetBox().Intersect(Pit)) continue;
				for (int32 i = 0; i < FMath::Max(1, C->GetNumMaterials()); i++)
				{
					UMaterialInterface* M = C->GetMaterial(i);
					if (!M || M->GetBaseMaterial() == Checker)
						return Fail(TEXT("open"), FString::Printf(TEXT("the map's ground by the pit (%s) draws the engine's grey checker"), *(*It)->GetActorNameOrLabel()));
				}
			}
		}
		Pass(TEXT("open"));
		Next();
		return;
	}
	case 3:   // truck: hers over the pit, or order one
		Truck = TruckOverPit();
		if (!Truck.IsValid())
		{
			FString Why;
			if (!UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why)) return Fail(TEXT("truck"), TEXT("no truck in the bay and none could be ordered: ") + Why);
		}
		Next();
		return;
	case 4:
	{
		if (StepAge < 4.0) return;
		Truck = TruckOverPit();
		if (!Truck.IsValid()) return Fail(TEXT("truck"), TEXT("no truck stands over the pit"));
		const FRotator R = Truck->GetActorRotation();
		if (FMath::Abs(R.Pitch) > 3.f || FMath::Abs(R.Roll) > 3.f)
			return Fail(TEXT("truck"), FString::Printf(TEXT("she leans over the pit (pitch %.1f, roll %.1f): a wheel in it?"), R.Pitch, R.Roll));
		Pass(TEXT("truck"));
		// Down: at the top of the steps, crouched (her axles hang lower than a standing person in the pit).
		StandPlayer(Steps->GetActorLocation(), Steps->GetActorRotation().Yaw);
		P->Crouch();
		Next();
		return;
	}
	case 5:   // down the steps
	{
		if (StepAge < 0.3) return;
		const FVector Fwd = Steps->GetActorRotation().Vector();
		const float Along = float(FVector::DotProduct(P->GetActorLocation() - Steps->GetActorLocation(), Fwd));
		const float Need = float(FVector::DotProduct(Work->GetActorLocation() - Steps->GetActorLocation(), Fwd));
		if (FMath::Abs(FeetZ() - PitZ) < 5.f && Along > Need - 40.f)
		{
			Pass(FString::Printf(TEXT("down (feet on the pit floor, %.0f cm under the shed's, in %.1f s)"), FloorZ - FeetZ(), StepAge));
			Next();
			return;
		}
		if (StepAge > 12.0)
		{
			// Name what stops them: the capsule swept on 40 cm.
			FString What = TEXT("nothing in the way");
			if (const UCapsuleComponent* Cap = P->GetCapsuleComponent())
			{
				FHitResult Hit;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPitTestDown), false, P);
				const FVector From = P->GetActorLocation();
				if (W->SweepSingleByChannel(Hit, From, From + Fwd * 40.0, FQuat::Identity, ECC_Pawn, Cap->GetCollisionShape(), Q) && Hit.GetActor())
					What = FString::Printf(TEXT("blocked by %s (%s) %.0f cm over the shed's floor"), *Hit.GetActor()->GetActorNameOrLabel(),
						Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("?"), Hit.ImpactPoint.Z - FloorZ);
			}
			return Fail(TEXT("down"), FString::Printf(TEXT("after 12 s the player is %.0f cm along and %.0f cm under the floor, %s"), Along, FloorZ - FeetZ(), *What));
		}
		if (Along < Need) P->AddMovementInput(Fwd, 1.f);
		return;
	}
	case 6:   // under her: stand up, look up
	{
		P->UnCrouch();
		if (StepAge < 0.5) return;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPitTestUnder), false, P);
		FVector Eye;
		FRotator Look;
		P->GetActorEyesViewPoint(Eye, Look);
		if (!W->LineTraceSingleByChannel(Hit, Eye, Eye + FVector(0, 0, 160), ECC_Visibility, Q) || !Cast<ADITruck>(Hit.GetActor()))
		{
			// Her underside may be in collision's own channel only: any of her within 1.6 m straight up.
			TArray<FHitResult> Hits;
			W->LineTraceMultiByObjectType(Hits, Eye, Eye + FVector(0, 0, 160), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), Q);
			const bool bHer = Hits.ContainsByPredicate([](const FHitResult& H) { return Cast<ADITruck>(H.GetActor()) != nullptr; });
			if (!bHer) return Fail(TEXT("under"), FString::Printf(TEXT("looking up from the pit (eye %.0f cm under the floor%s) doesn't meet her within 1.6 m"),
				FloorZ - Eye.Z, P->bIsCrouched ? TEXT(", still crouched") : TEXT("")));
		}
		Pass(FString::Printf(TEXT("under (eye %.0f cm %s the shed's floor, %s)"), FMath::Abs(FloorZ - Eye.Z), Eye.Z < FloorZ ? TEXT("under") : TEXT("over"),
			P->bIsCrouched ? TEXT("crouched: her underside is low here") : TEXT("standing")));
		// Out: turned round, crouched again, back to the steps and up.
		P->Crouch();
		const float Back = Steps->GetActorRotation().Yaw + 180.f;
		P->SetActorRotation(FRotator(0.f, Back, 0.f));
		if (AController* C = P->GetController()) C->SetControlRotation(FRotator(0.f, Back, 0.f));
		Next();
		return;
	}
	case 7:   // out up the steps
	{
		if (StepAge < 0.3) return;
		const FVector Fwd = Steps->GetActorRotation().Vector();
		const float Along = float(FVector::DotProduct(P->GetActorLocation() - Steps->GetActorLocation(), Fwd));
		if (FMath::Abs(FeetZ() - FloorZ) < 5.f && Along < 10.f)
		{
			P->UnCrouch();
			Pass(FString::Printf(TEXT("out (back on the shed's floor in %.1f s)"), StepAge));
			Quit();
			return;
		}
		if (StepAge > 14.0)
			return Fail(TEXT("out"), FString::Printf(TEXT("after 14 s the player is %.0f cm along and %.0f cm under the floor (can't climb out)"), Along, FloorZ - FeetZ()));
		P->AddMovementInput(-Fwd, 1.f);
		return;
	}
	default:
		Quit();
		return;
	}
}
