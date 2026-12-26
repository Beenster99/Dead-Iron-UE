#include "Fix/DIFixHands.h"
#include "Bike/DIBike.h"
#include "Recovery/DILiftBagHands.h"
#include "Components/AudioComponent.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DISoundReach.h"
#include "Sound/SoundWave.h"
#include "UI/Front/DIStyle.h"

#include "Sim/Bench/Tyres.h"
#include "Sim/Fix/Dipstick.h"
#include "Game/DIKeys.h"
// [front end] Keys from Settings > Controller > Key bindings (Game/DIKeys.h), either slot.
// (Each key slot, or the action's controller button by Dead Iron's LB rules: Game/DIKeys, Docs/Controller.md.)
#define DI_PRESSED(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Pressed(InKey); }) || FDIKeys::PadJust(LocalPC(), EDIKey::A))
#define DI_DOWN(A) (FDIKeys::Any(EDIKey::A, [this](const FKey& InKey) { return Down(InKey); }) || FDIKeys::PadDown(LocalPC(), EDIKey::A))


#include "Upgrades/DIUpgradeSubsystem.h"
#include "DeadIron.h"
#include "Lights/DILightProfiles.h"

#include "CanvasItem.h"
#include "Misc/ScopeExit.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "GameFramework/PlayerState.h"
#include "Fix/DIFillerCap.h"
#include "Fix/DIBatteryLocker.h"
#include "Fix/DIFillerLook.h"
#include "Kit/DILcdScreen.h"
#include "Engine/StaticMesh.h"
#include "Sim/Fix/Locker.h"
#include "Sim/Fix/Charger.h"
#include "Fix/DIFixComponent.h"
#include "EngineUtils.h"
#include "Fix/DIFixSubsystem.h"
#include "Fix/DIFixTest.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIFluidCan.h"
#include "Kit/DIDrainTub.h"
#include "Sim/Fix/Drain.h"
#include "Kit/DIKitItem.h"
#include "TruckSound/DITruckSound.h"
#include "UI/DIPrompts.h"
#include "Net/UnrealNetwork.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DIWorkshopHands.h"

namespace DIFixHandsDetail
{
const FName FixClaim(TEXT("fix"));
// How near the look must pass a place to be at it (cm), and how much more for each metre away.
float RadiusOf(EDIServicePoint P)
{
	switch (P)
	{
	case EDIServicePoint::Locker: return 26.f;
	case EDIServicePoint::Terminals: return 18.f;
	case EDIServicePoint::Starter: return 14.f;
	case EDIServicePoint::Injectors: return 10.f;
	case EDIServicePoint::DrainTap: return 8.f;
	case EDIServicePoint::RadTap: return 9.f;
	case EDIServicePoint::GearPlug:
	case EDIServicePoint::BleedNipple: return 9.f;
	case EDIServicePoint::AxlePlug: return 10.f;
	case EDIServicePoint::BrakeCap: return 8.f;
	case EDIServicePoint::FuelCap: return 12.f;
	case EDIServicePoint::Primer:
	case EDIServicePoint::StopLever: return 9.f;
	case EDIServicePoint::BleedScrew:
	case EDIServicePoint::Dipstick: return 7.f;
	default: return UDIFixComponent::WheelOf(P) >= 0 ? 16.f : 10.f;
	}
}

const TCHAR* NameOf(EDIServicePoint P)
{
	switch (P)
	{
	case EDIServicePoint::Locker: return TEXT("battery locker");
	case EDIServicePoint::Terminals: return TEXT("battery terminals");
	case EDIServicePoint::FuelCap: return TEXT("tank's filler");
	case EDIServicePoint::RadCap: return TEXT("radiator's cap");
	case EDIServicePoint::OilCap: return TEXT("oil filler");
	case EDIServicePoint::Dipstick: return TEXT("dipstick");
	case EDIServicePoint::BleedScrew: return TEXT("bleed screw on the fuel filter");
	case EDIServicePoint::Primer: return TEXT("lift pump's hand primer");
	case EDIServicePoint::StopLever: return TEXT("injection pump's stop lever");
	case EDIServicePoint::Injectors: return TEXT("injectors' pipe nuts");
	case EDIServicePoint::DrainTap: return TEXT("drain tap under the fuel filter's bowl");
	case EDIServicePoint::Starter: return TEXT("starter motor and dynamo");
	case EDIServicePoint::RadTap: return TEXT("radiator's drain tap");
	case EDIServicePoint::GearPlug: return TEXT("gearbox's level plug");
	case EDIServicePoint::AxlePlug: return TEXT("rear axle's filler plug");
	case EDIServicePoint::BrakeCap: return TEXT("brake fluid reservoir");
	case EDIServicePoint::BleedNipple: return TEXT("rear brake's bleed nipple");
	default: return TEXT("tyre's valve");
	}
}

bool UnderBonnet(EDIServicePoint P)
{
	return P == EDIServicePoint::RadCap || P == EDIServicePoint::OilCap || P == EDIServicePoint::Dipstick || P == EDIServicePoint::BleedScrew ||
		P == EDIServicePoint::Primer || P == EDIServicePoint::StopLever || P == EDIServicePoint::Injectors ||
		P == EDIServicePoint::DrainTap || P == EDIServicePoint::Starter || P == EDIServicePoint::BrakeCap;
}

bool IsCap(EDIServicePoint P)
{
	return P == EDIServicePoint::Locker || P == EDIServicePoint::FuelCap || P == EDIServicePoint::RadCap || P == EDIServicePoint::OilCap ||
		P == EDIServicePoint::Dipstick || P == EDIServicePoint::GearPlug || P == EDIServicePoint::AxlePlug || P == EDIServicePoint::BrakeCap;
}

bool CapOpen(const FDIFixView& V, EDIServicePoint P)
{
	switch (P)
	{
	case EDIServicePoint::Locker: return V.bLocker;
	case EDIServicePoint::FuelCap: return V.bFuelCap;
	case EDIServicePoint::RadCap: return V.bRadCap;
	case EDIServicePoint::OilCap: return V.bOilCap;
	case EDIServicePoint::Dipstick: return V.bDipstick;
	case EDIServicePoint::GearPlug: return V.bGearPlug;
	case EDIServicePoint::AxlePlug: return V.bAxlePlug;
	case EDIServicePoint::BrakeCap: return V.bBrakeCap;
	default: return false;
	}
}

// Whether a can is poured into that filler (gear oil: the gearbox's level plug or the rear axle's filler).
bool PoursInto(FName Kind, EDIServicePoint P)
{
	if (Kind == TEXT("jerry") || Kind == TEXT("petrol")) return P == EDIServicePoint::FuelCap;
	if (Kind == TEXT("water")) return P == EDIServicePoint::RadCap;
	if (Kind == TEXT("engineOil")) return P == EDIServicePoint::OilCap;
	if (Kind == TEXT("gearOil")) return P == EDIServicePoint::GearPlug || P == EDIServicePoint::AxlePlug;
	if (Kind == TEXT("brakeFluid")) return P == EDIServicePoint::BrakeCap;
	return false;
}

// What is seen at a level plug or in the reservoir (0..1 full).
FString LevelWords(float Level, bool bPlug)
{
	if (bPlug) return Level >= 0.97f ? TEXT("Oil right up to the plug's lip") : (Level > 0.65f ? TEXT("Oil a finger's width below the plug: a little low") : TEXT("No oil at the plug: well down, low"));
	return Level >= 0.97f ? TEXT("Fluid at the MAX line") : (Level > 0.35f ? TEXT("Fluid between MIN and MAX") : TEXT("Fluid under MIN: low"));
}

// Which places the hands can be at, with what is in them.
bool Wants(FName Tool, const ADIKitItem* Carried, const FDIFixView& V, EDIServicePoint P)
{
	// (A can for a filler under her shut bonnet still finds it, to say how to get at it: 0.17.0, the person took a
	// bottle of water to an overheated Scout with its bonnet shut and couldn't find where it went in.)
	if (UnderBonnet(P) && !V.bBonnetOpen && !(Carried && PoursInto(Carried->Kind(), P))) return false; // (the panel over it is the workshop's to open)
	if (P == EDIServicePoint::Terminals && !V.bLocker) return false;
	const bool bTyre = UDIFixComponent::WheelOf(P) >= 0;
	if (Carried)
	{
		const FName K = Carried->Kind();
		if (K == TEXT("booster") || K == TEXT("batteries")) return P == EDIServicePoint::Terminals;
		// (A cap of hers in hand: back onto its own filler.)
		if (const ADIFillerCap* Cp = Cast<ADIFillerCap>(Carried)) return Cp->Point() == P;
		return PoursInto(K, P);
	}
	if (Tool.IsNone()) return !bTyre && P != EDIServicePoint::BleedNipple;
	if (Tool == TEXT("spanner")) return P == EDIServicePoint::BleedScrew || P == EDIServicePoint::Injectors || P == EDIServicePoint::BleedNipple;
	if (Tool == TEXT("dispersant")) return P == EDIServicePoint::Starter;
	if (Tool == TEXT("oilcan")) return P == EDIServicePoint::StopLever;
	if (Tool == TEXT("multimeter")) return P == EDIServicePoint::Terminals;
	if (Tool == TEXT("pump")) return bTyre;
	return false;
}

FString OutWords(EDIOutSeen O, bool bInjectors)
{
	switch (O)
	{
	case EDIOutSeen::Water: return bInjectors ? TEXT("Water spurts from the pipe nuts") : TEXT("Water runs out: clear, under the fuel");
	case EDIOutSeen::Fuel: return bInjectors ? TEXT("Fuel spits from the pipe nuts") : TEXT("Diesel runs out now: no more water");
	case EDIOutSeen::Air: return bInjectors ? TEXT("Only air hisses at the pipe nuts") : TEXT("Nothing but air: the bowl's empty");
	default: return bInjectors ? TEXT("Nothing comes: turn her over") : TEXT("Nothing runs out");
	}
}

FString BleedWords(EDIBleedSeen B)
{
	switch (B)
	{
	case EDIBleedSeen::Nothing: return TEXT("The primer sucks at nothing: no fuel coming up");
	case EDIBleedSeen::Air: return TEXT("Air hisses out of the bleed screw");
	case EDIBleedSeen::Froth: return TEXT("Spitting froth: fuel and air");
	case EDIBleedSeen::Fuel: return TEXT("Solid fuel, no bubbles");
	default: return TEXT("The primer goes hard");
	}
}
} // namespace DIFixHandsDetail

using namespace DIFixHandsDetail;

UDIFixHands::UDIFixHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (Before the kit and the workshop look, so they can yield to a place on her: BeginPlay orders them.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

void UDIFixHands::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
}

APawn* UDIFixHands::Pawn() const { return Cast<APawn>(GetOwner()); }

APlayerController* UDIFixHands::LocalPC() const
{
	const APawn* P = Pawn();
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

UDIKitComponent* UDIFixHands::Kit() const { return UDIKitComponent::Of(GetOwner()); }

void UDIFixHands::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer)
	{
		HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIFixHands::DrawHud);
		Torch = NewObject<USpotLightComponent>(GetOwner(), TEXT("Torch"));
		Torch->SetupAttachment(GetOwner()->GetRootComponent());
		// Keep the LED profile and feather the spill even when the IES asset is unavailable.
		DILightProfiles::Apply(Torch, FName(TEXT("torch")), 200.0, true);
		Torch->SetInnerConeAngle(8.f);
		Torch->SetOuterConeAngle(40.f);
		Torch->SetSourceRadius(2.f);
		Torch->SetVolumetricScatteringIntensity(0.55f);
		Torch->SetVisibility(false);
		Torch->RegisterComponent();
	}
}

void UDIFixHands::EndPlay(const EEndPlayReason::Type Reason)
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	if (HissVoice) HissVoice->DestroyComponent();
	HissVoice = nullptr;
	Super::EndPlay(Reason);
}

void UDIFixHands::OnRep_Torch()
{
	if (Torch) Torch->SetVisibility(bTorch);
}

void UDIFixHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bOrdered)
	{
		// The kit looks after this, and the workshop after the kit: each yields to a nearer claim.
		UDIKitComponent* K = Kit();
		UDIWorkshopHands* W = GetOwner() ? GetOwner()->FindComponentByClass<UDIWorkshopHands>() : nullptr;
		if (K && W)
		{
			bOrdered = true;
			K->PrimaryComponentTick.AddPrerequisite(this, PrimaryComponentTick);
			W->PrimaryComponentTick.AddPrerequisite(K, K->PrimaryComponentTick);
		}
	}
	// The torch: on while it is in their left hand (the kit's, replicated: Kit/DIKitComponent TorchInLeft), off
	// put away; it shines where they look (its owner's view; the others', where the pawn aims), from the left
	// hand, low.
	{
		const UDIKitComponent* TK = Kit();
		// The rider uses both grips. Keep the kit selection for dismount.
		const bool bOn = TK && TK->TorchInLeft() && !Cast<ADIBike>(GetOwner()->GetAttachParentActor());
		if (bOn != bTorch)
		{
			bTorch = bOn;
			OnRep_Torch();
		}
	}
	if (Torch && bTorch)
		if (const APawn* P = Pawn())
		{
			const FVector Eye = P->GetPawnViewLocation();
			const FRotator Rot = P->GetBaseAimRotation();
			const FVector Ahead = Rot.Vector();
			const FVector Right = FRotationMatrix(Rot).GetUnitAxis(EAxis::Y);
			// (0.16.0) From the torch's lens, just ahead of it: it shone from its grip, inside the hand, so the
			// hand and the torch's own body threw their shadows over everything ahead and, a few centimetres
			// from a 3,000 cd lamp, the lit fingers burnt white and filled the screen with glare. The lens is
			// the drawn torch's end furthest ahead (its bounds' face centres, whatever frame the import gave
			// it); with no model drawn, about where a 21 cm torch held low on the left puts it.
			FVector Lens = Eye + Ahead * 45.f - Right * 16.f + FVector(0, 0, -15.f);
			if (const UDIKitComponent* TK = Kit())
				if (const UStaticMeshComponent* M = TK->LeftHandMesh(); M && M->IsVisible() && M->GetStaticMesh())
				{
					const FBox B = M->GetStaticMesh()->GetBoundingBox();
					const FVector C = B.GetCenter(), E = B.GetExtent();
					const FTransform& T = M->GetComponentTransform();
					double Best = -UE_BIG_NUMBER;
					for (int32 Axis = 0; Axis < 3; Axis++)
						for (const double Sign : {-1.0, 1.0})
						{
							FVector Face = C;
							Face[Axis] += Sign * E[Axis];
							const FVector W = T.TransformPosition(Face);
							const double D = FVector::DotProduct(W - Eye, Ahead);
							if (D > Best) { Best = D; Lens = W; }
						}
				}
			Torch->SetWorldLocationAndRotation(Lens + Ahead * 2.f, Rot);
		}
	if (LocalPC())
	{
		Local(DeltaTime);
		ShowMeter();
	}
}

void UDIFixHands::ShowMeter()
{
	// The meter's model in hand (the hot bar's "multimeter"), with its screen's socket: draw the reading on it.
	UDIKitComponent* K = Kit();
	UStaticMeshComponent* M = K && K->InHand() == TEXT("multimeter") ? const_cast<UStaticMeshComponent*>(K->InHandMesh()) : nullptr;
	const bool bShow = M && M->IsVisible() && M->GetStaticMesh() && M->GetStaticMesh()->FindSocket(TEXT("Lcd"));
	// Its probes are on her terminals while it is aimed at them, her locker open and them in reach.
	UDIFixComponent* F = AimFix.Get();
	const bool bOn = K && !K->Carrying() && K->InHand() == TEXT("multimeter") && F && AimPoint == EDIServicePoint::Terminals &&
		F->View().bLocker && F->Reachable(AimPoint).IsEmpty();
	if (bOn)
		if (UDIBatteryLocker* L = F->BatteryLocker()) L->Probed();
	MeterShown = UTF8_TO_TCHAR(DeadIronFix::MultimeterLcd(bOn, bOn ? double(F->View().Volts) : 0.0).c_str());
	if (!bShow)
	{
		if (MeterScreen) MeterScreen->Remove();
		MeterScreen = nullptr;
		MeterOn = nullptr;
		return;
	}
	if (MeterOn.Get() != M || !MeterScreen)
	{
		if (MeterScreen) MeterScreen->Remove();
		MeterOn = M;
		// The reading painted into the glass (Kit/DILcdScreen): the glass is 6.4 cm across and 3.3 cm high
		// (Tools/tools/blender_hand_tools.py), the picture laid 1.5 mm in from its rounded edge.
		MeterScreen = UDILcdScreen::Make(M, TEXT("Lcd"), FVector2D(6.1, 3.0), FIntPoint(256, 126), 0.15f);
	}
	if (MeterScreen)
		MeterScreen->Show({{TCHAR_TO_UTF8(*MeterShown), 0.80, 0.42, 0.62, true, true, 3},
		                   {"V DC", 0.94, 0.86, 0.14, false, true}});
}

// ---- the owner's machine ----

bool UDIFixHands::Pressed(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->WasInputKeyJustPressed(K);
}

bool UDIFixHands::Down(const FKey& K) const
{
	const APlayerController* PC = LocalPC();
	return PC && PC->IsInputKeyDown(K);
}

void UDIFixHands::LookAlong()
{
	AimFix = nullptr;
	AimPoint = EDIServicePoint::None;
	AimDist = 1e9f;
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = Kit();
	UDIFixSubsystem* S = UDIFixSubsystem::Get(this);
	if (!PC || !K || !S) return;
	if (!K->HandsBusyWith().IsNone()) return; // (a loose part, the winch hook: another area's hands)
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	const FVector Dir = Rot.Vector();
	const FName Tool = K->InHand();
	const ADIKitItem* Carried = K->Carrying();
	for (const TWeakObjectPtr<UDIFixComponent>& WF : S->All())
	{
		UDIFixComponent* F = WF.Get();
		if (!F || !F->GetOwner() || FVector::DistSquared(F->GetOwner()->GetActorLocation(), Eye) > FMath::Square(1500.0)) continue;
		const FDIFixView& V = F->View();
		for (int32 i = 1; i < int32(EDIServicePoint::Count); i++)
		{
			const EDIServicePoint P = EDIServicePoint(i);
			if (!Wants(Tool, Carried, V, P)) continue;
			FVector At;
			if (!F->PointAt(P, At)) continue;
			float T = float(FVector::DotProduct(At - Eye, Dir));
			if (P == EDIServicePoint::Dipstick && V.bDipstick)
			{
				// Drawn out, the stick itself is what's looked at to put it back: its tube, blade or ring (0.9.0:
				// "They do not go back in").
				auto ToV = [](const FVector& X) { return DeadIronSim::V3(X.X, X.Y, X.Z); };
				double Along = 0.0;
				if (!DeadIronFix::AimsAt(ToV(Eye), ToV(Dir), ToV(At), ToV(F->GetOwner()->GetActorUpVector()), 1.0, RadiusOf(P), 2.0, Along)) continue;
				T = float(Along);
				if (T > Reach || T >= AimDist) continue;
			}
			else
			{
				if (T <= 0.f || T > Reach || T >= AimDist) continue;
				const float Off = float(FVector::Dist(Eye + Dir * T, At));
				if (Off > RadiusOf(P) + 0.02f * T) continue;
			}
			AimFix = F;
			AimPoint = P;
			AimDist = T;
		}
	}
	if (AimPoint == EDIServicePoint::None) return;
	// Something solid in front of it (a wall, a thing of the kit): not at her. (Her own meshes have
	// no collision; what is shut over her engine is the gate in Wants.)
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIFixAim), false);
	Q.AddIgnoredActor(GetOwner());
	if (Carried) Q.AddIgnoredActor(Carried);
	if (AimFix.IsValid()) Q.AddIgnoredActor(AimFix->GetOwner());
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * AimDist, ECC_Visibility, Q) && Hit.Distance < AimDist - 8.f)
	{
		// (Her booster, fitted by her locker, doesn't hide her terminals.)
		const ADIKitItem* I = Cast<ADIKitItem>(Hit.GetActor());
		if (!I || I->FittedTo() != AimFix->GetOwner())
		{
			AimFix = nullptr;
			AimPoint = EDIServicePoint::None;
			AimDist = 1e9f;
		}
	}
}

void UDIFixHands::Local(float Dt)
{
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = Kit();
	Inset.Reset();
	InsetTitle.Reset();
	const bool bHadGauge = bGauge;
	bGauge = false;
	bHissWanted = false;
	ON_SCOPE_EXIT
	{
		UpdateHiss(Dt);
		// (The gauge's needle eases to the reading as the host's numbers come in: live, not in steps.)
		if (!bGauge) GaugeShown = -1.f;
		else GaugeShown = !bHadGauge || GaugeShown < 0.f ? GaugeTarget : FMath::FInterpTo(GaugeShown, GaugeTarget, Dt, 12.f);
	};
	if (!PC || !K) return;
	if (PC->bShowMouseCursor || K->PanelOpen())
	{
		HoldOn = EDIServicePoint::None;
		return; // (a menu or the backpack is up)
	}
	if (AtWasteDrum(Dt))
	{
		AimFix = nullptr;
		AimPoint = EDIServicePoint::None;
		return;
	}
	LookAlong();
	if (AimPoint == EDIServicePoint::None || !AimFix.IsValid())
	{
		HoldOn = EDIServicePoint::None;
		return;
	}
	// (A lever's or a screw's place is its pivot, inside the part it is on: the workshop's look stops at that
	// part's skin first, a few centimetres nearer, and took the click to unbolt the part. Looking right at
	// it, the place wins: 0.4.0, the person: "none of the levers in the engine can be interacted with".)
	// (A lifting bag looked at last frame, nearer than this place: the click is the bag's. It lies against the
	// truck it rights, and a click to roll it up took a part off the truck: liftbag_test rollup, 17 Dec 2026.)
	if (K->ClaimedBy() == UDILiftBagHands::Claim && K->ClaimedAim() < AimDist - ClaimLead)
	{
		HoldOn = EDIServicePoint::None;
		return;
	}
	K->ClaimAim(FMath::Max(1.f, AimDist - ClaimLead), FixClaim);
	Describe();
	Use(Dt);
}

bool UDIFixHands::AtWasteDrum(float Dt)
{
	UDIKitComponent* K = Kit();
	APlayerController* PC = LocalPC();
	const ADIDrainTub* Tub = K ? Cast<ADIDrainTub>(K->Carrying()) : nullptr;
	if (!PC || !Tub || !Tub->IsTub()) return false;
	// The waste drum looked at: its funnel within reach, near the line of sight.
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	const FVector Dir = Rot.Vector();
	ADIDrainTub* Drum = nullptr;
	float Best = Reach;
	for (TActorIterator<ADIDrainTub> It(GetWorld()); It; ++It)
	{
		ADIDrainTub* D = *It;
		if (!D || !D->IsDrum() || D->Holder()) continue;
		const FVector At = D->MouthWorld();
		const float T = float(FVector::DotProduct(At - Eye, Dir));
		if (T <= 0.f || T > Best) continue;
		// (Anywhere on the drum's top will do: it's a big target.)
		if (FVector::Dist(Eye + Dir * T, At) > 25.f + 0.03f * T) continue;
		Best = T;
		Drum = D;
	}
	if (!Drum) return false;
	// (The click that starts the tip isn't also the put-down at the square.)
	K->ClaimAim(FMath::Max(1.f, Best - ClaimLead), FixClaim);
	if (DI_PRESSED(Work)) K->TakeWorkPress(FixClaim);
	InsetTitle = TEXT("WASTE DRUM");
	Inset.Add(FString::Printf(TEXT("%.0f of %.0f l"), Drum->Amount(), Drum->Amount() + Drum->Room()));
	if (Tub->Amount() <= 0.01f) K->SetPrompt(TEXT("The waste drum: the tub's empty"));
	else if (Drum->Room() <= 0.01f) K->SetPrompt(TEXT("The waste drum's full: the parts van takes it away from the delivery spot"));
	else K->SetPrompt(FString::Printf(TEXT("The waste drum   Hold left mouse: tip the tub in (%.1f l in the tub)"), Tub->Amount()));
	if (DI_DOWN(Work) && Tub->Amount() > 0.01f && Drum->Room() > 0.01f)
	{
		SendClock += Dt;
		if (SendClock >= 0.2f)
		{
			ServerTipWaste(Drum, SendClock);
			SendClock = 0.f;
		}
	}
	else SendClock = 0.f;
	return true;
}

void UDIFixHands::Describe()
{
	UDIFixComponent* F = AimFix.Get();
	UDIKitComponent* K = Kit();
	const FDIFixView& V = F->View();
	const EDIServicePoint P = AimPoint;
	const FName Tool = K->InHand();
	const ADIKitItem* Carried = K->Carrying();
	FString Why = F->Reachable(P);
	FString Line = FString::Printf(TEXT("Her %s"), NameOf(P));
	if (!Why.IsEmpty())
	{
		// (A can in hand at a filler under her shut bonnet: the whole way in, since the hands are full.)
		if (Carried && UnderBonnet(P) && !V.bBonnetOpen && PoursInto(Carried->Kind(), P))
			Why = FString::Printf(TEXT("under her bonnet. Put the %s down (%s at the square), open a bonnet side (E), take the cap off, then pour"),
				Carried->Kind() == TEXT("water") ? TEXT("bottle") : TEXT("can"), *FDIPrompts::Key(EDIKey::Work));
		K->SetPrompt(Line + TEXT(": ") + Why);
		return;
	}
	if (Carried)
	{
		const FName Kd = Carried->Kind();
		if (Kd == TEXT("booster")) Line += TEXT("   Left mouse: clamp the booster's leads on");
		else if (Kd == TEXT("batteries")) Line += V.bBatteriesOut ? TEXT("   Left mouse: put the pair in") : TEXT("   Left mouse: take her pair out and fit the charged one");
		else if (const ADIFillerCap* Cp = Cast<ADIFillerCap>(Carried))
		{
			if (Cp->Truck() != F->GetOwner()) Line += TEXT(": that cap is another truck's");
			else if (!CapOpen(V, P)) Line += TEXT(": her cap's on already");
			else Line += TEXT(" (cap off)   Left mouse: screw the cap back on");
		}
		// (Each engine takes its own fuel: the wrong can won't pour.)
		else if ((Kd == TEXT("jerry") || Kd == TEXT("petrol")) && P == EDIServicePoint::FuelCap && F->KindFix() && F->KindFix()->Spec.Truck
				 && F->KindFix()->Spec.Truck->Engine.Petrol != (Kd == TEXT("petrol")))
			Line += Kd == TEXT("petrol") ? TEXT(": that can is petrol, and this is a diesel. It takes diesel (the green can)")
										 : TEXT(": that can is diesel, and this is a petrol engine. It takes petrol (the red can)");
		else if (!CapOpen(V, P) && (P == EDIServicePoint::GearPlug || P == EDIServicePoint::AxlePlug))
			Line += FString::Printf(TEXT(": the plug's in. Put the bottle down first (%s at the square), then take the plug out"), *FDIPrompts::Key(EDIKey::Work));
		else if (!CapOpen(V, P))
			Line += FString::Printf(TEXT(": the cap's on. Put the can down first (%s at the square), then take the cap off"), *FDIPrompts::Key(EDIKey::Work));
		else Line += FString::Printf(TEXT("   Hold left mouse: pour (%.1f l in the can)"), Carried->Amount());
	}
	else if (Tool == TEXT("multimeter"))
	{
		Line += TEXT(": the meter's probes on them");
		InsetTitle = TEXT("MULTIMETER");
		Inset.Add(FString::Printf(TEXT("%.1f V DC"), V.Volts));
	}
	else if (Tool == TEXT("spanner") && P == EDIServicePoint::BleedNipple)
	{
		Line += TEXT("   Hold left mouse: crack it and pump the pedal (a one-man bleed)");
		InsetTitle = TEXT("BLEED NIPPLE");
		Inset.Add(FString::Printf(TEXT("Reservoir: %s"), *LevelWords(V.BrakeLevel, false)));
		if (V.BrakeBeats > 0)
			Inset.Add(V.BrakeBleed == 2 ? TEXT("Clean fluid, no bubbles") : (V.BrakeBleed == 1 ? TEXT("Fluid with air bubbles in it") : TEXT("Nothing comes: the reservoir's dry")));
	}
	else if (Tool == TEXT("spanner") && P == EDIServicePoint::Injectors)
		Line += V.bCracked ? TEXT(" (cracked)   Hold left mouse: do them up") : TEXT("   Hold left mouse: crack them a turn");
	else if (Tool == TEXT("spanner"))
		Line += V.bBleedOpen ? TEXT(" (cracked open)   Hold left mouse: do it up") : TEXT("   Hold left mouse: crack it open");
	else if (Tool == TEXT("dispersant"))
		Line += V.StarterDamp > 0.05f ? TEXT(" (wet)   Hold left mouse: spray them") : TEXT(": dry   Hold left mouse: spray them");
	else if (Tool == TEXT("oilcan"))
		Line += V.bStopWet ? TEXT(" (wet with oil)   Hold left mouse: more oil on its pivot") : TEXT("   Hold left mouse: penetrating oil on its pivot");
	else if (Tool == TEXT("pump"))
	{
		// The pump's chuck on her valve: its gauge reads the tyre live, at the reticle (DrawGauge), in her own psi.
		const int32 W = UDIFixComponent::WheelOf(P);
		const DeadIronSim::VehicleSpec* Vs = F->KindFix() ? F->KindFix()->Spec.Truck : nullptr;
		const float Road = Vs ? float(Vs->Tyre.PsiOf(1.0)) : 60.f;
		if (V.Tyres.IsValidIndex(W))
		{
			const float Share = V.Tyres[W];
			const bool bUp = DI_DOWN(Work), bDown = !bUp && DI_DOWN(AltWork);
			bGauge = true;
			GaugeRoad = Road;
			GaugeTarget = Share * Road;
			if (GaugeOn.Get() != F || GaugeWheel != W) GaugeShown = GaugeTarget;
			GaugeOn = F;
			GaugeWheel = W;
			GaugeDir = bUp && Share < 0.999f ? 1 : (bDown && Share > 0.001f ? -1 : 0);
			Line += Share >= 0.999f ? TEXT(" (at road pressure)") : (Share <= 0.001f ? TEXT(" (flat)") : TEXT(""));
		}
		Line += TEXT("   Hold left mouse: pump it up   Hold right mouse: let it down");
		InsetTitle = TEXT("TYRE");
		// (Its tread, as you'd see it crouched by it: Sim/Bench/Tyres.h. A worn one wants the shed's tyre changer.)
		if (V.Treads.IsValidIndex(W))
			Inset.Add(FString::Printf(TEXT("Tread: %hs (%.0f%% worn)%s"), DeadIronBench::Tyres::Words(V.Treads[W]), V.Treads[W] * 100.f,
				V.Treads[W] >= float(DeadIronBench::Tyres::WornFrom) ? TEXT(": new tyre on the tyre changer") : TEXT("")));
	}
	else if (IsCap(P))
	{
		const bool bOpen = CapOpen(V, P);
		if (P == EDIServicePoint::Locker) Line += bOpen ? TEXT(" (open)   Left mouse: shut it") : TEXT("   Left mouse: drop its door open");
		else if (P == EDIServicePoint::Dipstick) Line += bOpen ? TEXT(" (out)   Left mouse: put it back") : TEXT("   Left mouse: draw it out");
		else if (P == EDIServicePoint::GearPlug || P == EDIServicePoint::AxlePlug)
			Line += bOpen ? TEXT(" (out)   Left mouse: screw the plug back in. Gear oil goes in here") : TEXT("   Left mouse: take the plug out to see the level");
		else if (UDIFillerLook::IsScrewCap(P))
			Line += bOpen ? TEXT(" (cap off): bring its cap back here to screw it on") : TEXT("   Left mouse: unscrew the cap");
		else Line += bOpen ? TEXT(" (cap off)   Left mouse: cap on") : TEXT("   Left mouse: take the cap off");
		if (P == EDIServicePoint::Dipstick && bOpen)
		{
			InsetTitle = TEXT("DIPSTICK");
			const int32 N = 20, Wet = FMath::RoundToInt(FMath::Clamp(V.OilMark, 0.f, 1.f) * N);
			FString Bar;
			for (int32 i = 0; i < N; i++) Bar += (i == 6 || i == 18) ? TEXT("|") : (i < Wet ? TEXT("#") : TEXT("-"));
			Inset.Add(TEXT("tip ") + Bar + TEXT(" top"));
			Inset.Add(V.OilMark < 0.3f ? TEXT("Under the low mark") : (V.OilMark < 0.9f ? TEXT("Between the marks") : TEXT("At the full mark")));
			// The oil's colour on the stick: when it wants changing (Sim/Fix/Drain.h).
			if (V.OilMark > 0.02f) Inset.Add(UTF8_TO_TCHAR(DeadIronFix::OilWords(V.OilDirt)));
		}
		if (P == EDIServicePoint::RadCap && bOpen)
		{
			InsetTitle = TEXT("RADIATOR NECK");
			Inset.Add(V.Water >= 0.85f ? TEXT("Water up in the neck") : (V.Water > 0.4f ? TEXT("Down the tubes: low") : TEXT("Nearly dry down there")));
			if (V.Water > 0.4f) Inset.Add(UTF8_TO_TCHAR(DeadIronFix::CoolantWords(V.WaterDirt)));
		}
		if ((P == EDIServicePoint::GearPlug || P == EDIServicePoint::AxlePlug) && bOpen)
		{
			InsetTitle = P == EDIServicePoint::GearPlug ? TEXT("GEARBOX LEVEL PLUG") : TEXT("AXLE FILLER PLUG");
			Inset.Add(LevelWords(P == EDIServicePoint::GearPlug ? V.GearLevel : V.AxleLevel, true));
		}
		if (P == EDIServicePoint::BrakeCap)
		{
			// (The reservoir is see-through: its level shows with the cap on.)
			InsetTitle = TEXT("BRAKE FLUID RESERVOIR");
			Inset.Add(LevelWords(V.BrakeLevel, false));
		}
		if (P == EDIServicePoint::FuelCap && bOpen)
		{
			InsetTitle = TEXT("TANK");
			Inset.Add(TEXT("Dark down the neck: the gauge is all you have"));
		}
	}
	else if (P == EDIServicePoint::Primer)
		Line += TEXT("   Hold left mouse: pump it");
	else if (P == EDIServicePoint::StopLever)
		Line += V.bStopWet ? TEXT(" (wet with oil)   Hold left mouse: work it") : TEXT("   Hold left mouse: work it");
	else if (P == EDIServicePoint::BleedScrew)
		Line += V.bBleedOpen ? TEXT(" (cracked open): the torque wrench does it up") : TEXT(": it wants the torque wrench");
	else if (P == EDIServicePoint::Injectors)
		Line += V.bCracked ? TEXT(" (cracked): turn her over to blow her through; the torque wrench does them up") : TEXT(": the torque wrench cracks them");
	else if (P == EDIServicePoint::DrainTap)
		Line += V.bDrainOpen ? TEXT(" (open)   Left mouse: shut it") : TEXT("   Left mouse: open it");
	else if (P == EDIServicePoint::RadTap)
	{
		Line += V.bRadTap ? TEXT(" (open)   Left mouse: shut it") : TEXT("   Left mouse: open it (a drain tub under it catches her coolant)");
		InsetTitle = TEXT("RADIATOR TAP");
		Inset.Add(V.WaterRun > 0.f ? TEXT("Coolant running out") : (V.bRadTap ? TEXT("Nothing more runs out: she's empty") : TEXT("Shut")));
		if (V.WaterRun > 0.f) Inset.Add(UTF8_TO_TCHAR(DeadIronFix::CoolantWords(V.WaterDirt)));
	}
	else if (P == EDIServicePoint::Starter)
		Line += V.StarterDamp > 0.05f ? TEXT(": wet; water dispersant dries them") : TEXT(": dry");
	else if (P == EDIServicePoint::Terminals)
		Line += V.bBooster ? TEXT(": the booster's on   Left mouse: take its leads off")
			: V.bBatteriesOut ? TEXT(": the locker's empty; carry a pair of batteries to it")
			: TEXT("   Left mouse: lift the batteries out (to charge them on the bench)");
	// After a ford: the glass bowl (water lies under the fuel), what spurts at cracked injectors, a wet starter.
	if (P == EDIServicePoint::DrainTap)
	{
		InsetTitle = TEXT("FILTER BOWL");
		const int32 N = 12, Wet = FMath::RoundToInt(FMath::Clamp(V.BowlWater, 0.f, 1.f) * N);
		FString Bar;
		for (int32 i = 0; i < N; i++) Bar += i < Wet ? TEXT("~") : TEXT("#");
		Inset.Add(TEXT("bottom ") + Bar + TEXT(" top"));
		Inset.Add(V.BowlWater > 0.05f ? TEXT("Clear water under the diesel") : TEXT("All diesel"));
		if (V.bDrainOpen) Inset.Add(OutWords(V.DrainOut, false));
	}
	if (P == EDIServicePoint::Injectors && V.bCracked)
	{
		InsetTitle = TEXT("INJECTORS");
		Inset.Add(OutWords(V.Spit, true));
	}
	if (P == EDIServicePoint::Starter && V.StarterDamp > 0.05f)
	{
		InsetTitle = TEXT("STARTER");
		Inset.Add(TEXT("Beads of water on her starter and dynamo"));
	}
	// What came out at an open bleed screw, at it or at the primer.
	if ((P == EDIServicePoint::BleedScrew || P == EDIServicePoint::Primer) && V.bBleedOpen && V.Strokes > 0)
	{
		InsetTitle = TEXT("BLEED SCREW");
		Inset.Add(BleedWords(V.Bleed));
	}
	K->SetPrompt(Line);
}

void UDIFixHands::Use(float Dt)
{
	UDIFixComponent* F = AimFix.Get();
	UDIKitComponent* K = Kit();
	const FDIFixView& V = F->View();
	const FDIKindFix* KF = F->KindFix();
	if (!KF) return;
	const auto& Tl = KF->Spec.Tools;
	const EDIServicePoint P = AimPoint;
	const FName Tool = K->InHand();
	const ADIKitItem* Carried = K->Carrying();
	const bool bClick = DI_PRESSED(Work);
	const bool bHeld = DI_DOWN(Work);
	if (!F->Reachable(P).IsEmpty())
	{
		HoldOn = EDIServicePoint::None;
		return;
	}
	// Her tools' computed sounds, at her engine (TruckSound/DITruckSound, as Dead Iron's toolkit says them).
	auto Say = [F](DeadIronSim::EShot Shot, float Mag)
	{
		if (UDITruckSound* S = F->TruckSound()) S->Shot(Shot, Mag);
	};
	// A probe's point on a terminal, or the pump's chuck snapped on a valve: once, as it goes on.
	const bool bProbing = !Carried && (Tool == TEXT("multimeter") || (Tool == TEXT("pump") && UDIFixComponent::WheelOf(P) >= 0));
	if (bProbing && (ProbedOn.Get() != F || ProbedAt != P || ProbedWith != Tool))
		Say(DeadIronSim::EShot::Probe, Tool == TEXT("pump") ? 0.8f : 1.f);
	ProbedOn = bProbing ? F : nullptr;
	ProbedAt = bProbing ? P : EDIServicePoint::None;
	ProbedWith = bProbing ? Tool : NAME_None;
	// A held use starts again on a new place or a new press.
	if (!bHeld || HoldOn != P || bClick)
	{
		HoldOn = bHeld ? P : EDIServicePoint::None;
		HoldFor = 0.f;
		SendClock = 0.f;
		Owed = 0.f;
		bHoldDone = false;
	}
	if (bHeld) HoldFor += Dt;
	if (Carried)
	{
		const FName Kd = Carried->Kind();
		const ADIFillerCap* Cp = Cast<ADIFillerCap>(Carried);
		if ((Kd == TEXT("booster") || Kd == TEXT("batteries")) && bClick) ServerTerminals(F);
		else if (Cp && Cp->Point() == P && bClick)
		{
			// (The click screws it on: it isn't also the put-down at the square.)
			K->TakeWorkPress(FixClaim);
			if (Cp->Truck() == F->GetOwner() && CapOpen(V, P)) ServerCap(F, P, false);
		}
		else if (PoursInto(Kd, P) && CapOpen(V, P) && bHeld)
		{
			if (UDITruckSound* S = F->TruckSound()) S->NotePouring();
			SendClock += Dt;
			if (SendClock >= 0.2f)
			{
				ServerPour(F, P, SendClock);
				SendClock = 0.f;
			}
		}
		return;
	}
	if (Tool.IsNone())
	{
		if (IsCap(P) && (bClick || DI_PRESSED(Interact)))
		{
			// (A screw cap off her is in someone's hands or lying about: it goes back on from the hand.)
			K->TakeWorkPress(FixClaim);
			if (!(UDIFillerLook::IsScrewCap(P) && CapOpen(V, P))) ServerCap(F, P, !CapOpen(V, P));
		}
		else if (P == EDIServicePoint::Primer && bHeld)
		{
			// A stroke on the press, then one every beat while it is held.
			SendClock -= Dt;
			if (SendClock <= 0.f)
			{
				ServerPrime(F);
				SendClock = float(Tl.PrimeBeat);
			}
		}
		else if (P == EDIServicePoint::StopLever && bHeld)
		{
			Owed += float(Tl.StopWorkRate) * Dt;
			SendClock += Dt;
			if (SendClock >= 0.25f)
			{
				ServerWorkStop(F, Owed);
				Owed = 0.f;
				SendClock = 0.f;
			}
		}
		else if (P == EDIServicePoint::Terminals && (V.bBooster || (Tool.IsNone() && !V.bBatteriesOut)) && bClick) ServerTerminals(F);
		else if (P == EDIServicePoint::DrainTap && (bClick || DI_PRESSED(Interact))) ServerDrain(F, !V.bDrainOpen);
		else if (P == EDIServicePoint::RadTap && (bClick || DI_PRESSED(Interact)))
		{
			K->TakeWorkPress(FixClaim);
			ServerRadTap(F, !V.bRadTap);
		}
		return;
	}
	if (Tool == TEXT("spanner") && P == EDIServicePoint::Injectors && bHeld && !bHoldDone && HoldFor >= float(Tl.BleedTurn))
	{
		bHoldDone = true;
		ServerInjectors(F, !V.bCracked);
		Say(DeadIronSim::EShot::Clink, 0.8f);
	}
	else if (Tool == TEXT("spanner") && P == EDIServicePoint::BleedNipple && bHeld)
	{
		// (The pedal pumped as it's held: a stroke's sound every beat, the host told every quarter second.)
		StrokeFor -= Dt;
		if (StrokeFor <= 0.f)
		{
			Say(DeadIronSim::EShot::Squirt, 0.6f);
			StrokeFor = 1.f;
		}
		SendClock += Dt;
		if (SendClock >= 0.25f)
		{
			ServerBleedBrakes(F, SendClock);
			SendClock = 0.f;
		}
	}
	else if (Tool == TEXT("dispersant") && P == EDIServicePoint::Starter && bHeld)
	{
		// (A steady aerosol hiss: one of the spray's breaths every 0.15 s, overlapping.)
		SprayFor -= Dt;
		if (SprayFor <= 0.f)
		{
			Say(DeadIronSim::EShot::Spray, 1.3f);
			SprayFor = 0.15f;
		}
		SendClock += Dt;
		if (SendClock >= 0.25f)
		{
			ServerDry(F, SendClock);
			SendClock = 0.f;
		}
	}
	else if (Tool == TEXT("spanner") && P == EDIServicePoint::BleedScrew && bHeld && !bHoldDone && HoldFor >= float(Tl.BleedTurn))
	{
		bHoldDone = true;
		ServerBleed(F, !V.bBleedOpen);
		Say(DeadIronSim::EShot::Clink, 0.8f);
	}
	else if (Tool == TEXT("oilcan") && P == EDIServicePoint::StopLever && bHeld && !bHoldDone && HoldFor >= float(Tl.OilSquirt))
	{
		bHoldDone = true;
		ServerOilStop(F);
		Say(DeadIronSim::EShot::Squirt, 1.f);
	}
	else if (Tool == TEXT("pump") && !bHeld && DI_DOWN(AltWork) && UDIFixComponent::WheelOf(P) >= 0)
	{
		// The chuck's release button held: the tyre's air hisses out past the valve core, a hard bright jet at full
		// pressure dying to a weak sigh as it goes flat (the person, 16 Dec 2026: "this hiss gets less intense as the
		// air pressure reduces"; the flow out of a valve goes as the square root of the pressure in it).
		const int32 W = UDIFixComponent::WheelOf(P);
		const float Left = V.Tyres.IsValidIndex(W) ? V.Tyres[W] : 0.f;
		const bool bAir = Left > 0.001f;
		if (bAir && UDIEngineAudio::SoundOf(TEXT("Workshop"), TEXT("sc_tyre_hiss_loop")))
		{
			// (The steady looping hiss at the valve: UpdateHiss.)
			bHissWanted = true;
			HissLeft = FMath::Clamp(Left, 0.f, 1.f);
			if (!F->PointAt(P, HissAt) && F->GetOwner()) HissAt = F->GetOwner()->GetActorLocation();
		}
		else
		{
			// (No recording imported yet: her computed voice's hiss, a breath at a time.)
			HissFor -= Dt;
			if (bAir && HissFor <= 0.f)
			{
				Say(DeadIronSim::EShot::TyreHiss, 0.3f + 0.8f * FMath::Sqrt(FMath::Clamp(Left, 0.f, 1.f)));
				HissFor = 0.3f;
			}
		}
		LetClock += Dt;
		if (LetClock >= 0.1f)
		{
			if (bAir) ServerDeflate(F, W, LetClock);
			LetClock = 0.f;
		}
	}
	else if (Tool == TEXT("pump") && bHeld)
	{
		// A stroke of the foot pump, trodden at a steady beat: a whoosh of air down the hose into the tyre (the person,
		// 16 Dec 2026: "an air whoosh noise rather than the squeak").
		StrokeFor -= Dt;
		if (StrokeFor <= 0.f)
		{
			Say(DeadIronSim::EShot::PumpWhoosh, 1.f);
			StrokeFor = 0.7f;
		}
		SendClock += Dt;
		// (Every tenth of a second, so the gauge at the reticle moves as you tread.)
		if (SendClock >= 0.1f)
		{
			ServerInflate(F, UDIFixComponent::WheelOf(P), SendClock);
			SendClock = 0.f;
		}
	}
}

void UDIFixHands::UpdateHiss(float Dt)
{
	if (!bHissWanted)
	{
		if (HissVoice && HissVoice->IsPlaying() && !bHissFading)
		{
			HissVoice->FadeOut(0.12f, 0.f);
			bHissFading = true;
		}
		return;
	}
	if (!HissVoice)
	{
		USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), TEXT("sc_tyre_hiss_loop"));
		if (!S || !GetOwner()) return;
		if (USoundWave* Wv = Cast<USoundWave>(S)) Wv->bLooping = true;
		HissVoice = NewObject<UAudioComponent>(GetOwner(), TEXT("TyreHiss"));
		HissVoice->bAutoActivate = false;
		HissVoice->bAutoDestroy = false;
		HissVoice->SetSound(S);
		HissVoice->RegisterComponent();
		DISoundReach::Apply(HissVoice, DeadIronSim::EReach::Hand);
		HissVoice->SetLowPassFilterEnabled(true);
	}
	// The flow out of a valve goes as the square root of the pressure behind it: a hard bright jet at road
	// pressure, falling smoothly in level, note and brightness to a dull weak sigh as it goes flat.
	const float Flow = FMath::Sqrt(HissLeft);
	const float Level = 0.6f * (0.25f + 0.85f * Flow);
	HissLevel = HissVoice->IsPlaying() && !bHissFading ? FMath::FInterpTo(HissLevel, Level, Dt, 6.f) : Level;
	HissVoice->SetWorldLocation(HissAt);
	HissVoice->SetVolumeMultiplier(HissLevel);
	HissVoice->SetPitchMultiplier(0.82f + 0.18f * Flow);
	HissVoice->SetLowPassFilterFrequency(2400.f + 17600.f * Flow * Flow);
	if (!HissVoice->IsPlaying() || bHissFading)
	{
		HissVoice->FadeIn(0.06f, 1.f);
		bHissFading = false;
	}
}

void UDIFixHands::DrawHud(AHUD* Hud, UCanvas* Canvas)
{
	const APawn* P = Pawn();
	if (!Hud || !Canvas || !P || Hud->GetOwningPawn() != P || !LocalPC()) return;
	if (bGauge) DrawGauge(Canvas);
	if (Inset.Num() == 0) return;
	UFont* Font = FDIStyle::Font(EDIFace::Label);
	UFont* Small = FDIStyle::Font(EDIFace::Value);
	if (!Font || !Small) return;
	// A small panel to the right of the middle: what the tool reads, or what is seen there.
	float W = 0, H = 0, Wi = 0, Hi = 0;
	for (const FString& L : Inset)
	{
		Canvas->StrLen(Font, L, Wi, Hi);
		W = FMath::Max(W, Wi);
		H += Hi + 4.f;
	}
	const float X = Canvas->ClipX * 0.5f + 90.f, Y = Canvas->ClipY * 0.5f - 60.f;
	FCanvasTileItem Back(FVector2D(X - 10.f, Y - 24.f), FVector2D(W + 20.f, H + 34.f), FLinearColor(0.02f, 0.02f, 0.02f, 0.75f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	Canvas->SetDrawColor(FColor(200, 190, 150));
	Canvas->DrawText(Small, InsetTitle, X, Y - 20.f);
	float Ly = Y;
	Canvas->SetDrawColor(FColor(255, 245, 220));
	for (const FString& L : Inset)
	{
		Canvas->DrawText(Font, L, X, Ly);
		Canvas->StrLen(Font, L, Wi, Hi);
		Ly += Hi + 4.f;
	}
}

void UDIFixHands::DrawGauge(UCanvas* Canvas)
{
	// The foot pump's pressure gauge drawn round the reticle (the person, 15 Dec 2026: "The reading on the
	// reticle shows you in real time what the pressure is"): a dial ring from its bottom left, round over the
	// top, to its bottom right, filled to the tyre's psi, a tick every 10 psi and a long green one at her road
	// pressure; under it the reading, and which way it is going.
	UFont* Big = FDIStyle::Font(EDIFace::Label);
	UFont* Small = FDIStyle::Font(EDIFace::Value);
	if (!Big || !Small || GaugeRoad <= 0.f) return;
	const float S = FMath::Max(Canvas->ClipY / 1080.f, 0.5f);
	const FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const float Rr = 34.f * S;
	const float Top = FMath::Max(10.f, FMath::CeilToFloat(GaugeRoad * 1.25f / 10.f) * 10.f);
	const float Psi = FMath::Max(GaugeShown, 0.f);
	// (0 at the bottom left, 225 deg, to Top at the bottom right, -45 deg; screen y is down.)
	auto At = [&](float Value, float Radius)
	{
		const float Ang = FMath::DegreesToRadians(225.f - 270.f * FMath::Clamp(Value / Top, 0.f, 1.f));
		return C + FVector2D(FMath::Cos(Ang), -FMath::Sin(Ang)) * Radius;
	};
	auto Line = [&](const FVector2D& A, const FVector2D& B, const FLinearColor& Col, float Thick)
	{
		FCanvasLineItem L(A, B);
		L.SetColor(Col);
		L.LineThickness = Thick;
		L.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(L);
	};
	const int32 Segs = 48;
	const FLinearColor Dim(0.02f, 0.02f, 0.02f, 0.55f), Fill(1.f, 0.72f, 0.25f, 0.95f), Soft(0.95f, 0.35f, 0.2f, 0.95f);
	const bool bLow = Psi < GaugeRoad * 0.5f;
	for (int32 i = 0; i < Segs; i++)
	{
		const float V0 = Top * i / Segs, V1 = Top * (i + 1) / Segs;
		Line(At(V0, Rr), At(V1, Rr), Dim, 6.f * S);
		if (Psi > V0) Line(At(V0, Rr), At(FMath::Min(V1, Psi), Rr), bLow ? Soft : Fill, 3.f * S);
	}
	for (float T = 0.f; T <= Top + 0.01f; T += 10.f) Line(At(T, Rr + 4.f * S), At(T, Rr + 9.f * S), FLinearColor(0.9f, 0.88f, 0.8f, 0.8f), 1.5f * S);
	Line(At(GaugeRoad, Rr - 6.f * S), At(GaugeRoad, Rr + 12.f * S), FLinearColor(0.35f, 0.95f, 0.4f, 0.95f), 2.5f * S);
	// The reading, and what is happening.
	const FString Reading = FString::Printf(TEXT("%.1f psi"), Psi);
	float Wr = 0, Hr = 0, Ws = 0, Hs = 0;
	Canvas->StrLen(Big, Reading, Wr, Hr);
	const FString Under = FString::Printf(TEXT("road %.0f psi%s"), GaugeRoad, GaugeDir > 0 ? TEXT("  - pumping up") : (GaugeDir < 0 ? TEXT("  - letting down") : TEXT("")));
	Canvas->StrLen(Small, Under, Ws, Hs);
	const float Y = C.Y + Rr + 14.f * S;
	FCanvasTileItem Back(FVector2D(C.X - FMath::Max(Wr, Ws) * 0.5f - 8.f, Y - 3.f), FVector2D(FMath::Max(Wr, Ws) + 16.f, Hr + Hs + 8.f), FLinearColor(0.02f, 0.02f, 0.02f, 0.6f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	Canvas->SetDrawColor(bLow ? FColor(255, 140, 100) : FColor(255, 235, 190));
	Canvas->DrawText(Big, Reading, C.X - Wr * 0.5f, Y);
	Canvas->SetDrawColor(FColor(200, 190, 150));
	Canvas->DrawText(Small, Under, C.X - Ws * 0.5f, Y + Hr + 2.f);
}

// ---- host ----

bool UDIFixHands::HostNearTo(UDIFixComponent* F, EDIServicePoint P) const
{
	FVector At = FVector::ZeroVector;
	const AActor* O = GetOwner();
	if (F && O && F->PointAt(P, At) && FVector::DistSquared(O->GetActorLocation(), At) <= FMath::Square(HostNear)) return true;
	// (Refused: said in the log, for the tests.)
	UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] fix hands: %s too far from place %d (%.0f cm; hands at %s, place at %s)"), O ? *O->GetName() : TEXT("-"), int32(P),
		O && F ? FVector::Dist(O->GetActorLocation(), At) : -1.0, O ? *O->GetActorLocation().ToString() : TEXT("-"), *At.ToString());
	return false;
}

void UDIFixHands::HostSay(const FString& S)
{
	if (S.IsEmpty()) return;
	ClientSay(S);
}

void UDIFixHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = Kit()) K->Say(S);
}

void UDIFixHands::ServerCap_Implementation(UDIFixComponent* F, EDIServicePoint P, bool bOpen)
{
	UDIKitComponent* K = Kit();
	if (!IsCap(P) || !K || !F || !HostNearTo(F, P)) return;
	UDIFillerLook* L = F->FillerLook();
	if (!UDIFillerLook::IsScrewCap(P) || !L)
	{
		if (K->HandsEmpty()) HostSay(F->HostSetCap(P, bOpen));
		return;
	}
	// A screw cap: off, it unscrews and comes up into the empty hand (the person, 2026-11-30); on, from the
	// hand that carries it back.
	const bool bWas = CapOpen(F->View(), P);
	if (bOpen)
	{
		if (!K->HandsEmpty()) return;
		const FString Said = F->HostSetCap(P, true);
		if (!bWas && CapOpen(F->View(), P))
			if (ADIFillerCap* Cp = L->HostSpawnCap(P, true))
				if (!K->HostTake(Cp)) Cp->HostDrop();
		HostSay(Said == TEXT("Cap off") ? FString(TEXT("The cap unscrewed: put it down somewhere, then fill her")) : Said);
		return;
	}
	ADIFillerCap* Cp = Cast<ADIFillerCap>(K->Carrying());
	if (!Cp || Cp->Point() != P || Cp->Truck() != F->GetOwner()) return;
	const FString Said = F->HostSetCap(P, false);
	if (bWas && !CapOpen(F->View(), P))
	{
		K->HostReleaseCarried();
		L->HostCapped(P);
	}
	HostSay(Said == TEXT("Cap on") ? FString(TEXT("The cap screwed back on")) : Said);
}

void UDIFixHands::ServerPrime_Implementation(UDIFixComponent* F)
{
	const UDIKitComponent* K = Kit();
	const FDIKindFix* KF = F ? F->KindFix() : nullptr;
	if (!KF || !K || !K->HandsEmpty() || !HostNearTo(F, EDIServicePoint::Primer)) return;
	// (No faster than the beat, whatever is sent.)
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastPrime < KF->Spec.Tools.PrimeBeat * 0.8) return;
	LastPrime = Now;
	HostSay(F->HostPrime(1.f));
	// With her bleed screw open, what came out goes on her job card (Docs/Diagnosis.md, stage D2).
	if (F->View().bBleedOpen)
		if (UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this))
		{
			const APawn* Me = Pawn();
			D->HostBled(F->Truck(), uint8(F->View().Bleed), Me && Me->GetPlayerState() ? Me->GetPlayerState()->GetPlayerName() : FString(TEXT("someone")));
		}
}

void UDIFixHands::ServerBleed_Implementation(UDIFixComponent* F, bool bOpen)
{
	const UDIKitComponent* K = Kit();
	if (!K || K->InHand() != TEXT("spanner") || !HostNearTo(F, EDIServicePoint::BleedScrew)) return;
	HostSay(F->HostSetBleed(bOpen));
}

void UDIFixHands::ServerInjectors_Implementation(UDIFixComponent* F, bool bOpen)
{
	const UDIKitComponent* K = Kit();
	if (!K || K->InHand() != TEXT("spanner") || !HostNearTo(F, EDIServicePoint::Injectors)) return;
	HostSay(F->HostSetInjectors(bOpen));
}

void UDIFixHands::ServerDrain_Implementation(UDIFixComponent* F, bool bOpen)
{
	const UDIKitComponent* K = Kit();
	if (!K || !K->HandsEmpty() || !HostNearTo(F, EDIServicePoint::DrainTap)) return;
	HostSay(F->HostSetDrain(bOpen));
}

void UDIFixHands::ServerRadTap_Implementation(UDIFixComponent* F, bool bOpen)
{
	const UDIKitComponent* K = Kit();
	if (!K || !K->HandsEmpty() || !HostNearTo(F, EDIServicePoint::RadTap)) return;
	HostSay(F->HostSetRadTap(bOpen));
}

void UDIFixHands::ServerBleedBrakes_Implementation(UDIFixComponent* F, float Seconds)
{
	const UDIKitComponent* K = Kit();
	if (!K || K->InHand() != TEXT("spanner") || !HostNearTo(F, EDIServicePoint::BleedNipple)) return;
	HostSay(F->HostBleedBrakes(FMath::Clamp(Seconds, 0.f, 0.5f)));
}

void UDIFixHands::ServerTipWaste_Implementation(ADIDrainTub* Drum, float Seconds)
{
	UDIKitComponent* K = Kit();
	ADIDrainTub* Tub = K ? Cast<ADIDrainTub>(K->Carrying()) : nullptr;
	const AActor* O = GetOwner();
	if (!Tub || !Tub->IsTub() || !Drum || !Drum->IsDrum() || Drum->Holder() || !O) return;
	if (FVector::Dist(O->GetActorLocation(), Drum->GetActorLocation()) > HostNear) return;
	// (No more than half a second's worth, however much is sent: a tub tips out at about 2.5 litres a second.)
	const float In = Tub->HostTipInto(Drum, 2.5f * FMath::Clamp(Seconds, 0.f, 0.5f));
	if (In > 0.f) Tub->HostPourAt(Drum->MouthWorld());
	else
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastSaid < 2.0) return;
		LastSaid = Now;
		HostSay(Tub->Amount() <= 0.01f ? TEXT("The tub's empty") : TEXT("The drum's full: stand it by the delivery spot and the parts van takes the waste when it calls"));
	}
}

void UDIFixHands::ServerDry_Implementation(UDIFixComponent* F, float Seconds)
{
	const UDIKitComponent* K = Kit();
	if (!K || K->InHand() != TEXT("dispersant") || !HostNearTo(F, EDIServicePoint::Starter)) return;
	HostSay(F->HostDryStarter(Seconds));
}

void UDIFixHands::ServerOilStop_Implementation(UDIFixComponent* F)
{
	const UDIKitComponent* K = Kit();
	if (!K || K->InHand() != TEXT("oilcan") || !HostNearTo(F, EDIServicePoint::StopLever)) return;
	HostSay(F->HostOilStop());
}

void UDIFixHands::ServerWorkStop_Implementation(UDIFixComponent* F, float Amount)
{
	const UDIKitComponent* K = Kit();
	if (!K || !K->HandsEmpty() || !HostNearTo(F, EDIServicePoint::StopLever)) return;
	const FDIKindFix* KF = F->KindFix();
	if (!KF) return;
	// (No more than a quarter second's worth, however much is sent.)
	Amount = FMath::Clamp(Amount, 0.f, float(KF->Spec.Tools.StopWorkRate) * 0.3f);
	const FString Said = F->HostWorkStop(Amount);
	if (!Said.IsEmpty())
	{
		HostSay(Said);
		return;
	}
	// How it feels, now and then, so the hands know what they're at.
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastSaid < 2.5) return;
	LastSaid = Now;
	const ADITruck* T = F->Truck();
	const bool bSeized = T && const_cast<ADITruck*>(T)->SimState() && const_cast<ADITruck*>(T)->SimState()->Systems.StopSeized;
	if (!bSeized) HostSay(TEXT("It moves freely, run to stop and back"));
	else HostSay(F->View().bStopWet ? TEXT("Stiff, but it's starting to give") : TEXT("Seized solid: it won't shift dry"));
}

void UDIFixHands::ServerPour_Implementation(UDIFixComponent* F, EDIServicePoint P, float Seconds)
{
	UDIKitComponent* K = Kit();
	ADIKitItem* Can = K ? K->Carrying() : nullptr;
	if (!Can || !PoursInto(Can->Kind(), P) || !HostNearTo(F, P)) return;
	const float In = F->HostPour(Can, Seconds);
	// Seen pouring on every machine: tipped over her neck, a stream running in (Kit/DIFluidCan).
	FVector Neck;
	if (In > 0.f && F->PointAt(P, Neck))
		if (ADIFluidCan* FC = Cast<ADIFluidCan>(Can)) FC->HostPourAt(Neck);
	if (In <= 0.f)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastSaid < 2.0) return;
		LastSaid = Now;
		HostSay(Can->Amount() <= 0.01f ? TEXT("The can's empty") : TEXT("It won't take any more"));
	}
}

void UDIFixHands::ServerTerminals_Implementation(UDIFixComponent* F)
{
	UDIKitComponent* K = Kit();
	if (!K || !HostNearTo(F, EDIServicePoint::Terminals)) return;
	ADIKitItem* C = K->Carrying();
	if (C && C->Kind() == TEXT("booster"))
	{
		HostSay(F->HostBoosterOn(C));
		if (F->Booster() == C) K->HostReleaseCarried();
	}
	else if (C && C->Kind() == TEXT("batteries"))
	{
		HostSay(F->HostFitBatteries(C));
		if (!IsValid(C) || C->IsActorBeingDestroyed()) K->HostReleaseCarried();
	}
	else if (!C && K->HandsEmpty() && F->Booster())
	{
		if (ADIKitItem* B = F->HostBoosterOff())
			if (!K->HostTake(B)) B->HostDrop();
		HostSay(TEXT("The booster's clamps off her terminals"));
	}
	else if (!C && K->HandsEmpty())
	{
		// (Lifted out with empty hands, to charge on the bench: the person, 0.11.0, "How do you remove a battery?")
		FString Why;
		ADIKitItem* Pair = F->HostTakeBatteries(Why);
		if (!Pair) HostSay(Why);
		else
		{
			if (!K->HostTake(Pair)) Pair->HostDrop();
			HostSay(FString::Printf(TEXT("Her batteries are out, %.0f%% charged: the battery charger on the bench charges them"), DeadIronFix::PairCharge(Pair->Amount())));
		}
	}
}

void UDIFixHands::ServerInflate_Implementation(UDIFixComponent* F, int32 Wheel, float Seconds)
{
	const UDIKitComponent* K = Kit();
	const EDIServicePoint P = EDIServicePoint(int32(EDIServicePoint::Tyre0) + FMath::Clamp(Wheel, 0, 5));
	if (!K || K->InHand() != TEXT("pump") || !HostNearTo(F, P)) return;
	// (The compressor's air line: four times as fast near it. Upgrades/, Docs/Upgrades.md.)
	F->HostInflate(Wheel, FMath::Clamp(Seconds, 0.f, 0.4f) * UDIUpgradeSubsystem::Boost(this, TEXT("tyrePump"), F->GetOwner()->GetActorLocation()));
}

void UDIFixHands::ServerDeflate_Implementation(UDIFixComponent* F, int32 Wheel, float Seconds)
{
	const UDIKitComponent* K = Kit();
	const EDIServicePoint P = EDIServicePoint(int32(EDIServicePoint::Tyre0) + FMath::Clamp(Wheel, 0, 5));
	if (!K || K->InHand() != TEXT("pump") || !HostNearTo(F, P)) return;
	F->HostDeflate(Wheel, FMath::Clamp(Seconds, 0.f, 0.4f));
}

void UDIFixHands::ServerTestReport_Implementation(int32 Round, const FString& Found)
{
	for (TActorIterator<ADIFixTest> It(GetWorld()); It; ++It) It->HostReport(Round, Found);
}
