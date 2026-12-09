// A portable work light in the shed (Docs/Lights.md; the person, 2026-11-28: "a couple of portable working
// lights which can be moved about to help with working late, also one which can be slid under the
// vehicle. These can be pushed about the shed and turned on and off").
//
// Its kind is a row of Data/Lights/lights.json (tripod, under). It is drawn from three meshes
// made in Blender (Tools/lights/blender_work_lights.py, imported by Tools/lights/ue_import_lights.py to
// /Game/Lights): the body that stands on the floor (it collides, and is what a push sweeps), the head
// that tilts about the body's Pivot socket, and the lens that glows when it's on. The light itself is a
// movable spot (Lumen), its shadows kept to the kind's reach (the 60 fps budget, Sim/Lights).
//
// The host owns it and it replicates: whether it's on, the head's tilt, who pushes it and how far out
// (the under light slides). Pushed, it rolls to stay in front of whoever has it, turned their way, on the
// floor, swept against the walls and props; the under light passes under trucks.
//
// It has a lead with a 3-pin plug (the person, 2026-11-30: "The lights shouldn't switch on or off unless they
// have power. Please allow them to be plugged into the wall in the shed or the generator with a 3 pin plug").
// The plug lies coiled by its foot, is taken in hand, and goes into a double socket on the shed's walls or an
// outlet on the generator (Lights/DIWorkPower); the lead is drawn from where it leaves the light to the plug.
// It switches, and shines, only with power. Pushed (or the generator carried) out of its lead's reach, the
// plug pulls out. Pushed up to a truck's bed or deck it can be lifted on (Pack: Q, the pad's B) and rides
// with her (unplugged); taken hold of there, it comes down to the ground in front of you.
//
// The tall tripod is a mast light (the person, 0.11.0): its lamps go up and down the mast (the wheel on the column),
// turn and tilt (left mouse held on them, the mouse moved), each lamp shines from its own LED panel with a soft
// edge, it is switched at the red switch on its box, its plug is kept in a dummy socket on the mast, its lead
// lies on the floor (the cable collides), and it folds up (bPacked: one small mesh, carried in the arms and put
// in the back of a car).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWorkLight.generated.h"

class ADITruck;
class APawn;
class UDIRopeComponent;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class USceneComponent;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

namespace DeadIronLights
{
struct Kind;
struct Table;
}

UCLASS(NotPlaceable)
class ADIWorkLight : public AActor
{
	GENERATED_BODY()

public:
	ADIWorkLight();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// The kinds (Data/Lights/lights.json), read once.
	static const DeadIronLights::Table& Kinds();
	// A kind's mesh: Piece is Body, Head or Lens (/Game/Lights/SM_<Kind><Piece>); null if not imported.
	static UStaticMesh* MeshOf(FName Kind, const TCHAR* Piece);

	// Host: a light of a kind standing on the floor at At (its origin), its beam heading Yaw. Null if
	// the kind is unknown.
	static ADIWorkLight* SpawnKind(UWorld* World, FName Kind, const FVector& At, float Yaw, bool bOn = false);

	FName Kind() const { return KindId; }
	const DeadIronLights::Kind* Info() const;
	FString Label() const;   // "tripod work light"
	bool IsOn() const { return bOn; }
	float TiltDeg() const { return Tilt; }
	float PanDeg() const { return Pan; }
	float MastCm() const { return MastUp; }
	bool IsPacked() const { return bPacked; }
	// A mast light's red switch, its mast clamp's knob and its lamps' middle, in the world.
	FVector SwitchAt() const;
	FVector KnobAt() const;
	USpotLightComponent* Lamp2() const { return Spot2; }
	UStaticMeshComponent* MastMesh() const { return Mast; }
	float ReachCm() const { return Reach; }
	APawn* Pusher() const { return PushedBy; }
	// Power: whether it has any (shining when on), and the generator it is plugged into (null: none, or a wall socket).
	bool HasPower() const { return bPowered; }
	AActor* FedBy() const { return Feed; }
	bool IsLit() const { return bOn && bPowered; }
	// Its plug (DeadIronLights::EPlugAt: 0 coiled at its foot, 1 in someone's hand, 2 in a wall socket, 3 in the
	// generator), who holds it, which wall socket or generator and which of its outlets.
	uint8 PlugAt() const { return PlugState; }
	APawn* PlugHolder() const { return PlugHand; }
	int32 PlugSocket() const { return PlugWall; }
	AActor* PlugGenerator() const { return PlugGen; }
	int32 PlugOutlet() const { return PlugHole; }
	UStaticMeshComponent* PlugMesh() const { return Plug; }
	// Where its plug is now and how it's turned (every machine; what the lead is drawn to).
	void PlugPlace(FVector& At, FRotator& Rot) const;
	// Where its lead leaves the light.
	FVector LeadOut() const;
	// The truck it rides on (null: on the ground).
	AActor* RidesOn() const { return Riding; }
	UDIRopeComponent* LeadCable() const { return Lead; }
	bool Slides() const;
	// What a player looks at to use it (its body and head).
	bool IsPart(const UPrimitiveComponent* C) const;
	// The tests look at these.
	USpotLightComponent* Lamp() const { return Spot; }
	UStaticMeshComponent* BodyMesh() const { return Body; }
	UStaticMeshComponent* HeadMesh() const { return Head; }
	UStaticMeshComponent* LensMesh() const { return Lens; }
	// The beam seen in the air (a soft additive cone, shown while lit; 0.6.0 showed only the pool on the floor).
	UStaticMeshComponent* BeamMesh() const { return Beam; }
	float LensGlow() const;

	// Host. Switched only with power (false: it has none), unless bEvenUnpowered (a loaded game).
	bool HostSwitch(bool bNewOn, bool bEvenUnpowered = false);
	void HostAdjust(int32 Notches);   // the mouse wheel: tilts the head (slides the under light while pushed)
	void HostSetTilt(float Deg);      // (a loaded game) kept to its kind's range
	// A mast light. The lamps turned and tilted by the mouse (counts right and up); the lamps wound up or down the
	// mast; folded up or stood up again (false: it can't, or is as asked); a loaded game's pan and mast.
	void HostAim(float Dx, float Dy);
	void HostMast(int32 Notches);
	bool HostPack(bool bFold);
	void HostSetMast(float InPan, float InUpCm);
	bool HostPush(APawn* Who);
	void HostLetGo();
	// Laid at a place (the tests; also how a stuck one is let go of where it is).
	void HostLay(const FVector& At, float Yaw);
	// Its power (Lights/DIWorkPower's step): plugged into Gen (null: none, or a wall socket when bPowered).
	void HostFeed(AActor* Gen, bool bPowered);
	// Its plug: taken in Who's hand (from its foot, or pulled out of a socket); into wall socket Socket's outlet
	// Outlet, or Gen's; coiled back at its foot (let go, or pulled out). DIWorkPower checks the lead reaches.
	void HostTakePlug(APawn* Who);
	void HostPlugWall(int32 Socket, int32 Outlet);
	void HostPlugGenerator(AActor* Gen, int32 Outlet);
	void HostCoil();
	// Lifted onto a truck's load floor at At (its origin), turned Yaw: it rides with her. False if not.
	bool HostLoadOn(ADITruck* Truck, const FVector& At, float Yaw);
	// Where it would stand on a truck's load floor, lifted on from where it is now by someone at From.
	// False (and why) when no truck's floor is near enough or there's no room.
	bool LoadSpot(const FVector& From, ADITruck*& OutTruck, FVector& OutAt, FString& Why) const;

	// What the kit is told has the hands busy while someone pushes one, or holds its plug.
	static const FName BusyName;
	static const FName PlugBusyName;
	// How far over the floor its origin is kept (cm): its collision's feet never touch the floor's plane,
	// so a push's sweep slides clear of it.
	static constexpr float FloorLift = 0.5f;
	// How bright the lens glows when on, in nits (M_DIWorkLens: Colour x Glow, the scene's own units since the
	// lighting is real): its fitting's lensNits (Data/Lights/photometry.json: the LED flood's diffuser 90,000),
	// else this. Bright enough over the scene for the glare's star and streak (Lights/DIGlare); the old glow
	// (7 x the screen's white) sat just over white, so it never glared (0.13.0 playtest).
	static constexpr float GlowOnNits = 90000.f;
	// How bright the beam's cone is at the lamp (times the screen's white, fading out along it), and how far it shows.
	static constexpr float BeamOn = 0.09f;
	static constexpr float BeamMostCm = 520.f;
	// How near a truck's load floor a pushed light must be to be lifted on (cm).
	static constexpr float LoadNear = 160.f;
	// How high a folded light is carried in the arms (cm over the floor).
	static constexpr float PackedCarryCm = 80.f;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Pivot;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Tilter;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Lens;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Spot;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LensLook;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Beam;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BeamLook;
	// A mast light: what goes up and down; its second lamp and beam; its stood and folded body meshes.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mast;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Spot2;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Beam2;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> StoodMesh;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> PackedMesh;
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	float Pan = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	float MastUp = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Packed)
	bool bPacked = false;
	FVector PivotBase = FVector::ZeroVector;
	// (Host) how far over the floor it is carried now.
	float LiftNow = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_Kind)
	FName KindId;
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	bool bOn = false;
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	float Tilt = 0.f;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> PushedBy;
	UPROPERTY(Replicated)
	float Reach = 90.f;
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	bool bPowered = false;
	UPROPERTY(ReplicatedUsing = OnRep_Feed)
	TObjectPtr<AActor> Feed;
	UPROPERTY(ReplicatedUsing = OnRep_Riding)
	TObjectPtr<AActor> Riding;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIRopeComponent> Lead;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Plug;
	UPROPERTY(Replicated)
	uint8 PlugState = 0;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> PlugHand;
	UPROPERTY(Replicated)
	int32 PlugWall = -1;
	UPROPERTY(Replicated)
	TObjectPtr<AActor> PlugGen;
	UPROPERTY(Replicated)
	int32 PlugHole = 0;
	// (Host) the truck it came off, ignored by the push for a moment while it comes down.
	TWeakObjectPtr<AActor> CameOff;
	float CameOffFor = 0.f;

	FName BuiltFor;
	float StuckFor = 0.f;

	UFUNCTION()
	void OnRep_Kind();
	UFUNCTION()
	void OnRep_Look();
	UFUNCTION()
	void OnRep_Feed();
	UFUNCTION()
	void OnRep_Riding();
	UFUNCTION()
	void OnRep_Packed();
	// Stood or folded shown (every machine).
	void ApplyPacked();
	// The lead drawn from the light to its plug, the plug placed (every machine, every frame).
	void ApplyPlug();
	void ApplyFeed();
	void ApplyRiding();
	// Meshes, sockets and the lamp's settings from its kind (every machine).
	void Build();
	// Tilt and on/off shown.
	void ApplyLook();
	// The floor's height under a point (cm), or Fallback; traced down past this light and any trucks.
	float FloorAt(const FVector& At, float Fallback) const;
	void IgnoreWhileMoving(AActor* Other, bool bIgnore);
};
