// The camera's feel (DICameraFeel.h, Docs/Camera.md).
#include "Game/DICameraFeel.h"

#include "Game/DICharacter.h"
#include "Game/DISettings.h"
#include "Game/DITitlePawn.h"
#include "Shakes/PerlinNoiseCameraShakePattern.h"
#include "Sim/Camera/HeadMotion.h"
#include "Vehicle/DITruck.h"

namespace
{
// A perlin pattern: rotations in degrees, locations in cm, frequencies in Hz-ish (Unreal's), no end.
UPerlinNoiseCameraShakePattern* Pattern(UCameraShakeBase* Shake, float Pitch, float Yaw, float Roll, float Up, float Freq, float Duration = 0.f, float BlendOut = 0.f)
{
	UPerlinNoiseCameraShakePattern* P = Shake->CreateDefaultSubobject<UPerlinNoiseCameraShakePattern>(TEXT("Pattern"));
	P->Duration = Duration;   // 0: until stopped
	P->BlendInTime = Duration > 0.f ? 0.02f : 0.3f;
	P->BlendOutTime = Duration > 0.f ? BlendOut : 0.3f;
	P->LocationAmplitudeMultiplier = 1.f;
	P->LocationFrequencyMultiplier = 1.f;
	P->X.Amplitude = 0.f;
	P->Y.Amplitude = Up * 0.3f;
	P->Y.Frequency = Freq * 0.8f;
	P->Z.Amplitude = Up;
	P->Z.Frequency = Freq;
	P->RotationAmplitudeMultiplier = 1.f;
	P->RotationFrequencyMultiplier = 1.f;
	P->Pitch.Amplitude = Pitch;
	P->Pitch.Frequency = Freq;
	P->Yaw.Amplitude = Yaw;
	P->Yaw.Frequency = Freq * 0.7f;
	P->Roll.Amplitude = Roll;
	P->Roll.Frequency = Freq * 0.85f;
	P->FOV.Amplitude = 0.f;
	Shake->SetRootShakePattern(P);
	return P;
}
} // namespace

ADIPlayerCameraManager::ADIPlayerCameraManager(const FObjectInitializer& OI) : Super(OI)
{
	DefaultModifiers.Add(UDICameraFeel::StaticClass());
}

// An idling diesel's rock through the cab: quick and small.
UDIEngineShake::UDIEngineShake(const FObjectInitializer& OI) : Super(OI) { bSingleInstance = true; Pattern(this, 0.10f, 0.05f, 0.12f, 0.12f, 16.f); }
// The road through the springs and the seat: slower and bigger.
UDIRoadShake::UDIRoadShake(const FObjectInitializer& OI) : Super(OI) { bSingleInstance = true; Pattern(this, 0.35f, 0.12f, 0.40f, 0.45f, 8.f); }
// The winch hauling: a fine hum.
UDIWinchShake::UDIWinchShake(const FObjectInitializer& OI) : Super(OI) { bSingleInstance = true; Pattern(this, 0.06f, 0.03f, 0.05f, 0.06f, 24.f); }
// The title's camera held by hand: a slow drift.
UDIShaftShake::UDIShaftShake(const FObjectInitializer& OI) : Super(OI) { bSingleInstance = true; Pattern(this, 0.08f, 0.02f, 0.10f, 0.30f, 22.f); }

UDIHandheldShake::UDIHandheldShake(const FObjectInitializer& OI) : Super(OI) { bSingleInstance = true; Pattern(this, 0.35f, 0.45f, 0.25f, 1.5f, 0.25f); }
// A jolt: sharp, gone in a third of a second.
UDIJoltShake::UDIJoltShake(const FObjectInitializer& OI) : Super(OI) { Pattern(this, 0.9f, 0.3f, 0.6f, 0.9f, 14.f, 0.35f, 0.25f); }

UCameraShakeBase* UDICameraFeel::Keep(TObjectPtr<UCameraShakeBase>& Shake, TSubclassOf<UCameraShakeBase> Class, float Scale)
{
	APlayerCameraManager* Cam = CameraOwner;
	if (!Cam) return nullptr;
	if (Scale <= 0.001f)
	{
		if (Shake)
		{
			Cam->StopCameraShake(Shake, false);
			Shake = nullptr;
		}
		return nullptr;
	}
	if (!Shake || Shake->IsFinished()) Shake = Cam->StartCameraShake(Class, Scale);
	if (Shake) Shake->ShakeScale = Scale;
	return Shake;
}

void UDICameraFeel::BindTo(ADITruck* Truck)
{
	if (Bound.Get() == Truck) return;
	if (ADITruck* Was = Bound.Get()) Was->OnEvents.Remove(BoundHandle);
	BoundHandle.Reset();
	Bound = Truck;
	if (Truck)
		BoundHandle = Truck->OnEvents.AddWeakLambda(this, [this](int32 Events) {
			PendingJolt = FMath::Max(PendingJolt, float(DeadIronCamera::EventJolt(uint32(Events))));
		});
}

bool UDICameraFeel::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	Super::ModifyCamera(DeltaTime, InOutPOV);
	const FDISettings& S = FDISettings::Get();
	AActor* Target = CameraOwner ? CameraOwner->GetViewTarget() : nullptr;
	ADICharacter* Walker = Cast<ADICharacter>(Target);
	ADITruck* Truck = Cast<ADITruck>(Target);
	// A passenger sees from the truck's seat but is the character: their shakes are the truck's too.
	if (Walker && Walker->RidingIn()) Truck = Walker->RidingIn();
	BindTo(Truck);

	LastRoll = LastFov = 0.f;
	if (Walker && !Walker->RidingIn())
	{
		LastRoll = Walker->CameraRoll();
		LastFov = Walker->CameraFovAdd();
	}
	else if (Truck && !Walker) LastFov = Truck->CameraFovAdd();
	InOutPOV.Rotation.Roll += LastRoll;
	InOutPOV.FOV = FMath::Clamp(InOutPOV.FOV + LastFov, 30.f, 140.f);

	// The shakes: full in the cab, the road's at less behind her, none on foot.
	const bool bCab = Truck && (Walker || Truck->IsCabView());
	const float Shake = S.CameraShake;
	EngineScale = bCab ? Truck->EngineShakeLevel() * Shake : 0.f;
	RoadScale = Truck ? Truck->RoadShakeLevel() * Shake * (bCab ? 1.f : 0.35f) : 0.f;
	WinchScale = bCab && Truck->WinchHauling() ? Shake : 0.f;
	ShaftScale = bCab ? Truck->ShaftShakeLevel() * Shake : 0.f;
	HandheldScale = Cast<ADITitlePawn>(Target) ? S.HeadMotion : 0.f;
	Keep(Engine, UDIEngineShake::StaticClass(), EngineScale);
	Keep(Road, UDIRoadShake::StaticClass(), RoadScale);
	Keep(Winch, UDIWinchShake::StaticClass(), WinchScale);
	Keep(Shaft, UDIShaftShake::StaticClass(), ShaftScale);
	Keep(Handheld, UDIHandheldShake::StaticClass(), HandheldScale);
	if (PendingJolt > 0.f && Truck && Shake > 0.f && CameraOwner)
		CameraOwner->StartCameraShake(UDIJoltShake::StaticClass(), PendingJolt * Shake * (bCab ? 1.f : 0.4f));
	PendingJolt = 0.f;
	return false;   // (the modifiers after this one still run)
}
