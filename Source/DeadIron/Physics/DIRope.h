// A rope, cable, chain, strap, lead or hose as a real Chaos rope (Docs/Physics.md; the person's quality plan Q5,
// 2026-12-08: "replace the home-made winch cable and rope model with real physical cables").
//
// It is a chain of small Chaos bodies (beads, spheres the rope's thickness) each linked to the next by a
// physics constraint that lets them come together but never further apart than a link's length, so the chain
// is a rope: it sags under its own weight, lies on the ground and over a truck's bed or a log, piles up when
// slack and runs straight when pulled. Its two end beads are held where the rope is fastened (a fairlead, a
// hook, a tow point, a plug, a hand), moved there every frame as kinematic bodies so Chaos carries them along
// with a velocity and the beads behind follow; an end let go of (a line that snaps) falls free.
//
// Data/Physics/ropes.json says how thick and heavy each kind is and how far apart its beads are; the sums are
// Sim/Physics/PhysicsData (SimTest/Physics). It is drawn as its model (Tools/physics/blender_ropes.py: twisted
// wire, braided rope, webbing, chain, lead, hose) laid along the beads as spline meshes, so it bends smoothly.
//
// Every machine runs its own beads (a rope is only seen; what it pulls is the host's: today the recovery sim's
// winch and rope, and Hang's constraint for a load on a hook). The beads ignore people and looks (never trip
// anyone or block a click) and each other (a winch reeled in packs its beads close).
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DIRope.generated.h"

class UPhysicsConstraintComponent;
class UPrimitiveComponent;
class USphereComponent;
class USplineComponent;
class USplineMeshComponent;
class UStaticMesh;
class UMaterialInstanceDynamic;
class UMaterialInterface;

UCLASS(ClassGroup = (DeadIron), meta = (BlueprintSpawnableComponent))
class UDIRopeComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDIRopeComponent();

	// The beads' object channel (nothing else in the game uses it): a body that should never be shoved by a rope
	// ignores it (the shed's gear, whose own leads start inside it).
	static constexpr ECollisionChannel BeadChannel = ECC_Destructible;

	// Make a rope of a Data/Physics/ropes.json kind, never longer than MaxLengthCm (its beads are made for that:
	// a winch's whole drum). Hidden until Lay or SetEnd and SetLength show it.
	static UDIRopeComponent* Make(AActor* Owner, FName Kind, float MaxLengthCm);
	// Or as a default subobject (a lead on a machine): its kind and longest, in the constructor. Its beads are
	// made the first time it is laid.
	void Init(FName Kind, float MaxLengthCm);

	// Both ends fastened where they are now (world) and the rope this long (cm, never shorter than the gap):
	// the one call a winch, a tow rope or a lead makes each frame. Shows it.
	void Lay(const FVector& From, const FVector& To, float LengthCm);
	// One end (0 the start, 1 the far end) held at a world point.
	void SetEnd(int32 End, const FVector& World);
	// One end fastened to a component (a hook, a plug, a body; at Local in its frame, or its socket): it goes
	// where that goes.
	void BindEnd(int32 End, USceneComponent* To, FName Socket = NAME_None, const FVector& Local = FVector::ZeroVector);
	// One end let go: it falls with the rest (a line that broke, a lead pulled out). Lay or SetEnd fastens it again.
	void FreeEnd(int32 End);
	void SetLength(float Cm);
	// Shown (laid) or put away. Hiding the component (SetVisibility) puts it away too, and showing it lays it
	// again where it was last laid.
	float GetLength() const { return LengthCm; }
	void SetShown(bool bShow);
	bool IsShown() const { return bShown; }
	// Stowed: wound on its drum (a winch's cable home, its hook on its rest), only a short stub out of the
	// fairlead showing: drawn straight from end to end, its beads out of Chaos (no collision, not simulated).
	// 9 Dec: a home winch cable's beads, all of the drum's, packed into the few centimetres from her fairlead to
	// her hook rest inside her bumper, shoved her along at 1.5 m/s with her handbrake on and cost 40,000 contact
	// points a second a truck. Unstowed, it is laid out again and Chaos's once more. (A winch line pulled taut is
	// drawn so too: ADIRecoveryState::DrawWinches.)
	void SetStowed(bool bStow);
	bool IsStowed() const { return bStowed; }
	// Where it runs now, start to end (the beads, the ends where they are fastened).
	void GetPoints(TArray<FVector>& Out) const;
	// The rope's kind.
	FName Kind() const { return RopeKind; }
	// Another colour than its kind's (a red charger lead) or another material (the leads' M_DILead).
	void SetColour(const FLinearColor& C);
	void SetLookMaterial(UMaterialInterface* M);

	// A load hung on a rope (a part on a crane's hook, a lifting chain): a Chaos constraint from the hook (a body
	// or nothing: the world, at the hook) to the load's body at Local, letting it swing and come up to the hook
	// but never hang further than LengthCm below it. Host only (the load's body simulates there). Null if either
	// can't take it. Shorten or lengthen it with SetHangLength.
	static UPhysicsConstraintComponent* Hang(AActor* Owner, UPrimitiveComponent* Hook, const FVector& HookWorld, UPrimitiveComponent* Load, const FVector& LoadWorld, float LengthCm, FName RopeKind);
	static void SetHangLength(UPhysicsConstraintComponent* C, float LengthCm);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnUnregister() override;
	virtual void OnVisibilityChanged() override;

private:
	FName RopeKind;
	float MaxCm = 1000.f;
	float LengthCm = 100.f;
	float LinkNow = -1.f;   // the links' length the constraints were last given (cm)
	float DiaCm = 1.f;
	// How far over the ground a lead lying on it is drawn (cm), over its half thickness: the shed's concrete is
	// drawn displaced up to about this over its collision (Draw).
	static constexpr float FloorLiftCm = 0.6f;
	float BeadKg = 0.2f;
	bool bShown = false;     // its beads out and simulating
	bool bLaid = false;      // wanted out (Lay, SetShown(true)); shown while the component is visible too
	bool bBuilt = false;
	bool bFresh = true;      // (laid out again in a straight line the next time it shows)
	bool bStowed = false;    // (SetStowed: drawn end to end, beads out of Chaos)

	struct FEnd
	{
		bool bFree = false;
		FVector At = FVector::ZeroVector;
		TWeakObjectPtr<USceneComponent> To;
		FName Socket;
		FVector Local = FVector::ZeroVector;
		FVector Where() const;
	};
	FEnd Ends[2];
	FVector DrawnEnds[2] = {FVector::ZeroVector, FVector::ZeroVector};
	// Beads laid inside a truck's body (a line laid out along her deck, through her bumper): kept out of her until
	// each is clear of her, so Chaos doesn't shove her off them (the Carrier's deck winch hook taken, 0.13.0 playtest).
	TArray<int32> Clearing;
	float ClearIn = 0.f;
	bool bSaidInside = false;
	bool InTruck(const USphereComponent* B, float MarginCm = 0.5f) const;
	void CheckClearing(float Dt);

	UPROPERTY(Transient)
	TArray<TObjectPtr<USphereComponent>> Beads;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPhysicsConstraintComponent>> Links;
	UPROPERTY(Transient)
	TObjectPtr<USplineComponent> Spline;
	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineMeshComponent>> Pieces;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Model;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Look;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> LookOverride;
	TOptional<FLinearColor> ColourOverride;
	// The model's own length (cm) along its forward axis and thickness across it, and that axis.
	float ModelLong = 100.f, ModelDia = 100.f;
	int32 ModelAxis = 0;   // 0 X, 1 Y, 2 Z

	void Build(int32 Count);
	void EnsureBuilt();
	void Show(bool bShow);
	void ApplyLinks(bool bForce);
	void LayStraight();
	void BeadsOut();   // every bead out of Chaos: not simulated, no collision
	void Draw();
};
