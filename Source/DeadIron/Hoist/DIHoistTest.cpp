#include "Hoist/DIHoistTest.h"
#include "Upgrades/DIUpgradeSubsystem.h"

#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Hoist/DIHoistRemote.h"
#include "Hoist/DIOverheadHoist.h"
#include "InputKeyEventArgs.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Shed/DIShedSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"

using DeadIronHoist::ERig;

ADIHoistTest::ADIHoistTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIHoistTest::StartIfAsked(UWorld* World)
{
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("DIHoistTest"))) return;
	for (TActorIterator<ADIHoistTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADIHoistTest>()) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: overhead hoist on %s"), *World->GetMapName()); }
}

void ADIHoistTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIHoistTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s (on screen: %s)"), *S, *Why, *Hints());
	Quit();
}

void ADIHoistTest::Quit()
{
	if (bDone) return;
	bDone = true;
	LetGoAll();
	if (bAll) Pass(TEXT("hoist"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED hoist: see the lines above")); }
	UKismetSystemLibrary::QuitGame(this, PC(), EQuitPreference::Quit, false);
}

APlayerController* ADIHoistTest::PC() const { return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr; }

void ADIHoistTest::Go(EStep Next)
{
	Step = Next;
	StepAge = 0.0;
	bTapped = false;
	if (Next == EStep::Travel) BridgeStepAge = 0.0;
}

void ADIHoistTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* P = PC();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!P || !Bound.IsValid()) return;
	// (The wheel, the hook's default (2 Dec 2026), has no "held": held here, Tick turns it a notch a frame.)
	if (Bound == EKeys::MouseScrollUp || Bound == EKeys::MouseScrollDown)
	{
		if (bDown) Held.Add(K);
		else Held.Remove(K);
		return;
	}
	P->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIHoistTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 4));
}

void ADIHoistTest::LetGoAll()
{
	const TArray<EDIKey> Keys = Held.Array();
	for (EDIKey K : Keys) Key(K, false);
	Taps.Reset();
}

FString ADIHoistTest::Hints() const { return FString::Join(FDIPrompts::LastDrawn(), TEXT(" | ")); }

bool ADIHoistTest::HintSays(const FString& Part) const
{
	for (const FString& L : FDIPrompts::LastDrawn())
		if (L.Contains(Part)) return true;
	return false;
}

bool ADIHoistTest::StandAndLook(APawn* Me, const FVector& Look, const FVector& From)
{
	FVector At = From;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIHoistTestStand), false);
	Q.AddIgnoredActor(Me);
	if (Her.IsValid()) Q.AddIgnoredActor(Her.Get());
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 1000), ECC_WorldStatic, Q)) At = Hit.ImpactPoint + FVector(0, 0, 95);
	const bool bMoved = Me->TeleportTo(At, FRotator(0.f, (Look - At).Rotation().Yaw, 0.f)) || Me->TeleportTo(At, FRotator::ZeroRotator, false, true);
	if (AController* C = Me->GetController()) C->SetControlRotation((Look - Me->GetPawnViewLocation()).Rotation());
	return bMoved;
}

FVector ADIHoistTest::Point() const
{
	const ADITruck* T = Her.Get();
	if (!T || !T->Sim()) return FVector::ZeroVector;
	if (Target == ETarget::Engine)
	{
		// Her engine's lifting eye, where the hoist sees it (her drawn engine).
		const UDITeardownComponent* TD = T->FindComponentByClass<UDITeardownComponent>();
		const DeadIronWorkshop::Register* Reg = TD ? TD->Reg() : nullptr;
		if (!Reg) return FVector::ZeroVector;
		for (const DeadIronWorkshop::Place& P : Reg->Places)
		{
			const FName N(UTF8_TO_TCHAR(P.Id.c_str()));
			if (!P.bEye || !N.ToString().Contains(TEXT("engine")) || TD->IsGone(N)) continue;
			if (const UStaticMeshComponent* M = TD->MeshOf(N)) return M->GetComponentTransform().TransformPosition(DIPartShapes::ToMesh(TD->Kind(), P.Eye));
		}
		return FVector::ZeroVector;
	}
	return T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(DeadIronHoist::BumperMiddle(T->Sim()->Spec(), Target == ETarget::Front)));
}

FString ADIHoistTest::PointName() const
{
	return Target == ETarget::Front ? TEXT("her front bumper") : Target == ETarget::Back ? TEXT("her back bumper") : TEXT("her engine's lifting eye");
}

FString ADIHoistTest::Tag(const TCHAR* StepName) const
{
	return FString::Printf(TEXT("hoist:%s%s:%s"), bWayfarer ? TEXT("wayfarer:") : TEXT(""), Target == ETarget::Front ? TEXT("front") : Target == ETarget::Back ? TEXT("back") : TEXT("engine"), StepName);
}

int32 ADIHoistTest::WheelsDown(bool bFrontEnd) const
{
	const ADITruck* T = Her.Get();
	if (!T) return 0;
	// Her nose is her design frame's -Y; a front wheel is ahead of her middle, a back one behind.
	const FTransform F = T->DesignFrame();
	const FVector Nose = -F.GetUnitAxis(EAxis::Y);
	int32 N = 0;
	for (const FDIDrawnWheel& W : T->Wheels())
		if ((FVector::DotProduct(W.Foot - F.GetLocation(), Nose) > 0.0) == bFrontEnd && W.bContact) N++;
	return N;
}

FVector ADIHoistTest::OffLine(const FVector& At) const
{
	const ADIOverheadHoist* H = Hoist.Get();
	if (!H) return FVector::ZeroVector;
	const FVector Rail = H->RailDir().GetSafeNormal2D();
	const FVector Off = (At - H->GetActorLocation()) * FVector(1, 1, 0);
	// (Off the line the hook runs along now: with a travelling bridge, where the bridge is.)
	return Off - Rail * FVector::DotProduct(Off, Rail) - H->BridgeDir().GetSafeNormal2D() * H->BridgeAt();
}

float ADIHoistTest::BridgeWant() const
{
	// Where the bridge puts the hook's line: the point's distance across the beam less how far off it a
	// player would leave it (WantOff), so the hook's reach is what meets it.
	const ADIOverheadHoist* H = Hoist.Get();
	if (!H) return 0.f;
	const FVector Across = H->BridgeDir().GetSafeNormal2D();
	return float(FVector::DotProduct((Point() - H->GetActorLocation()) * FVector(1, 1, 0), Across) - FVector::DotProduct(WantOff(), Across));
}

FVector ADIHoistTest::WantOff() const
{
	// Parked roughly, as a player would: each bumper 40 cm off the beam's line, out beyond it (nearer than
	// that to the engine's eye than the bumper and the hook is for the engine: EyeBeforeBumper), her
	// engine's eye under it.
	const ADITruck* T = Her.Get();
	if (!T) return FVector::ZeroVector;
	const FVector Nose = (-T->DesignFrame().GetUnitAxis(EAxis::Y)).GetSafeNormal2D();
	const float Cm = Target == ETarget::Front ? 40.f : Target == ETarget::Back ? -40.f : 0.f;
	return Nose * Cm;
}

float ADIHoistTest::HookOver() const { return Target == ETarget::Front ? 100.f : Target == ETarget::Back ? 60.f : 40.f; }

bool ADIHoistTest::Toward(float Now, float Want, float Near, EDIKey Less, EDIKey More)
{
	if (FMath::Abs(Want - Now) <= Near)
	{
		Key(Less, false);
		Key(More, false);
		return true;
	}
	Key(Want < Now ? More : Less, false);
	Key(Want < Now ? Less : More, true);
	return false;
}

void ADIHoistTest::StandByHook(APawn* Me)
{
	ADIOverheadHoist* H = Hoist.Get();
	if (!H || !Me) return;
	// A couple of metres off her tail, under the runway's line, the beam running to the right as you look.
	const FVector Rail = H->RailDir().GetSafeNormal2D();
	const FVector Ahead(-Rail.Y, Rail.X, 0.0);   // the rail turned 90 degrees left: right is along the rail
	const FVector B = Point();
	const FVector Look = B + FVector(0, 0, 80);
	FVector From = B - Ahead * 260.f;
	// (The side of the runway away from her; for her engine, beside her along the beam.)
	if (Target == ETarget::Engine)
	{
		From = B + Rail * 260.f;
		if (FVector::DotProduct(From - H->GetActorLocation(), Rail) > H->RailLength()) From = B - Rail * 260.f;
		// (A step to one side too: looking straight down the beam, neither Left nor Right is along it.)
		From += Ahead * 150.f;
	}
	else if (Her.IsValid() && FVector::DotProduct(Her->GetActorLocation() - B, -Ahead) > 0.0) From = B + Ahead * 260.f;
	StandAndLook(Me, Look, From);
	// The eyes along the line square to the rail, so the remote's right is the beam's east.
	if (AController* C = Me->GetController())
	{
		const FVector Fwd = (Look - Me->GetPawnViewLocation()).GetSafeNormal2D();
		const FVector Square = FVector::DotProduct(FVector::CrossProduct(FVector::UpVector, Fwd), Rail) >= 0.0 ? Fwd : -Fwd;
		C->SetControlRotation(FRotator(-20.f, Square.Rotation().Yaw, 0.f));
	}
}

void ADIHoistTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	for (int32 i = Taps.Num() - 1; i >= 0; i--)
		if (--Taps[i].Value <= 0)
		{
			Key(Taps[i].Key, false);
			Taps.RemoveAt(i);
		}
	if (APlayerController* WP = PC())
		for (EDIKey K : Held)
		{
			const FKey Bound = FDIKeys::Get(K, 0);
			if (Bound != EKeys::MouseScrollUp && Bound != EKeys::MouseScrollDown) continue;
			WP->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, IE_Pressed, 1.f));
			WP->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, IE_Released, 0.f));
		}
	if (Age > Timeout)
	{
		Fail(TEXT("hoist:time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), Timeout, int32(Step)));
		return;
	}
	APlayerController* P = PC();
	APawn* Me = P ? P->GetPawn() : nullptr;
	ADIOverheadHoist* H = Hoist.Get();
	ADIHoistRemote* R = Remote.Get();
	ADITruck* T = Her.Get();
	UDIKitComponent* Kit = Me ? UDIKitComponent::Of(Me) : nullptr;
	if (Step > EStep::Found && (!Me || !H || !R || !T || !Kit))
	{
		Fail(TEXT("hoist:lost"), TEXT("the player, the hoist, its remote or the truck went away"));
		return;
	}
	switch (Step)
	{
	case EStep::Arrive:
		if (!Me || Cast<ADITruck>(Me))
		{
			if (StepAge > 60.0) Fail(TEXT("hoist:found"), TEXT("no character on foot"));
			return;
		}
		if (StepAge <= 4.0) return;
		if (UDIUpgradeSubsystem* U = UDIUpgradeSubsystem::Get(this))
		{
			FString Say;
			U->HostGrant(TEXT("overhead_hoist"), Say);   // (a shed upgrade: bought first, as a team would)
		}
		Go(EStep::Found);
		return;
	case EStep::Found:
	{
		for (TActorIterator<ADIOverheadHoist> It(GetWorld()); It; ++It) Hoist = *It;
		if (!Hoist.IsValid())
		{
			Fail(TEXT("hoist:found"), TEXT("no overhead hoist in the level (the shed's DIHoistWest / DIHoistEast spots)"));
			return;
		}
		Remote = Hoist->Remote();
		if (!Remote.IsValid() || !Remote->InCradle())
		{
			Fail(TEXT("hoist:found"), Remote.IsValid() ? TEXT("its remote isn't in its cradle") : TEXT("it has no remote (a DIHoistCradle in the shed?)"));
			return;
		}
		// The truck nearest the runway's middle (the Ranger in the bay).
		const FVector Mid = Hoist->GetActorLocation() + Hoist->RailDir() * Hoist->RailLength() * 0.5f;
		double Best = FMath::Square(2500.0);
		for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
			if (!It->IsTrailer() && It->SimState() && FVector::DistSquared(It->GetActorLocation(), Mid) < Best)
			{
				Best = FVector::DistSquared(It->GetActorLocation(), Mid);
				Her = *It;
			}
		if (!Her.IsValid())
		{
			Fail(TEXT("hoist:found"), TEXT("no truck within 25 m of the hoist"));
			return;
		}
		Pass(TEXT("hoist:found"));
		Go(EStep::Under);
		return;
	}
	case EStep::Under:
	{
		// The point brought under the runway's line roughly, as a player would park her: she's moved across
		// the floor, square to the rail, and left to settle.
		const FVector B = Point();
		if (B.IsZero())
		{
			Fail(Tag(TEXT("under")), FString::Printf(TEXT("she has no %s"), *PointName()));
			return;
		}
		const float Along = FVector::DotProduct(B - H->GetActorLocation(), H->RailDir().GetSafeNormal2D());
		if (Along < 50.f || Along > H->RailLength() - 50.f)
		{
			Fail(Tag(TEXT("under")), FString::Printf(TEXT("%s is %.0f cm along a %.0f cm runway: out of its reach"), *PointName(), Along, H->RailLength()));
			return;
		}
		if (H->HasBridge())
		{
			// (A travelling bridge: she stays where she stands, the person's point (2026-12-01: "manipulate
			// the crane into positions when we cant move a vehicle"); the bridge goes to her.)
			const float Want = BridgeWant();
			if (Want < H->BridgeMin() - 1.f || Want > H->BridgeMax() + 1.f)
			{
				Fail(Tag(TEXT("under")), FString::Printf(TEXT("%s is %.0f cm across the beam, outside the bridge's run (%.0f to %.0f cm)"), *PointName(), Want,
					H->BridgeMin(), H->BridgeMax()));
				return;
			}
			UE_LOG(LogDeadIron, Log, TEXT("hoist: %s is %.0f cm off the beam's line; she stays put and the bridge goes %.0f cm to her"), *PointName(), OffLine(B).Size(),
				Want - H->BridgeAt());
			bBridged = false;
			Go(EStep::Settle);
			return;
		}
		DeadIronSim::TruckState* S = T->SimState();
		const DeadIronSim::V3 D = DITruckFrame::FromUnreal(WantOff() - OffLine(B));
		S->Pos.x += D.x;
		S->Pos.z += D.z;
		S->Vel = DeadIronSim::V3(0, 0, 0);
		S->AngVel = DeadIronSim::V3(0, 0, 0);
		UE_LOG(LogDeadIron, Log, TEXT("hoist: %s was %.0f cm off the runway's line; parked %.0f cm off it"), *PointName(), OffLine(B).Size(), WantOff().Size());
		Go(EStep::Settle);
		return;
	}
	case EStep::Settle:
	{
		if (StepAge < 3.0) return;
		const FVector B = Point();
		const float Err = H->HasBridge() ? 0.f : (OffLine(B) - WantOff()).Size();
		if (Err > 25.f)
		{
			Fail(Tag(TEXT("under")), FString::Printf(TEXT("%s settled %.0f cm from where she was put"), *PointName(), Err));
			return;
		}
		if (WheelsDown(true) < 2 || WheelsDown(false) < 2)
		{
			Fail(Tag(TEXT("under")), FString::Printf(TEXT("not on her wheels before lifting (%d front, %d back down)"), WheelsDown(true), WheelsDown(false)));
			return;
		}
		PointWas = B;
		Pass(Tag(TEXT("under")));
		Go(Kit->Carrying() == R ? EStep::Travel : EStep::Take);
		return;
	}
	case EStep::Take:
		if (StepAge < 0.1)
		{
			// Before the cradle, looking at the remote in it (Left mouse with empty hands, the kit's).
			const FVector At = R->GetActorLocation();
			const FVector Out = (H->GetActorLocation() + H->RailDir() * H->RailLength() * 0.5f - At).GetSafeNormal2D();
			StandAndLook(Me, At, At + Out * 110.f);
			return;
		}
		if (Kit->Carrying() == R)
		{
			Pass(TEXT("hoist:take"));
			Go(EStep::Travel);
			return;
		}
		if (StepAge > 0.6 && !bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Work);
		}
		if (StepAge > 6.0) Fail(TEXT("hoist:take"), TEXT("Left mouse looking at the remote in its cradle didn't take it"));
		return;
	case EStep::Travel:
	{
		if (StepAge < 0.1)
		{
			StandByHook(Me);
			return;
		}
		if (StepAge > 0.5 && !HintSays(TEXT("Hoist remote")))
		{
			Fail(Tag(TEXT("travel")), TEXT("no remote prompt with the remote in hand"));
			return;
		}
		if (H->HasBridge() && !bBridged)
		{
			// The bridge first: Up runs it away from you, Down toward you (the remote's prompt says).
			if (StepAge > 0.5 && !HintSays(TEXT("bridge away / toward you")))
			{
				Fail(Tag(TEXT("travel")), TEXT("the remote's prompt doesn't say which keys run the bridge"));
				return;
			}
			const bool bAway = FVector::DotProduct(PC()->GetControlRotation().Vector().GetSafeNormal2D(), H->BridgeDir()) >= 0.0;
			if (Toward(H->BridgeAt(), BridgeWant(), 10.f, bAway ? EDIKey::CraneIn : EDIKey::CraneOut, bAway ? EDIKey::CraneOut : EDIKey::CraneIn) && StepAge > 1.0)
			{
				if (FMath::Abs(H->BridgeAt() - BridgeWant()) > 25.f)
				{
					return;   // (still coasting to a stop)
				}
				UE_LOG(LogDeadIron, Log, TEXT("hoist: the bridge ran to %.0f cm (wanted %.0f)"), H->BridgeAt(), BridgeWant());
				bBridged = true;
				BridgeStepAge = StepAge;
			}
			if (StepAge > 70.0) Fail(Tag(TEXT("travel")), FString::Printf(TEXT("the bridge at %.0f cm, wanted %.0f"), H->BridgeAt(), BridgeWant()));
			return;
		}
		const float Want = FVector::DotProduct(Point() - H->GetActorLocation(), H->RailDir());
		// Left / Right run the trolley toward that side as you look (UDIHoistHands): which of them runs it
		// along the rail depends on where you stand. For her engine the test stands beside her along the
		// beam, so Right can run it either way; taken as always "along", the trolley ran off to the rail's far
		// end (b26 and 15 Dec: 2150 cm, wanted 975).
		const FVector LookRight = FRotationMatrix(PC()->GetControlRotation()).GetUnitAxis(EAxis::Y).GetSafeNormal2D();
		const bool bRightAlong = FVector::DotProduct(LookRight, H->RailDir()) >= 0.0;
		if (Toward(H->TrolleyX(), Want, 10.f, bRightAlong ? EDIKey::HoistLeft : EDIKey::HoistRight, bRightAlong ? EDIKey::HoistRight : EDIKey::HoistLeft) &&
			StepAge > BridgeStepAge + 1.0)
		{
			if (StepAge < BridgeStepAge + 2.0) return;   // (stopped, the swing settling)
			if (FMath::Abs(H->TrolleyX() - Want) > 25.f)
			{
				Fail(Tag(TEXT("travel")), FString::Printf(TEXT("the trolley stopped %.0f cm from over %s"), H->TrolleyX() - Want, *PointName()));
				return;
			}
			Pass(Tag(TEXT("travel")));
			Go(EStep::Lower);
			return;
		}
		if (StepAge > BridgeStepAge + 60.0) Fail(Tag(TEXT("travel")), FString::Printf(TEXT("the trolley at %.0f cm, wanted %.0f"), H->TrolleyX(), Want));
		return;
	}
	case EStep::Lower:
	{
		// On the way down, before it's in reach, the prompt says how to bring the hook to it.
		if (StepAge > 0.5 && StepAge < 0.6 && H->Offer().What == FDIHoistOffer::EWhat::Nothing && !HintSays(TEXT("The hook to")) && !HintSays(TEXT("The hook:")))
		{
			Fail(Tag(TEXT("lower")), TEXT("no hook line in the prompt"));
			return;
		}
		const float Want = Point().Z + HookOver();
		// (Over her engine's eye, from a sling's length above it down, the hook is never for her bumper:
		// 0.7.1, a Wayfarer's front bumper offered with the hook right over her engine.)
		if (Target == ETarget::Engine)
		{
			const FVector E = Point(), At = H->HookComponentWorld();
			const FDIHoistOffer O = H->Offer();
			if (FVector::Dist2D(E, At) < 60.f && At.Z - E.Z < 120.f && O.What == FDIHoistOffer::EWhat::RigTruck)
			{
				Fail(Tag(TEXT("lower")), FString::Printf(TEXT("%.0f cm over her engine's eye and %.0f cm across from it, the hook offers: %s"), At.Z - E.Z, FVector::Dist2D(E, At), *O.Text));
				return;
			}
		}
		if (Toward(H->HookWorld().Z, Want, 6.f, EDIKey::HoistDown, EDIKey::HoistUp))
		{
			if (StepAge < 1.5) return;
			Pass(Tag(TEXT("lower")));
			Go(EStep::Rig);
			return;
		}
		if (StepAge > 60.0) Fail(Tag(TEXT("lower")), FString::Printf(TEXT("the hook at %.0f cm, wanted %.0f"), H->HookWorld().Z, Want));
		return;
	}
	case EStep::Rig:
	{
		const FDIHoistOffer O = H->Offer();
		if (Target == ETarget::Engine)
		{
			// The hook meets her engine's eye: it offers to lift it out, or says what's still holding it in.
			if (H->Hung())
			{
				PointWas = H->Hung()->GetActorLocation();
				Pass(Tag(TEXT("rig")));
				Go(EStep::Lift);
				return;
			}
			if (StepAge < 0.3) return;
			if (O.What == FDIHoistOffer::EWhat::TakePart && O.Part.ToString().Contains(TEXT("engine")))
			{
				if (!bTapped)
				{
					bTapped = true;
					Tap(EDIKey::Work);
				}
				if (StepAge > 4.0) Fail(Tag(TEXT("rig")), TEXT("Left mouse at her engine's eye didn't hook it"));
				return;
			}
			if (O.What == FDIHoistOffer::EWhat::Nothing && O.Text.StartsWith(TEXT("the engine")))
			{
				// (Still bolted in, as she comes: the hook has met the eye, which is what's checked here.)
				UE_LOG(LogDeadIron, Log, TEXT("hoist: at her engine's eye the hook says: %s"), *O.Text);
				Pass(Tag(TEXT("rig")));
				Go(bWayfarer ? EStep::Hang : EStep::Order);
				return;
			}
			// (Every lifting eye the hoist can see, from the hook as it draws it, so a failure says which
			// one it took for nearest and why hers was passed over.)
			const FVector HookAt = H->HookComponentWorld();
			UE_LOG(LogDeadIron, Log, TEXT("hoist: the hook drawn at %s, HookWorld %s, her engine's eye %s"), *HookAt.ToCompactString(), *H->HookWorld().ToCompactString(), *Point().ToCompactString());
			if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
				for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
				{
					const UDITeardownComponent* TD = WT.Get();
					const DeadIronWorkshop::Register* Reg = TD ? TD->Reg() : nullptr;
					if (!Reg) continue;
					for (const DeadIronWorkshop::Place& Pl : Reg->Places)
					{
						if (!Pl.bEye) continue;
						const FName N(UTF8_TO_TCHAR(Pl.Id.c_str()));
						const UStaticMeshComponent* M = TD->MeshOf(N);
						const FVector E = M ? M->GetComponentTransform().TransformPosition(DIPartShapes::ToMesh(TD->Kind(), Pl.Eye)) : FVector::ZeroVector;
						UE_LOG(LogDeadIron, Log, TEXT("hoist:   %s %s %s %s: gone %d, mesh %d, eye %s, %.0f cm across, %.0f cm over"), *GetNameSafe(TD->GetOwner()),
							TD->GetOwner() == Her.Get() ? TEXT("(hers)") : TEXT("(another)"), *TD->Kind().ToString(), *N.ToString(), TD->IsGone(N) ? 1 : 0, M ? 1 : 0, *E.ToCompactString(),
							FVector::Dist2D(E, HookAt), HookAt.Z - E.Z);
					}
				}
			Fail(Tag(TEXT("rig")), FString::Printf(TEXT("the hook %.0f cm over her engine's eye doesn't meet it (it says: %s; %s)"), H->HookWorld().Z - Point().Z, *O.Text, *Hints()));
			return;
		}
		const ERig Want = Target == ETarget::Front ? ERig::Front : ERig::Rear;
		if (H->RiggedTruck() == T)
		{
			if (H->RigKind() != Want)
			{
				Fail(Tag(TEXT("rig")), FString::Printf(TEXT("rigged by %s, not %s"), UTF8_TO_TCHAR(DeadIronHoist::RigName(H->RigKind())), *PointName()));
				return;
			}
			Pass(Tag(TEXT("rig")));
			Go(EStep::Lift);
			return;
		}
		if (StepAge < 0.3) return;
		if (O.What != FDIHoistOffer::EWhat::RigTruck || O.Rig != Want)
		{
			Fail(Tag(TEXT("rig")), FString::Printf(TEXT("the hook doesn't offer %s from %.0f cm off it and %.0f cm over (it says: %s)"), *PointName(), OffLine(Point()).Size(),
				H->HookWorld().Z - Point().Z, *O.Text));
			return;
		}
		// (As drawn: the work key's name and "it" for her, UI/DIPrompts.)
		if (!HintSays(FDIPrompts::Resolve(FString::Printf(TEXT("%s: hook %s"), *FDIPrompts::Key(EDIKey::Work), *PointName()))))
		{
			Fail(Tag(TEXT("rig")), FString::Printf(TEXT("the prompt doesn't say Left mouse hooks %s"), *PointName()));
			return;
		}
		// One meaning for the button (0.9.0's gate): with the hook offering, Left mouse isn't also "put it down".
		for (const FString& L : FDIPrompts::LastDrawn())
			if (L.Contains(TEXT("put it down")) || (L.Contains(TEXT("put the remote down")) && L.Contains(FDIPrompts::Resolve(FDIPrompts::Key(EDIKey::Work)))))
			{
				Fail(Tag(TEXT("rig")), FString::Printf(TEXT("Left mouse is offered twice: \"%s\" beside hooking %s"), *L, *PointName()));
				return;
			}
		if (!bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Work);
		}
		if (StepAge > 4.0) Fail(Tag(TEXT("rig")), FString::Printf(TEXT("Left mouse at %s didn't hook her"), *PointName()));
		return;
	}
	case EStep::Lift:
		Key(EDIKey::HoistUp, true);
		PeakKg = FMath::Max(PeakKg, H->LoadKg());
		if (Target == ETarget::Engine)
		{
			if (StepAge < 3.0) return;
			Key(EDIKey::HoistUp, false);
			const float Up = H->Hung() ? float(H->Hung()->GetActorLocation().Z - PointWas.Z) : 0.f;
			if (Up < 15.f)
			{
				Fail(Tag(TEXT("lift")), FString::Printf(TEXT("her engine came up %.0f cm"), Up));
				return;
			}
			Pass(Tag(TEXT("lift")));
			Go(bWayfarer ? EStep::Hang : EStep::Order);
			return;
		}
		if (WheelsDown(Target == ETarget::Front) == 0 && Point().Z - PointWas.Z > 20.f)
		{
			Key(EDIKey::HoistUp, false);
			UE_LOG(LogDeadIron, Log, TEXT("hoist: %s up %.0f cm, %.0f kg on the hook"), *PointName(), Point().Z - PointWas.Z, H->LoadKg());
			Pass(Tag(TEXT("lift")));
			Go(EStep::Hold);
			return;
		}
		if (H->RiggedTruck() != T)
		{
			Fail(Tag(TEXT("lift")), TEXT("the hook let go of her while lifting"));
			return;
		}
		if (StepAge > 45.0)
			Fail(Tag(TEXT("lift")), FString::Printf(TEXT("after 45 s %s up %.0f cm, %d wheels at that end still down, %.0f kg on the hook%s"), *PointName(), Point().Z - PointWas.Z,
				WheelsDown(Target == ETarget::Front), H->LoadKg(), H->Overloaded() ? TEXT(" (OVERLOAD)") : TEXT("")));
		return;
	case EStep::Hold:
	{
		if (StepAge < 4.0) return;
		const float Speed = T->SimState() ? float(T->SimState()->Vel.Length() * 100.0) : 0.f;
		const float Up = Point().Z - PointWas.Z;
		const int32 Down = WheelsDown(Target == ETarget::Front);
		if (Down > 0 || Up < 15.f)
		{
			Fail(Tag(TEXT("hold")), FString::Printf(TEXT("she came down by herself (%.0f cm up, %d wheels at that end down)"), Up, Down));
			return;
		}
		if (H->LoadKg() < 200.f || H->LoadKg() > H->RatingKg())
		{
			Fail(Tag(TEXT("hold")), FString::Printf(TEXT("the hook says %.0f kg (that end should be a share of her weight, under its %.0f)"), H->LoadKg(), H->RatingKg()));
			return;
		}
		if (!HintSays(TEXT("On the hook")))
		{
			Fail(Tag(TEXT("hold")), TEXT("the prompt doesn't say what's on the hook"));
			return;
		}
		UE_LOG(LogDeadIron, Log, TEXT("hoist: hanging %.0f cm up, %.0f kg on the hook (peak %.0f), moving %.1f cm/s"), Up, H->LoadKg(), PeakKg, Speed);
		if (Speed > 15.f)
		{
			Fail(Tag(TEXT("hold")), FString::Printf(TEXT("she's still moving %.0f cm/s"), Speed));
			return;
		}
		Pass(Tag(TEXT("hold")));
		Go(EStep::LetDown);
		return;
	}
	case EStep::LetDown:
	{
		Key(EDIKey::HoistDown, true);
		if (WheelsDown(Target == ETarget::Front) >= 2 && H->Offer().What == FDIHoistOffer::EWhat::Unrig && StepAge > 1.0)
		{
			Key(EDIKey::HoistDown, false);
			Pass(Tag(TEXT("let-down")));
			Go(EStep::Unrig);
			return;
		}
		if (StepAge > 45.0)
			Fail(Tag(TEXT("let-down")), FString::Printf(TEXT("%d wheels at that end down, %.0f kg on the hook, the hook offers: %s"), WheelsDown(Target == ETarget::Front), H->LoadKg(), *H->Offer().Text));
		return;
	}
	case EStep::Unrig:
		if (StepAge < 0.5) return;
		if (!H->RiggedTruck())
		{
			Pass(Tag(TEXT("unrig")));
			// Then the next point: her back bumper, her front bumper, her engine's eye.
			Target = Target == ETarget::Back ? ETarget::Front : ETarget::Engine;
			// (The hook back up out of her way first.)
			Go(EStep::Clear);
			return;
		}
		if (!bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Work);
		}
		if (StepAge > 4.0) Fail(Tag(TEXT("unrig")), FString::Printf(TEXT("Left mouse didn't unhook her (the hook offers: %s)"), *H->Offer().Text));
		return;
	case EStep::Clear:
		Key(EDIKey::HoistUp, StepAge < 8.0);
		if (StepAge < 8.5) return;
		Go(EStep::Under);
		return;
	case EStep::Order:
	{
		// Her engine let down, the hook back up, and a Wayfarer stood in a bay: the same again at her engine.
		// (Once: b26 ordered two in the first 0.1 s, the second stood 3 m from the first and they shoved each
		// other about, the trolley chasing her engine's eye to the end of the beam.)
		if (!bWayfarer)
		{
			if (H->Hung() || H->RiggedTruck()) H->HostLetGo();
			FString Said;
			ADITruck* Wf = UDIShedSubsystem::HostOrder(this, TEXT("wayfarer"), Me, &Said);
			if (!Wf)
			{
				Fail(TEXT("hoist:wayfarer:order"), TEXT("no Wayfarer stood: ") + Said);
				return;
			}
			UE_LOG(LogDeadIron, Log, TEXT("hoist: a Wayfarer stood (%s), for her engine's eye"), *Wf->GetName());
			Her = Wf;
			bWayfarer = true;
		}
		Key(EDIKey::HoistUp, StepAge < 8.0);
		const ADITruck* Wf = Her.Get();
		const UDITeardownComponent* TD = Wf ? Wf->FindComponentByClass<UDITeardownComponent>() : nullptr;
		if (StepAge < 8.5 || !TD || !TD->HasStarted() || !Wf->Sim())
		{
			if (StepAge > 40.0) Fail(TEXT("hoist:wayfarer:order"), TEXT("the Wayfarer's teardown hadn't started after 40 s"));
			return;
		}
		Pass(TEXT("hoist:wayfarer:order"));
		Target = ETarget::Engine;
		Go(EStep::Under);
		return;
	}
	case EStep::Hang:
		HangStep(Me, H, T);
		return;
	case EStep::Stow:
		if (StepAge < 0.1)
		{
			const FVector At = R->Cradle() ? R->Cradle()->GetActorLocation() : R->GetActorLocation();
			const FVector Out = (H->GetActorLocation() + H->RailDir() * H->RailLength() * 0.5f - At).GetSafeNormal2D();
			StandAndLook(Me, At, At + Out * 110.f);
			return;
		}
		if (R->InCradle() && Kit->Carrying() != R)
		{
			Pass(TEXT("hoist:stow"));
			Go(EStep::Done);
			return;
		}
		if (StepAge > 0.5 && !HintSays(TEXT("cradle")))
		{
			Fail(TEXT("hoist:stow"), TEXT("looking at the cradle, the prompt doesn't say left mouse hangs the remote back"));
			return;
		}
		if (StepAge > 0.6 && !bTapped)
		{
			bTapped = true;
			Tap(EDIKey::Work);
		}
		if (StepAge > 5.0) Fail(TEXT("hoist:stow"), TEXT("left mouse looking at the cradle didn't hang the remote back"));
		return;
	case EStep::Done:
		Quit();
		return;
	}
}

// A loose part hung on the hook swings on its Chaos joint (ADILoosePart::HostHook, PR 570): made under the hook,
// hung by its top on a sling, lifted, run along the beam, then let go. Checked: it simulates, keeps its sling's
// length to the hook, comes up with the hook, trails behind as the trolley runs, and falls when let go.
void ADIHoistTest::HangStep(APawn* Me, ADIOverheadHoist* H, ADITruck* T)
{
	const TCHAR* Name = TEXT("hoist:hang");
	ADILoosePart* L = HangPart.Get();
	auto Phase = [&](int32 P)
	{
		HangPhase = P;
		HangPhaseAge = StepAge;
	};
	const double In = StepAge - HangPhaseAge;
	// (Its mesh's top middle: the actor's box takes in the anchor at the hook.)
	auto EyeOf = [](const ADILoosePart* P)
	{
		const FBoxSphereBounds B = P->GetRootComponent()->Bounds;
		return B.Origin + FVector(0, 0, B.BoxExtent.Z);
	};
	switch (HangPhase)
	{
	case 0:
	{
		// (The hook up out of her engine bay first, so the part made under it is clear of the ground.)
		if (StepAge < 0.2)
		{
			LetGoAll();
			return;
		}
		// (Up until a door can hang under it clear of her, as a player would lift before hanging anything:
		// over a Wayfarer's engine bay 4 s of lift left a door made 2 cm inside her, and Chaos threw it out.
		// Then along the beam off her if the hook tops out first.)
		{
			const FVector HookAt = H->HookPoint()->GetComponentLocation();
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIHoistHangRoom), false);
			Q.AddIgnoredActor(H);
			FHitResult Hit;
			const float Room = GetWorld()->LineTraceSingleByChannel(Hit, HookAt - FVector(0, 0, 5), HookAt - FVector(0, 0, 600), ECC_Visibility, Q) ? float(HookAt.Z - Hit.ImpactPoint.Z) : 600.f;
			const bool bClear = Room > 300.f;
			if (!bClear && StepAge < 12.0)
			{
				Key(EDIKey::HoistUp, true);
				return;
			}
			Key(EDIKey::HoistUp, false);
			if (!bClear && StepAge < 20.0)
			{
				Key(EDIKey::HoistRight, true);
				return;
			}
			Key(EDIKey::HoistRight, false);
			if (StepAge < 4.0) return;
			UE_LOG(LogDeadIron, Log, TEXT("hoist: hang: %.0f cm clear under the hook"), Room);
		}
		UStaticMesh* Mesh = nullptr;
		FName Part;
		for (const TCHAR* Try : {TEXT("doorL"), TEXT("doorR"), TEXT("bonnet"), TEXT("tailgate"), TEXT("wingL")})
			if (const UStaticMeshComponent* M = T->PartMesh(FName(Try)))
				if (M->GetStaticMesh())
				{
					Mesh = M->GetStaticMesh();
					Part = FName(Try);
					break;
				}
		if (!Mesh) return Fail(Name, TEXT("no door, bonnet, tailgate or wing mesh on her to hang"));
		const FVector Hook = H->HookPoint()->GetComponentLocation();
		const FVector At = Hook - FVector(0, 0, 25.0 + Mesh->GetBounds().BoxExtent.Z);
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// (Its middle at At: a part's mesh is built where it sits on her.)
		L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(At - Mesh->GetBounds().Origin), SP);
		if (!L) return Fail(Name, TEXT("couldn't make a loose part"));
		L->HostInit(TEXT("ranger"), Part, Mesh, 28.f, FDIPartFinish());
		HangPart = L;
		L->HostHook(H, H->HookPoint(), Mesh->GetBounds().Origin + FVector(0, 0, Mesh->GetBounds().BoxExtent.Z), false);
		HangSling = float(FVector::Dist(Hook, EyeOf(L)));
		UE_LOG(LogDeadIron, Log, TEXT("hoist: hang: %s made under the hook, its top %.0f cm below it"), *Part.ToString(), HangSling);
		Phase(1);
		return;
	}
	case 1:   // settle on the sling
	{
		if (!L) return Fail(Name, TEXT("the hung part went away"));
		if (In < 2.0) return;
		UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(L->GetRootComponent());
		if (!Body || !Body->IsSimulatingPhysics()) return Fail(Name, TEXT("hung, it isn't simulating (no Chaos swing)"));
		if (L->Hook() != H) return Fail(Name, TEXT("it isn't on the hoist's hook"));
		const float Off = float(FVector::Dist(H->HookPoint()->GetComponentLocation(), EyeOf(L)));
		if (Off > HangSling + 25.f) return Fail(Name, FString::Printf(TEXT("settled, its top is %.0f cm from the hook on a %.0f cm sling: it fell off its joint"), Off, HangSling));
		HangHookWas = H->HookPoint()->GetComponentLocation();
		HangPartWas = L->GetActorLocation();
		Key(EDIKey::HoistUp, true);
		Phase(2);
		return;
	}
	case 2:   // lift
	{
		if (!L) return Fail(Name, TEXT("the hung part went away"));
		if (In < 3.0) return;
		Key(EDIKey::HoistUp, false);
		const float HookUp = float(H->HookPoint()->GetComponentLocation().Z - HangHookWas.Z);
		const float PartUp = float(L->GetActorLocation().Z - HangPartWas.Z);
		UE_LOG(LogDeadIron, Log, TEXT("hoist: hang: the hook came up %.0f cm, the part %.0f cm"), HookUp, PartUp);
		// (At the top of its lift already, the hook can't come up: the following is checked on the run instead.)
		if (HookUp >= 10.f && PartUp < HookUp * 0.5f) return Fail(Name, FString::Printf(TEXT("the hook came up %.0f cm, the part only %.0f cm"), HookUp, PartUp));
		HangHookWas = H->HookPoint()->GetComponentLocation();
		Key(EDIKey::HoistRight, true);
		HangLag = 0.f;
		Phase(3);
		return;
	}
	case 3:   // run the trolley: the part trails, then catches up
	{
		if (!L) return Fail(Name, TEXT("the hung part went away"));
		const FVector Hook = H->HookPoint()->GetComponentLocation();
		HangLag = FMath::Max(HangLag, float(FVector::Dist2D(Hook, EyeOf(L))));
		if (In < 2.0) return;
		Key(EDIKey::HoistRight, false);
		const float Ran = float(FVector::Dist2D(Hook, HangHookWas));
		if (Ran < 10.f)
		{
			// (At the end of the beam: back the other way.)
			if (In < 2.1) Key(EDIKey::HoistLeft, true);
			if (In < 4.0) return;
			Key(EDIKey::HoistLeft, false);
		}
		Phase(4);
		return;
	}
	case 4:   // let it settle, check it followed, then let go
	{
		if (!L) return Fail(Name, TEXT("the hung part went away"));
		if (In < 3.0) return;
		const FVector Hook = H->HookPoint()->GetComponentLocation();
		const float Off2D = float(FVector::Dist2D(Hook, EyeOf(L)));
		const float Ran = float(FVector::Dist2D(Hook, HangHookWas));
		UE_LOG(LogDeadIron, Log, TEXT("hoist: hang: the trolley ran %.0f cm, the part trailed up to %.0f cm, %.0f cm off under the hook after"), Ran, HangLag, Off2D);
		if (Ran > 10.f && Off2D > 30.f) return Fail(Name, FString::Printf(TEXT("the trolley ran %.0f cm, the part is still %.0f cm off from under it"), Ran, Off2D));
		HangPartWas = L->GetActorLocation();
		// (How far it has to fall: what is under it, her bonnet or the floor. Over a Wayfarer's engine bay a
		// door hung from the hook sits a few cm above her, and lands there.)
		{
			const FBoxSphereBounds B = L->GetRootComponent()->Bounds;
			const FVector Foot = B.Origin - FVector(0, 0, B.BoxExtent.Z);
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIHoistHangDrop), false);
			Q.AddIgnoredActor(L);
			FHitResult Hit;
			HangRoom = GetWorld()->LineTraceSingleByChannel(Hit, Foot + FVector(0, 0, 2), Foot - FVector(0, 0, 500), ECC_Visibility, Q) ? float(Foot.Z - Hit.ImpactPoint.Z) : 500.f;
			UE_LOG(LogDeadIron, Log, TEXT("hoist: hang: let go %.0f cm above %s"), HangRoom, Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("nothing"));
		}
		L->HostDrop();
		Phase(5);
		return;
	}
	case 5:   // let go: it falls
	{
		if (!L) return Fail(Name, TEXT("the hung part went away"));
		if (In < 1.0) return;
		const float Down = float(HangPartWas.Z - L->GetActorLocation().Z);
		if (L->Hook()) return Fail(Name, TEXT("let go, it is still on the hook"));
		// (It falls to what's under it: all of that room, or 10 cm where there's more.)
		const float Need = FMath::Min(10.f, HangRoom - 2.f);
		if (Down < Need) return Fail(Name, FString::Printf(TEXT("let go, it came down only %.0f cm with %.0f cm under it (still held by its joint?)"), Down, HangRoom));
		Pass(Name);
		L->Destroy();
		HangPart = nullptr;
		HangPhase = 0;
		Go(EStep::Stow);
		return;
	}
	default:
		return;
	}
}
