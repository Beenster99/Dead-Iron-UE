#include "Workshop/DIPartCarryTest.h"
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
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sim/Workshop/Finish.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Shed/DIShedSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIWorkshopHands.h"
#include "Workshop/DIWorkshopLook.h"

namespace DIPartCarryTestDetail
{
const TCHAR* CarryTag = TEXT("partcarry");
constexpr double CarryMostSeconds = 120.0;
} // namespace DIPartCarryTestDetail

ADIPartCarryTest::ADIPartCarryTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADIPartCarryTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIPartCarryTest"))) return;
	for (TActorIterator<ADIPartCarryTest> It(World); It; ++It) return;
	World->SpawnActor<ADIPartCarryTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] part carry check started"));
}

ADICharacter* ADIPartCarryTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIWorkshopHands* ADIPartCarryTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIWorkshopHands>() : nullptr;
}

void ADIPartCarryTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), DIPartCarryTestDetail::CarryTag, *S); }

void ADIPartCarryTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), DIPartCarryTestDetail::CarryTag, *S, *Why);
	Quit();
}

void ADIPartCarryTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), DIPartCarryTestDetail::CarryTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIPartCarryTest::Next()
{
	Step++;
	StepAge = 0.0;
	bTapped = false;
}

void ADIPartCarryTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIPartCarryTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

bool ADIPartCarryTest::SpawnPart(FString& Why)
{
	ADICharacter* P = Player();
	if (!P) return false;
	// A Ranger's rear wing (8 kg), as it comes off her: loose, on the floor 2 m in front of the player.
	UStaticMesh* Mesh = ADITruck::PartMeshOf(TEXT("Ranger"), TEXT("rearWingL"));
	if (!Mesh)
	{
		Why = TEXT("no Ranger rearWingL mesh under /Game/Vehicles/Ranger (Tools/vehicles/ue_import_vehicles.py)");
		return false;
	}
	const FVector Ahead = P->GetActorLocation() + FRotator(0.f, P->GetActorRotation().Yaw, 0.f).Vector() * 200.f;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPartCarryFloor), false, P);
	const FVector Top = Ahead + FVector(0, 0, 100);
	const float FloorZ = GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 400), ECC_Visibility, Q) ? float(Hit.ImpactPoint.Z) : float(Ahead.Z - 90.f);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADILoosePart* L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(FVector(Ahead.X, Ahead.Y, FloorZ + 5.f)), SP);
	if (!L)
	{
		Why = TEXT("couldn't spawn the loose part");
		return false;
	}
	L->HostInit(TEXT("ranger"), TEXT("rearWingL"), Mesh, 8.f, DIWorkshopLook::Starting(TEXT("rearWingL"), 0.5f));
	L->HostPutDown(FTransform(FRotator::ZeroRotator, FVector(Ahead.X, Ahead.Y, FloorZ)));
	Part = L;
	return true;
}

bool ADIPartCarryTest::LookAt(AActor* A, float Dist)
{
	ADICharacter* P = Player();
	if (!P || !A) return false;
	FVector Mid, Half;
	A->GetActorBounds(false, Mid, Half);
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	for (const FVector Dir : {FVector(0, 1, 0), FVector(0, -1, 0), FVector(1, 0, 0), FVector(-1, 0, 0)})
	{
		const float Out = Dist + float(FMath::Max(Half.X, Half.Y));
		const FVector Stand(Mid.X + Dir.X * Out, Mid.Y + Dir.Y * Out, Mid.Z - Half.Z + HalfH + 2.f);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPartCarryStand), false, P);
		if (GetWorld()->OverlapAnyTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfH - 5.f), Q)) continue;
		const FVector Eye = Stand + FVector(0, 0, HalfH * 0.8f);
		const FRotator Look = (Mid - Eye).Rotation();
		P->SetActorLocationAndRotation(Stand, FRotator(0.f, Look.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = P->GetController()) C->SetControlRotation(Look);
		return true;
	}
	return false;
}

bool ADIPartCarryTest::LookAtPanel(FString& Why)
{
	ADICharacter* P = Player();
	ADITruck* T = Truck.Get();
	UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	UStaticMeshComponent* M = Td ? Td->MeshOf(Panel) : nullptr;
	if (!P || !M)
	{
		Why = TEXT("the panel's mesh isn't there");
		return false;
	}
	const FVector Mid = M->Bounds.Origin;
	FVector Out = Mid - T->GetActorLocation();
	Out.Z = 0.f;
	Out = Out.GetSafeNormal();
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPartCarryPanel), false, P);
	for (const float Dist : {110.f, 150.f, 190.f})
	{
		const FVector Ahead = Mid + Out * (Dist + float(M->Bounds.BoxExtent.Size2D()) * 0.5f);
		const FVector Top(Ahead.X, Ahead.Y, Mid.Z + 150.f);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 500), ECC_Visibility, Q)) continue;
		const FVector Stand(Ahead.X, Ahead.Y, Hit.ImpactPoint.Z + HalfH + 2.f);
		if (GetWorld()->OverlapAnyTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfH - 5.f), Q)) continue;
		const FVector Eye = Stand + FVector(0, 0, HalfH * 0.8f);
		const FRotator Look = (Mid - Eye).Rotation();
		P->SetActorLocationAndRotation(Stand, FRotator(0.f, Look.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = P->GetController()) C->SetControlRotation(Look);
		return true;
	}
	Why = TEXT("no room to stand by her panel");
	return false;
}

void ADIPartCarryTest::Tick(float DeltaSeconds)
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
	if (GetWorld()->GetTimeSeconds() > DIPartCarryTestDetail::CarryMostSeconds)
		return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), DIPartCarryTestDetail::CarryMostSeconds, Step));
	ADICharacter* P = Player();
	UDIWorkshopHands* H = Hands();
	ADILoosePart* L = Part.Get();
	switch (Step)
	{
	case 0:   // settle, then the wing on the floor
	{
		if (StepAge < 2.0 || !P || !H) return;
		FString Why;
		if (!SpawnPart(Why)) return Fail(TEXT("part"), Why);
		Next();
		return;
	}
	case 1:   // part: lying loose, light enough
	{
		if (StepAge < 1.5) return;
		if (!L) return Fail(TEXT("part"), TEXT("the wing is gone"));
		if (L->Holder() || L->Hook()) return Fail(TEXT("part"), TEXT("the wing isn't lying loose"));
		if (L->Mass() > DeadIronWorkshop::Tuning().HandMost) return Fail(TEXT("part"), TEXT("the wing is too heavy to lift by hand"));
		Pass(FString::Printf(TEXT("part (%s, %.0f kg)"), *L->Label(), L->Mass()));
		if (!LookAt(L, 60.f)) return Fail(TEXT("pickup"), TEXT("no room to stand by it"));
		Next();
		return;
	}
	case 2:   // pickup: one left mouse click, and it stays in hand
	{
		if (StepAge < 0.6) return;
		if (!bTapped)
		{
			if (H->Tool() != EDIWorkTool::Hands) return Fail(TEXT("pickup"), TEXT("their hands aren't empty"));
			bTapped = true;
			StepAge = 0.6;
			Tap(EDIKey::Work);
			return;
		}
		// (Looked at a second and a half after the click: it must still be held, not put straight back down.)
		if (StepAge < 2.1) return;
		if (!L) return Fail(TEXT("pickup"), TEXT("the wing is gone"));
		if (H->Carrying() != L || L->Holder() != P)
			return Fail(TEXT("pickup"), L->Holder() ? TEXT("someone else has it") : TEXT("one click didn't leave it in their hands (picked up and put straight down, or not picked up)"));
		const float Gap = float(FVector::Dist2D(L->GetActorLocation(), P->GetActorLocation()));
		if (Gap > 200.f) return Fail(TEXT("pickup"), FString::Printf(TEXT("it's %.0f cm from them, not in their hands"), Gap));
		Pass(TEXT("pickup"));
		// Turn round, to the open floor behind, looking down a little.
		if (AController* C = P->GetController()) C->SetControlRotation(FRotator(-20.f, P->GetActorRotation().Yaw + 180.f, 0.f));
		P->SetActorRotation(FRotator(0.f, P->GetActorRotation().Yaw + 180.f, 0.f));
		Next();
		return;
	}
	case 3:   // square, and the wheel
	{
		if (StepAge < 0.5) return;
		if (!bTapped)
		{
			if (!H->CarrySquare().bShown) return Fail(TEXT("square"), TEXT("no square shown while carrying it"));
			ReachWas = H->CarrySquare().Reach;
			bTapped = true;
			StepAge = 0.5;
			Tap(EDIKey::AdjustUp);
			return;
		}
		if (StepAge < 1.2) return;
		if (H->CarrySquare().Reach <= ReachWas + 1.f) return Fail(TEXT("square"), FString::Printf(TEXT("the wheel didn't move it further (%.0f to %.0f cm)"), ReachWas, H->CarrySquare().Reach));
		if (!H->CarrySquare().bOk) return Fail(TEXT("square"), TEXT("the square is red on the open floor"));
		Pass(FString::Printf(TEXT("square (reach %.0f cm)"), H->CarrySquare().Reach));
		Foot = H->CarrySquare().Foot;
		Tap(EDIKey::Work);
		Next();
		return;
	}
	case 4:   // putdown: the second click, where the square was
	{
		if (StepAge < 2.0) return;
		if (!L) return Fail(TEXT("putdown"), TEXT("the wing is gone"));
		if (H->Carrying() || L->Holder()) return Fail(TEXT("putdown"), TEXT("the second left mouse click didn't put it down"));
		FVector Mid, Half;
		L->GetActorBounds(false, Mid, Half);
		const float Off = float(FVector::Dist2D(Mid, Foot));
		if (Off > 40.f) return Fail(TEXT("putdown"), FString::Printf(TEXT("it went down %.0f cm from the square"), Off));
		const float Drop = float(FMath::Abs((Mid.Z - Half.Z) - Foot.Z));
		if (Drop > 30.f) return Fail(TEXT("putdown"), FString::Printf(TEXT("its bottom is %.0f cm from the square's floor"), Drop));
		Pass(FString::Printf(TEXT("putdown (%.0f cm from the square)"), Off));
		// A Ranger to the bay, for her hinged panels.
		FString Why;
		Truck = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why);
		if (!Truck.IsValid()) return Fail(TEXT("hingeclick"), TEXT("no Ranger to try: ") + Why);
		Next();
		return;
	}
	case 5:   // a hinged panel with its fixings in (a door first)
	{
		if (StepAge < 4.0) return;   // (she settles on her wheels)
		ADITruck* T = Truck.Get();
		UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
		const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
		if (!R) return Fail(TEXT("hingeclick"), TEXT("her teardown isn't ready"));
		Panel = NAME_None;
		for (const bool bDoor : {true, false})
			for (const DeadIronWorkshop::Place& Pl : R->Places)
			{
				const FName N(UTF8_TO_TCHAR(Pl.Id.c_str()));
				if (!Panel.IsNone() || !Pl.bHinged || Pl.Bolts.empty() || (Pl.Drawn == DeadIronWorkshop::EDrawn::Door) != bDoor) continue;
				if (Td->IsGone(N) || !Td->MeshOf(N) || Td->TakeOffRefusal(N, false).IsEmpty()) continue;
				Panel = N;
			}
		if (Panel.IsNone()) return Fail(TEXT("hingeclick"), TEXT("no hinged panel with its fixings in on her"));
		FString Why;
		if (!LookAtPanel(Why)) return Fail(TEXT("hingeclick"), Why);
		bWasOpen = Td->IsOpen(Panel);
		Next();
		return;
	}
	case 6:   // hingeclick: one click opens (or shuts) it; nothing comes off
	{
		ADITruck* T = Truck.Get();
		UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
		if (!Td) return Fail(TEXT("hingeclick"), TEXT("she's gone"));
		if (StepAge < 0.6) return;
		if (!bTapped)
		{
			bTapped = true;
			StepAge = 0.6;
			Tap(EDIKey::Work);
			return;
		}
		if (StepAge < 1.8) return;
		if (Td->IsGone(Panel) || H->Carrying()) return Fail(TEXT("hingeclick"), FString::Printf(TEXT("a click took the %s off with its fixings in"), *Panel.ToString()));
		if (Td->IsOpen(Panel) == bWasOpen) return Fail(TEXT("hingeclick"), FString::Printf(TEXT("a click on the %s didn't %s it"), *Panel.ToString(), bWasOpen ? TEXT("shut") : TEXT("open")));
		Pass(FString::Printf(TEXT("hingeclick (%s %s)"), *Panel.ToString(), bWasOpen ? TEXT("shut") : TEXT("opened")));
		// Its fixings out, as a spanner or screwdriver would (open, for the ones behind it; a few passes, as
		// some are only reached with others out).
		Td->HostSetOpen(Panel, true);
		const DeadIronWorkshop::Place* Pl = Td->Reg()->Find(DIPartIds::Std(Panel));
		for (int32 Round = 0; Round < 3 && Pl; ++Round)
			for (int32 B = 0; B < int32(Pl->Bolts.size()); ++B)
				for (const DeadIronWorkshop::ETool Tool : {DeadIronWorkshop::ETool::Spanner, DeadIronWorkshop::ETool::Screwdriver})
					Td->HostTurnBolt(Panel, B, true, Tool);
		const FString Still = Td->TakeOffRefusal(Panel, false);
		if (!Still.IsEmpty()) return Fail(TEXT("liftoff"), FString::Printf(TEXT("the %s won't come off with its fixings out: %s"), *Panel.ToString(), *Still));
		FString Why;
		if (!LookAtPanel(Why)) return Fail(TEXT("liftoff"), Why);
		Next();
		return;
	}
	case 7:   // liftoff: one click lifts it off into their hands, and it stays there
	{
		ADITruck* T = Truck.Get();
		UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
		if (!Td) return Fail(TEXT("liftoff"), TEXT("she's gone"));
		if (StepAge < 0.6) return;
		if (!bTapped)
		{
			bTapped = true;
			StepAge = 0.6;
			Tap(EDIKey::Work);
			return;
		}
		if (StepAge < 2.1) return;
		if (!Td->IsGone(Panel)) return Fail(TEXT("liftoff"), FString::Printf(TEXT("one click didn't lift the %s off (open: %d)"), *Panel.ToString(), Td->IsOpen(Panel) ? 1 : 0));
		if (!H->Carrying() || H->Carrying()->Holder() != P) return Fail(TEXT("liftoff"), TEXT("it came off but isn't in their hands (put straight down?)"));
		Pass(FString::Printf(TEXT("liftoff (%s)"), *Panel.ToString()));
		Part = H->Carrying();
		// Turn away from her, to the open floor, looking down a little; the next click puts it down.
		if (AController* C = P->GetController()) C->SetControlRotation(FRotator(-20.f, P->GetActorRotation().Yaw + 180.f, 0.f));
		P->SetActorRotation(FRotator(0.f, P->GetActorRotation().Yaw + 180.f, 0.f));
		Next();
		return;
	}
	case 8:   // hingedown: the next click puts it down at the square
	{
		if (StepAge < 0.8) return;
		if (!bTapped)
		{
			if (!H->CarrySquare().bShown) return Fail(TEXT("hingedown"), TEXT("no square shown while carrying the panel"));
			bTapped = true;
			StepAge = 0.8;
			Foot = H->CarrySquare().Foot;
			Tap(EDIKey::Work);
			return;
		}
		if (StepAge < 2.5) return;
		if (H->Carrying() || (L && L->Holder())) return Fail(TEXT("hingedown"), TEXT("the next click didn't put the panel down"));
		Pass(TEXT("hingedown"));
		Next();
		return;
	}
	case 9:   // nuts: her front left wheel's nuts drawn on its studs; one undone comes off the wheel
	{
		ADITruck* T = Truck.Get();
		UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
		const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
		const DeadIronWorkshop::Place* W = R ? R->Find("wheel0") : nullptr;
		if (!W || W->Bolts.empty()) return Fail(TEXT("nuts"), TEXT("her front left wheel has no studs in the register"));
		const int32 Studs = int32(W->Bolts.size());
		if (StepAge < 0.5) return;
		if (!bTapped)
		{
			if (Td->NutsDrawn(TEXT("wheel0")) != Studs)
				return Fail(TEXT("nuts"), FString::Printf(TEXT("%d nuts drawn on her front left wheel's %d studs (/Game/Workshop/SM_WheelNut imported? Tools/ue_build_workshop.py)"), Td->NutsDrawn(TEXT("wheel0")), Studs));
			const FString Why = Td->HostTurnBolt(TEXT("wheel0"), 0, true, DeadIronWorkshop::ETool::Spanner);
			if (!Why.IsEmpty()) return Fail(TEXT("nuts"), TEXT("couldn't undo a wheel nut: ") + Why);
			bTapped = true;
			StepAge = 0.5;
			return;
		}
		if (StepAge < 1.0) return;
		if (Td->NutsDrawn(TEXT("wheel0")) != Studs - 1) return Fail(TEXT("nuts"), FString::Printf(TEXT("a nut undone, still %d of %d drawn"), Td->NutsDrawn(TEXT("wheel0")), Studs));
		Td->HostTurnBolt(TEXT("wheel0"), 0, false, DeadIronWorkshop::ETool::Spanner);
		Pass(FString::Printf(TEXT("nuts (%d on her front left wheel, one undone came off)"), Studs));
		Quit();
		return;
	}
	default: return;
	}
}
