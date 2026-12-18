#include "VehicleUpgrades/DICabMist.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixTypes.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Weather/DIWeather.h"

namespace DICabMistDetail
{
// How far from the camera her glass is still misted (cm): further off it can't be told.
constexpr double ShowWithin = 6000.0;
} // namespace DICabMistDetail
using namespace DICabMistDetail;

UDICabMistSubsystem* UDICabMistSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDICabMistSubsystem>() : nullptr;
}

TStatId UDICabMistSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDICabMistSubsystem, STATGROUP_Tickables); }

bool UDICabMistSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

void UDICabMistSubsystem::Tick(float DeltaTime)
{
	const UDITruckSubsystem* All = UDITruckSubsystem::Get(this);
	if (!All) return;
	for (auto It = Trucks.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	// The weather on her glass: rain or fog, and the cold of the night.
	const ADIWeather* Wx = ADIWeather::Get(this);
	double Damp = 0.0, Cold = 0.0;
	if (Wx)
	{
		const DeadIronSim::FWeatherNow Now = Wx->GetNow();
		Damp = FMath::Max(Wx->Rain01Here(), Now.Fog);   // ([L4] the rain here, from the weather field)
		Cold = 1.0 - double(Wx->GetDayLight());
	}
	const UWorld* W = GetWorld();
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	for (ADITruck* T : All->AllTrucks())
	{
		if (!IsValid(T) || !T->Sim() || T->IsTrailer()) continue;
		FMist& M = Trucks.FindOrAdd(T);
		DeadIronVehicleUpgrades::MistIn In;
		In.bOccupied = T->GetPlayerState() != nullptr;   // (replicated with whoever drives her)
		In.Damp = Damp;
		In.Cold = Cold;
		In.bDemister = T->ShownControls().bHeater && T->Sim()->Spec().Cooling.Heater > 0.0;
		const UDIFixComponent* F = T->FindComponentByClass<UDIFixComponent>();
		In.WaterTemp = F ? F->View().Temp : 12.0;
		M.Mist = float(DeadIronVehicleUpgrades::StepMist(M.Mist, In, Tuning, DeltaTime));
		M.Heat = float(DeadIronVehicleUpgrades::DemistHeat(In, Tuning));
		if (!PC || FVector::DistSquared(Eye, T->GetActorLocation()) < ShowWithin * ShowWithin) Show(T, M);
	}
}

void UDICabMistSubsystem::Show(ADITruck* T, FMist& M)
{
	// Her panes, looked for again when her parts change (a door or a cab put on or taken off).
	if (M.PartCount != T->PartMeshes().Num())
	{
		M.PartCount = T->PartMeshes().Num();
		M.Panes.Reset();
		M.Shown = -1.f;
		for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& P : T->PartMeshes())
		{
			UStaticMeshComponent* C = P.Value;
			if (!C || P.Key.ToString().StartsWith(TEXT("upg_"))) continue;
			const int32 Slot = C->GetMaterialIndex(FName(TEXT("glass")));
			if (Slot == INDEX_NONE) continue;
			FPane Pane;
			Pane.Part = C;
			Pane.Slot = Slot;
			M.Panes.Add(Pane);
		}
	}
	if (FMath::Abs(M.Mist - M.Shown) < 0.01f) return;
	M.Shown = M.Mist;
	for (FPane& P : M.Panes)
	{
		UStaticMeshComponent* C = P.Part.Get();
		if (!C) continue;
		UMaterialInstanceDynamic* Mid = P.Look.Get();
		// (Made the first time she mists, from the pane's own instance, keeping its see-through and dust.)
		if (!Mid || C->GetMaterial(P.Slot) != Mid)
		{
			if (M.Mist <= 0.f) continue;
			UMaterialInterface* Was = C->GetMaterial(P.Slot);
			if (!Was) continue;
			// (Its clean look read once: another look made over it later, an oil MID, may carry this mist's own.)
			if (!P.bRead)
			{
				float V = 0.f;
				if (Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Opacity")), V)) P.Opacity = V;
				if (Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Dust")), V)) P.Dust = V;
				P.bRead = true;
				// (Not a window: glass the build script draws at its cap, a fuel tank's gauze or a filter's bowl,
				// is already more solid than mist makes a pane. Left as it is; 0.9.0's cab kit test read 0.25 off it.)
				P.bWindow = P.Opacity < float(Tuning.PaneMost);
			}
			if (!P.bWindow) continue;
			Mid = C->CreateDynamicMaterialInstance(P.Slot);
			P.Look = Mid;
			if (!Mid) continue;
		}
		// (Sim/VehicleUpgrades/CabMist MistedPane: a little cloudier, never so opaque the sky's reflection whites it out.)
		DeadIronVehicleUpgrades::PaneLook Clean;
		Clean.Opacity = P.Opacity;
		Clean.Dust = P.Dust;
		const DeadIronVehicleUpgrades::PaneLook Now = DeadIronVehicleUpgrades::MistedPane(Clean, M.Mist, Tuning);
		P.Shown = float(Now.Opacity);
		Mid->SetScalarParameterValue(TEXT("Opacity"), P.Shown);
		Mid->SetScalarParameterValue(TEXT("Dust"), float(Now.Dust));
	}
}

float UDICabMistSubsystem::MistOf(const ADITruck* T) const
{
	const FMist* M = Trucks.Find(const_cast<ADITruck*>(T));
	return M ? M->Mist : -1.f;
}

float UDICabMistSubsystem::PaneOpacityOf(const ADITruck* T) const
{
	const FMist* M = Trucks.Find(const_cast<ADITruck*>(T));
	if (!M) return -1.f;
	float Most = 0.f;
	for (const FPane& P : M->Panes)
		if (P.bWindow) Most = FMath::Max(Most, P.Shown);
	return Most;
}

float UDICabMistSubsystem::DemistOf(const ADITruck* T) const
{
	const FMist* M = Trucks.Find(const_cast<ADITruck*>(T));
	return M ? M->Heat : -1.f;
}
