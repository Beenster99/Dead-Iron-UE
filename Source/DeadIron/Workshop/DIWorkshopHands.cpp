#include "Workshop/DIWorkshopHands.h"
#include "Scrap/DIScrapHands.h"

#include "Loop/DITruckLoop.h"
#include "DeadIron.h"
#include "UI/Front/DIStyle.h"
#include "Game/DISoundBank.h"
#include "Bench/DIAirCompressor.h"
#include "Cargo/DICargoComponent.h"
#include "Gear/DILoadSpace.h"
#include "Vehicle/DIPartIds.h"
#include "Sim/Workshop/Threads.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "GameFramework/PlayerState.h"
#include "Game/DISoundReach.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "UI/DIPrompts.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Game/DIKeys.h"
// [front end] Keys from Settings > Controller > Key bindings (Game/DIKeys.h), either slot.
// (Each key slot, or the action's controller button by Dead Iron's LB rules: Game/DIKeys, Docs/Controller.md.)
#define DI_PRESSED(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Pressed(InKey); }) || FDIKeys::PadJust(LocalPC(), EDIKey::A))
#define DI_DOWN(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Down(InKey); }) || FDIKeys::PadDown(LocalPC(), EDIKey::A))


#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kit/DILcdScreen.h"
#include "Engine/Canvas.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "Gear/Gear.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Fx/DIAuthoredFx.h"
#include "Kit/DIKitComponent.h"
#include "NiagaraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Workshop/Finish.h"
#include "Sim/Workshop/FinePaint.h"
#include "Sim/Workshop/HoldPose.h"
#include "Sound/SoundBase.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Workshop/DIEngineCrane.h"
#include "Workshop/DIFallenBolt.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Workshop/DILoosePart.h"
#include "Sim/Condition/Filler.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DISprayFx.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopSubsystem.h"

namespace DIWorkshopHandsDetail
{
using namespace DeadIronWorkshop;

std::string Std(FName N) { return DIPartIds::Std(N); }
FString Un(const char* S) { return UTF8_TO_TCHAR(S); }

const TCHAR* ToolName(EDIWorkTool T)
{
	switch (T)
	{
	case EDIWorkTool::Hands: return TEXT("Hands");
	case EDIWorkTool::Spanner: return TEXT("Torque wrench");
	case EDIWorkTool::Screwdriver: return TEXT("Screwdriver");
	case EDIWorkTool::Jack: return TEXT("Jack");
	case EDIWorkTool::Blaster: return TEXT("Sandblaster");
	case EDIWorkTool::Primer: return TEXT("Primer gun");
	case EDIWorkTool::SprayGun: return TEXT("Spray gun");
	case EDIWorkTool::Filler: return TEXT("Body filler");
	case EDIWorkTool::Impact: return TEXT("Impact wrench");
	default: return TEXT("");
	}
}

// The tool the player's kit has in hand, as the workshop's (Kit/DIKitComponent: the hot bar).
const FName WorkshopBusy(TEXT("workshop"));
EDIWorkTool ToolFromKit(const UDIKitComponent* K)
{
	if (!K) return EDIWorkTool::Hands;
	if (K->Carrying()) return EDIWorkTool::Other;
	if (!K->HandsBusyWith().IsNone())
	{
		if (K->HandsBusyWith() != WorkshopBusy) return EDIWorkTool::Other;
		// (A part in the hands with the sandblaster or a gun out with it: held up to work on.)
		const FName B = K->InHand();
		if (B == TEXT("blaster")) return EDIWorkTool::Blaster;
		if (B == TEXT("primerGun")) return EDIWorkTool::Primer;
		if (B == TEXT("sprayGun")) return EDIWorkTool::SprayGun;
		return EDIWorkTool::Hands;
	}
	const FName T = K->InHand();
	if (T.IsNone()) return EDIWorkTool::Hands;
	if (T == TEXT("spanner")) return EDIWorkTool::Spanner;
	if (T == TEXT("screwdriver")) return EDIWorkTool::Screwdriver;
	if (T == TEXT("jack")) return EDIWorkTool::Jack;
	if (T == TEXT("blaster")) return EDIWorkTool::Blaster;
	if (T == TEXT("primerGun")) return EDIWorkTool::Primer;
	if (T == TEXT("sprayGun")) return EDIWorkTool::SprayGun;
	if (T == TEXT("filler")) return EDIWorkTool::Filler;
	if (T == TEXT("impactWrench")) return EDIWorkTool::Impact;
	return EDIWorkTool::Other;
}

// The tools that turn fixings: the torque wrench and the impact wrench on bolts, the screwdriver on screws.
bool OnFixings(EDIWorkTool T) { return T == EDIWorkTool::Spanner || T == EDIWorkTool::Screwdriver || T == EDIWorkTool::Impact; }
DeadIronWorkshop::ETool FixingTool(EDIWorkTool T)
{
	return T == EDIWorkTool::Screwdriver ? DeadIronWorkshop::ETool::Screwdriver
		: (T == EDIWorkTool::Spanner || T == EDIWorkTool::Impact ? DeadIronWorkshop::ETool::Spanner : DeadIronWorkshop::ETool::None);
}

// The colour of the paint on a part as it is drawn (its first painted slot's Color), for the blast's dust.
FColor PaintDustOf(const UStaticMeshComponent* M)
{
	if (M)
		for (int32 I = 0; I < M->GetNumMaterials(); ++I)
			if (const UMaterialInstanceDynamic* D = Cast<UMaterialInstanceDynamic>(M->GetMaterial(I)))
			{
				FLinearColor L;
				if (D->GetVectorParameterValue(TEXT("Color"), L)) return (L * 0.85f + FLinearColor(0.05f, 0.05f, 0.04f)).ToFColor(true);
			}
	return FColor(200, 180, 140);
}

bool IsSprayTool(EDIWorkTool T) { return T == EDIWorkTool::Blaster || T == EDIWorkTool::Primer || T == EDIWorkTool::SprayGun; }

// A point's distance from a line (Start along unit Dir), and how far along it is.
double OffLine(const FVector& P, const FVector& Start, const FVector& Dir, double& OutAlong)
{
	OutAlong = FVector::DotProduct(P - Start, Dir);
	return FVector::Dist(P, Start + Dir * OutAlong);
}

// A part's lifting eye in the world, on her (drawn by C) or loose (its own transform).
bool EyeOf(FName Kind, FName Part, const FTransform& T, FVector& Out)
{
	const Place* P = DIPartShapes::PlaceOf(Kind, Part);
	if (!P || !P->bEye) return false;
	Out = T.TransformPosition(DIPartShapes::ToMesh(Kind, P->Eye));
	return true;
}

FString TruckLabel(const UDITeardownComponent* T, FName Part) { return T ? DIPartShapes::Label(T->Kind(), Part) : Part.ToString(); }

FString Capital(FString S)
{
	if (S.Len()) S[0] = FChar::ToUpper(S[0]);
	return S;
}

// A dark copy under the words and then the words, centred on X with their foot at Y: read on any paint.
// Their height back.
float DrawLabel(UCanvas* Canvas, const FString& Text, float X, float Y, const FLinearColor& Col)
{
	UFont* Font = FDIStyle::Font(EDIFace::Label);
	if (!Canvas || !Font || Text.IsEmpty()) return 0.f;
	float W = 0.f, H = 0.f;
	Canvas->TextSize(Font, Text, W, H);
	const float L = X - W * 0.5f, T = Y - H;
	Canvas->SetDrawColor(FColor(0, 0, 0, 220));
	Canvas->DrawText(Font, Text, L + 1.5f, T + 1.5f);
	Canvas->SetDrawColor(Col.ToFColor(true));
	Canvas->DrawText(Font, Text, L, T);
	return H;
}
} // namespace DIWorkshopHandsDetail
using namespace DIWorkshopHandsDetail;

UDIWorkshopHands::UDIWorkshopHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

UDIWorkshopHands::~UDIWorkshopHands() = default;

void UDIWorkshopHands::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDIWorkshopHands, InHand);
	DOREPLIFETIME(UDIWorkshopHands, Held);
	DOREPLIFETIME(UDIWorkshopHands, Crane);
	// (Not back to its owner, whose own machine says when it fires: a stale copy coming back could start
	// the loop again after they had let go.)
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, Firing, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, bHammer, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, Body, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, BodyAt, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, BodyNormal, COND_SkipOwner);
	DOREPLIFETIME(UDIWorkshopHands, JetColour);
	DOREPLIFETIME(UDIWorkshopHands, JetOn);
	DOREPLIFETIME(UDIWorkshopHands, JetPart);
	// (Its owner draws its own turning from its keys.)
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, Turn, COND_SkipOwner);
	// (The part held up: its holder's own machine turns it; the others are told.)
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, HoldTurnRep, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, HoldDistRep, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, HoldYawRep, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UDIWorkshopHands, HoldCursorRep, COND_SkipOwner);
}

APawn* UDIWorkshopHands::Pawn() const { return Cast<APawn>(GetOwner()); }

APlayerController* UDIWorkshopHands::LocalPC() const
{
	const APawn* P = Pawn();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDIWorkshopHands::BeginPlay()
{
	Super::BeginPlay();
	HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIWorkshopHands::DrawHud);
	Loop = NewObject<UAudioComponent>(GetOwner());
	Loop->bAutoActivate = false;
	DISoundReach::Apply(Loop, DeadIronSim::EReach::Tool);
	Loop->SetupAttachment(GetOwner()->GetRootComponent());
	// Heard round the shed and fading out across the yard, not at full strength everywhere (0.5.2: the
	// blaster heard from anywhere on the map).
	Loop->bOverrideAttenuation = true;
	Loop->AttenuationOverrides.bAttenuate = true;
	Loop->AttenuationOverrides.bSpatialize = true;
	Loop->AttenuationOverrides.AttenuationShape = EAttenuationShape::Sphere;
	Loop->AttenuationOverrides.AttenuationShapeExtents = FVector(400.f, 0.f, 0.f);
	Loop->AttenuationOverrides.FalloffDistance = 2600.f;
	Loop->RegisterComponent();
	BodyLoop = NewObject<UAudioComponent>(GetOwner());
	BodyLoop->bAutoActivate = false;
	DISoundReach::Apply(BodyLoop, DeadIronSim::EReach::Tool);
	BodyLoop->SetupAttachment(GetOwner()->GetRootComponent());
	BodyLoop->RegisterComponent();
	HammerLoop = NewObject<UAudioComponent>(GetOwner());
	HammerLoop->bAutoActivate = false;
	DISoundReach::Apply(HammerLoop, DeadIronSim::EReach::Tool);
	HammerLoop->SetupAttachment(GetOwner()->GetRootComponent());
	HammerLoop->RegisterComponent();
}

void UDIWorkshopHands::EndPlay(const EEndPlayReason::Type Reason)
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	TurnWithLook(false);
	WorkCursor(false, 0.f);
	if (Job) Job->End();
	// (A bolt left half turned: back among the heads.)
	if (UDITeardownComponent* T = TurnShown.Truck; IsValid(T)) T->SetTurning(TurnShown.Part, TurnShown.Bolt, false);
	TurnShown = FDIBoltTurn();
	if (GetOwnerRole() == ROLE_Authority)
	{
		// Leaving: what they carried is put down, the crane let go.
		if (Held) Held->HostDrop();
		if (Crane) Crane->HostLetGo();
	}
	Super::EndPlay(Reason);
}

void UDIWorkshopHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TickDust(DeltaTime);
	if (GetOwnerRole() == ROLE_Authority)
	{
		// A jack being pumped or let down.
		UDITeardownComponent* T = PumpOn.Get();
		if (T && PumpRate != 0.f && HostNearTruck(T, NAME_None))
		{
			// (The jacks go at their own pace: the heavy lift trolley jack lifts more, not faster. Docs/Upgrades.md.)
			T->HostPumpJack(PumpWheel, PumpRate, DeltaTime);
			// At the jack: a stroke of its handle going up (her weight groaning onto it now and then), the
			// release valve's hiss coming down (Tools/workshop/make_jack_sounds.py).
			FVector At = GetOwner()->GetActorLocation(), Along;
			if (T->JackPlaceAt(PumpWheel, At, Along)) At.Z -= 30.0;
			PumpClock += DeltaTime;
			if (PumpRate > 0.f && PumpClock > 0.7f)
			{
				PumpClock = 0.f;
				HostSound(ESound::JackStroke, At);
				if (++JackStrokes % 4 == 2 && T->JackLift(PumpWheel) > 0.03f) HostSound(ESound::JackCreak, At);
			}
			else if (PumpRate < 0.f && PumpClock > 1.2f)
			{
				PumpClock = 0.f;
				if (T->JackLift(PumpWheel) > 0.f) HostSound(ESound::JackLower, At);
			}
		}
		// A jet left going with no spray tool in hand (the owner's machine stops it; this is the host's own
		// guard, should that word not come).
		if (Firing && !IsSprayTool(InHand))
		{
			Firing = 0;
			OnRep_Firing();
		}
		if (Body && InHand != EDIWorkTool::Filler)
		{
			Body = 0;
			OnRep_Body();
		}
		if (bHammer && InHand != EDIWorkTool::Impact)
		{
			bHammer = false;
			OnRep_Hammer();
		}
		// What they held is gone (fitted by someone else, or destroyed).
		if (Held && Held->Holder() != Pawn()) Held = nullptr;
		if (Crane && Crane->Pusher() != Pawn()) Crane = nullptr;
		// A stroke of the crane's pump handle: its clunk.
		if (Crane && Crane->Rig().Strokes() != CraneStrokesHeard)
		{
			CraneStrokesHeard = Crane->Rig().Strokes();
			HostSound(ESound::Pump, Crane->HookPoint()->GetComponentLocation());
		}
		// A part or the crane in the hands: the kit's hands are busy with it.
		if (UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner()))
		{
			// (Key 1 on the kit's hot bar while a part or the crane is in your hands: let go of it.)
			if (!bKitBound)
			{
				bKitBound = true;
				Kit->BusyLetGo.AddWeakLambda(this, [this](FName By) {
					if (By != WorkshopBusy) return;
					if (Held) Held->HostDrop();
					if (Crane) Crane->HostLetGo();
					Held = nullptr;
					Crane = nullptr;
				});
			}
			const bool bBusy = Held || Crane;
			// (The sandblaster and the guns can come out with a part in the hands: it is held up to work on.)
			if (bBusy && Kit->HandsBusyWith() != WorkshopBusy) Kit->SetHandsBusy(WorkshopBusy, Held && !Crane ? TArray<FName>{TEXT("blaster"), TEXT("primerGun"), TEXT("sprayGun")} : TArray<FName>());
			else if (!bBusy && Kit->HandsBusyWith() == WorkshopBusy) Kit->ClearHandsBusy(WorkshopBusy);
		}
	}
	if (LocalPC())
	{
		Local(DeltaTime);
		ShowWrench(DeltaTime);
	}
	if (GetNetMode() != NM_DedicatedServer) ShowTurn(DeltaTime);
	if (bCursor && !LocalPC()) WorkCursor(false, DeltaTime);   // (no longer theirs to look through)
	// (Every machine, the host's too: it is the host's pose that the part's attachment carries to the others.)
	ShowHold(DeltaTime);
	FrameHold(DeltaTime);
}

// ---- the owner's machine ----

bool UDIWorkshopHands::Pressed(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->WasInputKeyJustPressed(K);
}

bool UDIWorkshopHands::Down(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->IsInputKeyDown(K);
}

void UDIWorkshopHands::Say(const FString& S, float For)
{
	Said = S;
	const UWorld* W = GetWorld();
	SaidUntil = (W ? W->GetTimeSeconds() : 0.0) + For;
}

void UDIWorkshopHands::ClientSay_Implementation(const FString& S)
{
	if (!S.IsEmpty()) Say(S);
}

void UDIWorkshopHands::SetTool(EDIWorkTool T)
{
	if (T == InHand) return;
	if (Job && Job->Live())
	{
		// (What it did stays on the part: pick it up again any time to carry on.)
		SendWork(true);
		Job->End();
	}
	BoltHeld = 0.f;
	StopFiring();   // (the jet stops with the tool put away, the button down or not)
	InHand = T;
	if (GetOwnerRole() != ROLE_Authority) ServerSetTool(T);
}

void UDIWorkshopHands::LookAlong()
{
	APlayerController* PC = LocalPC();
	Aim = FAim();
	if (!PC) return;
	FRotator Rot;
	PC->GetPlayerViewPoint(Aim.Eye, Rot);
	Aim.Dir = Rot.Vector();
	// (The work cursor: where the reticle is, off the view's middle.)
	if (bCursor) Aim.Dir = Rot.RotateVector(FRotator(CursorPitch, CursorYaw, 0.f).Vector());
	// (A part held up can be pushed out to 2.4 m to spray: the aim reaches past it.)
	const float ReachNow = WorkHolding() ? HeldReach : Reach;
	Aim.Dist = ReachNow;
	// Her parts (picked against their own triangles: the truck's meshes have no collision).
	TArray<const AActor*> Trucks;
	if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
		{
			UDITeardownComponent* T = WT.Get();
			if (!T || !T->GetOwner()) continue;
			Trucks.Add(T->GetOwner());
			if (FVector::DistSquared(T->GetOwner()->GetActorLocation(), Aim.Eye) > FMath::Square(1500.0)) continue;
			double D = 0;
			const FName P = T->PartAt(Aim.Eye, Aim.Dir, Aim.Dist, D);
			if (!P.IsNone() && D < Aim.Dist)
			{
				Aim.Dist = D;
				Aim.Truck = T;
				Aim.Part = P;
			}
		}
	// With the torque wrench or screwdriver: a fixing's ring on the line (8 cm, as BoltNear) at the surface
	// looked at, or just behind it, is what is aimed at, though her body or the next panel's skin catches the
	// line first. A bolt at a panel's edge sits against her body: 0.9.0's torque check held the right mouse
	// on the Ranger's bed side's bottom bolt while the look flickered onto her body ("The body: nothing to
	// undo there") and the bolt never went in.
	if (OnFixings(InHand))
		if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
		{
			const DeadIronWorkshop::ETool Tool = FixingTool(InHand);
			double Best = FMath::Min(double(ReachNow), Aim.Dist + RingBehind);
			for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
			{
				UDITeardownComponent* T = WT.Get();
				if (!T || !T->GetOwner() || FVector::DistSquared(T->GetOwner()->GetActorLocation(), Aim.Eye) > FMath::Square(1500.0)) continue;
				double D = 0;
				const FName P = T->RingAt(Aim.Eye, Aim.Dir, Best, 8.0, Tool, D);
				if (P.IsNone() || D >= Best) continue;
				Best = D;
				Aim.Truck = T;
				Aim.Part = P;
				Aim.Dist = FMath::Min(Aim.Dist, D);
			}
		}
	// Loose parts and the crane: the world's own collision.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIHandsAim), false);
	Q.AddIgnoredActor(GetOwner());
	if (Held) Q.AddIgnoredActor(Held);
	Q.AddIgnoredActors(Trucks);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Aim.Eye, Aim.Eye + Aim.Dir * Aim.Dist, ECC_Visibility, Q))
	{
		if (ADILoosePart* L = Cast<ADILoosePart>(Hit.GetActor()))
		{
			Aim = FAim{Aim.Eye, Aim.Dir};
			Aim.Loose = L;
			Aim.Dist = Hit.Distance;
		}
		else if (ADIEngineCrane* C = Cast<ADIEngineCrane>(Hit.GetActor()))
		{
			Aim = FAim{Aim.Eye, Aim.Dir};
			Aim.AtCrane = C;
			Aim.Dist = Hit.Distance;
		}
		else if (Hit.Distance < Aim.Dist)
		{
			// (A wall or the floor in front of her part.)
			Aim.Truck = nullptr;
			Aim.Part = NAME_None;
			Aim.Dist = Hit.Distance;
		}
	}
}

void UDIWorkshopHands::Local(float Dt)
{
	GlowWant = EGlow::None;
	bSprayTicked = false;
	bHammerTicked = false;
	bBodyTicked = false;
	FitTo = nullptr;
	LocalBody(Dt);
	if (!bSprayTicked && Firing) StopFiring();
	if (!bBodyTicked)
	{
		if (Body) SetBody(0, BodyAt, BodyNormal);
		ShowBodyTool(false);
	}
	if (!bHammerTicked && bHammer) SetHammer(false);
	ApplyGlow();
}

void UDIWorkshopHands::StopFiring()
{
	if (!Firing) return;
	Firing = 0;
	OnRep_Firing();
	if (GetOwnerRole() != ROLE_Authority) ServerSetFiring(0);
}

bool UDIWorkshopHands::LoopSounding() const { return Loop && Loop->Sound && Loop->IsPlaying() && Loop->GetPlayState() != EAudioComponentPlayState::FadingOut; }

void UDIWorkshopHands::LocalBody(float Dt)
{
	APlayerController* PC = LocalPC();
	if (!PC) return;
	Prompt.Reset();
	if (JobEndIn >= 0.f)
	{
		// (The sent coat stays shown until the host's finish has had time to come back.)
		JobEndIn -= Dt;
		if (JobEndIn < 0.f && Job) Job->End();
	}
	Aimed = FBoltLight();
	if (PC->bShowMouseCursor)   // (a menu is up)
	{
		Lights.Reset();
		return;
	}
	UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	SetTool(ToolFromKit(Kit));
	LookAlong();
	FindBoltLights(Dt);
	// Something nearer that another area's hands are at (a thing of the kit, a service point on her
	// engine): theirs, not the workshop's.
	// But with the torque wrench or screwdriver on a fixing's ring, the fixing wins over a claim just behind
	// or beside it (a service point's claim leads its own distance by 30 cm, Fix/DIFixHands ClaimLead): 0.9.0's
	// torque check held the right mouse on a bed side's bolt and it never went in. A claim at 0 (hands busy
	// with something) still wins.
	// A jack set under her that the look meets is the workshop's, whatever else claims the wheel or the panel
	// behind it: its model has no collision, so the look went through it to her tyre, and the wheel's own
	// service point (Fix/DIFixHands, 30 cm lead) or a bend there (Repair/) took the aim; the jack offered nothing,
	// with the jack in hand or none (the person, 2026-12-15: "I WAS NOT ABLE TO UNSTICK THIS JACK FROM UNDER THE
	// SCOUT"; "it seemed to connect to the car permanently").
	UDITeardownComponent* JackT = nullptr;
	int32 JackPlace = -1;
	double JackD = 0.0;
	const bool bJackSeen = !Held && !Crane && SetJackSeen(double(Reach) + 60.0, JackT, JackPlace, JackD);
	const bool bJackTool = InHand == EDIWorkTool::Jack || InHand == EDIWorkTool::Hands;
	if (Kit && !Held && !Crane && Kit->ClaimedAim() < Aim.Dist && !FixingWins(Kit->ClaimedAim()) && !(bJackSeen && bJackTool)) return;
	const bool bUse = DI_PRESSED(Work);
	const bool bUseHeld = DI_DOWN(Work);
	const bool bAltHeld = DI_DOWN(AltWork);
	const bool bE = DI_PRESSED(Interact);
	// The left mouse (and the pad's A) is both Work and Interact: one press. E alone is only Interact.
	const bool bShared = bE && bUse;
	const bool bPureE = bE && !bUse;
	const float Wheel = (DI_PRESSED(AdjustUp) ? -1.f : 0.f) + (DI_PRESSED(AdjustDown) ? 1.f : 0.f);
	bWorkUsed = false;
	if (Held && !Crane && WorkHolding())
	{
		// Held up to work on: the wheel brings it nearer or further; right mouse held, the mouse turns it.
		Carry.Hide();
		if (Wheel != 0.f) HoldDist = float(DeadIronWorkshop::HoldPose::Nearer(HoldDist, Wheel > 0.f ? -1 : 1));
		TurnWithLook(bAltHeld);
		// The arrow keys turn it too, steadily, while the mouse aims (0.11.0: "I could not ... rotate it
		// conveniently"): left and right about the up, up and down tip it over.
		const float KeyYaw = (DI_DOWN(HoistRight) ? 1.f : 0.f) - (DI_DOWN(HoistLeft) ? 1.f : 0.f);
		const float KeyPitch = (DI_DOWN(CraneOut) ? 1.f : 0.f) - (DI_DOWN(CraneIn) ? 1.f : 0.f);
		if (KeyYaw != 0.f || KeyPitch != 0.f)
			TurnHeld(KeyYaw * float(DeadIronWorkshop::HoldPose::KeyTurn) * Dt, KeyPitch * float(DeadIronWorkshop::HoldPose::KeyTurn) * Dt);
		WorkCursor(true, Dt);
	}
	else if (Held && !Crane)
	{
		// The wheel up puts it further off, down nearer (Torque Shed's steps).
		UStaticMeshComponent* M = Held->MeshComponent();
		// (Into a truck's load floor too, where the cargo's packing lays it; not on her roof: Gear/DILoadSpace.)
		Carry.bRoofs = false;
		if (M && M->GetStaticMesh()) Carry.Update(Pawn(), PC, Held, M->GetStaticMesh()->GetBoundingBox(), FVector::OneVector, 0.f, int32(-Wheel));
		else Carry.Hide();
	}
	else Carry.Hide();
	if (!(Held && !Crane && WorkHolding()))
	{
		TurnWithLook(false);
		WorkCursor(false, Dt);
	}
	if (Crane)
	{
		// One click takes the handle, the next lets go (as every thing you take: the person, 2026-11-30).
		// The mouse wheel works the handle: up, a stroke of the pump a notch; down, the release button.
		if (Wheel < 0.f) CranePumpFor = 0.45f;
		if (Wheel > 0.f) CraneLetFor = 0.45f;
		CranePumpFor = FMath::Max(0.f, CranePumpFor - Dt);
		CraneLetFor = FMath::Max(0.f, CraneLetFor - Dt);
		UseCrane(DI_PRESSED(Hook), bUse && !(Kit && Kit->WorkPressTaken()), CranePumpFor > 0.f, bAltHeld || CraneLetFor > 0.f, bPureE || DI_PRESSED(Drop));
		return;
	}
	// The torque wrench in hand: the wheel (D-pad right / left) sets its target up or down.
	if (InHand == EDIWorkTool::Spanner && !Held)
	{
		if (Wheel < 0.f) Torque.Up();
		if (Wheel > 0.f) Torque.Down();
	}
	// (What was in hand before this frame's press: a part picked up by this same click, on the host at
	// once, is not also put down by it. 0.5.0: a wing picked up went straight down at their feet.)
	const ADILoosePart* HeldBefore = Held;
	switch (InHand)
	{
	case EDIWorkTool::Hands:
		// (Empty hands at a set jack nearer than her part behind it: the jack's release and taking it away.)
		if (bJackSeen && JackD <= double(Aim.Dist) + 5.0) SendPump(JackT, JackPlace, WorkSetJack(JackT, JackPlace, Dt, bUseHeld, bAltHeld, bE || bUse, bShared, true));
		else
		{
			if (PumpSent != 0.f) SendPump(PumpOn.Get(), PumpWheel, 0.f);
			UseHands(Dt, bUse, bUseHeld, bAltHeld, bE, bShared);
		}
		break;
	case EDIWorkTool::Spanner:
	case EDIWorkTool::Screwdriver:
	case EDIWorkTool::Impact: UseBolts(Dt, bUse, bUseHeld, bAltHeld); break;
	case EDIWorkTool::Jack: UseJack(Dt, bUseHeld, bAltHeld, bE, bShared); break;
	case EDIWorkTool::Filler: UseFiller(Dt, bUseHeld); break;
	case EDIWorkTool::Other: break;
	default: UseSpray(Dt, bUseHeld, bPureE); break;
	}
	// Another tool in hand at a set jack: say what works it.
	if (bJackSeen && !bJackTool && Prompt.IsEmpty() && JackD <= double(Aim.Dist) + 5.0)
		Prompt = FString::Printf(TEXT("The jack under %s: up %.0f cm   (take the jack in hand, or empty your hands, to let it down or take it away)"),
			*JackT->JackPlaceName(JackPlace), JackT->JackLift(JackPlace) * 100.f);
	// Carrying a part: left mouse (not used to fit or hang it) or G puts it down at the square.
	// (Held up to work on, left mouse sprays: only G puts it down, in front of you.)
	// A click the workshop used (a part taken off or picked up) is nobody else's this frame: 0.11.0 took the axle
	// stand behind a wheel with the click that lifted the wheel off (Gear/DICarryHands ticks last).
	if (bWorkUsed && Kit) Kit->TakeWorkPress(TEXT("workshop"));
	if (Held && Held == HeldBefore && !Crane && WorkHolding() && DI_PRESSED(Drop))
	{
		TurnWithLook(false);
		WorkCursor(false, Dt);
		ServerDrop();
	}
	else if (Held && Held == HeldBefore && !Crane && !WorkHolding() && (DI_PRESSED(Drop) || (bUse && !bWorkUsed && !(Kit && Kit->WorkPressTaken()))))
	{
		if (Kit) Kit->TakeWorkPress(TEXT("workshop"));
		if (Carry.bShown && Carry.bOk) ServerPutDown(Carry.Foot, Carry.Yaw);
		else if (Carry.bShown && !DI_PRESSED(Drop)) Say(!Carry.Note.IsEmpty() ? Carry.Note : FString(TEXT("No room there: move the square (mouse wheel, or look at the floor)")));
		else ServerDrop();
	}
	// A click (or E) at the crane with any tool, hands not full: take its handle.
	if (bE && !Held && !bWorkUsed && Aim.AtCrane.IsValid() && InHand != EDIWorkTool::Jack && !IsSprayTool(InHand)) ServerPush(Aim.AtCrane.Get());
}

void UDIWorkshopHands::UseFiller(float Dt, bool bHeld)
{
	bBodyTicked = true;
	// The panel looked at, on her or loose, and where its holes have got to.
	UDITeardownComponent* T = Aim.Truck.Get();
	ADILoosePart* L = Aim.Loose.Get();
	const FName Part = L ? L->Part() : Aim.Part;
	const FName Kind = L ? L->Kind() : (T ? T->Kind() : NAME_None);
	const FDIPartFinish* F = L ? &L->Finish() : (T && !Part.IsNone() ? T->FinishOf(Part) : nullptr);
	if (!F)
	{
		Prompt = TEXT("Body filler: look at a panel that has rusted through, close up");
		FillHeld = 0.f;
		SetBody(0, BodyAt, BodyNormal);
		ShowBodyTool(false);
		return;
	}
	const DeadIronWorkshop::PartFinish S = F->ToSim();
	const FString What = DIPartShapes::Label(Kind, Part);
	const std::string Why = DeadIronCondition::FillCheck(Std(Part), S);
	if (!Why.empty())
	{
		Prompt = FString::Printf(TEXT("The %s: %s"), *What, UTF8_TO_TCHAR(Why.c_str()));
		FillHeld = 0.f;
		SetBody(0, BodyAt, BodyNormal);
		ShowBodyTool(false);
		return;
	}
	const bool bFill = DeadIronCondition::FillStage(S) == DeadIronCondition::EFillStage::Fill;
	// (Filled: the tub goes away and the sander comes out.)
	ShowBodyTool(!bFill);
	const float Done = float(bFill ? S.Filled : S.Sanded);
	Prompt = bFill ? FString::Printf(TEXT("The %s: filling its holes %.0f %%   Hold Left mouse: spread the filler"), *What, Done * 100.f)
				   : FString::Printf(TEXT("The %s: sanding the filler smooth %.0f %%   Hold Left mouse: sand it"), *What, Done * 100.f);
	// Where the work is: the look on the panel (the dust comes off there).
	const FVector At = Aim.Eye + Aim.Dir * Aim.Dist;
	if (!bHeld)
	{
		SetBody(0, At, -Aim.Dir);
		return;
	}
	SetBody(bFill ? 1 : 2, At, -Aim.Dir);
	// (What's held goes to the host a few times a second; the host's finish comes back to everyone.)
	// (An upgrade boosting "fill" would speed it here: Upgrades/, Docs/Upgrades.md. The welder doesn't: it welds plates, Weld/.)
	FillHeld += Dt * UDIUpgradeSubsystem::Boost(this, TEXT("fill"), GetOwner()->GetActorLocation());
	if (FillHeld >= 0.2f)
	{
		ServerFill(L ? nullptr : T, Part, L, FillHeld);
		FillHeld = 0.f;
	}
}

void UDIWorkshopHands::SetBody(uint8 B, const FVector& At, const FVector& N)
{
	const double Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	const bool bChanged = B != Body;
	const bool bMoved = B && FVector::DistSquared(At, FVector(BodyAt)) > 4.0 && Now - BodySentAt > 0.15;
	if (!bChanged && !bMoved) return;
	Body = B;
	BodyAt = At;
	BodyNormal = N.GetSafeNormal();
	BodySentAt = Now;
	if (bChanged) OnRep_Body();
	if (GetOwnerRole() != ROLE_Authority) ServerSetBody(B, At, BodyNormal);
}

void UDIWorkshopHands::ServerSetBody_Implementation(uint8 B, FVector_NetQuantize At, FVector_NetQuantizeNormal N)
{
	const uint8 Want = InHand == EDIWorkTool::Filler ? FMath::Min<uint8>(B, 2) : 0;
	const bool bChanged = Want != Body;
	Body = Want;
	BodyAt = At;
	BodyNormal = N;
	if (bChanged) OnRep_Body();
}

void UDIWorkshopHands::OnRep_Body()
{
	// The sander shown in their hand while they sand (their own machine shows it from the panel looked at).
	if (!LocalPC()) ShowBodyTool(Body == 2);
	if (!BodyLoop) return;
	USoundBase* Want = Body == 1 ? SoundOf(TEXT("fill_spread_0")) : (Body == 2 ? SoundOf(TEXT("sand_0")) : nullptr);
	if (!Want)
	{
		if (Body)
		{
			static bool bSaid = false;
			if (!bSaid)
			{
				UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] workshop: no %s sound (Tools/ue_build_workshop.py)"), Body == 1 ? TEXT("fill_spread_0") : TEXT("sand_0"));
			}
			bSaid = true;
		}
		if (BodyLoop->IsPlaying()) BodyLoop->FadeOut(0.15f, 0.f);
		return;
	}
	if (BodyLoop->Sound != Want || !BodyLoop->IsPlaying() || BodyLoop->GetPlayState() == EAudioComponentPlayState::FadingOut)
	{
		BodyLoop->SetSound(Want);
		BodyLoop->FadeIn(Body == 2 ? 0.25f : 0.08f);   // (the sander's motor runs up)
	}
}

void UDIWorkshopHands::ShowBodyTool(bool bSander)
{
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!K) return;
	const FName Want = bSander && InHand == EDIWorkTool::Filler ? FName(TEXT("sander")) : NAME_None;
	if (K->ShownAs() != Want) K->SetShownAs(Want);
}

void UDIWorkshopHands::TickDust(float Dt)
{
	// The sanding dust (the person: "there should be lots of dust created"): the hand-authored NS_DISandDust
	// (Docs/WorkshopFx.md), fed where the pad meets the panel, on every machine that draws.
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer) return;
	const bool bSanding = Body == 2;
	if (!SandDust && !bSanding) return;
	if (!SandDust && !bDustTried)
	{
		bDustTried = true;
		SandDust = DIAuthoredFx::Make(GetOwner(), TEXT("NS_DISandDust"), TEXT("SandDust"));
	}
	if (!SandDust) return;
	const FVector At = BodyAt;
	if (bSanding)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DISandDustFloor), false, GetOwner());
		FHitResult Floor;
		DustFloorZ = World->LineTraceSingleByChannel(Floor, At, At - FVector(0, 0, 400.0), ECC_Visibility, Q) ? float(Floor.ImpactPoint.Z) : float(At.Z - 100.0);
	}
	SandDust->SetVariablePosition(TEXT("User.At"), At);
	SandDust->SetVariableVec3(TEXT("User.Normal"), FVector(BodyNormal));
	SandDust->SetVariableFloat(TEXT("User.Sanding"), bSanding ? 1.f : 0.f);
	SandDust->SetVariableLinearColor(TEXT("User.Colour"), FLinearColor(0.64f, 0.62f, 0.57f));   // (the sanded filler's: ue_build_workshop.py dryPutty)
	SandDust->SetVariableFloat(TEXT("User.FloorZ"), DustFloorZ);
	// Dust drifts a metre or two and settles on the floor below.
	DIAuthoredFx::Cover(SandDust, FBox(FVector(At.X - 200.0, At.Y - 200.0, FMath::Min<double>(DustFloorZ, At.Z) - 20.0), FVector(At.X + 200.0, At.Y + 200.0, At.Z + 150.0)));
	DIAuthoredFx::Wake(SandDust, bSanding, DustQuiet, Dt, 6.0);
}

void UDIWorkshopHands::UseHands(float Dt, bool bUse, bool bUseHeld, bool bAltHeld, bool bE, bool bShared)
{
	UDITeardownComponent* T = Aim.Truck.Get();
	if (Held)
	{
		// Carrying: offered up to its place on a truck near enough, or put down.
		UDITeardownComponent* Best = nullptr;
		FName BestInto;
		FString Why;
		if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
			for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
			{
				UDITeardownComponent* C = WT.Get();
				if (!C) continue;
				// (A spark or glow plug goes in whichever of her holes for one is empty, the nearest to where you look.)
				const FVector Look = Aim.Eye + Aim.Dir * (Aim.Dist > 0 ? Aim.Dist : 150.0);
				const FName Into = C->FitPlace(Held->Kind(), Held->Part(), &Look);
				if (Into.IsNone())
				{
					if (Why.IsEmpty() && C->GetOwner() && FVector::Dist(C->GetOwner()->GetActorLocation(), GetOwner()->GetActorLocation()) < 600.0)
						Why = TEXT("Every hole of hers for one has one in");
					continue;
				}
				if (!DIPartShapes::PlaceOf(C->Kind(), Into))
				{
					// A vehicle upgrade her fitting points can't take: say why, near her (Docs/VehicleUpgrades.md).
					if (Why.IsEmpty() && C->GetOwner() && FVector::Dist(C->GetOwner()->GetActorLocation(), GetOwner()->GetActorLocation()) < 600.0)
						Why = UDIVehicleUpgradeSubsystem::WhyNotOn(C->Kind(), Held->Part());
					continue;
				}
				if (FVector::Dist(C->PlaceTransform(Into).GetLocation(), GetOwner()->GetActorLocation()) > FitRange) continue;
				const FString R = C->FitRefusal(Held->Kind(), Into);
				if (R.IsEmpty() && (!Best || C == T))
				{
					Best = C;
					BestInto = Into;
				}
				else if (!R.IsEmpty() && Why.IsEmpty()) Why = R;
			}
		if (Best)
		{
			// Its place on her glows where it goes, while you are near enough to put it on with a click.
			FitTo = Best;
			const FTransform At = Best->PlaceTransform(BestInto);
			const UStaticMeshComponent* HM = Held->MeshComponent();
			WantGlow(EGlow::FitSpot, HM ? HM->GetStaticMesh() : nullptr, At);
			FitSpotAt = At.GetLocation();
			if (HM && HM->GetStaticMesh()) FitSpotAt = At.TransformPosition(HM->GetStaticMesh()->GetBoundingBox().GetCenter());
			Prompt = FString::Printf(TEXT("Left mouse: put the %s on (its place glows)   {Drop}: put it down at the square   Wheel: further / nearer"), *Held->Label());
			if (bUse)
			{
				bWorkUsed = true;
				ServerFit(Best, BestInto);
			}
		}
		else if (Carry.bShown && Carry.Truck.IsValid())
			Prompt = Carry.bOk ? FString::Printf(TEXT("Carrying the %s (%.0f kg)   Left mouse: %s"), *Held->Label(), Held->Mass(), *Carry.PutWords())
							   : FString::Printf(TEXT("Carrying the %s (%.0f kg)   %s"), *Held->Label(), Held->Mass(), *Carry.Note);
		else Prompt = FString::Printf(TEXT("Carrying the %s (%.0f kg)%s   Left mouse: put it down at the square   Wheel: further / nearer"), *Held->Label(), Held->Mass(),
			Why.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("   %s"), *Why));
		// (Right mouse: into the yard's scrap skip, from wherever you are: Scrap/UDIScrapHands.)
		Prompt += ScrapWords(Held);
		return;
	}
	if (ADILoosePart* L = Aim.Loose.Get())
	{
		FString OnLorry;
		if (UDIScrapHands::OnLorry(L, &OnLorry))
			Prompt = OnLorry;
		else if (L->Hook())
			Prompt = FString::Printf(TEXT("The %s, on the hook"), *L->Label());
		else if (L->Holder())
			Prompt = FString::Printf(TEXT("The %s: someone has it"), *L->Label());
		else if (L->Mass() > DeadIronWorkshop::Tuning().HandMost)
			Prompt = FString::Printf(TEXT("The %s (%.0f kg): too heavy to lift, a crane's job"), *L->Label(), L->Mass()) + ScrapWords(L);
		else
		{
			Prompt = FString::Printf(TEXT("Left mouse: pick up the %s (%.0f kg)"), *L->Label(), L->Mass()) + ScrapWords(L);
			if (bUse)
			{
				bWorkUsed = true;
				ServerPickUp(L);
			}
		}
		return;
	}
	if (Aim.AtCrane.IsValid())
	{
		Prompt = TEXT("Left mouse: take the engine crane's handle (push it about, pump it up, let it down)");
		return;
	}
	if (!T || Aim.Part.IsNone()) return;
	const FName P = Aim.Part;
	const DeadIronWorkshop::Place* Pl = DIPartShapes::PlaceOf(T->Kind(), P);
	const FString Label = TruckLabel(T, P);
	TArray<FString> Lines;
	if (Pl && Pl->bHinged)
	{
		// A door, the bonnet, a boot lid: a click opens or shuts it while it's fixed on; once its fixings
		// are out, a click lifts it off into your hands, as every part (one click takes it, the next puts
		// it down: the person, 2026-11-30, no holding the button to take one off).
		const FString Why = T->TakeOffRefusal(P, false);
		// (An open bonnet or lid with its hinge bolts in lifts off its hinges: a click still shuts it, so
		// looking in and shutting it never takes it off by mistake; E lifts it off.)
		const bool bOffHinges = Why.IsEmpty() && T->IsOpen(P) && !Pl->Bolts.empty() && uint32(T->BoltsOut(P)) != DeadIronWorkshop::Teardown::AllOut(*Pl)
			&& (Pl->Drawn == DeadIronWorkshop::EDrawn::Bonnet || Pl->Drawn == DeadIronWorkshop::EDrawn::Lid);
		if (bOffHinges)
		{
			if (const UStaticMeshComponent* PM = T->MeshOf(P)) WantGlow(EGlow::OnPart, PM->GetStaticMesh(), PM->GetComponentTransform());
			Lines.Add(FString::Printf(TEXT("Left mouse: shut the %s   E: lift it off its hinges (%.0f kg)"), *Label, Pl->Mass));
			if (bUse)
			{
				bWorkUsed = true;
				ServerSetOpen(T, P, false);
			}
			else if (bE) ServerTakeOff(T, P);
		}
		else if (Why.IsEmpty())
		{
			if (const UStaticMeshComponent* PM = T->MeshOf(P)) WantGlow(EGlow::OnPart, PM->GetStaticMesh(), PM->GetComponentTransform());
			Lines.Add(FString::Printf(TEXT("Left mouse: lift off the %s (%.0f kg)   E: %s it"), *Label, Pl->Mass, T->IsOpen(P) ? TEXT("shut") : TEXT("open")));
			if (bUse)
			{
				bWorkUsed = true;
				ServerTakeOff(T, P);
			}
			else if (bE) ServerSetOpen(T, P, !T->IsOpen(P));   // (E alone)
		}
		else
		{
			Lines.Add(FString::Printf(TEXT("Left mouse: %s the %s"), T->IsOpen(P) ? TEXT("shut") : TEXT("open"), *Label));
			Lines.Add(FString::Printf(TEXT("The %s: %s"), *Label, *Why));
			if (bE || bUse)
			{
				bWorkUsed = true;
				ServerSetOpen(T, P, !T->IsOpen(P));
			}
		}
		Prompt = FString::Join(Lines, TEXT("\n"));
		return;
	}
	if (!Pl)
	{
		// Her shell: a kind with no bonnet tips her cab for the engine.
		bool bBonnet = false;
		if (const DeadIronWorkshop::Register* R = T->Reg())
			for (const DeadIronWorkshop::Place& Q : R->Places)
				bBonnet |= Q.Drawn == DeadIronWorkshop::EDrawn::Bonnet || Q.Drawn == DeadIronWorkshop::EDrawn::Lid;
		if (!bBonnet)
		{
			Lines.Add(T->CabUp() ? FString(TEXT("Left mouse: lower the cab")) : FString(TEXT("Left mouse: pump the cab forward (tilt it to reach the engine)")));
			if (bE) ServerSetCabUp(T, !T->CabUp());
		}
		else Lines.Add(FString::Printf(TEXT("Her %s"), *Label));
	}
	if (Pl)
	{
		const FString Why = T->TakeOffRefusal(P, false);
		if (Why.IsEmpty())
		{
			if (const UStaticMeshComponent* PM = T->MeshOf(P)) WantGlow(EGlow::OnPart, PM->GetStaticMesh(), PM->GetComponentTransform());
			Lines.Add(FString::Printf(TEXT("Left mouse: take off the %s (%.0f kg)"), *Label, Pl->Mass));
			if (bUse)
			{
				bWorkUsed = true;
				ServerTakeOff(T, P);
			}
		}
		else if (const FName First = T->HandFirst(P); !First.IsNone())
		{
			// Something on it that comes off by hand, maybe out of the pointer's reach (a headlamp's bulb
			// behind its glass: the person, 0.11.0, "it says to remove the lightbulb by hand but nothing
			// happens"): a click here takes that off.
			const DeadIronWorkshop::Place* FP = DIPartShapes::PlaceOf(T->Kind(), First);
			if (const UStaticMeshComponent* FM = T->MeshOf(First)) WantGlow(EGlow::OnPart, FM->GetStaticMesh(), FM->GetComponentTransform());
			Lines.Add(FString::Printf(TEXT("Left mouse: take out the %s by hand first (%.1f kg)"), *TruckLabel(T, First), FP ? FP->Mass : 0.0));
			if (bUse)
			{
				bWorkUsed = true;
				ServerTakeOff(T, First);
			}
		}
		else Lines.Add(FString::Printf(TEXT("The %s: %s"), *Label, *Why));
	}
	Prompt = FString::Join(Lines, TEXT("\n"));
}

void UDIWorkshopHands::UseBolts(float Dt, bool bUse, bool bOutHeld, bool bInHeld)
{
	UDITeardownComponent* T = Aim.Truck.Get();
	const DeadIronWorkshop::Place* Pl = T ? DIPartShapes::PlaceOf(T->Kind(), Aim.Part) : nullptr;
	const DeadIronWorkshop::ETool Have = FixingTool(InHand);
	const bool bWrench = InHand == EDIWorkTool::Spanner;
	const bool bImpact = InHand == EDIWorkTool::Impact;
	// (The wrench's line: what it is set to, and how to change it. Under what you're at.)
	FString WrenchLine = bWrench ? FString::Printf(TEXT("\nTorque wrench set to %.0f Nm   %s / %s: up / down"), Torque.Target,
		*FDIPrompts::Key(EDIKey::AdjustUp), *FDIPrompts::Key(EDIKey::AdjustDown)) : FString();
	// Not pulling this frame: the reading drops back (the LEDs stay lit a moment after a beep).
	const bool bPulling = bWrench && bInHeld;
	if (!bPulling && WrenchLitFor <= 0.f) Torque.Release();
	if (!Pl || Pl->Bolts.empty())
	{
		BoltHeld = 0.f;
		TightenHeld = 0.f;
		if (T && !Aim.Part.IsNone()) Prompt = FString::Printf(TEXT("The %s: nothing to undo there"), *TruckLabel(T, Aim.Part));
		Prompt += WrenchLine;
		return;
	}
	const FString Label = TruckLabel(T, Aim.Part);
	const int32 All = int32(Pl->Bolts.size());
	const int32 Mask = T->BoltsOut(Aim.Part);
	const int32 Short = T->SlackOf(Aim.Part);
	const int32 Out = FMath::CountBits(uint64(uint32(Mask)));
	const TCHAR* What = Pl->Fixing == DeadIronWorkshop::EFixing::Screws ? TEXT("screws") : TEXT("bolts");
	if (DeadIronWorkshop::ToolFor(*Pl) != Have)
	{
		BoltHeld = 0.f;
		TightenHeld = 0.f;
		Prompt = FString::Printf(TEXT("The %s: %s (%s)"), *Label, *Un(DeadIronWorkshop::RefusalText(DeadIronWorkshop::ERefusal::WrongTool)),
			Pl->Fixing == DeadIronWorkshop::EFixing::Screws ? TEXT("screws: the screwdriver") : TEXT("bolts: the torque wrench"));
		Prompt += WrenchLine;
		return;
	}
	// Its tool's, but something else comes off first (the grille's headlamps, with the screwdriver): say
	// what, over its grey ring and here when no ring is pointed at.
	const FString Blocked = T->WhyBlocked(Aim.Part);
	if (!Blocked.IsEmpty())
	{
		BoltHeld = 0.f;
		TightenHeld = 0.f;
		const int32 B = T->BoltNear(Aim.Part, Aim.Eye, Aim.Dir, 8.0);
		if (B >= 0 && !((Mask >> B) & 1))
		{
			Aimed.Truck = T;
			Aimed.Part = Aim.Part;
			Aimed.Bolt = B;
			Aimed.bOut = false;
			Prompt = Capital(Blocked);
		}
		else Prompt = FString::Printf(TEXT("The %s: %s"), *Label, *Blocked);
		Prompt += WrenchLine;
		return;
	}
	// Every fixing out: a click takes the part off with the tool still in hand, as with empty hands (the
	// person, 0.8.0: "it seems like the wheels can be unbolted but not removed". The wrench's click did
	// nothing once the last nut was out, and nothing said to put it away or to jack the corner up). Or the
	// line says what stops it: "Jack that corner up first".
	if (Out == All)
	{
		const FString Why = T->TakeOffRefusal(Aim.Part, false);
		if (Why.IsEmpty())
		{
			if (bUse)
			{
				bWorkUsed = true;
				BoltHeld = 0.f;
				TightenHeld = 0.f;
				Prompt = FString::Printf(TEXT("Taking off the %s"), *Label);
				ServerTakeOff(T, Aim.Part);
				return;
			}
			WrenchLine = TEXT("\n") + FString::Printf(TEXT("Left mouse: take off the %s (%.0f kg)"), *Label, Pl->Mass) + WrenchLine;
		}
		else WrenchLine = FString::Printf(TEXT("\nThe %s: %s"), *Label, *Why) + WrenchLine;
	}
	const double Spec = DeadIronWorkshop::SpecTorque(*Pl);
	// The part you are on glows (Dead Iron's guide), its fixings ringed (FindBoltLights).
	if (const UStaticMeshComponent* PM = T->MeshOf(Aim.Part)) WantGlow(EGlow::OnPart, PM->GetStaticMesh(), PM->GetComponentTransform());
	const int32 Bolt = T->BoltNear(Aim.Part, Aim.Eye, Aim.Dir, 8.0);
	Prompt = FString::Printf(TEXT("The %s: %d of %d %s out"), *Label, Out, All, What);
	if (bWrench && Spec > 0.0) Prompt += FString::Printf(TEXT(", %.0f Nm"), Spec);
	if (Short) Prompt += FString::Printf(TEXT(", %d slack"), FMath::CountBits(uint64(uint32(Short))));
	if (Bolt < 0)
	{
		BoltHeld = 0.f;
		TightenHeld = 0.f;
		Prompt += TEXT("   (point at one)");
		Prompt += WrenchLine;
		return;
	}
	// (Pointing at one: its name is written over its ring, DrawBoltLights, so not here as well.)
	Prompt.RemoveFromStart(FString::Printf(TEXT("The %s: "), *Label));
	if (Prompt.Len()) Prompt[0] = FChar::ToUpper(Prompt[0]);
	const bool bIsOut = (Mask >> Bolt) & 1;
	const bool bSlack = !bIsOut && ((Short >> Bolt) & 1);
	Aimed.Truck = T;
	Aimed.Part = Aim.Part;
	Aimed.Bolt = Bolt;
	Aimed.bOut = bIsOut;
	if (bSlack && bWrench)
	{
		// In but done up short of its torque: the wrench pulls it up again (or it comes out as any other).
		Prompt += FString::Printf(TEXT("   %s: pull this one up to %.0f Nm   %s: undo it"), *FDIPrompts::Key(EDIKey::AltWork), Torque.Target,
			*FDIPrompts::Key(EDIKey::Work));
		if (Torque.Target < DeadIronWorkshop::TorqueShort * Spec)
			Prompt += FString::Printf(TEXT("\nSet the wrench to %.0f Nm first: it wants %.0f"), Spec, Spec);
		if (bInHeld && BoltOn.Get() == T && BoltPart == Aim.Part && BoltI == Bolt)
		{
			BoltHeld = 0.f;
			TightenHeld += Dt;
			if (const UStaticMeshComponent* PM = T->MeshOf(Aim.Part)) RatchetTick(Dt, PM->Bounds.Origin);
			if (Torque.Pull(TightenHeld / TightenTime)) WrenchBeep();
			if (TightenHeld >= TightenTime)
			{
				TightenHeld = 0.f;
				ServerTighten(T, Aim.Part, Bolt, float(Torque.Target));
			}
			Prompt += WrenchLine;
			return;
		}
		TightenHeld = 0.f;
		if (bInHeld)
		{
			BoltOn = T;
			BoltPart = Aim.Part;
			BoltI = Bolt;
		}
		if (!bOutHeld)
		{
			Prompt += WrenchLine;
			return;
		}
	}
	else
	{
		TightenHeld = 0.f;
		Prompt += bIsOut ? (bWrench ? FString::Printf(TEXT("   Right mouse: do this one up to %.0f Nm"), Torque.Target)
								   : FString(bImpact ? TEXT("   Right mouse: run this one in (the torque wrench pulls it up)") : TEXT("   Right mouse: turn this one in")))
						 : FString(TEXT("   Left mouse: undo this one"));
		if (bWrench && bIsOut && Spec > 0.0 && Torque.Target < DeadIronWorkshop::TorqueShort * Spec)
			Prompt += FString::Printf(TEXT("\nThe wrench is set to %.0f Nm: these want %.0f (it'll be slack)"), Torque.Target, Spec);
	}
	const bool bWant = bIsOut ? bInHeld : bOutHeld;
	if (!bWant || BoltOn.Get() != T || BoltPart != Aim.Part || BoltI != Bolt)
	{
		BoltHeld = 0.f;
		// (A new bolt, or not turning one: a fresh pull, once the last beep's lights have gone out.)
		if (bWrench && WrenchLitFor <= 0.f) Torque.Release();
		BoltOn = T;
		BoltPart = Aim.Part;
		BoltI = Bolt;
		if (!bWant)
		{
			Prompt += WrenchLine;
			return;
		}
	}
	bBoltOut = !bIsOut;
	// (The shed's upgrades, Upgrades/, Docs/Upgrades.md: the tool board turns every bolt faster near it, the
	// tyre rack a road wheel's nuts.)
	float Faster = UDIUpgradeSubsystem::Boost(this, TEXT("bolt"), GetOwner()->GetActorLocation());
	if (Pl->Wheel >= 0)
		Faster = FMath::Max(Faster, UDIUpgradeSubsystem::Boost(this, TEXT("wheelNut"), GetOwner()->GetActorLocation()));
	// The impact wrench in hand (0.13.0: "my hand torque wrench is 4x quicker but we need an actual impact
	// wrench which plugs into the compressor"): its own pace on the compressor's air, out or in; none without.
	if (bImpact)
	{
		FString NoAir;
		const float Gun = ImpactAir(NoAir);
		if (Gun <= 1.f)
		{
			BoltHeld = 0.f;
			Prompt += TEXT("\n") + NoAir;
			return;
		}
		Faster = Gun;
		bHammerTicked = true;
		SetHammer(true);
		// (It takes air while it works.)
		if (GetOwner()->HasAuthority())
			if (ADIAirCompressor* Air = ADIAirCompressor::Find(this)) Air->HostUseAir();
	}
	BoltHeld += Dt * Faster;
	const float Need = T->BoltTime();
	Prompt += FString::Printf(TEXT("   %.0f%%"), 100.f * FMath::Min(1.f, BoltHeld / Need));
	if (bWrench)
		if (const UStaticMeshComponent* PM = T->MeshOf(Aim.Part)) RatchetTick(Dt, PM->Bounds.Origin);
	// Doing one up with the wrench: its reading climbs to the target as it bites, and it beeps there.
	if (bWrench && !bBoltOut && Torque.Pull(BoltHeld / Need)) WrenchBeep();
	if (BoltHeld >= Need)
	{
		BoltHeld = 0.f;
		// (Drawn at the end of its turn until the host's word comes back: then it drops, or is home.)
		TurnLinger.Truck = T;
		TurnLinger.Part = Aim.Part;
		TurnLinger.Bolt = int8(Bolt);
		TurnLinger.Way = bBoltOut ? EDIBoltTurnWay::Out : EDIBoltTurnWay::In;
		LingerFor = 0.8f;
		ServerTurnBolt(T, Aim.Part, Bolt, bBoltOut, bWrench && !bBoltOut ? float(Torque.Target) : (bImpact && !bBoltOut ? float(Spec * ImpactRunIn) : -1.f));
	}
	Prompt += WrenchLine;
}

void UDIWorkshopHands::WrenchBeep()
{
	// (Heard at once on the owner's machine, in their ears and loud enough over the ratchet: the wrench is in
	// their hand. The host's ServerTurnBolt / ServerTighten tells the others.)
	++Beeps;
	WrenchLitFor = 1.2f;
	RatchetIn = 0.35f;   // (no click over the beep)
	if (USoundBase* S = SoundOf(TEXT("torque_beep_0"))) UGameplayStatics::PlaySound2D(this, S, 1.4f);   // sound-reach: 2D, in the owner's own hand
}

void UDIWorkshopHands::RatchetTick(float Dt, const FVector& At)
{
	RatchetIn -= Dt;
	if (RatchetIn > 0.f) return;
	// Quick light clicks while it runs down, slower ones as it bites (the reading near the target).
	const float Share = Torque.Target > 0.0 ? float(FMath::Clamp(Torque.Applied / Torque.Target, 0.0, 1.0)) : 0.f;
	RatchetIn = FMath::Lerp(0.13f, 0.32f, Share) * FMath::FRandRange(0.9f, 1.1f);
	++Clicks;
	if (DISoundBank::Play(this, TEXT("ratchet"), At, FMath::Lerp(0.9f, 1.3f, Share))) return;
	if (USoundBase* S = SoundOf(*FString::Printf(TEXT("ratchet_A_%02d"), FMath::RandRange(0, 9))))
		DISoundReach::PlayAt(this, S, At, DeadIronSim::EReach::Hand, FMath::Lerp(0.9f, 1.3f, Share), FMath::Lerp(1.08f, 0.9f, Share));
}

FString UDIWorkshopHands::WrenchLcd() const { return UTF8_TO_TCHAR(Torque.Display().c_str()); }

void UDIWorkshopHands::ShowWrench(float Dt)
{
	if (WrenchLitFor > 0.f)
	{
		WrenchLitFor -= Dt;
		if (WrenchLitFor <= 0.f && !(InHand == EDIWorkTool::Spanner && DI_DOWN(AltWork))) Torque.Release();
	}
	// The wrench's model in hand (Kit: the hot bar's "spanner"), with its LCD socket: draw on it.
	const UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	UStaticMeshComponent* M = Kit && InHand == EDIWorkTool::Spanner ? const_cast<UStaticMeshComponent*>(Kit->InHandMesh()) : nullptr;
	const bool bShow = M && M->IsVisible() && M->GetStaticMesh() && M->GetStaticMesh()->FindSocket(TEXT("Lcd"));
	if (!bShow)
	{
		if (WrenchScreen) WrenchScreen->Remove();
		WrenchScreen = nullptr;
		WrenchLeds.Reset();
		WrenchOn = nullptr;
		return;
	}
	if (WrenchOn.Get() != M || !WrenchScreen)
	{
		if (WrenchScreen) WrenchScreen->Remove();
		WrenchLeds.Reset();
		WrenchOn = M;
		// The reading painted into the backlit glass (Kit/DILcdScreen): 2.0 cm across and 4.0 cm up the
		// wrench toward its head (Tools/tools/blender_hand_tools.py WR_LCD), laid 1.5 mm in from its edge.
		// Then four LEDs a strip, each a small glowing lens (the socket's z toward the head, the first
		// nearest the handle), the fourth red.
		// (Its glass is the blue-grey of a backlit panel: Tools/tools/blender_hand_tools.py "wrenchlcd".)
		DeadIronLcd::Look Blue;
		Blue.Panel = {150, 172, 184, 255};
		Blue.Ghost = {136, 157, 169, 255};
		Blue.Ink = {16, 22, 30, 255};
		WrenchScreen = UDILcdScreen::Make(M, TEXT("Lcd"), FVector2D(1.7, 3.7), FIntPoint(120, 260), 0.6f, Blue);
		if (WrenchScreen)
			for (const TCHAR* Strip : {TEXT("LedL"), TEXT("LedR")})
				for (int32 K = 0; K < DeadIronWorkshop::TorqueWrench::Leds; ++K)
				{
					const FLinearColor C = K == DeadIronWorkshop::TorqueWrench::Leds - 1 ? FLinearColor(1.f, 0.06f, 0.03f) : FLinearColor(0.12f, 1.f, 0.2f);
					WrenchLeds.Add(WrenchScreen->AddLed(Strip, FVector(0.0, 0.0, -1.35 + 0.9 * K), FVector2D(0.28, 0.55), C));
				}
	}
	if (!WrenchScreen) return;
	const bool bReading = Torque.Applied > 0.0;
	const std::string Set = bReading ? "SET " + std::to_string(int(Torque.Target + 0.5)) : std::string("SET");
	WrenchScreen->Show({{TCHAR_TO_UTF8(*WrenchLcd()), 0.5, 0.30, 0.18, true, false, 3},
	                    {Set, 0.5, 0.62, 0.065, false, false},
	                    {"Nm", 0.5, 0.75, 0.065, false, false}});
	const int32 Lit = Torque.Lit();
	for (int32 I = 0; I < WrenchLeds.Num(); ++I) WrenchScreen->SetLed(WrenchLeds[I], (I % DeadIronWorkshop::TorqueWrench::Leds) < Lit);
}

int32 UDIWorkshopHands::WrenchLcdTriangles() const { return WrenchScreen ? WrenchScreen->Triangles() : 0; }

void UDIWorkshopHands::UseJack(float Dt, bool bUp, bool bDown, bool bE, bool bShared)
{
	// The jacking point nearest where you point (an axle end, an axle's middle, a sill), on a truck near enough.
	UDITeardownComponent* Best = nullptr;
	int32 BestW = -1;
	double BestOff = 70.0, BestScore = 1e9;
	bool bTruckNear = false;
	if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
		{
			UDITeardownComponent* T = WT.Get();
			const ADITruck* Tr = T ? T->Truck() : nullptr;
			if (!Tr || !Tr->Sim()) continue;
			if (FVector::Dist(Tr->GetActorLocation(), Aim.Eye) < 800.0) bTruckNear = true;
			for (int32 i = 0; i < T->JackPlaceCount(); i++)
			{
				FVector At, Along;
				if (!T->JackPlaceAt(i, At, Along)) continue;
				double Ahead = 0;
				double Off = OffLine(At, Aim.Eye, Aim.Dir, Ahead);
				// A jack already set wins over the bare points beside it, and pointing at the jack itself counts:
				// in 0.17.0 one set under a back axle end showed only "set the jack there" for the axle's middle,
				// with no way to let it down or take it away (the person, 2026-12-15).
				// Anywhere on a set jack is its click spot (the person, 2026-12-15): the look line through the
				// jack's box, a few cm grown, takes it whatever point is nearer the line.
				bool bSet = false;
				if (T->HasJack(i))
				{
					bSet = true;
					if (const UStaticMeshComponent* M = T->JackMeshAt(i))
					{
						const FBox Box = M->Bounds.GetBox().ExpandBy(8.0);
						const FVector End = Aim.Eye + Aim.Dir * (Reach + 150.0);
						FVector HitAt, HitNormal;
						float HitTime = 0.f;
						if (Box.IsInside(Aim.Eye) || FMath::LineExtentBoxIntersection(Box, Aim.Eye, End, FVector::ZeroVector, HitAt, HitNormal, HitTime))
						{
							Best = T;
							BestW = i;
							BestScore = -1e6;   // (nothing beats pointing at the jack itself)
							continue;
						}
						double AheadM = 0;
						const double OffM = OffLine(M->Bounds.Origin, Aim.Eye, Aim.Dir, AheadM);
						if (OffM < Off) { Off = OffM; Ahead = AheadM; }
					}
				}
				// (The nearer of two points on the line you look along: from her side, her near sill and her far
				// one are in line, and with her rocked on the jack the far one could come out a few cm nearer the
				// line: b26's stand:holds let down nothing, the far sill offered instead.)
				const double Score = Off + 0.1 * Ahead - (bSet ? 60.0 : 0.0);
				if (Ahead > 0 && Ahead < Reach + 60.0 && Off < (bSet ? BestOff + 40.0 : BestOff) && Score < BestScore)
				{
					BestScore = Score;
					Best = T;
					BestW = i;
				}
			}
		}
	float Rate = 0.f;
	if (Best)
	{
		const float Lift = Best->JackLift(BestW);
		const FString Where = Best->JackPlaceName(BestW);
		if (Lift < 0.f)
		{
			// (Its weight on this point against what the jack here lifts: the person, 2026-12-03.)
			const FString Heavy = Best->JackTooHeavy(BestW);
			Prompt = Heavy.IsEmpty() ? FString::Printf(TEXT("Under %s (%.1f t; the jack lifts %.0f t)   Left mouse: set the jack there"), *Where, Best->JackLoadTonnes(BestW), Best->JackRatedHere())
									 : FString::Printf(TEXT("Under %s: %s"), *Where, *Heavy);
			if (bE) ServerJack(Best, BestW, true);
			JackClickHeld = -1.f;   // (the same press, held on, pumps it: not a click to take it away)
		}
		else Rate = WorkSetJack(Best, BestW, Dt, bUp, bDown, bE, bShared, false);
	}
	else if (bTruckNear)
		Prompt = TEXT("The jack: look under her at an axle end (inside a wheel), an axle's middle or a sill, behind a front wheel or ahead of a back one");
	SendPump(Best, BestW, Rate);
}

float UDIWorkshopHands::WorkSetJack(UDITeardownComponent* T, int32 Place, float Dt, bool bUp, bool bDown, bool bE, bool bShared, bool bHands)
{
	const float Lift = T->JackLift(Place);
	const FString Where = T->JackPlaceName(Place);
	const bool bDown0 = Lift <= 0.01f;
	if (bHands)
		// With empty hands: let down by its release, taken away once down; pumping wants its handle (the jack in
		// hand). (The person, 2026-12-15: a jack set under the Scout couldn't be let down or picked up at all.)
		Prompt = FString::Printf(TEXT("The jack under %s: up %.0f cm   %s%s"), *Where, Lift * 100.f,
			bDown0 ? TEXT("Left mouse: take it away") : TEXT("Hold Right mouse: let it down"),
			bDown0 ? TEXT("") : TEXT("   (the jack in hand pumps it up)"));
	else
		Prompt = FString::Printf(TEXT("The jack under %s: up %.0f cm   Hold Left mouse: pump it up   Right mouse: let it down%s"), *Where, Lift * 100.f,
			bDown0 ? TEXT("   Left mouse (tapped): take it away") : TEXT(""));
	// Right down, a click takes it away and a hold pumps (E alone takes it away too).
	if (bE && (!bShared || bHands) && bDown0)
	{
		ServerJack(T, Place, false);
		JackClickHeld = -1.f;
		if (bHands) bWorkUsed = true;   // (the click was the jack's: not a part picked up behind it)
		return 0.f;
	}
	if (bHands) return bDown ? -1.f : 0.f;
	if (bShared && bDown0) JackClickHeld = 0.f;
	bool bPump = bUp;
	if (JackClickHeld >= 0.f)
	{
		if (bUp) JackClickHeld += Dt;
		bPump = bUp && JackClickHeld >= JackHold;
		if (!bUp)
		{
			if (JackClickHeld < JackHold && bDown0) ServerJack(T, Place, false);
			JackClickHeld = -1.f;
		}
		else if (bPump) JackClickHeld = -1.f;
	}
	return bPump ? 1.f : (bDown ? -1.f : 0.f);
}

void UDIWorkshopHands::SendPump(UDITeardownComponent* T, int32 Place, float Rate)
{
	if (Rate != PumpSent || (Rate != 0.f && (PumpOn.Get() != T || PumpWheel != Place)))
	{
		PumpSent = Rate;
		PumpOn = T;
		PumpWheel = Place;
		ServerPump(T, Place, Rate);
	}
}

bool UDIWorkshopHands::SetJackSeen(double MaxCm, UDITeardownComponent*& OutT, int32& OutPlace, double& OutDist) const
{
	OutT = nullptr;
	OutPlace = -1;
	OutDist = MaxCm;
	if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
		{
			UDITeardownComponent* T = WT.Get();
			if (!T || !T->Truck() || !T->Truck()->Sim()) continue;
			for (int32 i = 0; i < T->JackPlaceCount(); i++)
			{
				const UStaticMeshComponent* M = T->HasJack(i) ? T->JackMeshAt(i) : nullptr;
				if (!M) continue;
				// (Its world box, 8 cm grown, as UseJack's own pick: the model's handle and its foot count.)
				const FBox Box = M->Bounds.GetBox().ExpandBy(8.0);
				double D = 0.0;
				if (Box.IsInside(Aim.Eye)) D = 0.0;
				else
				{
					FVector HitAt, HitNormal;
					float HitTime = 0.f;
					if (!FMath::LineExtentBoxIntersection(Box, Aim.Eye, Aim.Eye + Aim.Dir * MaxCm, FVector::ZeroVector, HitAt, HitNormal, HitTime)) continue;
					D = FVector::Dist(Aim.Eye, HitAt);
				}
				if (D >= OutDist) continue;
				OutDist = D;
				OutT = T;
				OutPlace = i;
			}
		}
	return OutT != nullptr;
}

void UDIWorkshopHands::UseCrane(bool bHookKey, bool bClick, bool bPumpHeld, bool bReleaseHeld, bool bLetGo)
{
	ADIEngineCrane* C = Crane;
	// Looking at the hook, or at what hangs on it: a left click there hooks or unhooks (the person,
	// 2026-11-30: "make that LM Click when I am looking at it"); a click anywhere else lets go of the handle,
	// as the second click on every thing you take.
	const bool bAtHook = LooksAtHook(Aim.Eye, Aim.Dir);
	if (bClick)
	{
		if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->TakeWorkPress(TEXT("workshop"));
		bWorkUsed = true;
	}
	const bool bHook = bHookKey || (bClick && bAtHook);
	if (bLetGo || (bClick && !bAtHook))
	{
		CranePumpSent = CraneReleaseSent = false;
		ServerLetGo();
		return;
	}
	// The wheel up pumps the ram's handle (the boom rises a stroke a notch); the wheel down, or right mouse
	// held, presses the release button on the handle's grip (the boom lets down slowly).
	if (bPumpHeld != CranePumpSent || bReleaseHeld != CraneReleaseSent)
	{
		CranePumpSent = bPumpHeld;
		CraneReleaseSent = bReleaseHeld;
		ServerCraneControls(bPumpHeld, bReleaseHeld);
	}
	const FVector Hook = C->HookPoint()->GetComponentLocation();
	TArray<FString> Lines;
	Lines.Add(TEXT("Pushing the engine crane   Walk: push it   Left mouse on the hook: hook on or off   Left mouse anywhere else: let go"));
	const bool bOver = C->Rig().Overloaded(C->LoadKg());
	FString Pumping = bReleaseHeld ? TEXT("Letting the boom down") : bPumpHeld ? (bOver ? TEXT("Too heavy: the pump won't lift it") : C->Rig().AtTop() ? TEXT("Right up") : TEXT("Pumping it up")) : FString();
	Lines.Add(FString::Printf(TEXT("Mouse wheel up: pump the handle   Wheel down or right mouse: release button (let it down)   Hook %.2f m up%s%s"),
		C->HookHeight() / 100.f, Pumping.IsEmpty() ? TEXT("") : TEXT("   "), *Pumping));
	if (ADILoosePart* L = C->Load())
	{
		// On the hook: lowered onto its place on a truck, or let down where it is.
		UDITeardownComponent* FitHere = nullptr;
		FString Why;
		if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
			for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
			{
				UDITeardownComponent* T = WT.Get();
				FVector Eye;
				if (!T || !EyeOf(L->Kind(), L->Part(), T->PlaceTransform(L->Part()), Eye)) continue;
				if (FVector::Dist(Eye, Hook) > ADIEngineCrane::HookReach * 1.5f) continue;
				const FString R = T->FitRefusal(L->Kind(), L->Part());
				if (R.IsEmpty()) FitHere = T;
				else Why = R;
			}
		if (FitHere) Lines.Add(FString::Printf(TEXT("Left mouse on the hook: unhook the %s into her"), *L->Label()));
		else Lines.Add(FString::Printf(TEXT("Left mouse on the hook: unhook the %s and set it down here%s"), *L->Label(), Why.IsEmpty() ? TEXT("") : *(TEXT("   (") + Why + TEXT(")"))));
		if (bHook) ServerUnhook(FitHere);
	}
	else
	{
		// What's under the hook: an engine or gearbox in a truck, or loose on the floor.
		UDITeardownComponent* OnT = nullptr;
		FName OnP;
		ADILoosePart* OnL = nullptr;
		FString Why;
		if (const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this))
			for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
			{
				UDITeardownComponent* T = WT.Get();
				const DeadIronWorkshop::Register* R = T ? T->Reg() : nullptr;
				if (!R) continue;
				for (const DeadIronWorkshop::Place& P : R->Places)
				{
					const FName N(UTF8_TO_TCHAR(P.Id.c_str()));
					UStaticMeshComponent* M = P.bEye && !T->IsGone(N) ? T->MeshOf(N) : nullptr;
					FVector Eye;
					if (!M || !EyeOf(T->Kind(), N, M->GetComponentTransform(), Eye) || FVector::Dist(Eye, Hook) > ADIEngineCrane::HookReach) continue;
					const FString Refusal = T->TakeOffRefusal(N, true);
					if (Refusal.IsEmpty())
					{
						OnT = T;
						OnP = N;
					}
					else Why = FString::Printf(TEXT("The %s: %s"), *TruckLabel(T, N), *Refusal);
				}
			}
		for (TActorIterator<ADILoosePart> It(GetWorld()); It && !OnT && !OnL; ++It)
		{
			FVector Eye;
			if (!It->Holder() && !It->Hook() && EyeOf(It->Kind(), It->Part(), It->GetActorTransform(), Eye) && FVector::Dist(Eye, Hook) <= ADIEngineCrane::HookReach)
				OnL = *It;
		}
		if (OnT) Lines.Add(FString::Printf(TEXT("Left mouse on the hook: hook the %s on and lift it out"), *TruckLabel(OnT, OnP)));
		else if (OnL) Lines.Add(FString::Printf(TEXT("Left mouse on the hook: hook the %s on"), *OnL->Label()));
		else if (!Why.IsEmpty()) Lines.Add(Why);
		else Lines.Add(TEXT("Bring the hook to an engine's or gearbox's lifting eye (pump it up or let it down to its height)"));
		if (bHook && (OnT || OnL)) ServerHook(OnT, OnP, OnL);
		else if (bHook) Say(TEXT("Nothing under the hook to hook on: bring it to an engine's or gearbox's lifting eye"));
	}
	if (!bAtHook) Lines.Add(TEXT("(Look at the hook, then {Work} hooks on or off)"));
	Prompt = FString::Join(Lines, TEXT("\n"));
}

bool UDIWorkshopHands::LooksAtHook(const FVector& Eye, const FVector& Dir) const
{
	const ADIEngineCrane* C = Crane;
	if (!C) return false;
	// Within a hand's breadth of the hook's eye, or on what hangs from it, within reach.
	const FVector Hook = C->HookPoint()->GetComponentLocation();
	const FVector End = Eye + Dir * 400.f;
	if (FMath::PointDistToSegment(Hook, Eye, End) < 25.f) return true;
	if (const ADILoosePart* L = C->Load())
	{
		FVector Mid, Half;
		L->GetActorBounds(true, Mid, Half);
		if (FMath::LineBoxIntersection(FBox(Mid - Half, Mid + Half).ExpandBy(5.f), Eye, End, End - Eye)) return true;
	}
	return false;
}

DeadIronWorkshop::Job UDIWorkshopHands::WantJob() const
{
	DeadIronWorkshop::Job J;
	switch (InHand)
	{
	case EDIWorkTool::Blaster: J.Act = DeadIronWorkshop::EAct::Blast; break;
	case EDIWorkTool::Primer: J.Act = DeadIronWorkshop::EAct::Prime; break;
	default:
		if (CoatIdx >= 0)
		{
			J.Act = DeadIronWorkshop::EAct::Coat;
			J.Finish = DeadIronWorkshop::Palette::Coat(CoatIdx);
		}
		else
		{
			J.Act = DeadIronWorkshop::EAct::Paint;
			J.Colour = Colour;
			J.Finish = DeadIronWorkshop::Palette::Finish(FinishIdx);
		}
		break;
	}
	return J;
}

void UDIWorkshopHands::UseSpray(float Dt, bool bFire, bool bE)
{
	bSprayTicked = true;
	if (InHand == EDIWorkTool::SprayGun)
	{
		if (DI_PRESSED(ColourPrev)) Colour = (Colour + DeadIronWorkshop::Palette::Count - 1) % DeadIronWorkshop::Palette::Count;
		if (DI_PRESSED(ColourNext)) Colour = (Colour + 1) % DeadIronWorkshop::Palette::Count;
		if (DI_PRESSED(Finish)) FinishIdx = (FinishIdx + 1) % DeadIronWorkshop::Palette::FinishCount;
		if (DI_PRESSED(Coat)) CoatIdx = CoatIdx + 1 >= DeadIronWorkshop::Palette::CoatCount ? -1 : CoatIdx + 1;
	}
	const DeadIronWorkshop::Job Want = WantJob();
	// What it's pointed at, and that thing's paint now.
	UDITeardownComponent* T = Aim.Truck.Get();
	ADILoosePart* L = Aim.Loose.Get();
	if (L && (L->Holder() == Pawn())) L = nullptr;
	// Held up in front of you: that is what it works (the jet meets it wherever you point at it).
	const bool bUp = WorkHolding();
	if (bUp)
	{
		L = Held;
		T = nullptr;
	}
	FName Part = L ? L->Part() : Aim.Part;
	const FDIPartFinish* Now = L ? &L->Finish() : (T && !Part.IsNone() ? T->FinishOf(Part) : nullptr);
	const bool bSameTarget = Job && Job->Live() && ((L && JobLoose.Get() == L) || (!L && T && JobTruck.Get() == T && Job->Part() == Part));
	FString ToolText = ToolName(InHand);
	if (InHand == EDIWorkTool::SprayGun)
		ToolText = CoatIdx >= 0 ? Un(DeadIronWorkshop::Palette::CoatName(Want.Finish))
							: FString::Printf(TEXT("%s %s"), *Un(DeadIronWorkshop::Palette::Name(Colour)), *Un(DeadIronWorkshop::Palette::FinishName(Want.Finish)));
	TArray<FString> Lines;
	Lines.Add(InHand == EDIWorkTool::SprayGun ? FString::Printf(TEXT("%s   {ColourPrev} {ColourNext}: colour   {Finish}: finish   {Coat}: coat"), *ToolText) : ToolText);
	// What the shed's shelf has of what this uses (Shop/DIShopSubsystem: bought in the parts book).
	if (const UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this))
	{
		const std::string Uses = DeadIronShop::SupplyFor(Want);
		// (The sandblaster uses nothing off the shelf: grit is endless.)
		if (!Uses.empty()) Lines.Add(FString::Printf(TEXT("On the shelf: %s of %s"), *Un(DeadIronShop::SupplyAmount(Uses, Shop->Supplies().Have(Uses)).c_str()), *Un(DeadIronShop::SupplyName(Uses).c_str())));
	}
	if (bFire && !bSameTarget && JobEndIn < 0.f)
	{
		if (!Now)
			Lines.Add(T || L ? TEXT("Nothing on that takes paint") : TEXT("Point it at a part"));
		else
		{
			std::string Why = DeadIronWorkshop::Check(Now->ToSim(), Want);
			// (And whether the shed's shelf has the primer or paint for a part this size: Shop/DIShopSubsystem.)
			if (Why.empty())
			{
				const FString Short = UDIShopSubsystem::SupplyCheck(this, L ? L->MeshComponent() : (T ? T->MeshOf(Part) : nullptr), Want);
				if (!Short.IsEmpty()) Why = TCHAR_TO_UTF8(*Short);
			}
			if (!Why.empty()) Lines.Add(Un(Why.c_str()));
			else
			{
				if (Job && Job->Live())
				{
					SendWork(true);
					Job->End();
				}
				if (!Job) Job = MakeUnique<FDISprayJob>();
				TArray<const AActor*> Ignore;
				Ignore.Add(GetOwner());
				if (T && T->GetOwner()) Ignore.Add(T->GetOwner());
				if (L) Ignore.Add(L);
				UStaticMeshComponent* M = L ? L->MeshComponent() : T->MeshOf(Part);
				const FName Kind = L ? L->Kind() : T->Kind();
				if (Job->Begin(GetWorld(), M, Kind, Part, Want, Ignore))
				{
					JobTruck = L ? nullptr : T;
					JobLoose = L;
				}
				else Lines.Add(TEXT("Nothing on that a spray can get at"));
			}
		}
	}
	const bool bLive = Job && Job->Live() && JobEndIn < 0.f;
	const uint8 WantFiring = bLive && bFire ? (Want.Act == DeadIronWorkshop::EAct::Blast ? 2 : (Want.Act == DeadIronWorkshop::EAct::Prime ? 3 : 1)) : 0;
	if (WantFiring && WantFiring != Firing)
	{
		// The jet's colour, for everyone's drawing of it (Jet/DIJetFx).
		FColor C(200, 180, 140);
		// The blast's: what it beats off the surface, the part's own paint as it is drawn now (its dust is that
		// and rust: Jet/DIJetFx; 0.13.0, the person: "much more paint dust and rust dust").
		if (Want.Act == DeadIronWorkshop::EAct::Blast) C = PaintDustOf(Job->Mesh());
		else if (Want.Act == DeadIronWorkshop::EAct::Prime) C = FLinearColor(float(DeadIronWorkshop::Palette::Primer().R), float(DeadIronWorkshop::Palette::Primer().G), float(DeadIronWorkshop::Palette::Primer().B)).ToFColor(true);
		else if (Want.Act == DeadIronWorkshop::EAct::Paint)
		{
			const DeadIronWorkshop::Rgb K = DeadIronWorkshop::Palette::Colour(Want.Colour);
			C = FLinearColor(float(K.R), float(K.G), float(K.B)).ToFColor(true);
		}
		else if (Want.Act == DeadIronWorkshop::EAct::Coat) C = Want.Finish == "enamel_black" ? FColor(20, 20, 20) : (Want.Finish == "enamel_silver" ? FColor(170, 170, 172) : FColor(235, 235, 225));
		if (C != JetColour)
		{
			JetColour = C;
			if (GetOwnerRole() != ROLE_Authority) ServerSetJetColour(C);
		}
	}
	if (bUp && !bLive)
		Lines.Add(FString::Printf(TEXT("Holding the %s up   Left mouse: %s   Right mouse held: turn it   Wheel: nearer / further   {Drop}: put it down"), *Held->Label(),
			Want.Act == DeadIronWorkshop::EAct::Blast ? TEXT("blast") : (Want.Act == DeadIronWorkshop::EAct::Prime ? TEXT("prime") : TEXT("spray"))));
	if (WantFiring)
	{
		// What it's on, for everyone's fine mask (Workshop/DIWorkPaint).
		AActor* On = JobLoose.IsValid() ? static_cast<AActor*>(JobLoose.Get()) : (JobTruck.IsValid() ? JobTruck->GetOwner() : nullptr);
		const FName OnPart = JobLoose.IsValid() ? NAME_None : (Job ? Job->Part() : NAME_None);
		if (On != JetOn || OnPart != JetPart)
		{
			JetOn = On;
			JetPart = OnPart;
			if (GetOwnerRole() != ROLE_Authority) ServerSetJetOn(On, OnPart);
		}
	}
	if (WantFiring != Firing)
	{
		Firing = WantFiring;
		OnRep_Firing();
		if (GetOwnerRole() != ROLE_Authority) ServerSetFiring(WantFiring);
	}
	if (bLive)
	{
		Job->Step(Dt, Aim.Eye, Aim.Dir, bFire);
		WorkWait -= Dt;
		if (WorkWait <= 0.f)
		{
			WorkWait = 0.25f;
			SendWork(false);
		}
		const FString On = JobLoose.IsValid() ? JobLoose->Label() : TruckLabel(JobTruck.Get(), Job->Part());
		const TCHAR* Doing = Want.Act == DeadIronWorkshop::EAct::Blast ? TEXT("Blasting") : (Want.Act == DeadIronWorkshop::EAct::Prime ? TEXT("Priming") : TEXT("Spraying"));
		// (What was done on it before, by anyone, counts: the part's work map.)
		double Done = Job->Covered();
		if (Want.Act != DeadIronWorkshop::EAct::Coat)
			Done = FMath::Max(Done, JobLoose.IsValid() ? JobLoose->WorkShare(Want.Act) : (JobTruck.IsValid() ? JobTruck->WorkShare(Job->Part(), Want.Act) : 0.0));
		// (No distance or pace readout for any of them: the person, 0.5.2, "remove mini game for sandblasting
		// (I dont want a proximity readout)", and since the clip-style rework (1 Dec 2026) the guns lay the same
		// anywhere they reach too. Just how far it has got.)
		Lines.Add(FString::Printf(TEXT("%s the %s: %.0f%% %s"), Doing, *On, Done * 100.0, Want.Act == DeadIronWorkshop::EAct::Blast ? TEXT("bare") : TEXT("covered")));
		if (Job->Ready()) Lines.Add(TEXT("E: that'll do"));
		// (A blast, primer or paint finishes by itself at 90 %, Finish.h AutoDoneShare; a lacquer coat when the
		// coverage is full.)
		const bool bAuto = Want.Act != DeadIronWorkshop::EAct::Coat ? Done >= DeadIronWorkshop::AutoDoneShare(Want.Act) : Job->Complete();
		if (bAuto || (bE && Job->Ready())) SendJob();
	}
	Prompt = FString::Join(Lines, TEXT("\n"));
}

void UDIWorkshopHands::SendWork(bool bAll)
{
	if (!Job || !Job->Live() || Job->Job().Act == DeadIronWorkshop::EAct::Coat) return;
	const DeadIronWorkshop::Job R = Job->Result();
	const FName Fin = R.Finish.empty() ? NAME_None : FName(UTF8_TO_TCHAR(R.Finish.c_str()));
	TArray<uint16> Idx;
	TArray<uint8> Amt;
	// (A thousand points a call: a few calls when it stops all at once.)
	for (int32 Calls = 0; Calls < (bAll ? 8 : 1) && Job->TakeWork(Idx, Amt, 1024); ++Calls)
		ServerWork(JobTruck.Get(), Job->Part(), JobLoose.Get(), uint8(R.Act), R.Colour, Fin, float(R.Quality), float(R.Runs), Idx, Amt);
}

void UDIWorkshopHands::SendJob()
{
	if (!Job || !Job->Live()) return;
	SendWork(true);
	const DeadIronWorkshop::Job R = Job->Result();
	const FName Fin = R.Finish.empty() ? NAME_None : FName(UTF8_TO_TCHAR(R.Finish.c_str()));
	ServerApplyJob(JobTruck.Get(), Job->Part(), JobLoose.Get(), uint8(R.Act), R.Colour, Fin, float(R.Quality), float(R.Runs));
	JobEndIn = 0.6f;
	StopFiring();
}

void UDIWorkshopHands::FindBoltLights(float Dt)
{
	const bool bBolts = OnFixings(InHand);
	if (!bBolts || Crane || Held)
	{
		Lights.Reset();
		LightCands.Reset();
		LightsWait = 0.f;
		return;
	}
	const DeadIronWorkshop::ETool Have = FixingTool(InHand);
	const UDIWorkshopSubsystem* W = UDIWorkshopSubsystem::Get(this);
	if (!W) return;
	// The fixings that could be lit (which can be turned only changes as people work): twice a second.
	LightsWait -= Dt;
	if (LightsWait <= 0.f)
	{
		LightsWait = 0.5f;
		TMap<TTuple<const UDITeardownComponent*, FName, int32>, bool> WasSeen;
		for (const FBoltLight& L : LightCands) WasSeen.Add(MakeTuple(L.Truck.Get(), L.Part, L.Bolt), L.bSeen);
		LightCands.Reset();
		for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
		{
			UDITeardownComponent* T = WT.Get();
			if (!T || !T->GetOwner() || FVector::DistSquared(T->GetOwner()->GetActorLocation(), Aim.Eye) > FMath::Square(LightReach + 800.0)) continue;
			std::vector<DeadIronWorkshop::BoltMark> Marks = T->Workable(Have);
			const size_t Turnable = Marks.size();
			for (const DeadIronWorkshop::BoltMark& M : T->Blocked(Have)) Marks.push_back(M);
			for (size_t MI = 0; MI < Marks.size(); ++MI)
			{
				const DeadIronWorkshop::BoltMark& M = Marks[MI];
				FBoltLight L;
				L.Truck = T;
				L.Part = FName(UTF8_TO_TCHAR(M.Place.c_str()));
				L.Bolt = M.Bolt;
				L.bOut = M.bOut;
				L.bSlack = M.bSlack && (InHand == EDIWorkTool::Spanner || InHand == EDIWorkTool::Impact);
				L.bBlocked = MI >= Turnable;
				if (const bool* Was = WasSeen.Find(MakeTuple((const UDITeardownComponent*)T, L.Part, L.Bolt))) L.bSeen = *Was;
				LightCands.Add(L);
			}
		}
		LightNext = 0;
	}
	// Every frame: those in reach and in front (cheap); a few of those looked at for what's in the way, in turn.
	TArray<const AActor*> Trucks;
	for (const TWeakObjectPtr<UDITeardownComponent>& WT : W->All())
		if (const UDITeardownComponent* T = WT.Get()) Trucks.Add(T->GetOwner());
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBoltLights), false);
	Q.AddIgnoredActor(GetOwner());
	Q.AddIgnoredActors(Trucks);
	Lights.Reset();
	int32 Traces = 0;
	const int32 N = LightCands.Num();
	for (int32 K = 0; K < N; ++K)
	{
		const int32 I = (LightNext + K) % N;
		FBoltLight& L = LightCands[I];
		UDITeardownComponent* T = L.Truck.Get();
		const UStaticMeshComponent* C = T ? T->MeshOf(L.Part) : nullptr;
		if (!T || !DIPartShapes::PlaceOf(T->Kind(), L.Part) || !ADITruck::PartShown(C))
		{
			L.bSeen = false;
			continue;
		}
		const FVector At = T->BoltAt(L.Part, L.Bolt);
		const FVector To = At - Aim.Eye;
		const double D = To.Size();
		if (D > LightReach || D < 1.0 || FVector::DotProduct(To / D, Aim.Dir) < 0.2)
		{
			L.bSeen = false;
			continue;
		}
		if (Traces < LightTracesPerFrame)
		{
			++Traces;
			LightNext = (I + 1) % N;
			// In sight: no other part of hers in front of it (its own surface it sits on is allowed), no wall.
			double HitD = 0;
			const FName First = T->PartAt(Aim.Eye, To / D, D, HitD);
			L.bSeen = !((!First.IsNone() && HitD < D - (First == L.Part ? 8.0 : 4.0)) || GetWorld()->LineTraceTestByChannel(Aim.Eye, At, ECC_Visibility, Q));
		}
		if (L.bSeen) Lights.Add(L);
	}
}

void UDIWorkshopHands::DrawHoop(UCanvas* Canvas, const FVector2D& Mid, float R, float Thick, const FLinearColor& Col, float Share, int32 Sense)
{
	const int32 Steps = FMath::Clamp(FMath::RoundToInt(R * 1.2f), 20, 48);
	const int32 Upto = FMath::Clamp(FMath::CeilToInt(Steps * Share), 0, Steps);
	const FLinearColor Edge(0.f, 0.f, 0.f, 0.55f * Col.A);
	// A dark edge first, a little wider (it reads on bright paint and in daylight), then the colour over it.
	for (int32 Pass = 0; Pass < 2; ++Pass)
		for (int32 i = 0; i < Upto; i++)
		{
			// (From the top, clockwise for Sense +1, anticlockwise for -1: the way the bolt turns.)
			const float A0 = -UE_HALF_PI + Sense * UE_TWO_PI * i / Steps, A1 = -UE_HALF_PI + Sense * UE_TWO_PI * (i + 1) / Steps;
			const FVector2D P0 = Mid + R * FVector2D(FMath::Cos(A0), FMath::Sin(A0)), P1 = Mid + R * FVector2D(FMath::Cos(A1), FMath::Sin(A1));
			if (Pass == 0) Canvas->K2_DrawLine(P0, P1, Thick + 2.5f, Edge);
			else Canvas->K2_DrawLine(P0, P1, Thick, Col);
		}
}

FString UDIWorkshopHands::FixingName(const DeadIronWorkshop::Place& P)
{
	FString Part = UTF8_TO_TCHAR(P.Label.c_str());
	if (Part.IsEmpty()) Part = UTF8_TO_TCHAR(P.Id.c_str());
	Part.RemoveFromStart(TEXT("her "), ESearchCase::IgnoreCase);
	const TCHAR* What = P.Wheel >= 0 ? TEXT("wheel nut") : (P.Fixing == DeadIronWorkshop::EFixing::Screws ? TEXT("screw") : TEXT("bolt"));
	FString S = FString::Printf(TEXT("%s: %s"), *Part, What);
	if (S.Len()) S[0] = FChar::ToUpper(S[0]);
	return S;
}

bool UDIWorkshopHands::FixingWins(float Claimed) const
{
	if (!OnFixings(InHand)) return false;
	const UDITeardownComponent* T = Aim.Truck.Get();
	if (!T || Aim.Part.IsNone() || Claimed < 0.5f || Aim.Dist - Claimed > FixingLead) return false;
	const DeadIronWorkshop::Place* Pl = DIPartShapes::PlaceOf(T->Kind(), Aim.Part);
	if (!Pl || Pl->Bolts.empty()) return false;
	const DeadIronWorkshop::ETool Have = FixingTool(InHand);
	return DeadIronWorkshop::ToolFor(*Pl) == Have && T->BoltNear(Aim.Part, Aim.Eye, Aim.Dir, 8.0) >= 0;
}

FString UDIWorkshopHands::AimedBoltName() const
{
	const UDITeardownComponent* T = Aimed.Truck.Get();
	const DeadIronWorkshop::Place* Pl = T && Aimed.Bolt >= 0 ? DIPartShapes::PlaceOf(T->Kind(), Aimed.Part) : nullptr;
	return Pl ? FixingName(*Pl) : FString();
}

void UDIWorkshopHands::DrawBoltLights(UCanvas* Canvas)
{
	if (Lights.Num() == 0) return;
	const FLinearColor Undo(0.35f, 1.f, 0.45f, 1.f), DoUp(1.f, 0.72f, 0.12f, 1.f), Slack(1.f, 0.22f, 0.15f, 1.f), Grey(0.72f, 0.74f, 0.76f, 0.9f);
	for (const FBoltLight& L : Lights)
	{
		UDITeardownComponent* T = L.Truck.Get();
		const DeadIronWorkshop::Place* Pl = T ? DIPartShapes::PlaceOf(T->Kind(), L.Part) : nullptr;
		const UStaticMeshComponent* C = T ? T->MeshOf(L.Part) : nullptr;
		if (!Pl || !C) continue;
		const FVector At = T->BoltAt(L.Part, L.Bolt);
		const double D = FVector::Dist(At, Aim.Eye);
		if (D < 1.0 || FVector::DotProduct((At - Aim.Eye) / D, Aim.Dir) < 0.1) continue;   // (behind the eye)
		const FVector S = Canvas->Project(At);
		// (Bolder than before, 30 Nov 2026: thicker bands with a dark edge, never smaller than 8 px.)
		const float R = FMath::Clamp(float(2600.0 / FMath::Max(D, 1.0)), 8.f, 20.f);
		const bool bAimed = Aimed.Bolt == L.Bolt && Aimed.Part == L.Part && Aimed.Truck.Get() == T;
		const FLinearColor Col = L.bBlocked ? Grey : (L.bOut ? DoUp : (L.bSlack ? Slack : Undo));
		const FVector2D Mid(S.X, S.Y);
		if (bAimed)
		{
			DrawHoop(Canvas, Mid, R * 1.6f, 5.f, Col);
			// How far through turning it you are.
			const float Need = T->BoltTime();
			// (It fills the way the bolt turns: anticlockwise undoing one, clockwise doing one up.)
			if (BoltHeld > 0.f && Need > 0.f)
				DrawHoop(Canvas, Mid, R * 1.6f + 6.f, 4.f, FLinearColor::White, FMath::Min(1.f, BoltHeld / Need),
					DeadIronWorkshop::RingSense(L.bOut ? DeadIronWorkshop::EThreadWay::DoUp : DeadIronWorkshop::EThreadWay::Undo));
			// The torque wrench: what this bolt wants, beside its ring (the person: "torque settings for the bolts").
			const double Spec = (InHand == EDIWorkTool::Spanner || InHand == EDIWorkTool::Impact) && !L.bBlocked ? DeadIronWorkshop::SpecTorque(*Pl) : 0.0;
			if (Spec > 0.0)
			{
				const FString Want = FString::Printf(TEXT("%.0f Nm%s"), Spec, L.bSlack ? TEXT(" (slack)") : TEXT(""));
				Canvas->SetDrawColor(Col.ToFColor(true));
				Canvas->DrawText(FDIStyle::Font(EDIFace::Label), Want, Mid.X + R * 1.6f + 10.f, Mid.Y - 9.f);
			}
			// What it is, just above its ring, in its ring's colour (green, amber or red): looked over quickly
			// one fixing after another. The line above the hot bar no longer names it.
			const float Above = DrawLabel(Canvas, FixingName(*Pl), Mid.X, Mid.Y - R * 1.6f - 8.f, Col);
			// A grey one: what has to come off first, over its name.
			if (L.bBlocked) DrawLabel(Canvas, Capital(T->WhyBlocked(L.Part)), Mid.X, Mid.Y - R * 1.6f - 10.f - Above, Col);
		}
		else DrawHoop(Canvas, Mid, R, 3.5f, Col);
	}
}

void UDIWorkshopHands::DrawHud(AHUD* Hud, UCanvas* Canvas)
{
	const APawn* P = Pawn();
	if (!Hud || !Canvas || !P || Hud->GetOwningPawn() != P || !LocalPC()) return;
	// (The tools along the bottom are the kit's hot bar: Kit/DIKitComponent.)
	DrawBoltLights(Canvas);
	// The place a carried part goes on: a green hoop round it, beating (as well as its shape glowing there).
	if (GlowNow == EGlow::FitSpot && Held)
	{
		const FVector To = FitSpotAt - Aim.Eye;
		if (FVector::DotProduct(To, Aim.Dir) > 0.0)
		{
			const FVector S = Canvas->Project(FitSpotAt);
			const UWorld* W = GetWorld();
			const float Beat = 0.5f + 0.5f * FMath::Sin(float(W ? W->GetTimeSeconds() : 0.0) * 5.f);
			const float R = FMath::Clamp(float(9000.0 / FMath::Max(To.Size(), 1.0)), 22.f, 60.f) * (1.f + 0.12f * Beat);
			const FLinearColor Green(0.4f, 1.f, 0.55f, 0.85f + 0.15f * Beat);
			// (Its words are in the prompt band with the rest, UI/DIPrompts: "Left mouse: put the ... on".)
			DrawHoop(Canvas, FVector2D(S.X, S.Y), R, 5.f, Green);
		}
	}
	Carry.Draw(Canvas);
	// What you're at, and what was said back: the band just above the hot bar (UI/DIPrompts.h).
	FDIPrompts::Add(Prompt);
	if (Lights.Num() > 0)
	{
		bool bAnySlack = false;
		for (const FBoltLight& L : Lights) bAnySlack |= L.bSlack;
		FDIPrompts::Add(bAnySlack ? TEXT("Green: undo it (left mouse)   Amber: do it back up (right mouse)   Red: slack, pull it up (right mouse)")
								  : TEXT("Green: undo it (left mouse)   Amber: do it back up (right mouse)"));
	}
	if (!Said.IsEmpty() && GetWorld() && GetWorld()->GetTimeSeconds() < SaidUntil) FDIPrompts::Said(Said);
}

// ---- the part held up to work on (Sim/Workshop/HoldPose.h) ----

bool UDIWorkshopHands::WorkHolding() const { return Held && !Crane && IsSprayTool(InHand) && Held->Holder() == Pawn(); }

void UDIWorkshopHands::TurnHeld(float Yaw, float Pitch)
{
	if (!WorkHolding()) return;
	const DeadIronSim::Quat Q(HoldQ.X, HoldQ.Y, HoldQ.Z, HoldQ.W);
	const DeadIronSim::Quat T = DeadIronWorkshop::HoldPose::Turned(Q, Yaw, Pitch);
	HoldQ = FQuat(T.x, T.y, T.z, T.w);
}

void UDIWorkshopHands::TurnWithLook(bool bTurnHeld)
{
	APlayerController* PC = LocalPC();
	// The right mouse held: the mouse (or the pad's right stick) turns the part, and the view stays put.
	if (bTurnHeld != bTurning && PC)
	{
		bTurning = bTurnHeld;
		PC->SetIgnoreLookInput(bTurning);   // (a count: each on has its off)
	}
	else if (!PC) bTurning = false;
	if (!bTurning || !PC) return;
	float Dx = 0.f, Dy = 0.f;
	PC->GetInputMouseDelta(Dx, Dy);
	const UWorld* W = GetWorld();
	const float Dt = W ? W->GetDeltaSeconds() : 1.f / 60.f;
	// (HoldPose MouseTurn degrees a count of the mouse; the stick StickTurn degrees a second at full.)
	namespace HP = DeadIronWorkshop::HoldPose;
	const float Most = float(HP::MouseTurnMost);
	const float Yaw = FMath::Clamp(Dx * float(HP::MouseTurn), -Most, Most) + PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX) * float(HP::StickTurn) * Dt;
	const float Pitch = FMath::Clamp(Dy * float(HP::MouseTurn), -Most, Most) + PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY) * float(HP::StickTurn) * Dt;
	if (Yaw != 0.f || Pitch != 0.f) TurnHeld(Yaw, -Pitch);
}

void UDIWorkshopHands::SettleOnHeld() { SettleLeft = float(DeadIronWorkshop::HoldPose::SettleFor); }

void UDIWorkshopHands::WorkCursor(bool bOn, float Dt)
{
	namespace HP = DeadIronWorkshop::HoldPose;
	APlayerController* PC = LocalPC();
	if (!PC) bOn = false;
	if (bOn != bCursor)
	{
		// (The look input is a count, as the right mouse's turn has it: each on has its off, on the same
		// controller, even if they have left the body since: got in a truck, left the game.)
		if (bOn)
		{
			PC->SetIgnoreLookInput(true);
			CursorPC = PC;
		}
		else if (APlayerController* Was = CursorPC.Get()) Was->SetIgnoreLookInput(false);
		bCursor = bOn;
		CursorYaw = CursorPitch = 0.f;
		SettleLeft = bOn ? float(HP::SettleFor) : 0.f;
	}
	if (!bCursor) return;
	if (SettleLeft > 0.f)
	{
		// Just held up: the view eased onto the part's middle, the cursor in the middle of it.
		SettleLeft -= Dt;
		const FRotator Want(float(HP::ViewPitch(HoldDist > 0.f ? HoldDist : HP::MinDist)), HoldYaw, 0.f);
		PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), Want, Dt, float(HP::SettleRate)));
	}
	// (The right mouse held turns the part instead.)
	if (bTurning) return;
	float Dx = 0.f, Dy = 0.f;
	PC->GetInputMouseDelta(Dx, Dy);
	const float Yaw = Dx * float(HP::CursorRate) + PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX) * float(HP::CursorStick) * Dt;
	const float Pitch = Dy * float(HP::CursorRate) + PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY) * float(HP::CursorStick) * Dt;
	if (Yaw != 0.f || Pitch != 0.f) MoveCursorBy(Yaw, Pitch);
}

void UDIWorkshopHands::MoveCursorBy(float Yaw, float Pitch)
{
	namespace HP = DeadIronWorkshop::HoldPose;
	APlayerController* PC = LocalPC();
	if (!bCursor || !PC) return;
	double LY = 30.0, LP = 18.0;
	float Fov = 90.f;
	if (const UCameraComponent* Cam = GetOwner()->FindComponentByClass<UCameraComponent>()) Fov = Cam->FieldOfView;
	int32 SX = 16, SY = 9;
	PC->GetViewportSize(SX, SY);
	HP::CursorLimits(Fov, SY > 0 ? double(SX) / double(SY) : 16.0 / 9.0, LY, LP);
	double CY = CursorYaw, CP = CursorPitch, OY = 0.0, OP = 0.0;
	HP::MoveCursor(CY, CP, Yaw, Pitch, LY, LP, OY, OP);
	CursorYaw = float(CY);
	CursorPitch = float(CP);
	// Past the screen's edge the view follows (and, turned far enough, the part with it: DragYaw).
	if (OY != 0.0 || OP != 0.0)
	{
		FRotator R = PC->GetControlRotation();
		R.Yaw += float(OY);
		R.Pitch = FMath::ClampAngle(R.Pitch + float(OP), -80.f, 80.f);
		PC->SetControlRotation(R);
		SettleLeft = 0.f;
	}
}

void UDIWorkshopHands::AimCursorAt(const FVector& Point)
{
	APlayerController* PC = LocalPC();
	if (!bCursor || !PC) return;
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	const FVector L = Rot.UnrotateVector(Point - Eye);
	if (L.X <= 1.0) return;
	const float WantYaw = float(FMath::RadiansToDegrees(FMath::Atan2(L.Y, L.X)));
	const float WantPitch = float(FMath::RadiansToDegrees(FMath::Atan2(L.Z, FVector2D(L.X, L.Y).Size())));
	MoveCursorBy(WantYaw - CursorYaw, WantPitch - CursorPitch);
}

bool UDIWorkshopHands::CursorPoint(FVector& OutWorld) const
{
	if (!bCursor) return false;
	// (Held up, the aim reaches out to HeldReach: 0.11.0's 2.4 m holds put the part past Reach, and the point
	// went to 1.5 m along the look, off the part.)
	const float ReachNow = WorkHolding() ? HeldReach : Reach;
	FVector At;
	if (AimPoint(At)) OutWorld = At;
	else OutWorld = Aim.Eye + Aim.Dir * (Aim.Dist > 0.f && Aim.Dist < ReachNow ? Aim.Dist : float(DeadIronWorkshop::HoldPose::Converge));
	return true;
}

bool UDIWorkshopHands::AimPoint(FVector& OutWorld) const
{
	if (!LocalPC()) return false;
	FVector At;
	if (Job && Job->Live() && Job->Hit(At))
	{
		OutWorld = At;
		return true;
	}
	const float ReachNow = WorkHolding() ? HeldReach : Reach;
	if (Aim.Dist <= 0.f || Aim.Dist >= ReachNow - 1.f) return false;
	OutWorld = Aim.Eye + Aim.Dir * Aim.Dist;
	return true;
}

bool UDIWorkshopHands::CursorSpot(FVector& OutAt, float& OutRadiusCm) const
{
	if (!bCursor || !Job || !Job->Live() || !Job->Hit(OutAt)) return false;
	FVector Nozzle, Dir;
	if (!UDISprayFxSubsystem::NozzleOf(this, Nozzle, Dir)) return false;
	const bool bBlast = Job->Job().Act == DeadIronWorkshop::EAct::Blast;
	OutRadiusCm = float(DeadIronWorkshop::FinePaint::SpotRadius(FVector::Dist(Nozzle, OutAt), bBlast));
	return true;
}

FRotator UDIWorkshopHands::CursorTurn() const
{
	if (LocalPC()) return bCursor ? FRotator(CursorPitch, CursorYaw, 0.f) : FRotator::ZeroRotator;
	return WorkHolding() ? FRotator(CursorShown.Y, CursorShown.X, 0.f) : FRotator::ZeroRotator;
}

void UDIWorkshopHands::PoseGun(float W)
{
	namespace HP = DeadIronWorkshop::HoldPose;
	UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	if (!Kit) return;
	const float F = float(HP::GunFollow);
	const FQuat GunTurn = bCursor ? FRotator(CursorPitch * F, CursorYaw * F, 0.f).Quaternion() : FQuat::Identity;
	Kit->SetViewPose(GunTurn, FVector(HP::GunBack, HP::GunAside, -HP::GunDown) * W);
}

void UDIWorkshopHands::ShowHold(float Dt)
{
	ADILoosePart* L = Held;
	const APawn* P = Pawn();
	if (!WorkHolding() || !P)
	{
		// Not held up (the tool put away, put down, someone else's now): carried again as before.
		if (ADILoosePart* Was = PoseOn.Get())
			if (Was == L && L->Holder() == P) Was->SetHeldPose(ADILoosePart::CarryOffset(Was->Mass()), FQuat::Identity);
		PoseOn.Reset();
		HoldFor.Reset();
		if (GetOwnerRole() == ROLE_Authority) HoldDistRep = 0.f;
		return;
	}
	const bool bMine = P->IsLocallyControlled();
	FVector Mid, Size;
	L->MeshBox(Mid, Size);
	if (HoldFor.Get() != L)
	{
		// Just held up: its broadest face to you, as far off as its size wants (every machine works the same out).
		HoldFor = L;
		const DeadIronSim::Quat Q = DeadIronWorkshop::HoldPose::StartTurn(DeadIronSim::V3(Size.X, Size.Y, Size.Z));
		HoldQ = FQuat(Q.x, Q.y, Q.z, Q.w);
		HoldDist = float(DeadIronWorkshop::HoldPose::DistFor(DeadIronSim::V3(Size.X, Size.Y, Size.Z)));
		HoldYaw = float(P->GetActorRotation().Yaw);
		HoldSendWait = 0.f;
		if (GetOwnerRole() == ROLE_Authority && !bMine) HoldDistRep = 0.f;   // (until its holder says)
	}
	if (bMine)
	{
		// Its holder's machine: looking about aims over it; turned right away, it comes round with you.
		HoldYaw = float(DeadIronWorkshop::HoldPose::DragYaw(HoldYaw, P->GetControlRotation().Yaw));
		// How it is turned goes to the host a few times a second (and on to the others).
		HoldSendWait -= Dt;
		if (HoldSendWait <= 0.f)
		{
			HoldSendWait = 0.1f;
			if (GetOwnerRole() == ROLE_Authority)
			{
				HoldTurnRep = HoldQ.Rotator();
				HoldDistRep = HoldDist;
				HoldYawRep = HoldYaw;
				HoldCursorRep = FVector2D(CursorYaw, CursorPitch);
			}
			else ServerHoldPose(HoldQ.Rotator(), HoldDist, HoldYaw, FVector2D(CursorYaw, CursorPitch));
		}
	}
	else if (HoldDistRep > 0.f)
	{
		// Everyone else: as its holder has it, eased so it turns smoothly between words.
		const FQuat Want = HoldTurnRep.Quaternion();
		HoldQ = FQuat::Slerp(HoldQ, Want, FMath::Clamp(Dt * 14.f, 0.f, 1.f)).GetNormalized();
		HoldDist = FMath::FInterpTo(HoldDist, HoldDistRep, Dt, 14.f);
		HoldYaw = HoldYaw + FMath::FindDeltaAngleDegrees(HoldYaw, HoldYawRep) * FMath::Clamp(Dt * 14.f, 0.f, 1.f);
		CursorShown = FMath::Vector2DInterpTo(CursorShown, HoldCursorRep, Dt, 14.f);
	}
	// In the hold's own frame (its yaw, at the holder's feet), then as the holder's attachment has it.
	const DeadIronSim::V3 At = DeadIronWorkshop::HoldPose::OriginFor(DeadIronSim::V3(Mid.X, Mid.Y, Mid.Z), DeadIronSim::Quat(HoldQ.X, HoldQ.Y, HoldQ.Z, HoldQ.W),
		HoldDist, P->BaseEyeHeight);
	const FQuat Frame = FRotator(0.f, HoldYaw, 0.f).Quaternion();
	const FQuat PawnQ = P->GetActorQuat();
	const FVector RelAt = PawnQ.UnrotateVector(Frame.RotateVector(FVector(At.x, At.y, At.z)));
	const FQuat RelQ = (PawnQ.Inverse() * Frame * HoldQ).GetNormalized();
	L->SetHeldPose(RelAt, RelQ);
	PoseOn = L;
}

void UDIWorkshopHands::FrameHold(float Dt)
{
	namespace HP = DeadIronWorkshop::HoldPose;
	const APawn* P = Pawn();
	if (!P || !P->IsLocallyControlled()) return;
	UCameraComponent* Cam = GetOwner()->FindComponentByClass<UCameraComponent>();
	if (!Cam) return;
	const bool bIn = WorkHolding();
	if (!bIn && FrameW <= 0.f) return;
	// (The player's own field of view, from Settings, kept to go back to.)
	if (FrameW <= 0.f) FrameBaseFov = Cam->FieldOfView;
	FrameW = FMath::FInterpConstantTo(FrameW, bIn ? 1.f : 0.f, Dt, float(HP::FrameEase));
	const float S = FMath::SmoothStep(0.f, 1.f, FrameW);
	FPostProcessSettings& PP = Cam->PostProcessSettings;
	PoseGun(S);
	if (FrameW <= 0.f)
	{
		Cam->SetFieldOfView(FrameBaseFov);
		PP.bOverride_DepthOfFieldFocalDistance = false;
		PP.bOverride_DepthOfFieldFstop = false;
		Cam->PostProcessBlendWeight = 0.f;
		return;
	}
	Cam->SetFieldOfView(float(HP::FrameFov(FrameBaseFov, S)));
	PP.bOverride_DepthOfFieldFocalDistance = true;
	PP.DepthOfFieldFocalDistance = float(HP::FocusAt(HoldDist > 0.f ? HoldDist : HP::MinDist));
	PP.bOverride_DepthOfFieldFstop = true;
	PP.DepthOfFieldFstop = float(HP::FrameFstop);
	Cam->PostProcessBlendWeight = S;
}

void UDIWorkshopHands::ServerHoldPose_Implementation(FRotator InTurn, float InDist, float InYaw, FVector2D InCursor)
{
	if (!WorkHolding()) return;
	HoldTurnRep = InTurn;
	HoldCursorRep = FVector2D(FMath::Clamp(InCursor.X, -60.f, 60.f), FMath::Clamp(InCursor.Y, -60.f, 60.f));
	CursorShown = HoldCursorRep;
	HoldDistRep = FMath::Clamp(InDist, float(DeadIronWorkshop::HoldPose::MinDist), float(DeadIronWorkshop::HoldPose::MaxDist));
	HoldYawRep = FRotator::NormalizeAxis(InYaw);
}

// ---- host ----

bool UDIWorkshopHands::HostNearTo(const FVector& At) const
{
	const AActor* O = GetOwner();
	return O && FVector::DistSquared(O->GetActorLocation(), At) <= FMath::Square(HostNear);
}

bool UDIWorkshopHands::HostNearTruck(UDITeardownComponent* T, FName Part) const
{
	if (!T || !T->GetOwner()) return false;
	if (!Part.IsNone())
		if (const UStaticMeshComponent* M = T->MeshOf(Part)) return HostNearTo(M->Bounds.Origin) || HostNearTo(M->GetComponentLocation());
	// (Her middle: a long truck's ends are further.)
	const AActor* O = GetOwner();
	return O && FVector::Dist(O->GetActorLocation(), T->GetOwner()->GetActorLocation()) <= HostNear + 500.f;
}

void UDIWorkshopHands::HostSound(ESound S, const FVector& At) { MulticastSound(uint8(S), At); }

void UDIWorkshopHands::ServerSetTool_Implementation(EDIWorkTool T)
{
	if (T < EDIWorkTool::Count) InHand = T;
	if (InHand != EDIWorkTool::Jack && !(InHand == EDIWorkTool::Hands && PumpRate < 0.f)) PumpRate = 0.f;
}

void UDIWorkshopHands::ServerTakeOff_Implementation(UDITeardownComponent* T, FName Part)
{
	if (Held || Crane || !HostNearTruck(T, Part)) return;
	ADILoosePart* L = nullptr;
	const FString Why = T->HostTakeOff(Part, false, L);
	if (Why.IsEmpty()) UDITruckLoop::HostWorkedOn(T->Truck(), Pawn());   // (game loop L0: who restored it)
	if (!Why.IsEmpty() || !L)
	{
		ClientSay(Why);
		return;
	}
	L->HostHold(Pawn());
	Held = L;
	HostSound(ESound::Clink, L->GetActorLocation());
	// A plug out in your hand shows what's wrong with it: onto her job card (Docs/Diagnosis.md, stage D2).
	if (UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this))
	{
		const APawn* Me = Pawn();
		const FString Who = Me && Me->GetPlayerState() ? Me->GetPlayerState()->GetPlayerName() : FString(TEXT("someone"));
		D->HostPartOut(T->Truck(), L->Part().ToString(), L->FaultOf(TEXT("fouled")) > 0.5f, L->FaultOf(TEXT("burnt")) > 0.5f, Who);
		// (And an engine part's own faults, D3: the filter's element, a lead, an injector, the carburettor stripped.)
		TMap<FString, float> Faults;
		for (const TCHAR* F : {TEXT("clogged"), TEXT("split"), TEXT("blocked"), TEXT("stuck"), TEXT("worn"), TEXT("failed"), TEXT("gummed"),
				 TEXT("jet"), TEXT("float"), TEXT("cracked"), TEXT("bad"), TEXT("dribble")})
			Faults.Add(F, L->FaultOf(F));
		D->HostEnginePartOut(T->Truck(), L->Part().ToString(), Faults, Who);
	}
}

void UDIWorkshopHands::ServerPickUp_Implementation(ADILoosePart* L)
{
	if (Held || Crane || !L || L->Holder() || L->Hook() || !HostNearTo(L->GetActorLocation())) return;
	// (Riding in Mr Hughes's skip on his lorry: it's his now.)
	if (UDIScrapHands::OnLorry(L)) return;
	if (L->Mass() > DeadIronWorkshop::Tuning().HandMost)
	{
		ClientSay(TEXT("Too heavy to lift: a crane's job"));
		return;
	}
	L->HostHold(Pawn());
	Held = L;
}

void UDIWorkshopHands::ServerPutDown_Implementation(FVector_NetQuantize10 At, float Yaw)
{
	APawn* P = Pawn();
	if (!Held || !P) return;
	// (Within what the wheel can reach, and about the floor you stand on.)
	const FVector D = FVector(At) - P->GetActorLocation();
	if (!DeadIronGear::HostCanPutDown(D.X, D.Y, D.Z, 150.0))
	{
		ServerDrop_Implementation();
		return;
	}
	// Put down on a truck's load floor (the square in her bed, her boot: Gear/DILoadSpace): in with the cargo's
	// packing, nearest the square, and it rides with her.
	FDILoadSpace Space;
	if (FDILoadSpace::At(this, FVector(At), Space) && !Space.bRoof)
	{
		FString Why;
		UDICargoComponent* C = UDICargoComponent::Of(Space.Truck.Get());
		if (!C || !Space.CanReach(P, Why, 60.f))
		{
			ClientSay(Why.IsEmpty() ? FString(TEXT("That won't go in her")) : Why);
			return;
		}
		const FVector Near(At);
		Why = C->HostStow(P, &Near);
		if (!Why.IsEmpty()) ClientSay(Why);
		else HostSound(ESound::Drop, At);
		return;
	}
	ADILoosePart* L = Held;
	L->HostPutDown(FTransform(FRotator(0.0, Yaw, 0.0), At));
	HostSound(ESound::Drop, At);
	Held = nullptr;
}

FString UDIWorkshopHands::ScrapWords(ADILoosePart* L)
{
	UDIScrapHands* S = UDIScrapHands::Of(GetOwner());
	if (!S || !L) return FString();
	const FString W = S->ScrapLine(L, DI_PRESSED(AltWork));
	return W.IsEmpty() ? W : TEXT("   ") + W;
}

ADILoosePart* UDIWorkshopHands::HostHandOver()
{
	ADILoosePart* L = Held;
	Held = nullptr;
	return L;
}

void UDIWorkshopHands::ServerDrop_Implementation()
{
	if (!Held) return;
	Held->HostDrop();
	HostSound(ESound::Drop, Held->GetActorLocation());
	Held = nullptr;
}

void UDIWorkshopHands::ServerFit_Implementation(UDITeardownComponent* T, FName Into)
{
	if (!Held || !T) return;
	// (A plug: the hole it was offered to, if that is one for it and empty; else its own place.)
	if (Into.IsNone() || T->FitPlace(Held->Kind(), Held->Part(), nullptr).IsNone()) Into = Held->Part();
	if (!HostNearTo(T->PlaceTransform(Into).GetLocation())) return;
	const FVector At = Held->GetActorLocation();
	ADILoosePart* L = Held;
	const FString Why = T->HostFit(L, Into);
	if (Why.IsEmpty()) UDITruckLoop::HostWorkedOn(T->Truck(), Pawn());   // (game loop L0: who restored it)
	if (!Why.IsEmpty())
	{
		ClientSay(Why);
		return;
	}
	Held = nullptr;
	HostSound(ESound::Clink, At);
	ClientSay(TEXT("On, loose: its bolts to go in"));
}

void UDIWorkshopHands::ServerSetOpen_Implementation(UDITeardownComponent* T, FName Part, bool bOpen)
{
	if (!HostNearTruck(T, Part)) return;
	ClientSay(T->HostSetOpen(Part, bOpen));
}

void UDIWorkshopHands::ServerSetCabUp_Implementation(UDITeardownComponent* T, bool bUp)
{
	if (!HostNearTruck(T, NAME_None)) return;
	ClientSay(T->HostSetCabUp(bUp));
}

void UDIWorkshopHands::ServerTurnBolt_Implementation(UDITeardownComponent* T, FName Part, int32 Bolt, bool bOut, float Nm)
{
	if (!HostNearTruck(T, Part)) return;
	const DeadIronWorkshop::ETool Have = FixingTool(InHand);
	const bool bTorque = !bOut && Have == DeadIronWorkshop::ETool::Spanner && Nm >= 0.f;
	const FString Why = T->HostTurnBolt(Part, Bolt, bOut, Have, bTorque ? double(FMath::Clamp(Nm, 0.f, float(DeadIronWorkshop::TorqueWrench::Most))) : -1.0);
	if (!Why.IsEmpty())
	{
		ClientSay(Why);
		return;
	}
	const UStaticMeshComponent* M = T->MeshOf(Part);
	const FVector At = M ? M->Bounds.Origin : GetOwner()->GetActorLocation();
	HostSound(InHand == EDIWorkTool::Impact ? ESound::Impact : ESound::Ratchet, At);
	// (A rusted-in fixing cracks free under the spanner first: the soundscape.)
	if (bOut && T->HostCrackedFree(Part, Bolt)) HostSound(ESound::Crack, At);
	if (bTorque)
	{
		if (InHand != EDIWorkTool::Impact) HostSound(ESound::Beep, GetOwner()->GetActorLocation());
		const double Spec = T->SpecTorque(Part);
		if (InHand == EDIWorkTool::Impact)
			ClientSay(FString::Printf(TEXT("Run in to about %.0f Nm: pull it up to %.0f with the torque wrench"), Nm, Spec));
		else if ((T->SlackOf(Part) >> Bolt) & 1)
			ClientSay(FString::Printf(TEXT("Done up to %.0f Nm: it wants %.0f, so it's slack. Set the wrench higher and pull it up again"), Nm, Spec));
	}
}

void UDIWorkshopHands::ServerTighten_Implementation(UDITeardownComponent* T, FName Part, int32 Bolt, float Nm)
{
	if (!HostNearTruck(T, Part) || InHand != EDIWorkTool::Spanner) return;
	const FString Why = T->HostTighten(Part, Bolt, double(FMath::Clamp(Nm, 0.f, float(DeadIronWorkshop::TorqueWrench::Most))));
	if (!Why.IsEmpty())
	{
		ClientSay(Why);
		return;
	}
	HostSound(ESound::Beep, GetOwner()->GetActorLocation());
	const double Spec = T->SpecTorque(Part);
	ClientSay((T->SlackOf(Part) >> Bolt) & 1
		? FString::Printf(TEXT("Still slack at %.0f Nm: it wants %.0f"), Nm, Spec)
		: FString::Printf(TEXT("Pulled up to %.0f Nm: done (it wants %.0f)"), Nm, Spec));
}

void UDIWorkshopHands::ServerJack_Implementation(UDITeardownComponent* T, int32 Wheel, bool bOn)
{
	// (Let down and taken away with empty hands too; only the jack in hand sets one.)
	if (!HostNearTruck(T, NAME_None) || !(InHand == EDIWorkTool::Jack || (!bOn && InHand == EDIWorkTool::Hands && !Held))) return;
	ClientSay(T->HostJack(Wheel, bOn));
}

void UDIWorkshopHands::ServerPump_Implementation(UDITeardownComponent* T, int32 Wheel, float Rate)
{
	PumpOn = T;
	PumpWheel = Wheel;
	PumpRate = InHand == EDIWorkTool::Jack ? FMath::Clamp(Rate, -1.f, 1.f) : InHand == EDIWorkTool::Hands && !Held ? FMath::Clamp(Rate, -1.f, 0.f) : 0.f;
	PumpClock = 0.f;
}

void UDIWorkshopHands::ServerFill_Implementation(UDITeardownComponent* T, FName Part, ADILoosePart* L, float HeldFor)
{
	if (InHand != EDIWorkTool::Filler) return;
	const double Dt = FMath::Clamp(double(HeldFor), 0.0, 0.5);
	DeadIronWorkshop::PartFinish Was;
	DeadIronWorkshop::PartFinish* F = nullptr;
	DeadIronWorkshop::PartFinish LooseF;
	if (L)
	{
		if (!HostNearTo(L->GetActorLocation())) return;
		LooseF = L->Finish().ToSim();
		F = &LooseF;
		Part = L->Part();
	}
	else if (T && HostNearTruck(T, Part))
		F = T->HostFinishFor(Part);
	if (!F || !DeadIronCondition::FillCheck(Std(Part), *F).empty()) return;
	const DeadIronCondition::EFillStage Before = DeadIronCondition::FillStage(*F);
	DeadIronCondition::StepFiller(*F, Dt);
	const DeadIronCondition::EFillStage After = DeadIronCondition::FillStage(*F);
	if (L) L->HostSetFinish(FDIPartFinish::FromSim(Part, *F));
	else T->HostFinishChanged();
	const FString What = DIPartShapes::Label(L ? L->Kind() : T->Kind(), Part);
	if (Before != After)
		ClientSay(After == DeadIronCondition::EFillStage::Sand ? FString::Printf(TEXT("The %s's holes are filled. Keep going: sand it smooth."), *What)
															   : FString::Printf(TEXT("The %s is filled and sanded smooth. Prime it with the rest of the panel."), *What));
}

void UDIWorkshopHands::ServerPush_Implementation(ADIEngineCrane* C)
{
	if (!C || Crane || Held || C->Pusher() || !HostNearTo(C->GetActorLocation())) return;
	C->HostPush(Pawn());
	Crane = C;
}

void UDIWorkshopHands::ServerLetGo_Implementation()
{
	if (!Crane) return;
	Crane->HostLetGo();
	Crane = nullptr;
}

void UDIWorkshopHands::ServerCraneControls_Implementation(bool bPump, bool bRelease)
{
	if (Crane && Crane->Pusher() == Pawn()) Crane->HostControls(bPump, bRelease);
}

void UDIWorkshopHands::ServerHook_Implementation(UDITeardownComponent* T, FName Part, ADILoosePart* L)
{
	ADIEngineCrane* C = Crane;
	if (!C || C->Load()) return;
	const FVector Hook = C->HookPoint()->GetComponentLocation();
	if (T && !Part.IsNone())
	{
		const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(T->Kind(), Part);
		const UStaticMeshComponent* M = T->MeshOf(Part);
		FVector Eye;
		if (!P || !M || !EyeOf(T->Kind(), Part, M->GetComponentTransform(), Eye) || FVector::Dist(Eye, Hook) > ADIEngineCrane::HookReach * 1.2f) return;
		ADILoosePart* Out = nullptr;
		const FString Why = T->HostTakeOff(Part, true, Out);
		if (Why.IsEmpty()) UDITruckLoop::HostWorkedOn(T->Truck(), Pawn());   // (game loop L0: who restored it)
		if (!Why.IsEmpty() || !Out)
		{
			ClientSay(Why);
			return;
		}
		Out->HostHook(C, C->HookPoint(), DIPartShapes::ToMesh(T->Kind(), P->Eye));
		C->HostSetLoad(Out);
		HostSound(ESound::Hook, Hook);
		return;
	}
	if (L && !L->Holder() && !L->Hook())
	{
		const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(L->Kind(), L->Part());
		FVector Eye;
		if (!P || !EyeOf(L->Kind(), L->Part(), L->GetActorTransform(), Eye) || FVector::Dist(Eye, Hook) > ADIEngineCrane::HookReach * 1.2f) return;
		L->HostHook(C, C->HookPoint(), DIPartShapes::ToMesh(L->Kind(), P->Eye));
		C->HostSetLoad(L);
		HostSound(ESound::Hook, Hook);
	}
}

void UDIWorkshopHands::ServerUnhook_Implementation(UDITeardownComponent* FitInto)
{
	ADIEngineCrane* C = Crane;
	ADILoosePart* L = C ? C->Load() : nullptr;
	if (!L) return;
	const FVector Hook = C->HookPoint()->GetComponentLocation();
	FVector Eye;
	if (FitInto && EyeOf(L->Kind(), L->Part(), FitInto->PlaceTransform(L->Part()), Eye) && FVector::Dist(Eye, Hook) <= ADIEngineCrane::HookReach * 1.8f)
	{
		const FString Why = FitInto->HostFit(L);
		if (Why.IsEmpty()) UDITruckLoop::HostWorkedOn(FitInto->Truck(), Pawn());   // (game loop L0: who restored it)
		if (Why.IsEmpty())
		{
			C->HostSetLoad(nullptr);
			HostSound(ESound::Clink, Hook);
			ClientSay(TEXT("In her, loose: its bolts to go in"));
		}
		else ClientSay(Why);
		return;
	}
	L->HostDrop();
	C->HostSetLoad(nullptr);
	HostSound(ESound::Drop, Hook);
}

void UDIWorkshopHands::ServerApplyJob_Implementation(UDITeardownComponent* T, FName Part, ADILoosePart* L, uint8 Act, int32 InColour, FName InFinish, float Quality, float Runs)
{
	if (Act > uint8(DeadIronWorkshop::EAct::Coat)) return;
	DeadIronWorkshop::Job J;
	J.Act = DeadIronWorkshop::EAct(Act);
	J.Colour = FMath::Clamp(InColour, 0, DeadIronWorkshop::Palette::Count - 1);
	J.Finish = InFinish.IsNone() ? std::string() : Std(InFinish);
	J.Quality = FMath::Clamp(Quality, 0.f, 1.f);
	J.Runs = FMath::Clamp(Runs, 0.f, 1.f);
	FString Text;
	if (L)
	{
		if (!HostNearTo(L->GetActorLocation())) return;
		HostFinishJob(nullptr, NAME_None, L, J, Text);
	}
	else if (T && HostNearTruck(T, Part))
		HostFinishJob(T, Part, nullptr, J, Text);
	ClientSay(Text);
}

bool UDIWorkshopHands::HostFinishJob(UDITeardownComponent* T, FName Part, ADILoosePart* L, DeadIronWorkshop::Job& J, FString& OutText)
{
	OutText.Reset();
	FDIWorkMaps* Maps = L ? &L->HostWorkMaps() : (T ? &T->HostWorkMaps() : nullptr);
	const FName Key = L ? L->Part() : Part;
	if (!Maps) return false;
	// (Already given: the map filled up, then "that'll do" came, or the other way round.)
	if (J.Act != DeadIronWorkshop::EAct::Coat && Maps->HostIsDone(Key, J)) return true;
	const UObject* Ctx = L ? static_cast<const UObject*>(L) : static_cast<const UObject*>(T);
	// A blast, primer or paint that reached its mark (90 %) counts as all of it: its score as if whole, and
	// the rest of the part shown done too (its map filled), so nothing is left in patches. The part said
	// "that'll do" short of it is finished as a whole all the same, so its map fills too: the look never
	// shows less than the part says it has.
	const double ShareNow = Maps->Share(Key, J.Act);
	J.Quality = (float)DeadIronWorkshop::AutoDoneQuality(J.Act, ShareNow, J.Quality);
	// (The map first: once the part's finish says it's done, more of the same is refused as "It's already
	// gloss red", and 0.9.0 left the door's frame white that way.)
	if (J.Act != DeadIronWorkshop::EAct::Coat)
		if (const DeadIronWorkshop::WorkMap* M = Maps->Find(Key))
		{
			TArray<uint16> AllIdx;
			TArray<uint8> AllAmt;
			for (int32 I = 0; I < (int32)M->Points.size() && I < 65535; ++I)
			{
				AllIdx.Add(uint16(I));
				AllAmt.Add(255);
			}
			FString Why;
			const bool bLaid = L ? L->HostWork(J, AllIdx, AllAmt, Why) : T->HostWork(Part, J, AllIdx, AllAmt, Why);
			if (!bLaid)
			{
				OutText = Why;
				return false;
			}
		}
	const bool bDone = L ? L->HostApplyJob(J, OutText) : T->HostApplyJob(Part, J, OutText);
	if (bDone) Maps->HostSetDone(Key, J);
	// What it used comes off the shed's shelf of supplies (Shop/DIShopSubsystem, Docs/Shop.md).
	if (bDone)
	{
		const FString Used = UDIShopSubsystem::HostTakeSupply(Ctx, L ? L->MeshComponent() : T->MeshOf(Part), J);
		if (!Used.IsEmpty()) OutText += TEXT(" ") + Used;
	}
	return bDone;
}

void UDIWorkshopHands::ServerWork_Implementation(UDITeardownComponent* T, FName Part, ADILoosePart* L, uint8 Act, int32 InColour, FName InFinish, float Quality,
	float Runs, const TArray<uint16>& Idx, const TArray<uint8>& Amt)
{
	if (Act >= uint8(DeadIronWorkshop::EAct::Coat) || Idx.Num() != Amt.Num() || Idx.Num() > 1024) return;
	DeadIronWorkshop::Job J;
	J.Act = DeadIronWorkshop::EAct(Act);
	J.Colour = FMath::Clamp(InColour, 0, DeadIronWorkshop::Palette::Count - 1);
	J.Finish = InFinish.IsNone() ? std::string() : Std(InFinish);
	J.Quality = FMath::Clamp(Quality, 0.001f, 1.f);
	J.Runs = FMath::Clamp(Runs, 0.f, 1.f);
	FString Text;
	double Share = 0;
	if (L)
	{
		if (!HostNearTo(L->GetActorLocation()) || !L->HostWork(J, Idx, Amt, Text)) return;
		Share = L->WorkShare(J.Act);
	}
	else if (T && HostNearTruck(T, Part))
	{
		if (!T->HostWork(Part, J, Idx, Amt, Text)) return;
		Share = T->WorkShare(Part, J.Act);
	}
	else return;
	// Nine tenths of it done (blasting: eight tenths), by anyone over any number of goes: the part is
	// finished as a whole.
	if (Share >= FDIWorkMaps::FinishShare(J.Act) && HostFinishJob(L ? nullptr : T, Part, L, J, Text) && !Text.IsEmpty()) ClientSay(Text);
}

void UDIWorkshopHands::ServerSetJetColour_Implementation(FColor C) { JetColour = C; }

void UDIWorkshopHands::ServerSetJetOn_Implementation(AActor* On, FName Part)
{
	JetOn = On;
	JetPart = Part;
}

UStaticMeshComponent* UDIWorkshopHands::JetMeshNow() const
{
	if (!JetOn) return nullptr;
	if (const ADILoosePart* L = Cast<ADILoosePart>(JetOn)) return L->MeshComponent();
	if (const UDITeardownComponent* T = JetOn->FindComponentByClass<UDITeardownComponent>()) return JetPart.IsNone() ? nullptr : T->MeshOf(JetPart);
	return nullptr;
}

bool UDIWorkshopHands::LocalAim(FVector& OutEye, FVector& OutDir) const
{
	if (!LocalPC()) return false;
	OutEye = Aim.Eye;
	OutDir = Aim.Dir;
	return true;
}

void UDIWorkshopHands::ServerSetFiring_Implementation(uint8 F)
{
	Firing = FMath::Min<uint8>(F, 3);
	OnRep_Firing();
}

// ---- sounds ----

USoundBase* UDIWorkshopHands::SoundOf(const TCHAR* Name)
{
	// /Game/Workshop/Sounds (Tools/ue_build_workshop.py): Dead Iron's tool sounds and Torque Shed's spray and blast.
	static TMap<FString, TWeakObjectPtr<USoundBase>> Cache;
	if (const TWeakObjectPtr<USoundBase>* Found = Cache.Find(Name)) return Found->Get();
	const FString Path = FString::Printf(TEXT("/Game/Workshop/Sounds/%s.%s"), Name, Name);
	USoundBase* S = Cast<USoundBase>(StaticLoadObject(USoundBase::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	if (S) S->AddToRoot();
	Cache.Add(Name, S);
	return S;
}

void UDIWorkshopHands::MulticastSound_Implementation(uint8 Which, FVector_NetQuantize At)
{
	// The soundscape's recordings first (Game/DISoundBank); Dead Iron's and the earlier ones where those aren't there.
	{
		const TCHAR* New = nullptr;
		switch (ESound(Which))
		{
		case ESound::Ratchet: New = TEXT("ratchet"); break;
		case ESound::Clink: New = TEXT("clink"); break;
		case ESound::Drop: New = TEXT("drop"); break;
		case ESound::Pump: New = TEXT("jack_stroke"); break;   // the crane's hydraulic pump
		case ESound::Hook: New = TEXT("hook"); break;
		case ESound::JackStroke: New = TEXT("jack_stroke"); break;
		case ESound::JackCreak: New = TEXT("jack_creak"); break;
		case ESound::JackLower: New = TEXT("jack_lower"); break;
		default: break;
		}
		if (New && DISoundBank::Play(this, New, At)) return;
	}
	FString Name;
	switch (ESound(Which))
	{
	case ESound::Ratchet: Name = FString::Printf(TEXT("ratchet_A_%02d"), FMath::RandRange(0, 9)); break;
	case ESound::Clink: Name = FString::Printf(TEXT("clink_A_%02d"), FMath::RandRange(0, 7)); break;
	// A metal drop on the floor (the person, 0.5.2: "change put down noise to metal drop sound";
	// Tools/workshop/make_drop_sounds.py). Dead Iron's bolt drop if they aren't imported.
	case ESound::Drop: Name = FString::Printf(TEXT("metal_drop_%d"), FMath::RandRange(0, 3)); if (!SoundOf(*Name)) Name = TEXT("drop_C"); break;
	case ESound::Pump: Name = FString::Printf(TEXT("pump_C_%02d"), FMath::RandRange(0, 9)); break;
	case ESound::Hook: Name = FString::Printf(TEXT("hit_D_%02d"), FMath::RandRange(0, 4)); break;
	case ESound::BlastOn: Name = TEXT("blast_on_0"); break;
	case ESound::BlastOff: Name = TEXT("blast_off_0"); break;
	case ESound::JackStroke: Name = FString::Printf(TEXT("jack_stroke_%d"), FMath::RandRange(0, 3)); break;
	case ESound::JackCreak: Name = FString::Printf(TEXT("jack_creak_%d"), FMath::RandRange(0, 1)); break;
	case ESound::JackLower: Name = TEXT("jack_lower_0"); break;
	case ESound::Crack: Name = FString::Printf(TEXT("bolt_crack_%d"), FMath::RandRange(0, 1)); break;
	case ESound::Impact: Name = FString::Printf(TEXT("impact_burst_%d"), FMath::RandRange(0, 1)); break;
	case ESound::Beep:
		// (The wrench's owner heard it the moment it reached the target: UseBolts.)
		if (const APawn* P = Pawn(); P && P->IsLocallyControlled()) return;
		Name = TEXT("torque_beep_0");
		break;
	}
	// (Made before the jack had its own: the hand primer's pump, as 0.2.0 had it.)
	if (ESound(Which) == ESound::JackStroke && !SoundOf(*Name)) Name = FString::Printf(TEXT("pump_C_%02d"), FMath::RandRange(0, 9));
	// (The jack's and the blaster's carry further than a hand's clink or a part put down.)
	const ESound K = ESound(Which);
	const bool bTool = K == ESound::JackStroke || K == ESound::JackCreak || K == ESound::JackLower || K == ESound::BlastOn || K == ESound::BlastOff || K == ESound::Impact;
	if (USoundBase* S = SoundOf(*Name)) DISoundReach::PlayAt(this, S, At, bTool ? DeadIronSim::EReach::Tool : DeadIronSim::EReach::Hand);
}

void UDIWorkshopHands::OnRep_Firing()
{
	if (!Loop) return;
	USoundBase* Want = Firing == 2 ? SoundOf(TEXT("blast_0")) : (Firing == 1 || Firing == 3 ? SoundOf(TEXT("spray_gun_0")) : nullptr);
	if (!Want)
	{
		if (Loop->IsPlaying())
		{
			if (Loop->Sound == SoundOf(TEXT("blast_0")))
				if (USoundBase* Off = SoundOf(TEXT("blast_off_0"))) DISoundReach::PlayAt(this, Off, GetOwner()->GetActorLocation(), DeadIronSim::EReach::Tool);
			Loop->FadeOut(0.12f, 0.f);
		}
		return;
	}
	if (Loop->Sound != Want || !Loop->IsPlaying())
	{
		if (Firing == 2)
			if (USoundBase* On = SoundOf(TEXT("blast_on_0"))) DISoundReach::PlayAt(this, On, GetOwner()->GetActorLocation(), DeadIronSim::EReach::Tool);
		Loop->SetSound(Want);
		Loop->FadeIn(0.08f);
	}
}

void UDIWorkshopHands::SetHammer(bool bOn)
{
	if (bHammer == bOn) return;
	bHammer = bOn;
	OnRep_Hammer();
	if (GetOwnerRole() != ROLE_Authority) ServerSetHammer(bOn);
}

void UDIWorkshopHands::ServerSetHammer_Implementation(bool bOn)
{
	bHammer = bOn && InHand == EDIWorkTool::Impact;
	OnRep_Hammer();
}

void UDIWorkshopHands::OnRep_Hammer()
{
	if (!HammerLoop) return;
	if (bHammer)
	{
		if (HammerLoop->IsPlaying() && HammerLoop->GetPlayState() != EAudioComponentPlayState::FadingOut) return;
		USoundBase* Run = SoundOf(TEXT("impact_run_0"));
		if (!Run)
		{
			static bool bSaid = false;
			if (!bSaid) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] workshop: no impact wrench sound (impact_run_0: Tools/ue_build_workshop.py)")); }
			bSaid = true;
			return;
		}
		HammerLoop->SetSound(Run);
		HammerLoop->FadeIn(0.05f);
		return;
	}
	if (HammerLoop->IsPlaying()) HammerLoop->FadeOut(0.15f, 0.f);
}

float UDIWorkshopHands::ImpactAir(FString& Why) const
{
	const ADIAirCompressor* C = ADIAirCompressor::Find(this);
	if (!C || !C->Prop())
	{
		Why = TEXT("No air: the impact wrench runs off the shed's compressor");
		return 0.f;
	}
	if (C->Hose() != EDIAirHose::Tool || C->HoseHolder() != Pawn())
	{
		Why = C->Hose() == EDIAirHose::Tool ? TEXT("No air: the hose is on someone else's impact wrench")
											: FString::Printf(TEXT("No air: bring it within %.0f m of the hose reel over the compressor"), ADIAirCompressor::HoseReachCm / 100.0);
		return 0.f;
	}
	if (!C->HasAir())
	{
		Why = !C->HasPower() ? TEXT("No air: plug the compressor in and switch it on")
			: (!C->IsOn() ? TEXT("No air: switch the compressor on at its red switch")
						  : FString::Printf(TEXT("Waiting for air: the compressor is at %.1f bar"), C->Bar()));
		return 0.f;
	}
	return FMath::Max(1.f, UDIUpgradeSubsystem::Boost(this, TEXT("boltOut"), GetOwner()->GetActorLocation()));
}

// ---- the bolt being turned, as everyone sees it ----

void UDIWorkshopHands::ServerSetTurn_Implementation(const FDIBoltTurn& T)
{
	// (Only a bolt near them: what the others draw turning.)
	Turn = T.IsOn() && !HostNearTruck(T.Truck, T.Part) ? FDIBoltTurn() : T;
}

void UDIWorkshopHands::ShowTurn(float Dt)
{
	// What to draw: the owner's own from its keys (it tells the host when it starts or stops, who tells the
	// others), the others' from Turn. Done: how far through, or below 0 to count it here.
	FDIBoltTurn Want;
	float Done = -1.f;
	if (LocalPC())
	{
		UDITeardownComponent* T = BoltOn.Get();
		const bool bBoltTool = OnFixings(InHand);
		if (T && bBoltTool && BoltI >= 0 && BoltI < 128 && (BoltHeld > 0.f || TightenHeld > 0.f))
		{
			Want.Truck = T;
			Want.Part = BoltPart;
			Want.Bolt = int8(BoltI);
			Want.Way = TightenHeld > 0.f ? EDIBoltTurnWay::PullUp : (bBoltOut ? EDIBoltTurnWay::Out : EDIBoltTurnWay::In);
			const float Need = T->BoltTime();
			Done = TightenHeld > 0.f ? TightenHeld / TightenTime : (Need > 0.f ? BoltHeld / Need : 0.f);
			LingerFor = 0.f;
		}
		else if (LingerFor > 0.f && TurnLinger.IsOn())
		{
			// Just finished: held at the end of its turn until the host has it out (or home).
			LingerFor -= Dt;
			const UDITeardownComponent* LT = TurnLinger.Truck;
			const bool bOutNow = LT && ((LT->BoltsOut(TurnLinger.Part) >> TurnLinger.Bolt) & 1);
			const bool bThere = TurnLinger.Way == EDIBoltTurnWay::Out ? bOutNow : !bOutNow;
			if (!bThere && LingerFor > 0.f)
			{
				Want = TurnLinger;
				Done = 1.f;
			}
			else LingerFor = 0.f;
		}
		if (!Want.Same(TurnSent))
		{
			TurnSent = Want;
			ServerSetTurn(Want);
		}
	}
	else Want = Turn;
	if (!Want.Same(TurnShown))
	{
		if (UDITeardownComponent* Old = TurnShown.Truck; IsValid(Old)) Old->SetTurning(TurnShown.Part, TurnShown.Bolt, false);
		TurnShown = Want;
		TurnFor = 0.f;
		TurnDone = 0.f;
		if (UDITeardownComponent* New = TurnShown.Truck)
			if (TurnShown.IsOn()) New->SetTurning(TurnShown.Part, TurnShown.Bolt, true);
	}
	UDITeardownComponent* T = TurnShown.Truck;
	FTransform Seat;
	uint8 HeadModel = 0, LooseModel = 0;
	UStaticMesh* M = nullptr;
	if (TurnShown.IsOn() && T && T->BoltSeat(TurnShown.Part, TurnShown.Bolt, Seat, HeadModel, LooseModel))
		M = DIBoltLook::Model(DIBoltLook::EModel(HeadModel));
	if (!M)
	{
		if (TurnHead) TurnHead->SetVisibility(false);
		return;
	}
	TurnFor += Dt;
	// (Seen from elsewhere: counted at her bolt time, short of the end until the host says it's done.)
	TurnDone = Done >= 0.f ? FMath::Clamp(Done, 0.f, 1.f) : FMath::Min(0.97f, TurnDone + Dt / FMath::Max(0.2f, T->BoltTime()));
	if (!TurnHead)
	{
		TurnHead = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("TurningBolt"));
		TurnHead->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TurnHead->SetCanEverAffectNavigation(false);
		TurnHead->SetupAttachment(GetOwner()->GetRootComponent());
		TurnHead->SetUsingAbsoluteLocation(true);
		TurnHead->SetUsingAbsoluteRotation(true);
		TurnHead->SetUsingAbsoluteScale(true);
		TurnHead->RegisterComponent();
	}
	if (TurnHead->GetStaticMesh() != M) TurnHead->SetStaticMesh(M);
	const bool bScrew = HeadModel == uint8(DIBoltLook::EModel::ScrewHead);
	const FVector Out = Seat.GetRotation().RotateVector(FVector::UpVector);
	// Out of its hole as it is undone, back in as it is done up; turning with the tool's pulls (Dead Iron's
	// bolting.ts: the bolt turns on the pull, not on the swing back), the undone way out, the other way in.
	const EDIBoltTurnWay Way = TurnShown.Way;
	const float Lift = DIBoltLook::LiftOf(bScrew) * (Way == EDIBoltTurnWay::Out ? TurnDone : (Way == EDIBoltTurnWay::In ? 1.f - TurnDone : 0.f));
	// (Right-hand threads, seen at the head: anticlockwise out, clockwise in. Sim/Workshop/Threads.h.)
	float Spin = float(DeadIronWorkshop::TurnAngleUE(Way == EDIBoltTurnWay::Out ? DeadIronWorkshop::EThreadWay::Undo : DeadIronWorkshop::EThreadWay::DoUp,
		DIBoltLook::SpinAfter(TurnFor, bScrew)));
	if (Way == EDIBoltTurnWay::PullUp) Spin *= 0.2f;   // (slack: it only bites the last little way)
	const FQuat Q = FQuat(Out, Spin) * Seat.GetRotation() * FQuat::FindBetweenNormals(DIBoltLook::UpOf(M), FVector::UpVector);
	TurnHead->SetWorldTransform(FTransform(Q, Seat.GetLocation() + Out * Lift, Seat.GetScale3D()));
	TurnOut = Out;
	TurnHead->SetVisibility(true);
}

// ---- the glow ----

void UDIWorkshopHands::WantGlow(EGlow What, UStaticMesh* Mesh, const FTransform& At)
{
	// (The fit spot outranks the part you are on.)
	if (GlowWant == EGlow::FitSpot && What != EGlow::FitSpot) return;
	GlowWant = What;
	GlowWantMesh = Mesh;
	GlowWantAt = At;
}

void UDIWorkshopHands::ApplyGlow()
{
	GlowNow = GlowWant;
	UStaticMesh* M = GlowWantMesh.Get();
	static TWeakObjectPtr<UMaterialInterface> Base;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		// Tools/ue_build_workshop.py fit_glow_material.
		Base = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/Workshop/Materials/M_FitGlow.M_FitGlow"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	if (GlowWant == EGlow::None || !M || !Base.IsValid() || !GetOwner())
	{
		if (Glow) Glow->SetVisibility(false);
		return;
	}
	if (!Glow)
	{
		Glow = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("WorkshopGlow"));
		Glow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Glow->SetCanEverAffectNavigation(false);
		Glow->SetCastShadow(false);
		Glow->SetupAttachment(GetOwner()->GetRootComponent());
		Glow->SetUsingAbsoluteLocation(true);
		Glow->SetUsingAbsoluteRotation(true);
		Glow->SetUsingAbsoluteScale(true);
		Glow->RegisterComponent();
		GlowMid = UMaterialInstanceDynamic::Create(Base.Get(), this);
	}
	if (Glow->GetStaticMesh() != M)
	{
		Glow->SetStaticMesh(M);
		for (int32 I = 0; I < FMath::Max(1, Glow->GetNumMaterials()); ++I) Glow->SetMaterial(I, GlowMid);
	}
	if (GlowMid)
	{
		// Green and beating where a carried part goes on; a steady gold over the part you are on.
		const bool bFit = GlowWant == EGlow::FitSpot;
		GlowMid->SetVectorParameterValue(TEXT("Colour"), bFit ? FLinearColor(0.3f, 1.f, 0.45f) : FLinearColor(0.95f, 0.83f, 0.42f));
		GlowMid->SetScalarParameterValue(TEXT("Opacity"), bFit ? 0.4f : 0.2f);
		GlowMid->SetScalarParameterValue(TEXT("Pulse"), bFit ? 1.f : 0.f);
	}
	Glow->SetWorldTransform(GlowWantAt);
	Glow->SetVisibility(true);
}

bool UDIWorkshopHands::FitSpotShown() const { return GlowNow == EGlow::FitSpot && Glow && Glow->IsVisible(); }

bool UDIWorkshopHands::PartGlowShown() const { return GlowNow == EGlow::OnPart && Glow && Glow->IsVisible(); }
