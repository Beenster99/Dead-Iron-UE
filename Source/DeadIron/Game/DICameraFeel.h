// The camera's feel (Docs/Camera.md): Dead Iron UE's own player camera manager, with one camera modifier
// that adds what each view needs, and Unreal's camera shakes for the engine, the road, the winch and the
// truck's jolts.
//
//   - On foot: the stride's roll and the view widening at a run (ADICharacter's WalkBob; the bob itself
//     moves the Eyes component so what is looked at stays under the dot).
//   - In the cab: the head on its neck (ADITruck moves the Camera component, for the same reason), and the
//     engine's shudder, the road's buzz and the winch's hum as perlin-noise shakes whose scale follows her
//     every frame; a clunk, a knock, a start or a stall jolts the view once.
//   - Behind the truck: the view widening at speed (ADITruck::CameraFovAdd), the road's buzz at less.
//   - The title: a slow handheld drift on its turning camera.
//
// Everything is scaled by Settings > Graphics > Head motion and Camera shake (0 turns it off).
#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "DICameraFeel.generated.h"

class ADITruck;

UCLASS()
class ADIPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()
public:
	ADIPlayerCameraManager(const FObjectInitializer& ObjectInitializer);
};

// Perlin-noise shakes, made in code (no editor assets). Each continuous one runs until stopped; its
// ShakeScale is set every frame.
UCLASS()
class UDIEngineShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UDIEngineShake(const FObjectInitializer& ObjectInitializer);
};

UCLASS()
class UDIRoadShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UDIRoadShake(const FObjectInitializer& ObjectInitializer);
};

UCLASS()
class UDIWinchShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UDIWinchShake(const FObjectInitializer& ObjectInitializer);
};

// (V3 M8) A bent propeller shaft's buzz up through her floor: quick, mostly up and down.
UCLASS()
class UDIShaftShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UDIShaftShake(const FObjectInitializer& ObjectInitializer);
};

UCLASS()
class UDIHandheldShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UDIHandheldShake(const FObjectInitializer& ObjectInitializer);
};

// A one-off jolt (a third of a second, eased out).
UCLASS()
class UDIJoltShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UDIJoltShake(const FObjectInitializer& ObjectInitializer);
};

UCLASS()
class UDICameraFeel : public UCameraModifier
{
	GENERATED_BODY()
public:
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

	// (Tools and tests) What was added last frame: the roll (deg) and the field of view (deg), and each
	// continuous shake's scale.
	float LastRoll = 0.f, LastFov = 0.f;
	float EngineScale = 0.f, RoadScale = 0.f, WinchScale = 0.f, HandheldScale = 0.f, ShaftScale = 0.f;

private:
	UPROPERTY(Transient)
	TObjectPtr<UCameraShakeBase> Engine;
	UPROPERTY(Transient)
	TObjectPtr<UCameraShakeBase> Road;
	UPROPERTY(Transient)
	TObjectPtr<UCameraShakeBase> Winch;
	UPROPERTY(Transient)
	TObjectPtr<UCameraShakeBase> Handheld;
	UPROPERTY(Transient)
	TObjectPtr<UCameraShakeBase> Shaft;
	TWeakObjectPtr<ADITruck> Bound;   // the truck whose events jolt the view
	FDelegateHandle BoundHandle;
	float PendingJolt = 0.f;

	UCameraShakeBase* Keep(TObjectPtr<UCameraShakeBase>& Shake, TSubclassOf<UCameraShakeBase> Class, float Scale);
	void BindTo(ADITruck* Truck);
};
