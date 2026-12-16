#include "Fix/DIFixComponent.h"
#include "Fix/Charger.h"
#include "UI/DIPrompts.h"
#include "Game/DIKeys.h"

#include <cmath>
#include <string>

#include "CanvasItem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Fix/DIEngineAudio.h"
#include "Fix/DIFixSubsystem.h"
#include "Fix/DIBatteryLocker.h"
#include "Fix/DIFillerLook.h"
#include "Fix/DIDrainLook.h"
#include "Fix/DIHandLevers.h"
#include "Exhaust/DIExhaustComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitItem.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Exhaust/Exhaust.h"
#include "Sim/Fix/Diagnosis.h"
#include "Sim/Fix/Drain.h"
#include "Sim/Fix/Faults.h"
#include "Sim/Fix/HandLevers.h"
#include "Sim/Fix/Service.h"
#include "Sim/Vehicle/RunningGear.h"
#include "Misc/Paths.h"
#include "Sim/V3/Arrival.h"
#include "Sim/V3/Pilot.h"
#include "Sim/Vehicle/SimJson.h"
#include "Sim/Fix/EngineTests.h"
#include "Sim/Vehicle/EngineModel.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Vehicle/VehicleSpec.h"
#include "TruckSound/DITruckSound.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Workshop/DITeardownComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIFixTruck, Log, All);

namespace DIFixComponentDetail
{
using DeadIronSim::V3;

bool UnderBonnet(EDIServicePoint P)
{
	return P == EDIServicePoint::RadCap || P == EDIServicePoint::OilCap || P == EDIServicePoint::Dipstick || P == EDIServicePoint::BleedScrew ||
		   P == EDIServicePoint::Primer || P == EDIServicePoint::StopLever || P == EDIServicePoint::Injectors || P == EDIServicePoint::DrainTap ||
		   P == EDIServicePoint::Starter || P == EDIServicePoint::BrakeCap;
}

const char* CapName(EDIServicePoint P)
{
	switch (P)
	{
	case EDIServicePoint::FuelCap: return "fuelCap";
	case EDIServicePoint::RadCap: return "radCap";
	case EDIServicePoint::OilCap: return "oilCap";
	case EDIServicePoint::Locker: return "locker";
	case EDIServicePoint::Dipstick: return "dipstick";
	case EDIServicePoint::GearPlug: return "gearPlug";
	case EDIServicePoint::AxlePlug: return "axlePlug";
	case EDIServicePoint::BrakeCap: return "brakeCap";
	default: return "";
	}
}

// Back to a sound truck as the sim makes one (TruckSim::NewTruck's 'healthy'), keeping where she is.
void ResetHealthy(DeadIronSim::TruckState& T)
{
	const DeadIronSim::VehicleSpec& K = *T.Spec;
	DeadIronSim::SystemsState S;
	S.Charge = 1;
	S.Health = 1;
	S.Tank = K.FuelSystem.Start;
	S.Primed = 1;
	S.OilLevel = 0.9;
	S.Coolant = 1;
	S.Temp = K.Cooling.Ambient;
	S.OilTemp = S.Temp;
	S.Volts = DeadIronSim::RestVolts(K, S);
	T.Systems = S;
	T.Engine = DeadIronSim::EngineState();
	T.Fit.clear();
	for (DeadIronSim::WheelState& W : T.Wheels)
	{
		W.Pressure = 1;
		W.Seized = 0;
	}
	T.Stop = false;
}

} // namespace DIFixComponentDetail
using namespace DIFixComponentDetail;

UDIFixComponent::UDIFixComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

UDIFixComponent::~UDIFixComponent() = default;
UDIFixComponent::UDIFixComponent(FVTableHelper& Helper) : Super(Helper) {}

void UDIFixComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDIFixComponent, Seen);
	DOREPLIFETIME(UDIFixComponent, BoosterItem);
}

ADITruck* UDIFixComponent::Truck() const { return Cast<ADITruck>(GetOwner()); }

const FDIKindFix* UDIFixComponent::KindFix() const
{
	UDIFixSubsystem* S = UDIFixSubsystem::Get(this);
	return S ? S->For(Truck()) : nullptr;
}

UDITeardownComponent* UDIFixComponent::Teardown() const { return GetOwner() ? GetOwner()->FindComponentByClass<UDITeardownComponent>() : nullptr; }

void UDIFixComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UDIFixSubsystem* S = UDIFixSubsystem::Get(this)) S->Register(this);
	ADITruck* T = Truck();
	if (!T) return;
	if (GetOwnerRole() == ROLE_Authority)
	{
		F = MakeUnique<DeadIronFix::FixState>();
		TickedHandle = T->OnSimTicked.AddUObject(this, &UDIFixComponent::HostAfterTick);
	}
	EventsHandle = T->OnEvents.AddUObject(this, &UDIFixComponent::OnEvents);
	if (GetNetMode() != NM_DedicatedServer)
	{
		Smoke = NewObject<UDIExhaustComponent>(T, TEXT("Exhaust"));
		Smoke->RegisterComponent();
		Audio = NewObject<UDIEngineAudio>(T, TEXT("EngineAudio"));
		Audio->SetupAttachment(T->GetRootComponent());
		Audio->RegisterComponent();
		Sound = NewObject<UDITruckSound>(T, TEXT("TruckSound"));
		Sound->SetupAttachment(T->GetRootComponent());
		Sound->RegisterComponent();
		HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIFixComponent::DrawDials);
		// Her levers worked by hand outside the cab, drawn turning (the engine's primer and stop lever, the winch box).
		UDIHandLevers* Levers = NewObject<UDIHandLevers>(T, TEXT("HandLevers"));
		Levers->RegisterComponent();
	}
	// Her filler caps, drawn on her and kept by the host when they're off (Fix/DIFillerLook).
	Fillers = NewObject<UDIFillerLook>(T, TEXT("FillerLook"));
	Fillers->RegisterComponent();
	// Her radiator's drain tap and what runs out of her, caught in a tub or spilt (Fix/DIDrainLook).
	Drains = NewObject<UDIDrainLook>(T, TEXT("DrainLook"));
	Drains->RegisterComponent();
	// Her battery locker: its box, the door that drops open, her batteries and the meter's probes on them.
	Locker = NewObject<UDIBatteryLocker>(T, TEXT("BatteryLocker"));
	Locker->RegisterComponent();
}

void UDIFixComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UDIFixSubsystem* S = UDIFixSubsystem::Get(this)) S->Unregister(this);
	if (ADITruck* T = Truck())
	{
		T->OnSimTicked.Remove(TickedHandle);
		T->OnEvents.Remove(EventsHandle);
	}
	AHUD::OnHUDPostRender.Remove(HudHandle);
	Super::EndPlay(Reason);
}

// ---- where things are ----

int32 UDIFixComponent::WheelOf(EDIServicePoint P)
{
	const int32 I = int32(P) - int32(EDIServicePoint::Tyre0);
	return I >= 0 && I < 6 ? I : -1;
}

bool UDIFixComponent::PointAt(EDIServicePoint P, FVector& Out) const
{
	const ADITruck* T = Truck();
	const FDIKindFix* K = KindFix();
	if (!T || !K || !T->Sim() || P == EDIServicePoint::None || P >= EDIServicePoint::Count) return false;
	if (P == EDIServicePoint::RadTap && !K->Works.bRadTap) return false;
	const int32 Wheel = WheelOf(P);
	if (Wheel >= 0)
	{
		// The valve on the tyre's outer face, at the hub's height.
		const TArray<float>& Ty = Seen.Tyres;
		if (Wheel >= Ty.Num()) return false;
		const FName Id(*FString::Printf(TEXT("wheel%d"), Wheel));
		const DeadIronSim::TruckSim& Sim = *T->Sim();
		if (Wheel >= int32(Sim.Kit().Mounts.size())) return false;
		const V3 Mount = Sim.Kit().Mounts[size_t(Wheel)].P;
		const double Outward = (Mount.x >= 0 ? 1.0 : -1.0) * (Sim.Spec().Wheel.Width * 0.5 + 0.02);
		FVector Hub = T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(V3(Mount.x + Outward, Mount.y, Mount.z)));
		if (const UStaticMeshComponent* M = T->PartMesh(Id))
		{
			const FVector Side = T->GetActorTransform().TransformVectorNoScale(FVector(Mount.x >= 0 ? 1.0 : -1.0, 0.0, 0.0));
			Hub = M->Bounds.Origin + Side * (Sim.Spec().Wheel.Width * 50.0 + 2.0);
		}
		Out = Hub;
		return true;
	}
	// (The running gear's fillers: on her own parts' meshes, Tools/vehicles/running_parts.py. No part drawn, no place.)
	if (P == EDIServicePoint::GearPlug || P == EDIServicePoint::AxlePlug || P == EDIServicePoint::BrakeCap || P == EDIServicePoint::BleedNipple)
	{
		const TCHAR* Part = P == EDIServicePoint::GearPlug ? TEXT("gearbox") : P == EDIServicePoint::AxlePlug ? TEXT("axle1")
			: P == EDIServicePoint::BrakeCap ? TEXT("masterCylinder") : TEXT("drum2");
		const UStaticMeshComponent* M = T->PartMesh(Part);
		if (!M || !ADITruck::PartShown(M)) return false;
		const FTransform& X = T->GetActorTransform();
		const FVector E = M->Bounds.BoxExtent;
		// How far the part's box reaches along a direction of hers.
		auto Reach = [&E](const FVector& D) { return float(FMath::Abs(D.X) * E.X + FMath::Abs(D.Y) * E.Y + FMath::Abs(D.Z) * E.Z); };
		const FVector Right = X.TransformVectorNoScale(FVector::RightVector), Fwd = X.TransformVectorNoScale(FVector::ForwardVector),
			Up = X.TransformVectorNoScale(FVector::UpVector);
		const FVector O = M->Bounds.Origin;
		if (P == EDIServicePoint::GearPlug) Out = O + Right * (Reach(Right) * 0.85f) - Up * (Reach(Up) * 0.15f);
		else if (P == EDIServicePoint::AxlePlug) Out = O - Fwd * (FMath::Min(Reach(Fwd), 18.f) * 0.9f);
		else if (P == EDIServicePoint::BrakeCap) Out = O + Up * (Reach(Up) * 0.9f);
		else
		{
			// (Behind the drum, on the inner side of the wheel, high up on its backplate.)
			const FVector In = (T->GetActorLocation() - O).ProjectOnTo(Right).GetSafeNormal();
			Out = O + In * (Reach(Right) * 0.9f) + Up * (Reach(Up) * 0.55f) - Fwd * (Reach(Fwd) * 0.3f);
		}
		return true;
	}
	// (Her starter: on her own starter part where she has one drawn.)
	if (P == EDIServicePoint::Starter)
		if (const UStaticMeshComponent* M = T->PartMesh(TEXT("starter")))
			if (ADITruck::PartShown(M))
			{
				Out = M->Bounds.Origin;
				return true;
			}
	V3 D = K->Works.Points[int32(P)] - T->Sim()->Kit().Com;
	// (A hand lever on her engine is worked by its knob, at the end of its arm as it lies at rest, not at its
	// pivot: the pivot sits on the part it's mounted on, hard by others. 0.15.3, the person: on the Scout the
	// primer's pivot sat against the oil filter, and clicking the filter pumped the primer instead.)
	if (P == EDIServicePoint::Primer || P == EDIServicePoint::StopLever)
	{
		const DeadIronFix::HandLeverShape S = P == EDIServicePoint::Primer ? DeadIronFix::PrimerShape() : DeadIronFix::StopShape();
		D = D + DeadIronFix::ArmDir(S, 0.0) * S.Length;
	}
	Out = T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(D));
	return true;
}

bool UDIFixComponent::WinchBoxAt(FVector& At, FVector& Out, FVector& Up) const
{
	const ADITruck* T = Truck();
	const FDIKindFix* K = KindFix();
	if (!T || !K || !T->Sim() || K->Works.WinchFace == DeadIronFix::EBoxFace::None) return false;
	const FTransform& X = T->GetActorTransform();
	At = X.TransformPosition(DITruckFrame::ToUnreal(K->Works.WinchBox - T->Sim()->Kit().Com));
	Out = X.TransformVectorNoScale(DITruckFrame::DirToUnreal(DeadIronFix::BoxOutward(K->Works.WinchFace))).GetSafeNormal();
	Up = X.TransformVectorNoScale(FVector::UpVector).GetSafeNormal();
	return true;
}

FVector UDIFixComponent::ExhaustAt() const
{
	const ADITruck* T = Truck();
	const FDIKindFix* K = KindFix();
	if (!T || !K || !T->Sim()) return GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
	return T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(K->Works.Exhaust - T->Sim()->Kit().Com));
}

FDIExhaustFeed UDIFixComponent::ExhaustFeed(float Rpm) const
{
	// What her exhaust, steam and haze are drawn from (Docs/Exhaust.md): the host's engine model as replicated.
	FDIExhaustFeed E;
	const ADITruck* T = Truck();
	const FDIKindFix* K = KindFix();
	if (!T || !K) return E;
	E.Stack = ExhaustAt();
	// (The 0.13.0 playtest: the Scout's smoke went straight up out of a pipe that points back. It leaves the way her
	// mouth points, works.json "exhaustOut", and rises with its own heat after.)
	E.Out = T->GetActorTransform().TransformVectorNoScale(DITruckFrame::DirToUnreal(K->Works.ExhaustOut)).GetSafeNormal();
	if (E.Out.IsNearlyZero()) E.Out = T->GetActorUpVector();
	E.Velocity = T->GetVelocity();
	const UDITeardownComponent* TD = Teardown();
	E.bRadiator = PointAt(EDIServicePoint::RadCap, E.Radiator) && !(TD && TD->IsGone(TEXT("radiator")));
	DeadIronExhaust::ExhaustIn& I = E.In;
	I.White = Seen.SmokeWhite;
	I.Black = Seen.SmokeBlack;
	I.Oil = Seen.SmokeOil;
	I.Rpm = Rpm;
	I.Rack = Seen.Rack;
	I.Running = T->ShownRunning();
	I.Cranking = T->ShownCranking();
	I.Coolant = Seen.Temp;
	// (A misfire: the beat her engine's voice drops this frame, so the cough is seen as it is heard.)
	I.Rough = Seen.Rough;
	I.Missed = Audio && Audio->MissedNow();
	I.Size = K->Spec.ExhaustSize;
	if (const DeadIronSim::VehicleSpec* V = K->Spec.Truck)
	{
		I.IdleRpm = V->Engine.IdleRpm;
		I.MaxRpm = V->Engine.MaxRpm;
		I.Mass = V->Mass;
		I.Air = V->Cooling.Ambient;
		I.Thermostat = V->Cooling.Thermostat1;
		I.BoilAt = V->Cooling.BoilAt;
	}
	const DeadIronExhaust::KindLook Kl = UDIExhaustComponent::Spec().Kind(TCHAR_TO_UTF8(*T->Kind.ToString()));
	I.Year = Kl.Year;
	I.SootTrim = Kl.Soot;
	return E;
}

FString UDIFixComponent::Reachable(EDIServicePoint P) const
{
	const UDITeardownComponent* TD = Teardown();
	if (UnderBonnet(P))
	{
		if (!Seen.bBonnetOpen) return TEXT("Under her bonnet: open a bonnet side first (hands, E)");
		if (TD && TD->NoEngine()) return TEXT("Her engine is out");
		if (P == EDIServicePoint::RadCap && TD && TD->IsGone(TEXT("radiator"))) return TEXT("Her radiator is off");
		// (Her engine's fittings are parts that come off: Tools/vehicles/ancillaries.py.)
		if ((P == EDIServicePoint::BleedScrew || P == EDIServicePoint::DrainTap) && TD && TD->IsGone(TEXT("fuelFilter"))) return TEXT("Her fuel filter is off");
		if (P == EDIServicePoint::Primer && TD && TD->IsGone(TEXT("fuelPump"))) return TEXT("Her lift pump is off");
		if (P == EDIServicePoint::StopLever && TD && TD->IsGone(TEXT("injection"))) return TEXT("Her injection pump is off");
	}
	if (P == EDIServicePoint::RadTap && TD && TD->IsGone(TEXT("radiator"))) return TEXT("Her radiator is off");
	if (P == EDIServicePoint::GearPlug && TD && TD->IsGone(TEXT("gearbox"))) return TEXT("Her gearbox is out");
	if (P == EDIServicePoint::AxlePlug && TD && TD->IsGone(TEXT("axle1"))) return TEXT("Her rear axle is out");
	if (P == EDIServicePoint::BrakeCap && TD && TD->IsGone(TEXT("masterCylinder"))) return TEXT("Her master cylinder is off");
	if (P == EDIServicePoint::BleedNipple && TD && (TD->IsGone(TEXT("masterCylinder")) || TD->IsGone(TEXT("drum2")))) return TEXT("Her brakes are apart");
	if (P == EDIServicePoint::Terminals && !Seen.bLocker) return TEXT("Open the battery locker first");
	if (P == EDIServicePoint::Starter && TD && TD->IsGone(TEXT("starter"))) return TEXT("Her starter is off");
	const int32 W = WheelOf(P);
	if (W >= 0 && TD && TD->IsGone(FName(*FString::Printf(TEXT("wheel%d"), W)))) return TEXT("That wheel is off");
	return FString();
}

bool UDIFixComponent::BonnetOpen() const
{
	const UDITeardownComponent* TD = Teardown();
	if (!TD) return true; // (no workshop: nothing shut over her engine)
	static const TCHAR* Panels[] = {TEXT("bonnetL"), TEXT("bonnetR"), TEXT("bonnetTop"), TEXT("lid")};
	for (const TCHAR* P : Panels)
		if (TD->IsOpen(P) || TD->IsGone(P)) return true;
	return TD->CabUp();
}

// ---- host ----

void UDIFixComponent::HostAfterTick(ADITruck* T)
{
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !K || !F) return;
	if (!bDealt)
	{
		bDealt = true;
		const FString Said = HostDeal(Condition);
		UE_LOG(LogDIFixTruck, Log, TEXT("[DeadIron] %s %s"), *T->GetName(), *Said);
	}
	F->bBonnetOpen = BonnetOpen();
	// Her oil and coolant wear as she runs; her open sump and radiator tap drain into a tub under her, or
	// onto the ground (Sim/Fix/Drain.h, Fix/DIDrainLook).
	{
		constexpr double Tick = 1.0 / 60.0;
		DeadIronFix::StepFluidAge(K->Spec, *S, Tick);
		const DeadIronFix::Drained D = DeadIronFix::StepDrain(K->Spec, *S, *F, Tick);
		OilRunning = float(D.Oil / Tick);
		WaterRunning = float(D.Coolant / Tick);
		if (Drains && (D.Oil > 0 || D.Coolant > 0)) Drains->HostCatch(float(D.Oil), float(D.Coolant));
	}
	if (DeadIronFix::StepFix(K->Spec, *S, *F))
		if (ADIKitItem* B = HostBoosterOff()) B->HostDrop();
	// (The booster's leads off her by hand elsewhere: the item's gone from her.)
	if (BoosterItem && BoosterItem->FittedTo() != T)
	{
		BoosterItem = nullptr;
		DeadIronFix::SetBooster(*S, *F, false);
	}
	HostPublish();
}

void UDIFixComponent::HostPublish()
{
	const ADITruck* T = Truck();
	const DeadIronSim::TruckState* S = T ? const_cast<ADITruck*>(T)->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !K || !F) return;
	FDIFixView& V = Seen;
	V.bFuelCap = F->bFuelCap;
	V.bRadCap = F->bRadCap;
	V.bOilCap = F->bOilCap;
	V.bLocker = F->bLocker;
	V.bDipstick = F->bDipstick;
	V.bBooster = F->bBooster;
	V.bBatteriesOut = F->bBatteriesOut;
	V.bBleedOpen = S->Systems.BleedOpen;
	V.bStopWet = F->bStopOiled;
	V.bBonnetOpen = F->bBonnetOpen;
	V.StopLever = FMath::RoundToFloat(float(S->Systems.StopLever) * 50.f) / 50.f;
	V.bStopSeized = S->Systems.StopSeized;
	V.StopFree = FMath::RoundToFloat(float(F->StopFree) * 20.f) / 20.f;
	V.Volts = FMath::RoundToFloat(float(DeadIronFix::MultimeterVolts(*S)) * 20.f) / 20.f;
	const DeadIronFix::Gauges G = DeadIronFix::GaugeReadings(K->Spec, *S, *F);
	V.GaugeOil = FMath::RoundToFloat(float(G.Oil) * 20.f) / 20.f;
	V.GaugeWater = FMath::RoundToFloat(float(G.Coolant) * 2.f) / 2.f;
	V.GaugeVolts = FMath::RoundToFloat(float(G.Volts) * 10.f) / 10.f;
	V.GaugeFuel = FMath::RoundToFloat(float(G.Fuel) * 100.f) / 100.f;
	V.GaugeOilTemp = FMath::RoundToFloat(float(S->Systems.OilTemp));
	V.GaugeAir = FMath::RoundToFloat(float(DeadIronSim::RunningGear::AirGaugePsi(K->EngineSpec, *S)));
	V.Lamps = (G.LampOil ? 1 : 0) | (G.LampTemp ? 2 : 0) | (G.LampCharge ? 4 : 0);
	V.Rpm = FMath::RoundToFloat(float(std::fabs(S->Engine.Rpm)));
	V.Rack = FMath::RoundToFloat(float(S->Engine.Fuel) * 50.f) / 50.f;
	V.bRunning = S->Engine.Running;
	V.bCranking = S->Engine.Cranking;
	V.Rough = FMath::RoundToFloat(float(S->Engine.Rough) * 20.f) / 20.f;
	V.Temp = FMath::RoundToFloat(float(S->Systems.Temp));
	if (S->Spec)
	{
		const DeadIronSim::FFaultNoise N = DeadIronFix::FaultNoises(*S->Spec, *S);
		auto Q = [](double X) { return FMath::RoundToFloat(float(X) * 20.f) / 20.f; };
		V.NoiseKnock = Q(N.Knock), V.NoiseTap = Q(N.Tap), V.NoiseWhine = Q(N.Whine);
		V.NoiseSlip = Q(N.Slip), V.NoiseHiss = Q(N.Hiss), V.NoisePuff = Q(N.Puff);
		V.NoiseNail = Q(N.Nail), V.NoiseGasket = Q(N.Gasket), V.NoiseSpark = Q(N.Spark), V.NoiseLean = Q(N.Lean), V.NoiseRich = Q(N.Rich);
	}
	const DeadIronFix::Smoke Sm = DeadIronFix::ExhaustSmoke(K->Spec, *S);
	V.SmokeWhite = FMath::RoundToFloat(float(Sm.White) * 50.f) / 50.f;
	V.SmokeBlack = FMath::RoundToFloat(float(Sm.Black) * 50.f) / 50.f;
	if (K->Spec.Truck) V.SmokeOil = FMath::RoundToFloat(float(DeadIronExhaust::OilBurn(*K->Spec.Truck, *S)) * 50.f) / 50.f;
	V.OilMark = FMath::RoundToFloat(float(DeadIronFix::DipstickMark(*S)) * 100.f) / 100.f;
	V.Water = FMath::RoundToFloat(float(DeadIronFix::CoolantLevel(*S)) * 100.f) / 100.f;
	V.bCracked = S->Systems.Cracked;
	V.bDrainOpen = S->Systems.DrainOpen;
	V.DrainOut = EDIOutSeen(uint8(DeadIronFix::DrainOut(*S)));
	V.Spit = EDIOutSeen(uint8(DeadIronFix::InjectorSpit(K->Spec, *S, S->Engine.Rpm)));
	V.BowlWater = FMath::RoundToFloat(float(DeadIronFix::BowlWater(*S)) * 20.f) / 20.f;
	V.StarterDamp = FMath::RoundToFloat(float(DeadIronFix::StarterDamp(*S)) * 20.f) / 20.f;
	V.bRadTap = F->bRadTap;
	V.bGearPlug = F->bGearPlug;
	V.bAxlePlug = F->bAxlePlug;
	V.bBrakeCap = F->bBrakeCap;
	V.GearLevel = FMath::RoundToFloat(float(DeadIronFix::GearPlugLevel(*S)) * 20.f) / 20.f;
	V.AxleLevel = FMath::RoundToFloat(float(DeadIronFix::AxlePlugLevel(*S)) * 20.f) / 20.f;
	V.BrakeLevel = FMath::RoundToFloat(float(DeadIronFix::ReservoirLevel(*S)) * 20.f) / 20.f;
	V.bSumpOpen = DeadIronFix::SumpOpen(*S);
	V.OilRun = FMath::RoundToFloat(OilRunning * 20.f) / 20.f;
	V.WaterRun = FMath::RoundToFloat(WaterRunning * 20.f) / 20.f;
	// (A trickle at the end still shows.)
	if (OilRunning > 0.f && V.OilRun <= 0.f) V.OilRun = 0.05f;
	if (WaterRunning > 0.f && V.WaterRun <= 0.f) V.WaterRun = 0.05f;
	V.OilDirt = FMath::RoundToFloat(float(DeadIronFix::OilDirt(*S)) * 20.f) / 20.f;
	V.WaterDirt = FMath::RoundToFloat(float(DeadIronFix::CoolantDirt(*S)) * 20.f) / 20.f;
	V.Tyres.SetNum(int32(S->Wheels.size()));
	for (int32 i = 0; i < V.Tyres.Num(); i++) V.Tyres[i] = FMath::RoundToFloat(float(S->Wheels[size_t(i)].Pressure) * 500.f) / 500.f;
	V.Treads.SetNum(V.Tyres.Num());
	for (int32 i = 0; i < V.Treads.Num(); i++)
		V.Treads[i] = FMath::RoundToFloat(float(S->FaultIn(TCHAR_TO_UTF8(*FString::Printf(TEXT("wheel%d"), i)), "tread")) * 20.f) / 20.f;
	V.Faults.Reset();
	for (const std::string& Id : DeadIronFix::FaultsOf(*S, *F, K->Spec)) V.Faults.Add(FName(UTF8_TO_TCHAR(Id.c_str())));
	OnRep_Seen();
}

FString UDIFixComponent::HostSetCap(EDIServicePoint P, bool bOpen)
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	const char* Which = CapName(P);
	if (!S || !F || !*Which) return FString();
	const FString Why = Reachable(P);
	if (!Why.IsEmpty()) return Why;
	if (!DeadIronFix::SetCap(*S, *F, Which, bOpen)) return FString();
	HostPublish();
	switch (P)
	{
	case EDIServicePoint::Locker: return bOpen ? TEXT("The battery locker's door down: her batteries and terminals inside") : TEXT("The locker shut");
	case EDIServicePoint::Dipstick: return bOpen ? TEXT("The dipstick drawn out") : TEXT("The dipstick back in");
	default: return bOpen ? TEXT("Cap off") : TEXT("Cap on");
	}
}

FString UDIFixComponent::HostPrime(float Amount)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K) return FString();
	const FString Why = Reachable(EDIServicePoint::Primer);
	if (!Why.IsEmpty()) return Why;
	const DeadIronFix::EBleed B = DeadIronFix::PrimerStroke(K->Spec, *S, *F, Amount);
	Seen.Bleed = EDIBleedSeen(uint8(B));
	Seen.Strokes++;
	HostPublish();
	return FString();
}

FString UDIFixComponent::HostSetBleed(bool bOpen)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	if (!S || !F) return FString();
	const FString Why = Reachable(EDIServicePoint::BleedScrew);
	if (!Why.IsEmpty()) return Why;
	if (!DeadIronFix::SetBleed(*S, *F, bOpen)) return FString();
	HostPublish();
	return bOpen ? TEXT("The bleed screw cracked open") : TEXT("The bleed screw done up");
}

FString UDIFixComponent::HostOilStop()
{
	if (!F) return FString();
	const FString Why = Reachable(EDIServicePoint::StopLever);
	if (!Why.IsEmpty()) return Why;
	DeadIronFix::OilStopLever(*F);
	HostPublish();
	return TEXT("Penetrating oil on the stop lever's pivot");
}

FString UDIFixComponent::HostWorkStop(float Amount)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K) return FString();
	const FString Why = Reachable(EDIServicePoint::StopLever);
	if (!Why.IsEmpty()) return Why;
	// (Seen working it: its drawn arm rocks on every machine, seized or free, Fix/DIHandLevers.)
	Seen.StopWorks++;
	if (!S->Systems.StopSeized)
	{
		HostPublish();
		return FString();
	}
	if (DeadIronFix::WorkStopLever(K->Spec, *S, *F, Amount))
	{
		HostPublish();
		return TEXT("It gives with a clunk, and moves");
	}
	HostPublish();
	return FString();
}

float UDIFixComponent::HostPour(ADIKitItem* Can, float Seconds)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K || !Can) return 0.f;
	const FName Kind = Can->Kind();
	const auto& Tl = K->Spec.Tools;
	const double Rate = Kind == TEXT("jerry") || Kind == TEXT("petrol") ? Tl.PourJerry : Kind == TEXT("water") ? Tl.PourWater : Kind == TEXT("engineOil") ? Tl.PourOil
		: Kind == TEXT("gearOil") ? Tl.PourGearOil : Kind == TEXT("brakeFluid") ? Tl.PourBrakeFluid : 0.0;
	const double Litres = FMath::Min(double(Can->Amount()), Rate * FMath::Clamp(double(Seconds), 0.0, 0.5));
	const double In = DeadIronFix::Pour(K->Spec, *S, *F, std::string(TCHAR_TO_UTF8(*Kind.ToString())), Litres);
	if (In > 0)
	{
		Can->HostSetAmount(Can->Amount() - float(In));
		HostPublish();
	}
	return float(In);
}

FString UDIFixComponent::HostBoosterOn(ADIKitItem* B)
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S || !F || !B) return FString();
	const FString Why = Reachable(EDIServicePoint::Terminals);
	if (!Why.IsEmpty()) return Why;
	if (BoosterItem) return TEXT("There's a booster on her already");
	if (!DeadIronFix::SetBooster(*S, *F, true)) return FString();
	// It stands on the ground by her locker, its leads on her terminals.
	FVector At;
	PointAt(EDIServicePoint::Locker, At);
	const FVector Side = (At - T->GetActorLocation()).GetSafeNormal2D();
	At += Side * 45.f;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBooster), false);
	Q.AddIgnoredActor(T);
	Q.AddIgnoredActor(B);
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 100), At - FVector(0, 0, 400), ECC_WorldStatic, Q)) At = Hit.ImpactPoint + FVector(0, 0, 16);
	B->HostFit(T, TEXT("terminals"), FTransform(FRotator(0.f, T->GetActorRotation().Yaw, 0.f), At));
	BoosterItem = B;
	HostPublish();
	return TEXT("The booster's clamps on her terminals");
}

ADIKitItem* UDIFixComponent::HostBoosterOff()
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	ADIKitItem* B = BoosterItem;
	BoosterItem = nullptr;
	if (S && F) DeadIronFix::SetBooster(*S, *F, false);
	HostPublish();
	return B;
}

FString UDIFixComponent::HostFitBatteries(ADIKitItem* Pair)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	if (!S || !F || !Pair) return FString();
	const FString Why = Reachable(EDIServicePoint::Terminals);
	if (!Why.IsEmpty()) return Why;
	// Her locker empty: any pair goes in, at its own charge.
	if (F->bBatteriesOut)
	{
		const double Charge = DeadIronFix::PairCharge(Pair->Amount());
		if (!DeadIronFix::PutBatteriesIn(*S, *F, Charge / 100.0)) return FString();
		Pair->Destroy();
		HostPublish();
		return FString::Printf(TEXT("The pair is in, the leads on: %.0f%% charged"), Charge);
	}
	// A pair worth fitting (the battery charger on the bench brings a flat one back: Sim/Fix/Charger.h).
	const double Have = DeadIronFix::PairCharge(Pair->Amount());
	if (Have < DeadIronFix::FitChargeMin)
		return FString::Printf(TEXT("This pair is only %.0f%% charged: charge it on the battery charger first"), Have);
	const double Old = FMath::Clamp(double(S->Systems.Charge), 0.0, 1.0) * 100.0;
	if (!DeadIronFix::FitBatteries(*S, *F)) return FString();
	// The charged pair is in; what is in their hands now is the pair that came out, as flat as it was
	// (0.11.0 and before: it vanished, and the charger had nothing to charge).
	Pair->HostSetAmount(float(DeadIronFix::PairAmount(Old)));
	HostPublish();
	return FString::Printf(TEXT("The charged pair is in, the leads on. The old pair is in your hands, %.0f%% charged: the battery charger on the bench brings it back"), Old);
}

ADIKitItem* UDIFixComponent::HostTakeBatteries(FString& Why)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	if (!S || !F) return nullptr;
	Why = Reachable(EDIServicePoint::Terminals);
	if (!Why.IsEmpty()) return nullptr;
	if (F->bBooster)
	{
		Why = TEXT("Take the booster's clamps off first");
		return nullptr;
	}
	if (F->bBatteriesOut)
	{
		Why = TEXT("Her battery locker is empty");
		return nullptr;
	}
	const double Was = DeadIronFix::TakeBatteriesOut(*S, *F);
	if (Was < 0) return nullptr;
	const FTransform At(FRotator::ZeroRotator, GetOwner()->GetActorLocation() + FVector(0, 0, 100));
	ADIKitItem* Pair = ADIKitItem::SpawnKind(GetWorld(), TEXT("batteries"), At, float(DeadIronFix::PairAmount(Was * 100.0)));
	if (!Pair)
	{
		DeadIronFix::PutBatteriesIn(*S, *F, Was);
		return nullptr;
	}
	HostPublish();
	return Pair;
}

FString UDIFixComponent::HostSetInjectors(bool bOpen)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K) return FString();
	const FString Why = Reachable(EDIServicePoint::Injectors);
	if (!Why.IsEmpty()) return Why;
	if (K->Spec.Truck && K->Spec.Truck->Engine.Petrol) return TEXT("A petrol engine: no injectors");
	if (!DeadIronFix::SetInjectors(K->Spec, *S, *F, bOpen)) return FString();
	HostPublish();
	return bOpen ? TEXT("Her injectors' pipe nuts cracked: turn her over to blow her through") : TEXT("Her injectors' pipe nuts done up");
}

FString UDIFixComponent::HostSetRadTap(bool bOpen)
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S || !F) return FString();
	const FString Why = Reachable(EDIServicePoint::RadTap);
	if (!Why.IsEmpty()) return Why;
	if (!DeadIronFix::SetRadTap(*S, *F, bOpen)) return FString();
	HostPublish();
	if (!bOpen) return TEXT("The radiator's drain tap shut");
	return S->Systems.Coolant > 0.01 ? TEXT("The radiator's drain tap open: her coolant runs out") : TEXT("The radiator's drain tap open: she's empty");
}

FString UDIFixComponent::HostBleedBrakes(float Seconds)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K) return FString();
	const FString Why = Reachable(EDIServicePoint::BleedNipple);
	if (!Why.IsEmpty()) return Why;
	const bool bHadAir = S->FaultIn("masterCylinder", "air") > 0.02;
	const DeadIronFix::EBrakeBleed B = DeadIronFix::BleedNipple(K->Spec, *S, FMath::Clamp(double(Seconds), 0.0, 0.5));
	Seen.BrakeBleed = uint8(B);
	Seen.BrakeBeats++;
	HostPublish();
	if (B == DeadIronFix::EBrakeBleed::Nothing) return TEXT("Nothing comes: her brake fluid reservoir is dry. Top it up first");
	return bHadAir && B == DeadIronFix::EBrakeBleed::Fluid ? TEXT("Clean fluid, no bubbles: her brakes are bled. Top up the reservoir") : FString();
}

bool UDIFixComponent::DrainAt(bool bOil, FVector& Out) const
{
	const ADITruck* T = Truck();
	const FDIKindFix* K = KindFix();
	if (!T || !K || !T->Sim()) return false;
	if (!bOil) return K->Works.bRadTap && PointAt(EDIServicePoint::RadTap, Out);
	if (!K->Works.bSump) return false;
	Out = T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(K->Works.SumpOut - T->Sim()->Kit().Com));
	return true;
}

FString UDIFixComponent::HostSetDrain(bool bOpen)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	if (!S || !F) return FString();
	const FString Why = Reachable(EDIServicePoint::DrainTap);
	if (!Why.IsEmpty()) return Why;
	if (!DeadIronFix::SetDrain(*S, *F, bOpen)) return FString();
	HostPublish();
	return bOpen ? TEXT("The bowl's drain tap open") : TEXT("The drain tap shut: bleed her, the line has drawn air");
}

FString UDIFixComponent::HostDryStarter(float Seconds)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K) return FString();
	const FString Why = Reachable(EDIServicePoint::Starter);
	if (!Why.IsEmpty()) return Why;
	const bool bWas = DeadIronFix::StarterDamp(*S) > 0;
	if (!DeadIronFix::DryStarter(K->Spec, *S, *F, FMath::Clamp(Seconds, 0.f, 0.5f))) return FString();
	HostPublish();
	return bWas && DeadIronFix::StarterDamp(*S) <= 0 ? TEXT("Her starter and dynamo dry") : FString();
}

FString UDIFixComponent::HostInflate(int32 Wheel, float Seconds)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K) return FString();
	if (!DeadIronFix::Inflate(K->Spec, *S, Wheel, Seconds)) return FString();
	HostPublish();
	return FString();
}

FString UDIFixComponent::HostDeflate(int32 Wheel, float Seconds)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K) return FString();
	if (!DeadIronFix::Deflate(K->Spec, *S, Wheel, Seconds)) return FString();
	HostPublish();
	return FString();
}

// (V3 M6, Docs/V3.md) The research workbook, its fault map and how the pilot arrives: read once from Data/V3.
namespace DIFixV3
{
struct FMech
{
	DeadIronV3::Research Research;
	DeadIronV3::FaultMap Map;
	DeadIronV3::Arrival Arrival;
	DeadIronV3::WreckStories Stories;   // (M9) Data/V3/wrecks.json
	bool bOk = false;
};
const FMech& Mech()
{
	static FMech M;
	static bool bRead = false;
	if (bRead) return M;
	bRead = true;
	const std::string Dir = TCHAR_TO_UTF8(*FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()));
	std::vector<std::string> Errors;
	DeadIronSim::Json Map, Arr, Wre;
	M.bOk = M.Research.Load(Dir, &Errors) && DeadIronSim::Json::ParseFile(Dir + "/Data/V3/fault_map.json", Map) && M.Map.Read(Map, M.Research, &Errors) &&
			DeadIronSim::Json::ParseFile(Dir + "/Data/V3/arrival.json", Arr);
	if (M.bOk) M.Arrival = DeadIronV3::ReadArrival(Arr, M.Map, &Errors);
	if (M.bOk && DeadIronSim::Json::ParseFile(Dir + "/Data/V3/wrecks.json", Wre)) M.Stories = DeadIronV3::ReadWreckStories(Wre, M.Research, &Errors);
	for (const std::string& E : Errors)
	{
		UE_LOG(LogDIFixTruck, Warning, TEXT("[DeadIron] v3 mech: %s"), UTF8_TO_TCHAR(E.c_str()));
	}
	UE_LOG(LogDIFixTruck, Log, TEXT("[DeadIron] v3 mech: %s"), M.bOk ? TEXT("research, fault map and arrival read") : TEXT("not read: the pilot arrives as its base kind would"));
	return M;
}
} // namespace DIFixV3

// (M9) A wreck's story from its deal's luck, mixed so it doesn't follow the luck's other uses (a tree across it ...).
static double StoryLuck(uint32 Luck)
{
	uint32 H = (Luck ^ 0x9e3779b9u) * 2654435761u;
	H ^= H >> 15;
	H *= 2246822519u;
	H ^= H >> 13;
	return double(H) / 4294967296.0;
}

FString UDIFixComponent::HostDeal(const FString& InCondition)
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	UDIFixSubsystem* Sub = UDIFixSubsystem::Get(this);
	if (!S || !F || !K || !Sub) return TEXT("not ready");
	FString C = InCondition;
	// A won't-run (random): one of the faults that stop her starting that her kind can have (D3: the engine's too,
	// not only Dead Iron's yard three; Sim/Fix PickCondition, Docs/EngineFaults.md).
	if (C.IsEmpty() || C == TEXT("random"))
		C = UTF8_TO_TCHAR(DeadIronFix::PickCondition("random", K->Spec.Truck ? *K->Spec.Truck : T->Sim()->Spec(), [Sub]() { return Sub->Random(); }).c_str());
	if (!DeadIronFix::ConditionFits(std::string(TCHAR_TO_UTF8(*C)), K->Spec.Truck ? *K->Spec.Truck : T->Sim()->Spec()))
		return FString::Printf(TEXT("can't be found '%s' (not a condition her kind can have yet)"), *C);
	if (BoosterItem)
		if (ADIKitItem* B = HostBoosterOff()) B->HostDrop();
	ResetHealthy(*S);
	DeadIronFix::DealCondition(*S, *F, K->Spec, std::string(TCHAR_TO_UTF8(*C)), [Sub]() { return Sub->Random(); });
	// (Docs/RunningGear.md "Dealt by age") An old truck has picked up running gear faults besides.
	DeadIronFix::DealGearWear(*S, *F, K->Spec, DeadIronFix::ConditionAge(std::string(TCHAR_TO_UTF8(*C))), [Sub]() { return Sub->Random(); });
	// (V3 M6) The pilot, its mech switch on, is found with more than its condition's fault: extra faults from the
	// research, each the game's own, so the player has several to tell apart (Sim/V3/Arrival, Data/V3/arrival.json).
	if (const DeadIronV3::Variant* V = T->Pilot(); V && V->bMech && C != TEXT("healthy") && DIFixV3::Mech().bOk)
	{
		const std::string Cs = TCHAR_TO_UTF8(*C);
		const bool bRunner = DeadIronFix::ConditionFaults(Cs).empty();
		const DeadIronSim::VehicleSpec& Kind = K->Spec.Truck ? *K->Spec.Truck : T->Sim()->Spec();
		const auto Fits = [&Kind](const std::string& G) { const DeadIronFix::FaultDef* D = DeadIronFix::FaultById(G); return D && D->bModelled && DeadIronFix::FaultApplies(*D, Kind); };
		const auto Rnd = [Sub]() { return Sub->Random(); };
		const std::vector<std::string> Has = DeadIronFix::FaultsOf(*S, *F, K->Spec);
		// (M9) A rumoured wreck: its story's faults (the workbook's wreck profiles, by how it lies), not random ones.
		const DeadIronV3::Wreck* Story = WreckLie.IsEmpty() ? nullptr
			: DeadIronV3::PickWreck(DIFixV3::Mech().Stories, DIFixV3::Mech().Research, TCHAR_TO_UTF8(*WreckLie), StoryLuck(WreckLuck));
		WreckStory = Story ? FString(UTF8_TO_TCHAR(Story->History.c_str())) : FString();
		const std::vector<std::string> Extra = Story ? DeadIronV3::WreckFaults(DIFixV3::Mech().Stories, *Story, DIFixV3::Mech().Map, Has, Fits, Rnd)
													 : DeadIronV3::PickArrival(DIFixV3::Mech().Arrival, DIFixV3::Mech().Map, bRunner, Has, Fits, Rnd);
		if (Story)
		{
			UE_LOG(LogDIFixTruck, Log, TEXT("[DeadIron] v3 wreck %s: story %s (%s)"), *T->GetName(), UTF8_TO_TCHAR(Story->Id.c_str()), *WreckStory);
		}
		for (const std::string& G : Extra)
			if (const DeadIronFix::FaultDef* D = DeadIronFix::FaultById(G)) D->Deal(*S, *F, K->Spec, [Sub]() { return Sub->Random(); });
	}
	Condition = C;
	HostPublish();
	return FString::Printf(TEXT("found '%s': %s"), *C, *HostFaultsText());
}

TArray<FString> UDIFixComponent::HostFaults() const
{
	TArray<FString> Out;
	const ADITruck* T = Truck();
	const DeadIronSim::TruckState* S = T ? const_cast<ADITruck*>(T)->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K) return Out;
	for (const std::string& Id : DeadIronFix::FaultsOf(*S, *F, K->Spec)) Out.Add(UTF8_TO_TCHAR(Id.c_str()));
	return Out;
}

FString UDIFixComponent::HostFaultsText() const
{
	const TArray<FString> L = HostFaults();
	return L.Num() ? FString::Join(L, TEXT(", ")) : FString(TEXT("nothing"));
}

// ---- every machine ----

void UDIFixComponent::OnRep_Seen()
{
	if (Seen.Strokes != StrokesHeard)
	{
		// A stroke of the primer, and what came out at an open bleed screw, computed as Dead Iron makes them
		// (truckAudio.ts prime, spit); the recorded stand-ins only where the computed voice isn't there.
		StrokesHeard = Seen.Strokes;
		const EDIBleedSeen Out = Seen.bBleedOpen ? Seen.Bleed : EDIBleedSeen::Hard;
		if (Sound)
		{
			Sound->Shot(DeadIronSim::EShot::Prime);
			if (Out == EDIBleedSeen::Air) Sound->Shot(DeadIronSim::EShot::SpitAir);
			else if (Out == EDIBleedSeen::Froth) Sound->Shot(DeadIronSim::EShot::SpitFroth);
			else if (Out == EDIBleedSeen::Fuel) Sound->Shot(DeadIronSim::EShot::SpitFuel);
		}
		else if (Audio)
		{
			FVector At;
			if (PointAt(EDIServicePoint::Primer, At)) Audio->PlayPrime(At, Out);
		}
	}
}

void UDIFixComponent::OnEvents(int32 Events)
{
	if (Audio) Audio->OnTruckEvents(Events);
	if (Sound) Sound->OnTruckEvents(Events);
}

void UDIFixComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ADITruck* T = Truck();
	const FDIKindFix* K = KindFix();
	if (!T || !K) return;
	// (Her batteries out: her dynamo has nothing to charge.)
	if (F && F->bBatteriesOut)
		if (DeadIronSim::TruckState* S = const_cast<ADITruck*>(T)->SimState()) S->Systems.Charge = 0;
	// (The revs as the truck draws her: the host's own, a client's newest snapshot, 30 a second.)
	const float Rpm = FMath::Abs(T->ShownRpm());
	if (Audio && K->Spec.Truck) Audio->SetPetrol(K->Spec.Truck->Engine.Petrol);   // (her own running loops; a conversion swaps them)
	if (Audio) Audio->SetV3(T->Pilot() && T->Pilot()->bAudio);   // (Docs/V3.md: the V3 pilot's own recorded engine)
	// (11 Dec 2026: every kind's engine from the person's own recordings, Data/Sounds/Engines; the pilot keeps its own.)
	if (Audio) Audio->SetRecorded(T->Kind.ToString(), float(K->Spec.Truck ? K->Spec.Truck->Engine.MaxRpm : 2400.0));
	if (Audio)
	{
		// (15 Dec 2026) Her engine voice's seed, hers for life (ADITruck::VoiceSeed: the host's hash of her name, which a
		// save keeps her by; a client hears the same once it arrives), and how hard she pulls: the host's model torque
		// against her full torque at these revs; a client, the pedal while she is in gear.
		ADITruck* MT = const_cast<ADITruck*>(T);
		if (MT->VoiceSeed == 0 && MT->HasAuthority()) MT->VoiceSeed = int32(GetTypeHash(MT->GetName()) | 1u);
		const uint32 VSeed = MT->VoiceSeed ? uint32(MT->VoiceSeed) : (GetTypeHash(MT->GetName()) | 1u);
		float VLoad = 0.f;
		if (const DeadIronSim::TruckState* S = T->SimState(); S && K->Spec.Truck)
		{
			const double Full = DeadIronSim::FullTorqueOf(*K->Spec.Truck, FMath::Max(double(Rpm), 1.0));
			VLoad = S->Engine.Engaged && Full > 1.0 ? float(FMath::Clamp(S->Engine.Torque / Full, 0.0, 1.0)) : 0.f;
		}
		else
			VLoad = T->ShownControls().Gear != 0 ? FMath::Clamp(Seen.Rack, 0.f, 1.f) : 0.f;
		Audio->SetVoice(VSeed, VLoad);
	}
	if (Audio) Audio->Feed(Rpm, Seen.Rack, T->ShownCranking(), T->ShownRunning(), Seen.Rough, Seen.Temp, float(K->Spec.Truck ? K->Spec.Truck->Engine.IdleRpm : 560.0), DeltaTime);
	// (After her voice: a beat it drops is the cough her exhaust shows, 10 Dec 2026.)
	if (Smoke) Smoke->Feed(ExhaustFeed(Rpm), DeltaTime);
	if (Sound) Sound->Feed(T, Seen, Audio, DeltaTime);
	// Her driver's own machine: what the start hint goes by.
	const bool bDriven = T->IsLocallyControlled();
	if (bDriven && !bWasDriven)
	{
		bRanSinceBoarded = false;
		CrankedFor = 0.f;
		DrivenCm = 0.f;
		LastAt = T->GetActorLocation();
	}
	bWasDriven = bDriven;
	if (bDriven)
	{
		if (T->ShownRunning())
		{
			bRanSinceBoarded = true;
			CrankedFor = 0.f;
			DrivenCm += float(FVector::Dist2D(T->GetActorLocation(), LastAt));
		}
		else if (T->ShownCranking()) CrankedFor += DeltaTime;
		LastAt = T->GetActorLocation();
	}
}

DeadIronFix::HerLook UDIFixComponent::HerFaultsLook() const
{
	DeadIronFix::HerLook Her;
	if (const ADITruck* T = Truck())
	{
		Her.Name = TCHAR_TO_UTF8(*FName::NameToDisplayString(T->Kind.ToString(), false));
		Her.bMasterOff = !T->ShownControls().bMaster;
		Her.bStopPulled = T->ShownControls().bStop;
		Her.bRunning = T->ShownRunning();
		const FDIKindFix* K = KindFix();
		Her.bPetrol = K && K->Spec.Truck && K->Spec.Truck->Engine.Petrol;
	}
	for (const FName& Id : Seen.Faults) Her.Faults.push_back(TCHAR_TO_UTF8(*Id.ToString()));
	Her.Water = Seen.Water;
	Her.Oil = Seen.OilMark;
	return Her;
}

bool UDIFixComponent::HerTrouble() const { return DeadIronFix::HasTrouble(HerFaultsLook()); }

FString UDIFixComponent::HerTopicText() const { return UTF8_TO_TCHAR(DeadIronFix::HerFaultsTopic(HerFaultsLook()).c_str()); }

FString UDIFixComponent::StartHint() const
{
	const ADITruck* T = Truck();
	if (!T) return FString();
	const FDITruckControls& C = T->ShownControls();
	auto Key = [](EDIKey K) { return FDIPrompts::Key(K); };   // (its key or pad button, as used: UI/DIPrompts)
	if (!T->ShownRunning())
	{
		if (CrankedFor > 6.f)
			return FString::Printf(TEXT("She turns over but won't fire: something is wrong with her. %s gets out; open her bonnet and find out why (%s: What's wrong with her?)"),
				*Key(EDIKey::Leave), *Key(EDIKey::Help));
		if (!C.bMaster) return FString::Printf(TEXT("To start her: %s turns the master switch on"), *Key(EDIKey::Master));
		// (A petrol engine, the Scout: her stop knob is her choke, wanted out from cold. Docs/SparkPlugs.md.)
		const FDIKindFix* K = KindFix();
		const bool bPetrol = K && K->Spec.Truck && K->Spec.Truck->Engine.Petrol;
		if (bPetrol && !C.bStop && !bRanSinceBoarded) return FString::Printf(TEXT("A petrol engine: from cold, %s pulls her choke out, then hold %s until she fires"), *Key(EDIKey::Stop), *Key(EDIKey::Starter));
		if (!bPetrol && C.bStop) return FString::Printf(TEXT("The stop knob is pulled out: %s pushes it in"), *Key(EDIKey::Stop));
		if (T->ShownCranking()) return FString::Printf(TEXT("Keep holding %s until she fires"), *Key(EDIKey::Starter));
		if (bRanSinceBoarded) return FString::Printf(TEXT("She has stopped. Hold %s to start her again"), *Key(EDIKey::Starter));
		return FString::Printf(TEXT("Hold %s (the starter) until she fires"), *Key(EDIKey::Starter));
	}
	// Running: until she has gone a few metres, how to drive off.
	if (DrivenCm > 2000.f) return FString();
	{
		const FDIKindFix* K = KindFix();
		if (K && K->Spec.Truck && K->Spec.Truck->Engine.Petrol && C.bStop)
			return FString::Printf(TEXT("She's running on her choke: once she's warm (a few seconds) %s pushes it in"), *Key(EDIKey::Stop));
	}
	if (C.Gear == 0)
		return FString::Printf(TEXT("She's running. %s: first gear   %s: throttle   %s: steer"), *Key(EDIKey::GearUp), *Key(EDIKey::Throttle), *FString(TEXT("{Steer}")));
	if (C.bHandbrake) return FString::Printf(TEXT("%s lets the handbrake off"), *Key(EDIKey::Handbrake));
	return FString::Printf(TEXT("%s: throttle   %s: brake   %s / %s: gears   %s: all the controls"), *Key(EDIKey::Throttle), *Key(EDIKey::Brake), *Key(EDIKey::GearUp), *Key(EDIKey::GearDown), *Key(EDIKey::Help));
}

void UDIFixComponent::DrawDials(AHUD* Hud, UCanvas* Canvas)
{
	const ADITruck* T = Truck();
	if (!Hud || !Canvas || !T || Hud->GetOwningPawn() != T) return;
	// (Her dials are in her cab and on the centred driving panel: Dash/DIDashSubsystem.)
	// The next step, big and plain, in the band above the hot bar.
	const FString Hint = StartHint();
	if (!Hint.IsEmpty()) FDIPrompts::Add(Hint, FColor(255, 240, 190));
}
