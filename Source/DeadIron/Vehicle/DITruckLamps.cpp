#include "Vehicle/DITruckLamps.h"

#include "DeadIron.h"

#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Trailer/DITrailerComponent.h"
#include "Vehicle/DITruck.h"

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
			const bool bHeadGlass = S.StartsWith(TEXT("lamp_lens")) && IsHeadPart(P.Key);
			const bool bRedGlass = S.StartsWith(TEXT("lamp_red")) && P.Key != FName(TEXT("fixtures"));   // (the dashboard's warning lamps are the gauges')
			if (!bHeadGlass && !bRedGlass) continue;
			FGlass G;
			G.Part = C;
			G.Slot = C->GetMaterialIndex(Slots[i]);
			G.bRed = bRedGlass;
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
			L->SetRelativeLocationAndRotation(At, FRotator(-BeamDip, -90.f, 0.f));
			L->SetIntensityUnits(ELightUnits::Lumens);
			L->SetIntensity(BeamLumens);
			L->SetAttenuationRadius(BeamReachCm);
			L->SetInnerConeAngle(BeamInner);
			L->SetOuterConeAngle(BeamOuter);
			L->SetLightColor(FLinearColor(1.f, 0.94f, 0.81f));   // (Dead Iron's 0xfff0cf)
			// (One shadow a truck: the left lamp's. Two cost twice for little more.)
			L->SetCastShadows(P.Key == FName(TEXT("lampL")));
			L->SetVolumetricScatteringIntensity(0.4f);
			L->SetVisibility(false);
			L->RegisterComponent();
			Lights.Add(L);
			Spots.Add({C, L});
		}
	}
	UE_LOG(LogDeadIron, Log, TEXT("%s: %d lamp glasses, %d headlamp beams"), *T->GetName(), Glass.Num(), Spots.Num());
	return true;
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
		if (!G.bRed && G.Look.IsValid() && G.Part.IsValid() && ADITruck::PartShown(G.Part.Get())) Best = FMath::Max(Best, G.Shown);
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
	const bool bPower = C && C->bMaster;
	bHead = bPower && C->bLights;
	bBrake = bPower && C->Brake > 0.05f;
	bTail = bHead;
	for (FGlass& G : Glass)
		SetGlow(G, G.bRed ? (bBrake ? BrakeLitBright : (bTail ? TailLitDim : 0.f)) : (bHead ? HeadLitGlow : 0.f));
	for (const FSpot& S : Spots)
		if (USpotLightComponent* L = S.Light.Get())
		{
			const bool bOn = bHead && ADITruck::PartShown(S.Lamp.Get());
			if (L->IsVisible() != bOn) L->SetVisibility(bOn);
		}
}
