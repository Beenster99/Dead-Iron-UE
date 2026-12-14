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
//
// Looking at a truck's load space (her load floor, the floor behind a car's seats, her roof: Gear/DILoadSpace)
// puts the square on it, turned square to her and brought in from her edges (the person, 2026-12-01: "When
// you pick them up we should get an orange square in the boot of the scout and kintail"). Red there too if it
// is too big, something is already there, or her roof is out of reach (Note says why).
#pragma once

#include "CoreMinimal.h"

class AActor;
class ADIKitItem;
class ADITruck;
class APawn;
class APlayerController;
class UCanvas;
struct FCollisionQueryParams;

struct FDICarryPlace
{
	// The wheel's reach from arm's length (cm), kept per thing carried.
	float Reach = 0.f;
	TWeakObjectPtr<const AActor> For;
	bool bShown = false;
	bool bOk = false;
	// (Tests) Why the square is red, when it is: too big for the board, what it would go into, or a truck's part.
	FString WhyNot;
	// The square is on a shelf's board (a shed prop tagged ShelfTag) and not on the floor.
	bool bShelf = false;
	// The square is on a truck's load space (null: not): her floor, or her roof (bRoof).
	TWeakObjectPtr<ADITruck> Truck;
	bool bRoof = false;
	// Where on her it goes ("on her roof"; empty: not on a truck), and why the square is red there (empty: it isn't).
	FString Where;
	FString Note;
	// Whether the square may go onto trucks' load spaces, and onto their roofs (set by the hands before Update:
	// a loose part goes only in her load floor, with the cargo's packing).
	bool bLoadSpaces = true;
	bool bRoofs = true;
	static const FName ShelfTag;
	// Where the thing's actor goes (its rotation, location and its own scale), and its bottom's middle.
	FTransform ActorAt;
	FVector Foot = FVector::ZeroVector;
	float Yaw = 0.f;

	// Works the square out for Thing this frame. Box: its bounds in its own (unscaled actor) frame;
	// KeepYaw: how it lies turned from the way you face (degrees); NotchesFurther: the wheel this frame.
	void Update(APawn* P, APlayerController* PC, const AActor* Thing, const FBox& Box, const FVector& Scale, float KeepYaw, int32 NotchesFurther,
		const TArray<const AActor*>& AlsoIgnore = TArray<const AActor*>());
	// Only a truck's load space looked at (a thing pushed, a work light held: elsewhere they are let go of
	// where they are, not put down at a square). Shown only while one is looked at.
	void UpdateLoadOnly(APawn* P, APlayerController* PC, const AActor* Thing, const FBox& Box, const FVector& Scale, float KeepYaw,
		const TArray<const AActor*>& AlsoIgnore = TArray<const AActor*>());
	void Hide()
	{
		bShown = false;
		Truck.Reset();
		Where.Reset();
		Note.Reset();
		For.Reset();
	}
	// What a prompt says the put-down does: "put it down at the square", or "put it on her roof".
	FString PutWords() const;
	void Draw(UCanvas* Canvas) const;

	// A thing's bounds in its own frame (every primitive with collision or a mesh), unscaled.
	static FBox LocalBox(const AActor* A);
	// A thing of the kit's box in its own frame, unscaled (the hands' square is worked from this). Its mesh's
	// box; when its mesh is its root, not turned, moved or scaled by where it hangs (a fluid can's root is a
	// box scaled to the can: its actor's scale is that already, and counting it twice made the square a
	// fifth of a drain tub's height, so it was laid sunk in the floor and thrown about, 0.11.0).
	static FBox KitBox(const ADIKitItem* I);
	// The wheel this frame on the owner's machine: notches further (+) or nearer (-).
	static int32 Wheel(const APlayerController* PC);
	// Left mouse or G pressed this frame (the put-down keys), the pad's too.
	static bool PutDownPressed(const APlayerController* PC);

private:
	// The square onto the load space looked at, if one is (Box already set, scaled): true if it is.
	bool OntoLoadSpace(APawn* P, APlayerController* PC, const FVector& Scale, float KeepYaw, const FCollisionQueryParams& Q);
	void SetBox(const FBox& InBox, const FVector& Scale);
	// Under trucks: their one box round all of them left out of the query (each truck drawn with her model
	// has her parts' own boxes), so the square goes down on the floor under her where there's room.
	static void UnderTrucks(const UWorld* World, FCollisionQueryParams& Q);
	// Whether a box there would go into a part of a truck (her parts' boxes: Vehicle/DITruckReach).
	static bool IntoTruckPart(const UWorld* World, const FVector& Centre, const FQuat& Turn, const FVector& Half);
	FBox Box = FBox(ForceInit);
	float FaceYaw = 0.f;
	double HalfDepth = 0.0;
};
