#include "Repair/DIRepairHands.h"
#include "Vehicle/DIPartIds.h"

#include "CanvasItem.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "DeadIron.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DIKeys.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Repair/DIRepairSound.h"
#include "Repair/DIRepairTruck.h"
#include "Sim/Workshop/Finish.h"
#include "UI/DIPrompts.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"
#include "Workshop/DIWorkshopSubsystem.h"

// Keys from Settings > Controller > Key bindings (Game/DIKeys.h), either slot, or the action's pad button.
#define DI_PRESSED(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Pressed(InKey); }) || FDIKeys::PadJust(LocalPC(), EDIKey::A))
#define DI_DOWN(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Down(InKey); }) || FDIKeys::PadDown(LocalPC(), EDIKey::A))

namespace DIRepairHandsDetail
{
const FName RepairClaim(TEXT("repair"));
const FName HammerTool(TEXT("hammer"));
const FName RamTool(TEXT("ram"));
const FName JackTool(TEXT("jack"));
std::string Std(FName N) { return DIPartIds::Std(N); }
int32 Percent(double V) { return FMath::RoundToInt(100.0 * FMath::Clamp(V, 0.0, 1.0)); }

// Every place and shell of hers that can carry a finish.
TArray<FName> PartsOf(const UDITeardownComponent* T)
{
	TArray<FName> Out;
	if (!T || !T->Reg()) return Out;
	for (const DeadIronWorkshop::Place& P : T->Reg()->Places) Out.Add(FName(UTF8_TO_TCHAR(P.Id.c_str())));
	for (const DeadIronWorkshop::Fixed& F : T->Reg()->Shells) Out.Add(FName(UTF8_TO_TCHAR(F.Id.c_str())));
	return Out;
}

bool HasDents(const FDIPartFinish* F)
{
	if (!F) return false;
	for (const FDIPartDent& D : F->Dents)
		if (D.Depth > 0.f) return true;
	return false;
}

// How far the line Eye + Dir t passes from P, and t there.
double RayGap(const FVector& Eye, const FVector& Dir, const FVector& P, double& OutAlong)
{
	OutAlong = FVector::DotProduct(P - Eye, Dir);
	return FVector::Dist(Eye + Dir * FMath::Max(0.0, OutAlong), P);
}
} // namespace DIRepairHandsDetail
using namespace DIRepairHandsDetail;

UDIRepairHands::UDIRepairHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (Before the workshop looks this frame: Docs/Kit.md, ClaimAim.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

void UDIRepairHands::BeginPlay()
{
	Super::BeginPlay();
	HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIRepairHands::DrawHud);
}

void UDIRepairHands::EndPlay(const EEndPlayReason::Type Reason)
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	Super::EndPlay(Reason);
}

APawn* UDIRepairHands::Pawn() const { return Cast<APawn>(GetOwner()); }

APlayerController* UDIRepairHands::LocalPC() const
{
	const APawn* P = Pawn();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

bool UDIRepairHands::IsLocalOwner() const { return LocalPC() != nullptr; }

bool UDIRepairHands::Pressed(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->WasInputKeyJustPressed(K);
}

bool UDIRepairHands::Down(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->IsInputKeyDown(K);
}

void UDIRepairHands::Say(const FString& S, float For)
{
	Said = S;
	SaidUntil = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + For;
}

void UDIRepairHands::ClientSay_Implementation(const FString& S)
{
	if (!S.IsEmpty()) Say(S);
}

void UDIRepairHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (LocalPC()) Local(DeltaTime);
}

// ---- the owner's machine ----

void UDIRepairHands::LookAlong(bool bWantDents, bool bWantBends, bool bWantPress)
{
	At = EAt::None;
	Target = DIRepair::FTarget();
	AtPress.Reset();
	LookNote.Reset();
	APlayerController* PC = LocalPC();
	if (!PC) return;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	Dir = Rot.Vector();
	AimDist = Reach;
	double Best = Reach;
	TArray<const AActor*> Trucks;
	if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
		{
			UDITeardownComponent* T = WT.Get();
			if (!T || !T->GetOwner()) continue;
			Trucks.Add(T->GetOwner());
			if (FVector::DistSquared(T->GetOwner()->GetActorLocation(), Eye) > FMath::Square(1500.0)) continue;
			// Her track rod: under her front axle (it has no mesh of its own: aimed at by its place).
			if (bWantBends)
				if (const UDIRepairTruck* R = UDIRepairTruck::Of(T->GetOwner()))
				{
					FVector Rod;
					double Along = 0;
					const bool bRodAt = R->TrackRod() > 0.f && R->RodAt(Rod);
					const double Gap = bRodAt ? RayGap(Eye, Dir, Rod, Along) : 0.0;
					if (bRodAt && (Gap >= 45.0 || Along <= 0 || Along >= Best + 60.0))
						LookNote = FString::Printf(TEXT("her bent track rod is %.0f cm off the look, %.0f cm along it"), Gap, Along);
					if (bRodAt && Gap < 45.0 && Along > 0 && Along < Best + 60.0)
					{
						Best = FMath::Min(Best, FMath::Max(1.0, Along - 40.0));
						At = EAt::Rod;
						Target = DIRepair::FTarget();
						Target.Truck = T;
						Target.Part = DIRepair::TrackRod();
						HitWorld = Rod;
					}
				}
			// (Her rod is under her, behind her bumper and grille from in front: looking at it past them is
			// looking at it. Only a bent part of hers in the way comes first. Build 17: her grille hid it.)
			const bool bAtRod = At == EAt::Rod && Target.Truck.Get() == T;
			double D = 0;
			FName P = T->PartAt(Eye, Dir, Best, D);
			if (P.IsNone() || D >= Best) continue;
			const FDIPartFinish* F = T->FinishOf(P);
			bool bDent = bWantDents && HasDents(F);
			bool bBend = bWantBends && F && F->Bend > 0.f && DeadIronRepair::Bendable(Std(P));
			if (bAtRod && !bDent && !bBend)
			{
				LookNote = FString::Printf(TEXT("looked past her %s at %.0f cm to her track rod"), *P.ToString(), D);
				continue;
			}
			// (A small part just in front of a dented or bent panel, a handle, a mirror, its glass or trim,
			// doesn't hide it: the panel within ThinFront cm behind it is the one you mean.)
			if (!bDent && !bBend)
			{
				const FName Was = P;
				double Nearest = D + ThinFront;
				for (const FName& Other : PartsOf(T))
				{
					if (Other == Was || T->IsGone(Other)) continue;
					const FDIPartFinish* QF = T->FinishOf(Other);
					const bool bQDent = bWantDents && HasDents(QF);
					const bool bQBend = bWantBends && QF && QF->Bend > 0.f && DeadIronRepair::Bendable(Std(Other));
					if (!bQDent && !bQBend) continue;
					const UStaticMeshComponent* C = T->MeshOf(Other);
					const FDIPartShape* S = ADITruck::PartShown(C) ? DIPartShapes::ShapeOf(T->Kind(), Other, C->GetStaticMesh()) : nullptr;
					double QD = 0;
					if (S && DIPartShapes::Trace(*S, C, Eye, Dir, Nearest, QD) && QD < Nearest)
					{
						Nearest = QD;
						P = Other, F = QF, bDent = bQDent, bBend = bQBend, D = QD;
					}
				}
				if (P != Was) LookNote = FString::Printf(TEXT("%s is in front of the %s: looked past it"), *Was.ToString(), *P.ToString());
				else LookNote = FString::Printf(TEXT("first met %s at %.0f cm (no dent or bend)"), *P.ToString(), D);
			}
			// (The first thing met is what you're looking at: a straight panel in front of a bent one hides it.)
			Best = D;
			At = bDent ? EAt::Dent : (bBend ? EAt::Bend : EAt::None);
			Target = DIRepair::FTarget();
			if (At != EAt::None)
			{
				Target.Truck = T;
				Target.Part = P;
				HitWorld = Eye + Dir * D;
			}
		}
	// Loose parts and the press: the world's own collision.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRepairAim), false);
	Q.AddIgnoredActor(GetOwner());
	Q.AddIgnoredActors(Trucks);
	if (const UDIWorkshopHands* WH = GetOwner()->FindComponentByClass<UDIWorkshopHands>())
		if (WH->Carrying()) Q.AddIgnoredActor(WH->Carrying());
	// (Nor anything riding on a truck: her lamps, levers, hook and the like are hers. A press riding in
	// her, a trailer fit-out's field press, is looked at like the shed's.)
	for (const AActor* Tr : Trucks)
	{
		TArray<AActor*> On;
		Tr->GetAttachedActors(On, true, true);
		for (const AActor* A : On)
			if (!UDIRepairSubsystem::IsPress(A)) Q.AddIgnoredActor(A);
	}
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * Best, ECC_Visibility, Q))
	{
		LookNote = FString::Printf(TEXT("the world's %s (%s) in the way at %.0f cm"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"),
			Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("?"), Hit.Distance);
		At = EAt::None;
		Target = DIRepair::FTarget();
		Best = Hit.Distance;
		AActor* A = Hit.GetActor();
		if (ADILoosePart* L = Cast<ADILoosePart>(A))
		{
			const FDIPartFinish& F = L->Finish();
			if (bWantDents && HasDents(&F)) At = EAt::Dent;
			else if (bWantBends && F.Bend > 0.f && DeadIronRepair::Bendable(Std(L->Part())) && DeadIronRepair::SmallEnough(L->Mass())) At = EAt::Bend;
			if (At != EAt::None)
			{
				Target.Loose = L;
				HitWorld = Hit.ImpactPoint;
			}
			// (A part lying in the press: still the press, to pump it.)
			else if (bWantPress && L->StowedOn() && UDIRepairSubsystem::IsPress(L->StowedOn()))
			{
				AtPress = L->StowedOn();
				At = EAt::Press;
			}
		}
		else if (bWantPress && UDIRepairSubsystem::IsPress(A))
		{
			AtPress = A;
			At = EAt::Press;
		}
	}
	AimDist = float(Best);
}

void UDIRepairHands::Local(float Dt)
{
	APlayerController* PC = LocalPC();
	Prompt.Reset();
	At = EAt::None;
	if (!PC || PC->bShowMouseCursor || Cast<ADITruck>(Pawn())) return;
	UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	const UDIWorkshopHands* WH = GetOwner()->FindComponentByClass<UDIWorkshopHands>();
	const ADILoosePart* Held = WH ? WH->Carrying() : nullptr;
	ToolNow = Kit ? Kit->InHand() : NAME_None;
	const bool bHammer = ToolNow == HammerTool, bRam = ToolNow == RamTool, bJack = ToolNow == JackTool;
	const bool bEmpty = !Held && Kit && Kit->HandsEmpty();
	if (!bHammer && !bRam && !bJack && !Held && !bEmpty)
	{
		Marks.Reset();
		return;
	}
	LookAlong(bHammer, bRam || bJack, Held != nullptr || bEmpty);
	// The jack only works on her (a loose part goes in the press or under the ram).
	if (bJack && Target.Loose.IsValid()) At = EAt::None;
	if (Held && At == EAt::Press) At = EAt::PressLay;
	// Looking at a dent's mark is looking at the dent: one on a panel's very edge (the top of a door frame)
	// can sit where the look slips past the metal to what's behind. The mark nearest the look, within half
	// its size of it and no further than the thing the look met, is the one you mean.
	if (bHammer && At != EAt::Dent && At != EAt::Press && At != EAt::PressLay)
	{
		const FMark* Best = nullptr;
		double BestGap = 0;
		for (const FMark& M : Marks)
		{
			double Along = 0;
			const double Gap = RayGap(Eye, Dir, M.At, Along);
			if (Along <= 0 || Along > Reach || Along > AimDist + 20.0 || Gap > M.Radius * 0.5) continue;
			if (!Best || Gap < BestGap) Best = &M, BestGap = Gap;
		}
		if (Best && Best->Of.IsSet() && HasDents(Best->Of.Finish()))
		{
			At = EAt::Dent;
			Target = Best->Of;
			HitWorld = Best->At;
			AimDist = float(FMath::Max(1.0, FVector::DotProduct(Best->At - Eye, Dir)));
			LookNote.Reset();
		}
	}
	if (bHammer)
	{
		MarksWait -= Dt;
		if (MarksWait <= 0.f)
		{
			MarksWait = 0.1f;
			FindMarks();
		}
	}
	else Marks.Reset();
	// Something of ours to do, nearer than anything of the workshop's: ours this frame.
	if (At != EAt::None && Kit) Kit->ClaimAim(FMath::Max(1.f, AimDist - 1.f), RepairClaim);
	if (Kit && At != EAt::None && Kit->ClaimedBy() != RepairClaim && Kit->ClaimedAim() < AimDist - 1.f) return;
	const bool bClick = DI_PRESSED(Work), bHeld = DI_DOWN(Work), bE = DI_PRESSED(Interact);
	if (bHammer) UseHammer(bClick, bHeld);
	else if (bRam) UsePull(DeadIronRepair::EPull::Ram, bClick, bHeld, Dt);
	else if (bJack) UsePull(DeadIronRepair::EPull::Jack, bClick, bHeld, Dt);
	else UsePress(bClick, bE);
}

void UDIRepairHands::UseHammer(bool bClick, bool bHeld)
{
	if (At != EAt::Dent)
	{
		Swinging.bHeld = false;
		Prompt = Marks.Num() > 0 ? TEXT("Body hammer: look at a marked dent, hold Left mouse to tap it out (in time with the ring: quicker)")
								 : TEXT("Body hammer: no dents near you");
		return;
	}
	const FDIPartFinish* F = Target.Finish();
	if (!F) return;
	const DeadIronWorkshop::PartFinish Sim = F->ToSim();
	const FName Kind = Target.Kind();
	UStaticMeshComponent* Mesh = Target.Mesh();
	const DeadIronSim::V3 P = DIRepair::PartPoint(Kind, Mesh, HitWorld);
	const int32 Dent = DeadIronRepair::DentAt(Sim, P);
	Prompt = FString::Printf(TEXT("Left mouse (hold): tap out the %s's dents, %d left   In time with the ring: quicker"), *Target.Label(),
		DeadIronRepair::Dented(Sim));
	if (Swinging.Streak > 0) Prompt += FString::Printf(TEXT("\nIn time x%d"), FMath::Min(Swinging.Streak, DeadIronRepair::Tune().StreakMost + 1));
	const double Now = GetWorld()->GetTimeSeconds();
	bool bInTime = false;
	const double Strength = DeadIronRepair::Swing(Swinging, Now, bClick, bHeld, &bInTime);
	if (Strength <= 0) return;
	// Heard at once on this machine; the host's tap follows.
	const double Tone = Dent >= 0 ? DeadIronRepair::ToneOf(Sim.Dents[size_t(Dent)].Depth) : 1.0;
	DIRepairSound::Play(this, EDIRepairSound::Tap, HitWorld, float(Tone));
	ServerTap(Target.Truck.Get(), Target.Part, Target.Loose.Get(), FVector(P.x, P.y, P.z) * 100.0, float(Strength));
}

void UDIRepairHands::UsePull(DeadIronRepair::EPull How, bool bClick, bool bHeld, float Dt)
{
	const bool bRam = How == DeadIronRepair::EPull::Ram;
	if (At != EAt::Bend && At != EAt::Rod)
	{
		JackSend = 0.f;
		// (The jack's other work is the workshop's: say nothing over it.)
		if (bRam) Prompt = TEXT("Portable ram: look at a bent part, or under her front axle at a bent track rod");
		return;
	}
	double Bent = 0;
	if (At == EAt::Rod)
	{
		const UDIRepairTruck* R = Target.Truck.IsValid() ? UDIRepairTruck::Of(Target.Truck->GetOwner()) : nullptr;
		Bent = R ? R->TrackRod() : 0.0;
	}
	else if (const FDIPartFinish* F = Target.Finish()) Bent = F->Bend;
	const FString What = Target.Label();
	if (bRam)
	{
		Prompt = FString::Printf(TEXT("Left mouse: pump the ram to push the %s straight (%d%% bent)"), *What, Percent(Bent));
		if (!bClick) return;
		DIRepairSound::Play(this, EDIRepairSound::Pump, HitWorld);
		ServerPull(Target.Truck.Get(), Target.Part, Target.Loose.Get(), uint8(How), 0.f);
		return;
	}
	Prompt = FString::Printf(TEXT("Left mouse (hold): jack the %s straight (%d%% bent)"), *What, Percent(Bent));
	if (!bHeld)
	{
		JackSend = 0.f;
		return;
	}
	JackSend += Dt;
	if (JackSend >= 0.2f)
	{
		ServerPull(Target.Truck.Get(), Target.Part, nullptr, uint8(How), JackSend);
		JackSend = 0.f;
	}
}

void UDIRepairHands::UsePress(bool bClick, bool bE)
{
	AActor* Press = AtPress.Get();
	UDIRepairSubsystem* Sub = UDIRepairSubsystem::Get(this);
	if (!Press || !Sub) return;
	if (At == EAt::PressLay)
	{
		const UDIWorkshopHands* WH = GetOwner()->FindComponentByClass<UDIWorkshopHands>();
		const ADILoosePart* L = WH ? WH->Carrying() : nullptr;
		const FString Why = UDIRepairSubsystem::PressRefusal(L);
		if (!Why.IsEmpty()) Prompt = FString::Printf(TEXT("The bench press: %s"), *Why);
		else if (L && L->Finish().Bend <= 0.f) Prompt = FString::Printf(TEXT("The %s is straight: no need for the press"), *L->Label());
		else if (const ADILoosePart* In = Sub->InPress(Press)) Prompt = FString::Printf(TEXT("The press has the %s in it: take it out first"), *In->Label());
		else
		{
			Prompt = FString::Printf(TEXT("Left mouse: lay the %s in the press"), *L->Label());
			if (bE || bClick)
			{
				// (The press takes it: not a put-down at the square as well. These hands tick first.)
				if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->TakeWorkPress(TEXT("repair"));
				ServerLayInPress(Press);
			}
		}
		return;
	}
	const ADILoosePart* In = Sub->InPress(Press);
	if (!In)
	{
		Prompt = TEXT("The bench press: carry a bent part here and press Left mouse to lay it in");
		return;
	}
	if (In->Finish().Bend <= 0.f)
	{
		Prompt = FString::Printf(TEXT("The %s is straight: pick it up"), *In->Label());
		return;
	}
	Prompt = FString::Printf(TEXT("Left mouse: pump the press (the %s, %d%% bent)"), *In->Label(), Percent(In->Finish().Bend));
	if (!bClick) return;
	DIRepairSound::Play(this, EDIRepairSound::Pump, Press->GetActorLocation() + FVector(0, 0, 130));
	ServerPumpPress(Press);
}

void UDIRepairHands::FindMarks()
{
	Marks.Reset();
	UWorld* W = GetWorld();
	if (!W) return;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRepairMarks), false);
	Q.AddIgnoredActor(GetOwner());
	TArray<const AActor*> Trucks;
	if (const UDIWorkshopSubsystem* WS = UDIWorkshopSubsystem::Get(this))
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : WS->All())
			if (const UDITeardownComponent* T = WT.Get())
				if (T->GetOwner()) Trucks.Add(T->GetOwner());
	Q.AddIgnoredActors(Trucks);
	const DeadIronSim::V3 AimP = Target.IsSet() && At == EAt::Dent ? DIRepair::PartPoint(Target.Kind(), Target.Mesh(), HitWorld) : DeadIronSim::V3();
	auto Add = [&](FName Kind, const UStaticMeshComponent* C, const FDIPartFinish& F, bool bAimedPart, const AActor* Ignore, const DIRepair::FTarget& Of) {
		if (!ADITruck::PartShown(C)) return;
		const DeadIronWorkshop::PartFinish Sim = bAimedPart ? F.ToSim() : DeadIronWorkshop::PartFinish();
		const int32 Aimed = bAimedPart ? DeadIronRepair::DentAt(Sim, AimP) : -1;
		for (int32 I = 0; I < F.Dents.Num() && Marks.Num() < 48; ++I)
		{
			const FDIPartDent& D = F.Dents[I];
			if (D.Depth <= 0.f) continue;
			const FVector P = DIRepair::WorldOf(Kind, C, DeadIronSim::V3(D.At.X, D.At.Y, D.At.Z));
			if (FVector::DistSquared(P, Eye) > FMath::Square(MarkReach)) continue;
			// (Facing you: you look into it, the way it goes in.)
			const FVector In = DIRepair::WorldDir(Kind, C, DeadIronSim::V3(D.Into.X, D.Into.Y, D.Into.Z));
			if (FVector::DotProduct(In, P - Eye) <= 0.0) continue;
			// (Not behind a wall or another part of the world.)
			FCollisionQueryParams Q2 = Q;
			if (Ignore) Q2.AddIgnoredActor(Ignore);
			FHitResult Hit;
			if (W->LineTraceSingleByChannel(Hit, Eye, P - (P - Eye).GetSafeNormal() * 12.0, ECC_Visibility, Q2)) continue;
			FMark M;
			M.At = P;
			M.In = In.GetSafeNormal();
			M.Radius = FMath::Max(5.f, D.R * 100.f * 0.85f);
			M.Share = float(DeadIronRepair::DentShare(D.Depth));
			M.bAimed = Aimed == I;
			M.Of = Of;
			Marks.Add(M);
		}
	};
	if (const UDIWorkshopSubsystem* WS = UDIWorkshopSubsystem::Get(this))
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : WS->All())
		{
			const UDITeardownComponent* T = WT.Get();
			if (!T || !T->GetOwner() || FVector::DistSquared(T->GetOwner()->GetActorLocation(), Eye) > FMath::Square(MarkReach + 700.0)) continue;
			for (const FName& P : PartsOf(T))
			{
				const FDIPartFinish* F = T->IsGone(P) ? nullptr : T->FinishOf(P);
				if (!HasDents(F)) continue;
				DIRepair::FTarget Of;
				Of.Truck = const_cast<UDITeardownComponent*>(T);
				Of.Part = P;
				Add(T->Kind(), T->MeshOf(P), *F, Target.Truck.Get() == T && Target.Part == P, nullptr, Of);
			}
		}
	for (TActorIterator<ADILoosePart> It(W); It; ++It)
	{
		if (FVector::DistSquared(It->GetActorLocation(), Eye) > FMath::Square(MarkReach + 200.0) || !HasDents(&It->Finish())) continue;
		DIRepair::FTarget Of;
		Of.Loose = *It;
		Add(It->Kind(), It->MeshComponent(), It->Finish(), Target.Loose.Get() == *It, *It, Of);
	}
}

void UDIRepairHands::DrawHud(AHUD* Hud, UCanvas* Canvas)
{
	APlayerController* PC = LocalPC();
	if (!Hud || !Canvas || !PC || Hud->PlayerOwner != PC) return;
	// The hammer's marks: contour lines on the metal round each dent, like a map's. Green round its edge,
	// orange inside that while it is still worth taking out, red at the middle while it is deep. As a dent
	// comes out its red ring goes, then its orange, until only the green is left; then it is gone. The one
	// you're aimed at is drawn bolder. (On the HUD, not on the paint: nothing to z-fight.)
	if (Marks.Num() > 0)
	{
		struct FRing { float Size; float From; FLinearColor Colour; };
		static const FRing Rings[] = {
			{1.00f, 0.00f, FLinearColor(0.20f, 0.90f, 0.25f)},   // green: the dent's edge, shown while there is any dent
			{0.66f, 0.25f, FLinearColor(1.00f, 0.55f, 0.08f)},   // orange: a quarter of a deep dent and more
			{0.33f, 0.55f, FLinearColor(0.95f, 0.10f, 0.06f)},   // red: over half a deep dent
		};
		constexpr int32 Segs = 24;
		for (const FMark& M : Marks)
		{
			if (Canvas->Project(M.At).Z <= 0.0) continue;
			// Two ways across the panel there, square to the way the dent goes in.
			FVector U, V;
			M.In.FindBestAxisVectors(U, V);
			for (const FRing& Ring : Rings)
			{
				if (M.Share < Ring.From) continue;
				const float R = M.Radius * Ring.Size;
				FVector2D Pts[Segs];
				bool bSeen = true;
				for (int32 K = 0; K < Segs && bSeen; ++K)
				{
					const float A = 2.f * PI * K / Segs;
					const FVector S = Canvas->Project(M.At + (U * FMath::Cos(A) + V * FMath::Sin(A)) * R);
					bSeen = S.Z > 0.0;
					Pts[K] = FVector2D(S.X, S.Y);
				}
				if (!bSeen) continue;
				FLinearColor C = Ring.Colour;
				C.A = M.bAimed ? 1.f : 0.75f;
				for (int32 K = 0; K < Segs; ++K)
				{
					FCanvasLineItem L(Pts[K], Pts[(K + 1) % Segs]);
					L.SetColor(C);
					L.LineThickness = M.bAimed ? 3.f : 2.f;
					L.BlendMode = SE_BLEND_Translucent;
					Canvas->DrawItem(L);
				}
			}
		}
	}
	// What you're at, and what was said back: the band above the hot bar (UI/DIPrompts.h).
	if (!Prompt.IsEmpty()) FDIPrompts::Add(Prompt);
	if (!Said.IsEmpty() && GetWorld() && GetWorld()->GetTimeSeconds() < SaidUntil) FDIPrompts::Said(Said);
}

// ---- host ----

bool UDIRepairHands::HostNearTo(const FVector& Where) const
{
	const AActor* O = GetOwner();
	return O && FVector::DistSquared(O->GetActorLocation(), Where) <= FMath::Square(HostNear);
}

void UDIRepairHands::ServerTap_Implementation(UDITeardownComponent* T, FName Part, ADILoosePart* L, FVector_NetQuantize10 AtCm, float Strength)
{
	const UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	HostTaps++;
	auto Refused = [this](const TCHAR* Why) { HostTapsRefused++; HostTapWhy = Why; };
	if (!Kit || Kit->InHand() != HammerTool) return Refused(TEXT("no hammer in hand"));
	// (No quicker than a hand can swing; no harder than the best streak.)
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - HostLastTap < DeadIronRepair::Tune().Fastest * 0.7) return Refused(TEXT("quicker than a hand swings"));
	HostLastTap = Now;
	const DeadIronRepair::RepairTuning& RT = DeadIronRepair::Tune();
	const double Most = RT.InTime + RT.StreakAdd * RT.StreakMost;
	DIRepair::FTarget Tg;
	Tg.Truck = L ? nullptr : T;
	Tg.Part = Part;
	Tg.Loose = L;
	UStaticMeshComponent* Mesh = Tg.Mesh();
	if (!Tg.IsSet() || !Mesh || !HostNearTo(Mesh->Bounds.Origin)) return Refused(!Tg.IsSet() || !Mesh ? TEXT("no panel") : TEXT("too far from the panel"));
	const DeadIronSim::V3 P(AtCm.X / 100.0, AtCm.Y / 100.0, AtCm.Z / 100.0);
	DeadIronRepair::TapResult R;
	// (The hammer alone is slow; the shed's panel beating kit's dollies take three times as much near it.
	// Upgrades/, Docs/Upgrades.md.)
	const double HammerRate = DeadIronRepair::Tune().HammerAlone * UDIUpgradeSubsystem::Boost(this, TEXT("dent"), Mesh->Bounds.Origin);
	DIRepair::HostEdit(Tg, [&](DeadIronWorkshop::PartFinish& F) {
		R = DeadIronRepair::Tap(F, P, FMath::Clamp(double(Strength), 0.0, Most), HammerRate);
		return R.Took > 0;
	});
	HostTookM += R.Took;
	if (R.Took <= 0) HostTapWhy = R.bHit ? TEXT("hit a dent, took nothing") : TEXT("met no dent there");
	const FVector Where = DIRepair::WorldOf(Tg.Kind(), Mesh, P);
	HostSound(uint8(EDIRepairSound::Tap), Where, float(R.Tone));
	if (R.bPanelDone && R.bHit)
	{
		HostSound(uint8(EDIRepairSound::Flat), Where);
		ClientSay(FString::Printf(TEXT("The %s is flat. Where the paint was knocked off it still wants primer and paint."), *Tg.Label()));
	}
	else if (R.bDentOut) HostSound(uint8(EDIRepairSound::Ding), Where);
}

void UDIRepairHands::ServerPull_Implementation(UDITeardownComponent* T, FName Part, ADILoosePart* L, uint8 How, float Dt)
{
	const UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	const DeadIronRepair::EPull Pull = DeadIronRepair::EPull(How);
	const bool bRam = Pull == DeadIronRepair::EPull::Ram;
	if (!Kit || (bRam ? Kit->InHand() != RamTool : (Pull != DeadIronRepair::EPull::Jack || Kit->InHand() != JackTool || L))) return;
	const double Amount = DeadIronRepair::PullAmount(Pull, FMath::Clamp(double(Dt), 0.0, 0.3));
	if (Amount <= 0) return;
	FVector Where;
	FString Label;
	DeadIronRepair::PullResult R;
	if (!L && T && Part == DIRepair::TrackRod())
	{
		// Her track rod (UDIRepairTruck): straightened as a part is, stopping at straight.
		UDIRepairTruck* RT = UDIRepairTruck::Of(T->GetOwner());
		if (!RT || !RT->RodAt(Where) || !HostNearTo(Where)) return;
		DeadIronWorkshop::PartFinish Rod;
		Rod.Bend = RT->TrackRod();
		R = DeadIronRepair::Straighten(Rod, Amount);
		if (R.Took <= 0) return;
		RT->HostSetRod(float(Rod.Bend));
		Label = TEXT("track rod");
	}
	else
	{
		DIRepair::FTarget Tg;
		Tg.Truck = L ? nullptr : T;
		Tg.Part = Part;
		Tg.Loose = L;
		UStaticMeshComponent* Mesh = Tg.Mesh();
		if (!Tg.IsSet() || !Mesh || !HostNearTo(Mesh->Bounds.Origin)) return;
		const FName Id = L ? L->Part() : Part;
		if (!DeadIronRepair::Bendable(Std(Id)) || (L && !DeadIronRepair::SmallEnough(L->Mass()))) return;
		DIRepair::HostEdit(Tg, [&](DeadIronWorkshop::PartFinish& F) {
			R = DeadIronRepair::Straighten(F, Amount);
			return R.Took > 0;
		});
		if (R.Took <= 0) return;
		Where = Mesh->Bounds.Origin;
		Label = Tg.Label();
	}
	if (bRam) HostSound(uint8(EDIRepairSound::Pump), Where);
	else if (FMath::FRand() < 0.5f) HostSound(uint8(FMath::RandBool() ? EDIRepairSound::Creak : EDIRepairSound::Stroke), Where);
	if (R.bStraight)
	{
		HostSound(uint8(EDIRepairSound::Clunk), Where);
		ClientSay(FString::Printf(TEXT("The %s is straight"), *Label));
	}
}

void UDIRepairHands::ServerLayInPress_Implementation(AActor* Press)
{
	UDIRepairSubsystem* Sub = UDIRepairSubsystem::Get(this);
	UDIWorkshopHands* WH = GetOwner()->FindComponentByClass<UDIWorkshopHands>();
	ADILoosePart* L = WH ? WH->Carrying() : nullptr;
	if (!Sub || !L || !UDIRepairSubsystem::IsPress(Press) || !HostNearTo(Press->GetActorLocation())) return;
	FString Why = UDIRepairSubsystem::PressRefusal(L);
	if (Why.IsEmpty())
		if (const ADILoosePart* In = Sub->InPress(Press)) Why = FString::Printf(TEXT("the press has the %s in it"), *In->Label());
	if (!Why.IsEmpty())
	{
		ClientSay(Why);
		return;
	}
	ADILoosePart* Let = WH->HostHandOver();
	if (!Let) return;
	if (!Sub->HostLayInPress(Press, Let, Why))
	{
		Let->HostDrop();
		ClientSay(Why);
		return;
	}
	HostSound(uint8(EDIRepairSound::Stroke), Press->GetActorLocation() + FVector(0, 0, 100));
}

void UDIRepairHands::ServerPumpPress_Implementation(AActor* Press)
{
	UDIRepairSubsystem* Sub = UDIRepairSubsystem::Get(this);
	if (!Sub || !UDIRepairSubsystem::IsPress(Press) || !HostNearTo(Press->GetActorLocation())) return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - HostLastTap < 0.15) return;
	HostLastTap = Now;
	bool bStraight = false, bPumped = false;
	const FString Text = Sub->HostPumpPress(Press, bStraight, bPumped);
	const FVector Where = Press->GetActorLocation() + FVector(0, 0, 130);
	if (bPumped) HostSound(uint8(EDIRepairSound::Pump), Where);
	if (bStraight) HostSound(uint8(EDIRepairSound::Clunk), Where - FVector(0, 0, 30));
	if (!Text.IsEmpty()) ClientSay(Text);
}

void UDIRepairHands::MulticastSound_Implementation(uint8 Which, FVector_NetQuantize Where, float Tone)
{
	// (The tapper and the pumper heard their own as they did it.)
	const EDIRepairSound S = EDIRepairSound(Which);
	if ((S == EDIRepairSound::Tap || S == EDIRepairSound::Pump) && IsLocalOwner()) return;
	DIRepairSound::Play(this, S, Where, Tone);
}
