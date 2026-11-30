#include "Workshop/DIBlasterTest.h"
#include "Components/CapsuleComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shop/DIShopSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIWorkshopHands.h"
#include "Workshop/DIWorkshopLook.h"

namespace DIBlasterTestDetail
{
const TCHAR* BlasterTag = TEXT("blaster");
constexpr double BlasterMostSeconds = 300.0;
constexpr double LongestOn = 4.0;      // (no hold in the steps is longer than 2.5 s)
constexpr double SilentAfter = 0.7;    // (its loop fades out in 0.12 s)
} // namespace DIBlasterTestDetail
using namespace DIBlasterTestDetail;

ADIBlasterTest::ADIBlasterTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADIBlasterTest::StartIfAsked(UWorld* World)
{
	if (!World) return;
	FString Value;
	const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("DIBlasterTest")) || FParse::Value(FCommandLine::Get(), TEXT("-DIBlasterTest="), Value);
	if (!bAsked) return;
	for (TActorIterator<ADIBlasterTest> It(World); It; ++It) return;
	const EMode M = Value.Equals(TEXT("guest"), ESearchCase::IgnoreCase) ? EMode::Guest : (Value.Equals(TEXT("host"), ESearchCase::IgnoreCase) ? EMode::Host : EMode::Solo);
	// (A guest's copy runs on its own client world; a host's or a lone copy's on the server.)
	if ((M == EMode::Guest) != (World->GetNetMode() == NM_Client)) return;
	ADIBlasterTest* T = World->SpawnActor<ADIBlasterTest>();
	if (!T) return;
	T->Mode = M;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: blaster %s"), M == EMode::Guest ? TEXT("guest") : (M == EMode::Host ? TEXT("host") : TEXT("solo")));
}

ADICharacter* ADIBlasterTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIWorkshopHands* ADIBlasterTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIWorkshopHands>() : nullptr;
}

void ADIBlasterTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), BlasterTag, *S); }

void ADIBlasterTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), BlasterTag, *S, *Why);
	Quit();
}

void ADIBlasterTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), BlasterTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIBlasterTest::Next()
{
	++Step;
	StepAge = 0.0;
}

void ADIBlasterTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIBlasterTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

void ADIBlasterTest::HostSetUp()
{
	// Grit on the shelf (a new shed has none: the shop sells it).
	if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this)) Shop->HostSetSupply(TEXT("grit"), 1000.0);
	// A Ranger's rear wing (8 kg, Dead Iron's paint and rust on it) on the floor in front of each player.
	UStaticMesh* Mesh = ADITruck::PartMeshOf(TEXT("Ranger"), TEXT("rearWingL"));
	if (!Mesh) return Fail(TEXT("blaster"), TEXT("no Ranger rearWingL mesh under /Game/Vehicles/Ranger (Tools/vehicles/ue_import_vehicles.py)"));
	for (TActorIterator<ADICharacter> It(GetWorld()); It; ++It)
	{
		if (Given.Contains(*It)) continue;
		Given.Add(*It);
		const FVector Ahead = It->GetActorLocation() + FRotator(0.f, It->GetActorRotation().Yaw, 0.f).Vector() * 120.f;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBlasterFloor), false, *It);
		const FVector Top = Ahead + FVector(0, 0, 100);
		const float FloorZ = GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 400), ECC_Visibility, Q) ? float(Hit.ImpactPoint.Z) : float(Ahead.Z - 90.f);
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADILoosePart* L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(FVector(Ahead.X, Ahead.Y, FloorZ + 5.f)), SP);
		if (!L) return Fail(TEXT("blaster"), TEXT("couldn't lay a wing"));
		L->HostInit(TEXT("ranger"), TEXT("rearWingL"), Mesh, 8.f, DIWorkshopLook::Starting(TEXT("rearWingL"), 0.5f));
		L->HostPutDown(FTransform(FRotator::ZeroRotator, FVector(Ahead.X, Ahead.Y, FloorZ)));
	}
}

bool ADIBlasterTest::LookAt(AActor* A, float Dist)
{
	ADICharacter* P = Player();
	if (!P || !A) return false;
	FVector Mid, Half;
	A->GetActorBounds(false, Mid, Half);
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	if (Mode == EMode::Guest)
	{
		// (A guest's character is moved by the host: it stays where it is, the wing laid in front of it,
		// and only turns its head to it.)
		FVector Eye;
		FRotator Was;
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			PC->GetPlayerViewPoint(Eye, Was);
			PC->SetControlRotation((Mid - Eye).Rotation());
			return true;
		}
		return false;
	}
	for (const FVector Dir : {FVector(0, 1, 0), FVector(0, -1, 0), FVector(1, 0, 0), FVector(-1, 0, 0)})
	{
		const float Out = Dist + float(FMath::Max(Half.X, Half.Y));
		const FVector Stand(Mid.X + Dir.X * Out, Mid.Y + Dir.Y * Out, Mid.Z - Half.Z + HalfH + 2.f);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBlasterStand), false, P);
		if (GetWorld()->OverlapAnyTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfH - 5.f), Q)) continue;
		const FVector Eye = Stand + FVector(0, 0, HalfH * 0.8f);
		const FRotator Look = (Mid - Eye).Rotation();
		P->SetActorLocationAndRotation(Stand, FRotator(0.f, Look.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = P->GetController()) C->SetControlRotation(Look);
		return true;
	}
	return false;
}

void ADIBlasterTest::Watch(float Dt)
{
	// Every player's blaster as this machine sees it: the host sees the guest's from its word to the host
	// (ServerSetFiring), the guest the host's from replication. Never left going, never heard once stopped.
	APawn* Me = Player();
	for (TActorIterator<ADICharacter> It(GetWorld()); It; ++It)
	{
		UDIWorkshopHands* H = It->FindComponentByClass<UDIWorkshopHands>();
		if (!H) continue;
		FWatch& W = Watched.FindOrAdd(H);
		W.bRemote = *It != Me;
		const uint8 F = H->FiringNow();
		if (F && !W.Was) ++W.Starts;
		W.Was = F;
		if (F)
		{
			W.On += Dt;
			W.Off = 0.0;
		}
		else
		{
			W.On = 0.0;
			W.Off += Dt;
		}
		const FString Who = W.bRemote ? FString::Printf(TEXT("the other player's (%s)"), *It->GetName()) : FString(TEXT("this player's"));
		if (W.On > LongestOn) return Fail(TEXT("watch"), FString::Printf(TEXT("%s blaster has been going %.1f s: left on after they let go"), *Who, W.On));
		if (W.Off > SilentAfter && H->LoopSounding()) return Fail(TEXT("watch"), FString::Printf(TEXT("%s blaster stopped %.1f s ago but its sound goes on"), *Who, W.Off));
		if (W.bRemote && W.Starts > 0) bGuestSeen = true;
	}
}

void ADIBlasterTest::Drive()
{
	UDIWorkshopHands* H = Hands();
	ADICharacter* P = Player();
	switch (Step)
	{
	case 0:   // settle; the wing in front of us
	{
		if (StepAge < (Mode == EMode::Guest ? 12.0 : 6.0) || !P || !H) return;
		float Best = 600.f;
		for (TActorIterator<ADILoosePart> It(GetWorld()); It; ++It)
		{
			const float D = float(FVector::Dist(It->GetActorLocation(), P->GetActorLocation()));
			if (!It->Holder() && D < Best)
			{
				Best = D;
				Target = *It;
			}
		}
		if (!Target.IsValid())
		{
			if (StepAge < 30.0) return;
			return Fail(TEXT("blaster"), TEXT("no wing laid near the player"));
		}
		if (!LookAt(Target.Get(), 55.f)) return Fail(TEXT("blaster"), TEXT("no room to stand by the wing"));
		Tap(EDIKey::Hot8);
		Next();
		return;
	}
	case 1:   // blaster: in hand
		if (StepAge < 1.2) return;
		if (H->Tool() != EDIWorkTool::Blaster) return Fail(TEXT("blaster"), TEXT("the 8 key didn't put the sandblaster in hand"));
		LookAt(Target.Get(), 55.f);
		Pass(TEXT("blaster"));
		Next();
		return;
	case 2:   // fire: the button held
	{
		if (StepAge < 0.3) return;
		Key(EDIKey::Work, true);
		if (StepAge < 1.1) return;
		if (H->FiringNow() != 2) return Fail(TEXT("fire"), FString::Printf(TEXT("left mouse held at the wing, it isn't blasting (prompt: %s)"), *H->PromptNow().Replace(TEXT("\n"), TEXT(" / "))));
		const FString Pr = H->PromptNow();
		for (const TCHAR* Word : {TEXT("too close"), TEXT("too far"), TEXT("good distance"), TEXT("good pace"), TEXT("too quick"), TEXT("pile on"), TEXT("sweet spot")})
			if (Pr.Contains(Word)) return Fail(TEXT("fire"), FString::Printf(TEXT("the prompt still has a distance or pace readout (\"%s\"): %s"), Word, *Pr.Replace(TEXT("\n"), TEXT(" / "))));
		if (StepAge < 2.3) return;
		Pass(TEXT("fire (no distance readout)"));
		Key(EDIKey::Work, false);
		Next();
		return;
	}
	case 3:   // letgo: stopped, and silent
		if (StepAge < 0.8) return;
		if (H->FiringNow()) return Fail(TEXT("letgo"), TEXT("the button let go, the blaster is still blasting"));
		if (H->LoopSounding()) return Fail(TEXT("letgo"), TEXT("the button let go, the blaster's sound goes on"));
		Pass(TEXT("letgo"));
		Next();
		return;
	case 4:   // switch: blasting again, then hands with the button still down
		if (StepAge < 0.3) return;
		Key(EDIKey::Work, true);
		if (StepAge < 1.3) return;
		if (H->FiringNow() != 2) return Fail(TEXT("switch"), TEXT("held again, it didn't blast"));
		Tap(EDIKey::Hot1);
		Next();
		return;
	case 5:
		if (StepAge < 0.8) return;
		if (H->Tool() == EDIWorkTool::Blaster) return Fail(TEXT("switch"), TEXT("the 1 key didn't put the blaster away"));
		if (H->FiringNow()) return Fail(TEXT("switch"), TEXT("the blaster put away with the button down, it is still blasting"));
		if (H->LoopSounding()) return Fail(TEXT("switch"), TEXT("the blaster put away with the button down, its sound goes on"));
		Key(EDIKey::Work, false);
		Pass(TEXT("switch"));
		Next();
		return;
	case 6:   // a while quiet, for the other machine's watch to see it stay off
		if (StepAge < 6.0) return;
		bDriverDone = true;
		Next();
		return;
	default: return;
	}
}

void ADIBlasterTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	for (int32 i = Taps.Num() - 1; i >= 0; --i)
		if (--Taps[i].Value <= 0)
		{
			Key(Taps[i].Key, false);
			Taps.RemoveAt(i);
		}
	if (Age > BlasterMostSeconds) return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), BlasterMostSeconds, Step));
	if (Mode != EMode::Guest && Age > 4.0) HostSetUp();
	if (bDone) return;
	Watch(DeltaSeconds);
	if (bDone) return;
	Drive();
	if (bDone || !bDriverDone) return;
	if (Mode != EMode::Host) return Quit();
	// The host: the guest's blaster seen start and stop (twice), and the guest gone.
	int32 GuestStarts = 0;
	bool bGuestHere = false;
	for (const TPair<TWeakObjectPtr<UDIWorkshopHands>, FWatch>& KV : Watched)
		if (KV.Value.bRemote)
		{
			GuestStarts = FMath::Max(GuestStarts, KV.Value.Starts);
			bGuestHere |= KV.Key.IsValid();
		}
	if (bGuestHere && Age < BlasterMostSeconds - 5.0) return;
	if (GuestStarts < 2) return Fail(TEXT("guest"), FString::Printf(TEXT("saw the guest's blaster start %d times, not 2 (did the guest blast?)"), GuestStarts));
	Pass(FString::Printf(TEXT("guest (their blaster seen start %d times and stop each time, and silent once stopped)"), GuestStarts));
	Quit();
}
