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
#include "Gear/Gear.h"
#include "Kit/DIKitComponent.h"
#include "Misc/Paths.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/SimJson.h"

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
	// Placed as static by the shed's builder: movable now (every machine), so it can be put elsewhere.
	if (USceneComponent* Root = A->GetRootComponent()) Root->SetMobility(EComponentMobility::Movable);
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
		if (ADITruck* T = Cast<ADITruck>(Hit.GetActor())) return T;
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
	FDIGearSpot& S = St->HostSpot(A->GetFName());
	S.By = Who;
	S.bPush = P->Kind->Move == DeadIronGear::EMove::Push;
	S.Reach = 0.f;
	S.KeepYaw = float(DeadIronGear::Wrap(A->GetActorRotation().Yaw - Who->GetActorRotation().Yaw));
	S.Loc = A->GetActorLocation();
	S.Yaw = float(A->GetActorRotation().Yaw);
	S.On = nullptr;   // (off her bed, if it rode on a truck)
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
	if (!St || !A || bPush)
	{
		Why = TEXT("You're not carrying anything");
		return false;
	}
	const FPiece* P = PieceOf(A);
	const FGearFrame F = FrameOf(P->Box, P->Scale, Yaw, 0.f);
	const FVector Foot = Loc + F.Turn.RotateVector(F.Bottom);
	const FVector D = Foot - Who->GetActorLocation();
	if (!DeadIronGear::HostCanPutDown(D.X, D.Y, D.Z + Who->GetSimpleCollisionHalfHeight(), F.HalfDepth))
	{
		Why = TEXT("Too far away to put it there");
		return false;
	}
	FDIGearSpot& S = St->HostSpot(A->GetFName());
	S.By = nullptr;
	S.bPush = false;
	S.Loc = Loc;
	S.Yaw = Yaw;
	// Put down on a truck (her bed, her deck): it rides with her from now on.
	S.On = TruckUnder(A, Who, Foot);
	if (AActor* T = S.On.Get())
	{
		const FTransform Her = T->GetActorTransform();
		S.OnLoc = Her.InverseTransformPosition(Loc);
		S.OnRot = Her.InverseTransformRotation(FRotator(0.f, Yaw, 0.f).Quaternion()).Rotator();
	}
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->ClearHandsBusy(BusyName);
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
	if (W->SweepSingleByChannel(Hit, Start, End, F1.Turn, ECC_PhysicsBody, FCollisionShape::MakeBox(Half), Q, R))
	{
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
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] gear: the %s caught on something, let go"), *Label(A));
		P.StuckFor = 0.f;
		HostLetGo(Who);
	}
}

// ---- every machine ----

void UDIGearSubsystem::ShowHeld(FPiece& P, bool bHeld, bool bPush, bool bRiding)
{
	AActor* A = P.Actor.Get();
	const uint8 Look = bRiding ? 3 : (!bHeld ? 0 : (bPush ? 2 : 1));
	if (!A || P.Look == Look) return;
	const bool bWasRiding = P.Look == 3;
	P.Look = Look;
	// Carried: no collision (it's in your arms); pushed: solid to everything but people (it goes in front
	// of them); put down: solid again; riding on a truck: only looked at (the line a look traces).
	A->SetActorEnableCollision(Look != 1 && !A->IsHidden());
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
			St->HostChanged();
		}
		// Lying where it was put.
		ShowHeld(P, false, false);
		const FVector L(S->Loc);
		if (FVector::DistSquared(A->GetActorLocation(), L) > 0.25 || FMath::Abs(DeadIronGear::Wrap(A->GetActorRotation().Yaw - S->Yaw)) > 0.2)
			A->SetActorLocationAndRotation(L, FRotator(0.f, S->Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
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
		// (Held now: where it is now.)
		// (Held now, or under someone lying on it: where it is now.)
		const bool bNow = S.By || Cast<APawn>(S.On.Get());
		const FVector L = bNow ? A->GetActorLocation() : FVector(S.Loc);
		const float Y = bNow ? float(A->GetActorRotation().Yaw) : S.Yaw;
		Out += FString::Printf(TEXT("%s %.1f %.1f %.1f %.2f\n"), *S.Id.ToString(), L.X, L.Y, L.Z, Y);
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
		TArray<FString> F;
		Line.ParseIntoArrayWS(F);
		if (F.Num() != 5 || !Pieces.Contains(FName(*F[0]))) continue;
		FDIGearSpot& S = St->HostSpot(FName(*F[0]));
		S.By = nullptr;
		S.bPush = false;
		S.Loc = FVector(FCString::Atof(*F[1]), FCString::Atof(*F[2]), FCString::Atof(*F[3]));
		S.Yaw = FCString::Atof(*F[4]);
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
	St->HostChanged();
}
