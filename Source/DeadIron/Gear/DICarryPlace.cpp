#include "Gear/DICarryPlace.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "Gear/Gear.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

const FName FDICarryPlace::ShelfTag(TEXT("DIShelf"));

FBox FDICarryPlace::LocalBox(const AActor* A)
{
	FBox B(ForceInit);
	if (!A) return B;
	const FTransform ToLocal = FTransform(A->GetActorQuat(), A->GetActorLocation(), A->GetActorScale3D()).Inverse();
	TArray<UPrimitiveComponent*> Prims;
	A->GetComponents(Prims);
	for (const UPrimitiveComponent* C : Prims)
	{
		if (!C || !C->IsRegistered() || !C->IsVisible()) continue;
		B += C->CalcBounds(C->GetComponentTransform() * ToLocal).GetBox();
	}
	if (!B.IsValid) B = FBox(FVector(-10.0), FVector(10.0));
	return B;
}

int32 FDICarryPlace::Wheel(const APlayerController* PC)
{
	if (!PC) return 0;
	const bool bUp = FDIKeys::Just(PC, EDIKey::AdjustUp) || FDIKeys::PadJust(PC, EDIKey::AdjustUp);
	const bool bDown = FDIKeys::Just(PC, EDIKey::AdjustDown) || FDIKeys::PadJust(PC, EDIKey::AdjustDown);
	return (bUp ? 1 : 0) - (bDown ? 1 : 0);
}

bool FDICarryPlace::PutDownPressed(const APlayerController* PC)
{
	return PC
		&& (FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work) || FDIKeys::Just(PC, EDIKey::Drop) || FDIKeys::PadJust(PC, EDIKey::Drop));
}

void FDICarryPlace::Update(APawn* P, APlayerController* PC, const AActor* Thing, const FBox& InBox, const FVector& Scale, float KeepYaw, int32 NotchesFurther,
	const TArray<const AActor*>& AlsoIgnore)
{
	bShown = false;
	UWorld* World = P ? P->GetWorld() : nullptr;
	if (!P || !PC || !World || !Thing || !InBox.IsValid) return;
	if (For.Get() != Thing)
	{
		For = Thing;
		Reach = 0.f;
	}
	Reach = float(DeadIronGear::StepReach(Reach, NotchesFurther));
	// Its box scaled (a mirrored prop's too), as it will lie: turned KeepYaw from the way you face.
	Box = FBox(InBox.Min * Scale, InBox.Max * Scale);
	Box = FBox(Box.Min.ComponentMin(Box.Max), Box.Min.ComponentMax(Box.Max));
	const FVector Ext = Box.GetExtent();
	const FVector Mid = Box.GetCenter();
	const double Face = PC->GetControlRotation().Yaw;
	Yaw = float(FRotator::NormalizeAxis(Face + KeepYaw));
	const FQuat Turn = FRotator(0.0, Yaw, 0.0).Quaternion();
	const FVector Flat = FRotator(0.0, Face, 0.0).Vector();
	// How deep it is along the way you face.
	const double K = FMath::DegreesToRadians(double(KeepYaw));
	FaceYaw = float(Face);
	HalfDepth = FMath::Min(150.0, FMath::Abs(FMath::Cos(K)) * Ext.X + FMath::Abs(FMath::Sin(K)) * Ext.Y);
	const double Base = DeadIronGear::SquareAhead(HalfDepth, 0.0);
	double Dist = DeadIronGear::SquareAhead(HalfDepth, Reach);

	FCollisionQueryParams Q(SCENE_QUERY_STAT(DICarryPlace), false, P);
	Q.AddIgnoredActor(Thing);
	for (const AActor* A : AlsoIgnore) Q.AddIgnoredActor(A);
	const FVector Feet = P->GetActorLocation() - FVector(0.0, 0.0, P->GetSimpleCollisionHalfHeight());
	// Pushed out: not through a wall (looked for low down and at waist height).
	if (Dist > Base)
		for (const double H : {30.0, 100.0})
		{
			FHitResult Hit;
			const FVector From = Feet + FVector(0.0, 0.0, H);
			if (World->LineTraceSingleByChannel(Hit, From, From + Flat * (Dist + HalfDepth + 10.0), ECC_Visibility, Q))
				Dist = FMath::Min(Dist, FMath::Max(Base, Hit.Distance - HalfDepth - 2.0));
		}
	FVector At = Feet + Flat * Dist;
	// Looking at a shelf (a shed prop tagged DIShelf: the delivery shelves, the shelves upgrade): on the board
	// you look at, at any height you can reach. Looking down at the floor near you: there (the wheel still
	// moves it further or nearer from it).
	bool bOnShelf = false;
	if (PC->PlayerCameraManager)
	{
		const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
		const FVector Look = PC->PlayerCameraManager->GetCameraRotation().Vector();
		FHitResult Aim;
		const double Far = DeadIronGear::SquareAhead(HalfDepth, DeadIronGear::ReachMax);
		const bool bHit = World->LineTraceSingleByChannel(Aim, Eye, Eye + Look * (Far + 150.0), ECC_Visibility, Q);
		const AActor* Rack = bHit ? Aim.GetActor() : nullptr;
		if (Rack && Rack->ActorHasTag(ShelfTag))
		{
			FVector On = Aim.ImpactPoint;
			bool bBoard = Aim.ImpactNormal.Z > 0.7;
			if (!bBoard)
			{
				// A board's front edge or an upright: the board just behind it.
				FHitResult Under;
				const FVector From = Aim.ImpactPoint + Flat * 12.0 + FVector(0.0, 0.0, 14.0);
				if (World->LineTraceSingleByChannel(Under, From, From - FVector(0.0, 0.0, 40.0), ECC_Visibility, Q) && !Under.bStartPenetrating
					&& Under.GetActor() == Rack && Under.ImpactNormal.Z > 0.7)
				{
					On = Under.ImpactPoint;
					bBoard = true;
				}
			}
			if (bBoard && DeadIronGear::CanReachShelf(On.X - Feet.X, On.Y - Feet.Y, On.Z - Feet.Z))
			{
				At = On;
				bOnShelf = true;
			}
		}
		if (!bOnShelf && bHit && Look.Z < -0.05 && Aim.ImpactNormal.Z > 0.7 && Aim.ImpactPoint.Z < Feet.Z + 60.0)
		{
			const FVector2D Off(Aim.ImpactPoint.X - Feet.X, Aim.ImpactPoint.Y - Feet.Y);
			const double Along = FMath::Clamp(Off.Size() + Reach, Base + DeadIronGear::ReachMin, Far);
			const FVector2D Dir2 = Off.SizeSquared() > 1.0 ? Off.GetSafeNormal() : FVector2D(Flat.X, Flat.Y);
			At = FVector(Feet.X + Dir2.X * Along, Feet.Y + Dir2.Y * Along, Feet.Z);
		}
	}
	// Down onto whatever's under it (a shelf's board is where you looked).
	if (!bOnShelf)
	{
		FHitResult Down;
		const FVector Top(At.X, At.Y, Feet.Z + 120.0);
		At.Z = World->LineTraceSingleByChannel(Down, Top, Top - FVector(0.0, 0.0, 400.0), ECC_Visibility, Q) ? Down.ImpactPoint.Z : Feet.Z;
	}
	bShelf = bOnShelf;
	Foot = At;
	// The actor so its bottom's middle sits on the spot (2 mm proud: never in the floor's plane).
	const FVector Bottom(Mid.X, Mid.Y, Box.Min.Z);
	const FVector Loc = At - Turn.RotateVector(Bottom) + FVector(0.0, 0.0, 0.2);
	ActorAt = FTransform(Turn, Loc, Scale);
	// Room for it there: nothing it would be put down into (her body, another part, someone).
	const FVector Half(FMath::Max(2.0, Ext.X * 0.9), FMath::Max(2.0, Ext.Y * 0.9), FMath::Max(2.0, Ext.Z * 0.9));
	const FVector Centre = Loc + Turn.RotateVector(Mid) + FVector(0.0, 0.0, 3.0);
	bOk = !World->OverlapBlockingTestByChannel(Centre, Turn, ECC_PhysicsBody, FCollisionShape::MakeBox(Half), Q);
	bShown = true;
}

void FDICarryPlace::Draw(UCanvas* Canvas) const
{
	if (!bShown || !Canvas) return;
	// Its floor space, orange where it'll go, red where not (Torque Shed's footprint colours), drawn over
	// everything so it shows behind the thing in your hands.
	const FLinearColor Col = bOk ? FLinearColor(1.f, 0.42f, 0.03f) : FLinearColor(1.f, 0.12f, 0.1f);
	const FQuat Turn = FRotator(0.0, Yaw, 0.0).Quaternion();
	const FVector Ext = Box.GetExtent();
	auto World = [&](double X, double Y) { return Foot + Turn.RotateVector(FVector(X, Y, 1.0)); };
	const FVector C[4] = {World(Ext.X, Ext.Y), World(Ext.X, -Ext.Y), World(-Ext.X, -Ext.Y), World(-Ext.X, Ext.Y)};
	FVector2D S[4];
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector Pr = Canvas->Project(C[I]);
		if (Pr.Z <= 0.0) return;   // (behind you)
		S[I] = FVector2D(Pr.X, Pr.Y);
	}
	for (int32 I = 0; I < 4; ++I) Canvas->K2_DrawLine(S[I], S[(I + 1) % 4], 2.5f, Col);
	// A notch on its far edge, as you face.
	const FVector Away = FRotator(0.0, FaceYaw, 0.0).Vector();
	const FVector Nf = Canvas->Project(Foot + Away * HalfDepth + FVector(0.0, 0.0, 1.0));
	const FVector Nb = Canvas->Project(Foot + Away * (HalfDepth - FMath::Min(10.0, HalfDepth * 0.4)) + FVector(0.0, 0.0, 1.0));
	if (Nf.Z > 0.0 && Nb.Z > 0.0) Canvas->K2_DrawLine(FVector2D(Nf.X, Nf.Y), FVector2D(Nb.X, Nb.Y), 2.5f, Col);
}
