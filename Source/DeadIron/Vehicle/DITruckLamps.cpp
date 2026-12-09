#include "Vehicle/DITruckLamps.h"

#include "Fix/DIMachineLook.h"
#include "Lights/DILightProfiles.h"

#include "DeadIron.h"

#include "Components/SpotLightComponent.h"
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
			if (!bHeadGlass && !bRedGlass) continue;
			FGlass G;
			G.Part = C;
			G.Slot = C->GetMaterialIndex(Slots[i]);
			G.bRed = bRedGlass;
			if (bUpgradePart && bHeadGlass)
			{
				G.Upgrade = P.Key;
				for (const FDIUpgradeBeam& B : T->UpgradeBeams())
					if (B.Part == P.Key) G.bWork = B.bWork;
			}
			if (G.Slot != INDEX_NONE) Glass.Add(G);
		}
		// A beam from each headlamp: from the front of its glass, along her nose (local -Y), dipped.
		if ((P.Key == FName(TEXT("lampL")) || P.Key == FName(TEXT("lampR"))) && C->GetStaticMesh())
		{
			const FBox Local = C->GetStaticMesh()->GetBoundingBox();
			const FTransform Rel = C->GetRelativeTransform();
			const FBox InTruck = Local.TransformBy(Rel);
			const FVector At(InTruck.GetCenter().X, InTruck.Min.Y - 2.f, InTruck.GetCenter().Z);
			USpotLightComponent* L = NewObject<USpotLightComponent>(T, *FString::Printf(TEXT("Beam_%s"), *P.Key.ToString()));
			L->SetupAttachment(T->GetRootComponent());
			// (Q2) A real 1970s sealed-beam headlamp, dipped for British roads: its IES profile (Data/Lights/
			// photometry.json sealed_beam_dipped) has the cut-off and the kick-up to the kerb, so the light points
			// straight along her nose, turned only as the profile needs. Both lamps cast their shadows (MegaLights).
			L->SetRelativeLocationAndRotation(At, (FRotator(0.f, -90.f, 0.f).Quaternion() * DILightProfiles::Turn(HeadFixture())).Rotator());
			DILightProfiles::Apply(L, HeadFixture(), -1.0, true);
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
		L->SetupAttachment(T->GetRootComponent());
		// (Unreal yaw -90 is her nose, -Y; turning towards her right, +X, is more yaw.) (Q2) The lamp as a real
		// fitting by its cone (a pencil driving lamp, a fog lamp, a work flood), its lumens from upgrades.json,
		// casting its shadow; its reach is the data's.
		const FName Fixture = DILightProfiles::ForCone(B.Outer, B.bWork);
		L->SetRelativeLocationAndRotation(DITruckFrame::ToUnreal(Design - Com), (FRotator(-float(B.Dip), -90.f + float(B.Yaw), 0.f).Quaternion() * DILightProfiles::Turn(Fixture)).Rotator());
		DILightProfiles::Apply(L, Fixture, B.Lumens, true);
		L->SetAttenuationRadius(float(B.Reach * 100.0));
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
		Spots.Add(Sp);
	}
	UE_LOG(LogDeadIron, Log, TEXT("%s: %d lamp glasses, %d lamp beams (%d of them her upgrades')"), *T->GetName(), Glass.Num(), Spots.Num(), Ups);
	return true;
}

bool UDITruckLamps::UpgradeLit(FName Part, bool bWork, const FDITruckControls* C) const
{
	// (Rear work lamps answer her cab's work lamps switch; a truck whose cab has none runs them off her lamps switch.)
	return C && C->bMaster && (bWork && bWorkSwitch ? C->bWorkLights : C->bLights) && Working.Contains(Part);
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
	for (FGlass& G : Glass)
	{
		if (!G.Upgrade.IsNone()) SetGlow(G, UpgradeLit(G.Upgrade, G.bWork, C) ? HeadLitGlow : 0.f);
		else if (G.bRed) SetGlow(G, bBrake ? BrakeLitBright : (bTail ? TailLitDim : 0.f));
		else SetGlow(G, bHead && Works(G.Part.Get()) ? HeadLitGlow * Bright : 0.f);
	}
	for (const FSpot& S : Spots)
		if (USpotLightComponent* L = S.Light.Get())
		{
			const bool bLit = S.Upgrade.IsNone() ? bHead && Works(S.Lamp.Get()) : UpgradeLit(S.Upgrade, S.bWork, C);
			// (Low volts or a bad earth: a dimmer filament, as her glass.)
			if (S.Upgrade.IsNone() && bLit) DILightProfiles::SetLevel(L, S.Fixture, S.Lumens, Bright);
			const bool bOn = bLit && ADITruck::PartShown(S.Lamp.Get());
			if (L->IsVisible() != bOn) L->SetVisibility(bOn);
		}
}
