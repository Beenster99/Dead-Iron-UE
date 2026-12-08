#include "Vehicle/DITruckCab.h"

#include "DeadIron.h"
#include "Lights/DILightProfiles.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "Sim/Vehicle/Cab.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DIShapeLook.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Weather/DIWeather.h"
#include "Sim/Weather/Snow.h"
#include "Sim/Weather/Precip.h"
#include "Workshop/DITeardownComponent.h"

using DeadIronSim::V3;

namespace DITruckCabDetail
{
const std::map<std::string, std::vector<DeadIronSim::WiperDef>>& AllWipers()
{
	static std::map<std::string, std::vector<DeadIronSim::WiperDef>> W;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles/_wipers/wipers.json"));
		std::string Error;
		if (!DeadIronSim::ReadWipersFile(TCHAR_TO_UTF8(*Path), W, &Error))
		{
				UE_LOG(LogDeadIron, Warning, TEXT("%s: %s (no wipers)"), *Path, UTF8_TO_TCHAR(Error.c_str()));
		}
	}
	return W;
}

const std::map<std::string, V3>& CabLights()
{
	static std::map<std::string, V3> T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles/cab_lights.json"));
		std::string Error;
		if (!DeadIronSim::ReadCabLightsFile(TCHAR_TO_UTF8(*Path), T, &Error))
		{
				UE_LOG(LogDeadIron, Warning, TEXT("%s: %s (no cab lights)"), *Path, UTF8_TO_TCHAR(Error.c_str()));
		}
	}
	return T;
}

UStaticMesh* Shape(const TCHAR* Path)
{
	return LoadObject<UStaticMesh>(nullptr, Path);
}

// How far the toggle leans from square to its plate, on or off.
constexpr float ToggleLean = 28.f;
} // namespace DITruckCabDetail
using namespace DITruckCabDetail;

UDITruckCab::UDITruckCab()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.f;
	SetIsReplicatedByDefault(false);
}

ADITruck* UDITruckCab::Truck() const { return Cast<ADITruck>(GetOwner()); }

FVector UDITruckCab::Local(const V3& Design) const
{
	const ADITruck* T = Truck();
	const V3 Com = T && T->Sim() ? T->Sim()->Kit().Com : V3();
	return DITruckFrame::ToUnreal(Design - Com);
}

FVector UDITruckCab::GltfWorld(const V3& P) const
{
	const ADITruck* T = Truck();
	return T ? T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(V3(-P.x, P.y, -P.z))) : FVector::ZeroVector;
}

FVector UDITruckCab::GltfWorldDir(const V3& D) const
{
	const ADITruck* T = Truck();
	return T ? T->GetActorQuat().RotateVector(DITruckFrame::DirToUnreal(V3(-D.x, D.y, -D.z))).GetSafeNormal() : FVector::ForwardVector;
}

bool UDITruckCab::Setup()
{
	ADITruck* T = Truck();
	if (!T || !T->Sim() || T->ModelParts() == 0) return false;
	const DeadIronSim::CabSeat* Seat = T->Seat();
	const std::string Kind = TCHAR_TO_UTF8(*T->Kind.ToString().ToLower());
	USceneComponent* Root = T->CabFrame();   // (turns over with a tilt cab)
	auto Make = [T, Root](UStaticMesh* M, const FVector& At, const FQuat& Q, const FVector& Scale, UMaterialInterface* Look) {
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(T);
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetupAttachment(Root);
		C->SetRelativeLocationAndRotation(At, Q);
		C->SetRelativeScale3D(Scale);
		if (Look) C->SetMaterial(0, Look);
		C->RegisterComponent();
		return C;
	};
	UStaticMesh* Cube = Shape(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// The lamp under her roof, a square housing in black
	// with its lens under it, and the light just under the lens.
	const std::map<std::string, V3>& Places = CabLights();
	const auto It = Places.find(Kind);
	if (Seat && It != Places.end() && Cube)
	{
		const FVector At = Local(It->second);
		Lamp = Make(Cube, At, FQuat::Identity, FVector(0.16f, 0.10f, 0.035f), DIShapeLook::Make(this, FLinearColor(0.02f, 0.021f, 0.022f), TEXT("BlackMetal"), 0.f, 0.55f));
		LensLook = DIShapeLook::Make(this, FLinearColor(0.85f, 0.78f, 0.6f), TEXT("Lens"), 0.f, 0.1f);
		LampLens = Make(Cube, At - FVector(0, 0, 2.f), FQuat::Identity, FVector(0.12f, 0.07f, 0.01f), LensLook);
		Light = NewObject<UPointLightComponent>(T, TEXT("CabLight"));
		Light->SetupAttachment(Root);
		Light->SetRelativeLocation(At - FVector(0, 0, 4.f));
		// (Q2) A real festoon lamp (Data/Lights/photometry.json cab_festoon): its IES profile in candela, a
		// little warmer than the bulb for the yellowed lens, and its shadows (MegaLights: the cab's seats and
		// the driver's arm shade the floor).
		DILightProfiles::Apply(Light, FName(TEXT("cab_festoon")), LightLumens, true);
		Light->SetLightColor(FLinearColor(1.f, 0.9f, 0.76f));   // (the yellowed lens over the bulb's own 2,900 K)
		Light->SetAttenuationRadius(LightReachCm);
		Light->SetVolumetricScatteringIntensity(0.f);
		Light->SetVisibility(false);
		Light->RegisterComponent();
	}

	// Her switches: drawn where cabs.json has them (CAB LIGHT on every cab, WIPERS where she has a windscreen).
	if (Seat)
		for (const DeadIronSim::CabControl& C : Seat->Controls)
			if (C.Id == "cabLight" || C.Id == "wipers") AddSwitch(UTF8_TO_TCHAR(C.Id.c_str()), C.At, Seat->Eye);

	// Her wipers and the panes they wipe.
	const auto& All = AllWipers();
	const auto W = All.find(Kind);
	if (W != All.end())
		for (const DeadIronSim::WiperDef& D : W->second)
		{
			FWiper F;
			F.Def = D;
			F.Part = FName(UTF8_TO_TCHAR(D.Part.c_str()));
			F.Pane = FName(UTF8_TO_TCHAR(D.Pane.c_str()));
			F.Rest = ADITruck::PartTurn();
			Defs.Add(F);
			if (Panes.ContainsByPredicate([&F](const FPane& P) { return P.Part == F.Pane; })) continue;
			UStaticMeshComponent* M = T->PartMesh(F.Pane);
			const int32 Slot = M ? M->GetMaterialIndex(FName(TEXT("glass"))) : INDEX_NONE;
			if (Slot == INDEX_NONE) continue;
			FPane P;
			P.Part = F.Pane;
			P.Mesh = M;
			P.Slot = Slot;
			Panes.Add(P);
		}
	UE_LOG(LogDeadIron, Log, TEXT("%s: cab light %s, %d switches, %d wipers over %d panes"), *T->GetName(), Lamp ? TEXT("hung") : TEXT("none"), Switches.Num(), Defs.Num(), Panes.Num());
	return true;
}

void UDITruckCab::AddSwitch(const FString& Id, const V3& At, const V3& Eye)
{
	ADITruck* T = Truck();
	UStaticMesh* Cube = Shape(TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl = Shape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!T || !Cube || !Cyl) return;
	// The plate faces the driver's eye; the toggle stands out of it and leans up (on) or down (off).
	const FVector Here = Local(At);
	const FVector ToEye = (Local(Eye) - Here).GetSafeNormal();
	const FQuat Face = FRotationMatrix::MakeFromZ(ToEye).ToQuat();
	auto Make = [T](UStaticMesh* M, const FVector& L, const FQuat& Q, const FVector& S, UMaterialInterface* Look) {
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(T);
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetupAttachment(T->CabFrame());
		C->SetRelativeLocationAndRotation(L, Q);
		C->SetRelativeScale3D(S);
		if (Look) C->SetMaterial(0, Look);
		C->RegisterComponent();
		return C;
	};
	SwitchMeshes.Add(Make(Cube, Here - ToEye * 0.2f, Face, FVector(0.034f, 0.034f, 0.005f), DIShapeLook::Make(this, FLinearColor(0.015f, 0.015f, 0.016f), TEXT("BlackMetal"), 0.f, 0.5f)));
	UStaticMeshComponent* Toggle = Make(Cyl, Here, Face, FVector(0.007f, 0.007f, 0.022f), DIShapeLook::Make(this, FLinearColor(0.62f, 0.62f, 0.64f), TEXT("Steel"), 0.9f, 0.25f));
	SwitchMeshes.Add(Toggle);
	FSwitch S;
	S.Id = Id;
	S.Toggle = Toggle;
	// (Its hinge lies across the plate, level: the toggle leans up or down about it.)
	S.Hinge = FVector::CrossProduct(ToEye, FVector::UpVector).GetSafeNormal();
	if (S.Hinge.IsNearlyZero()) S.Hinge = FVector::ForwardVector;
	S.Square = ToEye;
	S.Foot = Here;
	Switches.Add(S);
}

void UDITruckCab::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetNetMode() == NM_DedicatedServer) return;
	ADITruck* T = Truck();
	if (!T || T->IsTrailer()) return;
	if (!bSetUp)
	{
		SetupWait += DeltaTime;
		if (SetupWait < 0.5f) return;
		SetupWait = 0.f;
		bSetUp = Setup();
		if (!bSetUp) return;
	}
	const FDITruckControls& C = T->ShownControls();

	// The lamp.
	const bool bLight = C.bMaster && C.bCabLight;
	if (bLight != bLit)
	{
		bLit = bLight;
		if (Light) Light->SetVisibility(bLit);
		if (LensLook) LensLook->SetScalarParameterValue(TEXT("Lit"), bLit ? DILightProfiles::LensNits(FName(TEXT("cab_festoon"))) : 0.f);   // (nits)
	}

	// The switches' toggles.
	for (FSwitch& S : Switches)
	{
		UStaticMeshComponent* Tg = S.Toggle.Get();
		if (!Tg) continue;
		const bool bOn = S.Id == TEXT("cabLight") ? C.bCabLight : C.bWipers;
		if (S.Shown == int8(bOn)) continue;
		S.Shown = int8(bOn);
		// Square to the plate, leant ToggleLean degrees up (on) or down (off) about its hinge; its middle 1.1 cm
		// out from the plate (the cylinder is 100 units tall, scaled to 2.2 cm).
		const FVector A = FQuat(S.Hinge, FMath::DegreesToRadians(ToggleLean)).RotateVector(S.Square);
		const FVector B = FQuat(S.Hinge, FMath::DegreesToRadians(-ToggleLean)).RotateVector(S.Square);
		const FVector Dir = ((A.Z > B.Z) == bOn ? A : B).GetSafeNormal();
		Tg->SetRelativeLocationAndRotation(S.Foot + Dir * 1.1f, FRotationMatrix::MakeFromZ(Dir).ToQuat());
	}

	// The wipers and the rain.
	ShowWipers(T, C.bMaster && C.bWipers, DeltaTime);
	ShowRain(T, DeltaTime);
}

void UDITruckCab::ShowWipers(ADITruck* T, bool bRun, float Dt)
{
	if (Defs.Num() == 0) return;
	const double Cycle = Defs[0].Def.Cycle;
	Motor.Step(bRun, Dt, Cycle);
	const float Now = Motor.bRunning ? float(DeadIronSim::CabKit::Swing(Motor.Phase, Cycle)) : 0.f;
	if (Now == Swung) return;
	Swung = Now;
	const UDITeardownComponent* TD = T->FindComponentByClass<UDITeardownComponent>();
	for (const FWiper& W : Defs)
	{
		UStaticMeshComponent* M = T->PartMesh(W.Part);
		if (!M || !ADITruck::PartShown(M) || (TD && TD->IsGone(W.Part))) continue;
		// The way it lies now against parked, both in her root's frame, and the turn between them about its spindle.
		const USceneComponent* Parent = M->GetAttachParent();
		const FQuat ToParent = (Parent ? Parent->GetComponentQuat() : T->GetActorQuat()).Inverse();
		const FVector Axis = ToParent.RotateVector(GltfWorldDir(W.Def.Axis)).GetSafeNormal();
		const FVector From = ToParent.RotateVector(GltfWorldDir(W.Def.Park));
		const FVector To = ToParent.RotateVector(GltfWorldDir(W.Def.At(W.Def.SweepDeg * Now)));
		const double Ang = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(From, To), Axis), FVector::DotProduct(From, To));
		M->SetRelativeRotation(FQuat(Axis, Ang) * W.Rest);
	}
}

void UDITruckCab::ShowRain(ADITruck* T, float Dt)
{
	if (Panes.Num() == 0) return;
	UWorld* W = GetWorld();
	if (!W) return;
	// Rain on her where the sky is over her (a roof over her, the shed's or a bridge's, looked for every 2 s).
	const ADIWeather* Wx = ADIWeather::Get(this);
	const double Rain = Wx ? Wx->GetNow().Rain : 0.0;
	CoverWait -= Dt;
	if (CoverWait <= 0.f)
	{
		CoverWait = 2.f;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DITruckCabCover), false, T);
		const FVector From = T->GetActorLocation() + FVector(0, 0, 350.0);
		bCovered = W->LineTraceSingleByChannel(Hit, From, From + FVector(0, 0, 3000.0), ECC_WorldStatic, Q);
	}
	// (Snow, Docs/Weather.md) The air round her (her engine reads it: cold starts), mist inside her glass and
	// snow on it, kept off by her heater (fitted, on, the engine running) and her engine's warmth.
	double SnowFall = 0.0, Air = 10.0;
	if (Wx)
	{
		Air = DeadIronSim::AirAt(Wx->GetState(), DeadIronSim::EstateCalendar(), T->GetActorLocation().Z / 100.0);
		const TorqueWeather::State& Sky = Wx->GetSkyWeather();
		SnowFall = FMath::Clamp(Sky.Snow / 3.0, 0.0, 1.0);
	}
	if (DeadIronSim::TruckState* S = T->SimState())
	{
		S->Air = Air;
		const bool bBlowing = S->Heater && S->Spec && S->Spec->Cooling.Heater > 0.0 && S->Engine.Running;
		const double Warmth = DeadIronSim::CabKit::ScreenWarmth(bBlowing, S->Engine.Running ? S->Engine.Warm : S->Engine.Warm * 0.3);
		Mist = DeadIronSim::CabKit::StepScreenMist(Mist, Air, Rain, Warmth, Dt);
		ScreenSnow = DeadIronSim::CabKit::StepScreenSnow(ScreenSnow, SnowFall, bCovered, Air, Warmth, Dt);
	}
	// (What falls as rain: in snow, none.)
	Wet = DeadIronSim::CabKit::StepScreenWet(Wet, Rain * (1.0 - DeadIronSim::SnowShare(Air)), bCovered, Dt);
	// Only near the camera (and once dry, left dry).
	const APlayerController* PC = W->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager && FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), T->GetActorLocation()) > ShowWithinCm * ShowWithinCm) return;
	const bool bCold = Mist > 0.001 || ScreenSnow > 0.001;
	if (Wet <= 0.001 && !bRainShown && !bCold && !bColdShown) return;
	bRainShown = Wet > 0.001;
	bColdShown = bCold;
	const float Fill = float(DeadIronSim::CabKit::RefillSeconds(Rain, T->ShownSnap().Vel.Size() / 100.0));
	const UDITeardownComponent* TD = T->FindComponentByClass<UDITeardownComponent>();
	for (FPane& P : Panes)
	{
		UStaticMeshComponent* M = P.Mesh.Get();
		if (!M || !ADITruck::PartShown(M)) continue;
		UMaterialInstanceDynamic* Mid = P.Look.Get();
		// (The pane's own instance, made dynamic once: the cab mist and the lamps share one with us, as made.)
		if (!Mid || M->GetMaterial(P.Slot) != Mid)
		{
			Mid = M->CreateDynamicMaterialInstance(P.Slot);
			if (!Mid) continue;
			P.Look = Mid;
			Looks.Add(Mid);
		}
		Mid->SetScalarParameterValue(TEXT("ScreenRain"), float(Wet));
		Mid->SetScalarParameterValue(TEXT("ScreenSnow"), float(ScreenSnow));
		Mid->SetScalarParameterValue(TEXT("ScreenMist"), float(Mist));
		Mid->SetScalarParameterValue(TEXT("ScreenFill"), Fill);
		// Each wiper over this pane, in the pane's own frame (cm): its spindle and reach, parked way and blade's
		// start, the way it swings and how far, and where its motor is in the stroke.
		const FTransform PaneT = M->GetComponentTransform();
		int32 N = 0;
		for (const FWiper& Wp : Defs)
		{
			if (Wp.Pane != P.Part || N >= 2) continue;
			UStaticMeshComponent* WM = T->PartMesh(Wp.Part);
			const bool bOn = WM && ADITruck::PartShown(WM) && !(TD && TD->IsGone(Wp.Part));
			const FString Pre = FString::Printf(TEXT("Wipe%d"), N++);
			if (!bOn)
			{
				Mid->SetVectorParameterValue(*(Pre + TEXT("P")), FLinearColor(0, 0, 0, 0));
				continue;
			}
			const double Sign = Wp.Def.SweepDeg >= 0.0 ? 1.0 : -1.0;
			const FVector Piv = PaneT.InverseTransformPosition(GltfWorld(Wp.Def.Pivot));
			const FVector Park = PaneT.InverseTransformVectorNoScale(GltfWorldDir(Wp.Def.Park)).GetSafeNormal();
			const FVector Side = PaneT.InverseTransformVectorNoScale(GltfWorldDir(Wp.Def.At(90.0 * Sign))).GetSafeNormal();
			Mid->SetVectorParameterValue(*(Pre + TEXT("P")), FLinearColor(Piv.X, Piv.Y, Piv.Z, float(Wp.Def.Reach * 100.0 + 1.5)));
			Mid->SetVectorParameterValue(*(Pre + TEXT("D")), FLinearColor(Park.X, Park.Y, Park.Z, float(FMath::Max(0.0, Wp.Def.BladeFrom * 100.0 - 1.0))));
			Mid->SetVectorParameterValue(*(Pre + TEXT("S")), FLinearColor(Side.X, Side.Y, Side.Z, float(FMath::DegreesToRadians(FMath::Abs(Wp.Def.SweepDeg)))));
			Mid->SetVectorParameterValue(*(Pre + TEXT("C")), FLinearColor(float(Motor.Phase), float(Wp.Def.Cycle), float(FMath::Min(Motor.SinceStop, 1e5)), Motor.bRunning ? 1.f : 0.f));
		}
		for (; N < 2; N++) Mid->SetVectorParameterValue(*FString::Printf(TEXT("Wipe%dP"), N), FLinearColor(0, 0, 0, 0));
	}
}
