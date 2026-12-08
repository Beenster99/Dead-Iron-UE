#include "Gear/DIGearTest.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "DeadIron.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Gear/DICarryHands.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/Gear.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Upgrades/Upgrades.h"

namespace DIGearTestDetail
{
const TCHAR* TestTag = TEXT("gear");
constexpr double MostSeconds = 180.0;
} // namespace DIGearTestDetail
using namespace DIGearTestDetail;

ADIGearTest::ADIGearTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADIGearTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIGearTest"))) return;
	for (TActorIterator<ADIGearTest> It(World); It; ++It) return;
	World->SpawnActor<ADIGearTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] gear check started"));
}

ADICharacter* ADIGearTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDICarryHands* ADIGearTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDICarryHands>() : nullptr;
}

void ADIGearTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADIGearTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADIGearTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIGearTest::Next()
{
	Step++;
	StepAge = 0.0;
	bTapped = false;
}

void ADIGearTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIGearTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

bool ADIGearTest::LookAt(AActor* A, float Dist)
{
	ADICharacter* P = Player();
	if (!P || !A) return false;
	NoRoom.Reset();
	FVector Mid, Half;
	A->GetActorBounds(false, Mid, Half);
	// From whichever side has room to stand (the four ways round it).
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	for (int32 Pass2 = 0; Pass2 < 2; ++Pass2)   // (a side it can be seen from first; then any with room)
	for (const FVector Dir : {FVector(0, 1, 0), FVector(0, -1, 0), FVector(1, 0, 0), FVector(-1, 0, 0)})
	{
		const FVector Stand(Mid.X + Dir.X * (Dist + FMath::Max(Half.X, Half.Y)), Mid.Y + Dir.Y * (Dist + FMath::Max(Half.X, Half.Y)), Mid.Z - Half.Z + HalfH + 2.f);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIGearTestStand), false, P);
		TArray<FOverlapResult> In;
		if (GetWorld()->OverlapMultiByChannel(In, Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfH - 5.f), Q))
		{
			// (Every side's first blocker, with its mesh: which prop, not only its actor's name.)
			if (Pass2 == 0 && In.Num() > 0 && In[0].GetActor())
			{
				const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(In[0].GetComponent());
				NoRoom += FString::Printf(TEXT("%s%s [%s%s] at %s"), NoRoom.IsEmpty() ? TEXT("") : TEXT("; "), *In[0].GetActor()->GetName(),
					SM && SM->GetStaticMesh() ? *SM->GetStaticMesh()->GetName() : TEXT("?"), In[0].GetActor() == A ? TEXT(", itself") : TEXT(""), *Stand.ToCompactString());
				if (Dir.X < -0.5) NoRoom += FString::Printf(TEXT("; its box %s"), *FBox(Mid - Half, Mid + Half).ToString());
			}
			continue;
		}
		// And it can be seen from there (0.4.0: a side behind the shed's wall had room to stand, but the wall was in the way).
		const FVector Eye = Stand + FVector(0, 0, HalfH * 0.8f);
		FHitResult Sight;
		if (Pass2 == 0 && GetWorld()->LineTraceSingleByChannel(Sight, Eye, Mid, ECC_Visibility, Q) && Sight.GetActor() != A) continue;
		const FRotator Look = (Mid - Eye).Rotation();
		P->SetActorLocationAndRotation(Stand, FRotator(0.f, Look.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = P->GetController()) C->SetControlRotation(Look);
		return true;
	}
	return false;
}

// What the look meets instead, and which area has it (for a failure's line).
FString ADIGearTest::LookMeets(const AActor* A) const
{
	ADICharacter* P = Player();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	if (!PC) return TEXT("no controller");
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIGearTestSeen), false, P);
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Look.Vector() * 300.f, ECC_Visibility, Q);
	const UDIKitComponent* K = UDIKitComponent::Of(P);
	const UDICarryHands* H = P->FindComponentByClass<UDICarryHands>();
	return FString::Printf(TEXT("the look meets %s at %.0f cm, the look is claimed by %s, the hands see %s, it is %s"),
		bHit && Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("nothing"), bHit ? Hit.Distance : 0.f,
		K ? *K->ClaimedBy().ToString() : TEXT("-"), H && H->At() ? *H->At()->GetName() : TEXT("nothing"), A ? *A->GetName() : TEXT("-"));
}

// The way to face for open floor: of twelve ways round, the first with nothing in a strip 0.6 to 2.4 m ahead
// as wide as the carried thing (its own box, on the floor's plane); else the way they face.
float ADIGearTest::OpenYaw(const AActor* Thing) const
{
	ADICharacter* P = Player();
	const UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	if (!P || !G || !Thing) return 0.f;
	const FBox B = G->BoxOf(Thing);
	const FVector S = Thing->GetActorScale3D().GetAbs();
	const double Half = FMath::Max(B.GetExtent().X * S.X, B.GetExtent().Y * S.Y) + 10.0;
	const double Tall = B.GetExtent().Z * S.Z;
	const FVector Feet = P->GetActorLocation() - FVector(0.0, 0.0, P->GetSimpleCollisionHalfHeight());
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIGearTestOpen), false, P);
	Q.AddIgnoredActor(Thing);
	const float Was = float(P->GetActorRotation().Yaw);
	for (int32 i = 0; i < 12; ++i)
	{
		const float Yaw = Was + 180.f + 30.f * float((i % 2) ? (i + 1) / 2 : -(i / 2));
		const FQuat Turn = FRotator(0.0, Yaw, 0.0).Quaternion();
		const FVector Ahead = Turn.GetForwardVector();
		const FVector Centre = Feet + Ahead * 150.0 + FVector(0.0, 0.0, Tall + 5.0);
		if (GetWorld()->OverlapBlockingTestByChannel(Centre, Turn, ECC_PhysicsBody, FCollisionShape::MakeBox(FVector(90.0 + Half, Half, Tall)), Q)) continue;
		return Yaw;
	}
	return Was + 180.f;
}

// What the square's box meets (for the failure line).
FString ADIGearTest::InTheSquare(const AActor* Thing) const
{
	ADICharacter* P = Player();
	const UDICarryHands* H = P ? P->FindComponentByClass<UDICarryHands>() : nullptr;
	const UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	if (!H || !G || !Thing) return TEXT("-");
	const FDICarryPlace& Sq = H->Square();
	const FBox B = G->BoxOf(Thing);
	const FVector S = Thing->GetActorScale3D().GetAbs();
	const FVector Ext = B.GetExtent() * S;
	const FVector Half(FMath::Max(2.0, Ext.X * 0.9), FMath::Max(2.0, Ext.Y * 0.9), FMath::Max(2.0, Ext.Z * 0.9));
	const FVector Centre = Sq.ActorAt.GetLocation() + Sq.ActorAt.GetRotation().RotateVector(B.GetCenter() * S) + FVector(0.0, 0.0, 3.0);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIGearTestSquare), false, P);
	Q.AddIgnoredActor(Thing);
	TArray<FOverlapResult> In;
	GetWorld()->OverlapMultiByChannel(In, Centre, Sq.ActorAt.GetRotation(), ECC_PhysicsBody, FCollisionShape::MakeBox(Half), Q);
	FString Out;
	for (const FOverlapResult& O : In)
		if (O.bBlockingHit && O.GetActor()) Out += (Out.IsEmpty() ? TEXT("") : TEXT(", ")) + O.GetActor()->GetName();
	return FString::Printf(TEXT("at %s, foot %s, in it: %s"), *Sq.ActorAt.GetLocation().ToCompactString(), *Sq.Foot.ToCompactString(), Out.IsEmpty() ? TEXT("nothing") : *Out);
}

bool ADIGearTest::OnFloor(const AActor* A, FString& Why) const
{
	const FRotator R = A->GetActorRotation();
	if (FMath::Abs(R.Pitch) > 2.f || FMath::Abs(R.Roll) > 2.f)
	{
		Why = FString::Printf(TEXT("it leans (pitch %.1f, roll %.1f)"), R.Pitch, R.Roll);
		return false;
	}
	FVector Mid, Half;
	A->GetActorBounds(false, Mid, Half);
	const FVector Foot(Mid.X, Mid.Y, Mid.Z - Half.Z);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIGearTestFloor), true, A);
	if (ADICharacter* P = Player()) Q.AddIgnoredActor(P);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Foot + FVector(0, 0, 10), Foot - FVector(0, 0, 200), ECC_Visibility, Q))
	{
		Why = TEXT("nothing under it");
		return false;
	}
	const float Gap = float(Hit.Distance) - 10.f;
	if (Gap > 3.f || Gap < -3.f)
	{
		Why = FString::Printf(TEXT("its bottom is %.1f cm off what's under it"), Gap);
		return false;
	}
	return true;
}

void ADIGearTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	// Taps: the key let up a few frames after it went down.
	for (int32 i = Taps.Num() - 1; i >= 0; --i)
		if (--Taps[i].Value <= 0)
		{
			Key(Taps[i].Key, false);
			Taps.RemoveAt(i);
		}
	if (GetWorld()->GetTimeSeconds() > MostSeconds) return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
	UDIGearSubsystem* G = UDIGearSubsystem::Get(this);
	ADICharacter* P = Player();
	UDICarryHands* H = Hands();
	UDIKitComponent* K = UDIKitComponent::Of(P);
	switch (Step)
	{
	case 0:   // settle; the shed's equipment shown (every upgrade the team could own)
	{
		if (StepAge < 2.0 || !G || !P || !H || !K) return;
		if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this))
			for (int32 Pass2 = 0; Pass2 < 3; ++Pass2)
				for (const DeadIronUpgrades::FUpgrade& Up : UDIUpgradeSubsystem::Catalogue().All())
				{
					FString Say;
					U->HostGrant(UTF8_TO_TCHAR(Up.Id.c_str()), Say);
				}
		Next();
		return;
	}
	case 1:   // found
	{
		if (StepAge < 1.0) return;
		int32 N = 0;
		for (AActor* A : G->All())
		{
			const DeadIronGear::Kind* Kd = G->KindOf(A);
			if (!Kd) continue;
			++N;
			const bool bStand = Kd->Prop == "axle_stand";
			if (Kd->Move == DeadIronGear::EMove::Carry && (!Carried.IsValid() || bStand)) Carried = A;
			if (Kd->Move == DeadIronGear::EMove::Push && (!Pushed.IsValid() || Kd->Prop == "metal_tool_chest")) Pushed = A;
		}
		if (!Carried.IsValid()) return Fail(TEXT("found"), FString::Printf(TEXT("nothing to carry among %d pieces"), N));
		if (!Pushed.IsValid()) return Fail(TEXT("found"), FString::Printf(TEXT("nothing to push among %d pieces"), N));
		Pass(FString::Printf(TEXT("found (%d pieces; carrying the %s, pushing the %s)"), N, *G->Label(Carried.Get()), *G->Label(Pushed.Get())));
		if (!LookAt(Carried.Get(), 70.f)) return Fail(TEXT("pickup"), FString::Printf(TEXT("no room to stand by it (%s)"), *NoRoom));
		Next();
		return;
	}
	case 2:   // pickup: left mouse at it
	{
		if (StepAge < 0.4) return;
		if (!bTapped)
		{
			if (H->At() != Carried.Get()) return Fail(TEXT("pickup"), FString::Printf(TEXT("looking at it, the hands don't see it (%s)"), *LookMeets(Carried.Get())));
			bTapped = true;
			StepAge = 0.4;
			Tap(EDIKey::Work);
			return;
		}
		if (StepAge < 1.2) return;
		if (G->HeldBy(P) != Carried.Get()) return Fail(TEXT("pickup"), TEXT("left mouse didn't pick it up"));
		if (Carried->GetActorEnableCollision()) return Fail(TEXT("pickup"), TEXT("it still collides while carried"));
		if (K->HandsBusyWith() != UDIGearSubsystem::BusyName) return Fail(TEXT("pickup"), TEXT("the kit doesn't know their hands are full"));
		const float Gap = float(FVector::Dist2D(Carried->GetActorLocation(), P->GetActorLocation()));
		if (Gap > 250.f) return Fail(TEXT("pickup"), FString::Printf(TEXT("it's %.0f cm from them, not in their hands"), Gap));
		Pass(TEXT("pickup"));
		// Turn to open floor, looking down a little (0.11.0: turned round, the square fell on the other axle stands).
		const float Open = OpenYaw(Carried.Get());
		if (AController* C = P->GetController()) C->SetControlRotation(FRotator(-25.f, Open, 0.f));
		P->SetActorRotation(FRotator(0.f, Open, 0.f));
		Next();
		return;
	}
	case 3:   // square, and the wheel
	{
		if (StepAge < 0.4) return;
		if (!bTapped)
		{
			if (!H->Square().bShown) return Fail(TEXT("square"), TEXT("no square shown while carrying it"));
			ReachWas = H->Square().Reach;
			bTapped = true;
			StepAge = 0.4;
			Tap(EDIKey::AdjustUp);
			return;
		}
		if (StepAge < 1.0) return;
		if (H->Square().Reach < ReachWas + float(DeadIronGear::ReachStep) - 0.5f && ReachWas < float(DeadIronGear::ReachMax))
			return Fail(TEXT("square"), FString::Printf(TEXT("the wheel didn't move it further (%.0f to %.0f cm)"), ReachWas, H->Square().Reach));
		if (!H->Square().bOk) return Fail(TEXT("square"), FString::Printf(TEXT("the square is red on the open floor (%s)"), *InTheSquare(Carried.Get())));
		Pass(FString::Printf(TEXT("square (reach %.0f cm)"), H->Square().Reach));
		Want = H->Square().ActorAt;
		Tap(EDIKey::Work);
		Next();
		return;
	}
	case 4:   // putdown
	{
		if (StepAge < 1.0) return;
		if (G->HeldBy(P)) return Fail(TEXT("putdown"), TEXT("left mouse didn't put it down"));
		const float Off = float(FVector::Dist(Carried->GetActorLocation(), Want.GetLocation()));
		if (Off > 30.f) return Fail(TEXT("putdown"), FString::Printf(TEXT("it went down %.0f cm from the square"), Off));
		FString Why;
		if (!OnFloor(Carried.Get(), Why)) return Fail(TEXT("putdown"), Why);
		if (!Carried->GetActorEnableCollision()) return Fail(TEXT("putdown"), TEXT("it has no collision put down"));
		if (!K->HandsEmpty()) return Fail(TEXT("putdown"), TEXT("their hands are still busy"));
		Pass(TEXT("putdown"));
		if (!LookAt(Pushed.Get(), 60.f)) return Fail(TEXT("push"), FString::Printf(TEXT("no room to stand by it (%s)"), *NoRoom));
		From = Pushed->GetActorLocation();
		Next();
		return;
	}
	case 5:   // push: one left click takes hold (and it stays held with the button up), walk backwards
	{
		if (StepAge < 0.4) return;
		if (!bTapped)
		{
			if (H->At() != Pushed.Get()) return Fail(TEXT("push"), FString::Printf(TEXT("looking at it, the hands don't see it (%s)"), *LookMeets(Pushed.Get())));
			bTapped = true;
			Tap(EDIKey::Work);
			return;
		}
		if (StepAge < 1.0) return;
		const float Moved = float(FVector::Dist2D(Pushed->GetActorLocation(), From));
		if (!G->IsPushed(Pushed.Get()))
			return Fail(TEXT("push"), Moved < 20.f ? FString(TEXT("one left click didn't take hold of it (or the same click let it go)"))
				: FString::Printf(TEXT("it came %.0f cm, then caught on something and was let go"), Moved));
		// (Walked back only as far as the check needs: b26 walked on 2.5 s and it caught on the shed's things.)
		if (Moved < 110.f)
		{
			P->AddMovementInput(-P->GetActorForwardVector(), 1.f);
			if (StepAge < 4.0) return;
		}
		if (Moved < 100.f) return Fail(TEXT("push"), FString::Printf(TEXT("it came only %.0f cm"), Moved));
		FString Why;
		if (!OnFloor(Pushed.Get(), Why)) return Fail(TEXT("push"), Why);
		Tap(EDIKey::Work);   // (the second click: lets go)
		Pass(FString::Printf(TEXT("push (one click took hold, came %.0f cm)"), Moved));
		Next();
		return;
	}
	case 6:   // ...and the next click leaves it
	{
		if (StepAge < 0.6) return;
		if (G->IsPushed(Pushed.Get())) return Fail(TEXT("push"), TEXT("the second left click didn't let go of it"));
		if (!K->HandsEmpty()) return Fail(TEXT("push"), TEXT("their hands are still busy"));
		// A jerry can in their hands.
		ADIKitItem* I = ADIKitItem::SpawnKind(GetWorld(), TEXT("jerry"), P->GetActorTransform());
		if (!I) return Fail(TEXT("kit"), TEXT("no jerry can"));
		Can = I;
		K->HostTake(I);
		if (AController* C = P->GetController()) C->SetControlRotation(FRotator(-30.f, P->GetActorRotation().Yaw, 0.f));
		Next();
		return;
	}
	case 7:   // kit: left mouse puts it down at its square
	{
		if (StepAge < 0.5) return;
		if (!bTapped)
		{
			if (K->Carrying() != Can.Get()) return Fail(TEXT("kit"), TEXT("the jerry can isn't in their hands"));
			if (!H->Square().bShown) return Fail(TEXT("kit"), TEXT("no square shown while carrying the jerry can"));
			Want = H->Square().ActorAt;
			bTapped = true;
			StepAge = 0.5;
			Tap(EDIKey::Work);
			return;
		}
		if (StepAge < 1.5) return;
		if (K->Carrying()) return Fail(TEXT("kit"), TEXT("left mouse didn't put the jerry can down"));
		const float Off = float(FVector::Dist2D(Can->GetActorLocation(), Want.GetLocation()));
		if (Off > 40.f) return Fail(TEXT("kit"), FString::Printf(TEXT("it went down %.0f cm from its square"), Off));
		Pass(TEXT("kit"));
		Next();
		return;
	}
	case 8:   // save
	{
		const FString Text = G->SaveText();
		const FString Id = Carried->GetFName().ToString();
		if (!Text.Contains(Id)) return Fail(TEXT("save"), FString::Printf(TEXT("the save doesn't name the %s (%s)"), *G->Label(Carried.Get()), *Id));
		const FVector To = Carried->GetActorLocation() + FVector(30.f, 0.f, 0.f);
		G->HostLoad(FString::Printf(TEXT("%s %.1f %.1f %.1f %.2f\n"), *Id, To.X, To.Y, To.Z, Carried->GetActorRotation().Yaw));
		Want = FTransform(To);
		Next();
		return;
	}
	case 9:
	{
		if (StepAge < 0.3) return;
		if (FVector::Dist(Carried->GetActorLocation(), Want.GetLocation()) > 1.f) return Fail(TEXT("save"), TEXT("loading the saved line didn't put it there"));
		Pass(TEXT("save"));
		Quit();
		return;
	}
	default: return;
	}
}
