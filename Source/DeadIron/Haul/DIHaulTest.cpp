#include "Haul/DIHaulTest.h"

#include "Camera/CameraActor.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIFixComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Haul/DIHaulSubsystem.h"
#include "Haul/DITruckRamps.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Recovery/DIRecoveryState.h"
#include "Vehicle/DITruckPhysics.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Trailer/DITrailerSubsystem.h"
#include "Sim/Recovery/Recovery.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckPhysics.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DITeardownComponent.h"

namespace DIHaulTestDetail
{
const FName Ramps(TEXT("upg_hydraulicRamps"));
const FName RearWinch(TEXT("upg_rearWinch"));
// How far behind the ramps' foot the Ranger's nose stands (m: the rails take her within 1.6 m).
constexpr double Gap = 0.8;
} // namespace DIHaulTestDetail

using namespace DIHaulTestDetail;

ADIHaulTest::ADIHaulTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIHaulTest::StartIfAsked(UWorld* World)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("DIHaulTest"))) return;
	if (!World || World->GetNetMode() == NM_Client || TActorIterator<ADIHaulTest>(World)) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	World->SpawnActor<ADIHaulTest>(ADIHaulTest::StaticClass(), FTransform::Identity, P);
}

void ADIHaulTest::Pass(const FString& What) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS haul:%s"), *What); }

// (hook-held) What the Carrier's body touches, as Chaos sees it, since the last call: each pair, its points, how
// deep, which way.
static void SayContacts(const TCHAR* When)
{
	TMap<FString, DITruckPhysics::FContactSeen> Seen;
	DITruckPhysics::TakeContacts(Seen);
	FString S;
	for (const TPair<FString, DITruckPhysics::FContactSeen>& P : Seen)
		S += FString::Printf(TEXT(" [%s: %d pts (%d off), deepest %.1f cm, normal %s]"), *P.Key, P.Value.Points, P.Value.Disabled,
			-P.Value.MinSeparationCm, *P.Value.Normal.ToCompactString());
	UE_LOG(LogDeadIron, Display, TEXT("haul test: Carrier's contacts %s:%s"), When, S.IsEmpty() ? TEXT(" none") : *S);
}

void ADIHaulTest::Fail(const FString& What, const FString& Why)
{
	DITruckPhysics::WatchContacts(nullptr);
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED haul:%s: %s"), *What, *Why);
	Quit();
}

void ADIHaulTest::Quit()
{
	Step = 1000;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIHaulTest::Drive(ADITruck* T, float Throttle, float Brake, bool bHandbrake, bool bStarter, bool bClimb)
{
	if (!T) return;
	FDITruckControls C;
	C.bMaster = true;
	C.bStarter = bStarter;
	C.Throttle = Throttle;
	C.Brake = Brake;
	// (Cranked in neutral: in gear her starter doesn't turn her, as the drive test starts its trucks.)
	C.Gear = bStarter || Throttle <= 0.f ? 0 : 1;
	// (Up a lorry's ramps as a driver would take them: low range, four-wheel drive, the diffs locked. In
	// high range a Scout got 35 cm up the Carrier's and stalled, 9 Dec.)
	C.Range = bClimb ? 0 : 1;
	C.bFourWD = bClimb;
	C.bDiffLock = bClimb;
	C.bHandbrake = bHandbrake;
	T->HostSetControls(C);
}

bool ADIHaulTest::StandLorry(const FVector& Around)
{
	return StandKind(TEXT("carrier"), Around, Lorry);
}

bool ADIHaulTest::StandKind(FName Kind, const FVector& Around, TWeakObjectPtr<ADITruck>& Out)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks) return false;
	for (; Tried < 72; ++Tried)
	{
		const int32 R = Tried / 12, I = Tried % 12;
		const float Yaw = I * 30.f;
		const FVector At = Around + FRotator(0.f, Yaw + 90.f, 0.f).Vector() * (1500.f + R * 800.f);
		if (!Trucks->ClearFor(Kind, At, Yaw)) continue;
		Out = Trucks->Spawn(Kind, At + FVector(0, 0, 50.f), Yaw);
		if (Out.IsValid())
		{
			++Tried;
			return true;
		}
	}
	return false;
}

bool ADIHaulTest::StandDead()
{
	// The Ranger square behind her, her front axle Gap m behind the foot of the (hydraulic) ramps.
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	ADITruck* L = Lorry.Get();
	const DeadIronSim::TruckSim* D = Trucks ? Trucks->SimOf(TEXT("ranger")) : nullptr;
	const DeadIronSim::HaulSpec* H = Haul && L ? Haul->KindHaul(L->Kind) : nullptr;
	if (!L || !D || !H) return false;
	DeadIronSim::DeckSpec Deck = H->Deck;
	Deck.RampLength += 1.2; // (the hydraulic ramps' row: deck.rampLength add 1.2)
	const double Z = Deck.FootZ() + Gap - (D->Spec().Front.Z - D->Kit().Com.z);
	const FVector At = L->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(DeadIronSim::V3(0, 0, Z)));
	// (Spawn's and ClearFor's yaw is where her NOSE heads, Unreal's +X turned by it: Vehicle/DITruckFrame
	// SimYawOf. Her actor's nose is its -Y, so the Carrier's nose heads her actor's yaw less 90. Given the
	// Carrier's actor yaw, the Ranger stood square across her: 0.9.0 to 0.11.0, haul:taken, her leading axle
	// 1.6 m to the side of the ramps and out of line, dragged round them.)
	const float Yaw = float(FRotator::NormalizeAxis(L->GetActorRotation().Yaw - 90.f));
	if (!Trucks->ClearFor(TEXT("ranger"), At, Yaw)) return false;
	Dead = Trucks->Spawn(TEXT("ranger"), At + FVector(0, 0, 50.f), Yaw);
	if (!Dead.IsValid()) return false;
	DeadAt = At;
	bDeadLetOff = false;
	bHookHeld = false;
	UE_LOG(LogDeadIron, Display, TEXT("haul test: a Carrier at %s, a Ranger behind her at %s"), *L->GetActorLocation().ToString(), *At.ToString());
	return true;
}

bool ADIHaulTest::Heal(ADITruck* T)
{
	UDIFixComponent* F = T ? T->FindComponentByClass<UDIFixComponent>() : nullptr;
	if (!F) return false;
	if (!T->Tags.Contains(TEXT("DIHaulHealed")))
	{
		T->Tags.Add(TEXT("DIHaulHealed"));
		UE_LOG(LogDeadIron, Display, TEXT("haul test: %s made healthy: %s"), *T->GetName(), *F->HostDeal(TEXT("healthy")));
	}
	return true;
}

bool ADIHaulTest::RunUp(ADITruck* T, double In, float Throttle, bool bClimb)
{
	const bool bRunning = T && T->SimState() && T->SimState()->Engine.Running;
	const bool bCrank = !bRunning && FMath::Fmod(In, 1.5) < 1.0;
	Drive(T, bRunning ? Throttle : 0.f, 0.f, !bRunning, bCrank, bClimb);
	return bRunning;
}

void ADIHaulTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Step >= 1000) return;
	if (Age > 900.0) { Fail(TEXT("time"), FString::Printf(TEXT("stuck at step %d after 15 minutes"), Step)); return; }
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	const double In = Age - StepAt;
	ADITruck* L = Lorry.Get();
	ADITruck* D = Dead.Get();
	UDIHaulSubsystem* Haul = UDIHaulSubsystem::Get(this);
	UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
	if (Step > 1 && (!L || !D)) { Fail(TEXT("trucks"), TEXT("a truck went")); return; }
	switch (Step)
	{
	case 0:
		if (In < 10.0 || !Me || !Haul || !Rec) return;
		if (!StandLorry(Me->GetActorLocation())) { Fail(TEXT("stand"), TEXT("nowhere clear for a Carrier with a Ranger behind her")); return; }
		Next();
		return;
	case 1:
		// (Her sim placed her: her frame says where behind her is.)
		if (!L) { Fail(TEXT("stand"), TEXT("the Carrier went")); return; }
		if (In < 2.0 || !L->SimState()) return;
		if (!StandDead())
		{
			L->Destroy();
			Step = 0;
			StepAt = Age - 10.0;
			return;
		}
		Next();
		return;
	case 2:
	{
		UDITeardownComponent* Tear = L->FindComponentByClass<UDITeardownComponent>();
		if (In < 3.0 || !L->SimState() || !D->SimState() || !Tear || !Tear->HasStarted())
		{
			if (In > 30.0) Fail(TEXT("stand"), TEXT("the trucks weren't ready after 30 s"));
			return;
		}
		if (!UDITruckRamps::Of(L)) { Fail(TEXT("ramps"), TEXT("the Carrier has no ramps")); return; }
		if (UDITruckRamps::Of(D)) { Fail(TEXT("ramps"), TEXT("the Ranger has ramps")); return; }
		Pass(TEXT("ramps"));
		Tear->HostPutOn(Ramps);
		// The Ranger dead: out of gear, her engine never started; her handbrake on (a crew's chocks) until her
		// winding starts, so she doesn't roll off down any slope while the ramps come down and the hook goes on
		// (0.9.0 and 0.10.0: haul:taken, she was dragged in from wherever she had rolled to, missed the ramps'
		// foot and was pulled round the Carrier's tail and along her side).
		// (No one sits in either: their controls are set as the host would apply a driver's.)
		FDITruckControls DC;
		DC.bHandbrake = true;
		DC.Gear = 0;
		D->HostSetControls(DC);
		LorryControls = FDITruckControls();
		LorryControls.bMaster = true;
		LorryControls.bStarter = true;
		L->HostSetControls(LorryControls);
		Next();
		return;
	}
	case 3:
	{
		const DeadIronSim::HaulSpec* H = Haul->HaulFor(L);
		if (!L->SimState()->Engine.Running || !H || !H->Deck.Powered)
		{
			if (In > 30.0) Fail(TEXT("start"), FString::Printf(TEXT("after 30 s: engine %s, hydraulic ramps %s"), L->SimState()->Engine.Running ? TEXT("running") : TEXT("not running"), H && H->Deck.Powered ? TEXT("on") : TEXT("not on her deck")));
			return;
		}
		Pass(FString::Printf(TEXT("start ramps %.2f m"), H->Deck.RampLength));
		LorryControls.bStarter = false;
		LorryControls.HandThrottle = 0.6f;
		L->HostSetControls(LorryControls);
		const FString Why = Haul->HostToggleRamps(L);
		if (!Why.IsEmpty()) { Fail(TEXT("ramps-down"), Why); return; }
		Next();
		return;
	}
	case 4:
		if (Haul->RampsOpen(L) < 1.0)
		{
			if (In > 8.0) Fail(TEXT("ramps-down"), FString::Printf(TEXT("hydraulic ramps %.0f %% down after 8 s"), Haul->RampsOpen(L) * 100.0));
			return;
		}
		Pass(FString::Printf(TEXT("ramps-down in %.1f s"), In));
		Next();
		return;
	case 5:
	{
		// Her winch hook taken from its rest and put on the Ranger's front tow point.
		if (!Me) return;
		FVector Rest, Tow;
		const DeadIronSim::RecoverySpec* S = Rec->SpecFor(D);
		const int32 Point = S ? S->Point("front") : -1;
		if (!Rec->HookRest(L, Rest) || Point < 0 || !Rec->TowPoint(D, Point, Tow)) { Fail(TEXT("hook"), TEXT("no hook rest or tow point")); return; }
		FString Why;
		if (!bHookHeld)
		{
			// (Before the take: a second watched, so a creep of her own shows apart from what the take does.)
			if (!bPreWatched)
			{
				bPreWatched = true;
				PreFrom = L->GetActorLocation();
				DITruckPhysics::WatchContacts(L);
				return;
			}
			if (In < 1.0) return;
			UE_LOG(LogDeadIron, Display, TEXT("haul test: before the take the Carrier moved %.1f cm in %.1f s, at %.1f cm/s; handbrake %s, gear %d, hand throttle %.2f, engine %s"),
				FVector::Dist2D(L->GetActorLocation(), PreFrom), In, L->GetVelocity().Size(), LorryControls.bHandbrake ? TEXT("on") : TEXT("off"),
				int32(LorryControls.Gear), LorryControls.HandThrottle, L->SimState()->Engine.Running ? TEXT("running") : TEXT("off"));
			SayContacts(TEXT("before the take"));
			Me->TeleportTo(Rest + FVector(0, 0, 60.f), Me->GetActorRotation());
			bNoTake = FParse::Param(FCommandLine::Get(), TEXT("DIHaulNoTake"));
			if (bNoTake)
			{
				UE_LOG(LogDeadIron, Display, TEXT("haul test: -DIHaulNoTake: her hook left on its rest, the player stood by it"));
			}
			else if (!Rec->HostTakeHook(Me, L, &Why)) { Fail(TEXT("hook"), TEXT("couldn't take her hook: ") + Why); return; }
			bHookHeld = true;
			HeldFrom = L->GetActorLocation();
			HeldAt = In;
			SaidAt = In;
			return;
		}
		// Held in hand at its rest for 3 s, the line from her fairlead to the hand laid out by Chaos: she stays
		// where she is (0.13.0 playtest: "physics issue when i picked up winch from Lomond carrier"; the line's
		// beads laid inside her deck shoved her).
		{
			const double Moved = FVector::Dist2D(L->GetActorLocation(), HeldFrom);
			if (In - SaidAt >= 0.5 || Moved > 10.0)
			{
				SaidAt = In;
				UE_LOG(LogDeadIron, Display, TEXT("haul test: %.1f s held: the Carrier %.1f cm from where she stood, %.1f cm/s"), In - HeldAt, Moved, L->GetVelocity().Size());
				SayContacts(*FString::Printf(TEXT("%.1f s held"), In - HeldAt));
			}
			if (Moved > 10.0) { Fail(TEXT("hook-held"), FString::Printf(TEXT("the Carrier moved %.0f cm while its winch hook was held in hand by its rest%s"), Moved, bNoTake ? TEXT(" (not taken: -DIHaulNoTake)") : TEXT(""))); return; }
			if (In - HeldAt < 3.0) return;
			DITruckPhysics::WatchContacts(nullptr);
			Pass(FString::Printf(TEXT("hook-held (Carrier moved %.1f cm in 3 s)"), Moved));
			if (bNoTake) { Fail(TEXT("hook"), TEXT("not taken (-DIHaulNoTake): the run stops here")); return; }
		}
		Me->TeleportTo(Tow + FVector(0, 0, 60.f) + (Tow - L->GetActorLocation()).GetSafeNormal2D() * 120.f, Me->GetActorRotation());
		FDIHookTarget To;
		To.Truck = D;
		To.Point = Point;
		if (!Rec->HostAttachHook(Me, To, &Why)) { Fail(TEXT("hook"), TEXT("couldn't hook the Ranger: ") + Why); return; }
		Pass(TEXT("hook"));
		Next();
		return;
	}
	case 6:
	{
		// Wound in (the lever held in, as at her control box).
		DeadIronSim::RecoveryWorld* RW = Rec->World();
		const int32 Slot = Rec->SlotOf(L);
		DeadIronSim::WinchState* Wn = RW && Slot >= 0 ? RW->Winch(Slot) : nullptr;
		if (!Wn) { Fail(TEXT("wind"), TEXT("no winch")); return; }
		if (!bDeadLetOff)
		{
			// Her handbrake off now (the chocks out), so the winch can pull her up the rails.
			bDeadLetOff = true;
			FDITruckControls DC;
			DC.bHandbrake = false;
			DC.Gear = 0;
			D->HostSetControls(DC);
			const double Drift = FVector::Dist2D(D->GetActorLocation(), DeadAt) / 100.0;
			UE_LOG(LogDeadIron, Display, TEXT("haul test: the Ranger is %.2f m from where she was stood as the winding starts"), Drift);
			if (Drift > 0.5) { Fail(TEXT("taken"), FString::Printf(TEXT("the Ranger moved %.2f m from where she was stood, her handbrake on, before the winding started"), Drift)); return; }
			// Square behind her, nose to her tail: her nose (actor -Y) along the Carrier's.
			const FVector NoseD = D->GetActorQuat().RotateVector(FVector(0, -1, 0)).GetSafeNormal2D();
			const FVector NoseL = L->GetActorQuat().RotateVector(FVector(0, -1, 0)).GetSafeNormal2D();
			const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(FVector::DotProduct(NoseD, NoseL)), -1.f, 1.f)));
			if (Off > 10.f) { Fail(TEXT("taken"), FString::Printf(TEXT("the Ranger stands %.0f degrees out of line with the Carrier as the winding starts"), Off)); return; }
			Haul->TakeEvents();   // (what the deck did before the winding isn't this step's)
		}
		Wn->Lever = 1;
		// (The deck's own word for a truck at the foot it won't take: a Refused event's reason.)
		for (const DeadIronSim::DeckEvent& Ev : Haul->TakeEvents())
			if (Ev.Kind == DeadIronSim::EDeckEvent::Refused) Refused = UTF8_TO_TCHAR(Ev.Why.c_str());
		if (StartWhy.IsEmpty() && In > 0.5 && !Haul->CarriedOn(D))
		{
			// Half a second into the winding, where she was stood: why the rails haven't her yet.
			StartWhy = Haul->WhyNotTaken(L);
			UE_LOG(LogDeadIron, Display, TEXT("haul test: half a second into the winding the rails haven't her: %s"), *StartWhy);
		}
		if (!Haul->CarriedOn(D))
		{
			if (In > 30.0)
				Fail(TEXT("taken"), FString::Printf(TEXT("the rails didn't take the Ranger in 30 s of winding (she is %.2f m from where she was stood): now %s; half a second in, %s; the deck's last refusal: %s"),
					FVector::Dist2D(D->GetActorLocation(), DeadAt) / 100.0, *Haul->WhyNotTaken(L), StartWhy.IsEmpty() ? TEXT("-") : *StartWhy,
					Refused.IsEmpty() ? TEXT("none") : *Refused));
			return;
		}
		if (Haul->CarriedOn(D) != L) { Fail(TEXT("taken"), TEXT("taken by another truck")); return; }
		Pass(FString::Printf(TEXT("taken after %.1f s"), In));
		Next();
		return;
	}
	case 7:
	{
		DeadIronSim::RecoveryWorld* RW = Rec->World();
		const int32 Slot = Rec->SlotOf(L);
		DeadIronSim::WinchState* Wn = RW && Slot >= 0 ? RW->Winch(Slot) : nullptr;
		if (Wn) Wn->Lever = 1;
		if (!Haul->CarriedOn(D)) { Fail(TEXT("home"), TEXT("let go on the way up")); return; }
		if (In >= NextWind)
		{
			// (Where the deck has her and where she is drawn: held kinematic on the deck, the two are one.)
			NextWind = In + 3.0;
			const FVector SimAt = D->SimState() ? DITruckFrame::ToUnreal(D->SimState()->Pos) : FVector::ZeroVector;
			UE_LOG(LogDeadIron, Display, TEXT("haul test: winding %.1f s: she is drawn at %s, her sim at %s, %s, %s; the Carrier at %s turned %s at %.0f cm/s"), In,
				*D->GetActorLocation().ToCompactString(), *SimAt.ToCompactString(), D->UsesPhysicsBody() ? TEXT("simulating") : TEXT("not simulating"),
				D->OnDeck() ? TEXT("held on the deck") : TEXT("not held"), *L->GetActorLocation().ToCompactString(), *L->GetActorRotation().ToCompactString(), L->GetVelocity().Size());
			// What the Carrier's body met since the last line, and the outside pulls on her now (the deck's
			// loads, the winch's): what moves her while she is meant to stand.
			TMap<FString, DITruckPhysics::FContactSeen> Met;
			DITruckPhysics::TakeContacts(Met);
			for (const TPair<FString, DITruckPhysics::FContactSeen>& Hit : Met)
				UE_LOG(LogDeadIron, Display, TEXT("haul test:   the Carrier met %s: %d points (%d switched off), deepest %.1f cm, normal %s, at %s in her frame (cm)"), *Hit.Key,
					Hit.Value.Points, Hit.Value.Disabled, Hit.Value.MinSeparationCm, *Hit.Value.Normal.ToCompactString(), *Hit.Value.Where.ToCompactString());
			DITruckPhysics::WatchContacts(L);
			if (const DeadIronSim::TruckState* Ls = L->SimState())
				for (const DeadIronSim::OutsideForce& Pl : Ls->Pulls)
					UE_LOG(LogDeadIron, Display, TEXT("haul test:   a pull on the Carrier: %.0f N (%.0f, %.0f, %.0f) at (%.2f, %.2f, %.2f) m"), Pl.F.Length(), Pl.F.x, Pl.F.y, Pl.F.z, Pl.At.x, Pl.At.y, Pl.At.z);
			if (const DeadIronSim::WinchState* Wd = Wn) { UE_LOG(LogDeadIron, Display, TEXT("haul test:   her winch: tension %.0f N, cable %.2f m, %s"), Wd->Tension, Wd->Cable, Wd->Slack ? TEXT("slack (the deck moves her)") : TEXT("pulling")); }
		}
		if (!Haul->IsHome(D))
		{
			if (In > 120.0) Fail(TEXT("home"), TEXT("not home after 2 minutes of winding"));
			return;
		}
		if (Wn) Wn->Lever = 0;
		// On her deck: her wheels well above the ground the Carrier stands on.
		const double Up = (D->GetActorLocation().Z - L->GetActorLocation().Z) / 100.0;
		Pass(FString::Printf(TEXT("home after %.1f s, her middle %.2f m above the Carrier's"), In, Up));
		if (Up < 0.3) { Fail(TEXT("on-deck"), FString::Printf(TEXT("her middle only %.2f m above the Carrier's"), Up)); return; }
		Pass(TEXT("on-deck"));
		const FString Why = Haul->HostToggleRamps(L);
		if (!Why.IsEmpty()) { Fail(TEXT("ramps-up"), Why); return; }
		Next();
		return;
	}
	case 8:
		if (Haul->RampsOpen(L) > 0.0)
		{
			if (In > 8.0) Fail(TEXT("ramps-up"), TEXT("the ramps didn't fold up"));
			return;
		}
		if (!Haul->IsHome(D)) { Fail(TEXT("ramps-up"), TEXT("she left the deck as the ramps folded")); return; }
		Pass(TEXT("ramps-up"));
		{
			// A picture from beside her tail, looking along her deck.
			const FVector Side = L->GetActorQuat().RotateVector(FVector(1, 0, 0));
			const FVector Tail = L->GetActorQuat().RotateVector(FVector(0, 1, 0));
			const FVector From = L->GetActorLocation() + Side * 900.f + Tail * 700.f + FVector(0, 0, 350.f);
			if (!Cam) Cam = W->SpawnActor<ACameraActor>(From, (L->GetActorLocation() - From).Rotation());
			if (PC && Cam) PC->SetViewTargetWithBlend(Cam, 0.f);
		}
		Next();
		return;
	case 9:
	{
		// How the Carrier stands with her home and the ramps up, every half second, against the ground under
		// her (9 Dec: the lorry leant 12.9 deg, past her handbrake's 12, 3.7 s after home, and she slid off).
		if (In >= NextLean)
		{
			NextLean = In + 0.5;
			const FRotator R = L->GetActorRotation();
			const double Lean = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(L->GetActorUpVector().Z, -1.0, 1.0)));
			FHitResult G;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIHaulTestGround), false, L);
			Q.AddIgnoredActor(D);
			double Slope = -1;
			if (W->LineTraceSingleByChannel(G, L->GetActorLocation() + FVector(0, 0, 50), L->GetActorLocation() - FVector(0, 0, 800), ECC_Visibility, Q))
				Slope = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(G.ImpactNormal.Z, -1.0, 1.0)));
			const UPrimitiveComponent* B = Cast<UPrimitiveComponent>(L->GetRootComponent());
			UE_LOG(LogDeadIron, Display, TEXT("haul test: %.1f s after ramps-up: the Carrier pitch %.1f roll %.1f (leans %.1f deg; ground %.1f deg), %.0f cm/s, %s, %s; the Ranger %s"),
				In, R.Pitch, R.Roll, Lean, Slope, B ? B->GetPhysicsLinearVelocity().Size() : 0.0, L->bResting ? TEXT("resting") : TEXT("awake"),
				L->SimState() && L->SimState()->Handbrake ? TEXT("handbrake on") : TEXT("handbrake off"), Haul->IsHome(D) ? TEXT("home") : TEXT("NOT home"));
		}
		if (In < 6.0) return;
		if (!Haul->IsHome(D)) { Fail(TEXT("stays-home"), TEXT("she left the deck after the ramps folded (see the 'after ramps-up' lines)")); return; }
		Pass(TEXT("stays-home (6 s with her ramps up)"));
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("haul_home.png"), false, false);
		Next();
		return;
	}
	case 10:
	{
		// (V5) The Sixty low trailer: stood on clear ground near the player, a trailer with a deck.
		if (In < 2.0) return;
		if (!Me || !StandKind(TEXT("sixty"), Me->GetActorLocation(), Sixty)) { Fail(TEXT("sixty"), TEXT("nowhere clear for a Sixty")); return; }
		Next();
		return;
	}
	case 11:
	{
		ADITruck* S = Sixty.Get();
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
		if (!S) { Fail(TEXT("sixty"), TEXT("the Sixty went")); return; }
		if (In < 3.0 || !S->SimState()) return;
		const DeadIronSim::HitchSpec* Hs = Trucks ? Trucks->HitchOf(S->Kind) : nullptr;
		const DeadIronSim::HaulSpec* H = Haul->KindHaul(S->Kind);
		if (!Hs || !Hs->IsTrailer || Hs->Ball) { Fail(TEXT("sixty"), TEXT("she isn't a drawbar trailer")); return; }
		if (!H || !H->Deck.Has || !UDITruckRamps::Of(S)) { Fail(TEXT("sixty"), TEXT("she has no deck or ramps")); return; }
		const int32 Slot = Rec->SlotOf(S);
		if (Slot < 0 || !Rec->World() || Rec->World()->DrumSpeed(Slot) != 0.0) { Fail(TEXT("sixty"), TEXT("her winch isn't wound off a tug")); return; }
		Pass(TEXT("sixty"));
		const FString Why = Haul->HostToggleRamps(S);
		if (!Why.IsEmpty()) { Fail(TEXT("sixty-ramps"), Why); return; }
		Next();
		return;
	}
	case 12:
	{
		ADITruck* S = Sixty.Get();
		if (!S) { Fail(TEXT("sixty-ramps"), TEXT("the Sixty went")); return; }
		if (Haul->RampsOpen(S) < 1.0)
		{
			if (In > 20.0) Fail(TEXT("sixty-ramps"), FString::Printf(TEXT("her ramps %.0f %% down after 20 s"), Haul->RampsOpen(S) * 100.0));
			return;
		}
		// Her ramps' foot 8.2 m behind her middle, on the ground.
		const UDITruckRamps* R = UDITruckRamps::Of(S);
		const FVector Foot = R ? R->FootAt() : FVector::ZeroVector;
		const double Back = FVector::Dist2D(Foot, S->GetActorLocation()) / 100.0;
		Pass(FString::Printf(TEXT("sixty-ramps down in %.1f s, foot %.1f m from her middle"), In, Back));
		const FVector Side = S->GetActorQuat().RotateVector(FVector(1, 0, 0));
		const FVector Tail = S->GetActorQuat().RotateVector(FVector(0, 1, 0));
		const FVector From = S->GetActorLocation() + Side * 1000.f + Tail * 900.f + FVector(0, 0, 400.f);
		if (Cam) Cam->SetActorLocationAndRotation(From, (S->GetActorLocation() - From).Rotation());
		Next();
		return;
	}
	case 13:
		if (In < 2.0) return;
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("haul_sixty.png"), false, false);
		Step = 50;   // (the drive-up, then back to the rear winch)
		StepAt = Age;
		return;
	case 50:
		// A second Carrier on clear ground, her ramps let down.
		if (In < 2.0) return;
		if (!Me || !StandKind(TEXT("carrier"), Me->GetActorLocation(), Lorry2)) { Fail(TEXT("drive-up"), TEXT("nowhere clear for a second Carrier")); return; }
		Next();
		return;
	case 51:
	{
		ADITruck* C2 = Lorry2.Get();
		if (!C2) { Fail(TEXT("drive-up"), TEXT("the second Carrier went")); return; }
		if (In < 3.0) return;
		const FString Why = Haul->HostToggleRamps(C2);
		if (!Why.IsEmpty()) { Fail(TEXT("drive-up"), TEXT("her ramps wouldn't go down: ") + Why); return; }
		Next();
		return;
	}
	case 52:
	{
		ADITruck* C2 = Lorry2.Get();
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
		const UDITruckRamps* R = C2 ? UDITruckRamps::Of(C2) : nullptr;
		if (!C2 || !R || !Trucks) { Fail(TEXT("drive-up"), TEXT("the second Carrier went")); return; }
		if (Haul->RampsOpen(C2) < 1.0)
		{
			if (In > 30.0) Fail(TEXT("drive-up"), FString::Printf(TEXT("her ramps %.0f %% down after 30 s"), Haul->RampsOpen(C2) * 100.0));
			return;
		}
		if (In < 1.0) return;
		// A Scout 5 m back from their foot, square to her, nose to them.
		UpFoot = R->FootAt();
		UpDir = (C2->GetActorLocation() - UpFoot).GetSafeNormal2D();
		const FVector At = UpFoot - UpDir * 500.f;
		// (Spawn's yaw is where her nose heads: DITruckFrame SimYawOf.)
		Climber = Trucks->Spawn(TEXT("scout"), At + FVector(0, 0, 60.f), float(UpDir.Rotation().Yaw));
		if (!Climber.IsValid()) { Fail(TEXT("drive-up"), TEXT("couldn't stand a Scout behind her ramps")); return; }
		UE_LOG(LogDeadIron, Display, TEXT("haul test: drive-up: ramps' foot %s, a Scout at %s heading %s"), *UpFoot.ToString(), *At.ToString(), *UpDir.ToString());
		if (Cam)
		{
			const FVector Side(-UpDir.Y, UpDir.X, 0.f);
			const FVector From = UpFoot + Side * 900.f - UpDir * 300.f + FVector(0, 0, 300.f);
			Cam->SetActorLocationAndRotation(From, (UpFoot - From).Rotation());
		}
		Next();
		return;
	}
	case 53:
	{
		ADITruck* S = Climber.Get();
		if (!S) { Fail(TEXT("drive-up"), TEXT("the Scout went")); return; }
		Drive(S, 0.f, 0.f, true, false);
		// She is dealt a condition as found (she may not start): this is about the ramps, so she is made
		// healthy first, as the water test makes its Ranger (the first run: her engine never ran).
		if (!bClimberHealed)
			if (UDIFixComponent* F = S->FindComponentByClass<UDIFixComponent>())
			{
				bClimberHealed = true;
				UE_LOG(LogDeadIron, Display, TEXT("haul test: drive-up: the Scout made healthy: %s"), *F->HostDeal(TEXT("healthy")));
				StepAt = Age;
				return;
			}
		if (In < 4.0) return;
		if (!bClimberHealed) { Fail(TEXT("drive-up"), TEXT("the Scout has no fix component to make her healthy")); return; }
		UpZ0 = S->GetActorLocation().Z;
		UpBestAlong = -1e9;
		UpBestRise = 0;
		Next();
		return;
	}
	case 54:
	{
		ADITruck* S = Climber.Get();
		if (!S || !S->SimState()) { Fail(TEXT("drive-up"), TEXT("the Scout went")); return; }
		const bool bRunning = S->SimState()->Engine.Running;
		// (Cranked in bursts, as a driver does: a second on, half a second off.)
		const bool bCrank = !bRunning && FMath::Fmod(In, 1.5) < 1.0;
		Drive(S, bRunning ? 0.8f : 0.f, 0.f, !bRunning, bCrank, true);
		if (In > 30.0 && !bUpWatched)
		{
			bUpWatched = true;
			DITruckPhysics::TakeContacts(UpSeenDiscard);
			DITruckPhysics::WatchContacts(S);
		}
		const FVector P = S->GetActorLocation();
		const double Along = FVector::DotProduct(P - UpFoot, UpDir);
		const double Rise = P.Z - UpZ0;
		UpBestAlong = FMath::Max(UpBestAlong, Along);
		UpBestRise = FMath::Max(UpBestRise, Rise);
		const FString Seen = FString::Printf(TEXT("her middle %.0f cm past the ramps' foot, %.0f cm up (best %.0f cm up), %.2f m/s at %.0f rpm, gear %d range %d"), Along, Rise, UpBestRise,
			S->SimState()->Speed, S->SimState()->Engine.Rpm, int32(S->SimState()->Gear), int32(S->SimState()->Range));
		if (Along > 200.0 && Rise > 25.0)
		{
			DITruckPhysics::WatchContacts(nullptr);
			Pass(TEXT("drive-up (") + Seen + FString::Printf(TEXT(", %.1f s)"), In));
			Next();
			return;
		}
		if (Along > 150.0 && UpBestRise < 10.0) { Drive(S, 0.f, 1.f, true, false); Fail(TEXT("drive-up"), TEXT("she drove through the ramps: ") + Seen); return; }
		if (In > 40.0)
		{
			// (Each wheel: on something or not, its load, spin against the ground, sunk and how soft, to tell a
			// wheel spinning on the rails or in the mud behind them from one held by her body on something.)
			FString Wheels;
			for (const DeadIronSim::WheelState& Wh : S->SimState()->Wheels)
				Wheels += FString::Printf(TEXT(" [%s %.0f N, slip %.2f m/s, sunk %.0f cm, soft %.2f]"), Wh.Contact ? TEXT("on") : TEXT("off"), Wh.Load, Wh.Slip, Wh.Sink * 100.0, Wh.Soft);
			UE_LOG(LogDeadIron, Display, TEXT("haul test: drive-up stalled: wheels%s; clutch %.2f, engine torque %.0f N m"), *Wheels, S->SimState()->Engine.Clutch, S->SimState()->Engine.Torque);
			// What her body touched in the last few seconds of trying (watched from 30 s on).
			TMap<FString, DITruckPhysics::FContactSeen> Met;
			DITruckPhysics::TakeContacts(Met);
			DITruckPhysics::WatchContacts(nullptr);
			for (const TPair<FString, DITruckPhysics::FContactSeen>& Hit : Met)
				UE_LOG(LogDeadIron, Display, TEXT("haul test: drive-up: her body met %s: %d points (%d switched off), deepest %.1f cm, normal %s, at %s in her frame (cm)"), *Hit.Key,
					Hit.Value.Points, Hit.Value.Disabled, Hit.Value.MinSeparationCm, *Hit.Value.Normal.ToCompactString(), *Hit.Value.Where.ToCompactString());
			if (Met.IsEmpty()) { UE_LOG(LogDeadIron, Display, TEXT("haul test: drive-up: her body met nothing in Chaos")); }
			// Which of the lorry's shapes she is against (welded into the lorry's body, they all report as its root):
			// every shape of hers with physics near each point met on the lorry, in the lorry's frame.
			if (ADITruck* Lo = Lorry2.Get())
				for (const TPair<FString, DITruckPhysics::FContactSeen>& Hit : Met)
				{
					if (!Hit.Key.StartsWith(Lo->GetName())) continue;
					const FVector World = S->GetActorTransform().TransformPosition(Hit.Value.Where);
					const FVector InLorry = Lo->GetActorTransform().InverseTransformPosition(World);
					UE_LOG(LogDeadIron, Display, TEXT("haul test: drive-up: on the lorry at %s in its frame (cm); the ramps' foot at %s"), *InLorry.ToCompactString(),
						*Lo->GetActorTransform().InverseTransformPosition(UpFoot).ToCompactString());
					TArray<UPrimitiveComponent*> Prims;
					Lo->GetComponents<UPrimitiveComponent>(Prims);
					for (const UPrimitiveComponent* Pc : Prims)
					{
						if (!Pc || Pc->GetCollisionEnabled() != ECollisionEnabled::QueryAndPhysics) continue;
						const FBox B = Pc->Bounds.GetBox();
						if (B.ComputeSquaredDistanceToPoint(World) > FMath::Square(15.0)) continue;
						UE_LOG(LogDeadIron, Display, TEXT("haul test: drive-up:   near it: %s (%s), %s..%s in the lorry's frame"), *Pc->GetName(), *Pc->GetClass()->GetName(),
							*Lo->GetActorTransform().InverseTransformPosition(B.Min).ToCompactString(), *Lo->GetActorTransform().InverseTransformPosition(B.Max).ToCompactString());
					}
				}
		}
		if (In > 40.0) { Drive(S, 0.f, 1.f, true, false); Fail(TEXT("drive-up"), FString::Printf(TEXT("not up them after 40 s (engine %s): "), bRunning ? TEXT("running") : TEXT("not running")) + Seen); return; }
		return;
	}
	case 55:
	{
		// She is stopped and both go; on to the rear winch.
		if (ADITruck* S = Climber.Get()) Drive(S, 0.f, 1.f, true, false);
		if (In < 1.0) return;
		if (Climber.IsValid()) Climber->Destroy();
		if (Lorry2.IsValid()) Lorry2->Destroy();
		Step = 60;   // (the car transporter, then back to the rear winch)
		StepAt = Age;
		return;
	}
	case 60:
		// A Scout on clear ground: the car transporter's tug.
		if (In < 2.0) return;
		if (!Me || !StandKind(TEXT("scout"), Me->GetActorLocation(), CarTug)) { Fail(TEXT("car-hitched"), TEXT("nowhere clear for a Scout")); return; }
		Next();
		return;
	case 61:
	{
		ADITruck* Tg = CarTug.Get();
		if (!Tg) { Fail(TEXT("car-hitched"), TEXT("the Scout went")); return; }
		if (In < 3.0 || !Tg->SimState() || !Heal(Tg)) return;
		Drive(Tg, 0.f, 1.f, true, false);
		UDITrailerSubsystem* TS = UDITrailerSubsystem::Get(this);
		CarTrailer = TS ? TS->HostStandHitched(Tg, TEXT("cartrailer")) : nullptr;
		if (!CarTrailer.IsValid())
		{
			// (Something behind this Scout, the Sixty's ramps or the estate's own: another spot, as a player
			// would back up somewhere with room. 15 Dec: stood beside instead, it never coupled.)
			Tg->Destroy();
			CarTug.Reset();
			if (++CarSpots >= 6) { Fail(TEXT("car-hitched"), TEXT("no room behind a Scout for the car transporter in 6 spots")); return; }
			Step = 60;
			StepAt = Age;
			return;
		}
		Next();
		return;
	}
	case 62:
	{
		ADITruck* Tg = CarTug.Get();
		ADITruck* Ct = CarTrailer.Get();
		UDITrailerSubsystem* TS = UDITrailerSubsystem::Get(this);
		if (!Tg || !Ct || !TS) { Fail(TEXT("car-hitched"), TEXT("a truck went")); return; }
		if (!TS->IsHitched(Ct))
		{
			if (In > 10.0) Fail(TEXT("car-hitched"), TEXT("not coupled to the Scout's towbar after 10 s"));
			return;
		}
		if (In < 3.0) return;
		Pass(TEXT("car-hitched"));
		if (const UStaticMeshComponent* Bed = Ct->PartMesh(TEXT("bed"))) CarBedLevel = Bed->GetRelativeRotation().Quaternion();
		const FString Why = Haul->HostToggleRamps(Ct);
		if (!Why.IsEmpty()) { Fail(TEXT("car-tilt"), TEXT("its bed wouldn't tip: ") + Why); return; }
		Next();
		return;
	}
	case 63:
	{
		ADITruck* Ct = CarTrailer.Get();
		const UDITruckRamps* R = Ct ? UDITruckRamps::Of(Ct) : nullptr;
		const DeadIronSim::HaulSpec* H = Ct ? Haul->KindHaul(Ct->Kind) : nullptr;
		if (!Ct || !R || !H) { Fail(TEXT("car-tilt"), TEXT("the trailer or its bed went")); return; }
		if (Haul->RampsOpen(Ct) < 1.0)
		{
			if (In > 30.0) Fail(TEXT("car-tilt"), FString::Printf(TEXT("its bed %.0f %% down after 30 s"), Haul->RampsOpen(Ct) * 100.0));
			return;
		}
		if (In < 1.0) return;
		// Its bed's plate drawn at the deck's tilt: the bed part's up against the trailer's.
		const UStaticMeshComponent* Bed = Ct->PartMesh(TEXT("bed"));
		if (!Bed) { Fail(TEXT("car-tilt"), TEXT("it has no bed part")); return; }
		// (Its turn in the trailer since it was level: the bed's relative rotation against its level one.)
		const FQuat Turn = Bed->GetRelativeRotation().Quaternion() * CarBedLevel.Inverse();
		const double Drawn = FMath::RadiansToDegrees(Turn.GetAngle());
		const double Want = H->Deck.TiltDeg(1.0);
		UE_LOG(LogDeadIron, Display, TEXT("haul test: car-tilt: bed drawn turned %.1f deg (deck %.1f) about %s"), Drawn, Want, *Turn.GetRotationAxis().ToCompactString());
		if (FMath::Abs(Drawn - Want) > 2.0) { Fail(TEXT("car-tilt"), FString::Printf(TEXT("its bed drawn turned %.1f deg, its deck %.1f"), Drawn, Want)); return; }
		Pass(FString::Printf(TEXT("car-tilt (%.1f deg in %.1f s)"), Drawn, In));
		// A second Scout 5 m back from the skids' foot, square to it, nose to them.
		UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
		CarFoot = R->FootAt();
		CarDir = (Ct->GetActorLocation() - CarFoot).GetSafeNormal2D();
		const FVector At = CarFoot - CarDir * 500.f;
		CarLoad = Trucks ? Trucks->Spawn(TEXT("scout"), At + FVector(0, 0, 60.f), float(CarDir.Rotation().Yaw)) : nullptr;
		if (!CarLoad.IsValid()) { Fail(TEXT("car-drive-on"), TEXT("couldn't stand a Scout behind its skids")); return; }
		if (Cam)
		{
			const FVector Across(-CarDir.Y, CarDir.X, 0.f);
			const FVector From = CarFoot + Across * 800.f - CarDir * 200.f + FVector(0, 0, 300.f);
			Cam->SetActorLocationAndRotation(From, (Ct->GetActorLocation() - From).Rotation());
		}
		Next();
		return;
	}
	case 64:
	{
		ADITruck* S = CarLoad.Get();
		if (!S) { Fail(TEXT("car-drive-on"), TEXT("the Scout went")); return; }
		Drive(S, 0.f, 0.f, true, false);
		if (In < 3.0 || !S->SimState() || !Heal(S)) return;
		CarZ0 = S->GetActorLocation().Z;
		CarBestRise = 0;
		bCarStopping = false;
		Next();
		return;
	}
	case 65:
	{
		ADITruck* S = CarLoad.Get();
		ADITruck* Ct = CarTrailer.Get();
		if (!S || !Ct || !S->SimState()) { Fail(TEXT("car-drive-on"), TEXT("a truck went")); return; }
		const FVector P = S->GetActorLocation();
		const double Along = FVector::DotProduct(P - CarFoot, CarDir);
		const double Rise = P.Z - CarZ0;
		CarBestRise = FMath::Max(CarBestRise, Rise);
		const FString Seen = FString::Printf(TEXT("its middle %.0f cm past the skids' foot, %.0f cm up, %.2f m/s"), Along, Rise, S->SimState()->Speed);
		// Up the skids gently, stopped with its middle about 3.8 m up the bed (both axles on the plate, its nose
		// clear of the winch post), handbrake on.
		if (Along > 380.0) bCarStopping = true;
		if (bCarStopping) Drive(S, 0.f, 1.f, true, false);
		else RunUp(S, In, 0.45f, true);
		// (Once a second: its wheels and the bed's boxes, to see why a car stays low. 15 Dec: 19 cm up 4 m past the foot.)
		if (FMath::FloorToInt(In) != CarLogged)
		{
			CarLogged = FMath::FloorToInt(In);
			FString Wheels;
			for (const DeadIronSim::WheelState& Wh : S->SimState()->Wheels)
				Wheels += FString::Printf(TEXT(" [%s%s len %.2f load %.0f]"), Wh.Contact ? TEXT("on") : TEXT("off"), Wh.OnMade ? TEXT(" made") : TEXT(""), Wh.Length, Wh.Load);
			const UDITruckRamps* R = UDITruckRamps::Of(Ct);
			UE_LOG(LogDeadIron, Display, TEXT("haul test: car-drive-on %d s: %s at %s pitch %.1f; wheels%s; bed %s"), CarLogged, *Seen, *P.ToCompactString(),
				S->GetActorRotation().Pitch, *Wheels, R ? *R->DescribeDecks() : TEXT("none"));
		}
		if (Along > 150.0 && CarBestRise < 10.0) { Drive(S, 0.f, 1.f, true, false); Fail(TEXT("car-drive-on"), TEXT("it drove through the bed: ") + Seen); return; }
		if (Haul->CarriedOn(S) == Ct)
		{
			Pass(TEXT("car-drive-on (") + Seen + FString::Printf(TEXT(", %.1f s)"), In));
			Next();
			return;
		}
		if (In > 50.0) { Fail(TEXT("car-drive-on"), TEXT("the bed didn't take it after 50 s: ") + Seen + TEXT("; ") + Haul->WhyNotTaken(Ct)); return; }
		return;
	}
	case 66:
	{
		ADITruck* S = CarLoad.Get();
		if (!S) { Fail(TEXT("car-straps"), TEXT("the Scout went")); return; }
		if (In < 1.0) return;
		for (int32 w = 0; w < 4; w++)
		{
			const FString Why = Haul->HostStrap(S, w, true);
			if (!Why.IsEmpty()) { Fail(TEXT("car-straps"), FString::Printf(TEXT("wheel %d: %s"), w, *Why)); return; }
		}
		Next();
		return;
	}
	case 67:
	{
		ADITruck* S = CarLoad.Get();
		ADITruck* Ct = CarTrailer.Get();
		if (!S || !Ct) { Fail(TEXT("car-straps"), TEXT("a truck went")); return; }
		int32 Done = 0, Need = 0;
		if (!Haul->StrapsOn(S, Done, Need) || !Haul->IsLashed(S))
		{
			if (In > 3.0) Fail(TEXT("car-straps"), FString::Printf(TEXT("%d of %d straps on, not lashed after 3 s"), Done, Need));
			return;
		}
		Pass(FString::Printf(TEXT("car-straps (%d of %d)"), Done, Need));
		const FString Why = Haul->HostToggleRamps(Ct);
		if (!Why.IsEmpty()) { Fail(TEXT("car-level"), TEXT("its bed wouldn't come level with the Scout on: ") + Why); return; }
		Next();
		return;
	}
	case 68:
	{
		ADITruck* S = CarLoad.Get();
		ADITruck* Ct = CarTrailer.Get();
		if (!S || !Ct) { Fail(TEXT("car-level"), TEXT("a truck went")); return; }
		if (Haul->RampsOpen(Ct) > 0.0)
		{
			if (In > 30.0) Fail(TEXT("car-level"), FString::Printf(TEXT("its bed still %.0f %% down after 30 s"), Haul->RampsOpen(Ct) * 100.0));
			return;
		}
		if (In < 2.0) return;
		if (Haul->CarriedOn(S) != Ct || !Haul->IsLashed(S)) { Fail(TEXT("car-level"), TEXT("the Scout isn't carried, strapped down, on the level bed")); return; }
		const double Lean = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(S->GetActorQuat().GetUpVector(), Ct->GetActorQuat().GetUpVector()), -1.0, 1.0)));
		if (Lean > 2.0) { Fail(TEXT("car-level"), FString::Printf(TEXT("the Scout leans %.1f deg on the level bed"), Lean)); return; }
		Pass(FString::Printf(TEXT("car-level (the Scout %.1f deg on it)"), Lean));
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / TEXT("haul_car.png"), false, false);
		CarFrom = Ct->GetActorLocation();
		Next();
		return;
	}
	case 69:
	{
		ADITruck* Tg = CarTug.Get();
		ADITruck* S = CarLoad.Get();
		ADITruck* Ct = CarTrailer.Get();
		if (!Tg || !S || !Ct) { Fail(TEXT("car-tow"), TEXT("a truck went")); return; }
		if (In < 2.0) return;
		RunUp(Tg, In, 0.5f, true);
		const double Moved = FVector::Dist2D(Ct->GetActorLocation(), CarFrom) / 100.0;
		if (Haul->CarriedOn(S) != Ct) { Fail(TEXT("car-tow"), TEXT("the Scout came off the bed")); return; }
		if (Moved > 8.0)
		{
			Drive(Tg, 0.f, 1.f, true, false);
			Pass(FString::Printf(TEXT("car-tow (%.1f m in %.1f s, still strapped on)"), Moved, In - 2.0));
			Next();
			return;
		}
		if (In > 50.0) { Fail(TEXT("car-tow"), FString::Printf(TEXT("towed %.1f m in 48 s"), Moved)); return; }
		return;
	}
	case 70:
		if (ADITruck* Tg = CarTug.Get()) Drive(Tg, 0.f, 1.f, true, false);
		if (In < 2.0) return;
		for (TWeakObjectPtr<ADITruck>* Wp : {&CarLoad, &CarTrailer, &CarTug})
			if (Wp->IsValid()) (*Wp)->Destroy();
		Step = 14;
		StepAt = Age;
		return;
	case 14:
	{
		// (V5 PR 4) A second winch slot of hers in the recovery world. Since 0.8.0 the Carrier's is her bumper
		// winch, always there (her own works her deck), so the rear winch upgrade isn't bolted on her: this
		// checks her second hook is a hook of its own as the rear winch's was.
		if (In < 2.0) return;
		if (!Rec->SecondAtFront(L))
		{
			UDITeardownComponent* Tear = L->FindComponentByClass<UDITeardownComponent>();
			if (!Tear) { Fail(TEXT("rear-winch"), TEXT("the Carrier has no parts")); return; }
			Tear->HostPutOn(RearWinch);
		}
		Next();
		return;
	}
	case 15:
	{
		const int32 Back = Rec->WinchSlot(L, 1);
		FVector Rest;
		if (Back < 0 || !Rec->HookRest(L, Rest, 1) || !Rec->State() || !Rec->State()->WinchOf(L, 1))
		{
			if (In > 15.0) Fail(TEXT("rear-winch"), TEXT("no second winch on her after 15 s"));
			return;
		}
		if (Back == Rec->SlotOf(L) || Rec->TruckAt(Back) != L) { Fail(TEXT("rear-winch"), TEXT("her rear winch isn't hers")); return; }
		if (!Me) return;
		// Its hook taken from its rest (at her bumper), and put back on it.
		Me->TeleportTo(Rest + FVector(0, 0, 60.f) + (Rest - L->GetActorLocation()).GetSafeNormal2D() * 80.f, Me->GetActorRotation());
		FString Why;
		if (!Rec->HostTakeHook(Me, L, &Why, 1)) { Fail(TEXT("rear-winch"), TEXT("couldn't take its hook: ") + Why); return; }
		if (Rec->HeldSlot(Me) != Back) { Fail(TEXT("rear-winch"), TEXT("took her front hook instead")); return; }
		const DeadIronSim::WinchState* Front = Rec->World() ? Rec->World()->Winch(Rec->SlotOf(L)) : nullptr;
		if (!Front || Front->Hook == DeadIronSim::EHook::Held) { Fail(TEXT("rear-winch"), TEXT("her front hook moved with it")); return; }
		// (Carried back to its rest: the hand there, as the hands' carry would take it.)
		Rec->World()->CarryHook(Back, UDIRecoverySubsystem::Who(Me), Rec->World()->HookHome(Back));
		Rec->HostDropHook(Me);
		const DeadIronSim::WinchState* WinchNow = Rec->World()->Winch(Back);
		if (!WinchNow || WinchNow->Hook != DeadIronSim::EHook::Home) { Fail(TEXT("rear-winch"), TEXT("its hook didn't go back on its rest")); return; }
		Pass(TEXT("rear-winch"));
		Next();
		return;
	}
	case 16:
		if (In < 2.0) return;
		Pass(TEXT("done"));
		Next();
		return;
	case 17:
		if (In > 1.0) Quit();
		return;
	default:
		return;
	}
}
