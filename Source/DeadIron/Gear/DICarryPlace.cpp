#include "Gear/DICarryPlace.h"
#include "Engine/OverlapResult.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "Gear/DILoadSpace.h"
#include "Gear/Gear.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitItem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckPhysics.h"
#include "Vehicle/DITruckReach.h"
#include "Workshop/DITeardownComponent.h"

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

FBox FDICarryPlace::KitBox(const ADIKitItem* I)
{
	const UStaticMeshComponent* M = I ? I->MeshComponent() : nullptr;
	if (!M || !M->GetStaticMesh()) return LocalBox(I);
	const FBox Mesh = M->GetStaticMesh()->GetBoundingBox();
	if (M == I->GetRootComponent()) return Mesh;
	return Mesh.TransformBy(FTransform(M->GetRelativeRotation(), M->GetRelativeLocation(), M->GetRelativeScale3D()));
}

void FDICarryPlace::UnderTrucks(const UWorld* World, FCollisionQueryParams& Q)
{
	if (!World) return;
	for (TActorIterator<ADITruck> It(World); It; ++It)
	{
		const UDITruckReach* R = It->FindComponentByClass<UDITruckReach>();
		if (!R || !R->BodyBox()) continue;
		TInlineComponentArray<UStaticMeshComponent*> Meshes(*It);
		for (const UStaticMeshComponent* C : Meshes)
			if (C && C->GetFName() == TEXT("Body")) Q.AddIgnoredComponent(C);
	}
}

bool FDICarryPlace::IntoTruckPart(const UWorld* World, const FVector& Centre, const FQuat& Turn, const FVector& Half)
{
	if (!World) return false;
	const FCollisionShape Shape = FCollisionShape::MakeBox(Half);
	for (TActorIterator<ADITruck> It(World); It; ++It)
	{
		const UDITruckReach* R = It->FindComponentByClass<UDITruckReach>();
		if (!R) continue;
		// (Only a truck near enough to touch it.)
		if (FVector::DistSquared(It->GetActorLocation(), Centre) > FMath::Square(1500.0)) continue;
		TArray<const UBoxComponent*> Boxes;
		R->PartBoxes(Boxes);
		for (const UBoxComponent* B : Boxes)
			if (B->OverlapComponent(Centre, Turn, Shape)) return true;
	}
	return false;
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
	Truck.Reset();
	bRoof = false;
	Where.Reset();
	Note.Reset();
	UWorld* World = P ? P->GetWorld() : nullptr;
	if (!P || !PC || !World || !Thing || !InBox.IsValid) return;
	if (For.Get() != Thing)
	{
		For = Thing;
		Reach = 0.f;
	}
	Reach = float(DeadIronGear::StepReach(Reach, NotchesFurther));
	// Its box scaled (a mirrored prop's too), as it will lie: turned KeepYaw from the way you face.
	SetBox(InBox, Scale);
	// A truck's load floor or roof looked at: the square goes on it.
	{
		FCollisionQueryParams LQ(SCENE_QUERY_STAT(DICarryPlaceLoad), false, P);
		LQ.AddIgnoredActor(Thing);
		for (const AActor* A : AlsoIgnore) LQ.AddIgnoredActor(A);
		if (OntoLoadSpace(P, PC, Scale, KeepYaw, LQ)) return;
	}
	const FVector Ext = Box.GetExtent();
	const FVector Mid = Box.GetCenter();
	const double Face = PC->GetControlRotation().Yaw;
	Yaw = float(FRotator::NormalizeAxis(Face + KeepYaw));
	FQuat Turn = FRotator(0.0, Yaw, 0.0).Quaternion();
	const FVector Flat = FRotator(0.0, Face, 0.0).Vector();
	bool bTooBigForShelf = false;
	// How deep it is along the way you face.
	const double K = FMath::DegreesToRadians(double(KeepYaw));
	FaceYaw = float(Face);
	HalfDepth = FMath::Min(150.0, FMath::Abs(FMath::Cos(K)) * Ext.X + FMath::Abs(FMath::Sin(K)) * Ext.Y);
	const double Base = DeadIronGear::SquareAhead(HalfDepth, 0.0);
	double Dist = DeadIronGear::SquareAhead(HalfDepth, Reach);

	FCollisionQueryParams Q(SCENE_QUERY_STAT(DICarryPlace), false, P);
	Q.AddIgnoredActor(Thing);
	for (const AActor* A : AlsoIgnore) Q.AddIgnoredActor(A);
	// (Under a truck: the floor under her, not the top of the box round all of her; her parts are kept
	// clear of below. The person, 2026-12-02: the drain tub "could not be placed underneath a car, even
	// with it jacked up. This is the ONLY use for it!")
	UnderTrucks(World, Q);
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
		bool bHit = World->LineTraceSingleByChannel(Aim, Eye, Eye + Look * (Far + 150.0), ECC_Visibility, Q);
		// Looking under a truck past her sill or a wheel (the drain tub under her sump plug: the person, 2026-12-02,
		// and build 27's drain:tub, the square stuck 335 cm off): the floor beyond her parts is where you look.
		// (Her wheels and fittings too, actors of their own riding on her: build 28's square still ran 336 cm off.)
		auto OfTruck = [](const AActor* A) {
			for (int32 Up = 0; A && Up < 4; ++Up, A = A->GetAttachParentActor() ? A->GetAttachParentActor() : A->GetOwner())
				if (A->IsA<ADITruck>()) return true;
			return false;
		};
		if (bHit && Look.Z < -0.05 && OfTruck(Aim.GetActor()))
		{
			FCollisionQueryParams Past = Q;
			for (TActorIterator<ADITruck> It(World); It; ++It) Past.AddIgnoredActor(*It);
			FHitResult Floor;
			for (int32 Tries = 0; Tries < 6; ++Tries)
			{
				if (!World->LineTraceSingleByChannel(Floor, Eye, Eye + Look * (Far + 150.0), ECC_Visibility, Past)) break;
				if (!OfTruck(Floor.GetActor()))
				{
					if (Floor.ImpactNormal.Z > 0.7) Aim = Floor;
					break;
				}
				Past.AddIgnoredActor(Floor.GetActor());
			}
		}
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
				// Square to the rack and wholly on the board, clear of its uprights (Sim/Gear OnBoard: put
				// down askew by an upright, a can was thrown out onto the floor as it settled).
				const FBox RackBox = LocalBox(Rack);
				const FTransform RT = Rack->GetActorTransform();
				const FVector RS = RT.GetScale3D().GetAbs();
				const FVector RExt = RackBox.GetExtent() * RS;
				const bool bAlongX = RExt.X >= RExt.Y;
				const FVector AlongDir = RT.GetRotation().RotateVector(bAlongX ? FVector::ForwardVector : FVector::RightVector).GetSafeNormal2D();
				if (!AlongDir.IsNearlyZero())
				{
					const FVector DeepDir(-AlongDir.Y, AlongDir.X, 0.0);
					const FVector RMid = RT.TransformPosition(RackBox.GetCenter());
					const double AlongYaw = FMath::RadiansToDegrees(FMath::Atan2(AlongDir.Y, AlongDir.X));
					const DeadIronGear::ShelfSpot Spot = DeadIronGear::OnBoard(FVector::DotProduct(On - RMid, AlongDir), FVector::DotProduct(On - RMid, DeepDir),
						bAlongX ? RExt.X : RExt.Y, bAlongX ? RExt.Y : RExt.X, Ext.X, Ext.Y, FRotator::NormalizeAxis(Yaw - AlongYaw));
					bTooBigForShelf = !Spot.bFits;
					Yaw = float(FRotator::NormalizeAxis(AlongYaw + Spot.YawToRack));
					Turn = FRotator(0.0, Yaw, 0.0).Quaternion();
					At = FVector(RMid.X + AlongDir.X * Spot.Along + DeepDir.X * Spot.Deep, RMid.Y + AlongDir.Y * Spot.Along + DeepDir.Y * Spot.Deep, On.Z);
				}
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
	bool bTooRough = false;
	double RoughCm = 0.0;
	FCollisionQueryParams Room = Q;
	if (!bOnShelf)
	{
		FHitResult Down;
		const FVector Top(At.X, At.Y, Feet.Z + 120.0);
		At.Z = World->LineTraceSingleByChannel(Down, Top, Top - FVector(0.0, 0.0, 400.0), ECC_Visibility, Q) ? Down.ImpactPoint.Z : Feet.Z;
		// Out on the estate's ground (never flat under a part's footprint): resting on the highest of it under
		// its footprint, the ground left out of the room test, so the grass bank beside the spot doesn't make
		// the square red (the person, 19 Dec 2026: "I should be able to put objects down in the field, I always
		// get a red box"). Anything else there (a rock, a log, another part) still does.
		const auto IsGround = [](const FHitResult& H) {
			const UPrimitiveComponent* C = H.GetComponent();
			return C && (C->ComponentHasTag(DITruckPhysics::TerrainTag) || C->GetCollisionObjectType() == DITruckPhysics::DugGroundChannel);
		};
		if (Down.bBlockingHit && IsGround(Down))
		{
			std::vector<double> Heights{At.Z};
			Room.AddIgnoredComponent(Down.GetComponent());
			const double SpotZ = At.Z;
			for (const double SX : {-0.95, 0.0, 0.95})
				for (const double SY : {-0.95, 0.0, 0.95})
				{
					if (SX == 0.0 && SY == 0.0) continue;
					const FVector Off = Turn.RotateVector(FVector(SX * Ext.X, SY * Ext.Y, 0.0));
					const FVector From(At.X + Off.X, At.Y + Off.Y, FMath::Max(Feet.Z, SpotZ) + 120.0);
					FHitResult G;
					if (!World->LineTraceSingleByChannel(G, From, From - FVector(0.0, 0.0, 400.0), ECC_Visibility, Q)) continue;
					// (Only the ground: something standing on it is for the room test to find.)
					if (!IsGround(G)) continue;
					Heights.push_back(G.ImpactPoint.Z);
					Room.AddIgnoredComponent(G.GetComponent());
				}
			const DeadIronGear::GroundRest Rest = DeadIronGear::RestOnGround(Heights);
			At.Z = Rest.Z;
			bTooRough = !Rest.bOk;
			RoughCm = Rest.Spread;
		}
	}
	bShelf = bOnShelf;
	Foot = At;
	// The actor so its bottom's middle sits on the spot (2 mm proud: never in the floor's plane).
	const FVector Bottom(Mid.X, Mid.Y, Box.Min.Z);
	const FVector Loc = At - Turn.RotateVector(Bottom) + FVector(0.0, 0.0, 0.2);
	ActorAt = FTransform(Turn, Loc, Scale);
	// Room for it there: nothing it would be put down into (her body, another part, someone).
	// (Its own height less a centimetre and a half, from 2.7 cm over the spot: a 48 cm jerry can on a board with
	// 49 cm over it was refused, its box lifted 3 cm into the board above, 0.13.0 playtest.)
	const FVector Half(FMath::Max(2.0, Ext.X * 0.9), FMath::Max(2.0, Ext.Y * 0.9), FMath::Max(2.0, Ext.Z - 1.5));
	const FVector Centre = Loc + Turn.RotateVector(Mid) + FVector(0.0, 0.0, 1.0);
	bOk = !bTooBigForShelf && !bTooRough && !World->OverlapBlockingTestByChannel(Centre, Turn, ECC_PhysicsBody, FCollisionShape::MakeBox(Half), Room)
		&& !IntoTruckPart(World, Centre, Turn, Half);
	WhyNot.Reset();
	if (!bOk)
	{
		if (bTooBigForShelf) WhyNot = TEXT("too big for the board");
		else if (bTooRough) WhyNot = FString::Printf(TEXT("the ground falls %.0f cm under it"), RoughCm);
		else if (IntoTruckPart(World, Centre, Turn, Half)) WhyNot = TEXT("into a truck's part");
		else
		{
			TArray<FOverlapResult> Into;
			World->OverlapMultiByChannel(Into, Centre, Turn, ECC_PhysicsBody, FCollisionShape::MakeBox(Half), Room);
			for (const FOverlapResult& O : Into)
				if (O.bBlockingHit && O.GetComponent())
					WhyNot += (WhyNot.IsEmpty() ? TEXT("into ") : TEXT(", ")) + O.GetComponent()->GetOwner()->GetActorNameOrLabel() + TEXT(".") + O.GetComponent()->GetName();
		}
		// (And the room over the spot, straight up to whatever is there: a board above, a shelf's top.)
		FHitResult Over;
		const double Headroom = World->LineTraceSingleByChannel(Over, At + FVector(0.0, 0.0, 1.0), At + FVector(0.0, 0.0, 200.0), ECC_PhysicsBody, Q) ? Over.Distance + 1.0 : 200.0;
		WhyNot += FString::Printf(TEXT(" (a box %s about %s; %.0f cm clear over the spot, it stands %.0f cm)"), *(Half * 2.0).ToCompactString(), *Centre.ToCompactString(),
			Headroom, Ext.Z * 2.0);
	}
	bShown = true;
}

void FDICarryPlace::SetBox(const FBox& InBox, const FVector& Scale)
{
	Box = FBox(InBox.Min * Scale, InBox.Max * Scale);
	Box = FBox(Box.Min.ComponentMin(Box.Max), Box.Min.ComponentMax(Box.Max));
}

void FDICarryPlace::UpdateLoadOnly(APawn* P, APlayerController* PC, const AActor* Thing, const FBox& InBox, const FVector& Scale, float KeepYaw,
	const TArray<const AActor*>& AlsoIgnore)
{
	bShown = false;
	bShelf = false;
	Truck.Reset();
	bRoof = false;
	Where.Reset();
	Note.Reset();
	if (!P || !PC || !P->GetWorld() || !Thing || !InBox.IsValid) return;
	if (For.Get() != Thing)
	{
		For = Thing;
		Reach = 0.f;
	}
	SetBox(InBox, Scale);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DICarryPlaceLoad), false, P);
	Q.AddIgnoredActor(Thing);
	for (const AActor* A : AlsoIgnore) Q.AddIgnoredActor(A);
	OntoLoadSpace(P, PC, Scale, KeepYaw, Q);
}

bool FDICarryPlace::OntoLoadSpace(APawn* P, APlayerController* PC, const FVector& Scale, float KeepYaw, const FCollisionQueryParams& Q)
{
	UWorld* World = P ? P->GetWorld() : nullptr;
	if (!bLoadSpaces || !World || !PC || !PC->PlayerCameraManager) return false;
	TArray<FDILoadSpace> Spaces;
	FDILoadSpace::Near(P, P->GetActorLocation(), 1500.f, Spaces);
	if (Spaces.Num() == 0) return false;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Look = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const FVector Ext = Box.GetExtent();
	const double Face = PC->GetControlRotation().Yaw;
	// The space the look meets first, the thing turned square to her (the nearest quarter to how it's held).
	int32 Best = INDEX_NONE;
	DeadIronGear::LoadAim BestAim;
	double BestRel = 0.0;
	for (int32 i = 0; i < Spaces.Num(); i++)
	{
		const FDILoadSpace& S = Spaces[i];
		if (S.bRoof && !bRoofs) continue;
		const FTransform F = S.Frame();
		const FVector E = F.InverseTransformPosition(Eye);
		const FVector D = F.InverseTransformVectorNoScale(Look);
		const double Rel = DeadIronGear::SquareToHer(DeadIronGear::Wrap(Face + KeepYaw - F.Rotator().Yaw));
		double HX = 0.0, HY = 0.0;
		DeadIronGear::HalvesOnHer(Ext.X, Ext.Y, Rel, HX, HY);
		const double EyeA[3] = {E.X, E.Y, E.Z};
		const double DirA[3] = {D.X, D.Y, D.Z};
		const DeadIronGear::LoadAim A =
			DeadIronGear::AimOnRect(S.Rect, EyeA, DirA, HX, HY, DeadIronGear::LookReach, S.bRoof ? DeadIronGear::RoofSlack : DeadIronGear::FloorSlack);
		if (!A.Hit || (Best != INDEX_NONE && A.Along >= BestAim.Along)) continue;
		Best = i;
		BestAim = A;
		BestRel = Rel;
	}
	if (Best == INDEX_NONE) return false;
	const FDILoadSpace& S = Spaces[Best];
	ADITruck* T = S.Truck.Get();
	if (!T) return false;
	// Something else (a wall, a bench) between you and her space: not on her. (Her own body's box doesn't
	// count, nor what already rides on her.)
	{
		FCollisionQueryParams Past(Q);
		Past.AddIgnoredActor(T);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Eye, Eye + Look * BestAim.Along, ECC_Visibility, Past) && Hit.Distance < BestAim.Along - 25.0
			&& FDILoadSpace::RidesOn(Hit.GetActor()) != T)
			return false;
	}
	// Nor through her own panels: a space seen only through her sides, her cab or her canopy isn't where you
	// look (0.13.0, the person: "I have to move the object a long way from the vehicle when I want to put it
	// down otherwise it just snaps back on the vehicle": looking at the ground beside the Scout, the look
	// crossed the height of the floor behind her seats inside her). Her parts as drawn, not her body's box.
	if (const UDITeardownComponent* Td = T->FindComponentByClass<UDITeardownComponent>())
	{
		double Met = 0.0;
		const FName First = Td->PartAt(Eye, Look, BestAim.Along, Met);
		if (!First.IsNone() && Met < BestAim.Along - 25.0) return false;
	}
	const FTransform F = S.Frame();
	Yaw = float(FRotator::NormalizeAxis(F.Rotator().Yaw + BestRel));
	FaceYaw = float(Face);
	const FQuat Turn = FRotator(0.0, Yaw, 0.0).Quaternion();
	const double K = FMath::DegreesToRadians(double(Yaw) - Face);
	HalfDepth = FMath::Min(150.0, FMath::Abs(FMath::Cos(K)) * Ext.X + FMath::Abs(FMath::Sin(K)) * Ext.Y);
	Foot = S.ToWorld(BestAim.X, BestAim.Y);
	const FVector Mid = Box.GetCenter();
	const FVector Bottom(Mid.X, Mid.Y, Box.Min.Z);
	const FVector Loc = Foot - Turn.RotateVector(Bottom) + FVector(0.0, 0.0, 0.2);
	ActorAt = FTransform(Turn, Loc, Scale);
	// Room for it there (her own body's box aside): nothing it would go into, nothing already riding there.
	FCollisionQueryParams Room(Q);
	Room.AddIgnoredActor(T);
	// (Its own height less a centimetre and a half, from 2.7 cm over the spot: a 48 cm jerry can on a board with
	// 49 cm over it was refused, its box lifted 3 cm into the board above, 0.13.0 playtest.)
	const FVector Half(FMath::Max(2.0, Ext.X * 0.9), FMath::Max(2.0, Ext.Y * 0.9), FMath::Max(2.0, Ext.Z - 1.5));
	const FVector Centre = Loc + Turn.RotateVector(Mid) + FVector(0.0, 0.0, 1.0);
	const FCollisionShape Shape = FCollisionShape::MakeBox(Half);
	const bool bFree = !World->OverlapBlockingTestByChannel(Centre, Turn, ECC_PhysicsBody, Shape, Room)
		&& !World->OverlapBlockingTestByChannel(Centre, Turn, ECC_Visibility, Shape, Room);
	FString Why;
	const bool bReach = S.CanReach(P, Why);
	bOk = BestAim.Fits && bFree && bReach;
	Where = S.OnWords();
	Note = !BestAim.Fits ? FString::Printf(TEXT("Too big to go %s"), *Where)
		: !bReach		 ? Why
		: !bFree		 ? FString::Printf(TEXT("No room for it there %s: something is in the way"), *Where)
						 : FString();
	Truck = T;
	bRoof = S.bRoof;
	bShelf = false;
	bShown = true;
	return true;
}

FString FDICarryPlace::PutWords() const
{
	return bShown && Truck.IsValid() ? FString::Printf(TEXT("put it %s"), *Where) : FString(TEXT("put it down at the square"));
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
