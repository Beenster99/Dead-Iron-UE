#include "Cloth/DICloth.h"

#include "ChaosClothAsset/ClothAsset.h"
#include "ChaosClothAsset/ClothComponent.h"
#include "ChaosClothAsset/CollectionClothFacade.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WindDirectionalSourceComponent.h"
#include "DeadIron.h"
#include "Engine/WindDirectionalSource.h"
#include "Engine/World.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace DIClothDetail
{
// The parts whose canvas is cloth.
const FName Parts[] = {FName(TEXT("upg_canvasTilt"))};
} // namespace DIClothDetail

bool DICloth::IsCloth(FName Id)
{
	for (const FName& P : DIClothDetail::Parts)
		if (P == Id) return true;
	return false;
}

FString DICloth::AssetPath(FName Id, const FString& Kind)
{
	const FString Name = FString::Printf(TEXT("CA_DI_%s_%s"), *Id.ToString(), *Kind.ToLower());
	return FString::Printf(TEXT("/Game/Authored/Cloth/%s.%s"), *Name, *Name);
}

UChaosClothComponent* DICloth::Fit(AActor* Truck, UStaticMeshComponent* Part, FName Id, const FString& Kind)
{
	if (!Truck || !Part || !IsCloth(Id)) return nullptr;
	const FString Path = AssetPath(Id, Kind);
	UChaosClothAsset* Asset = LoadObject<UChaosClothAsset>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Asset)
	{
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] cloth: %s isn't there (made in the editor: Docs/Authoring/cloth_canvas_tilt.py): %s's %s has no canvas"),
			   *Path, *Kind, *Id.ToString());
		return nullptr;
	}
	UChaosClothComponent* C = NewObject<UChaosClothComponent>(Truck, FName(*(Id.ToString() + TEXT("_cloth"))));
	C->SetupAttachment(Part);
	C->SetRelativeTransform(FTransform::Identity);
	C->SetAsset(Asset);
	// (No collision with the world: it is tied over the hoops and kept to them by its max distance.)
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCollideWithEnvironment(false);
	// (Her body's moves are big and quick on rough ground: only a real jump, a righting or a teleport, resets it.)
	C->SetTeleportDistanceThreshold(300.f);
	C->SetTeleportRotationThreshold(60.f);
	C->RegisterComponent();
	Truck->AddInstanceComponent(C);
	C->SetVisibility(Part->IsVisible());
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cloth: %s's %s is Chaos Cloth (%s)"), *Kind, *Id.ToString(), *Path);
	return C;
}

// ---- the wind ----

bool UDIClothWind::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE);
}

void UDIClothWind::Tick(float DeltaTime)
{
	Since += DeltaTime;
	if (Since < 0.5f) return;
	Since = 0.f;
	UWorld* W = GetWorld();
	if (!W || !W->HasBegunPlay()) return;
	static TWeakObjectPtr<UMaterialParameterCollection> Mpc;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		Mpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Weather/MPC_Weather.MPC_Weather"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	float Strength = 0.25f, X = 0.8f, Y = 0.6f;
	if (Mpc.IsValid())
		if (UMaterialParameterCollectionInstance* I = W->GetParameterCollectionInstance(Mpc.Get()))
		{
			I->GetScalarParameterValue(TEXT("Wind"), Strength);
			I->GetScalarParameterValue(TEXT("WindX"), X);
			I->GetScalarParameterValue(TEXT("WindY"), Y);
		}
	const FVector2D D = FVector2D(X, Y).GetSafeNormal();
	// (A still day is still; a gale is 12 m/s and gusting.)
	const float Ms = 12.f * FMath::Clamp(Strength, 0.f, 1.f);
	Wind = bHeld ? Held : FVector(D.X * Ms, D.Y * Ms, 0.f);
	if (!Source.IsValid())
	{
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		Source = W->SpawnActor<AWindDirectionalSource>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
		if (!Source.IsValid()) return;
	}
	UWindDirectionalSourceComponent* C = Source->GetComponent();
	if (!C) return;
	const double Speed = Wind.Size();
	if (Speed > 0.01) Source->SetActorRotation(Wind.Rotation());
	// (The scene's wind speed is in m/s; Chaos Cloth multiplies its direction by it: ClothSimulationContext.)
	C->SetSpeed(float(Speed));
	C->SetMinimumGustAmount(float(Speed) * 0.1f);
	C->SetMaximumGustAmount(float(Speed) * 0.4f);
}

// ---- editor hooks ----

bool UDIClothTools::Rebuild(UChaosClothAsset* Asset)
{
#if WITH_EDITOR
	if (!Asset) return false;
	Asset->GetDataflowInstance().UpdateOwnerAsset(true);
	Asset->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

TArray<FVector> UDIClothTools::SimPoints(UChaosClothAsset* Asset)
{
	TArray<FVector> Out;
	if (!Asset) return Out;
	const TArray<TSharedRef<const FManagedArrayCollection>>& All = Asset->GetClothCollections();
	if (All.IsEmpty()) return Out;
	UE::Chaos::ClothAsset::FCollectionClothConstFacade Cloth(All[0]);
	for (const FVector3f& P : Cloth.GetSimPosition3D()) Out.Add(FVector(P));
	return Out;
}
