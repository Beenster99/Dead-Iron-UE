#include "Wade/DIWadeComponent.h"

#include "Components/CapsuleComponent.h"
#include "Game/DICharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Water/DIWaterSubsystem.h"

UDIWadeComponent::UDIWadeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (Before the movement, so this frame's move feels this frame's water.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UDIWadeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ADICharacter* Who = Cast<ADICharacter>(GetOwner());
	if (!Who) return;
	// (Where their movement runs: the host, and the player's own machine. Others only see them move.)
	if (!Who->HasAuthority() && !Who->IsLocallyControlled()) return;
	UCharacterMovementComponent* Move = Who->GetCharacterMovement();
	const DeadIronSim::IWater* Water = UDIWaterSubsystem::WaterOf(this);
	Result = DeadIronSim::WadeResult();
	DepthNow = 0.f;
	if (Water && Move && Move->IsMovingOnGround())
	{
		// Their feet: the capsule's bottom. (The water's depth over their feet, not over the ground under
		// the water: on a bridge's deck they are dry.)
		const FVector At = Who->GetActorLocation();
		const double Feet = (At.Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) / 100.0;
		DeadIronSim::WaterHere W;
		if (Water->At(UDIWaterSubsystem::SimX(At), UDIWaterSubsystem::SimZ(At), W) && W.Surface > Feet)
		{
			DepthNow = float(W.Surface - Feet);
			const FVector V = Move->Velocity / 100.0;
			// (Unreal X, Y are the sim's x, z.)
			Result = DeadIronSim::Wade(DepthNow, W.CurrentX, W.CurrentZ, V.X, V.Y, Tuning);
			if (Result.PushX != 0 || Result.PushZ != 0) Move->AddForce(FVector(Result.PushX, Result.PushZ, 0.0) * 100.0 * Move->Mass);
		}
	}
	const float Pace = float(Result.SpeedScale);
	if (!FMath::IsNearlyEqual(Pace, PaceSet, 0.01f))
	{
		PaceSet = Pace;
		Who->SetWaterPace(Pace);
	}
}
