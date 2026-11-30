// The bolts and screws you can see (the person, 30 Nov 2026: "the bolts need to be easier to see and actually
// animated as real bolts (like Dead Iron original). When we undo a bolt it should fall to the ground"), as
// Dead Iron's view/boltsView.ts drew them: a steel head on every fixing done up, the one being turned turning
// with the tool and rising out of its hole, and one undone springing off its hole and dropping. Here it drops
// for real, onto the floor or the ground, and lies there until it is done back up.
//
// DIBoltLook: the models (Tools/workshop/make_bolt_heads.py, imported by Tools/ue_build_workshop.py) and
// which way each one stands. ADIFallenBolt: one bolt (screw, wheel nut) lying where it fell. Each machine
// drops its own when it sees a bolt come out (DITeardownComponent, from the replicated bolt lists), so it
// costs nothing on the wire and every player sees it fall; where it comes to rest may differ by a few
// centimetres between machines.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIFallenBolt.generated.h"

class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UPrimitiveComponent;

namespace DIBoltLook
{
enum class EModel : uint8 { BoltHead, Bolt, ScrewHead, Screw, WheelNut };
// /Game/Workshop/SM_<...>, loaded once (null if not imported).
UStaticMesh* Model(EModel M);
// A model's own axis and which way along it its top is (from its seat at the origin): found from the
// head's bounds (its shortest side), so the glTF importer's frame is never assumed.
FVector UpOf(const UStaticMesh* M);
// How far the turned one rises out of its hole by the time it is free (cm): Dead Iron M.bolt.lift 16 mm,
// screwLift 7 mm (a nut, as a bolt).
float LiftOf(bool bScrew);
// The turn of a bolt being worked, by Dead Iron's spanner (M.spanner: a 60 degree pull in 0.35 s, 0.2 s
// back to seat again; the screwdriver a 90 degree twist in 0.3 s, 0.15 s re-grip): how far round it has
// gone after Seconds of turning (radians, always growing; the caller signs it in or out).
float SpinAfter(float Seconds, bool bScrew);
} // namespace DIBoltLook

UCLASS(NotPlaceable, Transient)
class ADIFallenBolt : public AActor
{
	GENERATED_BODY()

public:
	ADIFallenBolt();

	// One bolt (screw, nut) coming free of its hole at Seat (world: its up the way out of the hole), drawn
	// with Model at Scale: it springs off along the way out and drops, tumbling (Dead Iron's drop(): 0.5 m/s
	// out, 0.6 m/s up). Local to this machine; the oldest goes once there are more than MostLying.
	static ADIFallenBolt* Drop(UWorld* W, DIBoltLook::EModel Model, const FTransform& Seat, float Scale);
	static constexpr int32 MostLying = 80;

	// Resting on something (the tests).
	bool IsResting() const { return bResting; }
	// How many lie in a world now (the tests).
	static int32 CountIn(const UWorld* W);

	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<UBoxComponent> Body;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;
	FVector StartAt = FVector::ZeroVector;
	double Born = 0.0;
	float Still = 0.f;
	int32 Tinks = 0;
	bool bResting = false;
	UFUNCTION()
	void OnHit(UPrimitiveComponent* Me, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);
};
