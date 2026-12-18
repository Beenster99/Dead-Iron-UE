#include "Vehicle/DITruckCab.h"

#include "DeadIron.h"
#include "Lights/DILightProfiles.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Look/DIFittings.h"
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
	auto Make = [T, Root](UStaticMesh* M, const FTransform& At, UMaterialInterface* Look) {
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(T);
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetupAttachment(Root);
		C->SetRelativeTransform(At);
		if (Look) C->SetMaterial(0, Look);
		C->RegisterComponent();
		return C;
	};

	// The lamp under her roof (Tools/fittings: a pressed steel dome lamp, 16 by 10 cm, its flange on the roof
	// across her), its ribbed lens in its bezel, and the light just under the lens.
	const std::map<std::string, V3>& Places = CabLights();
	const auto It = Places.find(Kind);
	if (Seat && It != Places.end())
	{
		const FVector At = Local(It->second);
		UStaticMesh* LampM = DIFittings::Mesh(TEXT("CabLamp"));
		UStaticMesh* LensM = DIFittings::Mesh(TEXT("CabLampLens"));
		Lamp = Make(LampM, DIFittings::Put(LampM, FTransform(At)), nullptr);
		LensLook = DIShapeLook::Make(this, FLinearColor(0.88f, 0.84f, 0.74f), TEXT("Lens"), 0.f, 0.1f);
		LampLens = Make(LensM, DIFittings::Put(LensM, FTransform(At)), LensLook);
		Light = NewObject<UPointLightComponent>(T, TEXT("CabLight"));
		Light->SetupAttachment(Root);
		Light->SetRelativeLocation(At - FVector(0, 0, 4.f));
		// (Q2) A real festoon lamp (Data/Lights/photometry.json cab_festoon): its IES profile in candela, and its
		// shadows (MegaLights: the cab's seats and the driver's arm shade the floor). A 5 W bulb behind an old lens,
		// and as warm as it looks to an eye used to it: the picture's white is daylight's, and at the bulb's own
		// 2,900 K, tinted for a yellowed lens as well, the whole cab was deep orange (the owner, 0.16.0: "very orange
		// and bright").
		DILightProfiles::Apply(Light, FName(TEXT("cab_festoon")), LightLumens, true);
		Light->SetLightColor(FLinearColor::White);
		Light->SetTemperature(LightKelvin);
		Light->SetAttenuationRadius(LightReachCm);
		Light->SetVolumetricScatteringIntensity(0.f);
		Light->SetVisibility(false);
		Light->RegisterComponent();
	}

	// Her switches (CAB LIGHT on every cab, WIPERS where she has a windscreen) are her own dash's: each cab's styled
	// moving switch, lever_cabLight and lever_wipers (Docs/CabInteriors.md), flicked by ADITruck::DrawLevers from
	// the same controls where cabs.json has them. (Until 8 Dec 2026 this drew a plate and toggle of engine shapes
	// over them as well.)
	int32 Switches = 0;
	if (Seat)
		for (const DeadIronSim::CabControl& C : Seat->Controls)
			Switches += C.Id == "cabLight" || C.Id == "wipers" ? 1 : 0;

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
	MakeRainRoof(T);
	UE_LOG(LogDeadIron, Log, TEXT("%s: cab light %s, %d switches, %d wipers over %d panes, roof to the rain %s"), *T->GetName(), Lamp ? TEXT("hung") : TEXT("none"), Switches, Defs.Num(), Panes.Num(),
		RainRoof ? TEXT("on") : TEXT("none"));
	return true;
}

void UDITruckCab::MakeRainRoof(ADITruck* T)
{
	UStaticMeshComponent* Roof = T->PartMesh(FName(TEXT("roof")));
	if (!Roof || !Roof->GetStaticMesh()) return;
	// (On what her roof hangs from, so it rides with it: a tilt cab. Its top 2 cm only: a hand or an eye aiming up
	// from her seat goes through her lining, which ignores Visibility, and stops there, a little above her Body box's
	// top where it stopped before.)
	USceneComponent* Under = Roof->GetAttachParent();
	if (!Under) return;
	const FBox B = Roof->GetStaticMesh()->GetBoundingBox().TransformBy(Roof->GetRelativeTransform());
	const double Thick = 2.0;
	RainRoof = NewObject<UBoxComponent>(T, TEXT("RainRoof"));
	RainRoof->SetupAttachment(Under);
	RainRoof->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	RainRoof->SetCollisionObjectType(ECC_WorldDynamic);
	RainRoof->SetCollisionResponseToAllChannels(ECR_Ignore);
	RainRoof->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	RainRoof->SetGenerateOverlapEvents(false);
	RainRoof->SetCanEverAffectNavigation(false);
	RainRoof->SetHiddenInGame(true);
	RainRoof->SetRelativeLocation(FVector(B.GetCenter().X, B.GetCenter().Y, B.Max.Z - Thick * 0.5));
	RainRoof->InitBoxExtent(FVector(B.GetExtent().X, B.GetExtent().Y, Thick * 0.5));
	RainRoof->RegisterComponent();
	RainRoofOf = Roof;
}

void UDITruckCab::ShowRainRoof()
{
	// (On while her roof is: taken off at the teardown, the rain comes in.)
	if (!RainRoof) return;
	const bool bOn = ADITruck::PartShown(RainRoofOf.Get());
	if (bOn == (RainRoof->GetCollisionEnabled() != ECollisionEnabled::NoCollision)) return;
	RainRoof->SetCollisionEnabled(bOn ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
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
	ShowRainRoof();

	// The lamp.
	const bool bLight = C.bMaster && C.bCabLight;
	if (bLight != bLit)
	{
		bLit = bLight;
		if (Light) Light->SetVisibility(bLit);
		if (LensLook) LensLook->SetScalarParameterValue(TEXT("Lit"), bLit ? DILightProfiles::LensNits(FName(TEXT("cab_festoon"))) * LightLumens / 100.f : 0.f);   // (nits)
	}


	// The wipers and the rain.
	ShowWipers(T, C.bMaster && C.bWipers, DeltaTime);
	ShowRain(T, DeltaTime);
}

bool UDITruckCab::Inside(FVector& Foot, FVector& Head, FVector& Back) const
{
	const ADITruck* T = Truck();
	const DeadIronSim::CabSeat* Seat = T ? T->Seat() : nullptr;
	if (!Seat || Panes.Num() == 0) return false;
	const FTransform At = T->GetActorTransform();
	FBox Glass(ForceInit);
	for (const FPane& P : Panes)
		if (const UStaticMeshComponent* M = P.Mesh.Get(); M && M->GetStaticMesh() && ADITruck::PartShown(M))
			Glass += M->GetStaticMesh()->GetBoundingBox().TransformBy(M->GetComponentTransform().GetRelativeTransform(At));
	if (!Glass.IsValid) return false;
	// (Her nose is her -Y: the screen leans back from its foot.)
	double Behind = Local(Seat->Eye).Y;
	for (const V3& R : Seat->Riders) Behind = FMath::Max(Behind, Local(R).Y);
	const double X = Glass.GetCenter().X;
	Foot = At.TransformPosition(FVector(X, Glass.Min.Y, Glass.Min.Z));
	Head = At.TransformPosition(FVector(X, Glass.Max.Y, Glass.Max.Z));
	Back = At.TransformPosition(FVector(X, Behind + 50.0, Glass.Min.Z));
	return true;
}

bool UDITruckCab::RoofFront(FVector& Front) const
{
	const ADITruck* T = Truck();
	if (!T || !RainRoof || RainRoof->GetCollisionEnabled() == ECollisionEnabled::NoCollision) return false;
	const FTransform At = T->GetActorTransform();
	const FBox B = FBox(-RainRoof->GetUnscaledBoxExtent(), RainRoof->GetUnscaledBoxExtent())
		.TransformBy(RainRoof->GetComponentTransform().GetRelativeTransform(At));
	// (Her nose is her -Y.)
	Front = At.TransformPosition(FVector(B.GetCenter().X, B.Min.Y, B.Max.Z));
	return true;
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
	const double Rain = Wx ? Wx->Rain01At(T->GetActorLocation()) : 0.0;   // ([L4] the rain where she is: under a shower or not)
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
