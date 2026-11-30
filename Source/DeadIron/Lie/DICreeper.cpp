// Docs/Lie.md. The creeper (DICreeper.h).
#include "Lie/DICreeper.h"

#include "Components/CapsuleComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "Game/DICharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/Gear.h"
#include "Sim/Lie/Lie.h"

const TCHAR* FDICreeper::Kind = TEXT("creeper");

bool FDICreeper::Is(const AActor* A)
{
	const UDIGearSubsystem* G = A ? UDIGearSubsystem::Get(A) : nullptr;
	const DeadIronGear::Kind* K = G ? G->KindOf(A) : nullptr;
	return K && K->Prop == TCHAR_TO_UTF8(Kind);
}

bool FDICreeper::Free(const AActor* A)
{
	const UDIGearSubsystem* G = A ? UDIGearSubsystem::Get(A) : nullptr;
	return G && Is(A) && !G->HolderOf(A) && !G->RiderOf(A);
}

TArray<AActor*> FDICreeper::All(const UObject* WorldContext)
{
	TArray<AActor*> Out;
	if (const UDIGearSubsystem* G = UDIGearSubsystem::Get(WorldContext))
		for (AActor* A : G->All())
		{
			// (Hidden ones too: the tests buy them.)
			for (const FName& T : A->Tags)
				if (T.ToString() == FString(TEXT("Prop:")) + Kind || T.ToString() == FString(TEXT("DIGearKind_")) + Kind)
				{
					Out.Add(A);
					break;
				}
		}
	return Out;
}

AActor* FDICreeper::FindFor(const APawn* Who, const FVector& Eye, const FVector& Dir)
{
	UWorld* W = Who ? Who->GetWorld() : nullptr;
	if (!W) return nullptr;
	using DeadIronLie::FCreeper;
	// Looked at.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DICreeperLook), false, Who);
	FHitResult Hit;
	if (W->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * float(FCreeper::LookReach), ECC_Visibility, Q))
		if (AActor* A = Hit.GetActor())
			if (Free(A)) return A;
	// Or stood over / beside: the nearest within reach of your feet.
	const UDIGearSubsystem* G = UDIGearSubsystem::Get(Who);
	if (!G) return nullptr;
	const FVector Me = Who->GetActorLocation();
	AActor* Best = nullptr;
	double BestD = FCreeper::Near;
	for (AActor* A : G->All())
	{
		if (!Free(A)) continue;
		FVector Mid, Half;
		A->GetActorBounds(false, Mid, Half);
		const FVector Near(FMath::Clamp(Me.X, Mid.X - Half.X, Mid.X + Half.X), FMath::Clamp(Me.Y, Mid.Y - Half.Y, Mid.Y + Half.Y), Me.Z);
		const double D = FVector::Dist2D(Me, Near);
		if (D < BestD && FMath::Abs(Mid.Z - Me.Z) < 200.0)
		{
			BestD = D;
			Best = A;
		}
	}
	return Best;
}

FVector FDICreeper::HeadDir(const AActor* A)
{
	const UDIGearSubsystem* G = UDIGearSubsystem::Get(A);
	if (!G) return FVector::ForwardVector;
	const FBox B = G->BoxOf(A);
	if (!B.IsValid) return FVector::ForwardVector;
	// Its long way across the floor; its origin sits behind the middle of it (towards the feet), so the
	// box's middle is on the head's side (Tools/upgrades/make_upgrade_models.py creeper, FCreeper::HeadBias).
	const FVector C = B.GetCenter(), E = B.GetExtent();
	if (E.X >= E.Y) return FVector(C.X >= 0.0 ? 1.0 : -1.0, 0.0, 0.0);
	return FVector(0.0, C.Y >= 0.0 ? 1.0 : -1.0, 0.0);
}

FTransform FDICreeper::UnderRider(const AActor* A)
{
	const UDIGearSubsystem* G = UDIGearSubsystem::Get(A);
	const FBox B = G ? G->BoxOf(A) : FBox(ForceInit);
	const FVector Scale = A->GetActorScale3D();
	// Turned so its head is the rider's forward; its middle back along him from his eye (the feet frame's
	// origin is under his eye), its bottom on the floor.
	const FVector H = HeadDir(A);
	const FQuat Turn = FRotator(0.f, -float(FMath::RadiansToDegrees(FMath::Atan2(H.Y, H.X))), 0.f).Quaternion();
	const FVector Mid = B.IsValid ? B.GetCenter() * Scale : FVector::ZeroVector;
	const double Bottom = B.IsValid ? B.Min.Z * Scale.Z : 0.0;
	FVector At = FVector(-DeadIronLie::CreeperMidBehindEye(), 0.0, 0.0) - Turn.RotateVector(FVector(Mid.X, Mid.Y, 0.0));
	At.Z = -Bottom + 0.3;
	return FTransform(Turn, At, Scale);
}

bool FDICreeper::HostLieOn(ADICharacter* Who, AActor* A, FString& Why)
{
	UDIGearSubsystem* G = UDIGearSubsystem::Get(A);
	UCapsuleComponent* Cap = Who ? Who->GetCapsuleComponent() : nullptr;
	if (!G || !Cap || !Is(A))
	{
		Why = TEXT("That isn't something to lie on");
		return false;
	}
	if (!Free(A))
	{
		Why = TEXT("Someone has the creeper");
		return false;
	}
	FVector Mid, Half;
	A->GetActorBounds(false, Mid, Half);
	const FVector Me = Who->GetActorLocation();
	const FVector Near(FMath::Clamp(Me.X, Mid.X - Half.X, Mid.X + Half.X), FMath::Clamp(Me.Y, Mid.Y - Half.Y, Mid.Y + Half.Y), Me.Z);
	if (FVector::Dist2D(Me, Near) > DeadIronLie::FCreeper::LookReach + 60.0)
	{
		Why = TEXT("Too far from the creeper");
		return false;
	}
	// Onto it: his head at its head end, facing the way he faces, his feet on the floor it stands on.
	const FVector Fwd = FRotator(0.f, Who->GetActorRotation().Yaw, 0.f).Vector();
	const FBox B = G->BoxOf(A);
	const float FloorZ = B.IsValid ? float(A->GetActorLocation().Z + B.Min.Z * A->GetActorScale3D().Z) : float(Mid.Z - Half.Z);
	const FVector Eye = FVector(Mid.X, Mid.Y, 0.0) + Fwd * DeadIronLie::CreeperMidBehindEye();
	Who->SetActorLocation(FVector(Eye.X, Eye.Y, FloorZ + Cap->GetScaledCapsuleHalfHeight() + 1.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (!G->HostRide(A, Who, UnderRider(A)))
	{
		Why = TEXT("Someone has the creeper");
		return false;
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] lie: %s lies on the creeper %s"), *Who->GetName(), *A->GetName());
	return true;
}

void FDICreeper::HostGetOff(ADICharacter* Who, AActor* A)
{
	if (UDIGearSubsystem* G = UDIGearSubsystem::Get(A))
		if (G->RiderOf(A) == Who) G->HostUnride(A);
}
