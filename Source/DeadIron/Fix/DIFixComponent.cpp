#include "Fix/DIFixComponent.h"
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
#include "Exhaust/DIExhaustComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitItem.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Exhaust/Exhaust.h"
#include "Sim/Fix/Faults.h"
#include "Sim/Fix/Service.h"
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

// The yard's three starting faults (Dead Iron's first slice).
const TCHAR* YardConditions[] = {TEXT("batteries"), TEXT("fuel"), TEXT("stop")};

bool UnderBonnet(EDIServicePoint P)
{
	return P == EDIServicePoint::RadCap || P == EDIServicePoint::OilCap || P == EDIServicePoint::Dipstick || P == EDIServicePoint::BleedScrew ||
		   P == EDIServicePoint::Primer || P == EDIServicePoint::StopLever || P == EDIServicePoint::Injectors || P == EDIServicePoint::DrainTap ||
		   P == EDIServicePoint::Starter;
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

void Circle(UCanvas* C, const FVector2D& At, float R, const FLinearColor& Col, float Thick = 2.f)
{
	const int32 N = 32;
	for (int32 i = 0; i < N; i++)
	{
		const float A0 = 2.f * PI * i / N, A1 = 2.f * PI * (i + 1) / N;
		FCanvasLineItem L(At + FVector2D(FMath::Cos(A0), FMath::Sin(A0)) * R, At + FVector2D(FMath::Cos(A1), FMath::Sin(A1)) * R);
		L.SetColor(Col);
		L.LineThickness = Thick;
		C->DrawItem(L);
	}
}

// A dial: its needle from Lo (at 7 o'clock) to Hi (at 5 o'clock) across 270 degrees.
void Dial(UCanvas* C, UFont* F, const FVector2D& At, float R, float Value, float Lo, float Hi, const FString& Label, const FString& Read, float RedFrom = -1.f)
{
	FCanvasTileItem Face(At - FVector2D(R, R), FVector2D(2 * R, 2 * R), FLinearColor(0.02f, 0.02f, 0.02f, 0.75f));
	Face.BlendMode = SE_BLEND_Translucent;
	C->DrawItem(Face);
	Circle(C, At, R, FLinearColor(0.75f, 0.75f, 0.7f));
	for (int32 i = 0; i <= 10; i++)
	{
		const float Share = i / 10.f;
		const float A = FMath::DegreesToRadians(135.f + 270.f * Share);
		const FVector2D D(FMath::Cos(A), FMath::Sin(A));
		FCanvasLineItem Tick(At + D * (R * 0.82f), At + D * (R * 0.95f));
		const bool bRed = RedFrom >= 0.f && Lo + (Hi - Lo) * Share >= RedFrom;
		Tick.SetColor(bRed ? FLinearColor(0.9f, 0.15f, 0.1f) : FLinearColor(0.8f, 0.8f, 0.75f));
		C->DrawItem(Tick);
	}
	const float Share = FMath::Clamp((Value - Lo) / FMath::Max(1e-3f, Hi - Lo), 0.f, 1.f);
	const float A = FMath::DegreesToRadians(135.f + 270.f * Share);
	FCanvasLineItem Needle(At, At + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (R * 0.8f));
	Needle.SetColor(FLinearColor(1.f, 0.55f, 0.15f));
	Needle.LineThickness = 2.5f;
	C->DrawItem(Needle);
	float W = 0, H = 0;
	C->StrLen(F, Label, W, H);
	C->SetDrawColor(FColor(220, 220, 210));
	C->DrawText(F, Label, At.X - W * 0.5f, At.Y + R * 0.35f);
	if (!Read.IsEmpty())
	{
		C->StrLen(F, Read, W, H);
		C->DrawText(F, Read, At.X - W * 0.5f, At.Y + R + 2.f);
	}
}

void Lamp(UCanvas* C, const FVector2D& At, bool bLit, const FLinearColor& On)
{
	FCanvasTileItem T(At - FVector2D(6, 6), FVector2D(12, 12), bLit ? On : FLinearColor(0.08f, 0.08f, 0.08f, 0.8f));
	T.BlendMode = SE_BLEND_Translucent;
	C->DrawItem(T);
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
	}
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
	// (Her starter: on her own starter part where she has one drawn.)
	if (P == EDIServicePoint::Starter)
		if (const UStaticMeshComponent* M = T->PartMesh(TEXT("starter")))
			if (ADITruck::PartShown(M))
			{
				Out = M->Bounds.Origin;
				return true;
			}
	const V3 D = K->Works.Points[int32(P)] - T->Sim()->Kit().Com;
	Out = T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(D));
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
	E.Out = T->GetActorUpVector();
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
		if (TD && TD->IsGone(TEXT("engine"))) return TEXT("Her engine is out");
		if (P == EDIServicePoint::RadCap && TD && TD->IsGone(TEXT("radiator"))) return TEXT("Her radiator is off");
		// (Her engine's fittings are parts that come off: Tools/vehicles/ancillaries.py.)
		if ((P == EDIServicePoint::BleedScrew || P == EDIServicePoint::DrainTap) && TD && TD->IsGone(TEXT("fuelFilter"))) return TEXT("Her fuel filter is off");
		if (P == EDIServicePoint::Primer && TD && TD->IsGone(TEXT("fuelPump"))) return TEXT("Her lift pump is off");
		if (P == EDIServicePoint::StopLever && TD && TD->IsGone(TEXT("injection"))) return TEXT("Her injection pump is off");
	}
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
	V.bBleedOpen = S->Systems.BleedOpen;
	V.bStopWet = F->bStopOiled;
	V.bBonnetOpen = F->bBonnetOpen;
	V.StopLever = FMath::RoundToFloat(float(S->Systems.StopLever) * 50.f) / 50.f;
	V.Volts = FMath::RoundToFloat(float(DeadIronFix::MultimeterVolts(*S)) * 20.f) / 20.f;
	const DeadIronFix::Gauges G = DeadIronFix::GaugeReadings(K->Spec, *S, *F);
	V.GaugeOil = FMath::RoundToFloat(float(G.Oil) * 20.f) / 20.f;
	V.GaugeWater = FMath::RoundToFloat(float(G.Coolant) * 2.f) / 2.f;
	V.GaugeVolts = FMath::RoundToFloat(float(G.Volts) * 10.f) / 10.f;
	V.GaugeFuel = FMath::RoundToFloat(float(G.Fuel) * 100.f) / 100.f;
	V.Lamps = (G.LampOil ? 1 : 0) | (G.LampTemp ? 2 : 0) | (G.LampCharge ? 4 : 0);
	V.Rpm = FMath::RoundToFloat(float(std::fabs(S->Engine.Rpm)));
	V.Rack = FMath::RoundToFloat(float(S->Engine.Fuel) * 50.f) / 50.f;
	V.bRunning = S->Engine.Running;
	V.bCranking = S->Engine.Cranking;
	V.Rough = FMath::RoundToFloat(float(S->Engine.Rough) * 20.f) / 20.f;
	V.Temp = FMath::RoundToFloat(float(S->Systems.Temp));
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
	V.Tyres.SetNum(int32(S->Wheels.size()));
	for (int32 i = 0; i < V.Tyres.Num(); i++) V.Tyres[i] = FMath::RoundToFloat(float(S->Wheels[size_t(i)].Pressure) * 100.f) / 100.f;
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
	case EDIServicePoint::Locker: return bOpen ? TEXT("The battery locker's lid up") : TEXT("The locker shut");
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
	if (!S->Systems.StopSeized) return FString();
	if (DeadIronFix::WorkStopLever(K->Spec, *S, *F, Amount))
	{
		HostPublish();
		return TEXT("It gives with a clunk, and moves");
	}
	return FString();
}

float UDIFixComponent::HostPour(ADIKitItem* Can, float Seconds)
{
	DeadIronSim::TruckState* S = Truck() ? Truck()->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	if (!S || !F || !K || !Can) return 0.f;
	const FName Kind = Can->Kind();
	const auto& Tl = K->Spec.Tools;
	const double Rate = Kind == TEXT("jerry") ? Tl.PourJerry : Kind == TEXT("water") ? Tl.PourWater : Kind == TEXT("engineOil") ? Tl.PourOil : 0.0;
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
	if (!DeadIronFix::FitBatteries(*S, *F)) return FString();
	// (The old pair out and the charged one in: it is hers now.)
	Pair->Destroy();
	HostPublish();
	return TEXT("The old pair out, the charged pair in, the leads on");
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

FString UDIFixComponent::HostDeal(const FString& InCondition)
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	const FDIKindFix* K = KindFix();
	UDIFixSubsystem* Sub = UDIFixSubsystem::Get(this);
	if (!S || !F || !K || !Sub) return TEXT("not ready");
	FString C = InCondition;
	if (C.IsEmpty() || C == TEXT("random")) C = YardConditions[FMath::Clamp(int32(Sub->Random() * 3.0), 0, 2)];
	if (!DeadIronFix::ConditionFits(std::string(TCHAR_TO_UTF8(*C)), K->Spec.Truck ? *K->Spec.Truck : T->Sim()->Spec()))
		return FString::Printf(TEXT("can't be found '%s' (not a condition her kind can have yet)"), *C);
	if (BoosterItem)
		if (ADIKitItem* B = HostBoosterOff()) B->HostDrop();
	ResetHealthy(*S);
	DeadIronFix::DealCondition(*S, *F, K->Spec, std::string(TCHAR_TO_UTF8(*C)), [Sub]() { return Sub->Random(); });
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
	// (The revs as the truck draws her: the host's own, a client's newest snapshot, 30 a second.)
	const float Rpm = FMath::Abs(T->ShownRpm());
	if (Smoke) Smoke->Feed(ExhaustFeed(Rpm), DeltaTime);
	if (Audio) Audio->Feed(Rpm, Seen.Rack, T->ShownCranking(), T->ShownRunning(), Seen.Rough, Seen.Temp, float(K->Spec.Truck ? K->Spec.Truck->Engine.IdleRpm : 560.0), DeltaTime);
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

FString UDIFixComponent::StartHint() const
{
	const ADITruck* T = Truck();
	if (!T) return FString();
	const FDITruckControls& C = T->ShownControls();
	auto Key = [](EDIKey K) { return FDIPrompts::Key(K); };   // (its key or pad button, as used: UI/DIPrompts)
	if (!T->ShownRunning())
	{
		if (CrankedFor > 6.f)
			return FString::Printf(TEXT("She turns over but won't fire: something is wrong with her. %s gets out; open her bonnet and find out why (%s: Why won't she start?)"),
				*Key(EDIKey::Leave), *Key(EDIKey::Help));
		if (!C.bMaster) return FString::Printf(TEXT("To start her: %s turns the master switch on"), *Key(EDIKey::Master));
		if (C.bStop) return FString::Printf(TEXT("The stop knob is pulled out: %s pushes it in"), *Key(EDIKey::Stop));
		if (T->ShownCranking()) return FString::Printf(TEXT("Keep holding %s until she fires"), *Key(EDIKey::Starter));
		if (bRanSinceBoarded) return FString::Printf(TEXT("She has stopped. Hold %s to start her again"), *Key(EDIKey::Starter));
		return FString::Printf(TEXT("Hold %s (the starter) until she fires"), *Key(EDIKey::Starter));
	}
	// Running: until she has gone a few metres, how to drive off.
	if (DrivenCm > 2000.f) return FString();
	if (C.Gear == 0)
		return FString::Printf(TEXT("She's running. %s: first gear   %s: throttle   %s: steer"), *Key(EDIKey::GearUp), *Key(EDIKey::Throttle), *FString(TEXT("{Steer}")));
	if (C.bHandbrake) return FString::Printf(TEXT("%s lets the handbrake off"), *Key(EDIKey::Handbrake));
	return FString::Printf(TEXT("%s: throttle   %s: brake   %s / %s: gears   %s: all the controls"), *Key(EDIKey::Throttle), *Key(EDIKey::Brake), *Key(EDIKey::GearUp), *Key(EDIKey::GearDown), *Key(EDIKey::Help));
}

void UDIFixComponent::DrawDials(AHUD* Hud, UCanvas* Canvas)
{
	const ADITruck* T = Truck();
	if (!Hud || !Canvas || !T || Hud->GetOwningPawn() != T) return;
	UFont* Small = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!Small) return;
	// Her dash, bottom left: oil pressure, water, volts, fuel, and the rev counter, larger; the three lamps over them.
	const float R = 46.f;
	const FVector2D Base(30.f + R, Canvas->ClipY - 150.f);
	const FDIFixView& V = Seen;
	const bool bMaster = T->ShownControls().bMaster;
	Dial(Canvas, Small, Base, R, V.GaugeOil, 0.f, 6.f, TEXT("OIL"), FString());
	Dial(Canvas, Small, Base + FVector2D(2.3f * R, 0.f), R, V.GaugeWater, 40.f, 120.f, TEXT("WATER"), FString(), 100.f);
	Dial(Canvas, Small, Base + FVector2D(4.6f * R, 0.f), R, V.GaugeVolts, 16.f, 32.f, TEXT("VOLTS"), FString());
	Dial(Canvas, Small, Base + FVector2D(6.9f * R, 0.f), R, V.GaugeFuel, 0.f, 1.f, TEXT("FUEL"), FString());
	Dial(Canvas, Small, Base + FVector2D(9.6f * R, -0.3f * R), R * 1.5f, FMath::Abs(T->ShownRpm()), 0.f, 3000.f, TEXT("RPM x100"), FString(), 2550.f);
	const float Ly = Base.Y - R - 14.f;
	Lamp(Canvas, FVector2D(Base.X, Ly), bMaster && (V.Lamps & 1), FLinearColor(1.f, 0.6f, 0.05f));
	Lamp(Canvas, FVector2D(Base.X + 2.3f * R, Ly), bMaster && (V.Lamps & 2), FLinearColor(1.f, 0.1f, 0.05f));
	Lamp(Canvas, FVector2D(Base.X + 4.6f * R, Ly), bMaster && (V.Lamps & 4), FLinearColor(1.f, 0.1f, 0.05f));
	const FDITruckControls& C = T->ShownControls();
	Canvas->SetDrawColor(FColor(220, 220, 210));
	Canvas->DrawText(Small, FDIPrompts::Resolve(FString::Printf(TEXT("MASTER %s (%s)    STOP %s (%s)    START: hold %s    GEAR %s    HANDBRAKE %s (%s)"),
		C.bMaster ? TEXT("ON") : TEXT("off"), *FDIPrompts::Key(EDIKey::Master), C.bStop ? TEXT("pulled") : TEXT("in"), *FDIPrompts::Key(EDIKey::Stop), *FDIPrompts::Key(EDIKey::Starter),
		C.Gear < 0 ? TEXT("R") : C.Gear == 0 ? TEXT("N") : *FString::FromInt(C.Gear), C.bHandbrake ? TEXT("on") : TEXT("off"), *FDIPrompts::Key(EDIKey::Handbrake))),
		Base.X - R, Base.Y + R + 22.f);
	// The next step, big and plain, in the band above the hot bar.
	const FString Hint = StartHint();
	if (!Hint.IsEmpty()) FDIPrompts::Add(Hint, FColor(255, 240, 190));
}
