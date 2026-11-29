#include "Shop/DIShopStudio.h"

#include "Components/PrimitiveComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "DeadIron.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Actor.h"
#include "TextureResource.h"
#include "UObject/UnrealType.h"

void DIShopStudio::Isolate(USceneCaptureComponent2D* Capture, float Bias)
{
	if (!Capture) return;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	// None of the level's air, sky or sky light: the studio is a closed room. (The sky light isn't held to
	// lighting channels, so it has to go here; up where the studio hangs the clouds can be about too.)
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetCloud(false);
	Capture->ShowFlags.SetSkyLighting(false);
	Capture->ShowFlags.SetMotionBlur(false);
	Capture->ShowFlags.SetLensFlares(false);
	// The level's post-process materials (weather on the lens) are added to every view whatever it overrides.
	Capture->ShowFlags.SetPostProcessMaterial(false);

	// Post-processing: every setting the studio's own. A fresh FPostProcessSettings holds the engine's
	// defaults; with every override on, the level's post-process volumes (the weather moves the level's
	// exposure with the time of day) have nothing left to blend in.
	FPostProcessSettings PP;
	for (TFieldIterator<FBoolProperty> It(FPostProcessSettings::StaticStruct()); It; ++It)
		if (It->GetName().StartsWith(TEXT("bOverride_"))) It->SetPropertyValue_InContainer(&PP, true);
	PP.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	PP.AutoExposureApplyPhysicalCameraExposure = 0;
	PP.AutoExposureBias = Bias;
	PP.LocalExposureHighlightContrastScale = 1.f;
	PP.LocalExposureShadowContrastScale = 1.f;
	PP.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
	PP.ReflectionMethod = EReflectionMethod::ScreenSpace;
	PP.BloomIntensity = 0.15f;
	PP.VignetteIntensity = 0.f;
	PP.FilmGrainIntensity = 0.f;
	PP.LensFlareIntensity = 0.f;
	PP.SceneFringeIntensity = 0.f;
	PP.DepthOfFieldFocalDistance = 0.f;   // (0: no depth of field)
	PP.WeightedBlendables.Array.Reset();
	Capture->PostProcessSettings = PP;
	Capture->PostProcessBlendWeight = 1.f;
}

UTextureRenderTarget2D* DIShopStudio::MakeTarget(UObject* Outer, int32 W, int32 H)
{
	UTextureRenderTarget2D* T = NewObject<UTextureRenderTarget2D>(Outer);
	T->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8_SRGB;
	T->ClearColor = FLinearColor(0.02f, 0.02f, 0.025f, 1.f);
	// Its own gamma, not the engine's display gamma (which the Brightness setting moves).
	T->TargetGamma = 2.2f;
	T->InitAutoFormat(W, H);
	T->UpdateResourceImmediate(true);
	return T;
}

void DIShopStudio::MakeLights(AActor* Owner, USceneComponent* Parent, TArray<URectLightComponent*>& Out)
{
	Out.Reset();
	if (!Owner) return;
	for (int32 I = 0; I < NumLights; ++I)
	{
		const FSoftBox& Box = Lights[I];
		URectLightComponent* L = Owner->CreateDefaultSubobject<URectLightComponent>(FName(*FString::Printf(TEXT("Studio%s"), Box.Name)));
		if (!L) continue;
		if (Parent) L->SetupAttachment(Parent);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetCastShadows(Box.bShadows);
		L->SetLightColor(Box.Colour);
		L->LightingChannels.bChannel0 = false;
		L->LightingChannels.bChannel1 = false;
		L->LightingChannels.bChannel2 = true;
		L->SetBarnDoorAngle(88.f);
		L->SetBarnDoorLength(0.f);
		Out.Add(L);
	}
}

void DIShopStudio::PlaceLights(const TArray<URectLightComponent*>& InLights, const FVector& Centre, const FVector& Fwd, const FVector& Right,
	const FVector& Up, double RadiusCm)
{
	const double D = DistanceCm(RadiusCm);
	const double G = Gain(D);
	for (int32 I = 0; I < InLights.Num() && I < NumLights; ++I)
	{
		URectLightComponent* L = InLights[I];
		if (!L) continue;
		const FSoftBox& Box = Lights[I];
		const FVector Dir = (-Fwd * Box.Toward + Right * Box.Right + Up * Box.Up).GetSafeNormal();
		const FVector At = Centre + Dir * D;
		// A rect light shines along its +x; its width along y, its height along z. Turned to the subject
		// and kept upright (the strips stand tall); the top light looks straight down.
		const FVector Face = (Centre - At).GetSafeNormal();
		const FVector Across = FMath::Abs(FVector::DotProduct(Face, Up)) > 0.95 ? Right : FVector::CrossProduct(Up, Face).GetSafeNormal();
		L->SetWorldLocationAndRotation(At, FRotationMatrix::MakeFromXY(Face, Across).Rotator());
		L->SetIntensity(float(Box.Candelas * G));
		L->SetAttenuationRadius(float(D * 4.0));
		L->SetSourceWidth(float(D * Box.Width));
		L->SetSourceHeight(float(D * Box.Height));
	}
}

void DIShopStudio::Enrol(USceneComponent* Under)
{
	if (!Under) return;
	TArray<USceneComponent*> All;
	Under->GetChildrenComponents(true, All);
	for (USceneComponent* C : All)
	{
		UPrimitiveComponent* P = Cast<UPrimitiveComponent>(C);
		if (!P) continue;
		const FLightingChannels& Ch = P->LightingChannels;
		if (Ch.bChannel0 || Ch.bChannel1 || !Ch.bChannel2) P->SetLightingChannels(false, false, true);
	}
}

double DIShopStudio::ReadCorners(UTextureRenderTarget2D* Target)
{
	if (!Target) return -1.0;
	FTextureRenderTargetResource* R = Target->GameThread_GetRenderTargetResource();
	const int32 W = Target->SizeX, H = Target->SizeY;
	if (!R || W < 32 || H < 32) return -1.0;
	// A band along the top (4-10% down), of which the outer corners (8-22% in from each side) are read:
	// the subject is framed into the middle, so they're clear of it at the start view.
	const int32 Y0 = FMath::Max(1, int32(H * 0.04)), Y1 = FMath::Max(Y0 + 2, int32(H * 0.10));
	TArray<FColor> Px;
	if (!R->ReadPixels(Px, FReadSurfaceDataFlags(RCM_UNorm, CubeFace_MAX), FIntRect(0, Y0, W, Y1)) || Px.Num() != W * (Y1 - Y0)) return -1.0;
	TArray<float> Grey;
	Grey.Reserve(Px.Num() / 3);
	for (int32 Y = 0; Y < Y1 - Y0; ++Y)
		for (int32 X = 0; X < W; ++X)
		{
			const float U = (X + 0.5f) / W;
			if (!((U > 0.08f && U < 0.22f) || (U > 0.78f && U < 0.92f))) continue;
			const FColor& C = Px[Y * W + X];
			Grey.Add((0.2126f * C.R + 0.7152f * C.G + 0.0722f * C.B) / 255.f);
		}
	if (Grey.Num() == 0) return -1.0;
	Grey.Sort();
	return Grey[Grey.Num() / 2];
}

double DIShopStudio::MeterStep(double Read, double Target)
{
	auto Linear = [](double V) { return V <= 0.04045 ? V / 12.92 : FMath::Pow((V + 0.055) / 1.055, 2.4); };
	const double R = Linear(FMath::Clamp(Read, 0.01, 0.99));
	const double T = Linear(Target);
	return FMath::Clamp(FMath::Log2(T / R) * 0.8, -3.0, 3.0);
}

void DIShopStudio::FMeter::Tick(float DeltaSeconds, bool bOn, bool bMayRead, USceneCaptureComponent2D* Capture, UTextureRenderTarget2D* Target, float Base)
{
	if (!Capture) return;
	if (!bOn)
	{
		bWasOn = false;
		return;
	}
	if (!bWasOn)
	{
		// Opened: read soon (a few frames in, once it has filmed), and settle again.
		bWasOn = true;
		bSettled = false;
		Reads = 0;
		Next = 0.2f;
	}
	Next -= DeltaSeconds;
	if (bMayRead && Next <= 0.f)
	{
		const double Read = ReadCorners(Target);
		if (Read < 0.0) Next = 1.f;
		else
		{
			LastRead = Read;
			++Reads;
			const bool bClose = FMath::Abs(Read - BackdropTarget) <= MeterTolerance;
			if (!bClose) Trim = float(FMath::Clamp(double(Trim) + MeterStep(Read, BackdropTarget), TrimMin, TrimMax));
			if (bClose || Reads >= 8)
			{
				if (!bSettled)
					{ UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shop: the studio's backdrop reads %.3f (wants %.3f) after %d reads: exposure %+.2f stops (trim %+.2f)"),
						Read, BackdropTarget, Reads, Base + Trim, Trim); }
				bSettled = true;
				Reads = 0;
				Next = 15.f;   // and a look now and then while it's up
			}
			else Next = 0.12f;   // (a couple of frames for the new exposure to be filmed)
		}
	}
	const float Want = Base + Trim;
	if (Capture->PostProcessSettings.AutoExposureBias != Want) Capture->PostProcessSettings.AutoExposureBias = Want;
}
