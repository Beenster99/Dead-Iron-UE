#include "Gear/DIGearSubsystem.h"

#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Game/DISaveGames.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Gear/DICarryHands.h"
#include "Gear/DICarryPlace.h"
#include "Gear/DIGearState.h"
#include "Gear/DIGearTest.h"
#include "Gear/DILoadSpace.h"
#include "Lie/DILieTest.h"
#include "Gear/Gear.h"
#include "Kit/DIKitComponent.h"
#include "Lights/DIWorkPower.h"
#include "Look/DIFittings.h"
#include "Misc/Paths.h"
#include "Physics/DIPhysics.h"
#include "Physics/DIRope.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckPhysics.h"
#include "Vehicle/SimJson.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Workshop/DITeardownComponent.h"

const FName UDIGearSubsystem::BusyName(TEXT("gear"));

namespace DIGearDetail
{
const FString PropTag(TEXT("Prop:"));
const FString KindTag(TEXT("DIGearKind_"));
// A carried thing's bottom is held this far over its holder's feet (cm), and this much beyond arm's length.
constexpr float CarryLift = 20.f;
constexpr float CarryAhead = 10.f;

struct FGearFrame
{
	FQuat Turn;
	FVector Mid, Bottom;   // the box's middle and bottom's middle in the actor's own frame, scaled
	FVector Ext;           // its half size, scaled
	double HalfDepth = 0;  // along the holder's facing
};
FGearFrame FrameOf(const FBox& Box, const FVector& Scale, float Yaw, float KeepYaw)
{
	FGearFrame F;
	FBox B(Box.Min * Scale, Box.Max * Scale);
	B = FBox(B.Min.ComponentMin(B.Max), B.Min.ComponentMax(B.Max));
	F.Turn = FRotator(0.0, Yaw, 0.0).Quaternion();
	F.Mid = B.GetCenter();
	F.Bottom = FVector(F.Mid.X, F.Mid.Y, B.Min.Z);
	F.Ext = B.GetExtent();
	const double K = FMath::DegreesToRadians(double(KeepYaw));
	F.HalfDepth = FMath::Min(150.0, FMath::Abs(FMath::Cos(K)) * F.Ext.X + FMath::Abs(FMath::Sin(K)) * F.Ext.Y);
	return F;
}
float FeetOf(const APawn* P) { return float(P->GetActorLocation().Z - P->GetSimpleCollisionHalfHeight()); }
} // namespace DIGearDetail
using namespace DIGearDetail;

UDIGearSubsystem* UDIGearSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIGearSubsystem>() : nullptr;
}

const DeadIronGear::Table& UDIGearSubsystem::Kinds()
{
	static DeadIronGear::Table T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Gear/gear.json"));
		DeadIronSim::Json J;
		std::string Err;
		if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !DeadIronGear::ReadTable(J, T, &Err))
			{ UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] gear: can't read %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str())); }
	}
	return T;
}

bool UDIGearSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIGearSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIGearSubsystem, STATGROUP_Tickables); }

void UDIGearSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	// The save: where each moved piece lies, one a line ("<actor name> x y z yaw").
	UDISaveGames::RegisterSection(TEXT("gear"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDIGearSubsystem* Sub = Get(W))
			{
				const FTCHARToUTF8 T(*Sub->SaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIGearSubsystem* Sub = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				Sub->HostLoad(FString(T.Length(), T.Get()));
			}
		});
}

void UDIGearSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Kinds();
	FindPieces(InWorld);
	if (InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	State = InWorld.SpawnActor<ADIGearState>(SP);
	if (!PendingLoad.IsEmpty())
	{
		const FString T = MoveTemp(PendingLoad);
		PendingLoad.Reset();
		HostLoad(T);
	}
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
	ADIGearTest::StartIfAsked(&InWorld);
	ADILieTest::StartIfAsked(&InWorld);   // (-DILieTest: lying down and the creeper, Docs/Lie.md)
}

void UDIGearSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIGearSubsystem::FindPieces(UWorld& World)
{
	bFound = true;
	const DeadIronGear::Table& T = Kinds();
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		AActor* A = *It;
		if (!A) continue;
		for (const FName& Tag : A->Tags)
		{
			const FString S = Tag.ToString();
			const DeadIronGear::Kind* K = nullptr;
			if (S.StartsWith(PropTag)) K = T.Find(TCHAR_TO_UTF8(*S.Mid(PropTag.Len())));
			else if (S.StartsWith(KindTag)) K = T.Find(TCHAR_TO_UTF8(*S.Mid(KindTag.Len())));
			if (K)
			{
				Add(A, K);
				break;
			}
		}
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: %d pieces of equipment that can be moved"), Pieces.Num());
}

void UDIGearSubsystem::Add(AActor* A, const DeadIronGear::Kind* K)
{
	FPiece P;
	P.Actor = A;
	P.Kind = K;
	P.Box = FDICarryPlace::LocalBox(A);
	P.Scale = A->GetActorScale3D();
	P.Home = A->GetActorTransform();
	// Placed as static by the shed's builder: movable now (every machine), so it can be put elsewhere.
	if (USceneComponent* Root = A->GetRootComponent()) Root->SetMobility(EComponentMobility::Movable);
	// A Chaos body if its kind is one and its mesh has simple collision to simulate with (Tools/shed/ue_shed.py
	// gives the gear's meshes convex hulls); a mesh with only its triangles stays still, said once.
	P.bCanSim = K->bPhysics && DIPhysics::CanSimulate(Cast<UPrimitiveComponent>(A->GetRootComponent()));
	if (K->bPhysics && !P.bCanSim)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] gear: %s (%s) has no simple collision: it won't be a physics body (rerun Tools/shed/ue_shed.py)"), *A->GetName(), UTF8_TO_TCHAR(K->Prop.c_str()));
	}
	Pieces.Add(A->GetFName(), P);
}

ADIGearState* UDIGearSubsystem::StateNow()
{
	if (!State.IsValid())
		if (UWorld* W = GetWorld())
			for (TActorIterator<ADIGearState> It(W); It; ++It)
			{
				State = *It;
				break;
			}
	return State.Get();
}

const UDIGearSubsystem::FPiece* UDIGearSubsystem::PieceOf(const AActor* A) const
{
	if (!A) return nullptr;
	const FPiece* P = Pieces.Find(A->GetFName());
	return P && P->Actor.Get() == A ? P : nullptr;
}

const DeadIronGear::Kind* UDIGearSubsystem::KindOf(const AActor* A) const
{
	const FPiece* P = PieceOf(A);
	return P && !A->IsHidden() ? P->Kind : nullptr;
}

FString UDIGearSubsystem::Label(const AActor* A) const
{
	const DeadIronGear::Kind* K = KindOf(A);
	return K ? FString(UTF8_TO_TCHAR(K->Name.c_str())) : FString(TEXT("thing"));
}

FBox UDIGearSubsystem::BoxOf(const AActor* A) const
{
	const FPiece* P = PieceOf(A);
	return P ? P->Box : FBox(ForceInit);
}

TArray<AActor*> UDIGearSubsystem::All() const
{
	TArray<AActor*> Out;
	for (const TPair<FName, FPiece>& It : Pieces)
		if (It.Value.Actor.IsValid()) Out.Add(It.Value.Actor.Get());
	return Out;
}

AActor* UDIGearSubsystem::HeldBy(const APawn* Who, bool* bPush) const
{
	const ADIGearState* St = State.Get();
	if (!St || !Who) return nullptr;
	for (const FDIGearSpot& S : St->Spots())
		if (S.By.Get() == Who)
			if (const FPiece* P = Pieces.Find(S.Id))
			{
				if (bPush) *bPush = S.bPush;
				return P->Actor.Get();
			}
	return nullptr;
}

APawn* UDIGearSubsystem::HolderOf(const AActor* A) const
{
	const ADIGearState* St = State.Get();
	const FDIGearSpot* S = St && A ? St->Find(A->GetFName()) : nullptr;
	return S ? S->By.Get() : nullptr;
}

bool UDIGearSubsystem::IsPushed(const AActor* A) const
{
	const ADIGearState* St = State.Get();
	const FDIGearSpot* S = St && A ? St->Find(A->GetFName()) : nullptr;
	return S && S->By && S->bPush;
}

float UDIGearSubsystem::KeepYawOf(const AActor* A) const
{
	const ADIGearState* St = State.Get();
	const FDIGearSpot* S = St && A ? St->Find(A->GetFName()) : nullptr;
	return S ? S->KeepYaw : 0.f;
}

float UDIGearSubsystem::FloorUnder(const AActor* A, const FVector& At, float From) const
{
	UWorld* W = GetWorld();
	if (!W) return From;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIGearFloor), false, A);
	FCollisionResponseParams R;
	R.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	FHitResult Hit;
	const FVector Top(At.X, At.Y, From + 60.f);
	if (W->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 400.f), ECC_WorldStatic, Q)) return float(Hit.ImpactPoint.Z);
	return From;
}

AActor* UDIGearSubsystem::TruckUnder(const AActor* A, const AActor* Who, const FVector& Foot) const
{
	UWorld* W = GetWorld();
	if (!W) return nullptr;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIGearOnTruck), false, A);
	if (Who) Q.AddIgnoredActor(Who);
	FHitResult Hit;
	if (W->LineTraceSingleByChannel(Hit, Foot + FVector(0, 0, 15.f), Foot - FVector(0, 0, 25.f), ECC_Visibility, Q))
		if (ADITruck* T = Cast<ADITruck>(Hit.GetActor()))
		{
			// (On a truck with a Chaos body, only on her floor or roof: there it rides loose and slides off
			// anywhere else. Her body's box answering under a thing set down beside her put it "on" her, 9 Dec.)
			FDILoadSpace Space;
			if (T->UsesPhysicsBody() && (!FDILoadSpace::At(this, Foot, Space) || Space.Truck.Get() != T))
			{
				UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: the %s is over %s's %s but not on her floor or roof: not riding her"),
					A ? *Label(A) : TEXT("?"), *T->GetName(), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-"));
				return nullptr;
			}
			// (Which of her answered, and where she is: 9 Dec, a welder cart set down beside a Chaos truck rode off with her.)
			const UPrimitiveComponent* C = Hit.GetComponent();
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: under the %s's foot at %s is %s's %s (object type %d, %s), %.0f cm down; she is at %s"),
				A ? *Label(A) : TEXT("?"), *Foot.ToCompactString(), *T->GetName(), C ? *C->GetName() : TEXT("-"),
				C ? int32(C->GetCollisionObjectType()) : -1, C && C->IsSimulatingPhysics() ? TEXT("simulating") : TEXT("not simulating"),
				float(Foot.Z + 15.f - Hit.ImpactPoint.Z), *T->GetActorLocation().ToCompactString());
			return T;
		}
	return nullptr;
}

// ---- host ----

bool UDIGearSubsystem::HostTake(APawn* Who, AActor* A, FString& Why)
{
	ADIGearState* St = StateNow();
	const FPiece* P = PieceOf(A);
	if (!St || !Who || !P || A->IsHidden())
	{
		Why = TEXT("That can't be moved");
		return false;
	}
	if (HolderOf(A))
	{
		Why = TEXT("Someone else has hold of it");
		return false;
	}
	if (RiderOf(A))
	{
		Why = TEXT("Someone is lying on it");
		return false;
	}
	if (HeldBy(Who))
	{
		Why = TEXT("You've got your hands on something already");
		return false;
	}
	UDIKitComponent* Kit = UDIKitComponent::Of(Who);
	if (Kit && !Kit->HandsEmpty())
	{
		Why = TEXT("Empty your hands first (1)");
		return false;
	}
	FVector Mid, Half;
	A->GetActorBounds(false, Mid, Half);
	const FVector Me = Who->GetActorLocation();
	const FVector Near(FMath::Clamp(Me.X, Mid.X - Half.X, Mid.X + Half.X), FMath::Clamp(Me.Y, Mid.Y - Half.Y, Mid.Y + Half.Y), Me.Z);
	if (FVector::Dist2D(Me, Near) > DeadIronGear::HostNear)
	{
		Why = TEXT("Too far away");
		return false;
	}
	// An axle stand she rests on stays where it is (the person, 2026-12-03: taking a wheel off a truck on stands also
	// picked the stand up, and "the vehicle then tips over"): the jack takes her weight first, as when winding it.
	if (IsStand(A))
	{
		const FVector Head = A->GetActorTransform().TransformPosition(FVector(P->Box.GetCenter().X, P->Box.GetCenter().Y, P->Box.Max.Z)) + FVector(0, 0, RaiseOf(A));
		int32 Place = -1;
		FVector Point;
		if (UDITeardownComponent::PlaceNear(GetWorld(), Head, float(DeadIronGear::StandHoldsCm), Place, Point) && Head.Z <= Point.Z + 10.0 && Point.Z - Head.Z < 1.5)
		{
			Why = TEXT("It is resting on that stand: take its weight with the jack first, then take the stand out");
			return false;
		}
	}
	// (Out of Chaos the moment it is taken, not on the next frame's show: taken and put down on a Chaos truck in
	// one frame, it stayed asleep where it lay and "slid off" her back there, 9 Dec, weld test.)
	if (FPiece* Mine = Pieces.Find(A->GetFName()); Mine && Mine->bSim) SetSim(*Mine, false);
	FDIGearSpot& S = St->HostSpot(A->GetFName());
	const bool bOffTruck = Cast<ADITruck>(S.On.Get()) != nullptr;
	S.By = Who;
	S.bPush = P->Kind->Move == DeadIronGear::EMove::Push;
	S.Reach = 0.f;
	S.KeepYaw = float(DeadIronGear::Wrap(A->GetActorRotation().Yaw - Who->GetActorRotation().Yaw));
	S.Loc = A->GetActorLocation();
	S.Yaw = float(A->GetActorRotation().Yaw);
	S.On = nullptr;   // (off her bed, if it rode on a truck)
	S.Pitch = S.Roll = 0.f;
	// Pushed off her floor or her roof: it comes down onto the ground in front of them (her body's box would
	// hold it up where it was).
	if (bOffTruck && S.bPush)
	{
		const FGearFrame F = FrameOf(P->Box, P->Scale, S.Yaw, 0.f);
		const FVector Fwd = FRotator(0.0, Who->GetActorRotation().Yaw, 0.0).Vector();
		const FVector Ahead = FVector(Who->GetActorLocation().X, Who->GetActorLocation().Y, 0.0) + Fwd * (DeadIronGear::ArmCm + F.HalfDepth);
		FVector Loc = Ahead - F.Turn.RotateVector(F.Mid);
		Loc.Z = FeetOf(Who) - F.Turn.RotateVector(F.Bottom).Z + 0.2f;
		A->SetActorLocationAndRotation(Loc, F.Turn, false, nullptr, ETeleportType::TeleportPhysics);
		S.Loc = Loc;
	}
	if (FPiece* PP = Pieces.Find(A->GetFName())) PP->StuckFor = 0.f;
	if (Kit)
	{
		Kit->SetHandsBusy(BusyName);
		// Key 1 lets go of it.
		Kit->BusyLetGo.RemoveAll(this);
		TWeakObjectPtr<APawn> WeakWho = Who;
		Kit->BusyLetGo.AddWeakLambda(this, [this, WeakWho](FName By) {
			if (By == BusyName && WeakWho.IsValid()) HostLetGo(WeakWho.Get());
		});
	}
	St->HostChanged();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: %s %s the %s"), *Who->GetName(), S.bPush ? TEXT("pushes") : TEXT("picks up"), *Label(A));
	return true;
}

bool UDIGearSubsystem::HostPutDown(APawn* Who, const FVector& Loc, float Yaw, FString& Why)
{
	ADIGearState* St = StateNow();
	bool bPush = false;
	AActor* A = HeldBy(Who, &bPush);
	if (!St || !A)
	{
		Why = TEXT("You're not carrying anything");
		return false;
	}
	const FPiece* P = PieceOf(A);
	const FGearFrame F = FrameOf(P->Box, P->Scale, Yaw, 0.f);
	const FVector Foot = Loc + F.Turn.RotateVector(F.Bottom);
	// (A pushed thing is put down only onto a truck: lifted in. Anywhere else it is let go of where it is.)
	FDILoadSpace Lifted;
	if (bPush && !FDILoadSpace::At(this, Foot, Lifted))
	{
		Why = TEXT("Push it up to a truck and look at her floor or roof to lift it on");
		return false;
	}
	const FVector D = Foot - Who->GetActorLocation();
	if (!DeadIronGear::HostCanPutDown(D.X, D.Y, D.Z + Who->GetSimpleCollisionHalfHeight(), F.HalfDepth))
	{
		Why = TEXT("Too far away to put it there");
		return false;
	}
	// An axle stand under one of a truck's jacking points: wound up to just under it (or no room there).
	float Raise = -1.f;
	if (IsStand(A))
	{
		FString NoRoom;
		if (HostStandUnder(*P, Loc, Yaw, Raise, NoRoom) && !NoRoom.IsEmpty())
		{
			Why = NoRoom;
			return false;
		}
	}
	// On a truck's load space (her floor, her roof): it rides with her from now on, if they can reach it there.
	FDILoadSpace Space;
	const bool bSpace = FDILoadSpace::At(this, Foot, Space);
	if (bSpace && !Space.CanReach(Who, Why, 60.f)) return false;
	FDIGearSpot& S = St->HostSpot(A->GetFName());
	S.By = nullptr;
	S.bPush = false;
	S.Loc = Loc;
	S.Yaw = Yaw;
	S.Pitch = S.Roll = 0.f;
	if (Raise >= 0.f) S.Raise = Raise;
	// Put down on a truck (her bed, her deck, her roof): it rides with her from now on.
	S.On = bSpace ? Space.Truck.Get() : TruckUnder(A, Who, Foot);
	if (AActor* T = S.On.Get())
	{
		const FTransform Her = T->GetActorTransform();
		S.OnLoc = Her.InverseTransformPosition(Loc);
		S.OnRot = Her.InverseTransformRotation(FRotator(0.f, Yaw, 0.f).Quaternion()).Rotator();
	}
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->ClearHandsBusy(BusyName);
	// There now, not from the next frame's Apply: what asks where it is straight after (the weld test's cart
	// against its torch's lead, 9 Dec, PR 573 weld:sound) sees it where it was put.
	A->SetActorLocationAndRotation(Loc, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	St->HostChanged();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: the %s put down at %s%s"), *Label(A), *Loc.ToCompactString(),
		S.On ? *FString::Printf(TEXT(" on %s"), *S.On->GetName()) : TEXT(""));
	return true;
}

void UDIGearSubsystem::HostLetGo(APawn* Who)
{
	ADIGearState* St = StateNow();
	bool bPush = false;
	AActor* A = St ? HeldBy(Who, &bPush) : nullptr;
	if (!A) return;
	FDIGearSpot& S = St->HostSpot(A->GetFName());
	FVector Loc = A->GetActorLocation();
	if (!bPush)
	{
		// Set down on the floor under where it was carried.
		const FPiece* P = PieceOf(A);
		const FGearFrame F = FrameOf(P->Box, P->Scale, float(A->GetActorRotation().Yaw), 0.f);
		const FVector Foot = Loc + F.Turn.RotateVector(F.Bottom);
		const float Floor = FloorUnder(A, Foot, float(Foot.Z));
		Loc.Z += Floor - Foot.Z + 0.2f;
	}
	S.By = nullptr;
	S.bPush = false;
	S.Loc = Loc;
	S.Yaw = float(A->GetActorRotation().Yaw);
	S.Pitch = S.Roll = 0.f;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->ClearHandsBusy(BusyName);
	St->HostChanged();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: the %s let go of at %s"), *Label(A), *Loc.ToCompactString());
}

void UDIGearSubsystem::HostPushReach(APawn* Who, int32 Notches)
{
	ADIGearState* St = StateNow();
	bool bPush = false;
	AActor* A = St ? HeldBy(Who, &bPush) : nullptr;
	if (!A || !bPush) return;
	FDIGearSpot& S = St->HostSpot(A->GetFName());
	S.Reach = float(DeadIronGear::StepPushReach(S.Reach, FMath::Clamp(Notches, -5, 5)));
}

void UDIGearSubsystem::HostPush(FPiece& P, FDIGearSpot& S, float Dt)
{
	AActor* A = P.Actor.Get();
	APawn* Who = S.By.Get();
	UWorld* W = GetWorld();
	if (!A || !Who || !W) return;
	const float NowYaw = float(A->GetActorRotation().Yaw);
	const FGearFrame F0 = FrameOf(P.Box, P.Scale, NowYaw, S.KeepYaw);
	const FVector NowMid = A->GetActorLocation() + F0.Turn.RotateVector(F0.Mid);
	const FVector Me = Who->GetActorLocation();
	const DeadIronGear::Pose Want = DeadIronGear::PushedAt({Me.X, Me.Y, Who->GetActorRotation().Yaw}, F0.HalfDepth, S.Reach, S.KeepYaw);
	const DeadIronGear::Pose Next = DeadIronGear::Follow({NowMid.X, NowMid.Y, NowYaw}, Want, Dt);
	const FGearFrame F1 = FrameOf(P.Box, P.Scale, float(Next.Yaw), S.KeepYaw);
	// Its bottom on the floor at the new place.
	const FVector NextMid(Next.X, Next.Y, NowMid.Z);
	const FVector NextFoot = NextMid + F1.Turn.RotateVector(F1.Bottom - F1.Mid);
	const float Floor = FloorUnder(A, NextFoot, float(NextFoot.Z));
	FVector NextLoc = NextMid - F1.Turn.RotateVector(F1.Mid);
	NextLoc.Z += Floor - NextFoot.Z + 0.2f;
	// Swept against walls, props and trucks with its box lifted a few centimetres off the floor, so the
	// floor itself never stops it (the work lights' 0.3.0 bug: "they rotate but don't move with me").
	const FVector Lift(0.0, 0.0, 4.0);
	const FVector Start = A->GetActorLocation() + F1.Turn.RotateVector(F1.Mid) + Lift;
	const FVector End = NextLoc + F1.Turn.RotateVector(F1.Mid) + Lift;
	const FVector Half(FMath::Max(2.0, F1.Ext.X * 0.95), FMath::Max(2.0, F1.Ext.Y * 0.95), FMath::Max(2.0, F1.Ext.Z - 4.0));
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIGearPush), false, A);
	Q.AddIgnoredActor(Who);
	FCollisionResponseParams R;
	R.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	FHitResult Hit;
	FVector Go = NextLoc;
	P.Caught.Reset();
	if (W->SweepSingleByChannel(Hit, Start, End, F1.Turn, ECC_PhysicsBody, FCollisionShape::MakeBox(Half), Q, R))
	{
		P.Caught = FString::Printf(TEXT("%s (%s)%s at %s"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("nothing"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-"),
			Hit.bStartPenetrating ? TEXT(" starting inside it") : TEXT(""), *Hit.ImpactPoint.ToCompactString());
		if (Hit.bStartPenetrating) Go = FVector::DotProduct(End - Start, Hit.ImpactNormal) >= 0.0 ? NextLoc : A->GetActorLocation();
		else Go = A->GetActorLocation() + (NextLoc - A->GetActorLocation()) * Hit.Time;
	}
	A->SetActorLocationAndRotation(Go, F1.Turn, false, nullptr, ETeleportType::TeleportPhysics);
	S.Loc = Go;
	S.Yaw = float(Next.Yaw);
	// Held back while its pusher walks on: let go where it is.
	const FVector GoMid = Go + F1.Turn.RotateVector(F1.Mid);
	const double Lag = FVector::Dist2D(GoMid, FVector(Want.X, Want.Y, 0.0));
	P.StuckFor = Lag > DeadIronGear::StuckCm ? P.StuckFor + Dt : 0.f;
	if (P.StuckFor > DeadIronGear::StuckSeconds)
	{
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: the %s caught on something, let go (its sweep last met %s)"), *Label(A), P.Caught.IsEmpty() ? TEXT("nothing: held back by its floor") : *P.Caught);
		P.StuckFor = 0.f;
		HostLetGo(Who);
	}
}

// ---- every machine ----

void UDIGearSubsystem::ShowHeld(FPiece& P, bool bHeld, bool bPush, bool bRiding)
{
	AActor* A = P.Actor.Get();
	const uint8 Look = bRiding ? 3 : (!bHeld ? 0 : (bPush ? 2 : 1));
	if (!A) return;
	const bool bCollides = Look != 1 && !A->IsHidden();
	// (In hands, pushed or riding: still, where it is put each frame. Chaos has it again when it lies down.)
	if (Look != 0 && P.bSim) SetSim(P, false);
	if (P.Look == Look)
	{
		// (Kept so: the upgrades' Apply turns every owned prop's collision back on whenever the upgrades change,
		// which in 0.10.0 left a carried axle stand colliding in its holder's arms.)
		if (A->GetActorEnableCollision() != bCollides) A->SetActorEnableCollision(bCollides);
		return;
	}
	const bool bWasRiding = P.Look == 3;
	P.Look = Look;
	// Carried: no collision (it's in your arms); pushed: solid to everything but people (it goes in front
	// of them); put down: solid again; riding on a truck: only looked at (the line a look traces).
	A->SetActorEnableCollision(bCollides);
	TArray<UPrimitiveComponent*> Prims;
	A->GetComponents(Prims);
	for (UPrimitiveComponent* C : Prims)
	{
		if (!C) continue;
		if (Look == 3)
		{
			if (C->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
			P.Responses.Add(C->GetFName(), C->GetCollisionResponseToChannels());
			C->SetCollisionResponseToAllChannels(ECR_Ignore);
			C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			continue;
		}
		if (bWasRiding)
			if (const FCollisionResponseContainer* R = P.Responses.Find(C->GetFName())) C->SetCollisionResponseToChannels(*R);
		if (C->GetCollisionEnabled() != ECollisionEnabled::NoCollision) C->SetCollisionResponseToChannel(ECC_Pawn, Look ? ECR_Ignore : ECR_Block);
	}
	if (bWasRiding) P.Responses.Reset();
}

void UDIGearSubsystem::Apply(float Dt)
{
	ADIGearState* St = StateNow();
	if (!St) return;
	const bool bHost = GetWorld()->GetNetMode() != NM_Client;
	for (TPair<FName, FPiece>& It : Pieces)
	{
		FPiece& P = It.Value;
		AActor* A = P.Actor.Get();
		const FDIGearSpot* S = St->Find(It.Key);
		if (A && P.Kind && P.Kind->Prop == "axle_stand") ShowPin(P, S ? S->Raise : 0.f);
		if (A && !S)
		{
			// Never moved: where the level stood it, a physics body asleep until something touches it (host).
			if (bHost && WantsSim(P, nullptr, Dt))
			{
				if (!P.bSim)
				{
					SetSim(P, true);
					if (UPrimitiveComponent* C = Cast<UPrimitiveComponent>(A->GetRootComponent())) C->PutAllRigidBodiesToSleep();
				}
				HostSendPose(It.Key, P, Dt);
			}
			else if (bHost && P.bSim) SetSim(P, false);
			continue;
		}
		if (!A || !S) continue;
		APawn* Who = S->By.Get();
		// Its holder gone, sat in a truck (no longer their own pawn), or the piece hidden (sold, not owned): let go.
		if (bHost && Who)
		{
			const AController* C = IsValid(Who) ? Who->GetController() : nullptr;
			if (!C || C->GetPawn() != Who || A->IsHidden())
			{
				if (IsValid(Who)) HostLetGo(Who);
				else
				{
					FDIGearSpot& W = St->HostSpot(It.Key);
					W.By = nullptr;
					W.bPush = false;
				}
				continue;
			}
		}
		if (Who && !S->bPush)
		{
			// Carried: low in front of them, turned as it was to them when picked up.
			const float Yaw = float(Who->GetActorRotation().Yaw + S->KeepYaw);
			const FGearFrame F = FrameOf(P.Box, P.Scale, Yaw, S->KeepYaw);
			const FVector Fwd = FRotator(0.0, Who->GetActorRotation().Yaw, 0.0).Vector();
			const FVector Me = Who->GetActorLocation();
			const FVector MidAt = FVector(Me.X, Me.Y, 0.0) + Fwd * (DeadIronGear::ArmCm + F.HalfDepth + CarryAhead);
			FVector Loc = MidAt - F.Turn.RotateVector(F.Mid);
			Loc.Z = FeetOf(Who) + CarryLift - F.Turn.RotateVector(F.Bottom).Z;
			ShowHeld(P, true, false);
			A->SetActorLocationAndRotation(Loc, F.Turn, false, nullptr, ETeleportType::TeleportPhysics);
			continue;
		}
		if (Who && S->bPush)
		{
			ShowHeld(P, true, true);
			if (bHost)
			{
				HostPush(P, St->HostSpot(It.Key), Dt);
				continue;
			}
			// (Elsewhere: rolled after where the host has it.)
			const float K = FMath::Clamp(Dt * 12.f, 0.f, 1.f);
			const FVector L = FMath::Lerp(A->GetActorLocation(), FVector(S->Loc), K);
			const float Y = float(A->GetActorRotation().Yaw + DeadIronGear::Wrap(S->Yaw - A->GetActorRotation().Yaw) * K);
			A->SetActorLocationAndRotation(L, FRotator(0.f, Y, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			continue;
		}
		// Riding on a truck: where it was put on her, in her frame; looked at and picked up, never bumped
		// into (her body is the physics, not it).
		const AActor* T = S->On.Get();
		if (IsValid(T) && bHost && HostRideLoose(It.Key, P, *S, Cast<ADITruck>(const_cast<AActor*>(T)), Dt)) continue;
		if (IsValid(T))
		{
			ShowHeld(P, false, false, true);
			const FTransform At = FTransform(S->OnRot, FVector(S->OnLoc)) * (Cast<APawn>(T) ? FeetFrame(T) : T->GetActorTransform());
			A->SetActorLocationAndRotation(At.GetLocation(), At.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
			continue;
		}
		if (bHost && T)
		{
			// (Her gone: it lies where it is.)
			FDIGearSpot& W = St->HostSpot(It.Key);
			W.On = nullptr;
			W.Loc = A->GetActorLocation();
			W.Yaw = float(A->GetActorRotation().Yaw);
			W.Pitch = float(A->GetActorRotation().Pitch);
			W.Roll = float(A->GetActorRotation().Roll);
			St->HostChanged();
		}
		// Lying where it was put (or where Chaos has taken it since: knocked, rolled, tipped over).
		ShowHeld(P, false, false);
		const FVector L(S->Loc);
		const FQuat Want = FRotator(S->Pitch, S->Yaw, S->Roll).Quaternion();
		const bool bOff = FVector::DistSquared(A->GetActorLocation(), L) > 0.25 || A->GetActorQuat().AngularDistance(Want) > FMath::DegreesToRadians(0.2);
		if (bHost)
		{
			if (WantsSim(P, S, Dt))
			{
				if (!P.bSim)
				{
					// Just put down (or let go of): from where it was put, awake, and Chaos settles it.
					if (bOff) A->SetActorLocationAndRotation(L, Want, false, nullptr, ETeleportType::TeleportPhysics);
					SetSim(P, true);
					if (UPrimitiveComponent* C = Cast<UPrimitiveComponent>(A->GetRootComponent())) C->WakeAllRigidBodies();
					P.SimSpot = FTransform(Want, L);
					P.bSimSpot = true;
				}
				else if (!P.bSimSpot || !P.SimSpot.GetLocation().Equals(L, 1.0) || P.SimSpot.GetRotation().AngularDistance(Want) > FMath::DegreesToRadians(0.5))
				{
					// Its spot set from outside while it simulates (a save loaded, a test or a builder putting it
					// somewhere): put there, still, and Chaos settles it from there. (Its own pose, written by
					// HostSendPose, is the spot it last wrote, so that never counts.)
					if (bOff)
					{
						A->SetActorLocationAndRotation(L, Want, false, nullptr, ETeleportType::TeleportPhysics);
						if (UPrimitiveComponent* C = Cast<UPrimitiveComponent>(A->GetRootComponent()))
						{
							C->SetPhysicsLinearVelocity(FVector::ZeroVector);
							C->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
							C->WakeAllRigidBodies();
						}
					}
					P.SimSpot = FTransform(Want, L);
					P.bSimSpot = true;
				}
				HostSendPose(It.Key, P, Dt);
				continue;
			}
			if (P.bSim) SetSim(P, false);
			if (bOff) A->SetActorLocationAndRotation(L, Want, false, nullptr, ETeleportType::TeleportPhysics);
			continue;
		}
		// (Elsewhere: eased to where the host's physics has it, so a drum rolling across the floor rolls here
		// too instead of jumping a few times a second. Far off, it is put there.)
		if (bOff)
		{
			if (FVector::DistSquared(A->GetActorLocation(), L) > FMath::Square(300.0)) A->SetActorLocationAndRotation(L, Want, false, nullptr, ETeleportType::TeleportPhysics);
			else
			{
				const float K = FMath::Clamp(Dt * 15.f, 0.f, 1.f);
				A->SetActorLocationAndRotation(FMath::Lerp(A->GetActorLocation(), L, double(K)), FQuat::Slerp(A->GetActorQuat(), Want, K), false, nullptr, ETeleportType::TeleportPhysics);
			}
		}
	}
}

void UDIGearSubsystem::Tick(float Dt)
{
	UWorld* W = GetWorld();
	if (!W) return;
	if (!bFound) FindPieces(*W);
	if (!PendingLoad.IsEmpty() && W->GetNetMode() != NM_Client && StateNow())
	{
		const FString T = MoveTemp(PendingLoad);
		PendingLoad.Reset();
		HostLoad(T);
	}
	Apply(Dt);
	if (W->GetNetMode() == NM_Client || Arrived.Num() == 0) return;
	// Every player on foot gets the hands that carry and put down (Gear/DICarryHands).
	TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Now)
	{
		ADICharacter* P = Cast<ADICharacter>(A.Get());
		if (!P || P->FindComponentByClass<UDICarryHands>()) continue;
		UDICarryHands* H = NewObject<UDICarryHands>(P, TEXT("CarryHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

// ---- the save ----

FString UDIGearSubsystem::SaveText() const
{
	FString Out;
	const ADIGearState* St = State.Get();
	if (!St) return Out;
	for (const FDIGearSpot& S : St->Spots())
	{
		const FPiece* P = Pieces.Find(S.Id);
		const AActor* A = P ? P->Actor.Get() : nullptr;
		if (!A) continue;
		// (Held now, or under someone lying on it: where it is now.)
		const bool bNow = S.By || Cast<APawn>(S.On.Get());
		const FVector L = bNow ? A->GetActorLocation() : FVector(S.Loc);
		const float Y = bNow ? float(A->GetActorRotation().Yaw) : S.Yaw;
		// (An axle stand wound up: how far, after its yaw. Lying tipped over: p=<pitch> r=<roll> at the end.)
		const bool bTipped = !bNow && (FMath::Abs(S.Pitch) > 0.05f || FMath::Abs(S.Roll) > 0.05f);
		Out += FString::Printf(TEXT("%s %.1f %.1f %.1f %.2f%s%s\n"), *S.Id.ToString(), L.X, L.Y, L.Z, Y,
			S.Raise > 0.f ? *FString::Printf(TEXT(" %.1f"), S.Raise) : TEXT(""),
			bTipped ? *FString::Printf(TEXT(" p=%.2f r=%.2f"), S.Pitch, S.Roll) : TEXT(""));
	}
	return Out;
}

void UDIGearSubsystem::HostLoad(const FString& Text)
{
	ADIGearState* St = StateNow();
	if (!St || !bFound)
	{
		PendingLoad = Text;
		return;
	}
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	int32 N = 0;
	for (const FString& Line : Lines)
	{
		TArray<FString> All, F;
		Line.ParseIntoArrayWS(All);
		// (Named words, p= and r=, set aside from the ones in their places.)
		float Pitch = 0.f, Roll = 0.f;
		for (const FString& W : All)
		{
			if (W.StartsWith(TEXT("p="))) Pitch = FCString::Atof(*W.Mid(2));
			else if (W.StartsWith(TEXT("r="))) Roll = FCString::Atof(*W.Mid(2));
			else F.Add(W);
		}
		if ((F.Num() != 5 && F.Num() != 6) || !Pieces.Contains(FName(*F[0]))) continue;
		FDIGearSpot& S = St->HostSpot(FName(*F[0]));
		S.By = nullptr;
		S.bPush = false;
		S.Loc = FVector(FCString::Atof(*F[1]), FCString::Atof(*F[2]), FCString::Atof(*F[3]));
		S.Yaw = FCString::Atof(*F[4]);
		S.Raise = F.Num() == 6 ? float(DeadIronGear::StepStandRaise(FCString::Atof(*F[5]), 0)) : 0.f;
		S.Pitch = Pitch;
		S.Roll = Roll;
		++N;
	}
	St->HostChanged();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: %d pieces back where they were saved"), N);
}

// ---- riding on someone (Lie/DICreeper) ----

FTransform UDIGearSubsystem::FeetFrame(const AActor* Who)
{
	if (!Who) return FTransform::Identity;
	float Half = 0.f;
	if (const ACharacter* C = Cast<ACharacter>(Who))
		if (const UCapsuleComponent* Cap = C->GetCapsuleComponent()) Half = Cap->GetScaledCapsuleHalfHeight();
	return FTransform(FRotator(0.f, Who->GetActorRotation().Yaw, 0.f), Who->GetActorLocation() - FVector(0.f, 0.f, Half));
}

AActor* UDIGearSubsystem::TruckOf(const AActor* A) const
{
	const ADIGearState* St = State.Get();
	const FDIGearSpot* S = St && A ? St->Find(A->GetFName()) : nullptr;
	AActor* On = S ? S->On.Get() : nullptr;
	return On && !Cast<APawn>(On) ? On : nullptr;
}

APawn* UDIGearSubsystem::RiderOf(const AActor* A) const
{
	const ADIGearState* St = State.Get();
	const FDIGearSpot* S = St && A ? St->Find(A->GetFName()) : nullptr;
	return S ? Cast<APawn>(S->On.Get()) : nullptr;
}

bool UDIGearSubsystem::HostRide(AActor* A, APawn* Rider, const FTransform& Rel)
{
	ADIGearState* St = StateNow();
	if (!St || !A || !Rider || !PieceOf(A) || A->IsHidden() || HolderOf(A) || RiderOf(A)) return false;
	FDIGearSpot& S = St->HostSpot(A->GetFName());
	S.By = nullptr;
	S.bPush = false;
	S.On = Rider;
	S.OnLoc = Rel.GetLocation();
	S.OnRot = Rel.Rotator();
	S.Loc = A->GetActorLocation();
	S.Yaw = float(A->GetActorRotation().Yaw);
	S.Pitch = S.Roll = 0.f;
	St->HostChanged();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: %s lies on the %s"), *Rider->GetName(), *Label(A));
	return true;
}

void UDIGearSubsystem::HostUnride(AActor* A)
{
	ADIGearState* St = StateNow();
	if (!St || !A || !RiderOf(A)) return;
	FDIGearSpot& S = St->HostSpot(A->GetFName());
	S.On = nullptr;
	S.Loc = A->GetActorLocation();
	S.Yaw = float(A->GetActorRotation().Yaw);
	S.Pitch = float(A->GetActorRotation().Pitch);
	S.Roll = float(A->GetActorRotation().Roll);
	St->HostChanged();
}

// ---- axle stands ----

bool UDIGearSubsystem::IsStand(const AActor* A) const
{
	const FPiece* P = PieceOf(A);
	return P && P->Kind && P->Kind->Prop == "axle_stand";
}

float UDIGearSubsystem::RaiseOf(const AActor* A) const
{
	const ADIGearState* St = State.Get();
	const FDIGearSpot* S = St && A ? St->Find(A->GetFName()) : nullptr;
	return S ? S->Raise : 0.f;
}

float UDIGearSubsystem::StandLowest(const AActor* A) const
{
	const FPiece* P = PieceOf(A);
	return P ? float((P->Box.Max.Z - P->Box.Min.Z) * FMath::Abs(P->Scale.Z)) : 0.f;
}

TArray<UDIGearSubsystem::FStandAt> UDIGearSubsystem::StandsDown() const
{
	TArray<FStandAt> Out;
	const ADIGearState* St = State.Get();
	for (const TPair<FName, FPiece>& It : Pieces)
	{
		const FPiece& P = It.Value;
		AActor* A = P.Actor.Get();
		if (!A || A->IsHidden() || !P.Kind || P.Kind->Prop != "axle_stand") continue;
		const FDIGearSpot* S = St ? St->Find(It.Key) : nullptr;
		if (S && (S->By || S->On)) continue;
		const FVector Top = A->GetActorTransform().TransformPosition(FVector(P.Box.GetCenter().X, P.Box.GetCenter().Y, P.Box.Max.Z));
		Out.Add(FStandAt{A, Top + FVector(0, 0, S ? S->Raise : 0.f)});
	}
	return Out;
}

bool UDIGearSubsystem::HostStandUnder(const FPiece& P, const FVector& Loc, float Yaw, float& Raise, FString& Why) const
{
	Why.Reset();
	Raise = -1.f;
	const FTransform At(FRotator(0.f, Yaw, 0.f), Loc, P.Scale);
	const FVector Head = At.TransformPosition(FVector(P.Box.GetCenter().X, P.Box.GetCenter().Y, P.Box.Max.Z));
	int32 Place = -1;
	FVector Point;
	const UDITeardownComponent* TD = UDITeardownComponent::PlaceNear(GetWorld(), Head, float(DeadIronGear::StandHoldsCm), Place, Point);
	if (!TD || Head.Z > Point.Z + 10.0) return false;
	if (TD->HasJack(Place))
	{
		Why = TEXT("The jack is under that point: put the stand under another");
		return true;
	}
	const double R = DeadIronGear::StandRaiseUnder(Point.Z - Head.Z);
	if (R < 0.0)
	{
		Why = FString::Printf(TEXT("No room under %s for the stand: jack her up %.0f cm more"), *TD->JackPlaceName(Place), FMath::Max(1.0, Head.Z + 0.5 - Point.Z));
		return true;
	}
	Raise = float(R);
	return true;
}

bool UDIGearSubsystem::HostRaise(APawn* Who, AActor* A, int32 Notches, FString& Why)
{
	ADIGearState* St = StateNow();
	const FPiece* P = PieceOf(A);
	if (!St || !Who || !P || !IsStand(A) || Notches == 0 || A->IsHidden()) return false;
	if (HolderOf(A))
	{
		Why = TEXT("Put it down first");
		return false;
	}
	if (FVector::Dist2D(Who->GetActorLocation(), A->GetActorLocation()) > DeadIronGear::HostNear)
	{
		Why = TEXT("Too far away");
		return false;
	}
	const float Was = RaiseOf(A);
	const float Now = float(DeadIronGear::StepStandRaise(Was, Notches));
	if (FMath::IsNearlyEqual(Now, Was))
	{
		Why = Notches > 0 ? TEXT("It's wound up as far as it goes") : TEXT("It's wound right down");
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: %s: %d notches from %.2f cm come to %.2f cm (max %.1f): %s"), *A->GetName(), Notches, Was, Now,
			DeadIronGear::StandRaiseMax, *Why);
		return false;
	}
	// Under one of her points: not while she rests on it, and never wound up into her (a stand holds; the jack lifts).
	const FVector Head = A->GetActorTransform().TransformPosition(FVector(P->Box.GetCenter().X, P->Box.GetCenter().Y, P->Box.Max.Z)) + FVector(0, 0, Was);
	int32 Place = -1;
	FVector Point;
	if (const UDITeardownComponent* TD = UDITeardownComponent::PlaceNear(GetWorld(), Head, float(DeadIronGear::StandHoldsCm), Place, Point))
		if (Head.Z <= Point.Z + 10.0)
		{
			if (Point.Z - Head.Z < 1.5)
			{
				Why = TEXT("She's resting on it: take her weight off it with the jack first");
				return false;
			}
			if (Head.Z + (Now - Was) > Point.Z - 0.5)
			{
				Why = TEXT("Any higher and it would lift her: the jack lifts her, the stand holds her");
				return false;
			}
		}
	const bool bNew = St->Find(A->GetFName()) == nullptr;
	FDIGearSpot& S = St->HostSpot(A->GetFName());
	if (bNew)
	{
		// (Never moved: it lies where the shed put it.)
		S.Loc = A->GetActorLocation();
		S.Yaw = float(A->GetActorRotation().Yaw);
	}
	S.Raise = Now;
	St->HostChanged();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: the %s (%s) wound %d notches from %.1f to %.1f cm (its head %.0f cm up)"), *Label(A), *A->GetName(), Notches, Was, Now,
		StandLowest(A) + Now);
	return true;
}

void UDIGearSubsystem::ShowPin(FPiece& P, float Raise)
{
	AActor* A = P.Actor.Get();
	if (!A) return;
	UStaticMesh* PinM = DIFittings::Mesh(TEXT("StandPin"));
	if (!P.Pin.IsValid())
	{
		// The stand's ratchet bar and its cradle (Tools/fittings standPin: its origin in the cradle's seat, the bar
		// 40 cm down from it into the stand's tube), in its own zinc-plated steel.
		if (!PinM) return;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A, TEXT("StandPin"));
		C->SetStaticMesh(PinM);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(A->GetRootComponent());
		C->RegisterComponent();
		C->SetVisibility(false);
		P.Pin = C;
	}
	UStaticMeshComponent* Pin = P.Pin.Get();
	if (!Pin) return;
	const bool bShow = Raise > 0.1f && !A->IsHidden();
	if (Pin->IsVisible() != bShow) Pin->SetVisibility(bShow);
	if (!bShow)
	{
		// Put away: shrunk to a speck inside the stand. Hidden at its own size (the bar 40 cm down from its seat)
		// it would still count in the actor's bounds and could put its bottom under the floor (0.9.0: gear:pickup and
		// stand:fetch found "no room to stand" beside every stand when the engine shapes did that).
		const FVector Mid = P.Box.GetCenter();
		if (Pin->GetRelativeScale3D().GetAbsMax() > 0.002)
		{
			Pin->SetRelativeLocationAndRotation(Mid, FRotator::ZeroRotator);
			Pin->SetRelativeScale3D(FVector(0.001));
		}
		return;
	}
	// In the actor's own (scaled) frame: the cradle's seat Raise over the stand's top (where she rests: the stand's
	// head), the bar down into its tube; the actor's scale undone so the pin is its real size.
	const FVector Sc(FMath::Max(0.01, FMath::Abs(P.Scale.X)), FMath::Max(0.01, FMath::Abs(P.Scale.Y)), FMath::Max(0.01, FMath::Abs(P.Scale.Z)));
	const FVector Mid = P.Box.GetCenter();
	const double Top = P.Box.Max.Z + Raise / Sc.Z;
	const FTransform Placed = DIFittings::Put(PinM, FTransform(FVector(Mid.X, Mid.Y, Top)));
	// (The mesh's axes each lie along one of the actor's: each undoes that axis's scale.)
	FVector Undo(1.0);
	for (int32 j = 0; j < 3; j++)
	{
		const FVector D = Placed.GetRotation().RotateVector(FVector(j == 0 ? 1.0 : 0.0, j == 1 ? 1.0 : 0.0, j == 2 ? 1.0 : 0.0)).GetAbs();
		Undo[j] = 1.0 / (D.X >= D.Y && D.X >= D.Z ? Sc.X : (D.Y >= D.Z ? Sc.Y : Sc.Z));
	}
	Pin->SetRelativeLocationAndRotation(Placed.GetLocation(), Placed.GetRotation());
	Pin->SetRelativeScale3D(Undo);
}

// ---- Chaos (Docs/Physics.md) ----

bool UDIGearSubsystem::OnShelf(const AActor* A) const
{
	const UWorld* W = GetWorld();
	if (!W || !A) return false;
	FVector Mid, Half;
	A->GetActorBounds(true, Mid, Half);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIGearOnShelf), false, A);
	return W->LineTraceSingleByChannel(Hit, Mid, FVector(Mid.X, Mid.Y, Mid.Z - Half.Z - 8.0), ECC_Visibility, Q) && Hit.GetActor() &&
		Hit.GetActor()->ActorHasTag(FDICarryPlace::ShelfTag);
}

bool UDIGearSubsystem::WantsSim(FPiece& P, const FDIGearSpot* S, float Dt)
{
	AActor* A = P.Actor.Get();
	if (!P.bCanSim || !A || A->IsHidden() || !P.Kind) return false;
	if (S && (S->By || S->On)) return false;
	if (P.Kind->Prop == "axle_stand")
	{
		// A stand wound up, or one a truck rests on (or is lowered onto): it holds her, still.
		if (S && S->Raise > 0.f) return false;
		P.LoadedCheck -= Dt;
		if (P.LoadedCheck <= 0.f)
		{
			P.LoadedCheck = 0.5f;
			const FVector Head = A->GetActorTransform().TransformPosition(FVector(P.Box.GetCenter().X, P.Box.GetCenter().Y, P.Box.Max.Z));
			int32 Place = -1;
			FVector Point;
			P.bLoaded = UDITeardownComponent::PlaceNear(GetWorld(), Head, float(DeadIronGear::StandHoldsCm), Place, Point) && Head.Z <= Point.Z + 10.0 && Point.Z - Head.Z < 1.5;
		}
		if (P.bLoaded) return false;
	}
	// A generator running (or being started) shakes where it stands (ADIWorkPower::Shake), held still: its
	// own shudder fed to Chaos walked it about the floor (0.13.0, the person: "generators should vibrate but
	// stay in the same place"). Stopped, it is a loose thing again.
	if (const ADIWorkPower* Power = ADIWorkPower::Find(this))
		if (const FDIGenerator* G = Power->StateOf(A); G && (G->bRunning || G->Starting > 0.f)) return false;
	// On a shelf's board it lies at rest, not simulated (as the kit does: ADIKitItem::HostLay, carrying.md).
	if (!P.bSim && OnShelf(A)) return false;
	return true;
}

void UDIGearSubsystem::SetSim(FPiece& P, bool bOn)
{
	AActor* A = P.Actor.Get();
	UPrimitiveComponent* C = A ? Cast<UPrimitiveComponent>(A->GetRootComponent()) : nullptr;
	if (!C || (bOn && !P.bCanSim))
	{
		P.bSim = false;
		return;
	}
	if (bOn && !P.bBody)
	{
		DIPhysics::FBody B;
		B.Kg = float(P.Kind->Kg);
		B.Material = FName(UTF8_TO_TCHAR(P.Kind->Mat.c_str()));
		B.bCCD = P.Kind->Kg < 15.0;
		B.bStartAsleep = true;
		DIPhysics::MakeBody(C, B);
		C->SetCollisionObjectType(ECC_PhysicsBody);
		P.bBody = true;
	}
	if (bOn)
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		// Ropes' beads pass through the gear (Physics/DIRope). A machine's own lead and hose start at its outlet, inside
		// or under its hull, and their fastened end beads are kinematic (no weight to give): touching, they threw the
		// compressor on its side and the pressure washer 1.5 m up the moment it woke (PR 555's gear, washer and
		// work light tests). Set each time, as the riding code puts saved responses back.
		C->SetCollisionResponseToChannel(UDIRopeComponent::BeadChannel, ECR_Ignore);
		// Set down a little into something (a truck bed's hull, her side), it comes out slowly instead of being
		// thrown: b10's generator, put on a Chaos Ranger's bed, was flung 1.6 m up and 5 m off, and she went over.
		C->BodyInstance.SetOverrideMaxDepenetrationVelocity(true);
		C->BodyInstance.SetMaxDepenetrationVelocity(50.f);
	}
	C->SetSimulatePhysics(bOn);
	P.bSim = bOn;
	P.bSimSpot = false;
	P.SentAgo = 0.f;
}

bool UDIGearSubsystem::HostRideLoose(FName Id, FPiece& P, const FDIGearSpot& S, ADITruck* T, float Dt)
{
	ADIGearState* St = StateNow();
	AActor* A = P.Actor.Get();
	if (!St || !A || !T || !T->UsesPhysicsBody() || !P.bCanSim || !P.Kind || !P.Kind->bPhysics) return false;
	if (!P.bSim)
	{
		// Just put on her: where it was put in her frame (a centimetre up, clear of her bed), going as fast as her
		// bed there, and Chaos has it.
		ShowHeld(P, false, false, false);
		FTransform At = FTransform(S.OnRot, FVector(S.OnLoc) + FVector(0, 0, 1.0)) * T->GetActorTransform();
		// (Let down onto what is really there: her body is convex hulls, and a wheel arch's hull is a solid block in
		// her bed, so a spot worked out from her floor can be inside one. Laid there, Chaos threw it: b10/b11, the
		// small generator put on the bay Ranger's bed flew 3.7 m up and 7 m off, and once rolled her.)
		if (UPrimitiveComponent* C = Cast<UPrimitiveComponent>(A->GetRootComponent()))
		{
			// (Swept as it collides, by its own responses; only a hit on her counts, below.)
			FComponentQueryParams Q(SCENE_QUERY_STAT(DIGearSetDown), A);
			TArray<FHitResult> Hits;
			const FVector From = At.GetLocation() + FVector(0, 0, 60.0), To = At.GetLocation() - FVector(0, 0, 30.0);
			GetWorld()->ComponentSweepMulti(Hits, C, From, To, At.GetRotation(), Q);
			for (const FHitResult& H : Hits)
				if (H.GetActor() == T && !H.bStartPenetrating)
				{
					const double Up = H.Location.Z + 1.0 - At.GetLocation().Z;
					// (What it rests on and how high, in her frame: her hulls are simple shapes, and a thin part's is
					// one box (Tools/ue_build_workshop.py part_collision), so a bed's box may stand to its rails.)
					UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: the %s set down on %s's %s, %.0f cm above the spot asked for (its foot at %.0f cm in her frame)"),
						   *Label(A), *T->GetName(), *GetNameSafe(H.GetComponent()), Up, T->GetActorTransform().InverseTransformPosition(H.ImpactPoint).Z);
					if (Up > 0.5) At.AddToTranslation(FVector(0, 0, Up));
					break;
				}
		}
		A->SetActorLocationAndRotation(At.GetLocation(), At.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		SetSim(P, true);
		if (UPrimitiveComponent* C = Cast<UPrimitiveComponent>(A->GetRootComponent()))
		{
			// (Put there again now it simulates: its body took up the place it last had in Chaos, the shed, and the
			// welder cart set on a truck "slid off" back to where it started, 9 Dec, weld test.)
			A->SetActorLocationAndRotation(At.GetLocation(), At.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
			C->WakeAllRigidBodies();
			if (const UPrimitiveComponent* Bed = Cast<UPrimitiveComponent>(T->GetRootComponent()))
				C->SetPhysicsLinearVelocity(Bed->GetPhysicsLinearVelocityAtPoint(At.GetLocation()));
		}
		P.OffAgo = 0.f;
		P.SentAgo = 0.f;
		return true;
	}
	// Slid off her (its foot off her floor and roof for half a second, or she has gone over): it lies where it fell.
	P.OffAgo = FDILoadSpace::Holds(T, A) ? 0.f : P.OffAgo + Dt;
	if (P.OffAgo > 0.5f)
	{
		FDIGearSpot& W = St->HostSpot(Id);
		W.On = nullptr;
		W.Loc = A->GetActorLocation();
		const FRotator R = A->GetActorRotation();
		W.Yaw = float(R.Yaw);
		W.Pitch = float(R.Pitch);
		W.Roll = float(R.Roll);
		P.SimSpot = FTransform(R.Quaternion(), A->GetActorLocation());
		P.bSimSpot = true;
		P.OffAgo = 0.f;
		St->HostChanged();
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] gear: the %s slid off %s, at %s (%.0f cm from her)"), *Label(A), *T->GetName(), *A->GetActorLocation().ToCompactString(), float(FVector::Dist(A->GetActorLocation(), T->GetActorLocation())));
		return true;
	}
	// Where it lies on her, in her frame, ten times a second at most (the others put it there on their copy of her,
	// so it rides smoothly with her between).
	P.SentAgo += Dt;
	if (P.SentAgo < 0.1f) return true;
	const FTransform Rel = A->GetActorTransform().GetRelativeTransform(T->GetActorTransform());
	if (FVector::DistSquared(Rel.GetLocation(), FVector(S.OnLoc)) < 0.25 && Rel.GetRotation().AngularDistance(S.OnRot.Quaternion()) < FMath::DegreesToRadians(0.5)) return true;
	P.SentAgo = 0.f;
	FDIGearSpot& W = St->HostSpot(Id);
	W.OnLoc = Rel.GetLocation();
	W.OnRot = Rel.Rotator();
	St->HostChanged();
	return true;
}

void UDIGearSubsystem::HostSendPose(FName Id, FPiece& P, float Dt)
{
	ADIGearState* St = StateNow();
	AActor* A = P.Actor.Get();
	if (!St || !A) return;
	P.SentAgo += Dt;
	// (Ten times a second at most: the others ease between.)
	if (P.SentAgo < 0.1f) return;
	const FDIGearSpot* S = St->Find(Id);
	const FVector Was = S ? FVector(S->Loc) : P.Home.GetLocation();
	const FQuat WasQ = S ? FRotator(S->Pitch, S->Yaw, S->Roll).Quaternion() : P.Home.GetRotation();
	const FTransform Now = A->GetActorTransform();
	if (FVector::DistSquared(Now.GetLocation(), Was) < 0.25 && Now.GetRotation().AngularDistance(WasQ) < FMath::DegreesToRadians(0.5)) return;
	P.SentAgo = 0.f;
	FDIGearSpot& W = St->HostSpot(Id);
	const FRotator R = Now.Rotator();
	W.Loc = Now.GetLocation();
	W.Yaw = float(R.Yaw);
	W.Pitch = float(R.Pitch);
	W.Roll = float(R.Roll);
	// (Its own pose: Apply mustn't take it for a spot set from outside.)
	P.SimSpot = FTransform(FRotator(W.Pitch, W.Yaw, W.Roll).Quaternion(), FVector(W.Loc));
	P.bSimSpot = true;
	St->HostChanged();
}
