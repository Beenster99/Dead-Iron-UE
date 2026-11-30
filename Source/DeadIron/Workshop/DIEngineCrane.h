// The workshop's engine crane (Dead Iron's Kelso: a hand crane on castors, change set 222), now a
// working two-tonne folding crane modelled in Blender (Tools/crane/blender_engine_crane.py,
// Docs/Crane.md): pushed about on its four swivel castors by its handle; its boom raised a stroke at a
// time by pumping the ram's handle, and let down slowly by holding the release button on the handle's
// grip; its tackle (swivel, chain, hook and levelling bar) taking any part with a lifting eye (the
// engine, the gearbox) that is unbolted and clear. Parts over Tuning.HandMost (150 kg) come off only
// this way.
//
// The hydraulics and linkage are plain C++ (Sim/Workshop/CraneRig, SimTest/Crane). Each moving part
// is its own mesh (/Game/Workshop/Crane/SM_Crane<Part>, Tools/crane/ue_import_crane.py) with its origin
// on its pivot, all modelled in the crane's own frame; this actor turns them about their pins. Without
// the imported meshes it draws itself with engine shapes (a placeholder the release check catches).
//
// Host-owned and replicated: the ram's length, whether the handle is being pumped or the button held,
// who pushes it, and what hangs on it. Each machine moves the parts from those.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Workshop/CraneRig.h"
#include "DIEngineCrane.generated.h"

class APawn;
class ADILoosePart;
class UStaticMesh;
class UStaticMeshComponent;
class USceneComponent;

UCLASS()
class ADIEngineCrane : public AActor
{
	GENERATED_BODY()

public:
	ADIEngineCrane();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	USceneComponent* HookPoint() const { return Hook; }
	APawn* Pusher() const { return PushedBy; }
	ADILoosePart* Load() const { return Hung; }
	const DeadIronWorkshop::CraneRig& Rig() const { return Linkage; }
	// The boom's angle from level (degrees) and the hook's height above the crane's floor (cm).
	float BoomDeg() const { return static_cast<float>(Linkage.Boom()); }
	float HookHeight() const { return static_cast<float>(Linkage.Hook().Z * 100.0); }
	bool IsPumping() const { return bPumping; }
	bool IsReleasing() const { return bReleasing; }
	// Drawn with its own model (false: engine shapes, the meshes aren't imported).
	bool HasModel() const { return bModel; }
	// kg on the hook (the part hung on it).
	float LoadKg() const;
	// Castor I's swivel (degrees, 0 trailing straight back) and how far its wheel has turned.
	float CastorYawOf(int32 I) const { return I >= 0 && I < 4 ? CastorYaw[I] : 0.f; }
	float WheelTurnOf(int32 I) const { return I >= 0 && I < 4 ? WheelTurnTotal[I] : 0.f; }

	// Host.
	void HostPush(APawn* Who);
	void HostLetGo();
	// The pusher's hands on the pump handle (held: pumping) and the release button (held: letting down).
	void HostControls(bool bPump, bool bRelease);
	void HostSetLoad(ADILoosePart* Part) { Hung = Part; }
	void HostSetBoom(float Deg);

	// How near the hook must be to a part's eye to take it (cm).
	static constexpr float HookReach = 35.f;
	// Where whoever pushes it stands: this far behind the push handle's grips (cm).
	static constexpr float StandBehindGrip = 45.f;

	// The parts as the importer names them: /Game/Workshop/Crane/SM_Crane<Part>.
	static const TCHAR* const PartNames[8];

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Frame;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Boom;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> RamBody;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> RamRod;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Pump;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Tackle;
	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> Castors;
	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Hook;

	UPROPERTY(ReplicatedUsing = OnRep_Ram)
	float RamCm = 0.f;
	UPROPERTY(Replicated)
	bool bPumping = false;
	UPROPERTY(Replicated)
	bool bReleasing = false;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> PushedBy;
	UPROPERTY(Replicated)
	TObjectPtr<ADILoosePart> Hung;

	UFUNCTION()
	void OnRep_Ram();

	DeadIronWorkshop::CraneRig Linkage;
	bool bModel = false;
	// How the meshes' frame (Blender's, m) lands in Unreal's (cm): the importer's axis sockets.
	FVector AxisX = FVector(1, 0, 0), AxisY = FVector(0, -1, 0), AxisZ = FVector(0, 0, 1);
	float Hand = 1.f;   // +1 if the importer kept the frame's handedness, -1 if it mirrored it
	// The castors: which way each trails, how far its wheel has turned.
	float CastorYaw[4] = {0, 0, 0, 0};
	float WheelTurn[4] = {0, 0, 0, 0};
	float WheelTurnTotal[4] = {0, 0, 0, 0};
	FVector LastAt = FVector::ZeroVector;
	bool bHaveLast = false;
	float PumpSoundIn = 0.f;

	void LoadModel();
	void ReadFrame();
	FVector ToUE(double X, double Y, double Z) const { return (AxisX * X + AxisY * Y + AxisZ * Z) * 100.0; }
	FVector ToUE(const DeadIronWorkshop::CraneV2& P) const { return ToUE(P.X, 0.0, P.Z); }
	// A turn about one of the crane frame's axes (degrees, right-handed in that frame), in Unreal's.
	FQuat TurnAbout(const FVector& Axis, double Deg) const;
	void Pose();
	void RollCastors(float Dt);
	void Placeholder();
};
