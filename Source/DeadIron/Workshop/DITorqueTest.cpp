#include "Workshop/DITorqueTest.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"

namespace DITorqueTestDetail
{
const TCHAR* TestTag = TEXT("torque");
constexpr double MostSeconds = 150.0;
} // namespace DITorqueTestDetail

ADITorqueTest::ADITorqueTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADITorqueTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DITorqueTest"))) return;
	for (TActorIterator<ADITorqueTest> It(World); It; ++It) return;
	World->SpawnActor<ADITorqueTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] torque wrench check started"));
}

ADICharacter* ADITorqueTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIWorkshopHands* ADITorqueTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIWorkshopHands>() : nullptr;
}

UDITeardownComponent* ADITorqueTest::Teardown() const
{
	ADITruck* T = Truck.Get();
	return T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
}

void ADITorqueTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), DITorqueTestDetail::TestTag, *S); }

void ADITorqueTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), DITorqueTestDetail::TestTag, *S, *Why);
	Quit();
}

void ADITorqueTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), DITorqueTestDetail::TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADITorqueTest::Next()
{
	Step++;
	StepAge = 0.0;
	bTapped = false;
}

void ADITorqueTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADITorqueTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

bool ADITorqueTest::FindBolt(FString& Why)
{
	ADICharacter* P = Player();
	ADITruck* T = Truck.Get();
	UDITeardownComponent* Td = Teardown();
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	if (!P || !T || !R)
	{
		Why = TEXT("her teardown isn't ready");
		return false;
	}
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DITorqueStand), false, P);
	// (Her lighter parts first, a door or wing: the ones a person stands at.)
	for (const DeadIronWorkshop::Place& Pl : R->Places)
	{
		const FName N(UTF8_TO_TCHAR(Pl.Id.c_str()));
		const double Want = DeadIronWorkshop::SpecTorque(Pl);
		if (Want <= 0.0 || Pl.Wheel >= 0 || Td->IsGone(N) || !Td->MeshOf(N)) continue;
		UStaticMeshComponent* M = Td->MeshOf(N);
		for (int32 B = 0; B < int32(Pl.Bolts.size()); ++B)
		{
			if (!Td->HostTurnBolt(N, B, true, DeadIronWorkshop::ETool::Spanner).IsEmpty()) continue;
			const FVector At = DIPartShapes::BoltWorld(Td->Kind(), Pl, B, M);
			FVector Out = At - T->GetActorLocation();
			Out.Z = 0.f;
			Out = Out.GetSafeNormal();
			bool bFound = false;
			for (const float Dist : {70.f, 100.f, 140.f})
			{
				const FVector Ahead = At + Out * Dist;
				FHitResult Hit;
				const FVector Top(Ahead.X, Ahead.Y, At.Z + 150.f);
				if (!GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 500), ECC_Visibility, Q)) continue;
				const FVector Stand(Ahead.X, Ahead.Y, Hit.ImpactPoint.Z + HalfH + 2.f);
				if (GetWorld()->OverlapAnyTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfH - 5.f), Q)) continue;
				P->SetActorLocationAndRotation(Stand, FRotator(0.f, (At - Stand).Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
				APlayerController* PC = Cast<APlayerController>(P->GetController());
				if (!PC) continue;
				// (From where the eye will be once the camera has caught up: checked again from the real view
				// before the wrench goes on it, ReAim.)
				const FVector Eye = Stand + FVector(0.f, 0.f, P->BaseEyeHeight);
				const FVector Dir = (At - Eye).GetSafeNormal();
				PC->SetControlRotation(Dir.Rotation());
				double D = 0;
				if (Td->PartAt(Eye, Dir, UDIWorkshopHands::Reach, D) != N || Td->BoltNear(N, Eye, Dir, 8.0) != B) continue;
				bFound = true;
				break;
			}
			if (bFound)
			{
				Part = N;
				Bolt = B;
				Spec = Want;
				return true;
			}
			Td->HostTurnBolt(N, B, false, DeadIronWorkshop::ETool::Spanner);
		}
	}
	Why = TEXT("no bolt of hers could be stood at and seen");
	return false;
}

bool ADITorqueTest::ReAim(FString& Why)
{
	ADICharacter* P = Player();
	ADITruck* T = Truck.Get();
	UDITeardownComponent* Td = Teardown();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	const DeadIronWorkshop::Place* Pl = Td && Td->Reg() ? Td->Reg()->Find(TCHAR_TO_UTF8(*Part.ToString())) : nullptr;
	UStaticMeshComponent* M = Td ? Td->MeshOf(Part) : nullptr;
	if (!PC || !T || !Pl || !M)
	{
		Why = TEXT("she or the player is gone");
		return false;
	}
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	const FVector Dir = (DIPartShapes::BoltWorld(Td->Kind(), *Pl, Bolt, M) - Eye).GetSafeNormal();
	PC->SetControlRotation(Dir.Rotation());
	double D = 0;
	const FName Hit = Td->PartAt(Eye, Dir, UDIWorkshopHands::Reach, D);
	if (Hit != Part || Td->BoltNear(Part, Eye, Dir, 8.0) != Bolt)
	{
		Why = FString::Printf(TEXT("from the player's own view the line meets %s, not bolt %d of %s"), *Hit.ToString(), Bolt, *Part.ToString());
		return false;
	}
	return true;
}

void ADITorqueTest::Watch()
{
	const UDIWorkshopHands* H = Hands();
	if (!H) return;
	MostLit = FMath::Max(MostLit, H->Wrench().Lit());
	if (H->Wrench().Applied > 0.0 && H->Wrench().Applied < H->Wrench().Target) bSawClimb = true;
}

void ADITorqueTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	StepAge += DeltaSeconds;
	for (int32 i = Taps.Num() - 1; i >= 0; --i)
		if (--Taps[i].Value <= 0)
		{
			Key(Taps[i].Key, false);
			Taps.RemoveAt(i);
		}
	if (GetWorld()->GetTimeSeconds() > DITorqueTestDetail::MostSeconds)
		return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), DITorqueTestDetail::MostSeconds, Step));
	ADICharacter* P = Player();
	UDIWorkshopHands* H = Hands();
	switch (Step)
	{
	case 0:   // settle, then key 2
	{
		if (StepAge < 2.0 || !P || !H) return;
		if (!bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Hot2);
			return;
		}
		if (StepAge < 3.5) return;
		const UDIKitComponent* K = UDIKitComponent::Of(P);
		if (!K || K->InHand() != TEXT("spanner")) return Fail(TEXT("inhand"), TEXT("key 2 didn't put the torque wrench in hand"));
		if (H->Tool() != EDIWorkTool::Spanner) return Fail(TEXT("inhand"), TEXT("the workshop hands don't have it as the wrench"));
		const UStaticMeshComponent* M = K->InHandMesh();
		const UStaticMesh* SM = M ? M->GetStaticMesh() : nullptr;
		if (!SM || SM->GetName() != TEXT("SM_Spanner")) return Fail(TEXT("inhand"), TEXT("its model isn't SM_Spanner (Tools/tools/ue_import_tools.py spanner)"));
		if (!SM->FindSocket(TEXT("Lcd")) || !SM->FindSocket(TEXT("LedL")) || !SM->FindSocket(TEXT("LedR")))
			return Fail(TEXT("inhand"), TEXT("SM_Spanner has no Lcd / LedL / LedR sockets (import it again)"));
		if (!H->WrenchLcdShown()) return Fail(TEXT("inhand"), TEXT("its LCD isn't drawn"));
		if (H->WrenchLcd() != TEXT("50")) return Fail(TEXT("inhand"), FString::Printf(TEXT("the LCD shows %s, not 50"), *H->WrenchLcd()));
		Pass(TEXT("inhand (LCD 50)"));
		Next();
		return;
	}
	case 1:   // adjust: three notches up, one down
	{
		if (StepAge < 0.3) return;
		if (Notches < 4)
		{
			Tap(Notches < 3 ? EDIKey::AdjustUp : EDIKey::AdjustDown);
			++Notches;
			StepAge = 0.0;
			return;
		}
		if (StepAge < 0.6) return;
		if (FMath::Abs(H->Wrench().Target - 60.0) > 0.01)
			return Fail(TEXT("adjust"), FString::Printf(TEXT("three notches up and one down set %.0f Nm, not 60"), H->Wrench().Target));
		if (H->WrenchLcd() != TEXT("60")) return Fail(TEXT("adjust"), FString::Printf(TEXT("the LCD shows %s, not 60"), *H->WrenchLcd()));
		Pass(TEXT("adjust (60 Nm)"));
		FString Why;
		Truck = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why);
		if (!Truck.IsValid()) return Fail(TEXT("aim"), TEXT("no Ranger to try: ") + Why);
		Next();
		return;
	}
	case 2:   // aim: a bolt out, stood at
	{
		if (StepAge < 4.0) return;   // (she settles on her wheels)
		FString Why;
		if (!FindBolt(Why)) return Fail(TEXT("aim"), Why);
		Pass(FString::Printf(TEXT("aim (%s bolt %d, wants %.0f Nm)"), *Part.ToString(), Bolt, Spec));
		Next();
		return;
	}
	case 3:   // slack: half its torque, held to the beep
	{
		UDITeardownComponent* Td = Teardown();
		if (!Td) return Fail(TEXT("slack"), TEXT("she's gone"));
		if (StepAge < 0.8) return;
		if (!bTapped)
		{
			FString Why;
			if (!ReAim(Why)) return Fail(TEXT("aim"), Why);
			bTapped = true;
			StepAge = 0.8;
			H->Torque.Set(FMath::RoundToDouble(Spec * 0.5 / 5.0) * 5.0);
			BeepsWas = H->WrenchBeeps();
			ClicksWas = H->WrenchClicks();
			MostLit = 0;
			bSawClimb = false;
			Key(EDIKey::AltWork, true);
			return;
		}
		Watch();
		const bool bIn = !((Td->BoltsOut(Part) >> Bolt) & 1);
		if (!bIn && StepAge < 0.8 + Td->BoltTime() * 2.5 + 2.0) return;
		Key(EDIKey::AltWork, false);
		if (!bIn) return Fail(TEXT("slack"), FString::Printf(TEXT("held %.1f s and the bolt didn't go in (%s)"), StepAge, *H->WrenchLcd()));
		if (H->WrenchBeeps() <= BeepsWas) return Fail(TEXT("slack"), TEXT("it didn't beep at the target"));
		if (H->WrenchClicks() - ClicksWas < 3) return Fail(TEXT("slack"), FString::Printf(TEXT("only %d ratchet clicks while doing it up"), H->WrenchClicks() - ClicksWas));
		if (!bSawClimb) return Fail(TEXT("slack"), TEXT("the reading never climbed toward the target"));
		if (MostLit < DeadIronWorkshop::TorqueWrench::Leds) return Fail(TEXT("slack"), FString::Printf(TEXT("only %d LEDs lit"), MostLit));
		if (!((Td->SlackOf(Part) >> Bolt) & 1)) return Fail(TEXT("slack"), FString::Printf(TEXT("done up to %.0f Nm of %.0f but not slack"), H->Wrench().Target, Spec));
		Pass(FString::Printf(TEXT("slack (%.0f Nm of %.0f, %d ratchet clicks, beeped, %d LEDs)"), H->Wrench().Target, Spec, H->WrenchClicks() - ClicksWas, MostLit));
		Next();
		return;
	}
	case 4:   // pullup: to its torque, held again
	{
		UDITeardownComponent* Td = Teardown();
		if (!Td) return Fail(TEXT("pullup"), TEXT("she's gone"));
		if (StepAge < 1.5) return;
		if (!bTapped)
		{
			bTapped = true;
			StepAge = 1.5;
			H->Torque.Set(Spec);
			BeepsWas = H->WrenchBeeps();
			Key(EDIKey::AltWork, true);
			return;
		}
		Watch();
		const bool bSlack = (Td->SlackOf(Part) >> Bolt) & 1;
		if (bSlack && StepAge < 1.5 + UDIWorkshopHands::TightenTime * 3.0 + 2.0) return;
		Key(EDIKey::AltWork, false);
		if (bSlack) return Fail(TEXT("pullup"), TEXT("pulled up to its torque and still slack"));
		if (H->WrenchBeeps() <= BeepsWas) return Fail(TEXT("pullup"), TEXT("it didn't beep"));
		if ((Td->BoltsOut(Part) >> Bolt) & 1) return Fail(TEXT("pullup"), TEXT("the bolt came out"));
		Pass(FString::Printf(TEXT("pullup (%.0f Nm)"), Spec));
		Quit();
		return;
	}
	default: return;
	}
}
