#include "Lights/DIWorkLightTest.h"

#include "HAL/IConsoleManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Game/DIKeys.h"
#include "Cargo/DICargoComponent.h"
#include "Physics/DIRope.h"
#include "Gear/DIGearState.h"
#include "Gear/DIGearSubsystem.h"
#include "Gear/DICarryHands.h"
#include "Gear/DILoadSpace.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Engine/PostProcessVolume.h"
#include "Game/DISettings.h"
#include "Lights/DIGlare.h"
#include "Lights/DIWorkPower.h"
#include "Lights/Power.h"
#include "Upgrades/DIUpgradeSubsystem.h"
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
constexpr double MostSeconds = 300.0;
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
	Sub = 0;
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
		// (What is under it, further down, and where it is: for the log.)
		const bool bDeep = GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 30), At - FVector(0, 0, 600), ECC_WorldStatic, Q);
		Why = FString::Printf(TEXT("no floor under the %s at %s (%s)"), *L->Label(), *At.ToCompactString(),
			bDeep ? *FString::Printf(TEXT("%s's %s %.0f cm down"), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), At.Z - Hit.ImpactPoint.Z) : TEXT("nothing within 6 m"));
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

void ADIWorkLightTest::AimAt(const FVector& At)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	PC->SetControlRotation((At - Eye).Rotation());
}

FVector ADIWorkLightTest::HeadOf(const ADIWorkLight* L)
{
	if (L->HeadMesh() && L->HeadMesh()->GetStaticMesh()) return L->HeadMesh()->Bounds.Origin;
	return L->Lamp() ? L->Lamp()->GetComponentLocation() : L->GetActorLocation();
}

FVector ADIWorkLightTest::StandOf(const ADIWorkLight* L)
{
	// Low on its body, well under the head.
	if (L->BodyMesh() && L->BodyMesh()->GetStaticMesh())
		return L->BodyMesh()->Bounds.Origin - FVector(0.f, 0.f, L->BodyMesh()->Bounds.BoxExtent.Z * 0.4f);
	return L->GetActorLocation() + FVector(0.f, 0.f, 30.f);
}

void ADIWorkLightTest::StandPlayer(const FVector& At, float Yaw)
{
	ADICharacter* P = Player();
	if (!P) return;
	const float Half = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	P->SetActorLocationAndRotation(FVector(At.X, At.Y, At.Z + Half + 2.f), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = P->GetController()) C->SetControlRotation(FRotator(-10.f, Yaw, 0.f));
}

// A truck's body's box in her own frame: her colliding parts within 15 m of her, never an instanced mesh (0.11.0's
// ExhaustPuffs sit at the world's origin with their instances in world space: her whole box reached 2.8 km off).
static FBox HerBox(const ADITruck* T)
{
	const FTransform ToHer = T->GetActorTransform().Inverse();
	FBox Out(ForceInit);
	TInlineComponentArray<UPrimitiveComponent*> Parts(T);
	for (const UPrimitiveComponent* C : Parts)
	{
		if (!C || !C->IsRegistered() || !C->IsCollisionEnabled() || C->IsA<UInstancedStaticMeshComponent>()) continue;
		if (FVector::Dist(C->Bounds.Origin, T->GetActorLocation()) > 1500.0) continue;
		Out += C->CalcBounds(C->GetComponentTransform() * ToHer).GetBox();
	}
	return Out.IsValid ? Out : FBox(FVector(-200, -90, 0), FVector(200, 90, 200));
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
		if (Lights.Num() != 2) return Fail(TEXT("stood"), FString::Printf(TEXT("%d lights stood, not 2 (Data/Lights/placed.json for %s)"), Lights.Num(), *UDIWorkLightSubsystem::MapOf(GetWorld())));
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
		{
			ADIWorkLight* L = W.Get();
			if (!L->BodyMesh()->GetStaticMesh() || !L->HeadMesh()->GetStaticMesh() || !L->LensMesh()->GetStaticMesh())
				return Fail(TEXT("stood"), FString::Printf(TEXT("the %s has no meshes (run Tools/lights/ue_import_lights.py)"), *L->Label()));
			if (L->IsOn()) return Fail(TEXT("stood"), FString::Printf(TEXT("the %s starts on"), *L->Label()));
			FString Why;
			if (!Upright(L, Why)) return Fail(TEXT("stood"), Why);
		}
		if (!Light(TEXT("tripod")) || !Light(TEXT("under"))) return Fail(TEXT("stood"), TEXT("not one of each kind"));
		{
			// The tall tripod's own pieces: its mast, its second lamp, and its plug kept on the mast, off the floor.
			const ADIWorkLight* Tp = Light(TEXT("tripod"));
			if (!Tp->MastMesh() || !Tp->MastMesh()->GetStaticMesh()) return Fail(TEXT("stood"), TEXT("the tripod has no mast mesh (run Tools/lights/ue_import_lights.py)"));
			FVector PlugAt;
			FRotator PlugRot;
			Tp->PlugPlace(PlugAt, PlugRot);
			if (PlugAt.Z < Tp->GetActorLocation().Z + 50.0) return Fail(TEXT("stood"), FString::Printf(TEXT("the tripod's plug is %.0f cm up, not on its mast"), PlugAt.Z - Tp->GetActorLocation().Z));
			if (Tp->LeadOut().Z < Tp->GetActorLocation().Z + 50.0) return Fail(TEXT("stood"), TEXT("the tripod's lead leaves it by the floor"));
		}
		// On the shed's own floor, not on anything over it (0.5.2: ordered lights stood in the air).
		ADIWorkPower* Pw = ADIWorkPower::Find(this);
		double Floor = 0.0;
		if (!Pw || !Pw->ShedFloor(Floor)) return Fail(TEXT("floor"), TEXT("the shed's floor wasn't found (placed.json \"floorAt\")"));
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
		{
			const double Up = W->GetActorLocation().Z - Floor;
			if (FMath::Abs(Up) > 5.0) return Fail(TEXT("floor"), FString::Printf(TEXT("the %s stands %.0f cm over the shed's floor"), *W->Label(), Up));
			if (!Pw->InShed(W->GetActorLocation() + FVector(0, 0, 10))) return Fail(TEXT("floor"), FString::Printf(TEXT("the %s isn't in the shed"), *W->Label()));
			if (W->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled) || W->HasPower())
				return Fail(TEXT("plug"), FString::Printf(TEXT("the %s starts plugged in"), *W->Label()));
		}
		Pass(TEXT("floor (every light on the shed's floor, in the shed)"));
		if (Pw->NumSockets() < 2) return Fail(TEXT("plug"), FString::Printf(TEXT("%d wall sockets in the shed (placed.json \"sockets\", /Game/Lights/SM_DIWallSocket)"), Pw->NumSockets()));
		for (int32 Si = 0; Si < Pw->NumSockets(); ++Si)
			if (!Pw->SocketMesh(Si) || !Pw->SocketMesh(Si)->GetStaticMesh()) return Fail(TEXT("plug"), TEXT("a wall socket has no mesh (run Tools/lights/ue_import_lights.py)"));
		// (0.13.0) The torch in the left hand, the right free: a tool taken with it, both held; put away, gone.
		if (UDIKitComponent* TK = UDIKitComponent::Of(P))
		{
			TK->HostSetTool(UDIKitComponent::TorchKind);
			if (!TK->TorchInLeft() || !TK->InHand().IsNone())
				return Fail(TEXT("torch"), TEXT("the torch taken doesn't go in the left hand, the right hand left free"));
			if (!TK->LeftHandMesh() || !TK->LeftHandMesh()->IsVisible()) return Fail(TEXT("torch"), TEXT("the torch in the left hand isn't drawn"));
			TK->HostSetTool(TEXT("multimeter"));
			if (!TK->TorchInLeft() || TK->InHand() != FName(TEXT("multimeter")))
				return Fail(TEXT("torch"), TEXT("a tool taken in the right hand doesn't keep the torch in the left"));
			TK->HostSetTool(NAME_None);
			TK->HostSetTorch(false);
			if (TK->TorchInLeft() || TK->LeftHandMesh()->IsVisible()) return Fail(TEXT("torch"), TEXT("the torch put away is still in the left hand"));
			Pass(TEXT("torch (in the left hand, on; a tool in the right with it; put away)"));
		}
		Pass(TEXT("stood"));
		Next();
		return;
	}
	case 2:   // no power, no switching (the person, 2026-11-30): the plugs coiled, a switch does nothing
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
		{
			StandPlayer(W->GetActorLocation() - W->GetActorForwardVector() * 150.f, W->GetActorRotation().Yaw);
			H->Switch(W.Get());
		}
		Next();
		return;
	case 3:
	{
		if (StepAge < 0.5) return;
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
			if (W->IsOn() || W->Lamp()->IsVisible() || W->LensGlow() > 0.f) return Fail(TEXT("no power"), FString::Printf(TEXT("the %s switched on with no power"), *W->Label()));
		if (Light(TEXT("tripod"))->HostSwitch(true)) return Fail(TEXT("no power"), TEXT("the host switched it with no power"));
		Pass(TEXT("no power (unplugged, they don't switch)"));
		Next();
		return;
	}
	case 4:   // plug: the tripod's plug taken by a click on it, where it lies by its foot
	{
		ADIWorkLight* Tr = Light(TEXT("tripod"));
		FVector At;
		FRotator Rot;
		Tr->PlugPlace(At, Rot);
		if (StepAge == DeltaSeconds)
		{
			FVector Away = At - Tr->GetActorLocation();
			Away.Z = 0.f;
			Away = Away.GetSafeNormal();
			if (Away.IsNearlyZero()) Away = -Tr->GetActorForwardVector();
			const FVector Stand = At + Away * 110.f;
			StandPlayer(FVector(Stand.X, Stand.Y, Tr->GetActorLocation().Z), float((-Away).Rotation().Yaw));
			return;
		}
		if (StepAge < 0.3) return;
		AimAt(At);
		HoldWork(true);
		Next();
		return;
	}
	case 5:
	{
		if (StepAge > 0.2) HoldWork(false);
		if (StepAge < 0.5) return;
		ADIWorkLight* Tr = Light(TEXT("tripod"));
		if (Tr->PlugHolder() != P || Tr->PlugAt() != uint8(DeadIronLights::EPlugAt::Hand))
			return Fail(TEXT("plug"), Tr->Pusher() ? TEXT("a click on the plug took hold of the light instead") : TEXT("a click on the tripod's plug didn't take it in hand"));
		UDIKitComponent* K = UDIKitComponent::Of(P);
		if (K && K->HandsBusyWith() != ADIWorkLight::PlugBusyName) return Fail(TEXT("plug"), TEXT("the kit doesn't know their hand holds a plug"));
		if (!Tr->LeadCable() || !Tr->LeadCable()->IsVisible()) return Fail(TEXT("plug"), TEXT("no lead drawn to the plug in hand"));
		// To the nearest wall socket, standing in front of it.
		ADIWorkPower* Pw = ADIWorkPower::Find(this);
		SocketIx = -1;
		float Best = TNumericLimits<float>::Max();
		for (int32 Si = 0; Si < Pw->NumSockets(); ++Si)
		{
			FVector At;
			FRotator Rot;
			if (!Pw->SocketOutlet(Si, 0, At, Rot)) continue;
			const float D = FVector::Dist(At, Tr->LeadOut());
			if (D < Best) { Best = D; SocketIx = Si; }
		}
		if (SocketIx < 0) return Fail(TEXT("plug"), TEXT("no wall socket to plug into"));
		FVector At;
		FRotator Rot;
		Pw->SocketOutlet(SocketIx, 0, At, Rot);
		From = At;
		const FVector Face = -Rot.Vector().GetSafeNormal2D();
		const FVector Stand = At + Face * 90.f;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightTestSocket), false, P);
		const float Ground = GetWorld()->LineTraceSingleByChannel(Hit, Stand, Stand - FVector(0, 0, 300), ECC_WorldStatic, Q) ? float(Hit.ImpactPoint.Z) : float(Tr->GetActorLocation().Z);
		StandPlayer(FVector(Stand.X, Stand.Y, Ground), float((-Face).Rotation().Yaw));
		Next();
		return;
	}
	case 6:   // ... and into the socket by a click on it
		if (StepAge < 0.3) return;
		AimAt(From);
		HoldWork(true);
		Next();
		return;
	case 7:
	{
		if (StepAge > 0.2) HoldWork(false);
		if (StepAge < 1.0) return;   // (a power step or more)
		ADIWorkLight* Tr = Light(TEXT("tripod"));
		if (Tr->PlugAt() != uint8(DeadIronLights::EPlugAt::Wall) || Tr->PlugSocket() != SocketIx)
			return Fail(TEXT("plug"), FString::Printf(TEXT("a click on the wall socket didn't plug it in (its plug is at %d, socket %d)"), int32(Tr->PlugAt()), Tr->PlugSocket()));
		if (!Tr->HasPower()) return Fail(TEXT("plug"), TEXT("plugged into the wall, it has no power"));
		if (UDIKitComponent* K = UDIKitComponent::Of(P))
			if (!K->HandsBusyWith().IsNone()) return Fail(TEXT("plug"), TEXT("their hand is still busy once it's plugged in"));
		FVector At;
		FRotator Rot;
		Tr->PlugPlace(At, Rot);
		if (FVector::Dist(At, From) > 12.f) return Fail(TEXT("plug"), FString::Printf(TEXT("the plug is drawn %.0f cm from the socket"), FVector::Dist(At, From)));
		Pass(TEXT("plug (taken by a click on it, into a wall socket by a click there: power)"));
		// The other two into the nearest sockets with a free outlet (the hands' calls, as the clicks make them).
		ADIWorkPower* Pw = ADIWorkPower::Find(this);
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
		{
			ADIWorkLight* L = W.Get();
			if (L == Tr) continue;
			FVector PlugAt;
			L->PlugPlace(PlugAt, Rot);
			StandPlayer(PlugAt - L->GetActorForwardVector() * 80.f, L->GetActorRotation().Yaw);
			H->ServerTakePlug(L);
			if (L->PlugHolder() != P) return Fail(TEXT("plug"), FString::Printf(TEXT("couldn't take the %s's plug"), *L->Label()));
			TArray<TPair<float, int32>> Near;
			for (int32 Si = 0; Si < Pw->NumSockets(); ++Si)
				if (Pw->SocketOutlet(Si, 0, At, Rot)) Near.Add({ float(FVector::Dist(At, L->LeadOut())), Si });
			Near.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
			for (const TPair<float, int32>& N : Near)
			{
				Pw->SocketOutlet(N.Value, 0, At, Rot);
				StandPlayer(FVector(At.X, At.Y, L->GetActorLocation().Z) - Rot.Vector().GetSafeNormal2D() * 90.f, Rot.Yaw);
				H->ServerPlug(L, N.Value, nullptr);
				if (L->PlugAt() == uint8(DeadIronLights::EPlugAt::Wall)) break;
			}
			if (L->PlugAt() != uint8(DeadIronLights::EPlugAt::Wall)) return Fail(TEXT("plug"), FString::Printf(TEXT("the %s's plug went into no wall socket"), *L->Label()));
		}
		Next();
		return;
	}
	case 8:
		if (StepAge < 1.0) return;
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
			if (!W->HasPower()) return Fail(TEXT("plug"), FString::Printf(TEXT("the %s, plugged into the wall, has no power"), *W->Label()));
		Pass(TEXT("plug (both in the shed's wall sockets)"));
		Next();
		return;
	case 9:   // switch: on through the hands (stand near each first: the host checks); the tripod with a real
			  // click on its lamp head (the person's pick, 2026-11-30: the head switches, the stand takes)
	{
		ADIWorkLight* Tr = Light(TEXT("tripod"));
		if (StepAge == DeltaSeconds)
		{
			for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
				if (W.Get() != Tr)
				{
					StandPlayer(W->GetActorLocation() - W->GetActorForwardVector() * 150.f, W->GetActorRotation().Yaw);
					H->Switch(W.Get());
				}
			StandPlayer(Tr->GetActorLocation() - Tr->GetActorForwardVector() * 150.f, Tr->GetActorRotation().Yaw);
			return;
		}
		if (StepAge < 0.3) return;
		// (The person, 0.11.0: the red switch switches it, not the lamps.)
		AimAt(Tr->SwitchAt());
		FVector Eye;
		FRotator Rot;
		GetWorld()->GetFirstPlayerController()->GetPlayerViewPoint(Eye, Rot);
		if (UDIWorkLightHands::ZoneOf(Tr, Eye, (Tr->SwitchAt() - Eye).GetSafeNormal(), float(FVector::Dist(Eye, Tr->SwitchAt()))) != DeadIronLights::EZone::Switch)
			return Fail(TEXT("click"), TEXT("looking straight at the tripod's red switch doesn't count as on it"));
		if (UDIWorkLightHands::ZoneOf(Tr, Eye, (HeadOf(Tr) - Eye).GetSafeNormal(), float(FVector::Dist(Eye, HeadOf(Tr)))) != DeadIronLights::EZone::Lamps)
			return Fail(TEXT("click"), TEXT("looking straight at the tripod's lamps doesn't count as on them"));
		HoldWork(true);
		Next();
		return;
	}
	case 10:
		if (StepAge > 0.2) HoldWork(false);
		if (StepAge < 0.5) return;
		if (Light(TEXT("tripod"))->Pusher()) return Fail(TEXT("click"), TEXT("a click on the tripod's red switch took hold of it instead of switching it"));
		// (0.13.0) Glare on every bright light: the level's post-process volume draws our kernel's bloom (Lights/DIGlare).
		if (FDISettings::Get().bLightGlare && FDISettings::Get().Bloom >= 0.005f)
		{
			if (!DIGlare::KernelReady()) return Fail(TEXT("glare"), TEXT("no glare kernel (/Game/Lights/Glare/T_DIGlareKernel: builder 'glare')"));
			bool bFft = false;
			for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It)
				if (It->bUnbound && It->Settings.bOverride_BloomMethod && It->Settings.BloomMethod == EBloomMethod::BM_FFT && It->Settings.BloomConvolutionTexture) bFft = true;
			if (!bFft) return Fail(TEXT("glare"), TEXT("the level's post-process volume doesn't draw the glare (convolution bloom with the kernel)"));
		}
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
		{
			if (!W->IsOn() || !W->Lamp()->IsVisible()) return Fail(W->Label() == Light(TEXT("tripod"))->Label() ? TEXT("click") : TEXT("switch"), FString::Printf(TEXT("the %s didn't come on"), *W->Label()));
			if (W->Info()->LampCount() > 1 && (!W->Lamp2() || !W->Lamp2()->IsVisible() || FVector::Dist(W->Lamp()->GetComponentLocation(), W->Lamp2()->GetComponentLocation()) < 20.0))
				return Fail(TEXT("switch"), FString::Printf(TEXT("the %s's second lamp doesn't shine from its own panel"), *W->Label()));
			if (W->LensGlow() <= 0.f) return Fail(TEXT("switch"), FString::Printf(TEXT("the %s's lens doesn't glow (/Game/Lights/M_DIWorkLens?)"), *W->Label()));
			// (0.13.0) Its lens in nits, far over the scene, so the glare's star and streak show round it.
			if (W->LensGlow() < 5000.f) return Fail(TEXT("glare"), FString::Printf(TEXT("the %s's lens glows %.0f, not in nits (at least 5,000)"), *W->Label(), W->LensGlow()));
			// (Q2) With volumetric fog on, the beam in the air is the lamp's own light in the fog; else the drawn cone.
			static IConsoleVariable* FogCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog"));
			const bool bFogBeam = FogCVar && FogCVar->GetInt() > 0 && W->Lamp()->VolumetricScatteringIntensity > 0.f;
			if (!bFogBeam && (!W->BeamMesh() || !W->BeamMesh()->IsVisible() || !W->BeamMesh()->GetStaticMesh() || !W->BeamMesh()->GetMaterial(0) || !W->BeamMesh()->GetMaterial(0)->GetBaseMaterial() || !W->BeamMesh()->GetMaterial(0)->GetBaseMaterial()->GetName().Contains(TEXT("DIWorkBeam"))))
				return Fail(TEXT("switch"), FString::Printf(TEXT("the %s shows no beam in the air (/Game/Lights/M_DIWorkBeam?)"), *W->Label()));
			if (!W->Lamp()->CastShadows || W->Lamp()->AttenuationRadius > DeadIronLights::MostRadiusCm)
				return Fail(TEXT("switch"), FString::Printf(TEXT("the %s's lamp isn't set from lights.json"), *W->Label()));
			StandPlayer(W->GetActorLocation() - W->GetActorForwardVector() * 150.f, W->GetActorRotation().Yaw);
			H->Switch(W.Get());
		}
		Next();
		return;
	case 11:
		if (StepAge < 0.5) return;
		for (const TWeakObjectPtr<ADIWorkLight>& W : Lights)
			if (W->IsOn() || W->Lamp()->IsVisible() || W->LensGlow() > 0.f || W->BeamMesh()->IsVisible()) return Fail(TEXT("switch"), FString::Printf(TEXT("the %s didn't go off"), *W->Label()));
		Pass(TEXT("click (on the red switch: switched, not taken)"));
		Pass(TEXT("switch"));
		Next();
		return;
	case 12:   // tilt: the lamps turned and tilted as the mouse would (left mouse held on them)
	{
		ADIWorkLight* T = Light(TEXT("tripod"));
		StandPlayer(T->GetActorLocation() - T->GetActorForwardVector() * 150.f, T->GetActorRotation().Yaw);
		From.X = T->TiltDeg();
		From.Y = T->PanDeg();
		H->ServerAim(T, 100.f, 50.f);
		Next();
		return;
	}
	case 13:
	{
		if (StepAge < 0.3) return;
		ADIWorkLight* T = Light(TEXT("tripod"));
		const DeadIronLights::Kind* K = T->Info();
		if (FMath::Abs(T->PanDeg() - float(From.Y + 100.0 * K->AimDegPerCount)) > 0.01f || FMath::Abs(T->TiltDeg() - float(From.X + 50.0 * K->AimDegPerCount)) > 0.01f)
			return Fail(TEXT("tilt"), FString::Printf(TEXT("the mouse moved 100 right and 50 up took the lamps from pan %.0f tilt %.0f to pan %.0f tilt %.0f"), From.Y, From.X, T->PanDeg(), T->TiltDeg()));
		for (int32 i = 0; i < 6; i++) H->ServerAim(T, 400.f, 400.f);
		Next();
		return;
	}
	case 14:
	{
		if (StepAge < 0.3) return;
		ADIWorkLight* T = Light(TEXT("tripod"));
		if (Sub == 0)
		{
			if (FMath::Abs(T->TiltDeg() - float(T->Info()->TiltMax)) > 0.01f || FMath::Abs(T->PanDeg() - float(T->Info()->PanMax)) > 0.01f)
				return Fail(TEXT("tilt"), FString::Printf(TEXT("the lamps went past their stops (pan %.0f, tilt %.0f degrees)"), T->PanDeg(), T->TiltDeg()));
			Pass(TEXT("tilt"));
			// The wheel on the column: five notches up the mast.
			From.Z = T->Lamp()->GetComponentLocation().Z;
			H->ServerMast(T, 5);
			Sub = 1;
			StepAge = 0.0;
			return;
		}
		const float Rose = float(T->Lamp()->GetComponentLocation().Z - From.Z);
		const float Want = float(5.0 * T->Info()->MastStepCm);
		if (FMath::Abs(T->MastCm() - Want) > 0.01f || FMath::Abs(Rose - Want) > 1.f)
			return Fail(TEXT("mast"), FString::Printf(TEXT("five notches on the column: the mast at %.0f cm, the lamps %.0f cm higher (wanted %.0f)"), T->MastCm(), Rose, Want));
		// (Back as it was made, for the steps after.)
		T->HostSetMast(0.f, 0.f);
		T->HostSetTilt(float(T->Info()->TiltStart));
		Pass(TEXT("mast"));
		Next();
		return;
	}
	case 15:   // push: behind the tripod, one click on its stand takes hold, walk 3 m; the next click lets go
	{
		ADIWorkLight* T = Light(TEXT("tripod"));
		if (StepAge < 0.3)
		{
			StandPlayer(T->GetActorLocation() - T->GetActorForwardVector() * 110.f, T->GetActorRotation().Yaw);
			From = T->GetActorLocation();
			return;
		}
		AimAt(StandOf(T));
		HoldWork(true);
		Next();
		return;
	}
	case 16:
	{
		ADIWorkLight* T = Light(TEXT("tripod"));
		if (StepAge > 0.2) HoldWork(false);
		if (StepAge < 0.5) return;
		if (T->Pusher() != P) return Fail(TEXT("push"), T->IsOn() ? TEXT("a click on the tripod's stand switched it on instead of taking hold") : TEXT("one click on the tripod's stand didn't take hold of it"));
		if (StepAge < 0.6) Pass(TEXT("click (on the stand: taken, and still held with the button up)"));
		UDIKitComponent* K = UDIKitComponent::Of(P);
		if (K && K->HandsBusyWith() != ADIWorkLight::BusyName) return Fail(TEXT("push"), TEXT("the kit doesn't know their hands are on it"));
		// Walk towards the shed's open front for 2 s (away from the bench; the tripod turns to follow), then stand
		// while it catches up. (In the shed's own frame: 0.4.0's estate shed is turned, and 3 s along the level's -Y
		// walked it across the truck bay into the side wall, 221 cm behind.)
		if (StepAge < 2.5)
		{
			const ADIWorkPower* Pw = ADIWorkPower::Find(P);
			P->AddMovementInput(Pw ? Pw->OutOfShed() : FVector(0.f, -1.f, 0.f), 1.f);
			return;
		}
		if (StepAge < 3.1) return;
		const float Moved = float(FVector::Dist2D(T->GetActorLocation(), From));
		FString Why;
		if (Moved < 150.f) return Fail(TEXT("push"), FString::Printf(TEXT("it came only %.0f cm"), Moved));
		if (!Upright(T, Why)) return Fail(TEXT("push"), Why);
		const float Gap = float(FVector::Dist2D(T->GetActorLocation(), P->GetActorLocation()));
		if (Gap > T->ReachCm() + 60.f) return Fail(TEXT("push"), FString::Printf(TEXT("it's %.0f cm from them, not in front"), Gap));
		HoldWork(true);   // (the second click: lets go)
		Pass(FString::Printf(TEXT("push (came %.0f cm)"), Moved));
		Next();
		return;
	}
	case 17:
	{
		if (StepAge > 0.2) HoldWork(false);
		if (StepAge < 0.5) return;
		ADIWorkLight* T = Light(TEXT("tripod"));
		UDIKitComponent* K = UDIKitComponent::Of(P);
		if (T->Pusher()) return Fail(TEXT("push"), TEXT("the second click didn't let go of it"));
		if (K && !K->HandsBusyWith().IsNone()) return Fail(TEXT("push"), TEXT("their hands are still busy after letting go"));
		Next();
		return;
	}
	case 18:   // under: a truck in the shed's bay (one standing in the shed, else ordered: it stands in the bay). The
			   // under light stays in its lead's reach of its wall socket there (0.7.1 build 14 took the estate's
			   // start truck out in the yard: its plug pulled out, and it lay off the ground there).
	{
		const ADIWorkPower* Pw = ADIWorkPower::Find(this);
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
			for (ADITruck* T : Trucks->All())
				if (IsValid(T) && !T->IsTrailer() && Pw && Pw->InShed(T->GetActorLocation() + FVector(0, 0, 50))) Truck = T;
		if (!Truck.IsValid())
		{
			FString Why;
			Truck = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why);
			if (!Truck.IsValid()) return Fail(TEXT("under"), TEXT("no truck to go under: ") + Why);
		}
		Next();
		return;
	}
	case 19:
	{
		if (StepAge < 4.0) return;   // (she settles on her wheels)
		ADITruck* T = Truck.Get();
		ADIWorkLight* U = Light(TEXT("under"));
		// Her body's own box (her frame), not every component's (a cable or a part off her can stretch that).
		const FBox B = HerBox(T);
		const FTransform TT = T->GetActorTransform();
		const FVector Mid = TT.TransformPosition(B.GetCenter());
		const bool bAcrossY = B.GetExtent().X >= B.GetExtent().Y;
		FVector Side = TT.TransformVectorNoScale(bAcrossY ? FVector(0, 1, 0) : FVector(1, 0, 0));
		Side.Z = 0;
		Side.Normalize();
		const FVector Along = FVector::CrossProduct(Side, FVector::UpVector);
		const float Half = float(bAcrossY ? B.GetExtent().Y : B.GetExtent().X);
		const float Long = float(bAcrossY ? B.GetExtent().X : B.GetExtent().Y);
		// The floor's height: where the light stood in the shed (its own floor).
		const double UnderZ = U->GetActorLocation().Z - ADIWorkLight::FloorLift;
		FCollisionQueryParams FQ(SCENE_QUERY_STAT(DIWorkLightTestUnderFloor), false, P);
		FQ.AddIgnoredActor(U);
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
			for (ADITruck* Tr : Trucks->All()) FQ.AddIgnoredActor(Tr);
		// Floor under the whole tray at C (its long side along hers): every one of five traces at the floor's height.
		FString Said;
		auto FloorUnder = [&](const FVector& C)
		{
			for (const FVector& O : { FVector::ZeroVector, Along * 48.f, Along * -48.f, Side * 14.f, Side * -14.f })
			{
				const FVector LAt(C.X + O.X, C.Y + O.Y, UnderZ);
				FHitResult LHit;
				const bool bHit = GetWorld()->LineTraceSingleByChannel(LHit, LAt + FVector(0, 0, 30), LAt - FVector(0, 0, 400), ECC_WorldStatic, FQ);
				if (!bHit || FMath::Abs(LHit.ImpactPoint.Z - UnderZ) > 4.0)
				{
					if (Said.IsEmpty())
						Said = FString::Printf(TEXT("at %s: %s"), *LAt.ToCompactString(), bHit ? *FString::Printf(TEXT("%s's %s %.0f cm under the floor"), *GetNameSafe(LHit.GetActor()), *GetNameSafe(LHit.GetComponent()), UnderZ - LHit.ImpactPoint.Z) : TEXT("nothing within 4 m"));
					return false;
				}
			}
			return true;
		};
		// Beside her (either side, along her length from her middle out), the deepest place under her with floor under
		// the whole tray, and room to stand opposite it. (The bay's inspection pit runs between her wheels: 0.9.0 to
		// 0.11.0 found no floor under it on the estate.)
		FVector Stand = FVector::ZeroVector;
		float In = -1.f;
		for (float A : { 0.f, 60.f, -60.f, 120.f, -120.f, 180.f, -180.f })
		{
			if (FMath::Abs(A) > Long - 60.f || In >= 0.f) continue;
			for (int32 Try = 0; Try < 2 && In < 0.f; Try++)
			{
				const FVector Dir = Try == 0 ? Side : -Side;
				const FVector At = FVector(Mid.X, Mid.Y, UnderZ) + Along * A + Dir * (Half + 120.f);
				FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightTestRoom), false, P);
				Q.AddIgnoredActor(U);
				if (GetWorld()->OverlapAnyTestByChannel(At + FVector(0, 0, 100), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, 90.f), Q)) continue;
				for (float D = 0.f; D <= Half - 20.f; D += 5.f)
					if (FloorUnder(FVector(Mid.X, Mid.Y, UnderZ) + Along * A + Dir * D))
					{
						In = D;
						Stand = At;
						Side = Dir;
						break;
					}
			}
		}
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] work light check: under: her at %s, her box %s, floor %.0f; %s"), *TT.GetLocation().ToCompactString(), *B.ToString(), UnderZ,
			In >= 0.f ? *FString::Printf(TEXT("the light goes %.0f cm in from her middle"), In) : TEXT("nowhere"));
		if (In < 0.f) return Fail(TEXT("under"), TEXT("no floor anywhere under her to slide it onto (first missed ") + Said + TEXT(")"));
		From = FVector(Half + 120.f - In, In, Half);
		const float Yaw = float((-Side).Rotation().Yaw);
		StandPlayer(Stand, Yaw);
		U->HostLay(Stand - Side * 70.f + FVector(0, 0, ADIWorkLight::FloorLift), Yaw);
		H->Push(U);
		Next();
		return;
	}
	case 20:
	{
		if (StepAge < 0.5) return;
		ADIWorkLight* U = Light(TEXT("under"));
		if (U->Pusher() != P) return Fail(TEXT("under"), TEXT("couldn't take hold of the under light"));
		// Slid out with the wheel to beside the pit under her (From.X: how far in front of them that is).
		// (Five notches a call at most, as a wheel turns: the host takes no more at once. b26 asked for ten and
		// it came 100 cm.)
		const DeadIronLights::Kind* UK = U->Info();
		const float Target = UK ? FMath::Clamp(From.X, float(UK->SlideMinCm), float(UK->SlideMaxCm)) : From.X;
		const int32 Notches = FMath::RoundToInt((Target - U->ReachCm()) / float(DeadIronLights::SlideStepCm));
		if (Notches != 0 && FMath::Abs(Target - U->ReachCm()) >= float(DeadIronLights::SlideStepCm))
		{
			H->Adjust(U, FMath::Clamp(Notches, -5, 5));
			StepAge = 0.3;   // (again next time round, once it has come)
			return;
		}
		Next();
		return;
	}
	case 21:
	{
		if (StepAge < 3.0) return;
		ADIWorkLight* U = Light(TEXT("under"));
		ADITruck* T = Truck.Get();
		const FBox B = HerBox(T);
		const FVector Local = T->GetActorTransform().InverseTransformPosition(U->GetActorLocation());
		if (FMath::Abs(U->ReachCm() - From.X) > float(DeadIronLights::SlideStepCm))
			return Fail(TEXT("under"), FString::Printf(TEXT("the wheel slid it to %.0f cm, not %.0f"), U->ReachCm(), From.X));
		if (FMath::Abs(Local.X - B.GetCenter().X) > B.GetExtent().X - 20.f || FMath::Abs(Local.Y - B.GetCenter().Y) > B.GetExtent().Y - 20.f)
			return Fail(TEXT("under"), FString::Printf(TEXT("it isn't under her (her frame %s, her box %s)"), *Local.ToCompactString(), *B.ToString()));
		FString Why;
		if (!Upright(U, Why)) return Fail(TEXT("under"), Why);
		H->Switch(U);
		Next();
		return;
	}
	case 22:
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
	case 23:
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
	case 24:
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
		Next();
		return;
	}
	case 25:   // power: out of the shed, past its lead's reach of the wall, its plug pulls out; dark till it's plugged
			   // into the generator and that runs
	{
		FString Say;
		if (UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this))
			if (!Up->Owns(TEXT("generator"))) Up->HostGrant(TEXT("generator"), Say);
		if (StepAge < 1.0) return;   // (its prop shown)
		ADIWorkPower* Pw = ADIWorkPower::Find(this);
		if (!Pw) return Fail(TEXT("power"), TEXT("no ADIWorkPower in the level"));
		TArray<AActor*> Gens = Pw->Generators();
		if (Gens.Num() == 0) return Fail(TEXT("power"), TEXT("no generator shown once the upgrade is owned (is the shed's small_generator tagged DIUpgrade_generator?)"));
		Generator = Gens[0];
		ADIWorkLight* L = Light(TEXT("tripod"));
		if (!L->HasPower()) return Fail(TEXT("power"), TEXT("in the shed the tripod has no power (plugged into the wall)"));
		// Out in the open, 36 to 44 m from where it stood (further than its lead reaches), on ground the light stands on.
		FVector Out = FVector::ZeroVector;
		const FVector Mid = L->GetActorLocation();
		for (int32 Try = 0; Try < 16 && Out.IsZero(); Try++)
		{
			const FVector Dir = FRotator(0.f, Try * 22.5f, 0.f).Vector();
			const FVector At = Mid + Dir * (Try < 8 ? 3600.f : 4400.f);
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightTestOut), false, L);
			if (!GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 3000), At - FVector(0, 0, 3000), ECC_WorldStatic, Q)) continue;
			const FVector G = Hit.ImpactPoint;
			if (Pw->InShed(G + FVector(0, 0, 20)) || Hit.ImpactNormal.Z < 0.9) continue;
			if (GetWorld()->OverlapAnyTestByChannel(G + FVector(0, 0, 120), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(60.f, 100.f), Q)) continue;
			Out = G;
		}
		if (Out.IsZero()) return Fail(TEXT("power"), TEXT("no open ground 40 m from the shed to try it on"));
		From = Out;
		L->HostLay(Out, 0.f);
		L->HostSwitch(true);
		StandPlayer(Out - FVector(250, 0, 0), 0.f);
		Next();
		return;
	}
	case 26:
	{
		if (StepAge < 1.0) return;   // (a power step or more)
		ADIWorkLight* L = Light(TEXT("tripod"));
		ADIWorkPower* Pw = ADIWorkPower::Find(this);
		AActor* G = Generator.Get();
		if (L->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled)) return Fail(TEXT("power"), TEXT("pushed past its lead's reach, its plug stayed in the wall"));
		if (L->HasPower() || L->Lamp()->IsVisible()) return Fail(TEXT("power"), TEXT("its plug pulled out, the light still shines"));
		if (L->HostSwitch(false)) return Fail(TEXT("power"), TEXT("unplugged, it could still be switched"));
		// The generator stood 6 m off (where a player would put it down), a litre in, and started.
		ADIGearState* St = nullptr;
		for (TActorIterator<ADIGearState> It(GetWorld()); It; ++It) St = *It;
		if (!St) return Fail(TEXT("power"), TEXT("no gear state to move the generator with"));
		FDIGearSpot& Sp = St->HostSpot(G->GetFName());
		Sp.By = nullptr;
		Sp.On = nullptr;
		Sp.Loc = From + FVector(0, 600, 1);
		Sp.Yaw = 0.f;
		St->HostChanged();
		Pw->HostSet(G, 1.0f, false);
		FString Say;
		if (!Pw->HostToggle(G, Say)) return Fail(TEXT("power"), TEXT("the generator wouldn't start: ") + Say);
		Next();
		return;
	}
	case 27:
	{
		ADIWorkLight* L = Light(TEXT("tripod"));
		ADIWorkPower* Pw = ADIWorkPower::Find(this);
		AActor* G = Generator.Get();
		if (StepAge < 0.3) return;   // (the generator moved out to where it was put)
		if (L->PlugAt() == uint8(DeadIronLights::EPlugAt::Coiled))
		{
			// Its plug taken from its foot and put into the generator, standing between them.
			StandPlayer(From + FVector(0, 300, 0), 90.f);
			H->ServerTakePlug(L);
			if (L->PlugHolder() != P) return Fail(TEXT("power"), TEXT("couldn't take its plug out in the open"));
			H->ServerPlug(L, -1, G);
			if (L->PlugAt() != uint8(DeadIronLights::EPlugAt::Generator) || L->PlugGenerator() != G) return Fail(TEXT("power"), TEXT("its plug wouldn't go into the generator 6 m off"));
		}
		if (StepAge < ADIWorkPower::Rules().StartSeconds + 1.0) return;
		const FDIGenerator* GS = Pw->StateOf(G);
		if (!GS || !GS->bRunning) return Fail(TEXT("power"), TEXT("the generator isn't running after its pull"));
		if (FVector::Dist(G->GetActorLocation(), From) > 700.f) return Fail(TEXT("power"), FString::Printf(TEXT("the generator isn't where it was put (%s)"), *G->GetActorLocation().ToCompactString()));
		if (!L->HasPower() || L->FedBy() != G) return Fail(TEXT("power"), TEXT("the light isn't plugged into the running generator 6 m off"));
		if (!L->Lamp()->IsVisible() || L->LensGlow() <= 0.f) return Fail(TEXT("power"), TEXT("plugged in and switched on, it doesn't shine"));
		if (!L->LeadCable() || !L->LeadCable()->IsVisible()) return Fail(TEXT("power"), TEXT("no lead drawn to the generator"));
		if (GS->LoadW < float(L->Info()->Watts) - 0.5f) return Fail(TEXT("power"), FString::Printf(TEXT("the generator powers %.0f W, not the light's %.0f"), GS->LoadW, L->Info()->Watts));
		if (StepAge < ADIWorkPower::Rules().StartSeconds + 4.0) return;
		if (GS->FuelL >= 1.0f) return Fail(TEXT("power"), TEXT("it runs without burning petrol"));
		Pass(FString::Printf(TEXT("power (dark out of the shed; lit on the generator at %.0f W, %.3f l left)"), GS->LoadW, GS->FuelL));
		// Stopped: dark again.
		FString Say;
		Pw->HostToggle(G, Say);
		Next();
		return;
	}
	case 28:
	{
		if (StepAge < 1.0) return;
		ADIWorkLight* L = Light(TEXT("tripod"));
		ADIWorkPower* Pw = ADIWorkPower::Find(this);
		AActor* G = Generator.Get();
		if (L->Lamp()->IsVisible()) return Fail(TEXT("generator"), TEXT("the generator stopped, the light still shines"));
		if (L->HasPower() || L->HostSwitch(false)) return Fail(TEXT("generator"), TEXT("the generator stopped, the light can still be switched"));
		if (L->PlugAt() != uint8(DeadIronLights::EPlugAt::Generator)) return Fail(TEXT("generator"), TEXT("stopping the generator pulled the plug out"));
		// Nearly dry, running: it runs dry and stops by itself.
		// (A few seconds' diesel at the light's load: 0.9.0 build 16 gave it 0.0004 l, 4 s at 100 W, and looked at 2 s.)
		Pw->HostSet(G, 0.0001f, true);
		Next();
		return;
	}
	case 29:
	{
		if (StepAge < 2.0) return;
		ADIWorkPower* Pw = ADIWorkPower::Find(this);
		AActor* G = Generator.Get();
		const FDIGenerator* GS = Pw->StateOf(G);
		if (GS && GS->bRunning && StepAge < 10.0) return;   // (it runs dry within a few seconds)
		if (!GS || GS->bRunning || GS->FuelL > 0.f) return Fail(TEXT("generator"), TEXT("it didn't run dry and stop"));
		FString Say;
		if (Pw->HostToggle(G, Say)) return Fail(TEXT("generator"), TEXT("it started with an empty tank"));
		// Filled from a can of petrol (it runs on petrol: a jerry can of diesel is refused; the person, 2026-12-03).
		ADIKitItem* Diesel = ADIKitItem::SpawnKind(GetWorld(), TEXT("jerry"), FTransform(G->GetActorLocation() + FVector(0, 80, 30)));
		if (Diesel)
		{
			const float D = Pw->HostPour(G, Diesel, 1.f, Say);
			Diesel->Destroy();
			if (D > 0.f) return Fail(TEXT("generator"), TEXT("diesel went into its tank: it runs on petrol"));
		}
		ADIKitItem* Can = ADIKitItem::SpawnKind(GetWorld(), TEXT("petrol"), FTransform(G->GetActorLocation() + FVector(0, 80, 30)));
		if (!Can) return Fail(TEXT("generator"), TEXT("no can of petrol to fill it from"));
		// (0.13.0) Its caps come off: none goes in with the petrol cap on; the cap off, it's drawn off its neck.
		if (ADIWorkPower::HasPoints(G))
		{
			if (ADIWorkPower::CapOff(Pw->StateOf(G), true) && !Pw->HostCap(G, true, Say)) return Fail(TEXT("generator"), TEXT("its petrol cap wouldn't go back on"));
			if (Pw->HostPour(G, Can, 0.5f, Say) > 0.f) return Fail(TEXT("generator"), TEXT("petrol went in with its cap on"));
			if (!Pw->HostCap(G, true, Say) || !ADIWorkPower::CapOff(Pw->StateOf(G), true)) return Fail(TEXT("generator"), TEXT("its petrol cap didn't come off"));
			if (!ADIWorkPower::CapOff(Pw->StateOf(G), false)) Pw->HostCap(G, false, Say);
		}
		const float Before = Can->Amount();
		float Moved = 0.f;
		for (int32 i = 0; i < 8; i++) Moved += Pw->HostPour(G, Can, 0.5f, Say);
		const float Want = float(FMath::Min(4.0 * ADIWorkPower::Rules().PourLps, ADIWorkPower::Rules().TankL));
		if (FMath::Abs(Moved - Want) > 0.01f || FMath::Abs(Pw->StateOf(G)->FuelL - Moved) > 0.01f || FMath::Abs(Before - Can->Amount() - Moved) > 0.01f)
			return Fail(TEXT("generator"), FString::Printf(TEXT("poured %.2f l (wanted %.2f), tank %.2f, can %.2f -> %.2f"), Moved, Want, Pw->StateOf(G)->FuelL, Before, Can->Amount()));
		Can->Destroy();
		// Its sump drained: it won't turn over (the low-oil light); a can of engine oil fills it to its own size.
		Pw->HostSet(G, Pw->StateOf(G)->FuelL, false, 0.f);
		if (Pw->HostToggle(G, Say)) return Fail(TEXT("generator"), TEXT("it started with no oil in its sump"));
		ADIKitItem* Oil = ADIKitItem::SpawnKind(GetWorld(), TEXT("engineOil"), FTransform(G->GetActorLocation() + FVector(0, 80, 30)));
		if (!Oil) return Fail(TEXT("generator"), TEXT("no can of engine oil to fill its sump from"));
		float OilIn = 0.f;
		for (int32 i = 0; i < 12; i++) OilIn += Pw->HostPour(G, Oil, 0.5f, Say);
		Oil->Destroy();
		const float Sump = float(ADIWorkPower::Rules().Kind(ADIWorkPower::KindOf(G)).OilL);
		if (FMath::Abs(Pw->StateOf(G)->OilL - Sump) > 0.01f || FMath::Abs(OilIn - Sump) > 0.01f)
			return Fail(TEXT("generator"), FString::Printf(TEXT("its sump took %.2f l of engine oil (holds %.2f), now %.2f"), OilIn, Sump, Pw->StateOf(G)->OilL));
		Pass(FString::Printf(TEXT("generator (ran dry and stopped; wouldn't start dry; diesel refused; %.1f l of petrol poured in; no start without oil; %.2f l of oil in)"), Moved, OilIn));
		Next();
		return;
	}
	case 30:   // truck: the tripod pushed up to her bed, lifted on, and taken off again
	{
		ADITruck* T = Truck.Get();
		UDICargoComponent* C = T ? UDICargoComponent::Of(T) : nullptr;
		if (!C || !C->Floor()) return Fail(TEXT("truck"), TEXT("the truck has no load floor"));
		ADIWorkLight* L = Light(TEXT("tripod"));
		// At her floor's outline from behind her (or her side), where a player would push it.
		const FVector Back = T->GetActorLocation() - T->GetActorForwardVector() * 800.f;
		double D = 0.0;
		const FVector Edge = C->LoadPoint(Back, D);
		FVector Away = Back - Edge;
		Away.Z = 0;
		Away.Normalize();
		const float Yaw = float((-Away).Rotation().Yaw);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightTestBed), false, L);
		Q.AddIgnoredActor(T);
		const FVector Stand = Edge + Away * 200.f;
		const float Ground = GetWorld()->LineTraceSingleByChannel(Hit, Stand + FVector(0, 0, 200), Stand - FVector(0, 0, 400), ECC_WorldStatic, Q) ? float(Hit.ImpactPoint.Z) : float(Stand.Z) - 100.f;
		StandPlayer(FVector(Stand.X, Stand.Y, Ground), Yaw);
		L->HostLay(FVector(Edge.X, Edge.Y, Ground) + Away * 90.f, Yaw);
		// Folded up first (the person, 0.11.0: "packed away so that it can be thrown in the back of a car").
		H->ServerPack(L, true);
		From.Z = Ground;
		// (Empty hands first: b27 couldn't take hold here, the hands still busy from the generator's step.)
		if (UDIKitComponent* K = UDIKitComponent::Of(P))
		{
			if (K->Carrying()) K->HostDropCarried();
			if (!K->InHand().IsNone()) K->HostSetTool(NAME_None);
			if (!K->HandsBusyWith().IsNone()) K->ClearHandsBusy(K->HandsBusyWith());
		}
		if (H->Pushing() && H->Pushing() != L) H->LetGo();
		HoldWork(true);
		H->Push(L);
		bPushAgain = false;
		Next();
		return;
	}
	case 31:
	{
		ADIWorkLight* L = Light(TEXT("tripod"));
		ADITruck* T = Truck.Get();
		// (b28: refused with the hands emptied the same frame, though empty by the check. A moment on, the
		// player takes hold again, as a player whose first click didn't take would.)
		if (StepAge < 0.3) return;
		if (!bPushAgain && L->Pusher() != P)
		{
			bPushAgain = true;
			H->Push(L);
			return;
		}
		if (StepAge < 0.9) return;
		if (L->Pusher() != P)
		{
			const UDIKitComponent* K = UDIKitComponent::Of(P);
			return Fail(TEXT("truck"), FString::Printf(TEXT("couldn't take hold of the tripod by her bed (held by %s; %.0f cm from them; hands: tool %s, carrying %s, busy with %s)"),
				L->Pusher() ? *L->Pusher()->GetName() : TEXT("nobody"), float(FVector::Dist(P->GetActorLocation(), L->GetActorLocation())),
				K ? *K->InHand().ToString() : TEXT("-"), K && K->Carrying() ? *K->Carrying()->GetName() : TEXT("nothing"), K ? *K->HandsBusyWith().ToString() : TEXT("-")));
		}
		if (!L->IsPacked() || L->HeadMesh()->IsVisible() || L->IsOn()) return Fail(TEXT("fold"), TEXT("the tripod didn't fold up (its head put away, off)"));
		if (L->GetActorLocation().Z < From.Z + 40.0) return Fail(TEXT("fold"), FString::Printf(TEXT("folded and held, it is %.0f cm over the ground, not carried in the arms"), L->GetActorLocation().Z - From.Z));
		ADITruck* OnTo = nullptr;
		FVector At;
		FString Why;
		if (!L->LoadSpot(P->GetActorLocation(), OnTo, At, Why) || OnTo != T) return Fail(TEXT("truck"), TEXT("no spot on her bed: ") + Why);
		H->ServerLoad(L);
		Next();
		return;
	}
	case 32:
	{
		if (StepAge < 0.6) return;
		ADIWorkLight* L = Light(TEXT("tripod"));
		ADITruck* T = Truck.Get();
		if (L->RidesOn() != T || L->GetAttachParentActor() != T) return Fail(TEXT("truck"), TEXT("it isn't on her bed, riding with her"));
		if (L->Pusher()) return Fail(TEXT("truck"), TEXT("still held once on her bed"));
		if (L->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled)) return Fail(TEXT("truck"), TEXT("lifted onto her bed, its plug stayed in the generator"));
		const FVector Local = T->GetActorTransform().InverseTransformPosition(L->GetActorLocation());
		const FBox B = HerBox(T);
		if (!B.ExpandBy(10.f).IsInside(Local)) return Fail(TEXT("truck"), FString::Printf(TEXT("on her, but outside her box (%s)"), *Local.ToCompactString()));
		Pass(TEXT("truck: on her bed"));
		HoldWork(false);
		// The generator put down on her bed too (the carrying rule's square onto her floor): it rides with her.
		UDIGearSubsystem* Gear = UDIGearSubsystem::Get(this);
		AActor* G = Generator.Get();
		FString Why;
		// (b29: "Too far away": it stands where the lights were worked, further off than a reach. They walk
		// over to it, pick it up, and walk back to her bed.)
		AtBed = P->GetActorTransform();
		if (G)
		{
			FVector Toward = P->GetActorLocation() - G->GetActorLocation();
			Toward.Z = 0.0;
			Toward = Toward.GetSafeNormal();
			if (Toward.IsNearlyZero()) Toward = FVector(1, 0, 0);
			const FVector Stand = G->GetActorLocation() + Toward * 110.f;
			StandPlayer(FVector(Stand.X, Stand.Y, From.Z), float((-Toward).Rotation().Yaw));
		}
		if (!Gear || !Gear->HostTake(P, G, Why)) return Fail(TEXT("truck"), TEXT("couldn't pick up the generator: ") + Why);
		Next();
		return;
	}
	case 33:
	{
		if (StepAge < 0.4) return;
		UDIGearSubsystem* Gear = UDIGearSubsystem::Get(this);
		AActor* G = Generator.Get();
		ADITruck* T = Truck.Get();
		if (StepAge < 0.5)
		{
			P->SetActorLocationAndRotation(AtBed.GetLocation(), AtBed.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
			if (AController* Ctl = P->GetController()) Ctl->SetControlRotation(FRotator(-10.f, AtBed.Rotator().Yaw, 0.f));
			return;
		}
		UDICargoComponent* C = UDICargoComponent::Of(T);
		double D = 0.0;
		const FVector Edge = C->LoadPoint(P->GetActorLocation(), D);
		FVector In = Edge - P->GetActorLocation();
		In.Z = 0;
		In.Normalize();
		const FVector Spot = C->LoadPoint(Edge + In * 60.f + FVector::CrossProduct(In, FVector::UpVector) * 70.f, D);
		const FBox Box = Gear->BoxOf(G);
		const FVector Scale = G->GetActorScale3D();
		const FVector Loc = Spot - FVector(Box.GetCenter().X * Scale.X, Box.GetCenter().Y * Scale.Y, Box.Min.Z * Scale.Z) + FVector(0, 0, 0.3f);
		FString Why;
		if (!Gear->HostPutDown(P, Loc, float(G->GetActorRotation().Yaw), Why)) return Fail(TEXT("truck"), TEXT("couldn't put the generator on her bed: ") + Why);
		Next();
		return;
	}
	case 34:
	{
		if (StepAge < 0.5) return;
		AActor* G = Generator.Get();
		ADITruck* T = Truck.Get();
		const FDIGearSpot* Sp = nullptr;
		for (TActorIterator<ADIGearState> It(GetWorld()); It; ++It) Sp = It->Find(G->GetFName());
		if (!Sp || Sp->On.Get() != T) return Fail(TEXT("truck"), TEXT("the generator put on her bed doesn't ride with her"));
		// Where she is now, it is: her frame's place for it, to the centimetre.
		const FVector Want = (FTransform(Sp->OnRot, FVector(Sp->OnLoc)) * T->GetActorTransform()).GetLocation();
		if (FVector::Dist(Want, G->GetActorLocation()) > 1.f) return Fail(TEXT("truck"), TEXT("the generator isn't where she carries it"));
		Pass(TEXT("truck: the generator rides on her bed"));
		// The light taken hold of on her bed comes down to the ground in front of you.
		ADIWorkLight* L = Light(TEXT("tripod"));
		HoldWork(true);
		H->Push(L);
		Next();
		return;
	}
	case 35:
	{
		if (StepAge < 2.0) return;
		ADIWorkLight* L = Light(TEXT("tripod"));
		if (Sub == 0)
		{
			if (L->RidesOn() || L->GetAttachParentActor()) return Fail(TEXT("truck"), TEXT("taken hold of, it stays on her bed"));
			HoldWork(false);
			// Stood up again where they hold it.
			H->ServerPack(L, false);
			Sub = 1;
			StepAge = 1.4;
			return;
		}
		FString Why;
		if (L->IsPacked() || L->Pusher() || !L->HeadMesh()->IsVisible()) return Fail(TEXT("fold"), TEXT("the folded tripod didn't stand up again"));
		if (!Upright(L, Why)) return Fail(TEXT("truck"), TEXT("off her bed: ") + Why);
		Pass(TEXT("truck: taken off her bed, onto the ground"));
		Pass(TEXT("fold (folded, carried, on her bed, stood up again)"));
		Next();
		return;
	}
	case 36:   // stood beside her bed, 80 cm out from it
	{
		ADITruck* T = Truck.Get();
		UDICargoComponent* C = UDICargoComponent::Of(T);
		double D = 0.0;
		const FVector Back = T->GetActorLocation() - T->GetActorForwardVector() * 800.f;
		const FVector Edge = C->LoadPoint(Back, D);
		FVector Away = Back - Edge;
		Away.Z = 0;
		Away.Normalize();
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightTestSpaces), false, P);
		Q.AddIgnoredActor(T);
		const FVector Stand = Edge + Away * 80.f;
		const float Ground = GetWorld()->LineTraceSingleByChannel(Hit, Stand + FVector(0, 0, 200), Stand - FVector(0, 0, 400), ECC_WorldStatic, Q) ? float(Hit.ImpactPoint.Z) : float(Stand.Z) - 100.f;
		StandPlayer(FVector(Stand.X, Stand.Y, Ground), float((-Away).Rotation().Yaw));
		Next();
		return;
	}
	case 37:   // spaces: her load floor and her roof (Gear/DILoadSpace); the roof out of reach from the ground
	{
		if (StepAge < 0.5) return;
		ADITruck* T = Truck.Get();
		FDILoadSpace Floor, Roof;
		if (!FDILoadSpace::Find(T, false, Floor)) return Fail(TEXT("spaces"), FString::Printf(TEXT("no load floor space on her (%s, leaning %.0f deg, at %s)"), T->IsOver() ? TEXT("she is over") : TEXT("she is not over"),
			FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(T->GetActorUpVector().Z, -1.0, 1.0))), *T->GetActorLocation().ToCompactString()));
		if (!FDILoadSpace::Find(T, true, Roof)) return Fail(TEXT("spaces"), TEXT("no roof space on her (roofLoad, her roof's model)"));
		if (Roof.ToWorld(0, 0).Z < Floor.ToWorld(0, 0).Z + 60.0) return Fail(TEXT("spaces"), TEXT("her roof isn't over her load floor"));
		FString Why;
		if (Roof.CanReach(P, Why)) return Fail(TEXT("spaces"), TEXT("her roof is reached from the ground"));
		if (!Floor.CanReach(P, Why)) return Fail(TEXT("spaces"), TEXT("her floor isn't reached from beside her: ") + Why);
		Pass(FString::Printf(TEXT("spaces (%s, %s; the roof needs climbing: %s)"), *Floor.Word, *Roof.Word, *Why));
		// A jerry can in their hands, to put in her.
		UDIKitComponent* K = UDIKitComponent::Of(P);
		ADIKitItem* Can = ADIKitItem::SpawnKind(GetWorld(), TEXT("jerry"), P->GetActorTransform());
		if (!K || !Can || !K->HostTake(Can)) return Fail(TEXT("can in"), TEXT("couldn't give the player a jerry can"));
		TestCan = Can;
		Next();
		return;
	}
	case 38:
	{
		if (StepAge < 0.4) return;
		ADITruck* T = Truck.Get();
		ADIKitItem* Can = TestCan.Get();
		UDICarryHands* C = P->FindComponentByClass<UDICarryHands>();
		FDILoadSpace Floor;
		if (!Can || !C || !FDILoadSpace::Find(T, false, Floor)) return Fail(TEXT("can in"), TEXT("no can, no carry hands or no floor"));
		// Where the square would put it: on her floor nearest them, in from her edges.
		const FVector Me = Floor.Frame().InverseTransformPosition(P->GetActorLocation());
		const DeadIronGear::LoadRect& R = Floor.Rect;
		const FVector Spot = Floor.ToWorld(FMath::Clamp(Me.X, R.X0 + 25.0, R.X1 - 25.0), FMath::Clamp(Me.Y, R.Y0 + 25.0, R.Y1 - 25.0));
		const FBox Box = FDICarryPlace::KitBox(Can);
		const float Yaw = float(T->GetActorRotation().Yaw);
		const FVector Sc = Can->GetActorScale3D();
		const FVector Loc = Spot - FRotator(0.f, Yaw, 0.f).RotateVector(FVector(Box.GetCenter().X * Sc.X, Box.GetCenter().Y * Sc.Y, Box.Min.Z * Sc.Z)) + FVector(0, 0, 0.3f);
		C->ServerLayKitOn(Loc, Yaw, T, false);
		Next();
		return;
	}
	case 39:
	{
		if (StepAge < 0.5) return;
		ADITruck* T = Truck.Get();
		ADIKitItem* Can = TestCan.Get();
		// (On a Chaos truck it lies loose on her floor, a Chaos body: Docs/Cargo.md "Loose on her". Else fitted to her.)
		if (!Can || (T->UsesPhysicsBody() ? (Can->FittedTo() != nullptr || !FDILoadSpace::Holds(T, Can))
										  : (Can->FittedTo() != T || Can->FittedSpot() != FDILoadSpace::FloorSpot || Can->GetAttachParentActor() != T)))
			return Fail(TEXT("can in"), TEXT("the jerry can put on her floor isn't on her floor, riding with her"));
		if (FDILoadSpace::RidesOn(Can) != T) return Fail(TEXT("can in"), TEXT("it doesn't say it rides on her"));
		// Looked at through her body's box, it is the can that is seen (to pick it up again with a click).
		FVector Eye;
		FRotator Rot;
		P->GetActorEyesViewPoint(Eye, Rot);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWorkLightTestCan), false, P);
		FHitResult Hit;
		const FVector To = Can->GetActorLocation() + FVector(0, 0, 5);
		if (!FDILoadSpace::LookThrough(GetWorld(), Eye, Eye + (To - Eye) * 1.2, ECC_Visibility, Q, Hit) || Hit.GetActor() != Can)
		{
			// (What is met past her too, and whether the can is there to traces at all: 9 Dec, Chaos trucks.)
			FCollisionQueryParams Past(Q);
			Past.AddIgnoredActor(T);
			FHitResult Behind;
			const bool bBehind = GetWorld()->LineTraceSingleByChannel(Behind, Eye, Eye + (To - Eye) * 1.2, ECC_Visibility, Past);
			const UPrimitiveComponent* CanC = Cast<UPrimitiveComponent>(Can->GetRootComponent());
			return Fail(TEXT("can in"), FString::Printf(TEXT("looking at it in her sees %s (%s%s), not the can; past her the look meets %s (%s) at %.0f cm; the can is %.0f cm off, its collision %d, Visibility %d, its parent %s"),
				Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("nothing"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-"), Hit.GetActor() == T ? TEXT(", this truck") : TEXT(""),
				bBehind && Behind.GetActor() ? *Behind.GetActor()->GetName() : TEXT("nothing"), bBehind && Behind.GetComponent() ? *Behind.GetComponent()->GetName() : TEXT("-"), bBehind ? Behind.Distance : -1.f,
				float(FVector::Dist(Eye, To)), CanC ? int32(CanC->GetCollisionEnabled()) : -1, CanC ? int32(CanC->GetCollisionResponseToChannel(ECC_Visibility)) : -1,
				CanC && CanC->GetAttachParent() ? *CanC->GetAttachParent()->GetName() : TEXT("none")));
		}
		Pass(TEXT("can in: a jerry can put on her floor rides with her, and is seen through her body's box"));
		Can->Destroy();
		Quit();
		return;
	}
	default:
		return;
	}
}
