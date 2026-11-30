// The parts book's photo studio (Docs/Shop.md "The picture"), after Torque Shed UE's TorqueStudio and
// TorqueStudioRig. ADIShopPreview films what the book has picked with these, so it looks the same at noon
// or midnight, in sun or rain, at any Brightness or graphics setting:
//  - Isolate: the capture's post-processing is entirely its own (every setting overridden, so nothing of
//    the level's post-process volumes gets through: not its exposure, grading or grain), a fixed manual
//    exposure, and none of the level's sky light, fog, sky or clouds.
//  - MakeLights / PlaceLights: six soft boxes (key, fill, top, two edge strips, a bounce) on lighting
//    channel 2, which nothing else in the game uses.
//  - Enrol: puts everything shown on that channel only (the level's sun and lamps can't reach it).
//  - FMeter: reads the backdrop's top corners now and then and trims the exposure to hold them at their
//    grey, so whatever else changes in the renderer the picture stays a studio's (the trim is logged: it
//    should stay near 0). The white-out of 0.2.0 (Docs/Lighting.md) is why it is here.
#pragma once

#include "CoreMinimal.h"

class AActor;
class URectLightComponent;
class USceneCaptureComponent2D;
class USceneComponent;
class UTextureRenderTarget2D;

namespace DIShopStudio
{
struct FSoftBox
{
	const TCHAR* Name;
	// Where it stands, as a direction from the subject in the camera's frame: Toward the camera (+) or
	// behind the subject (-), to the picture's Right (+) or left (-), Up (+) or down (-).
	double Toward, Right, Up;
	double Candelas;      // at RefDistanceCm; scaled by distance squared
	double Width, Height; // the box's size as a fraction of its distance from the subject
	FLinearColor Colour;
	bool bShadows;
};
// Torque Shed's product-shoot rig (TorqueStudioRig.h, its build 172).
inline const FSoftBox Lights[] = {
	{TEXT("Key"), 0.75, -0.80, 0.85, 130.0, 0.60, 0.80, FLinearColor(1.00f, 0.97f, 0.93f), true},
	{TEXT("Fill"), 0.95, 0.85, 0.05, 50.0, 0.70, 0.70, FLinearColor(0.95f, 0.97f, 1.00f), false},
	{TEXT("Top"), 0.10, 0.00, 1.00, 60.0, 1.00, 0.50, FLinearColor(1.00f, 1.00f, 1.00f), false},
	{TEXT("StripL"), -0.85, -0.75, 0.35, 90.0, 0.15, 0.90, FLinearColor(1.00f, 1.00f, 1.00f), false},
	{TEXT("StripR"), -0.85, 0.75, 0.25, 80.0, 0.15, 0.90, FLinearColor(1.00f, 1.00f, 1.00f), false},
	{TEXT("Bounce"), 0.60, 0.00, -0.80, 22.0, 0.90, 0.90, FLinearColor(1.00f, 0.99f, 0.97f), false},
};
inline constexpr int32 NumLights = UE_ARRAY_COUNT(Lights);
inline double DistanceCm(double RadiusCm) { return RadiusCm * 2.4 + 60.0; }
inline constexpr double RefDistanceCm = 250.0;
inline double Gain(double DistCm) { return (DistCm / RefDistanceCm) * (DistCm / RefDistanceCm); }
// The fixed exposure (stops), the grey the backdrop's top corners are held at as displayed (0-1), how
// near is near enough, and how far the meter may move the exposure.
inline constexpr float ExposureBias = -2.6f;
inline constexpr double BackdropTarget = 0.50;
inline constexpr double MeterTolerance = 0.025;
inline constexpr double TrimMin = -4.0, TrimMax = 8.0;

// The capture's settings: call once from the preview's constructor.
void Isolate(USceneCaptureComponent2D* Capture, float Bias);
// Its picture: 8-bit sRGB with its own fixed gamma (the game's Brightness doesn't bend it).
UTextureRenderTarget2D* MakeTarget(UObject* Outer, int32 W, int32 H);
// The rig's soft boxes, as default subobjects of Owner under Parent (call from the constructor).
void MakeLights(AActor* Owner, USceneComponent* Parent, TArray<URectLightComponent*>& Out);
// Stands them round Centre for a subject of RadiusCm seen by a camera looking along Fwd (Right, Up its axes).
void PlaceLights(const TArray<URectLightComponent*>& Lights, const FVector& Centre, const FVector& Fwd, const FVector& Right, const FVector& Up,
	double RadiusCm);
// Every primitive under Under onto the studio's lighting channel only (cheap when they already are).
void Enrol(USceneComponent* Under);
// The backdrop's top corners of a picture (the median grey, 0-1 as displayed; -1 if it can't be read).
double ReadCorners(UTextureRenderTarget2D* Target);
// How many stops to move the exposure by to bring a reading to its target.
double MeterStep(double Read, double Target);

// Holds the picture's exposure: Tick it every frame the preview is up.
struct FMeter
{
	float Trim = 0.f;            // stops added to the base exposure
	double LastRead = -1.0;      // the last reading (0-1; -1 before the first), for the hands-off check
	bool bSettled = false;
	// bOn: the capture is filming; bMayRead: the backdrop's top corners should be clear of the subject.
	void Tick(float DeltaSeconds, bool bOn, bool bMayRead, USceneCaptureComponent2D* Capture, UTextureRenderTarget2D* Target, float Base);

private:
	bool bWasOn = false;
	int32 Reads = 0;
	float Next = 0.f;
};
} // namespace DIShopStudio
