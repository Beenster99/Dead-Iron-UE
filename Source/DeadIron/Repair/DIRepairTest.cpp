#include "Repair/DIRepairTest.h"

#include "Components/StaticMeshComponent.h"
#include "Condition/DIConditionShapes.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Repair/DIRepairHands.h"
#include "Repair/DIRepairSubsystem.h"
#include "Repair/DIRepairTruck.h"
#include "Shed/DIShedSubsystem.h"
#include "Sim/Condition/Condition.h"
#include "Sim/Recovery/Recovery.h"
#include "Sim/Repair/Repair.h"
#include "UI/DIPrompts.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"

namespace DIRepairTestDetail
{
const FName Door(TEXT("doorL"));
const FName Bumper(TEXT("bumper"));
const FName Grille(TEXT("grille"));
DeadIronWorkshop::PartFinish SimOf(const FDIPartFinish* F) { return F ? F->ToSim() : DeadIronWorkshop::PartFinish(); }
} // namespace DIRepairTestDetail
using namespace DIRepairTestDetail;

ADIRepairTest::ADIRepairTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIRepairTest::StartIfAsked(UWorld* World)
{
	if (!World || !FParse::Param(FCommandLine::Get(), TEXT("DIRepairTest"))) return;
	for (TActorIterator<ADIRepairTest> It(World); It; ++It) return;
	if (World->SpawnActor<ADIRepairTest>()) { UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: dent and bend repair on %s"), *World->GetMapName()); }
}

void ADIRepairTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), *S); }

void ADIRepairTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s: %s (on screen: %s)"), *S, *Why, *Hints());
	Quit();
}

void ADIRepairTest::Quit()
{
	if (bDone) return;
	bDone = true;
	LetGoAll();
	if (bAll) Pass(TEXT("repair"));
	else { UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED repair: see the lines above")); }
	UKismetSystemLibrary::QuitGame(this, PC(), EQuitPreference::Quit, false);
}

APlayerController* ADIRepairTest::PC() const { return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr; }

void ADIRepairTest::Go(EStep Next)
{
	LetGoAll();
	Step = Next;
	StepAge = 0.0;
	Beat = 0.0;
	bTapped = false;
}

void ADIRepairTest::Key(EDIKey K, bool bDown)
{
	if (bDown == Held.Contains(K)) return;
	APlayerController* P = PC();
	const FKey Bound = FDIKeys::Get(K, 0);
	if (!P || !Bound.IsValid()) return;
	P->InputKey(FInputKeyEventArgs::CreateSimulated(Bound, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	if (bDown) Held.Add(K);
	else Held.Remove(K);
}

void ADIRepairTest::Tap(EDIKey K)
{
	Key(K, true);
	Taps.Add(TPair<EDIKey, int32>(K, 3));
}

void ADIRepairTest::LetGoAll()
{
	const TArray<EDIKey> Keys = Held.Array();
	for (EDIKey K : Keys) Key(K, false);
	Taps.Reset();
}

FString ADIRepairTest::Hints() const { return FString::Join(FDIPrompts::LastDrawn(), TEXT(" | ")); }

bool ADIRepairTest::HintSays(const FString& Part) const
{
	for (const FString& L : FDIPrompts::LastDrawn())
		if (L.Contains(Part)) return true;
	return false;
}

void ADIRepairTest::StandAt(APawn* Me, const FVector& From, const FVector& Look)
{
	FVector At = From;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRepairTestStand), false);
	Q.AddIgnoredActor(Me);
	if (Her.IsValid()) Q.AddIgnoredActor(Her.Get());
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 250), At - FVector(0, 0, 1000), ECC_WorldStatic, Q)) At = Hit.ImpactPoint + FVector(0, 0, 95);
	if (!Me->TeleportTo(At, FRotator(0.f, (Look - At).Rotation().Yaw, 0.f))) Me->TeleportTo(At, FRotator::ZeroRotator, false, true);
	LookAt(Me, Look);
}

void ADIRepairTest::LookAt(APawn* Me, const FVector& Look)
{
	if (AController* C = Me ? Me->GetController() : nullptr) C->SetControlRotation((Look - Me->GetPawnViewLocation()).Rotation());
}

UDITeardownComponent* ADIRepairTest::Td() const { return Her.IsValid() ? Her->FindComponentByClass<UDITeardownComponent>() : nullptr; }

void ADIRepairTest::Tick(float DeltaSeconds)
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
	if (Age > Timeout)
	{
		Fail(TEXT("repair:time"), FString::Printf(TEXT("not done in %.0f s (at step %d)"), Timeout, int32(Step)));
		return;
	}
	APlayerController* P = PC();
	Tick2(DeltaSeconds, P ? P->GetPawn() : nullptr);
}

void ADIRepairTest::Tick2(float Dt, APawn* Me)
{
	UDIKitComponent* Kit = Me ? UDIKitComponent::Of(Me) : nullptr;
	ADITruck* T = Her.Get();
	UDITeardownComponent* Tear = Td();
	if (Step > EStep::Order && (!Me || !Kit || !T || !Tear))
	{
		Fail(TEXT("repair:lost"), TEXT("the player or the truck went away"));
		return;
	}
	switch (Step)
	{
	case EStep::Arrive:
		if (!Me || Cast<ADITruck>(Me) || !Kit)
		{
			if (StepAge > 60.0) Fail(TEXT("repair:order"), TEXT("no character on foot"));
			return;
		}
		if (StepAge > 3.0) Go(EStep::Order);
		return;
	case EStep::Order:
	{
		FString Why;
		Her = UDIShedSubsystem::HostOrder(this, TEXT("ranger"), Me, &Why);
		if (!Her.IsValid())
		{
			Fail(TEXT("repair:order"), FString::Printf(TEXT("the noticeboard stood no Ranger: %s"), *Why));
			return;
		}
		Pass(TEXT("repair:order"));
		Go(EStep::Settle);
		return;
	}
	case EStep::Settle:
	{
		// Her parts and her track rod's place, once she's stood and settled.
		UDIRepairTruck* R = UDIRepairTruck::Of(T);
		FVector Rod;
		if (StepAge < 4.0 || !R || !R->RodAt(Rod) || !Tear->MeshOf(Door))
		{
			if (StepAge > 30.0) Fail(TEXT("repair:order"), TEXT("she has no door, no track rod or no sim 30 s after she was stood"));
			return;
		}
		// An old wreck's dents, all put on her left door.
		const FDIConditionShape* S = DIConditionShapes::ShapeOf(T->Kind, Door);
		DeadIronWorkshop::PartFinish* F = Tear->HostFinishFor(Door);
		if (!S || !F)
		{
			Fail(TEXT("repair:hammer"), TEXT("her left door has no shape or no finish"));
			return;
		}
		for (int32 Seed = 1; Seed < 40 && F->Dents.size() < 5; Seed++)
		{
			const std::vector<std::vector<DeadIronCondition::PartDent>> Dealt = DeadIronCondition::DealWreck({S->Geom}, 1.0, Seed);
			for (const DeadIronCondition::PartDent& D : Dealt[0]) DeadIronCondition::AddDent(*F, D);
		}
		Tear->HostFinishChanged();
		LeftWas = DeadIronRepair::DentLeft(*F);
		WorthWas = DeadIronRepair::Worth(*F);
		Chipped = 0;
		for (const DeadIronCondition::PartDent& D : F->Dents) Chipped += D.Chip > 0 ? 1 : 0;
		UE_LOG(LogDeadIron, Log, TEXT("repair: her left door given %d dents, %.3f m in all"), int32(F->Dents.size()), LeftWas);
		Kit->HostSetTool(TEXT("hammer"));
		// (The hammer alone is slow since 2026-12-03: the team has the panel beating kit, as one that bought it.)
		if (UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this))
			if (!Up->Owns(TEXT("panel_kit")))
			{
				FString Said;
				if (!Up->Owns(TEXT("tool_board"))) Up->HostGrant(TEXT("tool_board"), Said);
				Up->HostGrant(TEXT("panel_kit"), Said);
			}
		Go(EStep::Hammer);
		return;
	}
	case EStep::Hammer:
	{
		const DeadIronWorkshop::PartFinish F = SimOf(Tear->FinishOf(Door));
		UStaticMeshComponent* Mesh = Tear->MeshOf(Door);
		if (!Mesh) return Fail(TEXT("repair:hammer"), TEXT("her door went"));
		if (StepAge > 0.3)
		{
			Frames++;
			FrameSum += Dt;
			FrameWorst = FMath::Max(FrameWorst, double(Dt));
		}
		const double Left = DeadIronRepair::DentLeft(F);
		bGrew |= Left > LeftWas + 1e-9;
		if (Left < LeftWas - 1e-9 && DeadIronRepair::Dented(F) < int32(F.Dents.size())) bDinged = true;
		LeftWas = FMath::Min(LeftWas, Left);
		if (DeadIronRepair::Dented(F) == 0)
		{
			int32 Still = 0;
			for (const DeadIronCondition::PartDent& D : F.Dents) Still += D.Chip > 0 ? 1 : 0;
			if (bGrew) return Fail(TEXT("repair:hammer"), TEXT("a tap made her door worse"));
			if (Still < Chipped) return Fail(TEXT("repair:hammer"), FString::Printf(TEXT("the chipped paint came back (%d chipped, was %d)"), Still, Chipped));
			UE_LOG(LogDeadIron, Log, TEXT("repair: every dent out in %d clicks, %.0f s%s"), Clicks, StepAge, bDinged ? TEXT(", dents dinging out as they went") : TEXT(""));
			Pass(TEXT("repair:hammer"));
			const double Fps = Frames > 0 ? Frames / FMath::Max(FrameSum, 1e-3) : 0.0;
			if (Fps < 60.0) Fail(TEXT("repair:fps"), FString::Printf(TEXT("%.1f fps tapping out dents (worst frame %.1f ms)"), Fps, FrameWorst * 1000.0));
			else Pass(FString::Printf(TEXT("repair:fps %.1f tapping out dents, worst frame %.1f ms"), Fps, FrameWorst * 1000.0));
			if (bDone) return;
			// Her track rod bent, the jack in hand.
			if (UDIRepairTruck* R = UDIRepairTruck::Of(T)) R->HostSetRod(0.7f);
			Kit->HostSetTool(TEXT("jack"));
			Go(EStep::Rod);
			return;
		}
		// The deepest dent: stood off it, looking at its middle, as a player following the marks does.
		int32 Worst = -1;
		for (int32 I = 0; I < int32(F.Dents.size()); ++I)
			if (F.Dents[size_t(I)].Depth > 0 && (Worst < 0 || F.Dents[size_t(I)].Depth > F.Dents[size_t(Worst)].Depth)) Worst = I;
		const DeadIronCondition::PartDent& D = F.Dents[size_t(Worst)];
		const FVector At = DIRepair::WorldOf(T->Kind, Mesh, D.At);
		// (Stood off it the way it goes in; a dent pushed in mostly from above or below is looked at from
		// her side, outside her: the way into her middle.)
		const FVector Into = DIRepair::WorldDir(T->Kind, Mesh, D.Into);
		const FVector In = FVector(Into.X, Into.Y, 0.0).Size() >= 0.5 ? Into.GetSafeNormal2D() : (T->GetActorLocation() - At).GetSafeNormal2D();
		// Where to stand: off it the way it goes in, else (that spot in her bed or behind a part: build 20's
		// eye was in her headboard) from her side or a little round, a step further back, as a player moves
		// until they can see it. The next spot after 0.5 s with the door not the first thing seen.
		const FVector Side = (T->GetActorLocation() - At).GetSafeNormal2D();
		const struct { FVector Dir; float Off; } Spots[] = {{In, 110.f}, {Side, 110.f}, {In.RotateAngleAxis(35.f, FVector::UpVector), 110.f},
			{In.RotateAngleAxis(-35.f, FVector::UpVector), 110.f}, {Side, 150.f}, {Side.RotateAngleAxis(30.f, FVector::UpVector), 130.f},
			{Side.RotateAngleAxis(-30.f, FVector::UpVector), 130.f}, {In, 150.f}};
		constexpr int32 NumSpots = UE_ARRAY_COUNT(Spots);
		if (Worst != StandFor) StandFor = Worst, StandTry = 0, Blind = 0.0;
		const FVector Stand = At - Spots[StandTry % NumSpots].Dir * Spots[StandTry % NumSpots].Off;
		if (StepAge < 0.05 || Blind == 0.0 || FVector::Dist2D(Me->GetActorLocation(), Stand) > 60.f) StandAt(Me, Stand, At);
		// Looking at the dent where it is on the door: its middle, or (a dent on her door's very edge, where
		// the look would slip past the metal) a little in from it towards the door's middle, as a player does.
		// (Build 16: a dent 52 cm across on the top of her door frame; the look at its middle met her roof.)
		{
			const FVector Eye = Me->GetPawnViewLocation();
			const FVector Mid = Mesh->Bounds.Origin;
			FVector Aim = At;
			bool bSees = false;
			for (const float Share : {0.f, 0.15f, 0.3f, 0.45f, 0.6f})
			{
				const FVector Try = At + (Mid - At).GetSafeNormal() * FMath::Min(double(D.R) * 100.0 * Share, FVector::Dist(Mid, At));
				double Met = 0;
				if (Tear->PartAt(Eye, (Try - Eye).GetSafeNormal(), 400.0, Met) == Door)
				{
					Aim = Try;
					bSees = true;
					break;
				}
			}
			LookAt(Me, Aim);
			Blind = bSees ? 0.001 : Blind + Dt;
			if (Blind > 0.5 && StandTry < NumSpots * 2)
			{
				UE_LOG(LogDeadIron, Log, TEXT("repair: from %s her door is not the first thing seen; standing round it"), *Eye.ToCompactString());
				StandTry++, Blind = 0.0, NoHint = 0.0;
				return;
			}
		}
		if (StepAge < 1.0) return;
		// (Only once the hammer says it's at the dent: a click at nothing would open her door.)
		if (!HintSays(TEXT("tap out")))
		{
			NoHint += Dt;
			if (NoHint > 3.0)
			{
				const UDIRepairHands* H = Me->FindComponentByClass<UDIRepairHands>();
				return Fail(TEXT("repair:hammer"), FString::Printf(TEXT("looking at a marked dent with the hammer in hand, no prompt to tap it out for 3 s (the hands: %s, %d marks; the dent %.0f cm deep, r %.0f cm, at %s; eye at %s)"),
					H ? (H->LookWhy().IsEmpty() ? TEXT("met nothing along the look") : *H->LookWhy()) : TEXT("none on the player"), H ? H->MarksShown() : -1,
					D.Depth * 100.0, D.R * 100.0, *At.ToCompactString(), *Me->GetPawnViewLocation().ToCompactString()));
			}
			return;
		}
		NoHint = 0.0;
		// Clicked in time with the ring (about three a second).
		Beat -= Dt;
		if (Beat <= 0.0)
		{
			Beat = DeadIronRepair::Tune().Beat;
			Tap(EDIKey::Work);
			Clicks++;
		}
		if (StepAge > 120.0)
		{
			// (Build 30: 358 clicks and 6 dents left, with nothing to say why. What the host made of the taps.)
			const UDIRepairHands* H = Me->FindComponentByClass<UDIRepairHands>();
			Fail(TEXT("repair:hammer"), FString::Printf(TEXT("%d dents still in after 120 s (%d clicks, %.3f m left; the host had %d taps, %d refused, %.3f m taken out, last: %s)"),
				DeadIronRepair::Dented(F), Clicks, Left, H ? H->HostTaps : -1, H ? H->HostTapsRefused : -1, H ? H->HostTookM : 0.0,
				H && !H->HostTapWhy.IsEmpty() ? *H->HostTapWhy : TEXT("-")));
		}
		return;
	}
	case EStep::Rod:
	{
		UDIRepairTruck* R = UDIRepairTruck::Of(T);
		DeadIronSim::TruckState* S = T->SimState();
		FVector Rod;
		if (!R || !S || !R->RodAt(Rod)) return Fail(TEXT("repair:rod"), TEXT("her track rod went"));
		if (StepAge < 0.1)
		{
			if (S->FaultIn(DeadIronRepair::TrackRodSlot(), DeadIronRepair::TrackRodFault()) < 0.6) return Fail(TEXT("repair:rod"), TEXT("bending her track rod didn't reach her steering"));
			const FVector Nose = -T->DesignFrame().GetUnitAxis(EAxis::Y).GetSafeNormal2D();
			StandAt(Me, Rod + Nose * 170.f, Rod);
			return;
		}
		LookAt(Me, Rod);
		if (R->TrackRod() <= 0.f)
		{
			if (S->FaultIn(DeadIronRepair::TrackRodSlot(), DeadIronRepair::TrackRodFault()) > 0 || DeadIronRepair::SteerPull(R->TrackRod()) != 0)
				return Fail(TEXT("repair:rod"), TEXT("the rod is straight but her steering still pulls"));
			Pass(TEXT("repair:rod"));
			Go(EStep::WinchSet);
			return;
		}
		if (!HintSays(TEXT("jack the")))
		{
			if (StepAge > 4.0 && !bTapped)
			{
				const UDIRepairHands* H = Me->FindComponentByClass<UDIRepairHands>();
				return Fail(TEXT("repair:rod"), FString::Printf(TEXT("the jack in hand under her front axle, no prompt to jack it (the hands: %s; the rod at %s; eye at %s)"),
					H ? (H->LookWhy().IsEmpty() ? TEXT("met nothing along the look") : *H->LookWhy()) : TEXT("none on the player"), *Rod.ToCompactString(),
					*Me->GetPawnViewLocation().ToCompactString()));
			}
			return;
		}
		bTapped = true;   // (the prompt seen: from here a moment without it is only a moment)
		// Left mouse held: the jack pushes it straight.
		if (StepAge > 1.0 && !Held.Contains(EDIKey::Work)) Key(EDIKey::Work, true);
		if (StepAge > 40.0) Fail(TEXT("repair:rod"), FString::Printf(TEXT("still %.0f%% bent after 40 s of jacking"), 100.f * R->TrackRod()));
		return;
	}
	case EStep::WinchSet:
	{
		UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
		DeadIronWorkshop::PartFinish* F = Tear->HostFinishFor(Bumper);
		FVector Fair;
		if (!Rec || !F || !Rec->Fairlead(T, Fair)) return Fail(TEXT("repair:winch"), TEXT("she has no winch or no bumper"));
		Kit->HostSetTool(NAME_None);
		F->Bend = 0.6;
		Tear->HostFinishChanged();
		WorthWas = DeadIronRepair::Worth(*F);
		// A post ten metres ahead of her fairlead.
		const FVector Nose = -T->DesignFrame().GetUnitAxis(EAxis::Y).GetSafeNormal2D();
		FVector Post = Fair + Nose * 1000.f;
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRepairTestPost), false);
		Q.AddIgnoredActor(T);
		Q.AddIgnoredActor(Me);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Post + FVector(0, 0, 300), Post - FVector(0, 0, 1000), ECC_WorldStatic, Q)) Post = Hit.ImpactPoint;
		const DeadIronSim::V3 Sim = DITruckFrame::FromUnreal(Post);
		Anchor = Rec->AddAnchor(TEXT("repairTestPost"), false, Sim.x, Sim.z, Sim.y);
		// Her brakes on, her engine started (the winch runs off it).
		FDITruckControls C = T->AppliedControls();
		C.bHandbrake = true;
		C.Brake = 1.f;
		T->HostSetControls(C);
		FVector Rest;
		Rec->HookRest(T, Rest);
		StandAt(Me, Rest + Nose * 80.f, Rest);
		Go(EStep::WinchHook);
		return;
	}
	case EStep::WinchHook:
	{
		UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
		if (StepAge < 0.5) return;
		FString Why;
		if (Rec->HookHeldBy(Me) != T && !Rec->HostTakeHook(Me, T, &Why))
		{
			if (StepAge > 3.0) Fail(TEXT("repair:winch"), FString::Printf(TEXT("couldn't take her winch's hook: %s"), *Why));
			return;
		}
		if (Anchor < 0 || !Rec->Anchors().IsValidIndex(Anchor)) return Fail(TEXT("repair:winch"), TEXT("the post wasn't put up"));
		const FVector A = Rec->Anchors()[Anchor].At;
		StandAt(Me, A - (A - T->GetActorLocation()).GetSafeNormal2D() * 70.f, A);
		Go(EStep::WinchOn);
		return;
	}
	case EStep::WinchOn:
	{
		UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
		if (StepAge < 0.5) return;
		FDIHookTarget To;
		To.Anchor = Anchor;
		FString Why;
		if (!Rec->HostAttachHook(Me, To, &Why))
		{
			if (StepAge > 3.0) Fail(TEXT("repair:winch"), FString::Printf(TEXT("the hook wouldn't go on the post: %s"), *Why));
			return;
		}
		FVector Fair;
		Rec->Fairlead(T, Fair);
		const FVector Nose = -T->DesignFrame().GetUnitAxis(EAxis::Y).GetSafeNormal2D();
		const FVector Side = FVector::CrossProduct(Nose, FVector::UpVector);
		StandAt(Me, Fair + Side * 120.f + Nose * 30.f, Fair);
		Go(EStep::WinchPull);
		return;
	}
	case EStep::WinchPull:
	{
		UDIRecoverySubsystem* Rec = UDIRecoverySubsystem::Get(this);
		const DeadIronSim::TruckState* BS = T->SimState();
		const bool bRunning = BS && BS->Engine.Running;
		FDITruckControls C = T->AppliedControls();
		C.bMaster = true;
		C.bStarter = !bRunning && StepAge < 18.0 && FMath::Fmod(StepAge, 6.0) < 4.0;   // (cranked in bursts, as a driver would)
		C.HandThrottle = bRunning ? 0.75f : 0.f;
		C.bHandbrake = true;
		C.Brake = 1.f;
		T->HostSetControls(C);
		if (StepAge > 20.0 && !bRunning) return Fail(TEXT("repair:winch"), TEXT("her engine never started to drive the winch (run with -DIFault=healthy)"));
		if (bRunning) Rec->HostLever(Me, T, 1);
		const FDIPartFinish* F = Tear->FinishOf(Bumper);
		if (F && F->Bend < 0.f) return Fail(TEXT("repair:winch"), TEXT("the winch pulled her bumper past straight"));
		if (F && F->Bend == 0.f)
		{
			Rec->HostLever(Me, T, 0);
			if (DeadIronRepair::Worth(F->ToSim()) <= WorthWas) return Fail(TEXT("repair:value"), TEXT("her bumper, straight, is worth no more than bent"));
			UE_LOG(LogDeadIron, Log, TEXT("repair: the winch had her bumper straight in %.0f s (%.1f s straightening)"), StepAge,
				UDIRepairSubsystem::Get(this) ? UDIRepairSubsystem::Get(this)->WinchWorked : -1.0);
			Pass(TEXT("repair:winch"));
			Pass(TEXT("repair:value"));
			C.HandThrottle = 0.f;
			C.bMaster = false;
			T->HostSetControls(C);
			Go(EStep::Press);
			return;
		}
		if (StepAge > 150.0)
		{
			DeadIronSim::RecoveryWorld* W = Rec->World();
			const int32 Slot = Rec->SlotOf(T);
			const DeadIronSim::WinchState* Wi = W && Slot >= 0 ? W->Winch(Slot) : nullptr;
			Fail(TEXT("repair:winch"), FString::Printf(TEXT("her bumper still %.0f%% bent after 150 s: engine %s, winch lever %d, tension %.0f N"), F ? 100.f * F->Bend : -1.f,
				bRunning ? TEXT("running") : TEXT("stopped"), Wi ? int32(Wi->Lever) : -9, Wi ? Wi->Tension : -1.0));
		}
		return;
	}
	case EStep::Press:
	{
		UDIRepairSubsystem* Sub = UDIRepairSubsystem::Get(this);
		// (The shed's bench press went on 2026-12-03, "remove bench press": a press is a trailer fit-out's field
		// press now, VehicleUpgrades/DIFieldPress. A level with one has it checked here.)
		const TArray<TWeakObjectPtr<AActor>>& Presses = Sub ? Sub->Presses() : TArray<TWeakObjectPtr<AActor>>();
		AActor* Press = Presses.Num() > 0 ? Presses[0].Get() : nullptr;
		if (!Press)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST SKIP repair:press (no press in this level: the shed's went on 2026-12-03)"));
			Go(EStep::Done);
			return;
		}
		// (Shown a moment after the upgrade is given, once its props are found.)
		if (Press->IsHidden())
		{
			if (StepAge > 15.0) return Fail(TEXT("repair:press"), TEXT("the bench press stayed hidden after its upgrade was given"));
			return;
		}
		ADILoosePart* L = Pressed.Get();
		if (!L)
		{
			// A bent grille off a Ranger, as a player would carry one to the press.
			UStaticMeshComponent* G = Tear->MeshOf(Grille);
			const DeadIronWorkshop::Register* Reg = DIPartShapes::RegisterOf(T->Kind);
			const DeadIronWorkshop::Place* Pl = Reg ? Reg->Find("grille") : nullptr;
			if (!G || !G->GetStaticMesh() || !Pl) return Fail(TEXT("repair:press"), TEXT("no grille to press"));
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), UDIRepairSubsystem::BedOf(Press), SP);
			if (!L) return Fail(TEXT("repair:press"), TEXT("couldn't make a loose grille"));
			FDIPartFinish F;
			F.Bend = 0.65f;
			L->HostInit(T->Kind, Grille, G->GetStaticMesh(), float(Pl->Mass), F);
			FString Why;
			if (!Sub->HostLayInPress(Press, L, Why)) return Fail(TEXT("repair:press"), TEXT("the grille wouldn't go in the press: ") + Why);
			Pressed = L;
			WorthWas = DeadIronRepair::Worth(L->Finish().ToSim());
			// Before the press with empty hands: the side of it you can see its bed from.
			const FVector Bed = UDIRepairSubsystem::BedOf(Press).GetLocation();
			FVector Best = Bed + FVector(130, 0, 0);
			for (int32 I = 0; I < 4; ++I)
			{
				const FVector Dir = FRotator(0.f, Press->GetActorRotation().Yaw + 90.f * I, 0.f).Vector();
				const FVector Eye = Bed + Dir * 130.f + FVector(0, 0, 70);
				FHitResult H;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRepairTestPress), false);
				Q.AddIgnoredActor(Me);
				if (GetWorld()->LineTraceSingleByChannel(H, Eye, Bed, ECC_Visibility, Q) && (H.GetActor() == Press || H.GetActor() == L))
				{
					Best = Bed + Dir * 130.f;
					break;
				}
			}
			StandAt(Me, Best, Bed);
			return;
		}
		LookAt(Me, UDIRepairSubsystem::BedOf(Press).GetLocation());
		if (L->Finish().Bend <= 0.f)
		{
			if (DeadIronRepair::Worth(L->Finish().ToSim()) <= WorthWas) return Fail(TEXT("repair:press"), TEXT("the grille, straight, is worth no more than bent"));
			Pass(TEXT("repair:press"));
			Go(EStep::Done);
			return;
		}
		if (!HintSays(TEXT("pump the press")))
		{
			if (StepAge > 4.0 && !bTapped) return Fail(TEXT("repair:press"), TEXT("at the press with a bent grille in it, no prompt to pump it"));
			return;
		}
		bTapped = true;   // (the prompt seen: from here a moment without it is only a moment)
		Beat -= Dt;
		if (Beat <= 0.0 && StepAge > 1.0)
		{
			Beat = 0.4;
			Tap(EDIKey::Work);
		}
		if (StepAge > 40.0) Fail(TEXT("repair:press"), FString::Printf(TEXT("the grille still %.0f%% bent after 40 s of pumping"), 100.f * L->Finish().Bend));
		return;
	}
	case EStep::Done:
	default:
		Quit();
		return;
	}
}
