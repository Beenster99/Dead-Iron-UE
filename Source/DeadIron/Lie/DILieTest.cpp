#include "Lie/DILieTest.h"
#include "Engine/OverlapResult.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Gear/DIGearSubsystem.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Lie/DICreeper.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Lie/Lie.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Upgrades/Upgrades.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

namespace DILieTestDetail
{
const TCHAR* TestTag = TEXT("lie");
constexpr double MostSeconds = 240.0;
} // namespace DILieTestDetail
using namespace DILieTestDetail;

ADILieTest::ADILieTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADILieTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DILieTest"))) return;
	for (TActorIterator<ADILieTest> It(World); It; ++It) return;
	World->SpawnActor<ADILieTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] lying check started"));
}

ADICharacter* ADILieTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

void ADILieTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADILieTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADILieTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADILieTest::Next()
{
	Step++;
	StepAge = 0.0;
	bTapped = false;
}

void ADILieTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADILieTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

FVector ADILieTest::FreeWay(float Dist) const
{
	ADICharacter* P = Player();
	const UCapsuleComponent* Cap = P ? P->GetCapsuleComponent() : nullptr;
	if (!Cap) return FVector::ZeroVector;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DILieTestWay), false, P);
	if (P->LyingOn()) Q.AddIgnoredActor(P->LyingOn());
	const FVector At = P->GetActorLocation() + FVector(0, 0, 2.f);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius(), Cap->GetScaledCapsuleHalfHeight());
	for (int32 i = 0; i < 8; ++i)
	{
		const FVector Dir = FRotator(0.f, P->GetActorRotation().Yaw + 45.f * i, 0.f).Vector();
		if (GetWorld()->SweepTestByChannel(At, At + Dir * Dist, FQuat::Identity, ECC_Pawn, Shape, Q)) continue;
		// (And room to stand up wherever the roll ends along it: 9 Dec, with the bay's Ranger in its place,
		// the roll took them under her and lie:getoff found them unable to get up.)
		const float Stand = GetDefault<ADICharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		const FCollisionShape Up = FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius(), Stand);
		const FVector Feet = At - FVector(0, 0, Cap->GetScaledCapsuleHalfHeight() + 2.f);
		bool bRoom = true;
		// (Every 25 cm from a metre on: checked at half, three quarters and the whole way only, a roll of 2 m
		// on a 3 m way ended under the shed's bench, 9 Dec.)
		for (float D = FMath::Min(100.f, Dist); D <= Dist + 1.f && bRoom; D += 25.f)
			bRoom = !GetWorld()->OverlapBlockingTestByChannel(Feet + Dir * D + FVector(0, 0, Stand + 3.f), FQuat::Identity, ECC_Pawn, Up, Q);
		if (bRoom) return Dir;
	}
	return FVector::ZeroVector;
}

bool ADILieTest::FloorAt(const FVector& At, float& OutZ) const
{
	// What a player stands on (the Pawn channel, as the character movement's floor; Visibility as well,
	// for a floor that only answers that), from 3 m over the point to 6 m under it: build 16's estate shed
	// answered neither from 1.5 m over her bounds' middle ("no floor beside her").
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DILieTestFloor), false, Player());
	if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this))
		for (ADITruck* Tr : T->All()) Q.AddIgnoredActor(Tr);
	if (Creeper.IsValid()) Q.AddIgnoredActor(Creeper.Get());
	for (const ECollisionChannel Ch : {ECC_Pawn, ECC_Visibility})
	{
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 600), Ch, Q))
		{
			OutZ = float(Hit.ImpactPoint.Z);
			return true;
		}
	}
	return false;
}

FVector ADILieTest::TruckMiddle() const
{
	// Her middle across the floor: between her wheels' hubs when she has them (her bounds can take in a
	// lamp's or a cable's reach), else her actor's own place; at her actor's height.
	const ADITruck* T = Truck.Get();
	if (!T) return FVector::ZeroVector;
	FVector Mid, Ext;
	T->GetActorBounds(true, Mid, Ext);
	const FVector At = T->GetActorLocation();
	if (FVector::Dist2D(Mid, At) > 250.f) Mid = At;   // (bounds pulled off her by something far)
	return FVector(Mid.X, Mid.Y, At.Z);
}

float ADILieTest::EyeOverFeet() const
{
	ADICharacter* P = Player();
	const UCameraComponent* Cam = P ? P->FindComponentByClass<UCameraComponent>() : nullptr;
	if (!Cam) return 0.f;
	return float(Cam->GetComponentLocation().Z - (P->GetActorLocation().Z - P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
}

float ADILieTest::StandHalf() const
{
	return GetDefault<ADICharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
}

void ADILieTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	for (int32 i = Taps.Num() - 1; i >= 0; --i)
		if (--Taps[i].Value <= 0)
		{
			Key(Taps[i].Key, false);
			Taps.RemoveAt(i);
		}
	if (GetWorld()->GetTimeSeconds() > MostSeconds) return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
	ADICharacter* P = Player();
	UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	const float Half = P && P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;
	switch (Step)
	{
	case 0:   // settle; the shed's upgrades granted (the creepers show)
	{
		if (StepAge < 3.0 || !P || !G) return;
		if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this))
			for (int32 Pass2 = 0; Pass2 < 3; ++Pass2)
				for (const DeadIronUpgrades::FUpgrade& Up : UDIUpgradeSubsystem::Catalogue().All())
				{
					FString Say;
					U->HostGrant(UTF8_TO_TCHAR(Up.Id.c_str()), Say);
				}
		if (AController* C = P->GetController()) C->SetControlRotation(FRotator(-10.f, P->GetActorRotation().Yaw, 0.f));
		Next();
		return;
	}
	case 1:   // floor
	{
		if (StepAge < 1.0) return;
		if (!bTapped)
		{
			bTapped = true;
			StepAge = 1.0;
			Tap(EDIKey::Lie);
			return;
		}
		if (StepAge < 2.0) return;
		if (!P->IsLying()) return Fail(TEXT("floor"), TEXT("the lie key didn't lie them down"));
		if (P->LyingOn()) return Fail(TEXT("floor"), FString::Printf(TEXT("they lay on the %s, not the floor"), *P->LyingOn()->GetName()));
		if (FMath::Abs(Half - float(DeadIronLie::CapsuleHalf)) > 1.f) return Fail(TEXT("floor"), FString::Printf(TEXT("the capsule's half height is %.0f cm, not %.0f"), Half, float(DeadIronLie::CapsuleHalf)));
		const float Eye = EyeOverFeet();
		if (Eye > 45.f || Eye < 8.f) return Fail(TEXT("floor"), FString::Printf(TEXT("the eyes are %.0f cm over the floor"), Eye));
		Pass(FString::Printf(TEXT("floor (eyes %.0f cm up)"), Eye));
		Way = FreeWay(200.f);
		if (Way.IsZero()) return Fail(TEXT("shuffle"), TEXT("no clear floor round them"));
		From = P->GetActorLocation();
		Next();
		return;
	}
	case 2:   // shuffle
	{
		P->AddMovementInput(Way, 1.f);
		if (StepAge < 2.0) return;
		const float Moved = float(FVector::Dist2D(P->GetActorLocation(), From));
		const float Most = float(DeadIronLie::FloorPace) * 2.0f * 1.3f;
		if (Moved < 40.f) return Fail(TEXT("shuffle"), FString::Printf(TEXT("they moved only %.0f cm in 2 s"), Moved));
		if (Moved > Most) return Fail(TEXT("shuffle"), FString::Printf(TEXT("they went %.0f cm in 2 s: faster than a shuffle"), Moved));
		Pass(FString::Printf(TEXT("shuffle (%.0f cm in 2 s)"), Moved));
		Tap(EDIKey::Lie);
		Next();
		return;
	}
	case 3:   // getup
	{
		if (StepAge < 1.0) return;
		if (P->IsLying()) return Fail(TEXT("getup"), TEXT("the lie key didn't get them up"));
		if (Half < StandHalf() - 2.f) return Fail(TEXT("getup"), FString::Printf(TEXT("the capsule is %.0f cm half high, not standing"), Half));
		Pass(TEXT("getup"));
		// A truck: any there is, or one ordered as a player would.
		UDITruckSubsystem* T = UDITruckSubsystem::Get(this);
		// (The nearest Ranger to them (low enough that there's no standing under her), within 60 m: the last in the list was often a deal truck the director had just
		// stood out on the estate, 600 m off, 9 Dec.)
		if (T)
			for (ADITruck* Tr : T->All())
				if (IsValid(Tr) && Tr->Kind == FName(TEXT("ranger")) && FVector::Dist(Tr->GetActorLocation(), P->GetActorLocation()) < 6000.0 &&
					(!Truck.IsValid() || FVector::Dist(Tr->GetActorLocation(), P->GetActorLocation()) < FVector::Dist(Truck->GetActorLocation(), P->GetActorLocation())))
					Truck = Tr;
		if (!Truck.IsValid())
		{
			FString Why;
			if (!UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why)) return Fail(TEXT("under"), TEXT("no truck, and none could be ordered: ") + Why);
			bOrdered = true;
		}
		Next();
		return;
	}
	case 4:   // under: lie down beside her, then be under her middle (beside her pit, if she is over it)
	{
		if (!Truck.IsValid())
		{
			if (StepAge < 4.0) return;
			if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this))
				for (ADITruck* Tr : T->All())
					if (IsValid(Tr) && Tr->Kind == FName(TEXT("ranger")) && FVector::Dist(Tr->GetActorLocation(), P->GetActorLocation()) < 6000.0 &&
						(!Truck.IsValid() || FVector::Dist(Tr->GetActorLocation(), P->GetActorLocation()) < FVector::Dist(Truck->GetActorLocation(), P->GetActorLocation())))
						Truck = Tr;
			if (!Truck.IsValid()) return Fail(TEXT("under"), TEXT("the truck ordered never came"));
		}
		if (StepAge < (bOrdered ? 6.0 : 1.0)) return;
		if (StepAge < (bOrdered ? 6.1 : 1.1))
		{
			UE_LOG(LogDeadIron, Display, TEXT("lie test: under %s (%s), %.0f m from them, at %s"), *Truck->GetName(), *Truck->Kind.ToString(),
				FVector::Dist(Truck->GetActorLocation(), P->GetActorLocation()) / 100.0, *Truck->GetActorLocation().ToCompactString());
		}
		if (!bTapped)
		{
			// Beside her, on whichever side has floor and room to stand (3 m off her middle, nearer if need be).
			const FVector Mid = TruckMiddle();
			// (Across her: her actor's X. Her nose is her actor's -Y, so its right vector runs along her, and on
			// a Ranger stood over the bay's pit "65 cm off her middle" put them down in the pit, where there is
			// room to stand, 9 Dec.)
			const FVector Side = Truck->GetActorForwardVector().GetSafeNormal2D();
			bool bStood = false;
			for (const float Off : {300.f, -300.f, 250.f, -250.f, 350.f, -350.f, 200.f, -200.f})
			{
				const FVector By = Mid + Side * Off;
				float Z;
				if (!FloorAt(By, Z)) Z = float(P->GetActorLocation().Z - Half);   // (the shed's floor is flat: where they stand now)
				const FVector Stand(By.X, By.Y, Z + StandHalf() + 2.f);
				FCollisionQueryParams Q(SCENE_QUERY_STAT(DILieTestBeside), false, P);
				if (GetWorld()->OverlapAnyTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, StandHalf() - 5.f), Q)) continue;
				P->SetActorLocation(Stand, false, nullptr, ETeleportType::TeleportPhysics);
				Way = Off > 0.f ? Side : -Side;
				bStood = true;
				break;
			}
			if (!bStood)
				return Fail(TEXT("under"), FString::Printf(TEXT("no floor with room to stand within 3.5 m either side of her (her middle %s, she stands at %s)"),
					*Mid.ToCompactString(), *Truck->GetActorLocation().ToCompactString()));
			bTapped = true;
			StepAge = bOrdered ? 6.0 : 1.0;
			Tap(EDIKey::Lie);
			return;
		}
		if (StepAge < (bOrdered ? 8.0 : 3.0)) return;
		if (!P->IsLying()) return Fail(TEXT("under"), TEXT("the lie key didn't lie them down beside her"));
		// Under her, 65 cm off her middle on the side they lay down (the pit is 90 cm wide down her middle,
		// when she is over it); sliding out the same way.
		const FVector Under = TruckMiddle() + Way * 65.f;
		float Z;
		if (!FloorAt(Under, Z)) Z = float(P->GetActorLocation().Z - Half);   // (the shed's floor is flat: where they lie now)
		P->SetActorLocation(FVector(Under.X, Under.Y, Z + Half + 1.f), false, nullptr, ETeleportType::TeleportPhysics);
		Next();
		return;
	}
	case 5:   // under: no room, and the key doesn't get them up
	{
		if (StepAge < 0.5) return;
		if (!bTapped)
		{
			if (P->RoomToStand())
			{
				// (What of hers is near them, for whoever reads the log: her boxes for people on foot and where they are.)
				const FVector At = P->GetActorLocation();
				UE_LOG(LogDeadIron, Display, TEXT("lie test: room to stand at %s; she is at %s turned %s, bounds middle %s"), *At.ToCompactString(),
					*Truck->GetActorLocation().ToCompactString(), *Truck->GetActorRotation().ToCompactString(), *TruckMiddle().ToCompactString());
				TArray<UPrimitiveComponent*> Prims;
				Truck->GetComponents<UPrimitiveComponent>(Prims);
				for (const UPrimitiveComponent* C : Prims)
				{
					if (!C || C->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block) continue;
					const FBox B = C->Bounds.GetBox();
					if (B.ComputeSquaredDistanceToPoint(At) > FMath::Square(300.0)) continue;
					UE_LOG(LogDeadIron, Display, TEXT("lie test:   %s (%s) %s..%s"), *C->GetName(), C->IsCollisionEnabled() ? TEXT("on") : TEXT("off"),
						*B.Min.ToCompactString(), *B.Max.ToCompactString());
				}
				return Fail(TEXT("under"), TEXT("under her middle, there is room to stand"));
			}
			bTapped = true;
			StepAge = 0.5;
			Tap(EDIKey::Lie);
			return;
		}
		if (StepAge < 1.5) return;
		if (!P->IsLying()) return Fail(TEXT("under"), TEXT("the lie key got them up under her"));
		Pass(TEXT("under"));
		From = P->GetActorLocation();
		Next();
		return;
	}
	case 6:   // slideout: sideways until there is room
	{
		if (!P->RoomToStand())
		{
			if (StepAge > 8.0) return Fail(TEXT("slideout"), FString::Printf(TEXT("still no room after %.0f cm"), FVector::Dist2D(P->GetActorLocation(), From)));
			P->AddMovementInput(Way, 1.f);
			return;
		}
		if (!bTapped)
		{
			bTapped = true;
			StepAge = 0.0;
			Tap(EDIKey::Lie);
			return;
		}
		if (StepAge < 1.0) return;
		if (P->IsLying()) return Fail(TEXT("slideout"), TEXT("out from under her, the lie key didn't get them up"));
		Pass(FString::Printf(TEXT("slideout (%.0f cm)"), FVector::Dist2D(P->GetActorLocation(), From)));
		Next();
		return;
	}
	case 7:   // creeper: stand by one, look at it, the lie key
	{
		if (!bTapped)
		{
			for (AActor* A : FDICreeper::All(this))
				if (FDICreeper::Free(A)) { Creeper = A; break; }
			if (!Creeper.IsValid()) return Fail(TEXT("creeper"), TEXT("no creeper shows (the upgrade granted)"));
			FVector Mid, Ext;
			Creeper->GetActorBounds(false, Mid, Ext);
			// From a side with room, 80 cm off, looking down at it.
			bool bStood = false;
			for (const FVector Dir : {FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0)})
			{
				const FVector At = Mid + Dir * (FMath::Max(Ext.X, Ext.Y) + 50.f);
				float Z;
				if (!FloorAt(At, Z)) continue;
				const FVector Stand(At.X, At.Y, Z + StandHalf() + 2.f);
				FCollisionQueryParams Q(SCENE_QUERY_STAT(DILieTestStand), false, P);
				if (GetWorld()->OverlapAnyTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, StandHalf() - 5.f), Q)) continue;
				const FVector Eye = Stand + FVector(0, 0, StandHalf() * 0.8f);
				const FRotator Look = (Mid - Eye).Rotation();
				P->SetActorLocationAndRotation(Stand, FRotator(0.f, Look.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
				if (AController* C = P->GetController()) C->SetControlRotation(Look);
				bStood = true;
				break;
			}
			if (!bStood) return Fail(TEXT("creeper"), TEXT("no room to stand by the creeper"));
			bTapped = true;
			StepAge = 0.0;
			return;
		}
		if (StepAge < 0.5) return;
		if (StepAge < 0.6) { Tap(EDIKey::Work); StepAge = 0.6; return; }   // (a left click on its pad: the click rule)
		if (StepAge < 2.0) return;
		if (!P->IsLying()) return Fail(TEXT("creeper"), TEXT("a left click on its pad didn't lie them down on it"));
		if (P->LyingOn() != Creeper.Get()) return Fail(TEXT("creeper"), FString::Printf(TEXT("they lay on %s, not the creeper looked at"), P->LyingOn() ? *P->LyingOn()->GetName() : TEXT("the floor")));
		if (G->RiderOf(Creeper.Get()) != P) return Fail(TEXT("creeper"), TEXT("the gear doesn't know they lie on it"));
		const float Off = float(FVector::Dist2D(Creeper->GetActorLocation(), P->GetActorLocation()));
		if (Off > float(DeadIronLie::FCreeper::Length)) return Fail(TEXT("creeper"), FString::Printf(TEXT("it's %.0f cm from them, not under them"), Off));
		Pass(TEXT("creeper (a left click on its pad)"));
		Way = FreeWay(300.f);
		// (Never less than a second's roll, about 2 m: a 1.5 m way checked, a roll of 2 m ended under the bench.)
		if (Way.IsZero()) Way = FreeWay(240.f);
		if (Way.IsZero()) return Fail(TEXT("roll"), TEXT("no clear floor round the creeper"));
		From = P->GetActorLocation();
		Next();
		return;
	}
	case 8:   // roll
	{
		P->AddMovementInput(Way, 1.f);
		if (StepAge < 1.0) return;
		const float Moved = float(FVector::Dist2D(P->GetActorLocation(), From));
		if (Moved < float(DeadIronLie::FloorPace) * 1.3f) return Fail(TEXT("roll"), FString::Printf(TEXT("they rolled only %.0f cm in 1 s: no faster than a shuffle"), Moved));
		const float Off = float(FVector::Dist2D(Creeper->GetActorLocation(), P->GetActorLocation()));
		if (Off > float(DeadIronLie::FCreeper::Length)) return Fail(TEXT("roll"), FString::Printf(TEXT("the creeper didn't come: it's %.0f cm from them"), Off));
		Pass(FString::Printf(TEXT("roll (%.0f cm in 1 s, the creeper %.0f cm from their middle)"), Moved, Off));
		From = Creeper->GetActorLocation();
		Tap(EDIKey::Lie);
		Next();
		return;
	}
	case 9:   // getoff
	{
		if (StepAge < 1.0) return;
		if (StepAge < 1.1) { From = Creeper->GetActorLocation(); return; }
		if (StepAge < 2.0) return;
		if (P->IsLying())
		{
			// (Whether there was room to stand where they rolled to, and what is over them.)
			const FVector At = P->GetActorLocation();
			TArray<FOverlapResult> Over;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DILieTestOver), false, P);
			Q.AddIgnoredActor(Creeper.Get());
			GetWorld()->OverlapMultiByChannel(Over, At + FVector(0, 0, StandHalf()), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(32.f, StandHalf() - 2.f), Q);
			FString What;
			for (const FOverlapResult& O : Over)
				if (O.bBlockingHit && O.GetComponent())
					What += FString::Printf(TEXT(" %s.%s"), O.GetActor() ? *O.GetActor()->GetActorNameOrLabel() : TEXT("?"), *O.GetComponent()->GetName());
			return Fail(TEXT("getoff"), FString::Printf(TEXT("the lie key didn't get them up off it (at %s, the creeper at %s; %s; over them:%s)"), *At.ToCompactString(),
				*From.ToCompactString(), P->RoomToStand() ? TEXT("room to stand") : TEXT("no room to stand"), What.IsEmpty() ? TEXT(" nothing") : *What));
		}
		if (G->RiderOf(Creeper.Get())) return Fail(TEXT("getoff"), TEXT("the gear still has them on it"));
		if (!FDICreeper::Free(Creeper.Get())) return Fail(TEXT("getoff"), TEXT("it isn't free to lie on or pick up"));
		if (FVector::Dist(Creeper->GetActorLocation(), From) > 2.f) return Fail(TEXT("getoff"), TEXT("it moved after they got off"));
		const FRotator R = Creeper->GetActorRotation();
		if (FMath::Abs(R.Pitch) > 2.f || FMath::Abs(R.Roll) > 2.f) return Fail(TEXT("getoff"), FString::Printf(TEXT("it leans (pitch %.1f, roll %.1f)"), R.Pitch, R.Roll));
		Pass(TEXT("getoff"));
		Quit();
		return;
	}
	default: return;
	}
}
