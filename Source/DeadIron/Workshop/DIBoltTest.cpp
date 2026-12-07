#include "Workshop/DIBoltTest.h"
#include "Vehicle/DIPartIds.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DIFallenBolt.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"

namespace DIBoltTestDetail
{
const TCHAR* TestTag = TEXT("bolts");
constexpr double MostSeconds = 240.0;
constexpr double GuestWaitSeconds = 120.0;

FName Un(const std::string& S) { return FName(UTF8_TO_TCHAR(S.c_str())); }
} // namespace DIBoltTestDetail
using namespace DIBoltTestDetail;

ADIBoltTest::ADIBoltTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetReplicates(false);
}

void ADIBoltTest::StartIfAsked(UWorld* World)
{
	if (!World) return;
	FString Value;
	const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("DIBoltTest")) || FParse::Value(FCommandLine::Get(), TEXT("-DIBoltTest="), Value);
	if (!bAsked) return;
	for (TActorIterator<ADIBoltTest> It(World); It; ++It) return;
	const EMode M = Value.Equals(TEXT("guest"), ESearchCase::IgnoreCase) ? EMode::Guest : (Value.Equals(TEXT("host"), ESearchCase::IgnoreCase) ? EMode::Host : EMode::Solo);
	// (A guest's copy runs on its own client world; a host's or a lone copy's on the server.)
	if ((M == EMode::Guest) != (World->GetNetMode() == NM_Client)) return;
	ADIBoltTest* T = World->SpawnActor<ADIBoltTest>();
	if (!T) return;
	T->Mode = M;
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: bolts %s"), M == EMode::Guest ? TEXT("guest") : (M == EMode::Host ? TEXT("host") : TEXT("solo")));
}

ADICharacter* ADIBoltTest::Player() const
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? Cast<ADICharacter>(PC->GetPawn()) : nullptr;
}

UDIWorkshopHands* ADIBoltTest::Hands() const
{
	ADICharacter* P = Player();
	return P ? P->FindComponentByClass<UDIWorkshopHands>() : nullptr;
}

UDITeardownComponent* ADIBoltTest::Teardown() const
{
	ADITruck* T = Truck.Get();
	return T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
}

void ADIBoltTest::WatchTurnWay(const UDIWorkshopHands* H)
{
	const UStaticMeshComponent* M = H ? H->TurnHeadMesh() : nullptr;
	if (!M || !M->IsVisible() || !H->TurnDrawn().IsOn())
	{
		bHavePrevTurn = false;
		return;
	}
	const FQuat Now = M->GetComponentQuat();
	if (bHavePrevTurn)
	{
		// The turn from last frame to this one, about the bolt's way out.
		FQuat D = Now * PrevTurnQ.Inverse();
		if (D.W < 0.f) D = FQuat(-D.X, -D.Y, -D.Z, -D.W);
		const FVector Out = H->TurnHeadOut().GetSafeNormal();
		TurnSeen += 2.0 * FMath::Atan2(double(FVector::DotProduct(FVector(D.X, D.Y, D.Z), Out)), double(D.W));
	}
	PrevTurnQ = Now;
	bHavePrevTurn = true;
}

void ADIBoltTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADIBoltTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADIBoltTest::Quit()
{
	if (bDone) return;
	bDone = true;
	for (EDIKey K : Held.Array()) Key(K, false);
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADIBoltTest::Next()
{
	Step++;
	Sub = 0;
	StepAge = 0.0;
	bTapped = false;
}

void ADIBoltTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!PC || !Bound.IsValid()) return;
	PC->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIBoltTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

int32 ADIBoltTest::HeadsWanted() const
{
	const UDITeardownComponent* Td = Teardown();
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	if (!R) return 0;
	int32 N = 0;
	for (const DeadIronWorkshop::Place& P : R->Places)
	{
		if (P.Bolts.empty() || P.Fixing == DeadIronWorkshop::EFixing::Hand || P.Drawn == DeadIronWorkshop::EDrawn::Wheel) continue;
		const FName Id = Un(P.Id);
		if (Td->IsGone(Id) || !Td->MeshOf(Id)) continue;
		const int32 Count = FMath::Min(int32(P.Bolts.size()), 31);
		N += FMath::CountBits(uint64(uint32(((1 << Count) - 1) & ~Td->BoltsOut(Id))));
	}
	return N;
}

bool ADIBoltTest::StandOff(const FVector& At, float Dist)
{
	ADICharacter* P = Player();
	ADITruck* T = Truck.Get();
	if (!P || !T) return false;
	const float HalfH = P->GetCapsuleComponent() ? P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBoltStand), false, P);
	FVector Out = At - T->GetActorLocation();
	Out.Z = 0.f;
	Out = Out.GetSafeNormal();
	if (Out.IsNearlyZero()) Out = T->GetActorRightVector();
	for (const float Extra : {0.f, 30.f, 60.f, 100.f})
	{
		const FVector Ahead = At + Out * (Dist + Extra);
		FHitResult Hit;
		const FVector Top(Ahead.X, Ahead.Y, At.Z + 150.f);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 500), ECC_Visibility, Q)) continue;
		const FVector Stand(Ahead.X, Ahead.Y, Hit.ImpactPoint.Z + HalfH + 2.f);
		if (GetWorld()->OverlapAnyTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, HalfH - 5.f), Q)) continue;
		P->SetActorLocationAndRotation(Stand, FRotator(0.f, (At - Stand).Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (APlayerController* PC = Cast<APlayerController>(P->GetController()))
			PC->SetControlRotation((At - (Stand + FVector(0.f, 0.f, P->BaseEyeHeight))).Rotation());
		return true;
	}
	return false;
}

bool ADIBoltTest::FindBolt(FString& Why)
{
	ADICharacter* P = Player();
	ADITruck* T = Truck.Get();
	UDITeardownComponent* Td = Teardown();
	if (!P || !T || !Td || !Td->Reg())
	{
		Why = TEXT("her teardown isn't ready");
		return false;
	}
	for (const DeadIronWorkshop::BoltMark& M : Td->Workable(DeadIronWorkshop::ETool::Spanner))
	{
		if (M.bOut || M.bSlack) continue;
		const FName N = Un(M.Place);
		const DeadIronWorkshop::Place* Pl = Td->Reg()->Find(M.Place);
		UStaticMeshComponent* Mesh = Td->MeshOf(N);
		if (!Pl || !Mesh || Pl->Wheel >= 0 || DeadIronWorkshop::SpecTorque(*Pl) <= 0.0) continue;
		const FVector At = DIPartShapes::BoltWorld(Td->Kind(), *Pl, M.Bolt, Mesh);
		for (const float Dist : {70.f, 100.f, 140.f})
		{
			if (!StandOff(At, Dist)) continue;
			const FVector Eye = P->GetActorLocation() + FVector(0.f, 0.f, P->BaseEyeHeight);
			const FVector Dir = (At - Eye).GetSafeNormal();
			double D = 0;
			if (Td->PartAt(Eye, Dir, UDIWorkshopHands::Reach, D) != N || Td->BoltNear(N, Eye, Dir, 8.0) != M.Bolt) continue;
			Part = N;
			Bolt = M.Bolt;
			Spec = DeadIronWorkshop::SpecTorque(*Pl);
			return true;
		}
	}
	Why = TEXT("no bolt of hers that is in could be stood at and seen");
	return false;
}

bool ADIBoltTest::ReAim(FString& Why)
{
	ADICharacter* P = Player();
	UDITeardownComponent* Td = Teardown();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	const DeadIronWorkshop::Place* Pl = Td && Td->Reg() ? Td->Reg()->Find(DIPartIds::Std(Part)) : nullptr;
	UStaticMeshComponent* M = Td ? Td->MeshOf(Part) : nullptr;
	if (!PC || !Pl || !M)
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

bool ADIBoltTest::TakeOffAPart(FString& Why)
{
	UDITeardownComponent* Td = Teardown();
	UDIWorkshopHands* H = Hands();
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	if (!R || !H)
	{
		Why = TEXT("her teardown or the hands aren't ready");
		return false;
	}
	const FString BoltsIn = UTF8_TO_TCHAR(DeadIronWorkshop::RefusalText(DeadIronWorkshop::ERefusal::BoltsIn));
	for (const DeadIronWorkshop::Place& Pl : R->Places)
	{
		const FName N = Un(Pl.Id);
		if (Pl.Wheel >= 0 || Pl.Bolts.empty() || Pl.Fixing == DeadIronWorkshop::EFixing::Hand || Pl.Mass > DeadIronWorkshop::Tuning().OneHand || Pl.Mass < 2.0) continue;
		if (Td->IsGone(N) || !Td->MeshOf(N) || N == Part) continue;
		// Held on by its fixings and nothing else.
		const FString Was = Td->TakeOffRefusal(N, false);
		if (!Was.IsEmpty() && !Was.StartsWith(BoltsIn)) continue;
		const DeadIronWorkshop::ETool Tool = DeadIronWorkshop::ToolFor(Pl);
		for (int32 B = 0; B < int32(Pl.Bolts.size()); ++B) Td->HostTurnBolt(N, B, true, Tool);
		ADILoosePart* L = nullptr;
		if (!Td->HostTakeOff(N, false, L).IsEmpty() || !L) continue;
		// In the player's hands, as their click would (stood next to it first: the host wants them near).
		if (!StandOff(L->GetActorLocation(), 90.f)) continue;
		H->ServerPickUp(L);
		if (H->Carrying() != L) continue;
		FitPart = N;
		Loose = L;
		return true;
	}
	Why = TEXT("none of her light parts came off by hand once their bolts were out");
	return false;
}

void ADIBoltTest::Tick(float DeltaSeconds)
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
	if (GetWorld()->GetTimeSeconds() > MostSeconds + (Mode == EMode::Host ? GuestWaitSeconds : 0.0))
	{
		if (Mode == EMode::Guest)
		{
			const UDITeardownComponent* Td = Teardown();
			return Fail(TEXT("time"), FString::Printf(TEXT("not all seen in %.0f s (heads %d: %d drawn here of %d wanted; turn %d, fall %d, doup %d)"), MostSeconds, bSeenHeads,
				Td ? Td->BoltHeadsDrawn() : -1, HeadsWanted(), bSeenTurn, bSeenFall, bSeenDoUp));
		}
		if (Step >= 9) return Quit();   // (done; the guest never left)
		return Fail(TEXT("time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), MostSeconds, Step));
	}
	if (Mode == EMode::Guest) GuestWatch();
	else HostSteps();
}

void ADIBoltTest::HostSteps()
{
	ADICharacter* P = Player();
	UDIWorkshopHands* H = Hands();
	UDITeardownComponent* Td = Teardown();
	switch (Step)
	{
	case 0:   // settle, then a Ranger to the bay (a guest first, if one is coming)
	{
		if (StepAge < 2.0 || !P || !H) return;
		if (Mode == EMode::Host && GetWorld()->GetGameState() && GetWorld()->GetGameState()->PlayerArray.Num() < 2 && StepAge < 60.0) return;
		FString Why;
		Truck = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), P, &Why);
		if (!Truck.IsValid()) return Fail(TEXT("heads"), TEXT("no Ranger to try: ") + Why);
		Next();
		return;
	}
	case 1:   // heads: one on every bolt and screw of hers that is in
	{
		// (She settles; her model is built. With a guest, long enough for her to reach the guest too: in b26
		// the guest's copy of her came 5 s after she stood, as the host's bolt was already turning.)
		if (StepAge < (Mode == EMode::Host ? 12.0 : 6.0)) return;
		if (!Td) return Fail(TEXT("heads"), TEXT("she has no teardown"));
		if (!DIBoltLook::Model(DIBoltLook::EModel::BoltHead) || !DIBoltLook::Model(DIBoltLook::EModel::Bolt))
			return Fail(TEXT("heads"), TEXT("SM_BoltHead / SM_Bolt not under /Game/Workshop (Tools/ue_build_workshop.py: bolts)"));
		const int32 Want = HeadsWanted(), Drawn = Td->BoltHeadsDrawn();
		if (Want <= 0) return Fail(TEXT("heads"), TEXT("none of her bolts are in?"));
		if (Drawn != Want) return Fail(TEXT("heads"), FString::Printf(TEXT("%d heads drawn, %d bolts and screws in"), Drawn, Want));
		Pass(FString::Printf(TEXT("heads (%d)"), Drawn));
		Tap(EDIKey::Hot2);
		Next();
		return;
	}
	case 2:   // aim: the wrench, stood at a bolt of hers that's in; her part glows
	{
		if (StepAge < 1.5) return;
		if (!bTapped)
		{
			FString Why;
			if (!FindBolt(Why)) return Fail(TEXT("aim"), Why);
			bTapped = true;
			StepAge = 1.5;
			return;
		}
		if (StepAge < 2.5) return;
		FString Why;
		if (!ReAim(Why)) return Fail(TEXT("aim"), Why);
		if (StepAge < 3.0) return;
		if (H->Tool() != EDIWorkTool::Spanner) return Fail(TEXT("aim"), TEXT("key 2 didn't put the torque wrench in the hands"));
		if (H->AimedBolt() != Bolt) return Fail(TEXT("aim"), FString::Printf(TEXT("the wrench points at bolt %d, not %d"), H->AimedBolt(), Bolt));
		if (!H->PartGlowShown()) return Fail(TEXT("aim"), TEXT("her part doesn't glow (M_FitGlow imported? Tools/ue_build_workshop.py)"));
		Pass(FString::Printf(TEXT("aim (%s bolt %d, glows)"), *Part.ToString(), Bolt));
		HeadsWas = Td->BoltHeadsDrawn();
		FTransform Seat;
		uint8 HeadM = 0, LooseM = 0;
		if (!Td->BoltSeat(Part, Bolt, Seat, HeadM, LooseM)) return Fail(TEXT("aim"), TEXT("no seat for the bolt"));
		SeatAt = Seat.GetLocation();
		Next();
		return;
	}
	case 3:   // turn: left mouse held, the bolt turning out of its hole
	{
		if (!bTapped)
		{
			bTapped = true;
			MostLift = 0.f;
			TurnSeen = 0.0;
			bHavePrevTurn = false;
			Key(EDIKey::Work, true);
			return;
		}
		WatchTurnWay(H);
		if (const UStaticMeshComponent* M = H->TurnHeadMesh(); M && M->IsVisible() && H->TurnDrawn().IsOn() && H->TurnDrawn().Bolt == Bolt)
		{
			bSawTurn = true;
			MostLift = FMath::Max(MostLift, float(FVector::Dist(M->GetComponentLocation(), SeatAt)));
			if (Td->BoltHeadsDrawn() == HeadsWas - 1) bSawHidden = true;
		}
		const bool bOut = (Td->BoltsOut(Part) >> Bolt) & 1;
		if (!bOut && StepAge < Td->BoltTime() * 3.0 + 2.0) return;
		Key(EDIKey::Work, false);
		if (!bOut) return Fail(TEXT("turn"), FString::Printf(TEXT("held %.1f s and the bolt didn't come out"), StepAge));
		if (!bSawTurn) return Fail(TEXT("turn"), TEXT("the bolt was never drawn turning"));
		if (MostLift < 0.8f) return Fail(TEXT("turn"), FString::Printf(TEXT("it rose only %.2f cm out of its hole"), MostLift));
		if (!bSawHidden) return Fail(TEXT("turn"), TEXT("its head wasn't left out of the heads while it turned"));
		if (TurnSeen > -0.5) return Fail(TEXT("turn"), FString::Printf(TEXT("undoing, it turned %.0f degrees clockwise as seen at its head (wanted anticlockwise)"), FMath::RadiansToDegrees(TurnSeen)));
		Pass(FString::Printf(TEXT("turn (rose %.1f cm, %.0f degrees anticlockwise)"), MostLift, -FMath::RadiansToDegrees(TurnSeen)));
		Next();
		return;
	}
	case 4:   // fall: it drops and comes to rest
	{
		if (!Dropped.IsValid()) Dropped = Td->FallenFrom(Part, Bolt);
		ADIFallenBolt* B = Dropped.Get();
		if (!B)
		{
			if (StepAge < 1.5) return;
			return Fail(TEXT("fall"), TEXT("no bolt dropped from its hole"));
		}
		if (!B->IsResting())
		{
			if (StepAge < 10.0) return;
			return Fail(TEXT("fall"), FString::Printf(TEXT("still falling after 10 s, %.0f cm below its hole"), SeatAt.Z - B->GetActorLocation().Z));
		}
		const double Below = SeatAt.Z - B->GetActorLocation().Z;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBoltRest), false, B);
		const FVector At = B->GetActorLocation();
		const bool bOnSomething = GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 5), At - FVector(0, 0, 25), ECC_WorldStatic, Q);
		if (Below < 5.0) return Fail(TEXT("fall"), FString::Printf(TEXT("it rests only %.1f cm below its hole"), Below));
		if (!bOnSomething) return Fail(TEXT("fall"), TEXT("it rests on nothing (no floor within 25 cm under it)"));
		if (Td->BoltHeadsDrawn() != HeadsWas - 1) return Fail(TEXT("fall"), FString::Printf(TEXT("%d heads drawn, wanted %d"), Td->BoltHeadsDrawn(), HeadsWas - 1));
		const UStaticMesh* M = B->FindComponentByClass<UStaticMeshComponent>() ? B->FindComponentByClass<UStaticMeshComponent>()->GetStaticMesh() : nullptr;
		Pass(FString::Printf(TEXT("fall (%s, at rest %.0f cm below its hole, after %.1f s)"), M ? *M->GetName() : TEXT("?"), Below, StepAge));
		Next();
		return;
	}
	case 5:   // doup: right mouse held at its torque
	{
		if (StepAge < 1.0) return;
		if (!bTapped)
		{
			FString Why;
			if (!ReAim(Why)) return Fail(TEXT("doup"), Why);
			bTapped = true;
			StepAge = 1.0;
			TurnSeen = 0.0;
			bHavePrevTurn = false;
			H->Torque.Set(Spec);
			Key(EDIKey::AltWork, true);
			return;
		}
		WatchTurnWay(H);
		const bool bIn = !((Td->BoltsOut(Part) >> Bolt) & 1);
		if (!bIn && StepAge < 1.0 + Td->BoltTime() * 3.0 + 2.0) return;
		if (StepAge < 1.0 + Td->BoltTime() + 0.6) return;   // (the head drawn again once the turn has ended)
		Key(EDIKey::AltWork, false);
		if (!bIn) return Fail(TEXT("doup"), TEXT("held and the bolt didn't go in"));
		if (Dropped.IsValid()) return Fail(TEXT("doup"), TEXT("the bolt that fell still lies on the floor"));
		if (Td->BoltHeadsDrawn() != HeadsWas) return Fail(TEXT("doup"), FString::Printf(TEXT("%d heads drawn, wanted %d"), Td->BoltHeadsDrawn(), HeadsWas));
		if (TurnSeen < 0.5) return Fail(TEXT("doup"), FString::Printf(TEXT("doing up, it turned %.0f degrees anticlockwise as seen at its head (wanted clockwise)"), -FMath::RadiansToDegrees(TurnSeen)));
		Pass(FString::Printf(TEXT("doup (%.0f degrees clockwise)"), FMath::RadiansToDegrees(TurnSeen)));
		Tap(EDIKey::Hot1);
		Next();
		return;
	}
	case 6:   // fitspot: a light part carried; far off, nothing; near its place, it glows
	{
		if (StepAge < 1.0) return;
		if (!bTapped)
		{
			FString Why;
			if (!TakeOffAPart(Why)) return Fail(TEXT("fitspot"), Why);
			bTapped = true;
			StepAge = 1.0;
			return;
		}
		if (StepAge < 2.0) return;
		if (H->Tool() != EDIWorkTool::Hands) return Fail(TEXT("fitspot"), TEXT("key 1 didn't empty the hands"));
		const FTransform Place = Td->PlaceTransform(FitPart);
		if (Sub == 0)
		{
			if (!StandOff(Place.GetLocation(), 900.f)) return Fail(TEXT("fitspot"), TEXT("nowhere to stand 9 m off her"));
			Sub = 1;
			StepAge = 2.0;
			return;
		}
		if (StepAge < 3.0) return;
		if (Sub == 1)
		{
			if (H->FitSpotShown()) return Fail(TEXT("fitspot"), FString::Printf(TEXT("its place glows from %.0f cm away"), FVector::Dist(P->GetActorLocation(), Place.GetLocation())));
			if (!StandOff(Place.GetLocation(), 110.f)) return Fail(TEXT("fitspot"), TEXT("nowhere to stand next to her"));
			Sub = 2;
			StepAge = 2.0;
			return;
		}
		if (!H->FitSpotShown()) return Fail(TEXT("fitspot"), FString::Printf(TEXT("its place doesn't glow from %.0f cm (M_FitGlow imported?)"), FVector::Dist(P->GetActorLocation(), Place.GetLocation())));
		if (H->FitTarget() != Td) return Fail(TEXT("fitspot"), TEXT("it glows on another truck"));
		const UStaticMeshComponent* G = H->GlowMesh();
		if (!G || FVector::Dist(G->GetComponentLocation(), Place.GetLocation()) > 2.0)
			return Fail(TEXT("fitspot"), TEXT("the glow isn't where the part goes"));
		Pass(FString::Printf(TEXT("fitspot (%s: none at 9 m, glows at %.0f cm)"), *FitPart.ToString(), FVector::Dist(P->GetActorLocation(), Place.GetLocation())));
		Next();
		return;
	}
	case 7:   // fit: a click puts it on
	{
		if (!bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Work);
			return;
		}
		if (StepAge < 1.5) return;
		if (Td->IsGone(FitPart)) return Fail(TEXT("fit"), FString::Printf(TEXT("a click at its glowing place didn't put the %s on"), *FitPart.ToString()));
		if (H->Carrying()) return Fail(TEXT("fit"), TEXT("still carrying it"));
		Pass(FString::Printf(TEXT("fit (%s on)"), *FitPart.ToString()));
		Next();
		return;
	}
	case 8:   // a guest watching: give them a moment, then wait for them to go
	{
		if (Mode != EMode::Host) return Quit();
		if (StepAge < 3.0) return;
		Next();
		return;
	}
	case 9:
	{
		const AGameStateBase* GS = GetWorld()->GetGameState();
		if (GS && GS->PlayerArray.Num() > 1 && StepAge < GuestWaitSeconds) return;
		return Quit();
	}
	default: return;
	}
}

void ADIBoltTest::GuestWatch()
{
	if (StepAge < 2.0) return;
	const ADICharacter* Me = Player();
	if (!Truck.IsValid())
		for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
			if (const UDITeardownComponent* C = It->FindComponentByClass<UDITeardownComponent>(); C && C->Kind().ToString().Equals(TEXT("ranger"), ESearchCase::IgnoreCase))
			{
				Truck = *It;
				break;
			}
	UDITeardownComponent* Td = Teardown();
	if (!Td) return;
	// Her heads, here too (once her model is built and her bolt lists have come).
	if (!bSeenHeads && Td->BoltHeadsDrawn() > 0 && Td->BoltHeadsDrawn() >= HeadsWanted() - 1)
	{
		bSeenHeads = true;
		Pass(FString::Printf(TEXT("heads (%d drawn here)"), Td->BoltHeadsDrawn()));
	}
	else if (!bSeenHeads && FMath::Fmod(StepAge, 20.0) < GetWorld()->GetDeltaSeconds())
	{
		UE_LOG(LogDeadIron, Warning, TEXT("bolts guest: %d heads drawn here, %d wanted"), Td->BoltHeadsDrawn(), HeadsWanted());
	}
	// The host's player's bolt, turning, as drawn here.
	for (TActorIterator<ADICharacter> It(GetWorld()); It && !bSeenTurn; ++It)
	{
		if (*It == Me) continue;
		const UDIWorkshopHands* H = It->FindComponentByClass<UDIWorkshopHands>();
		const UStaticMeshComponent* M = H ? H->TurnHeadMesh() : nullptr;
		if (!H || !M || !M->IsVisible() || !H->TurnDrawn().IsOn() || H->TurnDrawnDone() < 0.3f) continue;
		bSeenTurn = true;
		Pass(FString::Printf(TEXT("seeturn (%s bolt %d, %.0f%% through)"), *H->TurnDrawn().Part.ToString(), int32(H->TurnDrawn().Bolt), H->TurnDrawnDone() * 100.f));
	}
	// A bolt dropped here, at rest; then gone once done back up.
	if (!bSeenFall)
		for (TActorIterator<ADIFallenBolt> It(GetWorld()); It; ++It)
			if (It->IsResting())
			{
				bSeenFall = true;
				Dropped = *It;
				Pass(TEXT("seefall"));
				break;
			}
	if (bSeenFall && !bSeenDoUp && !Dropped.IsValid())
	{
		bSeenDoUp = true;
		Pass(TEXT("seedoup"));
	}
	if (bSeenHeads && bSeenTurn && bSeenFall && bSeenDoUp) Quit();
}
