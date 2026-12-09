#include "Workshop/DITorqueTest.h"
#include "Vehicle/DIPartIds.h"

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
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"

namespace DITorqueTestDetail
{
const TCHAR* TestTag = TEXT("torque");
constexpr double MostSeconds = 240.0;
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
		// (A wheel by the name a packaged game gives it: "Wheel0", the engine crane's castor wheel's spelling.
		// The editor keeps each FName's own spelling, so the test makes the packaged one itself.)
		const FName N = Pl.Wheel >= 0 ? FName(*FString::Printf(TEXT("Wheel%d"), Pl.Wheel)) : FName(UTF8_TO_TCHAR(Pl.Id.c_str()));
		const double Want = DeadIronWorkshop::SpecTorque(Pl);
		if (Want <= 0.0 || (Pl.Wheel >= 0) != bWheel || Td->IsGone(N) || !Td->MeshOf(N)) continue;
		for (int32 B = 0; B < int32(Pl.Bolts.size()); ++B)
		{
			if (!Td->HostTurnBolt(N, B, true, DeadIronWorkshop::ETool::Spanner).IsEmpty()) continue;
			const FVector At = Td->BoltAt(N, B);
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
	const DeadIronWorkshop::Place* Pl = Td && Td->Reg() ? Td->Reg()->Find(DIPartIds::Std(Part)) : nullptr;
	UStaticMeshComponent* M = Td ? Td->MeshOf(Part) : nullptr;
	if (!PC || !T || !Pl || !M)
	{
		Why = TEXT("she or the player is gone");
		return false;
	}
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	const FVector Dir = (Td->BoltAt(Part, Bolt) - Eye).GetSafeNormal();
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

FString ADITorqueTest::Seen() const
{
	// (What the player had: the line on screen, the fixing pointed at, and another area's hands claiming the look.)
	const UDIWorkshopHands* H = Hands();
	const UDIKitComponent* K = Player() ? UDIKitComponent::Of(Player()) : nullptr;
	if (!H) return FString();
	return FString::Printf(TEXT("; pointed at bolt %d of %s; looked claimed by %s at %.0f cm; on screen: %s"), H->AimedBolt(), *H->AimedPart().ToString(),
		K && !K->ClaimedBy().IsNone() ? *K->ClaimedBy().ToString() : TEXT("nothing"), K ? K->ClaimedAim() : -1.f, *H->PromptNow().Replace(TEXT("\n"), TEXT(" / ")));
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
		// (Painted into the glass on flat quads, not letters standing over it: 0.13.0 playtest.)
		if (H->WrenchLcdTriangles() > 4 + 8 * 4) return Fail(TEXT("inhand"), FString::Printf(TEXT("its screen and LEDs draw %d triangles, more than a quad each"), H->WrenchLcdTriangles()));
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
		Step = 5;   // (its name over its ring, then slack)
		StepAge = 0.0;
		return;
	}
	case 5:   // label: the bolt pointed at is named over its ring, not in the line above the hot bar
	{
		if (StepAge < 1.0) return;
		UDITeardownComponent* Td = Teardown();
		const DeadIronWorkshop::Place* Pl = Td && Td->Reg() ? Td->Reg()->Find(DIPartIds::Std(Part)) : nullptr;
		if (!Pl) return Fail(TEXT("label"), FString::Printf(TEXT("%s isn't found in her parts"), *Part.ToString()));
		if (H->AimedBolt() != Bolt)
		{
			FString Why;
			const bool bLined = ReAim(Why);
			if (StepAge < 3.0) return;
			return Fail(TEXT("label"), bLined ? FString::Printf(TEXT("the hands point at bolt %d, not %d of %s"), H->AimedBolt(), Bolt, *Part.ToString()) : Why);
		}
		const FString Name = H->AimedBoltName(), Want = UDIWorkshopHands::FixingName(*Pl);
		const FString Label = DIPartShapes::Label(Td->Kind(), Part);
		if (Name.IsEmpty() || Name != Want) return Fail(TEXT("label"), FString::Printf(TEXT("over its ring: \"%s\", not \"%s\""), *Name, *Want));
		if (Name.Contains(TEXT("her "), ESearchCase::IgnoreCase) || Label == Part.ToString())
			return Fail(TEXT("label"), FString::Printf(TEXT("not a readable name: \"%s\" (her label \"%s\")"), *Name, *Label));
		if (H->PromptNow().Contains(Label, ESearchCase::IgnoreCase))
			return Fail(TEXT("label"), FString::Printf(TEXT("the line above the hot bar names it as well: %s"), *H->PromptNow()));
		if (bWheel && Td->NutsDrawn(Part) != NutsWere - 1)
			return Fail(TEXT("wheel-label"), FString::Printf(TEXT("%d nuts drawn on %s with one of %d out"), Td->NutsDrawn(Part), *Part.ToString(), NutsWere));
		Pass(FString::Printf(TEXT("%s (\"%s\")"), bWheel ? TEXT("wheel-label") : TEXT("label"), *Name));
		if (bWheel)
		{
			Step = 7;
			StepAge = 0.0;
			bTapped = false;
			return;
		}
		Step = 3;   // (on to slack, then pullup)
		StepAge = 0.0;
		bTapped = false;
		return;
	}
	case 6:   // wheel: one of her wheel nuts out, stood at
	{
		if (StepAge < 1.0) return;
		bWheel = true;
		FString Why;
		if (!FindBolt(Why)) return Fail(TEXT("wheel"), TEXT("no wheel nut: ") + Why);
		UDITeardownComponent* Td = Teardown();
		const DeadIronWorkshop::Place* Pl = Td->Reg()->Find(DIPartIds::Std(Part));
		if (!Pl || Pl->Wheel < 0) return Fail(TEXT("wheel"), FString::Printf(TEXT("%s isn't found as a wheel (her parts spell it %hs)"), *Part.ToString(), Pl ? Pl->Id.c_str() : "?"));
		if (FMath::Abs(Spec - 450.0) > 0.01) return Fail(TEXT("wheel"), FString::Printf(TEXT("the Ranger's wheel nuts want %.0f Nm, not 450"), Spec));
		if (FMath::Abs(Td->SpecTorque(Part) - Spec) > 0.01) return Fail(TEXT("wheel"), FString::Printf(TEXT("by the name %s her wheel nuts want %.0f Nm"), *Part.ToString(), Td->SpecTorque(Part)));
		NutsWere = int32(Pl->Bolts.size());
		Pass(FString::Printf(TEXT("wheel (%s nut %d of %d out, wants %.0f Nm)"), *Part.ToString(), Bolt, NutsWere, Spec));
		Step = 5;   // (its name over its ring)
		StepAge = 0.0;
		return;
	}
	case 7:   // wheel-up: the wheel nut done up to the wheel's torque
	{
		UDITeardownComponent* Td = Teardown();
		if (!Td) return Fail(TEXT("wheel-up"), TEXT("she's gone"));
		if (StepAge < 0.5) return;
		if (!bTapped)
		{
			bTapped = true;
			StepAge = 0.5;
			H->Torque.Set(Spec);
			BeepsWas = H->WrenchBeeps();
			Key(EDIKey::AltWork, true);
			return;
		}
		const bool bOut = (Td->BoltsOut(Part) >> Bolt) & 1;
		if (bOut && StepAge < 0.5 + Td->BoltTime() * 2.5 + 2.0) return;
		Key(EDIKey::AltWork, false);
		if (bOut) return Fail(TEXT("wheel-up"), FString::Printf(TEXT("held %.1f s and the wheel nut didn't go in%s"), StepAge, *Seen()));
		if ((Td->SlackOf(Part) >> Bolt) & 1) return Fail(TEXT("wheel-up"), TEXT("done up to its torque and still slack"));
		if (H->WrenchBeeps() <= BeepsWas) return Fail(TEXT("wheel-up"), TEXT("it didn't beep"));
		if (Td->NutsDrawn(Part) != NutsWere) return Fail(TEXT("wheel-up"), FString::Printf(TEXT("%d of %d nuts drawn"), Td->NutsDrawn(Part), NutsWere));
		Pass(FString::Printf(TEXT("wheel-up (%.0f Nm, %d nuts drawn)"), Spec, NutsWere));
		Step = 8;   // (and the wheel off and on again)
		StepAge = 0.0;
		bTapped = false;
		return;
	}
	case 8:   // wheel-stays: every nut out, her corner on the floor: the wrench's click leaves it, and says why
	{
		UDITeardownComponent* Td = Teardown();
		const DeadIronWorkshop::Place* Pl = Td && Td->Reg() ? Td->Reg()->Find(DIPartIds::Std(Part)) : nullptr;
		if (!Pl) return Fail(TEXT("wheel-stays"), TEXT("she or her wheel is gone"));
		if (!bTapped)
		{
			for (int32 B = 0; B < int32(Pl->Bolts.size()); ++B)
				if (!((Td->BoltsOut(Part) >> B) & 1)) Td->HostTurnBolt(Part, B, true, DeadIronWorkshop::ETool::Spanner);
			if (Td->BoltsOut(Part) != (1 << int32(Pl->Bolts.size())) - 1) return Fail(TEXT("wheel-stays"), TEXT("her wheel nuts wouldn't all come out"));
			bTapped = true;
			StepAge = 0.0;
			return;
		}
		if (StepAge < 1.0) return;
		if (!bWheelAimed)
		{
			FString Why;
			if (!ReAim(Why)) return Fail(TEXT("wheel-stays"), Why);
			bWheelAimed = true;
			StepAge = 1.0;
			return;
		}
		if (StepAge < 1.6) return;
		const FString Said = H->PromptNow();
		if (!bWheelClicked)
		{
			if (!Said.Contains(TEXT("Jack that corner up first")))
				return Fail(TEXT("wheel-stays"), FString::Printf(TEXT("all her nuts out, on the floor, and the line doesn't say to jack her: %s"), *Said.Replace(TEXT("\n"), TEXT(" / "))));
			bWheelClicked = true;
			Tap(EDIKey::Work);
			return;
		}
		if (StepAge < 2.5) return;
		if (Td->IsGone(Part)) return Fail(TEXT("wheel-stays"), TEXT("her wheel came off with her corner on the floor"));
		Pass(TEXT("wheel-stays (\"Jack that corner up first\")"));
		Next();
		bWheelClicked = false;
		bWheelAimed = false;
		return;
	}
	case 9:   // wheel-jack: a jack under that axle end, pumped till her wheel is clear of the floor
	{
		UDITeardownComponent* Td = Teardown();
		const DeadIronWorkshop::Place* Pl = Td && Td->Reg() ? Td->Reg()->Find(DIPartIds::Std(Part)) : nullptr;
		if (!Pl) return Fail(TEXT("wheel-jack"), TEXT("she or her wheel is gone"));
		if (!bTapped)
		{
			const FString Why = Td->HostJack(Pl->Wheel, true);
			if (!Why.IsEmpty()) return Fail(TEXT("wheel-jack"), TEXT("no jack under her: ") + Why);
			bTapped = true;
			return;
		}
		// (Pumped to the jack's top, as a player does: just clear, 0.11.0's wheel touched again as she settled
		// on her springs and the wrench's line said to pump higher. Then she settles, and it must stay clear.)
		const float Lift = Td->JackLift(Pl->Wheel);
		if (JackSettle < 0.0)
		{
			Td->HostPumpJack(Pl->Wheel, 1.f, DeltaSeconds);
			JackStill = Lift > JackWas + 0.0005f ? 0.0 : JackStill + DeltaSeconds;
			JackWas = FMath::Max(JackWas, Lift);
			if (JackStill < 0.5)
			{
				if (StepAge < 30.0) return;
				return Fail(TEXT("wheel-jack"), FString::Printf(TEXT("pumped 30 s and the jack still rises (%.2f m)"), Lift));
			}
			JackSettle = 0.0;
			return;
		}
		JackSettle += DeltaSeconds;
		if (JackSettle < 1.5) return;
		if (!Td->WheelClear(Pl->Wheel))
			return Fail(TEXT("wheel-jack"), FString::Printf(TEXT("jacked to its top (%.2f m) and her wheel still takes her weight: %s"), Lift,
				*Td->TakeOffRefusal(Part, false)));
		Pass(FString::Printf(TEXT("wheel-jack (%.2f m)"), Lift));
		Next();
		return;
	}
	case 10:   // wheel-off: the wrench still in hand, its left click lifts the wheel off into the player's hands
	{
		UDITeardownComponent* Td = Teardown();
		if (!Td) return Fail(TEXT("wheel-off"), TEXT("she's gone"));
		if (StepAge < 0.5) return;
		if (!bTapped)
		{
			if (!bWheelAimed)
			{
				FString Why;
				if (!ReAim(Why)) return Fail(TEXT("wheel-off"), Why);
				bWheelAimed = true;
				StepAge = 0.5;
				return;
			}
			if (StepAge < 1.2) return;
			if (H->Tool() != EDIWorkTool::Spanner) return Fail(TEXT("wheel-off"), TEXT("the torque wrench isn't in hand"));
			const FString Said = H->PromptNow();
			if (!Said.Contains(TEXT("Left mouse: take off the")))
				return Fail(TEXT("wheel-off"), FString::Printf(TEXT("jacked clear with every nut out, and the line doesn't offer to take it off (the rules say: %s): %s"),
					*Td->TakeOffRefusal(Part, false), *Said.Replace(TEXT("\n"), TEXT(" / "))));
			bTapped = true;
			StepAge = 1.2;
			Tap(EDIKey::Work);
			return;
		}
		if (!(Td->IsGone(Part) && H->Carrying()))
		{
			if (StepAge < 4.0) return;
			return Fail(TEXT("wheel-off"), FString::Printf(TEXT("left mouse and her wheel is %s, %s"), Td->IsGone(Part) ? TEXT("off") : TEXT("still on"),
				H->Carrying() ? TEXT("in hand") : TEXT("not in hand")));
		}
		Pass(FString::Printf(TEXT("wheel-off (%s in hand, %.0f kg)"), *H->Carrying()->Label(), H->Carrying()->Mass()));
		Next();
		bWheelAimed = false;
		return;
	}
	case 11:   // wheel-on: carried back to her, its place glows, and a left click puts it on (its nuts to go in)
	{
		UDITeardownComponent* Td = Teardown();
		if (!Td) return Fail(TEXT("wheel-on"), TEXT("she's gone"));
		if (StepAge < 1.0) return;
		if (!bTapped)
		{
			if (H->Tool() != EDIWorkTool::Hands) return Fail(TEXT("wheel-on"), TEXT("carrying her wheel, the hands aren't free of the wrench"));
			if (!H->PromptNow().Contains(TEXT("(its place glows)")))
				return Fail(TEXT("wheel-on"), FString::Printf(TEXT("stood at her with the wheel, its place doesn't offer it: %s"), *H->PromptNow().Replace(TEXT("\n"), TEXT(" / "))));
			bTapped = true;
			StepAge = 1.0;
			Tap(EDIKey::Work);
			return;
		}
		if (Td->IsGone(Part) || H->Carrying())
		{
			if (StepAge < 4.0) return;
			return Fail(TEXT("wheel-on"), TEXT("left mouse and her wheel didn't go back on"));
		}
		const DeadIronWorkshop::Place* Pl = Td->Reg()->Find(DIPartIds::Std(Part));
		if (!Pl || Td->BoltsOut(Part) != (1 << int32(Pl->Bolts.size())) - 1)
			return Fail(TEXT("wheel-on"), TEXT("back on, but its nuts aren't all waiting to go in"));
		if (Td->NutsDrawn(Part) != 0) return Fail(TEXT("wheel-on"), FString::Printf(TEXT("back on with no nuts in, and %d drawn"), Td->NutsDrawn(Part)));
		for (int32 B = 0; B < int32(Pl->Bolts.size()); ++B) Td->HostTurnBolt(Part, B, false, DeadIronWorkshop::ETool::Spanner);
		Pass(FString::Printf(TEXT("wheel-on (%d nuts to do up)"), int32(Pl->Bolts.size())));
		Quit();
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
		if (!bIn) return Fail(TEXT("slack"), FString::Printf(TEXT("held %.1f s and the bolt didn't go in (%s)%s"), StepAge, *H->WrenchLcd(), *Seen()));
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
		Step = 6;   // (on to one of her wheel nuts)
		StepAge = 0.0;
		bTapped = false;
		return;
	}
	default: return;
	}
}
