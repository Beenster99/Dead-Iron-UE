// Where a carried thing will go down: the orange square on the floor (Docs/Gear.md; Torque Shed's
// walker.gd carry_reach). One for every held thing in the game, so they all go down the same way (the
// person, 2026-11-29): a loose part (Workshop/DIWorkshopHands), a thing of the kit (the hoist's remote, a
// jerry can: Gear/DICarryHands) and the shed's equipment (Gear/DIGearSubsystem).
//
// The square is the thing's own footprint, turned as it will lie, arm's length plus a reach the mouse
// wheel moves (Sim/Gear ReachStep, ReachMin..ReachMax) ahead of you, short of walls (two traces, low and
// at waist height), or where you look down at the floor near you; on whatever is under it. Looking at a
// shelf (a shed prop tagged DIShelf, with its own triangles for collision: Data/Shed/layout.json) puts the
// square on the board you look at (the person, 2026-11-30: "Items should be placeable on these shelves"). Orange where it
// fits, red where a box test there hits something (a truck, another part, someone). Drawn on the HUD's
// canvas over everything (never geometry in the floor's plane, so it can't z-fight).
#pragma once

#include "CoreMinimal.h"

class AActor;
class APawn;
class APlayerController;
class UCanvas;

struct FDICarryPlace
{
	// The wheel's reach from arm's length (cm), kept per thing carried.
	float Reach = 0.f;
	TWeakObjectPtr<const AActor> For;
	bool bShown = false;
	bool bOk = false;
	// The square is on a shelf's board (a shed prop tagged ShelfTag) and not on the floor.
	bool bShelf = false;
	static const FName ShelfTag;
	// Where the thing's actor goes (its rotation, location and its own scale), and its bottom's middle.
	FTransform ActorAt;
	FVector Foot = FVector::ZeroVector;
	float Yaw = 0.f;

	// Works the square out for Thing this frame. Box: its bounds in its own (unscaled actor) frame;
	// KeepYaw: how it lies turned from the way you face (degrees); NotchesFurther: the wheel this frame.
	void Update(APawn* P, APlayerController* PC, const AActor* Thing, const FBox& Box, const FVector& Scale, float KeepYaw, int32 NotchesFurther,
		const TArray<const AActor*>& AlsoIgnore = TArray<const AActor*>());
	void Hide()
	{
		bShown = false;
		For.Reset();
	}
	void Draw(UCanvas* Canvas) const;

	// A thing's bounds in its own frame (every primitive with collision or a mesh), unscaled.
	static FBox LocalBox(const AActor* A);
	// The wheel this frame on the owner's machine: notches further (+) or nearer (-).
	static int32 Wheel(const APlayerController* PC);
	// Left mouse or G pressed this frame (the put-down keys), the pad's too.
	static bool PutDownPressed(const APlayerController* PC);

private:
	FBox Box = FBox(ForceInit);
	float FaceYaw = 0.f;
	double HalfDepth = 0.0;
};
