#include "Cloth/DIClothTest.h"

#include "Camera/CameraActor.h"
#include "ChaosClothAsset/ClothAsset.h"
#include "ChaosClothAsset/ClothComponent.h"
#include "ChaosClothAsset/ClothSimulationProxy.h"
#include "Cloth/DICloth.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

namespace DIClothTestDetail
{
const TCHAR* const TestTag = TEXT("cloth");
constexpr double TimeoutS = 150.0;
const FName Tilt(TEXT("upg_canvasTilt"));
constexpr float Keep = 12.f;   // cm: no cloth point further than this from the sheet (its max distance is 9)
} // namespace DIClothTestDetail
using namespace DIClothTestDetail;

bool ADIClothTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DIClothTest")); }

ADIClothTest::ADIClothTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ADIClothTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADIClothTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADIClothTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADIClothTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (UDIClothWind* W = GetWorld()->GetSubsystem<UDIClothWind>()) W->HoldWind(false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

bool ADIClothTest::Points(TArray<FVector>& Out) const
{
	Out.Reset();
	const UChaosClothComponent* C = Cloth.Get();
	if (!C) return false;
	// (The simulated points, as the component hands them to its renderer: in its frame, cm.)
	const UE::Chaos::ClothAsset::FClothSimulationProxy* Proxy = C->GetClothSimulationProxy();
	if (!Proxy) return false;
	const TMap<int32, FClothSimulData>& Data = Proxy->GetCurrentSimulationData_AnyThread();
	for (const TPair<int32, FClothSimulData>& D : Data)
	{
		const FTransform To = D.Value.Transform.GetRelativeTransform(C->GetComponentTransform());
		for (const FVector3f& P : D.Value.Positions) Out.Add(To.TransformPosition(FVector(P)));
	}
	return Out.Num() > 0;
}

float ADIClothTest::FurthestFromSheet(const TArray<FVector>& Now) const
{
	const UChaosClothComponent* C = Cloth.Get();
	UChaosClothAsset* A = C ? Cast<UChaosClothAsset>(C->GetAsset()) : nullptr;
	const TArray<FVector> Rest = UDIClothTools::SimPoints(A);
	if (Rest.Num() != Now.Num()) return 1e6f;
	float Far = 0.f;
	for (int32 i = 0; i < Now.Num(); i++) Far = FMath::Max(Far, float(FVector::Dist(Rest[i], Now[i])));
	return Far;
}

void ADIClothTest::LookAtTilt()
{
	ADITruck* T = Truck.Get();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const UChaosClothComponent* C = Cloth.Get();
	if (!T || !PC || !C) return;
	const FVector Mid = C->Bounds.Origin;
	// (Off her rear quarter, 5 m out and 2.5 m up: the tilt's side and back in view. Her nose is her -Y.)
	const FVector Eye = Mid + T->GetActorRightVector() * 450.0 + T->GetActorForwardVector() * 350.0 + FVector(0, 0, 120.0);
	if (ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(Eye, (Mid - Eye).Rotation())) PC->SetViewTarget(Cam);
}

void ADIClothTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > TimeoutS) return Fail(TEXT("time"), FString::Printf(TEXT("still on step %d after %.0f s"), Step, TimeoutS));
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	UDIClothWind* Wind = W ? W->GetSubsystem<UDIClothWind>() : nullptr;
	ADITruck* T = Truck.Get();
	switch (Step)
	{
	case 0:   // stand
	{
		if (!Me || !Trucks || !Wind || Me->IsA<ADITruck>() || StepAge < 3.0) return;
		Wind->HoldWind(true, FVector::ZeroVector);
		const FVector Fwd = Me->GetActorForwardVector().GetSafeNormal2D();
		Truck = Trucks->Spawn(TEXT("ranger"), Me->GetActorLocation() + Fwd * 900.0 + FVector(0, 0, 60.0), float(Fwd.Rotation().Yaw));
		if (!Truck.IsValid()) return Fail(TEXT("stand"), TEXT("no Ranger could be stood in front of the player"));
		Truck->ShowPart(Tilt, true);
		Next();
		return;
	}
	case 1:
	{
		if (StepAge < 1.0) return;
		if (!T) return Fail(TEXT("stand"), TEXT("the Ranger went away"));
		const UStaticMeshComponent* Part = T->PartMesh(Tilt);
		if (!Part) return Fail(TEXT("stand"), TEXT("the Ranger has no canvas tilt part"));
		UChaosClothComponent* C = nullptr;
		TArray<USceneComponent*> Kids;
		Part->GetChildrenComponents(false, Kids);
		for (USceneComponent* K : Kids)
			if (UChaosClothComponent* CC = Cast<UChaosClothComponent>(K)) C = CC;
		if (!C) return Fail(TEXT("stand"), FString::Printf(TEXT("her canvas tilt has no cloth (%s missing?)"), *DICloth::AssetPath(Tilt, TEXT("ranger"))));
		if (!C->GetAsset()) return Fail(TEXT("stand"), TEXT("her tilt's cloth has no asset"));
		if (!static_cast<const USceneComponent*>(C)->IsVisible()) return Fail(TEXT("stand"), TEXT("her tilt is shown but its cloth isn't"));
		if (!C->IsSimulationEnabled()) return Fail(TEXT("stand"), TEXT("her tilt's cloth isn't simulating"));
		Cloth = C;
		LookAtTilt();
		Pass(TEXT("stand"));
		Next();
		return;
	}
	case 2:   // calm
	{
		if (StepAge < 4.0) return;
		TArray<FVector> Now;
		if (!Points(Now)) return Fail(TEXT("calm"), TEXT("the cloth has no simulated points"));
		const float Far = FurthestFromSheet(Now);
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cloth test: %d points, calm, furthest %.1f cm from the sheet"), Now.Num(), Far);
		if (Far > Keep) return Fail(TEXT("calm"), FString::Printf(TEXT("a cloth point is %.0f cm from the sheet with no wind (it should hang within %.0f)"), Far, Keep));
		Calm = Now;
		// (Across her, from her right.)
		Wind->HoldWind(true, -T->GetActorForwardVector().GetSafeNormal2D() * 12.0);
		Pass(TEXT("calm"));
		Next();
		return;
	}
	case 3:   // wind
	{
		if (StepAge < 4.0) return;
		TArray<FVector> Now;
		if (!Points(Now) || Now.Num() != Calm.Num()) return Fail(TEXT("wind"), TEXT("the cloth's points changed"));
		double Moved = 0.0;
		int32 N = 0;
		for (int32 i = 0; i < Now.Num(); i++)
		{
			const double D = FVector::Dist(Now[i], Calm[i]);
			if (D > 0.05) { Moved += D; N++; }
		}
		const double Mean = N ? Moved / N : 0.0;
		const float Far = FurthestFromSheet(Now);
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cloth test: wind 12 m/s: %d points moved, %.1f cm on average; furthest %.1f cm from the sheet"), N, Mean, Far);
		if (Mean < 1.0) return Fail(TEXT("wind"), FString::Printf(TEXT("a 12 m/s wind moved the canvas %.1f cm on average"), Mean));
		if (Far > Keep) return Fail(TEXT("wind"), FString::Printf(TEXT("in the wind a cloth point is %.0f cm from the sheet"), Far));
		Wind->HoldWind(true, FVector::ZeroVector);
		Pass(TEXT("wind"));
		Next();
		return;
	}
	case 4:   // drive: shoved forward
	{
		UPrimitiveComponent* Body = T ? Cast<UPrimitiveComponent>(T->GetRootComponent()) : nullptr;
		if (!Body) return Fail(TEXT("drive"), TEXT("the Ranger has no body"));
		if (StepAge < 0.5)
		{
			if (Body->IsSimulatingPhysics()) Body->AddForce(-T->GetActorRightVector() * 1200.0, NAME_None, true);
			return;
		}
		if (StepAge < 2.5) return;
		TArray<FVector> Now;
		if (!Points(Now)) return Fail(TEXT("drive"), TEXT("the cloth has no simulated points"));
		const float Far = FurthestFromSheet(Now);
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cloth test: shoved, furthest %.1f cm from the sheet"), Far);
		if (Far > Keep) return Fail(TEXT("drive"), FString::Printf(TEXT("shoved, a cloth point is %.0f cm from the sheet: it didn't come along with her"), Far));
		Pass(TEXT("drive"));
		Quit();
		return;
	}
	default:
		return;
	}
}

void UDIClothTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!ADIClothTest::IsAsked() || InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADIClothTest>(ADIClothTest::StaticClass(), FTransform::Identity, P);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: cloth on %s"), *InWorld.GetMapName());
}

bool UDIClothTestSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
