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
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Workshop/DISprayFx.h"
#include "Workshop/DIWorkPaint.h"
#include "Workshop/DIWorkshopHands.h"
#include "Workshop/DIWorkshopLook.h"

namespace DIBlasterTestDetail
{
const TCHAR* BlasterTag = TEXT("blaster");
constexpr double BlasterMostSeconds = 720.0;
constexpr double WorkMostSeconds = 150.0;   // (blasting, priming or painting the wing all over)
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
	FString Shots;
	if (FParse::Value(FCommandLine::Get(), TEXT("-DIBlasterShots="), Shots) && !Shots.IsEmpty())
	{
		T->ShotDir = FPaths::ConvertRelativePathToFull(Shots);
		IFileManager::Get().MakeDirectory(*T->ShotDir, true);
	}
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
	// (Nothing to put on the shelf for the blaster: grit is endless. Primer and red paint for the wing.)
	if (UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this))
	{
		if (Shop->Supplies().Have("primer") < 20.0) Shop->HostSetSupply(TEXT("primer"), 50.0);
		if (Shop->Supplies().Have("paint0") < 20.0) Shop->HostSetSupply(TEXT("paint0"), 50.0);
	}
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
		// The other player's wing held up as this machine draws it: in front of their eyes, not at their hip.
		if (W.bRemote && H->WorkHolding())
		{
			FString Why;
			if (HeldUpRight(H, Why)) bGuestHeldUp = true;
			else if (H->HoldDistNow() > 0.f && W.Off > 3.0 && !bGuestHeldUp)
			{
				UE_LOG(LogDeadIron, Display, TEXT("DI TEST waiting blaster:watch: the other player's part: %s"), *Why);
			}
		}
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
		// (0.18.0: the guest's start was blocked and it never had a body; the test waited silently 8 minutes.)
		if ((!P || !H) && StepAge > 45.0)
			return Fail(TEXT("blaster"), P ? TEXT("this player's character has no workshop hands") : TEXT("this player has no character 45 s in (its spawn failed: see LogSpawn on the host)"));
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
	case 6:   // pickup: hands, a click at the wing
		if (StepAge < 0.5) return;
		if (!LookAt(Target.Get(), 55.f)) return Fail(TEXT("pickup"), TEXT("no room to stand by the wing"));
		Tap(EDIKey::Work);
		Next();
		return;
	case 7:
		if (StepAge < 1.0) return;
		if (H->Carrying() != Target.Get()) return Fail(TEXT("pickup"), FString::Printf(TEXT("a click at the wing didn't pick it up (prompt: %s)"), *H->PromptNow().Replace(TEXT("\n"), TEXT(" / "))));
		Pass(TEXT("pickup"));
		Tap(EDIKey::Hot8);
		Next();
		return;
	case 8:   // hold-up: the blaster out with it, the wing in front of the eyes
	{
		if (StepAge < 1.5) return;
		if (H->Tool() != EDIWorkTool::Blaster) return Fail(TEXT("hold-up"), TEXT("the 8 key with the wing in hand didn't bring the blaster out"));
		if (H->Carrying() != Target.Get() || !H->WorkHolding()) return Fail(TEXT("hold-up"), TEXT("the blaster came out but the wing isn't held up (dropped?)"));
		FString Why;
		if (!HeldUpRight(H, Why)) return Fail(TEXT("hold-up"), Why);
		Pass(FString::Printf(TEXT("hold-up (%.0f cm off)"), H->HoldDistNow()));
		TurnedFrom = Target->GetActorQuat();
		H->TurnHeld(90.f, 0.f);
		Next();
		return;
	}
	case 9:   // turn
	{
		if (StepAge < 0.6) return;
		const float Deg = FMath::RadiansToDegrees(TurnedFrom.AngularDistance(Target->GetActorQuat()));
		if (Deg < 60.f) return Fail(TEXT("turn"), FString::Printf(TEXT("turned 90 degrees, the wing turned %.0f"), Deg));
		FString Why;
		if (!HeldUpRight(H, Why)) return Fail(TEXT("turn"), TEXT("turned, it fell out of the hold: ") + Why);
		Pass(FString::Printf(TEXT("turn (%.0f degrees)"), Deg));
		UpAt = Target->GetActorLocation();
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.f, 20.f, 0.f));
		Next();
		return;
	}
	case 10:   // aim: looking across moves the aim, not the wing
	{
		if (StepAge < 0.6) return;
		const double Moved = FVector::Dist(UpAt, Target->GetActorLocation());
		if (Moved > 15.0) return Fail(TEXT("aim"), FString::Printf(TEXT("looking 20 degrees across moved the wing %.0f cm with the view"), Moved));
		Pass(FString::Printf(TEXT("aim (the wing moved %.1f cm)"), Moved));
		// (And the view back on it, as when it came up.)
		H->SettleOnHeld();
		Sweep = WorkTime = 0.0;
		WorkFrames = Turns = 0;
		// (The grit from the first steps, blasted with the wing on the floor where it lay, swept away: the
		// pile judged after blast-all is the held-up wing's alone, which should lie under it.)
		if (UDISprayFxSubsystem* Fx = UDISprayFxSubsystem::Get(this)) Fx->ClearPile();
		Next();
		return;
	}
	case 11:   // blast-all: it finishes itself at 80 % bare
	{
		ADILoosePart* L = Target.Get();
		if (L)
		{
			if (StepAge < 0.5) Shot(TEXT("rust"));
			ShotMidway(TEXT("blasting"), L->WorkShare(DeadIronWorkshop::EAct::Blast) * 4.0);
			ShotMidway(TEXT("blasting_half"), L->WorkShare(DeadIronWorkshop::EAct::Blast) * 1.8);
			// Midway, the steel must be showing where it's bare, not only counted (build 26's rebuilt wing
			// said 32 % bare and looked the same as before).
			if (!bLiveChecked && L->WorkShare(DeadIronWorkshop::EAct::Blast) >= 0.25)
			{
				bLiveChecked = true;
				const UDIWorkPaintSubsystem* Fine = UDIWorkPaintSubsystem::Get(this);
				UStaticMeshComponent* C = L->MeshComponent();
				const double Map = L->WorkShare(DeadIronWorkshop::EAct::Blast);
				if (Fine && C && Fine->IsBroken(C))
					return Fail(TEXT("fine-live"), FString::Printf(TEXT("%.0f%% bare on the map, but the wing's fine mask didn't take the jet (see the Workshop warning)"), Map * 100.0));
				const double Shown = Fine && C ? Fine->ShareNow(C, 0, 0.4f) : -1.0;
				if (Shown >= 0.0 && Shown < Map * 0.25)
					return Fail(TEXT("fine-live"), FString::Printf(TEXT("%.0f%% bare on the map, but bare steel shows on only %.1f%% of the wing"), Map * 100.0, Shown * 100.0));
				Pass(FString::Printf(TEXT("fine-live (%.0f%% bare on the map, %.0f%% of the wing shows steel)"), Map * 100.0, FMath::Max(Shown, 0.0) * 100.0));
			}
		}
		if (!Work(1.f / 60.f, TEXT("blast-all"), [L]() { return L && L->Finish().bBlasted && L->Finish().Rust < 0.01f && L->WorkShare(DeadIronWorkshop::EAct::Blast) >= 0.99; }, WorkMostSeconds)) return;
		if (!Still(TEXT("blasted"))) return;
		const double Fps = WorkTime > 0.0 ? WorkFrames / WorkTime : 0.0;
		if (Fps < 59.0 && Mode == EMode::Solo && ShotDir.IsEmpty()) return Fail(TEXT("blast-all"), FString::Printf(TEXT("%.0f fps while blasting a part held up (60 wanted)"), Fps));
		Pass(FString::Printf(TEXT("blast-all (%.0f s, %d turns, %.0f%% bare on the map, %.0f fps)"), WorkTime, Turns, L->WorkShare(DeadIronWorkshop::EAct::Blast) * 100.0, Fps));
		// What came off it lies under it (the clip's grit and rust on the mat).
		if (const UDISprayFxSubsystem* Fx = UDISprayFxSubsystem::Get(this))
		{
			if (Fx->PiledNow() < 5.0 || Fx->HeapsNow() < 5) return Fail(TEXT("pile"), FString::Printf(TEXT("only %.1f cm3 of grit in %d heaps came off the blast"), Fx->PiledNow(), Fx->HeapsNow()));
			if (Fx->HeapsDrawn() <= 0) return Fail(TEXT("pile"), TEXT("the grit under the part isn't drawn (/Game/Rooms/M_JetPile: Tools/jet/ue_jet.py)"));
			// (0.9.0: heaps hung in the air where her door had been worked, and lay across the bays.)
			FString Why;
			if (!Fx->PileOnGround(Why)) return Fail(TEXT("pile"), Why);
			// (From the nearest place any wing's middle has been: not a wing actor's origin, which for a
			// truck part is the truck's, metres off (0.11.0: 254 cm); and every player's wing, laid on the
			// floor and held up, since in co-op this machine heaps the other's grit too (0.11.0's host: 399 cm).)
			const double Reach = Fx->PileReach(WingsSeen);
			if (Reach > 150.0) return Fail(TEXT("pile"), FString::Printf(TEXT("grit landed %.0f cm from the part (it should lie under it)"), Reach));
			Pass(FString::Printf(TEXT("pile (%.0f cm3 of grit and rust in %d heaps, all on the floor within %.0f cm of the part)"), Fx->PiledNow(), Fx->HeapsNow(), Reach));
		}
		Tap(EDIKey::Hot9);
		Next();
		return;
	}
	// (Each finished job shows on every face of it, its window frame too: its map all done, never the 80 %
	// that finished it. 0.9.0's door said "already gloss red" with its frame still white.)
	case 12:   // prime
	{
		if (StepAge < 1.2) return;
		if (StepAge < 1.3 && (H->Tool() != EDIWorkTool::Primer || !H->WorkHolding())) return Fail(TEXT("prime"), TEXT("the 9 key with the wing held up didn't bring the primer gun out with it still held up"));
		ADILoosePart* L = Target.Get();
		if (!FineAllOver(0, TEXT("fine-blast"))) return;
		if (L) ShotMidway(TEXT("priming"), L->WorkShare(DeadIronWorkshop::EAct::Prime) * 2.0);
		if (!Work(1.f / 60.f, TEXT("prime"), [L]() { return L && L->Finish().bPrimerTop && L->WorkShare(DeadIronWorkshop::EAct::Prime) >= 0.99; }, WorkMostSeconds)) return;
		if (!Still(TEXT("primed"))) return;
		Pass(FString::Printf(TEXT("prime (%.0f s, %.0f%% on the map)"), WorkTime, L->WorkShare(DeadIronWorkshop::EAct::Prime) * 100.0));
		Tap(EDIKey::Hot10);
		Next();
		return;
	}
	case 13:   // paint
	{
		if (StepAge < 1.2) return;
		if (StepAge < 1.3 && (H->Tool() != EDIWorkTool::SprayGun || !H->WorkHolding())) return Fail(TEXT("paint"), TEXT("the 0 key with the wing held up didn't bring the spray gun out with it still held up"));
		ADILoosePart* L = Target.Get();
		if (!FineAllOver(1, TEXT("fine-prime"))) return;
		if (L) ShotMidway(TEXT("painting"), L->WorkShare(DeadIronWorkshop::EAct::Paint) * 2.0);
		if (!Work(1.f / 60.f, TEXT("paint"), [L]() { return L && L->Finish().Colour >= 0 && !L->Finish().Finish.IsNone() && L->WorkShare(DeadIronWorkshop::EAct::Paint) >= 0.99; }, WorkMostSeconds)) return;
		if (!Still(TEXT("painted"))) return;
		Pass(FString::Printf(TEXT("paint (%.0f s, %.0f%% on the map, quality %.2f)"), WorkTime, L->WorkShare(DeadIronWorkshop::EAct::Paint) * 100.0, L->Finish().PaintQ));
		Tap(EDIKey::Hot1);
		Next();
		return;
	}
	case 14:   // tool-away: carried again
		if (StepAge < 1.2) return;
		if (!FineAllOver(2, TEXT("fine-paint"))) return;
		if (H->Tool() != EDIWorkTool::Hands) return Fail(TEXT("tool-away"), TEXT("the 1 key didn't put the spray gun away"));
		if (H->Carrying() != Target.Get()) return Fail(TEXT("tool-away"), TEXT("the 1 key with a gun out dropped the wing (it should put the gun away first)"));
		if (H->WorkHolding()) return Fail(TEXT("tool-away"), TEXT("the gun away, the wing is still held up"));
		Pass(TEXT("tool-away"));
		Tap(EDIKey::Drop);
		Next();
		return;
	case 15:   // put-down
		if (StepAge < 1.5) return;
		if (H->Carrying()) return Fail(TEXT("put-down"), TEXT("G didn't put the wing down"));
		Pass(TEXT("put-down"));
		Next();
		return;
	case 16:   // a while quiet, for the other machine's watch to see it stay off
		// (And the last shot: what came off it, on the floor round the wing put down.)
		if (!ShotDir.IsEmpty() && Target.IsValid())
		{
			FVector Mid, Half;
			Target->GetActorBounds(false, Mid, Half);
			if (StepAge < 0.2)
			{
				FVector Eye;
				FRotator Was;
				if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
				{
					PC->GetPlayerViewPoint(Eye, Was);
					PC->SetControlRotation((Mid - Eye).Rotation());
				}
			}
			else if (StepAge > 1.5) Shot(TEXT("pile"));
		}
		if (StepAge < 6.0) return;
		bDriverDone = true;
		Next();
		return;
	default: return;
	}
}

bool ADIBlasterTest::FineAllOver(int32 Act, const TCHAR* StepName)
{
	if (FineChecked.Contains(StepName)) return true;
	FineChecked.Add(StepName);
	ADILoosePart* L = Target.Get();
	UDIWorkPaintSubsystem* Fine = UDIWorkPaintSubsystem::Get(this);
	UStaticMeshComponent* C = L ? L->MeshComponent() : nullptr;
	if (!Fine || !C) { Fail(StepName, TEXT("no wing or no fine work mask subsystem")); return false; }
	int32 Res = 0;
	if (!Fine->HasMask(C, &Res))
	{
		Fail(StepName, TEXT("the wing has no fine work mask (its mesh needs UV 3 and a CPU copy: Tools/vehicles/ue_import_vehicles.py; M_WorkBrush: Tools/ue_build_workshop.py)"));
		return false;
	}
	if (Res < 512) { Fail(StepName, FString::Printf(TEXT("its fine mask is only %d texels square (a millimetre or so a texel wanted)"), Res)); return false; }
	const double Share = Fine->ShareNow(C, Act, 0.95f);
	// (0.9.0's door said done with its top right corner still white: every texel, the 80 % that finished it
	// or not.)
	if (Share < 0.995)
	{
		Fail(StepName, FString::Printf(TEXT("finished, but the fine mask shows it on only %.1f%% of the wing"), Share * 100.0));
		return false;
	}
	Pass(FString::Printf(TEXT("%s (all over its %d x %d mask)"), StepName, Res, Res));
	return true;
}

bool ADIBlasterTest::Shot(const TCHAR* Name, bool bAim)
{
	if (ShotDir.IsEmpty() || ShotsTaken.Contains(Name)) return true;
	// (A still of the finished wing: the view turned square on to its middle first. 0.11.0's primed shot
	// faced the shelf, its painted one the wall with the wing along the bottom.)
	if (bAim && Target.IsValid())
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			FVector Mid, Half, Eye;
			FRotator Was;
			Target->GetActorBounds(false, Mid, Half);
			PC->GetPlayerViewPoint(Eye, Was);
			PC->SetControlRotation((Mid - Eye).Rotation());
			if (!Aimed.Contains(Name))
			{
				// (Taken a few frames on, once the view has turned.)
				Aimed.Add(Name, 0);
				return false;
			}
			if (++Aimed[Name] < 4) return false;
		}
	ShotsTaken.Add(Name);
	const FString Path = FPaths::Combine(ShotDir, FString::Printf(TEXT("%02d_%s.png"), ShotsTaken.Num(), Name));
	FScreenshotRequest::RequestScreenshot(Path, false, false);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST shot blaster:%s -> %s"), Name, *Path);
	return true;
}

bool ADIBlasterTest::Still(const TCHAR* Name)
{
	// (The job just finished: a moment for the whole layer to show all over, then the view on the wing.)
	if (ShotDir.IsEmpty() || ShotsTaken.Contains(Name)) return true;
	StillWait += GetWorld()->GetDeltaSeconds();
	if (StillWait < 1.2 || !Shot(Name, true)) return false;
	StillWait = 0.0;
	return true;
}

void ADIBlasterTest::ShotMidway(const TCHAR* Name, double Share)
{
	// (Taken with the jet on it, so the spray, the mist and the surface coming up are all in it.)
	if (ShotDir.IsEmpty() || ShotsTaken.Contains(Name) || Share < 1.0) return;
	UDIWorkshopHands* H = Hands();
	if (H && H->FiringNow() && FMath::Fmod(Sweep, 2.2) > 0.6 && FMath::Fmod(Sweep, 2.2) < 1.8) Shot(Name);
}

bool ADIBlasterTest::HeldUpRight(const UDIWorkshopHands* H, FString& Why)
{
	const ADILoosePart* L = H ? H->Carrying() : nullptr;
	const APawn* P = H ? Cast<APawn>(H->GetOwner()) : nullptr;
	if (!L || !P) return false;
	FVector Mid, Half;
	L->GetActorBounds(false, Mid, Half);
	const FVector Eye = P->GetActorLocation() + FVector(0, 0, P->BaseEyeHeight);
	const FVector Ahead = FRotator(0.f, P->GetActorRotation().Yaw, 0.f).Vector();
	const FVector To = Mid - Eye;
	const double Along = FVector::DotProduct(To, Ahead);
	if (Along < 30.0 || Along > 220.0) { Why = FString::Printf(TEXT("held %.0f cm in front of the eyes (30 .. 220 wanted)"), Along); return false; }
	if (FMath::Abs(To.Z) > 45.0) { Why = FString::Printf(TEXT("held %.0f cm above or below the eyes (within 45 wanted)"), To.Z); return false; }
	return true;
}

bool ADIBlasterTest::Work(float Dt, const TCHAR* StepName, TFunctionRef<bool()> Done, double Most)
{
	UDIWorkshopHands* H = Hands();
	ADILoosePart* L = Target.Get();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!H || !L || !PC) { Fail(StepName, TEXT("lost the player or the wing")); return false; }
	if (Done())
	{
		Key(EDIKey::Work, false);
		return true;
	}
	if (StepAge > Most)
	{
		Fail(StepName, FString::Printf(TEXT("not finished in %.0f s (%.0f%% on the map; prompt: %s)"), Most,
			100.0 * FMath::Max3(L->WorkShare(DeadIronWorkshop::EAct::Blast), L->WorkShare(DeadIronWorkshop::EAct::Prime), L->WorkShare(DeadIronWorkshop::EAct::Paint)),
			*H->PromptNow().Replace(TEXT("\n"), TEXT(" / "))));
		return false;
	}
	if (!H->WorkHolding()) { Fail(StepName, TEXT("the wing isn't held up any more")); return false; }
	WorkTime += GetWorld()->GetDeltaSeconds();
	++WorkFrames;
	// The aim swept over it in rows, as a person sweeps a gun; the button let go a moment every 2 s.
	Sweep += GetWorld()->GetDeltaSeconds();
	const double Cycle = 2.2;
	const double Ph = FMath::Fmod(Sweep, Cycle);
	const bool bFire = Ph < 2.0;
	Key(EDIKey::Work, bFire);
	if (!bFire && Ph - GetWorld()->GetDeltaSeconds() < 2.0)
	{
		// Each let-go, the wing turned round a little: a quarter across, and over now and then.
		++Turns;
		H->TurnHeld(Turns % 5 == 0 ? 0.f : 67.f, Turns % 5 == 0 ? 90.f : 0.f);
	}
	FVector Mid, Half;
	L->GetActorBounds(false, Mid, Half);
	FVector Eye;
	FRotator Was;
	PC->GetPlayerViewPoint(Eye, Was);
	const FVector Fwd = (Mid - Eye).GetSafeNormal();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
	const FVector Up = FVector::CrossProduct(Fwd, Right).GetSafeNormal();
	const double R = FMath::Max(Half.Size() * 0.8, 10.0);
	// Rows down the part, back and forth across it.
	const double T = Sweep * 0.9;
	const double Row = FMath::Fmod(T, 6.0) / 6.0;          // top to bottom over 6 s
	const double Across = FMath::Sin(Sweep * 3.1);          // about 2 s a pass there and back
	const FVector Point = Mid + Right * (Across * R) + Up * ((0.5 - Row) * 2.0 * R);
	// (The work cursor moved over it, as the mouse does: the view stays on the part, 0.11.0's pictures
	// wandered off it onto the floor and the wall as the view swept.)
	if (!H->CursorOn()) { Fail(StepName, TEXT("held up with the gun out, but the mouse isn't moving a work cursor over it")); return false; }
	H->AimCursorAt(Point);
	return false;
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
	// Where every wing's middle has been (for the pile's reach).
	for (TActorIterator<ADILoosePart> It(GetWorld()); It; ++It)
	{
		FVector Mid, Half;
		It->GetActorBounds(false, Mid, Half);
		bool bNew = WingsSeen.Num() < 600;
		for (const FVector& W : WingsSeen)
			if (FVector::DistSquared(W, Mid) < 20.0 * 20.0) { bNew = false; break; }
		if (bNew) WingsSeen.Add(Mid);
	}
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
	if (!bGuestHeldUp) return Fail(TEXT("guest"), TEXT("never saw the guest's wing held up in front of them"));
	Pass(FString::Printf(TEXT("guest (their wing seen held up in front of them; their blaster seen start %d times and stop each time, and silent once stopped)"), GuestStarts));
	Quit();
}
