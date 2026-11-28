// A piece of the recovery kit in the world (Dead Iron KitPiece): a plank, the shovel, the tree strap
// with its snatch block, the kinetic rope. It is a thing of the kit (ADIKitItem, rows "plank",
// "shovel", "strap", "kineticRope" in Data/Kit/items.json), so it is carried, picked up (left mouse)
// and put down (G) as the kit's own things are; the host's UDIRecoverySubsystem keeps its piece of the
// RecoveryWorld in step.
//
// While it rides on her truck it is not in the world at all (her kit is counted, and taken from her
// tail). Lying loose it is Unreal's physics (Chaos), as any dropped thing. A plank LAID is the sim's:
// the wheels stand on it there, so it is held still where the sim says it lies (pressed in as it
// sinks), and once it cracks it is let go to physics again, broken. A strap rigged round a tree and a
// rope between two trucks are drawn by ADIRecoveryState, and are not items until taken off again.
#pragma once

#include "CoreMinimal.h"
#include "Kit/DIKitItem.h"
#include "DIRecoveryPiece.generated.h"

UCLASS()
class ADIRecoveryPiece : public ADIKitItem
{
	GENERATED_BODY()

public:
	ADIRecoveryPiece();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Host: which piece of the RecoveryWorld's kit it is.
	void HostSetPiece(int32 InPiece) { Piece = InPiece; }
	int32 PieceIndex() const { return Piece; }
	// Host: laid by the sim (a plank under a wheel: held where it lies), or let go to physics.
	void HostHoldLaid(const FTransform& At);
	void HostLetLie();
	bool IsHeldLaid() const { return bHeldLaid; }
	void HostSetHealth(float H);
	float Health() const { return PieceHealth; }
	// Who last had it in their hands (host).
	APawn* LastHolder() const { return Last.Get(); }
	// The next put-down is to this place (the plank laid where you look), not at your feet.
	void HostLayNextAt(const FTransform& At)
	{
		NextLay = At;
		bNextLay = true;
	}
	bool TakeNextLay(FTransform& Out)
	{
		Out = NextLay;
		const bool b = bNextLay;
		bNextLay = false;
		return b;
	}

protected:
	virtual void OnTaken(APawn* Who) override;
	virtual void OnLaid(const FTransform& At) override;
	virtual void BuildShape() override;

private:
	UPROPERTY(Replicated)
	int32 Piece = -1;
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	float PieceHealth = 1.f;
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	bool bHeldLaid = false;
	UFUNCTION()
	void OnRep_Look();
	FName Built;
	TWeakObjectPtr<APawn> Last;
	FTransform NextLay;
	bool bNextLay = false;
	bool bRefused = false;
};
