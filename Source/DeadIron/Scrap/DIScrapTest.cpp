#include "Scrap/DIScrapTest.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Scrap/DIScrapHands.h"
#include "Scrap/DIScrapSkip.h"
#include "Sim/Scrap/Skip.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIWorkshopHands.h"
#include "Workshop/DIWorkshopLook.h"

namespace DIScrapTestDetail
{
const TCHAR* TestTag = TEXT("scrap");
constexpr double MostSeconds = 600.0;
} // namespace DIScrapTestDetail
using namespace DIScrapTestDetail;

ADIScrapTest::ADIScrapTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIScrapTest::StartIfAsked(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client || !FParse::Param(FCommandLine::Get(), TEXT("DIScrapTest"))) return;
	for (TActorIterator<ADIScrapTest> It(World); It; ++It) return;
	World->SpawnActor<ADIScrapTest>();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] scrap check started"));
}

ADICharacter* ADIScrapTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIWorkshopHands* ADIScrapTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIWorkshopHands>() : nullptr;
}

UDIScrapHands* ADIScrapTest::ScrapHands() const { return UDIScrapHands::Of(Player()); }

void ADIScrapTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADIScrapTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADIScrapTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIScrapTest::Next()
{
	Step++;
	Sub = 0;
	StepAge = 0.0;
}

void ADIScrapTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIScrapTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

int32 ADIScrapTest::Purse() const
{
	const UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	return C ? C->Purse() : 0;
}

FVector ADIScrapTest::SkipPoint(double X, double Y, double Z) const
{
	return Skip.IsValid() ? Skip->Home().TransformPosition(FVector(X, Y, Z)) : FVector::ZeroVector;
}

ADILoosePart* ADIScrapTest::SpawnPart(FName Part, float Kg, const FVector& At, FString& Why)
{
	UStaticMesh* Mesh = ADITruck::PartMeshOf(TEXT("Ranger"), Part.ToString());
	if (!Mesh)
	{
		Why = FString::Printf(TEXT("no Ranger %s mesh under /Game/Vehicles/Ranger (Tools/vehicles/ue_import_vehicles.py)"), *Part.ToString());
		return nullptr;
	}
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIScrapTestFloor), false, Player());
	const FVector Top = At + FVector(0, 0, 200);
	const float FloorZ = GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 600), ECC_Visibility, Q) ? float(Hit.ImpactPoint.Z) : float(At.Z);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADILoosePart* L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(FVector(At.X, At.Y, FloorZ + 5.f)), SP);
	if (!L)
	{
		Why = TEXT("couldn't spawn the loose part");
		return nullptr;
	}
	L->HostInit(TEXT("ranger"), Part, Mesh, Kg, DIWorkshopLook::Starting(Part, 0.7f));
	L->HostPutDown(FTransform(FRotator::ZeroRotator, FVector(At.X, At.Y, FloorZ)));
	return L;
}

bool ADIScrapTest::LookAt(const AActor* A, float Dist)
{
	ADICharacter* P = Player();
	if (!P || !A) return false;
	FVector Mid, Half;
	A->GetActorBounds(false, Mid, Half);
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	for (const FVector Dir : {FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0), FVector(-1, 0, 0)})
	{
		const FVector D = Skip.IsValid() ? Skip->Home().TransformVector(Dir) : Dir;
		const float Out = Dist + float(FMath::Max(Half.X, Half.Y));
		const FVector Stand(Mid.X + D.X * Out, Mid.Y + D.Y * Out, Mid.Z - Half.Z + HalfH + 2.f);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIScrapTestStand), false, P);
		if (GetWorld()->OverlapAnyTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfH - 5.f), Q)) continue;
		const FVector Eye = Stand + FVector(0, 0, HalfH * 0.8f);
		const FRotator Look = (Mid - Eye).Rotation();
		P->SetActorLocationAndRotation(Stand, FRotator(0.f, Look.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = P->GetController()) C->SetControlRotation(Look);
		return true;
	}
	return false;
}

void ADIScrapTest::StandInSkipFrame(const FVector& At, const FVector& LookAtPt)
{
	ADICharacter* P = Player();
	if (!P || !Skip.IsValid()) return;
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	FVector Stand = SkipPoint(At.X, At.Y, 0.0);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIScrapTestStand2), false, P);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Stand + FVector(0, 0, 200), Stand - FVector(0, 0, 400), ECC_Visibility, Q)) Stand.Z = Hit.ImpactPoint.Z;
	Stand.Z += HalfH + 2.f;
	const FVector Eye = Stand + FVector(0, 0, HalfH * 0.8f);
	const FRotator Look = (SkipPoint(LookAtPt.X, LookAtPt.Y, LookAtPt.Z) - Eye).Rotation();
	P->SetActorLocationAndRotation(Stand, FRotator(0.f, Look.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = P->GetController()) C->SetControlRotation(Look);
}

void ADIScrapTest::Tick(float DeltaSeconds)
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
	if (GetWorld()->GetTimeSeconds() > MostSeconds) return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
	ADICharacter* P = Player();
	UDIWorkshopHands* H = Hands();
	UDIScrapHands* SH = ScrapHands();
	ADIScrapSkip* S = Skip.Get();
	const DeadIronScrap::Tuning& T = ADIScrapSkip::Tune();
	FString Why;
	switch (Step)
	{
	case 0:   // skip
	{
		S = ADIScrapSkip::Find(this);
		if (!P || !H || !S || !SH || S->Home().GetLocation().IsNearlyZero())
		{
			if (StepAge > 30.0)
				Fail(TEXT("skip"), !S ? FString(TEXT("no skip in the world (no DIScrapSkip spot? Tools/shed/ue_shed.py)"))
				                     : !SH ? FString(TEXT("the player has no scrap hands")) : FString(TEXT("no player, or no workshop hands")));
			return;
		}
		Skip = S;
		HomeAt = S->GetActorLocation();
		if (!S->SkipMesh() || !S->SkipMesh()->GetStaticMesh()) return Fail(TEXT("skip"), TEXT("the skip has no model (/Game/Shed/Props/scrap_skip: Tools/shed/ue_shed.py)"));
		if (S->ContentsKg() > 0.0) return Fail(TEXT("skip"), FString::Printf(TEXT("not empty at the start (%.0f kg)"), S->ContentsKg()));
		if (FMath::Abs(S->GetActorRotation().Pitch) > 0.5 || FMath::Abs(S->GetActorRotation().Roll) > 0.5) return Fail(TEXT("skip"), TEXT("not level"));
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIScrapTestGround), false, S);
		const FVector Mid = SkipPoint(0, 0, 0);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Mid + FVector(0, 0, 300), Mid - FVector(0, 0, 300), ECC_WorldStatic, Q) && FMath::Abs(Hit.ImpactPoint.Z - Mid.Z) > 8.0)
			return Fail(TEXT("skip"), FString::Printf(TEXT("its bottom is %.0f cm off the ground under it"), Mid.Z - Hit.ImpactPoint.Z));
		Pass(FString::Printf(TEXT("skip (at %s, yaw %.0f, empty)"), *HomeAt.ToCompactString(), S->GetActorRotation().Yaw));
		Heavy = SpawnPart(TEXT("rearWingL"), 120.f, SkipPoint(T.Skip.Width * 0.5 + 400.0, 0, 0), Why);
		if (!Heavy.IsValid()) return Fail(TEXT("lying"), Why);
		Next();
		return;
	}
	case 1:   // lying: offered, asked, scrapped
	{
		ADILoosePart* L = Heavy.Get();
		if (!L) return Fail(TEXT("lying"), TEXT("the part went"));
		if (Sub == 0)
		{
			if (StepAge < 1.0) return;
			if (!LookAt(L, 120.f)) return Fail(TEXT("lying"), TEXT("no room to stand by the part"));
			Sub = 1;
			StepAge = 0.0;
			return;
		}
		if (Sub == 1)
		{
			if (StepAge < 0.5) return;
			if (!H->PromptNow().Contains(TEXT("scrap it")))
			{
				if (StepAge > 5.0) Fail(TEXT("lying"), FString::Printf(TEXT("looking at it, the prompt is \"%s\" (no scrap)"), *H->PromptNow()));
				return;
			}
			Tap(EDIKey::AltWork);
			Sub = 2;
			StepAge = 0.0;
			return;
		}
		if (Sub == 2)
		{
			if (StepAge < 1.0) return;
			if (S->InSkip(L)) return Fail(TEXT("lying"), TEXT("one right click scrapped it without asking"));
			if (!H->PromptNow().Contains(TEXT("again"))) return Fail(TEXT("lying"), FString::Printf(TEXT("after one right click the prompt is \"%s\""), *H->PromptNow()));
			Tap(EDIKey::AltWork);
			Sub = 3;
			StepAge = 0.0;
			return;
		}
		if (!S->InSkip(L))
		{
			if (StepAge > 4.0) Fail(TEXT("lying"), FString::Printf(TEXT("the second right click didn't put it in the skip (%s)"), SH ? *SH->LastSaid : TEXT("")));
			return;
		}
		Pass(TEXT("lying"));
		Sent.Add(L);
		Next();
		return;
	}
	case 2:   // landed and settled
	{
		ADILoosePart* L = Heavy.Get();
		const UStaticMeshComponent* M = L ? L->MeshComponent() : nullptr;
		if (!M) return Fail(TEXT("landed"), TEXT("the part went"));
		const bool bRest = M->IsSimulatingPhysics() && M->GetPhysicsLinearVelocity().Size() < 2.f;
		if (StepAge < 2.0 || (!bRest && StepAge < 8.0)) return;
		if (!M->IsSimulatingPhysics()) return Fail(TEXT("landed"), TEXT("it isn't a physical body in the skip"));
		if (!bRest) return Fail(TEXT("landed"), FString::Printf(TEXT("still moving after 8 s (%.0f cm/s)"), M->GetPhysicsLinearVelocity().Size()));
		const FVector C = S->Home().InverseTransformPosition(L->GetComponentsBoundingBox().GetCenter());
		if (!S->InSkip(L) || C.Z < T.Skip.Floor - 2.0)
			return Fail(TEXT("landed"), FString::Printf(TEXT("it settled at %s in the skip's frame (outside, or through its floor)"), *C.ToCompactString()));
		const int32 Want = DeadIronScrap::Pence(120.0, ADIScrapSkip::PerKg());
		if (FMath::Abs(S->ContentsKg() - 120.0) > 0.5 || S->ContentsPence() != Want)
			return Fail(TEXT("landed"), FString::Printf(TEXT("the skip counts %.0f kg, %d p (want 120 kg, %d p)"), S->ContentsKg(), S->ContentsPence(), Want));
		Pass(FString::Printf(TEXT("landed (%s in the skip's frame, %d p)"), *C.ToCompactString(), Want));
		Light = SpawnPart(TEXT("rearWingL"), 8.f, SkipPoint(T.Skip.Width * 0.5 + 400.0, 150.0, 0), Why);
		if (!Light.IsValid()) return Fail(TEXT("carried"), Why);
		Next();
		return;
	}
	case 3:   // carried: picked up, right click twice
	{
		ADILoosePart* L = Light.Get();
		if (!L) return Fail(TEXT("carried"), TEXT("the part went"));
		if (Sub == 0)
		{
			if (StepAge < 1.0) return;
			if (!LookAt(L, 110.f)) return Fail(TEXT("carried"), TEXT("no room to stand by the part"));
			Sub = 1;
			StepAge = 0.0;
			return;
		}
		if (Sub == 1)
		{
			if (StepAge < 0.5) return;
			Tap(EDIKey::Work);
			Sub = 2;
			StepAge = 0.0;
			return;
		}
		if (Sub == 2)
		{
			if (H->Carrying() != L)
			{
				if (StepAge > 3.0) Fail(TEXT("carried"), FString::Printf(TEXT("a left click didn't pick it up (prompt \"%s\")"), *H->PromptNow()));
				return;
			}
			if (StepAge < 1.0) return;
			if (!H->PromptNow().Contains(TEXT("scrap it"))) return Fail(TEXT("carried"), FString::Printf(TEXT("carrying it, the prompt is \"%s\" (no scrap)"), *H->PromptNow()));
			Tap(EDIKey::AltWork);
			Sub = 3;
			StepAge = 0.0;
			return;
		}
		if (Sub == 3)
		{
			if (StepAge < 1.0) return;
			if (H->Carrying() != L) return Fail(TEXT("carried"), TEXT("one right click took it out of the hands"));
			Tap(EDIKey::AltWork);
			Sub = 4;
			StepAge = 0.0;
			return;
		}
		if (!S->InSkip(L) || H->Carrying())
		{
			if (StepAge > 4.0) Fail(TEXT("carried"), FString::Printf(TEXT("not in the skip (in hand: %s; %s)"), H->Carrying() ? TEXT("yes") : TEXT("no"), SH ? *SH->LastSaid : TEXT("")));
			return;
		}
		if (StepAge < 3.0) return;
		if (!S->InSkip(Heavy.Get())) return Fail(TEXT("carried"), TEXT("the first part was knocked out of the skip"));
		Pass(FString::Printf(TEXT("carried (%.0f kg in the skip)"), S->ContentsKg()));
		Sent.Add(L);
		Next();
		return;
	}
	case 4:   // take out and back in
	{
		ADILoosePart* L = Light.Get();
		if (!L) return Fail(TEXT("takeout"), TEXT("the part went"));
		if (Sub == 0)
		{
			StandInSkipFrame(FVector(T.Skip.Width * 0.5 + 120.0, 0, 0), FVector(0, 0, T.Skip.Height));
			SH->ServerTakeOut(L);
			Sub = 1;
			StepAge = 0.0;
			return;
		}
		if (Sub == 1)
		{
			if (StepAge < 2.0) return;
			if (S->InSkip(L)) return Fail(TEXT("takeout"), FString::Printf(TEXT("still in the skip (%s)"), *SH->LastSaid));
			if (FVector::Dist2D(L->GetActorLocation(), S->GetActorLocation()) > T.Skip.Length) return Fail(TEXT("takeout"), TEXT("not put down beside the skip"));
			if (FMath::Abs(S->ContentsKg() - 120.0) > 0.5) return Fail(TEXT("takeout"), FString::Printf(TEXT("the skip still counts %.0f kg"), S->ContentsKg()));
			SH->ServerScrap(L);
			Sub = 2;
			StepAge = 0.0;
			return;
		}
		if (StepAge < 2.0) return;
		if (!S->InSkip(L)) return Fail(TEXT("takeout"), FString::Printf(TEXT("scrapped again, it isn't in the skip (%s)"), *SH->LastSaid));
		Pass(TEXT("takeout"));
		TooBigAt = SkipPoint(T.Skip.Width * 0.5 + 400.0, -150.0, 0);
		TooBig = SpawnPart(TEXT("rearWingL"), float(T.Skip.MostKg + 500.0), TooBigAt, Why);
		if (!TooBig.IsValid()) return Fail(TEXT("refuse"), Why);
		Next();
		return;
	}
	case 5:   // refuse
	{
		ADILoosePart* L = TooBig.Get();
		if (!L) return Fail(TEXT("refuse"), TEXT("the part went"));
		if (StepAge < 1.0) return;
		FString Words;
		if (S->HostScrap(L, P, Words)) return Fail(TEXT("refuse"), TEXT("a part heavier than the skip takes went in"));
		if (StepAge < 2.0) return;
		if (S->InSkip(L) || FVector::Dist2D(L->GetActorLocation(), TooBigAt) > 50.0) return Fail(TEXT("refuse"), TEXT("refused, it still moved"));
		Pass(FString::Printf(TEXT("refuse (\"%s\")"), *Words));
		L->Destroy();
		Next();
		return;
	}
	case 6:   // call
	{
		if (Sub == 0)
		{
			StandInSkipFrame(FVector(T.Skip.Width * 0.5 + 120.0, 0, 0), FVector(T.Skip.Width * 0.5, 0, T.Skip.Height * 0.6));
			Sub = 1;
			StepAge = 0.0;
			return;
		}
		if (Sub == 1)
		{
			if (StepAge < 0.5) return;
			if (SH->LookingAt() != S)
			{
				if (StepAge > 4.0) Fail(TEXT("call"), TEXT("looking at the skip's side, the scrap hands don't see it"));
				return;
			}
			Tap(EDIKey::Work);
			Sub = 2;
			StepAge = 0.0;
			return;
		}
		if (Sub == 2)
		{
			if (StepAge < 1.0) return;
			if (S->Busy()) return Fail(TEXT("call"), TEXT("one left click called the lorry without asking"));
			PurseAtCall = Purse();
			PenceAtCall = S->ContentsPence();
			OwedAtCall = S->HostOwed();
			PaidAtCall = S->HostPaid();
			Tap(EDIKey::Work);
			Sub = 3;
			StepAge = 0.0;
			return;
		}
		if (!S->Busy())
		{
			if (StepAge > 4.0) Fail(TEXT("call"), FString::Printf(TEXT("the second left click didn't call for it (%s)"), *SH->LastSaid));
			return;
		}
		FString Words;
		ADILoosePart* Extra = SpawnPart(TEXT("rearWingL"), 8.f, SkipPoint(T.Skip.Width * 0.5 + 400.0, -150.0, 0), Why);
		if (Extra && S->HostScrap(Extra, P, Words)) return Fail(TEXT("call"), TEXT("called for, the skip still took scrap"));
		if (Extra) Extra->Destroy();
		Pass(FString::Printf(TEXT("call (%d p in it)"), PenceAtCall));
		// Out of the lorry's way: 12 m off the skip's far side from its path.
		StandInSkipFrame(FVector(1200.0, 600.0, 0), FVector(0, 0, 100));
		Next();
		return;
	}
	case 7:   // lorry: comes, backs up, hooks, lifts, leaves
	{
		const DeadIronScrap::RunState& R = S->Now();
		bSawLorry |= R.bLorry && R.Phase == DeadIronScrap::EPhase::Coming;
		bSawBack |= R.Phase == DeadIronScrap::EPhase::Reversing;
		bSawHung |= R.Skip == DeadIronScrap::ESkipAt::Hung;
		bSawBed |= R.Skip == DeadIronScrap::ESkipAt::Bed;
		if (R.Skip == DeadIronScrap::ESkipAt::Hung && !bSawLocked)
			for (const TWeakObjectPtr<ADILoosePart>& L : Sent)
				if (L.IsValid() && S->Locked(L.Get())) bSawLocked = true;
		if (S->WaitedFor() > 20.0) return Fail(TEXT("lorry"), TEXT("it stood more than 20 s waiting for something in its way"));
		if (R.Phase != DeadIronScrap::EPhase::Gone)
		{
			if (StepAge > 300.0) Fail(TEXT("lorry"), FString::Printf(TEXT("not away after 300 s (phase %d)"), int32(R.Phase)));
			return;
		}
		if (!bSawLorry || !bSawBack || !bSawHung || !bSawBed || !bSawLocked)
			return Fail(TEXT("lorry"), FString::Printf(TEXT("seen: came %d, backed %d, hung %d, on its bed %d, parts riding %d"), bSawLorry, bSawBack, bSawHung, bSawBed, bSawLocked));
		Pass(FString::Printf(TEXT("lorry (away after %.0f s)"), StepAge));
		Next();
		return;
	}
	case 8:   // paid, parts gone
	{
		if (StepAge < 1.0) return;
		const int32 Due = PenceAtCall + OwedAtCall;
		const int32 Pounds = DeadIronScrap::PoundsPaid(Due);
		if (S->HostPaid() - PaidAtCall != Pounds || S->HostOwed() != Due - Pounds * 100)
			return Fail(TEXT("paid"), FString::Printf(TEXT("paid £%d with %d p on the slate (want £%d, %d p)"), S->HostPaid() - PaidAtCall, S->HostOwed(), Pounds, Due - Pounds * 100));
		if (Purse() - PurseAtCall < Pounds) return Fail(TEXT("paid"), FString::Printf(TEXT("the purse went up £%d (want £%d)"), Purse() - PurseAtCall, Pounds));
		for (const TWeakObjectPtr<ADILoosePart>& L : Sent)
			if (L.IsValid() && !L->IsActorBeingDestroyed()) return Fail(TEXT("paid"), FString::Printf(TEXT("the %s is still in the world"), *L->Label()));
		Pass(FString::Printf(TEXT("paid (£%d, %d p on the slate)"), Pounds, S->HostOwed()));
		// (Mr Hughes's yard's time off.)
		S->HostSkipAhead(FMath::Max(0.0, S->TheRun().GoneAt() + T.Away - S->RunSeconds() - 2.0));
		Next();
		return;
	}
	case 9:   // back on its spot, empty, taking scrap again
	{
		if (S->Busy())
		{
			if (S->WaitedFor() > 20.0) return Fail(TEXT("back"), TEXT("it stood more than 20 s waiting for something in its way"));
			if (StepAge > 300.0) Fail(TEXT("back"), TEXT("not done 300 s after coming back"));
			return;
		}
		if (FVector::Dist(S->GetActorLocation(), HomeAt) > 5.0)
			return Fail(TEXT("back"), FString::Printf(TEXT("set down %.0f cm off its spot"), FVector::Dist(S->GetActorLocation(), HomeAt)));
		if (S->ContentsKg() > 0.0) return Fail(TEXT("back"), FString::Printf(TEXT("not empty (%.0f kg)"), S->ContentsKg()));
		ADILoosePart* L = SpawnPart(TEXT("rearWingL"), 8.f, SkipPoint(T.Skip.Width * 0.5 + 400.0, 0, 0), Why);
		FString Words;
		if (!L || !S->HostScrap(L, P, Words)) return Fail(TEXT("back"), FString::Printf(TEXT("back, it takes no scrap (%s)"), *Words));
		Pass(TEXT("back"));
		Quit();
		return;
	}
	default: Quit(); return;
	}
}
