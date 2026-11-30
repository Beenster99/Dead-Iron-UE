#include "Lights/DIWorkLightTest.h"

#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Game/DIKeys.h"
#include "Kit/DIKitComponent.h"
#include "Lights/DIWorkLight.h"
#include "Lights/DIWorkLightHands.h"
#include "Lights/DIWorkLightSubsystem.h"
#include "Lights/WorkLights.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"

namespace DIWorkLightTestDetail
{
const TCHAR* TestTag = TEXT("worklights");
// The whole check may take this long (s) before it gives up.
constexpr double MostSeconds = 240.0;
} // namespace DIWorkLightTestDetail
using namespace DIWorkLightTestDetail;

ADIWorkLightTest::ADIWorkLightTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADIWorkLightTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIWorkLightTest"))) return;
	for (TActorIterator<ADIWorkLightTest> It(World); It; ++It) return;
	World->SpawnActor<ADIWorkLightTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] work light check started on %s"), *UDIWorkLightSubsystem::MapOf(World));
}

ADICharacter* ADIWorkLightTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIWorkLightHands* ADIWorkLightTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIWorkLightHands>() : nullptr;
}

ADIWorkLight* ADIWorkLightTest::Light(FName Kind) const
{
	for (const TWeakObjectPtr<ADIWorkLight>& L : Lights)
		if (L.IsValid() && L->Kind() == Kind) return L.Get();
	return nullptr;
}

void ADIWorkLightTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADIWorkLightTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADIWorkLightTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIWorkLightTest::Next()
{
	Step++;
	StepAge = 0.0;
}

bool ADIWorkLightTest::Upright(const ADIWorkLight* L, FString& Why) const
{
	const FRotator R = L->GetActorRotation();
	if (FMath::Abs(R.Pitch) > 2.f || FMath::Abs(R.Roll) > 2.f)
	{
		Why = FString::Printf(TEXT("the %s leans (pitch %.1f, roll %.1f)"), *L->Label(), R.Pitch, R.Roll);
		return false;
	}
	// On the floor: a trace down from its middle finds the floor within 3 cm of its feet.
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightTestFloor), false, L);
	if (ADICharacter* P = Player()) Q.AddIgnoredActor(P);
	if (UDITruckSubsystem* T = UDITruckSubsystem::Get(this))
		for (ADITruck* Tr : T->All()) Q.AddIgnoredActor(Tr);
	const FVector At = L->GetActorLocation();
	if (!GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 30), At - FVector(0, 0, 100), ECC_WorldStatic, Q))
	{
		Why = FString::Printf(TEXT("no floor under the %s"), *L->Label());
		return false;
	}
	if (FMath::Abs(Hit.ImpactPoint.Z - At.Z) > 3.0)
	{
		Why = FString::Printf(TEXT("the %s is %.0f cm off the floor"), *L->Label(), At.Z - Hit.ImpactPoint.Z);
		return false;
	}
	return true;
}

void ADIWorkLightTest::HoldWork(bool bDown)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const FKey K = FDIKeys::Get(EDIKey::Work, 0);
	if (!PC || !K.IsValid() || bWorkHeld == bDown) return;
	bWorkHeld = bDown;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
}

void ADIWorkLightTest::StandPlayer(const FVector& At, float Yaw)
{
	ADICharacter* P = Player();
	if (!P) return;
	const float Half = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	P->SetActorLocationAndRotation(FVector(At.X, At.Y, At.Z + Half + 2.f), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = P->GetController()) C->SetControlRotation(FRotator(-10.f, Yaw, 0.f));
}

void ADIWorkLightTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	if (GetWorld()->GetTimeSeconds() > MostSeconds)
	{
		Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
		return;
	}
	UDIWorkLightSubsystem* S = UDIWorkLightSubsystem::Get(this);
	ADICharacter* P = Player();
	UDIWorkLightHands* H = Hands();
	switch (Step)
	{
	case 0:   // settle: the level, the player, the truck
		if (StepAge < 8.0 || !S || !P || !H) return;
		for (ADIWorkLight* L : S->Lights()) Lights.Add(L);
		Next();
		return;
	case 1:   // stood
	{
		if (Lights.Num() != 3) return Fail(TEXT("stood"), FString::Printf(TEXT("%d lights stood, not 3 (Data/Lights/placed.json for %s)"), Lights.Num(), *UDIWorkLightSubsystem::MapOf(GetWorld())));
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
		{
			ADIWorkLight* L = W.Get();
			if (!L->BodyMesh()->GetStaticMesh() || !L->HeadMesh()->GetStaticMesh() || !L->LensMesh()->GetStaticMesh())
				return Fail(TEXT("stood"), FString::Printf(TEXT("the %s has no meshes (run Tools/lights/ue_import_lights.py)"), *L->Label()));
			if (L->IsOn()) return Fail(TEXT("stood"), FString::Printf(TEXT("the %s starts on"), *L->Label()));
			FString Why;
			if (!Upright(L, Why)) return Fail(TEXT("stood"), Why);
		}
		if (!Light(TEXT("tripod")) || !Light(TEXT("trolley")) || !Light(TEXT("under"))) return Fail(TEXT("stood"), TEXT("not one of each kind"));
		Pass(TEXT("stood"));
		Next();
		return;
	}
	case 2:   // switch: on through the hands (stand near each first: the host checks)
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
		{
			StandPlayer(W->GetActorLocation() - W->GetActorForwardVector() * 150.f, W->GetActorRotation().Yaw);
			H->Switch(W.Get());
		}
		Next();
		return;
	case 3:
		if (StepAge < 0.5) return;
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
		{
			if (!W->IsOn() || !W->Lamp()->IsVisible()) return Fail(TEXT("switch"), FString::Printf(TEXT("the %s didn't come on"), *W->Label()));
			if (W->LensGlow() <= 0.f) return Fail(TEXT("switch"), FString::Printf(TEXT("the %s's lens doesn't glow (/Game/Lights/M_DIWorkLens?)"), *W->Label()));
			if (!W->Lamp()->CastShadows || W->Lamp()->AttenuationRadius > DeadIronLights::MostRadiusCm)
				return Fail(TEXT("switch"), FString::Printf(TEXT("the %s's lamp isn't set from lights.json"), *W->Label()));
			StandPlayer(W->GetActorLocation() - W->GetActorForwardVector() * 150.f, W->GetActorRotation().Yaw);
			H->Switch(W.Get());
		}
		Next();
		return;
	case 4:
		if (StepAge < 0.5) return;
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
			if (W->IsOn() || W->Lamp()->IsVisible() || W->LensGlow() > 0.f) return Fail(TEXT("switch"), FString::Printf(TEXT("the %s didn't go off"), *W->Label()));
		Pass(TEXT("switch"));
		Next();
		return;
	case 5:   // tilt
	{
		ADIWorkLight* T = Light(TEXT("tripod"));
		From.X = T->TiltDeg();
		H->Adjust(T, 1);
		Next();
		return;
	}
	case 6:
	{
		if (StepAge < 0.3) return;
		ADIWorkLight* T = Light(TEXT("tripod"));
		const DeadIronLights::Kind* K = T->Info();
		if (FMath::Abs(T->TiltDeg() - float(From.X + K->TiltStep)) > 0.01f) return Fail(TEXT("tilt"), FString::Printf(TEXT("one notch went from %.0f to %.0f degrees"), From.X, T->TiltDeg()));
		for (int32 i = 0; i < 6; i++) H->Adjust(T, 5);
		Next();
		return;
	}
	case 7:
	{
		if (StepAge < 0.3) return;
		ADIWorkLight* T = Light(TEXT("tripod"));
		if (FMath::Abs(T->TiltDeg() - float(T->Info()->TiltMax)) > 0.01f) return Fail(TEXT("tilt"), FString::Printf(TEXT("it went past its stop (%.0f degrees)"), T->TiltDeg()));
		H->Adjust(T, -100);
		Pass(TEXT("tilt"));
		Next();
		return;
	}
	case 8:   // push: behind the trolley, take hold, walk 3 m
	{
		ADIWorkLight* T = Light(TEXT("trolley"));
		StandPlayer(T->GetActorLocation() - T->GetActorForwardVector() * 110.f, T->GetActorRotation().Yaw);
		From = T->GetActorLocation();
		// Left mouse held while it's pushed (let go of the button and it stays: Docs/Gear.md).
		HoldWork(true);
		H->Push(T);
		Next();
		return;
	}
	case 9:
	{
		ADIWorkLight* T = Light(TEXT("trolley"));
		if (StepAge < 0.5) return;
		if (T->Pusher() != P) return Fail(TEXT("push"), TEXT("the player couldn't take hold of the trolley"));
		UDIKitComponent* K = UDIKitComponent::Of(P);
		if (K && K->HandsBusyWith() != ADIWorkLight::BusyName) return Fail(TEXT("push"), TEXT("the kit doesn't know their hands are on it"));
		// Walk back towards the open front for 3 s (away from the bench; the trolley turns to follow).
		P->AddMovementInput(FVector(0.f, -1.f, 0.f), 1.f);
		if (StepAge < 3.5) return;
		const float Moved = float(FVector::Dist2D(T->GetActorLocation(), From));
		FString Why;
		if (Moved < 150.f) return Fail(TEXT("push"), FString::Printf(TEXT("it came only %.0f cm"), Moved));
		if (!Upright(T, Why)) return Fail(TEXT("push"), Why);
		const float Gap = float(FVector::Dist2D(T->GetActorLocation(), P->GetActorLocation()));
		if (Gap > T->ReachCm() + 60.f) return Fail(TEXT("push"), FString::Printf(TEXT("it's %.0f cm from them, not in front"), Gap));
		HoldWork(false);
		Pass(FString::Printf(TEXT("push (came %.0f cm)"), Moved));
		Next();
		return;
	}
	case 10:
	{
		if (StepAge < 0.5) return;
		ADIWorkLight* T = Light(TEXT("trolley"));
		UDIKitComponent* K = UDIKitComponent::Of(P);
		if (T->Pusher()) return Fail(TEXT("push"), TEXT("it wasn't let go"));
		if (K && !K->HandsBusyWith().IsNone()) return Fail(TEXT("push"), TEXT("their hands are still busy after letting go"));
		Next();
		return;
	}
	case 11:   // under: a truck in the bay (the test keeps the start truck; else ordered)
	{
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
			for (ADITruck* T : Trucks->All())
				if (IsValid(T) && !T->IsTrailer()) Truck = T;
		if (!Truck.IsValid())
		{
			FString Why;
			Truck = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why);
			if (!Truck.IsValid()) return Fail(TEXT("under"), TEXT("no truck to go under: ") + Why);
		}
		Next();
		return;
	}
	case 12:
	{
		if (StepAge < 4.0) return;   // (she settles on her wheels)
		ADITruck* T = Truck.Get();
		ADIWorkLight* U = Light(TEXT("under"));
		const FBox B = T->CalculateComponentsBoundingBoxInLocalSpace(true);
		// Beside her (her right, else her left), facing her middle, the light between.
		const FVector Mid = T->GetActorTransform().TransformPosition(B.GetCenter());
		FVector Side = T->GetActorTransform().TransformVectorNoScale(FVector(1, 0, 0));
		Side.Z = 0;
		Side.Normalize();
		const float Half = float(B.GetExtent().X);
		FVector Stand = FVector::ZeroVector;
		for (int32 Try = 0; Try < 2; Try++)
		{
			const FVector Dir = Try == 0 ? Side : -Side;
			const FVector At = FVector(Mid.X, Mid.Y, U->GetActorLocation().Z) + Dir * (Half + 120.f);
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightTestRoom), false, P);
			Q.AddIgnoredActor(U);
			const bool bBlocked = GetWorld()->OverlapAnyTestByChannel(At + FVector(0, 0, 100), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, 90.f), Q);
			if (!bBlocked)
			{
				Stand = At;
				Side = Dir;
				break;
			}
		}
		if (Stand.IsZero()) return Fail(TEXT("under"), TEXT("no room beside the truck to stand"));
		const float Yaw = float((-Side).Rotation().Yaw);
		StandPlayer(Stand, Yaw);
		U->HostLay(Stand - Side * 70.f, Yaw);
		HoldWork(true);
		H->Push(U);
		Next();
		return;
	}
	case 13:
	{
		if (StepAge < 0.5) return;
		ADIWorkLight* U = Light(TEXT("under"));
		if (U->Pusher() != P) return Fail(TEXT("under"), TEXT("couldn't take hold of the under light"));
		H->Adjust(U, 5);
		H->Adjust(U, 5);
		H->Adjust(U, 5);
		Next();
		return;
	}
	case 14:
	{
		if (StepAge < 3.0) return;
		ADIWorkLight* U = Light(TEXT("under"));
		ADITruck* T = Truck.Get();
		const FBox B = T->CalculateComponentsBoundingBoxInLocalSpace(true);
		const FVector Local = T->GetActorTransform().InverseTransformPosition(U->GetActorLocation());
		if (U->ReachCm() < U->Info()->SlideMaxCm - 1.0) return Fail(TEXT("under"), FString::Printf(TEXT("it slid only to %.0f cm"), U->ReachCm()));
		if (FMath::Abs(Local.X - B.GetCenter().X) > B.GetExtent().X - 30.f || FMath::Abs(Local.Y - B.GetCenter().Y) > B.GetExtent().Y - 30.f)
			return Fail(TEXT("under"), FString::Printf(TEXT("it isn't under her (her frame %s, her box %s)"), *Local.ToCompactString(), *B.ToString()));
		FString Why;
		if (!Upright(U, Why)) return Fail(TEXT("under"), Why);
		HoldWork(false);
		H->Switch(U);
		Next();
		return;
	}
	case 15:
	{
		if (StepAge < 0.5) return;
		ADIWorkLight* U = Light(TEXT("under"));
		if (!U->IsOn() || !U->Lamp()->IsVisible()) return Fail(TEXT("under"), TEXT("it didn't come on under her"));
		Pass(FString::Printf(TEXT("under (%.0f cm in from her side)"), U->ReachCm()));
		// fps: the others on too, looking at her from the tripod's side.
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
			if (W.Get() != U)
			{
				StandPlayer(W->GetActorLocation() - W->GetActorForwardVector() * 150.f, W->GetActorRotation().Yaw);
				H->Switch(W.Get());
			}
		Next();
		return;
	}
	case 16:
	{
		// Measure with them all on for 6 s, after 2 s settling, looking at her.
		ADITruck* T = Truck.Get();
		if (StepAge < 0.2)
		{
			ADIWorkLight* Tri = Light(TEXT("tripod"));
			const FVector Eye = Tri->GetActorLocation() - Tri->GetActorForwardVector() * 150.f;
			StandPlayer(Eye, float((T->GetActorLocation() - Eye).Rotation().Yaw));
			FrameSum = FrameWorst = 0.0;
			Frames = 0;
			return;
		}
		if (StepAge < 2.0) return;
		FrameSum += DeltaSeconds;
		FrameWorst = FMath::Max(FrameWorst, double(DeltaSeconds));
		Frames++;
		if (StepAge < 8.0) return;
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
			if (!W->IsOn()) return Fail(TEXT("fps"), FString::Printf(TEXT("the %s isn't on"), *W->Label()));
		const double OnMs = 1000.0 * FrameSum / FMath::Max(1, Frames);
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] work lights fps: all on %.1f fps (%.2f ms, worst %.1f ms) over %d frames"), 1000.0 / OnMs, OnMs, FrameWorst * 1000.0, Frames);
		From.X = OnMs;
		From.Y = FrameWorst * 1000.0;
		// Then all off, the same.
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights) W->HostSwitch(false);
		FrameSum = FrameWorst = 0.0;
		Frames = 0;
		Next();
		return;
	}
	case 17:
	{
		if (StepAge < 2.0) return;
		FrameSum += DeltaSeconds;
		Frames++;
		if (StepAge < 8.0) return;
		OffMs = 1000.0 * FrameSum / FMath::Max(1, Frames);
		const double OnMs = From.X;
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] work lights fps: all off %.1f fps (%.2f ms); the lights cost %.2f ms"), 1000.0 / OffMs, OffMs, OnMs - OffMs);
		// 60 fps or better with them all on (a frame capped at 60 averages 16.7 ms: 17.2 allows its jitter).
		if (OnMs > 17.2) return Fail(TEXT("fps"), FString::Printf(TEXT("%.1f fps with all three on (%.2f ms; %.2f ms with them off)"), 1000.0 / OnMs, OnMs, OffMs));
		Pass(FString::Printf(TEXT("fps (%.1f fps all on, worst %.1f ms; they cost %.2f ms)"), 1000.0 / OnMs, From.Y, OnMs - OffMs));
		Quit();
		return;
	}
	default:
		return;
	}
}
