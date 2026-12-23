#include "Vehicle/DITruckLamps.h"

#include "Fix/DIMachineLook.h"
#include "Lights/DILightProfiles.h"

#include "DeadIron.h"

#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sim/Vehicle/Cab.h"
#include "Sim/Vehicle/RunningGear.h"
#include "Trailer/DITrailerComponent.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"

namespace DITruckLampsDetail
{
// The parts whose clear glass is her headlamps (the Scout's are in her wings, the Drover's in her grille).
bool IsHeadPart(const FName Id)
{
	static const FName Head[] = {TEXT("lampL"), TEXT("lampR"), TEXT("wingL"), TEXT("wingR"), TEXT("grille")};
	for (const FName& H : Head)
		if (Id == H) return true;
	return false;
}
} // namespace DITruckLampsDetail

UDITruckLamps::UDITruckLamps()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.f;
	SetIsReplicatedByDefault(false);
}

ADITruck* UDITruckLamps::Truck() const { return Cast<ADITruck>(GetOwner()); }

bool UDITruckLamps::Setup()
{
	ADITruck* T = Truck();
	if (!T || T->ModelParts() == 0) return false;
	using namespace DITruckLampsDetail;
	for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& P : T->PartMeshes())
	{
		UStaticMeshComponent* C = P.Value;
		if (!C) continue;
		const TArray<FName> Slots = C->GetMaterialSlotNames();
		for (int32 i = 0; i < Slots.Num(); i++)
		{
			const FString S = Slots[i].ToString();
			const bool bUpgradePart = P.Key.ToString().StartsWith(TEXT("upg_"));
			const bool bHeadGlass = S.StartsWith(TEXT("lamp_lens")) && (IsHeadPart(P.Key) || bUpgradePart);
			const bool bRedGlass = S.StartsWith(TEXT("lamp_red")) && P.Key != FName(TEXT("fixtures"));   // (the dashboard's warning lamps are the gauges')
			const bool bAmberGlass = S.StartsWith(TEXT("lamp_amber")) && bUpgradePart;   // (beacons' domes; her own indicators aren't lit)
			if (!bHeadGlass && !bRedGlass && !bAmberGlass) continue;
			FGlass G;
			G.Part = C;
			G.Slot = C->GetMaterialIndex(Slots[i]);
			G.bRed = bRedGlass;
			if (bUpgradePart && (bHeadGlass || bAmberGlass))
			{
				G.Upgrade = P.Key;
				for (const FDIUpgradeBeam& B : T->UpgradeBeams())
					if (B.Part == P.Key) G.bWork = B.bWork, G.bSearch = B.bSearch, G.bBeacon = B.bBeacon;
				if (bAmberGlass && !G.bBeacon) continue;
			}
			if (G.Slot != INDEX_NONE) Glass.Add(G);
		}
		// A beam from each headlamp: from the front of its glass, along her nose (local -Y), dipped.
		if ((P.Key == FName(TEXT("lampL")) || P.Key == FName(TEXT("lampR"))) && C->GetStaticMesh())
		{
			const FBox Local = C->GetStaticMesh()->GetBoundingBox();
			const FTransform Rel = C->GetRelativeTransform();
			const FBox InTruck = Local.TransformBy(Rel);
			const FVector At(InTruck.GetCenter().X, InTruck.Min.Y - 10.f, InTruck.GetCenter().Z);
			USpotLightComponent* L = NewObject<USpotLightComponent>(T, *FString::Printf(TEXT("Beam_%s"), *P.Key.ToString()));
			L->SetupAttachment(T->GetRootComponent());
			// (Q2) A real 1970s sealed-beam headlamp, dipped for British roads: its IES profile (Data/Lights/
			// photometry.json sealed_beam_dipped) has the cut-off and the kick-up to the kerb, so the light points
			// straight along her nose, turned only as the profile needs. Both lamps cast their shadows (MegaLights).
			L->SetRelativeLocationAndRotation(At, (FRotator(0.f, -90.f, 0.f).Quaternion() * DILightProfiles::Turn(HeadFixture())).Rotator());
			DILightProfiles::Apply(L, HeadFixture(), -1.0, true);
			// Clear the 8 cm emitter from the lens. Feather the outer spill while
			// retaining the dipped IES cut-off and the shadowed central beam.
			L->SetInnerConeAngle(19.f);
			L->SetOuterConeAngle(55.f);
			L->SetVisibility(false);
			L->RegisterComponent();
			Lights.Add(L);
			FSpot Sp;
			Sp.Lamp = C;
			Sp.Light = L;
			Sp.Fixture = HeadFixture();
			Spots.Add(Sp);
		}
	}
	// (V4) Her upgrades' lamps: each from its place on its part, along its own way, no shadows (one a truck
	// is her left headlamp's). Its place is in vehicle.json's frame; her root hangs about her centre of mass.
	const DeadIronSim::V3 Com = T->Sim() ? T->Sim()->Kit().Com : DeadIronSim::V3();
	int32 Ups = 0;
	for (const FDIUpgradeBeam& B : T->UpgradeBeams())
	{
		const TObjectPtr<UStaticMeshComponent>* Part = T->PartMeshes().Find(B.Part);
		if (!Part || !*Part) continue;
		const DeadIronSim::V3 Design(-B.At.x, B.At.y, -B.At.z);
		USpotLightComponent* L = NewObject<USpotLightComponent>(T, *FString::Printf(TEXT("Beam_%s_%d"), *B.Part.ToString(), Ups++));
		// (A searchlight's beam rides its lamp, turning with it: its yoke and lamp made here, at rest.)
		USceneComponent* On = T->GetRootComponent();
		if (B.bSearch && MakeSearch(T, B.Part)) On = Head.Get();
		L->SetupAttachment(On);
		// (Unreal yaw -90 is her nose, -Y; turning towards her right, +X, is more yaw.) (Q2) The lamp as a real
		// fitting by its cone (a pencil driving lamp, a fog lamp, a work flood), its lumens from upgrades.json,
		// casting its shadow; its reach is the data's.
		const FName Fixture = DILightProfiles::ForCone(B.Outer, B.bWork);
		const FTransform OnRoot(FRotator(-float(B.Dip), -90.f + float(B.Yaw), 0.f).Quaternion() * DILightProfiles::Turn(Fixture), DITruckFrame::ToUnreal(Design - Com));
		const FTransform Rel = On == T->GetRootComponent() ? OnRoot : OnRoot.GetRelativeTransform(HeadRest);
		L->SetRelativeLocationAndRotation(Rel.GetLocation(), Rel.GetRotation());
		// (A beacon's beam: amber through its dome, no shadow, swung round each frame.)
		DILightProfiles::Apply(L, Fixture, B.Lumens, !B.bBeacon);
		L->SetAttenuationRadius(float(B.Reach * 100.0));
		if (B.bBeacon)
		{
			L->SetUseTemperature(false);
			L->SetLightColor(FLinearColor(1.f, 0.42f, 0.04f));
		}
		L->SetVisibility(false);
		L->RegisterComponent();
		Lights.Add(L);
		FSpot Sp;
		Sp.Lamp = *Part;
		Sp.Light = L;
		Sp.Upgrade = B.Part;
		Sp.bWork = B.bWork;
		Sp.Fixture = Fixture;
		Sp.Lumens = B.Lumens;
		Sp.bSearch = B.bSearch;
		Sp.bBeacon = B.bBeacon;
		Sp.Yaw = float(B.Yaw);
		Sp.Dip = float(B.Dip);
		Spots.Add(Sp);
	}
	UE_LOG(LogDeadIron, Log, TEXT("%s: %d lamp glasses, %d lamp beams (%d of them her upgrades')"), *T->GetName(), Glass.Num(), Spots.Num(), Ups);
	return true;
}

bool UDITruckLamps::UpgradeLit(FName Part, bool bWork, bool bSearch, bool bBeacon, const FDITruckControls* C) const
{
	// (Rear work lamps answer her cab's work lamps switch; a truck whose cab has none runs them off her lamps
	// switch. A searchlight and beacons each answer their own.)
	if (!C || !C->bMaster || !Working.Contains(Part)) return false;
	if (bSearch) return C->bSearchlight;
	if (bBeacon) return C->bBeacons;
	return bWork && bWorkSwitch ? C->bWorkLights : C->bLights;
}

bool UDITruckLamps::MakeSearch(ADITruck* T, FName Part)
{
	if (Head.IsValid()) return true;
	const FDIUpgradeRig* R = T->UpgradeRig(Part);
	const TObjectPtr<UStaticMeshComponent>* On = T->PartMeshes().Find(Part);
	if (!R || !R->bSearch || !On || !*On) return false;
	const FString Title = T->KindTitle();
	for (const FDIUpgradeMover& M : R->Moving)
	{
		UStaticMesh* Mesh = ADITruck::PartMeshOf(Title, M.Mesh);
		if (!Mesh)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("%s: no mesh %s for its searchlight (Tools/vehicles/ue_import_vehicles.py)"), *T->GetName(), *M.Mesh);
			return false;
		}
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(T, *FString::Printf(TEXT("Search_%s"), *M.Name.ToString()));
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(T->GetRootComponent());
		const FTransform Rest(ADITruck::PartTurn(), T->PartLocal(M.Pivot));
		C->SetRelativeTransform(Rest);
		C->RegisterComponent();
		Turning.Add(C);
		if (M.Name == FName(TEXT("yoke"))) Yoke = C, YokeRest = Rest;
		else if (M.Name == FName(TEXT("head"))) Head = C, HeadRest = Rest;
	}
	if (!Head.IsValid() || !Yoke.IsValid()) return false;
	SearchPart = Part;
	TiltMin = float(R->TiltMin);
	TiltMax = float(R->TiltMax);
	// (Its lamp's glass, lit with its beam.)
	const TArray<FName> Slots = Head->GetMaterialSlotNames();
	for (int32 i = 0; i < Slots.Num(); i++)
		if (Slots[i].ToString().StartsWith(TEXT("lamp_lens")))
		{
			FGlass G;
			G.Part = Head.Get();
			G.Slot = Head->GetMaterialIndex(Slots[i]);
			G.Upgrade = Part;
			G.bSearch = true;
			if (G.Slot != INDEX_NONE) Glass.Add(G);
		}
	return true;
}

bool UDITruckLamps::SearchPivot(FVector& Out) const
{
	const UStaticMeshComponent* H = Head.Get();
	if (!H || !H->GetVisibleFlag()) return false;
	Out = H->GetComponentLocation();
	return true;
}

bool UDITruckLamps::SearchLit() const
{
	for (const FSpot& S : Spots)
		if (S.bSearch && S.Light.IsValid() && S.Light->IsVisible()) return true;
	return false;
}

void UDITruckLamps::TurnSearch(float Dt, const FDITruckControls* C)
{
	UStaticMeshComponent* Y = Yoke.Get();
	UStaticMeshComponent* H = Head.Get();
	ADITruck* T = Truck();
	if (!Y || !H || !T) return;
	// (Shown with its part: unbolted and taken off her, it goes with it.)
	const TObjectPtr<UStaticMeshComponent>* On = T->PartMeshes().Find(SearchPart);
	const bool bShown = On && ADITruck::PartShown(*On);
	if (Y->GetVisibleFlag() != bShown) Y->SetVisibility(bShown);
	if (H->GetVisibleFlag() != bShown) H->SetVisibility(bShown);
	if (!bShown) return;
	// Its motor turns it toward where it is wanted (only while switched on, with her master switch on: off,
	// it stays where it was left), the short way round.
	if (C && C->bMaster && C->bSearchlight && Working.Contains(SearchPart))
	{
		const float WantYaw = float(C->SearchYaw), WantTilt = FMath::Clamp(float(C->SearchTilt), TiltMin, TiltMax);
		const float Step = SearchSlew * Dt;
		SYaw = FRotator::NormalizeAxis(SYaw + FMath::Clamp(FRotator::NormalizeAxis(WantYaw - SYaw), -Step, Step));
		STilt += FMath::Clamp(WantTilt - STilt, -Step, Step);
	}
	// (Her root's frame: about her up (+Z) towards her right is more yaw; up is about her +X, the negative way.)
	const FQuat Round(FVector::UpVector, FMath::DegreesToRadians(SYaw));
	const FQuat Tip(FVector::XAxisVector, FMath::DegreesToRadians(-STilt));
	Y->SetRelativeRotation(Round * YokeRest.GetRotation());
	H->SetRelativeRotation(Round * Tip * HeadRest.GetRotation());
}

int32 UDITruckLamps::UpgradeBeamsLit() const
{
	int32 N = 0;
	for (const FSpot& S : Spots)
		if (!S.Upgrade.IsNone() && S.Light.IsValid() && S.Light->IsVisible()) N++;
	return N;
}

int32 UDITruckLamps::WorkBeamsLit() const
{
	int32 N = 0;
	for (const FSpot& S : Spots)
		if (S.bWork && S.Light.IsValid() && S.Light->IsVisible()) N++;
	return N;
}

void UDITruckLamps::SetGlow(FGlass& G, float Lit)
{
	UStaticMeshComponent* C = G.Part.Get();
	if (!C) return;
	UMaterialInstanceDynamic* M = G.Look.Get();
	// (Made the first time it is lit; made again if another look put its own material on the slot.)
	if (!M || C->GetMaterial(G.Slot) != M)
	{
		if (Lit <= 0.f && !M) return;
		M = C->CreateDynamicMaterialInstance(G.Slot, C->GetMaterial(G.Slot));
		if (!M) return;
		Looks.Add(M);
		G.Look = M;
		G.Shown = -1.f;
	}
	if (G.Shown == Lit) return;
	M->SetScalarParameterValue(TEXT("Lit"), Lit);
	G.Shown = Lit;
}

float UDITruckLamps::HeadGlow() const
{
	float Best = 0.f;
	for (const FGlass& G : Glass)
		if (!G.bRed && G.Upgrade.IsNone() && G.Look.IsValid() && G.Part.IsValid() && ADITruck::PartShown(G.Part.Get())) Best = FMath::Max(Best, G.Shown);
	return Best;
}

float UDITruckLamps::RedGlow() const
{
	float Best = 0.f;
	for (const FGlass& G : Glass)
		if (G.bRed && G.Look.IsValid() && G.Part.IsValid() && ADITruck::PartShown(G.Part.Get())) Best = FMath::Max(Best, G.Shown);
	return Best;
}

void UDITruckLamps::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetNetMode() == NM_DedicatedServer) return;
	ADITruck* T = Truck();
	if (!T) return;
	if (!bSetUp)
	{
		// (Her model is hung once her kind is known; a client's arrives a little later.)
		SetupWait += DeltaTime;
		if (SetupWait < 0.5f) return;
		SetupWait = 0.f;
		bSetUp = Setup();
		if (!bSetUp) return;
	}
	// Whose switches: her own, or (a trailer) those of the truck towing her.
	const ADITruck* From = T;
	if (T->IsTrailer())
	{
		const UDITrailerComponent* Tr = T->FindComponentByClass<UDITrailerComponent>();
		From = Tr ? Tr->Tug() : nullptr;
	}
	const FDITruckControls* C = From ? &From->ShownControls() : nullptr;
	// (D5) A trailer's lamps through her seven-pin plug: corroded green pins pass nothing (Fix/DIMachineLook).
	const UDIMachineLook* ML = T->IsTrailer() ? UDIMachineLook::Of(T) : nullptr;
	const bool bPower = C && C->bMaster && (!ML || ML->PlugPasses());
	bHead = bPower && C->bLights;
	bBrake = bPower && C->Brake > 0.05f;
	bTail = bHead;
	// (V4) Which of her upgrade parts work now: on her, not worn out, not lacking what they need.
	WorkingWait -= DeltaTime;
	if (WorkingWait <= 0.f)
	{
		WorkingWait = 0.5f;
		const UDIVehicleUpgradeSubsystem* Ups = UDIVehicleUpgradeSubsystem::Get(this);
		Working = Ups ? Ups->WorkingParts(T) : TSet<FName>();
		bool bWorkLamps = false;
		for (const FDIUpgradeBeam& B : T->UpgradeBeams()) bWorkLamps = bWorkLamps || (B.bWork && Working.Contains(B.Part));
		T->SetWorkLampsOn(bWorkLamps);
		bWorkSwitch = T->Seat() && T->Seat()->Find("workLights");
	}
	// (Docs/RunningGear.md) Her headlamps' fuse and bulbs, and how bright her volts and earth let them be:
	// where her sim runs (the host). A lamp part ending L or R is that side; another (a grille) either.
	const DeadIronSim::TruckState* St = T->SimState();
	const float Bright = St && T->Sim() ? FMath::Max(0.15f, float(DeadIronSim::RunningGear::LampBright(T->Sim()->Spec(), *St))) : 1.f;
	auto Works = [St](const UStaticMeshComponent* Part) -> bool
	{
		if (!St || !Part) return true;
		const FString N = Part->GetName();
		if (N.EndsWith(TEXT("L"))) return DeadIronSim::RunningGear::LampWorks(*St, 0);
		if (N.EndsWith(TEXT("R"))) return DeadIronSim::RunningGear::LampWorks(*St, 1);
		return DeadIronSim::RunningGear::LampWorks(*St, 0) || DeadIronSim::RunningGear::LampWorks(*St, 1);
	};
	// (Her searchlight turned; her beacons' mirrors round, and how much each faces the one looking.)
	TurnSearch(DeltaTime, C);
	bBeacons = false;
	for (const FSpot& S : Spots)
		bBeacons = bBeacons || (S.bBeacon && UpgradeLit(S.Upgrade, false, false, true, C) && ADITruck::PartShown(S.Lamp.Get()));
	float Facing = 0.f;
	if (bBeacons)
	{
		BeaconTurn = FMath::Fmod(BeaconTurn + 360.f * BeaconRevs * DeltaTime, 360.f);
		const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
		for (const FSpot& S : Spots)
			if (USpotLightComponent* L = S.bBeacon ? S.Light.Get() : nullptr)
			{
				L->SetRelativeRotation(FRotator(-S.Dip, -90.f + S.Yaw + BeaconTurn, 0.f));
				if (PC)
				{
					const FVector To = (Eye - L->GetComponentLocation()).GetSafeNormal();
					Facing = FMath::Max(Facing, float(FVector::DotProduct(L->GetForwardVector(), To)));
				}
			}
	}
	const float BeaconGlow = BeaconGlowBase + BeaconGlowPeak * FMath::Pow(FMath::Max(0.f, Facing), 6.f);
	for (FGlass& G : Glass)
	{
		if (G.bBeacon) SetGlow(G, bBeacons ? BeaconGlow : 0.f);
		else if (!G.Upgrade.IsNone()) SetGlow(G, UpgradeLit(G.Upgrade, G.bWork, G.bSearch, false, C) ? HeadLitGlow : 0.f);
		else if (G.bRed) SetGlow(G, bBrake ? BrakeLitBright : (bTail ? TailLitDim : 0.f));
		else SetGlow(G, bHead && Works(G.Part.Get()) ? HeadLitGlow * Bright : 0.f);
	}
	for (const FSpot& S : Spots)
		if (USpotLightComponent* L = S.Light.Get())
		{
			const bool bLit = S.Upgrade.IsNone() ? bHead && Works(S.Lamp.Get()) : UpgradeLit(S.Upgrade, S.bWork, S.bSearch, S.bBeacon, C);
			// (Low volts or a bad earth: a dimmer filament, as her glass.)
			if (S.Upgrade.IsNone() && bLit) DILightProfiles::SetLevel(L, S.Fixture, S.Lumens, Bright);
			const bool bOn = bLit && ADITruck::PartShown(S.Lamp.Get());
			if (L->IsVisible() != bOn) L->SetVisibility(bOn);
		}
}

void UDITruckLamps::DrawBeacons(UCanvas* Canvas, const APlayerController* PC, UFont* Font)
{
	if (!Canvas || !PC || !PC->PlayerCameraManager || !PC->GetWorld()) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const APawn* Mine = PC->GetPawn();
	const float W = Canvas->ClipX, Hgt = Canvas->ClipY, Edge = 40.f;
	// (Flashing with the beacons' own beat: lit for the first half of each turn.)
	const double Now = PC->GetWorld()->GetRealTimeSeconds();
	const bool bFlash = FMath::Fmod(Now * BeaconRevs, 1.0) < 0.5;
	for (TActorIterator<ADITruck> It(PC->GetWorld()); It; ++It)
	{
		const ADITruck* T = *It;
		const UDITruckLamps* L = T ? T->FindComponentByClass<UDITruckLamps>() : nullptr;
		if (!L || !L->BeaconsLit() || T == Mine) continue;
		const FVector At = T->GetActorLocation() + FVector(0, 0, 300.f);
		const float Metres = float(FVector::Dist(Cam, At) / 100.0);
		if (Metres < 40.f) continue;
		const bool bAhead = FVector::DotProduct(At - Cam, Fwd) > 0.0;
		const FVector Proj = Canvas->Project(At);
		FVector2D S(Proj.X, Proj.Y);
		if (!(bAhead && S.X >= Edge && S.X <= W - Edge && S.Y >= Edge && S.Y <= Hgt - Edge))
		{
			// Held at the screen's edge, the way it lies (as a ping's marker).
			FVector2D D = S - FVector2D(W * 0.5f, Hgt * 0.5f);
			if (!bAhead) D = -D;
			if (D.IsNearlyZero()) D = FVector2D(0.f, 1.f);
			const float Kx = (W * 0.5f - Edge) / FMath::Max(FMath::Abs(D.X), 1e-3f);
			const float Ky = (Hgt * 0.5f - Edge) / FMath::Max(FMath::Abs(D.Y), 1e-3f);
			S = FVector2D(W * 0.5f, Hgt * 0.5f) + D * FMath::Min(Kx, Ky);
		}
		const FLinearColor Amber = bFlash ? FLinearColor(1.f, 0.55f, 0.05f, 1.f) : FLinearColor(0.45f, 0.25f, 0.03f, 0.8f);
		// A triangle over her (a warning's shape), a dark edge round it so it shows on snow and sky.
		const float R = 10.f;
		const FVector2D Pts[3] = {S + FVector2D(0, -R), S + FVector2D(R, R * 0.8f), S + FVector2D(-R, R * 0.8f)};
		for (int32 Pass = 0; Pass < 2; ++Pass)
			for (int32 K = 0; K < 3; ++K)
			{
				FCanvasLineItem Line(Pts[K], Pts[(K + 1) % 3]);
				Line.LineThickness = Pass ? 2.5f : 5.f;
				Line.SetColor(Pass ? Amber : FLinearColor(0.f, 0.f, 0.f, 0.6f));
				Canvas->DrawItem(Line);
			}
		const FString Text = FString::Printf(TEXT("%s  %.0f m"), *T->KindTitle(), Metres);
		FCanvasTextItem Tx(S + FVector2D(0.f, R + 4.f), FText::FromString(Text), Font, FLinearColor(1.f, 0.6f, 0.1f));
		Tx.bCentreX = true;
		Tx.bOutlined = true;
		Tx.OutlineColor = FLinearColor::Black;
		Canvas->DrawItem(Tx);
	}
}
