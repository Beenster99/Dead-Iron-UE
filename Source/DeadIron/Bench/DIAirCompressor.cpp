#include "Bench/DIAirCompressor.h"

#include "Bench/Air.h"
#include "Bench/DIPartsWasher.h"
#include "Bench/DITyreChanger.h"
#include "Sim/Bench/Tyres.h"
#include "Physics/DIRope.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DIKeys.h"
#include "Game/DISoundReach.h"
#include "Gear/DIGearSubsystem.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Lights/DIWorkPower.h"
#include "Lights/Power.h"
#include "Look/DIFittings.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UI/DIPrompts.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DISprayJob.h"
#include "Workshop/DIWorkshopHands.h"

const FName ADIAirCompressor::PlugBusyName(TEXT("compressor plug"));
const FName ADIAirCompressor::HoseBusyName(TEXT("air hose"));
const FName UDIBenchHands::Claim(TEXT("compressor"));

namespace DIAirCompressorDetail
{
const TCHAR* UpgradeId = TEXT("compressor");
const TCHAR* ReelUpgrade = TEXT("impact_wrench");
// Its kit points (Data/Upgrades/Models/kit_points.json air_compressor: cm, x across, y up, z out of its front).
const FVector SwitchK(-19.5, 53.5, 0.0);
const FVector CouplerK[2] = {FVector(-21.5, 43.5, 15.0), FVector(-14.5, 43.5, 15.0)};
const FVector PlugK(20.0, 44.0, -11.0);
const FVector HandleK(-47.0, 98.0, 0.0);
const FVector MiddleK(0.0, 45.0, 0.0);
// The reel's own points (Tools/upgrades/make_upgrade_models.py impact_reel, m: x, y up, z off the wall) in cm.
const FVector ReelOutK(10.0, 36.0, 20.0);
const FVector ReelRestK(-10.0, 20.5, 17.0);
constexpr double HoseCm = ADIAirCompressor::HoseReachCm;   // the reel's air hose: 10 m

FVector Kit(const FVector& K) { return FVector(K.X, K.Z, K.Y); }
FRotator ViewOf(const APawn* P)
{
	if (!P) return FRotator::ZeroRotator;
	return P->GetController() ? P->GetController()->GetControlRotation() : P->GetBaseAimRotation();
}
FVector InHand(const APawn* P, double Right)
{
	const FRotator View = ViewOf(P);
	const FVector R = FRotationMatrix(FRotator(0.f, View.Yaw, 0.f)).GetUnitAxis(EAxis::Y);
	return P->GetPawnViewLocation() + View.Vector() * 42.0 + R * Right - FVector(0, 0, 24);
}
} // namespace DIAirCompressorDetail
using namespace DIAirCompressorDetail;

ADIAirCompressor::ADIAirCompressor()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	const auto Loose = [this](UPrimitiveComponent* C) {
		C->SetupAttachment(Root);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
	};
	Plug = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plug"));
	Loose(Plug);
	// (Chaos ropes, Physics/DIRope: they lie on the floor and over things. Docs/Physics.md.)
	Lead = CreateDefaultSubobject<UDIRopeComponent>(TEXT("Lead"));
	Lead->SetupAttachment(Root);
	Lead->Init(TEXT("powerLead"), 1600.f);
	// The air hose's end: a brass male coupling plug on a crimped hose tail (Tools/fittings airlinePlug: its origin on
	// its shoulder, its probe down its -z into a coupler, the hose on at its "Hose" socket up its z).
	HoseTip = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HoseTip"));
	Loose(HoseTip);
	HoseTip->SetUsingAbsoluteScale(true);
	AirLine = CreateDefaultSubobject<UDIRopeComponent>(TEXT("AirLine"));
	AirLine->SetupAttachment(Root);
	AirLine->Init(TEXT("airHose"), float(HoseCm) + 100.f);
	Dial = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Dial"));
	Dial->SetupAttachment(Root);
	Dial->SetUsingAbsoluteLocation(true);
	Dial->SetUsingAbsoluteRotation(true);
	Dial->SetHorizontalAlignment(EHTA_Center);
	Dial->SetVerticalAlignment(EVRTA_TextCenter);
	Dial->SetWorldSize(3.0f);
	Dial->SetTextRenderColor(FColor(235, 235, 225));
	Dial->SetCastShadow(false);
	Dial->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dial->SetMobility(EComponentMobility::Movable);
}

void ADIAirCompressor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIAirCompressor, bPowered);
	DOREPLIFETIME(ADIAirCompressor, Feed);
	DOREPLIFETIME(ADIAirCompressor, PlugState);
	DOREPLIFETIME(ADIAirCompressor, PlugHand);
	DOREPLIFETIME(ADIAirCompressor, PlugWall);
	DOREPLIFETIME(ADIAirCompressor, PlugGen);
	DOREPLIFETIME(ADIAirCompressor, PlugHole);
	DOREPLIFETIME(ADIAirCompressor, bOn);
	DOREPLIFETIME(ADIAirCompressor, bMotor);
	DOREPLIFETIME(ADIAirCompressor, TankBar);
	DOREPLIFETIME(ADIAirCompressor, HoseState);
	DOREPLIFETIME(ADIAirCompressor, HoseHand);
	DOREPLIFETIME(ADIAirCompressor, HoseCoupler);
}

ADIAirCompressor* ADIAirCompressor::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIAirCompressor> It(W); It; ++It) return *It;
	return nullptr;
}

ADIAirCompressor* ADIAirCompressor::HostEnsure(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client) return nullptr;
	if (ADIAirCompressor* Have = Find(World)) return Have;
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(World);
	if (!Up || Up->PropsOf(UpgradeId).Num() == 0) return nullptr;
	ADIAirCompressor* C = World->SpawnActor<ADIAirCompressor>(ADIAirCompressor::StaticClass(), FTransform::Identity);
	if (C) { UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] compressor: its plug, switch and couplers are on its prop")); }
	return C;
}

bool ADIAirCompressor::AirFor(const UObject* WorldContext, const FString& By)
{
	const ADIAirCompressor* C = Find(WorldContext);
	if (!C || !C->IsInUse() || !C->HasAir()) return false;
	if (By == ReelUpgrade) return C->HoseState == EDIAirHose::Tool || C->HoseState == EDIAirHose::Coupler;
	return true;
}

AActor* ADIAirCompressor::Prop() const
{
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this);
	if (!Up || !Up->Owns(UpgradeId)) return nullptr;
	if (!PropFound.IsValid())
	{
		const TArray<AActor*> Props = Up->PropsOf(UpgradeId);
		PropFound = Props.Num() > 0 ? Props[0] : nullptr;
	}
	return PropFound.Get();
}

AActor* ADIAirCompressor::Reel() const
{
	UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(this);
	if (!Up || !Up->Owns(ReelUpgrade)) return nullptr;
	if (!ReelFound.IsValid())
	{
		const TArray<AActor*> Props = Up->PropsOf(ReelUpgrade);
		ReelFound = Props.Num() > 0 ? Props[0] : nullptr;
	}
	return ReelFound.Get();
}

bool ADIAirCompressor::IsInUse() const
{
	const AActor* P = Prop();
	return P && !P->IsHidden();
}

FVector ADIAirCompressor::OnProp(const FVector& K) const
{
	const AActor* P = Prop();
	return P ? P->GetActorTransform().TransformPosition(Kit(K)) : GetActorLocation();
}

FVector ADIAirCompressor::SwitchAt() const { return OnProp(SwitchK); }
FVector ADIAirCompressor::CouplerAt(int32 I) const { return OnProp(CouplerK[FMath::Clamp(I, 0, 1)]); }
FVector ADIAirCompressor::Middle() const { return OnProp(MiddleK); }

FVector ADIAirCompressor::ReelOut() const
{
	const AActor* R = Reel();
	return R ? R->GetActorTransform().TransformPosition(Kit(ReelOutK)) : OnProp(HandleK);
}

FVector ADIAirCompressor::HoseEnd() const
{
	if (HoseState == EDIAirHose::Hand && IsValid(HoseHand)) return InHand(HoseHand, -14.0);
	if (HoseState == EDIAirHose::Coupler) return CouplerAt(HoseCoupler);
	if (HoseState == EDIAirHose::Tool && IsValid(HoseHand)) return WrenchNipple(HoseHand);
	const AActor* R = Reel();
	return R ? R->GetActorTransform().TransformPosition(Kit(ReelRestK)) : OnProp(HandleK);
}

bool ADIAirCompressor::HasAir() const { return TankBar >= float(DeadIronBench::Air::Works); }

void ADIAirCompressor::BeginPlay()
{
	Super::BeginPlay();
	if (UStaticMesh* PlugM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Lights/SM_DIPlug.SM_DIPlug"), nullptr, LOAD_NoWarn | LOAD_Quiet)) Plug->SetStaticMesh(PlugM);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lights/M_DILead.M_DILead"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		// (The mains lead only: the air hose keeps its own red rubber, Data/Physics/ropes.json "airHose".)
		Lead->SetLookMaterial(M);
	}
	if (UStaticMesh* PlugEnd = DIFittings::Mesh(TEXT("AirlinePlug"))) HoseTip->SetStaticMesh(PlugEnd);
	if (GetNetMode() != NM_DedicatedServer)
	{
		auto Voice = [this](const TCHAR* Name, float Pitch) -> UAudioComponent* {
			USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), Name);
			if (!S) return nullptr;
			UAudioComponent* A = NewObject<UAudioComponent>(this);
			A->bAutoActivate = false;
			A->SetupAttachment(Root);
			A->SetSound(S);
			A->SetPitchMultiplier(Pitch);
			DISoundReach::Apply(A, DeadIronSim::EReach::Machine);
			A->RegisterComponent();
			return A;
		};
		// Its own piston pump running (0.13.0: "No sounds for the compressor"; Tools/bench/make_air_sounds.py),
		// else the washer's motor, lower, as before; the unloader's hiss at the cut-out.
		MotorVoice = Voice(TEXT("comp_run_0"), 1.0f);
		if (!MotorVoice) MotorVoice = Voice(TEXT("washer_motor_0"), 0.72f);
		HissVoice = Voice(TEXT("comp_stop_0"), 1.0f);
		if (!HissVoice) HissVoice = Voice(TEXT("air_hiss_0"), 1.0f);
		if (!MotorVoice) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] compressor: no motor sound (comp_run_0: Tools/ue_build_workshop.py)")); }
	}
	Follow();
	Draw();
}

void ADIAirCompressor::Follow()
{
	AActor* P = Prop();
	const bool bShow = P && !P->IsHidden();
	if (IsHidden() == bShow) SetActorHiddenInGame(!bShow);
	if (P) SetActorLocationAndRotation(P->GetActorLocation(), P->GetActorRotation());
}

void ADIAirCompressor::Tick(float Dt)
{
	Super::Tick(Dt);
	Follow();
	if (HasAuthority())
	{
		if (!IsInUse())
		{
			if (PlugState != uint8(DeadIronLights::EPlugAt::Coiled)) HostCoil();
			if (HoseState != EDIAirHose::Reel) HostReel();
			bOn = false;
		}
		// The hose won't reach: it's pulled out of the hand and runs back onto the reel.
		if (HoseState == EDIAirHose::Hand && (!IsValid(HoseHand) || FVector::Dist(HoseHand->GetActorLocation(), ReelOut()) > HoseCm + 60.0))
		{
			if (IsValid(HoseHand))
				if (UDIKitComponent* K = UDIKitComponent::Of(HoseHand)) K->ClientSay(TEXT("The air hose won't reach: it's run back onto its reel"));
			HostReel();
		}
		HostHoseToWrench();
		UsingFor = FMath::Max(0.f, UsingFor - Dt);
		DeadIronBench::AirTank T;
		T.Bar = TankBar;
		T.bMotor = bMotor;
		T.Step(Dt, bOn, bPowered, UsingFor > 0.f ? 1 : 0);
		TankBar = float(T.Bar);
		if (T.bMotor != bMotor)
		{
			bMotor = T.bMotor;
			ForceNetUpdate();
		}
		// (The dial's word to the others a tenth of a bar at a time.)
		if (FMath::Abs(TankBar - SentBar) >= 0.1f)
		{
			SentBar = TankBar;
			ForceNetUpdate();
		}
	}
	Draw();
}

void ADIAirCompressor::Draw()
{
	if (IsHidden()) return;
	FVector At;
	FRotator Rot;
	PlugPlace(At, Rot);
	Plug->SetWorldLocationAndRotation(At, Rot);
	{
		const FVector From = LeadOut();
		const FVector To = Plug->GetStaticMesh() && Plug->DoesSocketExist(TEXT("Cord")) ? Plug->GetSocketLocation(TEXT("Cord")) : At;
		const float D = float(FVector::Dist(From, To));
		Lead->Lay(From, To, D * 1.06f + 30.f);
	}
	const bool bReel = Reel() != nullptr;
	HoseTip->SetVisibility(bReel);
	AirLine->SetVisibility(bReel && HoseState != EDIAirHose::Reel);
	if (bReel)
	{
		const FVector End = HoseEnd();
		// (Pushed into a coupler: its probe into it, the hose out from the machine; on a wrench, the coupler
		// up onto its nipple; else hanging, probe down.)
		const FQuat Way = HoseState == EDIAirHose::Coupler ? ((End - Middle()).GetSafeNormal().Rotation() + FRotator(-90.f, 0.f, 0.f)).Quaternion()
						: (HoseState == EDIAirHose::Tool ? FQuat(FVector::RightVector, PI) : FQuat::Identity);
		HoseTip->SetWorldTransform(DIFittings::Put(HoseTip->GetStaticMesh(), FTransform(Way, End)));
		// (The hose goes on at the plug's "Hose" socket.)
		const FVector Tail = HoseTip->GetStaticMesh() && HoseTip->DoesSocketExist(TEXT("Hose")) ? HoseTip->GetSocketLocation(TEXT("Hose")) : End;
		AirLine->Lay(ReelOut(), Tail, float(FMath::Max(50.0, FVector::Dist(ReelOut(), Tail) * 1.05)));
	}
	// The dial over the switch, facing out of its front.
	const AActor* P = Prop();
	if (P)
	{
		const FVector Front = P->GetActorTransform().TransformVectorNoScale(FVector(0, 1, 0)).GetSafeNormal();
		Dial->SetWorldLocationAndRotation(SwitchAt() + FVector(0, 0, 9.0) + Front * 2.0, Front.Rotation());
		Dial->SetText(FText::FromString(FString::Printf(TEXT("%.1f bar%s"), TankBar, bOn ? TEXT("") : TEXT(" OFF"))));
	}
	if (bOn != bWasOn) PlayOnce(TEXT("comp_switch_0"), 0.9f);   // its red switch
	bWasOn = bOn;
	if (MotorVoice)
	{
		if (bMotor && !bWasMotor) PlayOnce(TEXT("comp_start_0"));   // the motor's thunk as it starts
		if (bMotor && !MotorVoice->IsPlaying()) MotorVoice->FadeIn(0.25f);
		if (!bMotor && MotorVoice->IsPlaying()) MotorVoice->FadeOut(0.4f, 0.f);
	}
	if (HissVoice && bWasMotor && !bMotor && bOn) HissVoice->Play();   // (the unloader valve's puff at the cut-out)
	bWasMotor = bMotor;
	if (HoseState == EDIAirHose::Tool && !bWasTool) PlayOnce(TEXT("air_couple_0"));   // the coupler onto the wrench
	bWasTool = HoseState == EDIAirHose::Tool;
}

// ---- power ----

double ADIAirCompressor::DrawW() const { return bMotor ? DeadIronBench::Air::MotorW : 0.0; }

void ADIAirCompressor::HostFeed(AActor* Gen, bool bNewPowered)
{
	if (!HasAuthority()) return;
	if (Feed.Get() == Gen && bPowered == bNewPowered) return;
	Feed = Gen;
	bPowered = bNewPowered;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] compressor: %s"), bPowered ? TEXT("has power") : TEXT("lost its power"));
	ForceNetUpdate();
}

FVector ADIAirCompressor::LeadOut() const { return OnProp(PlugK); }

void ADIAirCompressor::PlugPlace(FVector& At, FRotator& Rot) const
{
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	switch (DeadIronLights::EPlugAt(PlugState))
	{
	case DeadIronLights::EPlugAt::Hand:
		if (IsValid(PlugHand))
		{
			const FRotator View = ViewOf(PlugHand);
			At = InHand(PlugHand, 14.0);
			Rot = FRotator(FMath::Clamp(View.Pitch, -40.f, 30.f), View.Yaw, 0.f);
			return;
		}
		break;
	case DeadIronLights::EPlugAt::Wall:
		if (Pw && Pw->SocketOutlet(PlugWall, PlugHole, At, Rot)) return;
		break;
	case DeadIronLights::EPlugAt::Generator:
		if (Pw && IsValid(PlugGen) && Pw->GenOutlet(PlugGen, PlugHole, At, Rot)) return;
		break;
	default:
		break;
	}
	// Coiled: hung over its handle, pins down.
	At = OnProp(HandleK) - FVector(0, 0, 8.0);
	Rot = FRotator(-90.f, GetActorRotation().Yaw, 0.f);
}

void ADIAirCompressor::HostTakePlug(APawn* Who)
{
	if (!HasAuthority() || !Who) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Hand);
	PlugHand = Who;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->SetHandsBusy(PlugBusyName);
	ForceNetUpdate();
}

void ADIAirCompressor::HostPlugWall(int32 Socket, int32 Outlet)
{
	if (!HasAuthority()) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Wall);
	PlugWall = Socket;
	PlugHole = Outlet;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] compressor: plugged into wall socket %d (%d)"), Socket, Outlet);
	ForceNetUpdate();
}

void ADIAirCompressor::HostPlugGenerator(AActor* Gen, int32 Outlet)
{
	if (!HasAuthority() || !Gen) return;
	HostCoil();
	PlugState = uint8(DeadIronLights::EPlugAt::Generator);
	PlugGen = Gen;
	PlugHole = Outlet;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] compressor: plugged into %s (%d)"), *Gen->GetName(), Outlet);
	ForceNetUpdate();
}

void ADIAirCompressor::HostCoil()
{
	if (!HasAuthority()) return;
	if (PlugHand)
		if (UDIKitComponent* Kit = UDIKitComponent::Of(PlugHand)) Kit->ClearHandsBusy(PlugBusyName);
	PlugState = uint8(DeadIronLights::EPlugAt::Coiled);
	PlugHand = nullptr;
	PlugWall = -1;
	PlugGen = nullptr;
	PlugHole = 0;
	ForceNetUpdate();
}

// ---- the switch and tank ----

void ADIAirCompressor::HostSwitch()
{
	if (!HasAuthority()) return;
	bOn = !bOn;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] compressor: switched %s (%.1f bar, %s)"), bOn ? TEXT("on") : TEXT("off"), TankBar, bPowered ? TEXT("power") : TEXT("no power"));
	ForceNetUpdate();
}

void ADIAirCompressor::HostUseAir() { UsingFor = 0.3f; }

void ADIAirCompressor::HostTestFill()
{
	if (!HasAuthority()) return;
	bOn = true;
	TankBar = float(DeadIronBench::Air::CutOut);
	if (Reel()) HostCouple(0);
	ForceNetUpdate();
}

// ---- the hose ----

void ADIAirCompressor::HostTakeHose(APawn* Who)
{
	if (!HasAuthority() || !Who) return;
	HostReel();
	HoseState = EDIAirHose::Hand;
	HoseHand = Who;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(Who)) Kit->SetHandsBusy(HoseBusyName);
	ForceNetUpdate();
}

bool ADIAirCompressor::HostCouple(int32 I)
{
	if (!HasAuthority() || I < 0 || I >= DeadIronBench::Air::Couplers) return false;
	if (IsValid(HoseHand))
		if (UDIKitComponent* Kit = UDIKitComponent::Of(HoseHand)) Kit->ClearHandsBusy(HoseBusyName);
	HoseState = EDIAirHose::Coupler;
	HoseHand = nullptr;
	HoseCoupler = I;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] compressor: the impact wrench's hose is in coupler %d"), I);
	ForceNetUpdate();
	return true;
}

void ADIAirCompressor::HostReel()
{
	if (!HasAuthority()) return;
	if (IsValid(HoseHand))
		if (UDIKitComponent* Kit = UDIKitComponent::Of(HoseHand)) Kit->ClearHandsBusy(HoseBusyName);
	HoseState = EDIAirHose::Reel;
	HoseHand = nullptr;
	HoseCoupler = -1;
	ForceNetUpdate();
}

FVector ADIAirCompressor::WrenchNipple(const APawn* Who)
{
	const UDIKitComponent* K = UDIKitComponent::Of(Who);
	const UStaticMeshComponent* M = K && K->InHand() == TEXT("impactWrench") ? K->InHandMesh() : nullptr;
	if (M && M->IsVisible())
	{
		// (Under the grip: the bottom of the wrench as it is held, a little behind its middle.)
		const FBoxSphereBounds B = M->Bounds;
		return B.Origin - FVector(0, 0, B.BoxExtent.Z * 0.95);
	}
	return Who ? Who->GetActorLocation() + FVector(0, 0, 20.0) : FVector::ZeroVector;
}

void ADIAirCompressor::HostHoseToWrench()
{
	if (!Reel()) return;
	auto Holding = [](const APawn* P) {
		const UDIKitComponent* K = UDIKitComponent::Of(P);
		return K && K->InHand() == TEXT("impactWrench") && !K->Carrying();
	};
	if (HoseState == EDIAirHose::Tool)
	{
		const bool bGone = !IsValid(HoseHand) || !Holding(HoseHand);
		const bool bFar = !bGone && FVector::Dist(HoseHand->GetActorLocation(), ReelOut()) > HoseCm + 60.0;
		if (bFar)
			if (UDIKitComponent* K = UDIKitComponent::Of(HoseHand)) K->ClientSay(TEXT("The air hose won't reach: it's come off the impact wrench and run back onto its reel"));
		if (bGone || bFar)
		{
			HoseState = EDIAirHose::Reel;
			HoseHand = nullptr;
			ForceNetUpdate();
		}
		return;
	}
	if (HoseState == EDIAirHose::Hand) return;   // (someone has its end in hand)
	// The nearest player within reach with the wrench in hand: the hose comes off the reel (or out of a coupler) onto it.
	APawn* Best = nullptr;
	double BestD = HoseCm;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		if (Holding(*It))
		{
			const double D = FVector::Dist(It->GetActorLocation(), ReelOut());
			if (D < BestD) { BestD = D; Best = *It; }
		}
	if (!Best) return;
	HoseState = EDIAirHose::Tool;
	HoseHand = Best;
	HoseCoupler = -1;
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] compressor: the air hose is on the impact wrench in %s's hand"), *Best->GetName());
	ForceNetUpdate();
}

void ADIAirCompressor::PlayOnce(const TCHAR* Name, float Volume)
{
	if (GetNetMode() == NM_DedicatedServer || IsHidden()) return;
	if (USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), Name)) DISoundReach::PlayAt(this, S, Middle(), DeadIronSim::EReach::Machine, Volume);
}

// ---- the hands ----

UDIBenchHands::UDIBenchHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (Before the workshop's hands, which would pick the part in the washer's tray up on the click: BeginPlay.)
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

void UDIBenchHands::BeginPlay()
{
	Super::BeginPlay();
	if (UDIWorkshopHands* WH = GetOwner() ? GetOwner()->FindComponentByClass<UDIWorkshopHands>() : nullptr) WH->AddTickPrerequisiteComponent(this);
}

void UDIBenchHands::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Scrub.IsValid()) Scrub->End();
	Scrub.Reset();
	Super::EndPlay(Reason);
}

float UDIBenchHands::ScrubShare() const { return Scrub.IsValid() && Scrub->Live() ? Scrub->Covered() : -1.f; }

APlayerController* UDIBenchHands::LocalPC() const
{
	const APawn* P = Cast<APawn>(GetOwner());
	APlayerController* PC = P ? Cast<APlayerController>(P->GetController()) : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

void UDIBenchHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now >= NextEnsure)
		{
			NextEnsure = Now + 2.0;
			ADIAirCompressor::HostEnsure(GetWorld());
			ADIPartsWasher::HostEnsure(GetWorld());
			ADITyreChanger::HostEnsure(GetWorld());
		}
		UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
		if (K && !bBound)
		{
			bBound = true;
			K->BusyLetGo.AddWeakLambda(this, [this](FName By) {
				if (By == ADIAirCompressor::PlugBusyName) ServerCoil_Implementation();
				if (By == ADIAirCompressor::HoseBusyName) ServerReel_Implementation();
			});
		}
	}
	LastDt = DeltaTime;
	if (LocalPC()) Local();
	else if (Scrub.IsValid())
	{
		Scrub->End();
		Scrub.Reset();
	}
}

bool UDIBenchHands::Washer(APlayerController* PC, float Dt)
{
	ADIPartsWasher* Wa = ADIPartsWasher::Find(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	ADILoosePart* In = Wa && Wa->IsInUse() ? Wa->InTray() : nullptr;
	// The overlay goes when the part leaves the tray (picked up, or the washer sold): its own look back.
	if (Scrub.IsValid() && (!In || In != Scrubbing.Get() || In->Finish().Grime <= 0.01f))
	{
		Scrub->End();
		Scrub.Reset();
		if (ADILoosePart* Was = Scrubbing.Get()) Was->RedrawLook();
		Scrubbing.Reset();
	}
	if (!Wa || !Wa->IsInUse() || !K) return false;
	const FString WorkKey = FDIPrompts::Key(EDIKey::Work);
	const bool bJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bHeld = FDIKeys::Down(PC, EDIKey::Work) || FDIKeys::PadDown(PC, EDIKey::Work);
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	const auto Passes = [&](const FVector& P, float& Along) {
		Along = float(FVector::DotProduct(P - Eye, Dir));
		return Along > 0.f && Along <= Reach ? float(FVector::Dist(Eye + Dir * Along, P)) : 1.0e6f;
	};
	float Along = 0.f;
	// The pump's switch.
	if (Passes(Wa->SwitchAt(), Along) <= 6.f)
	{
		K->ClaimAim(Along, Claim);
		if (K->ClaimedBy() != Claim) return false;
		K->SetPrompt(FString::Printf(TEXT("%s on the pump's switch: turn the parts washer's pump %s"), *WorkKey, Wa->PumpOn() ? TEXT("off") : TEXT("on")));
		if (bJust && !K->WorkPressTaken())
		{
			K->TakeWorkPress(Claim);
			ServerPump();
		}
		return true;
	}
	// Carrying a part: the tray takes it.
	const UDIWorkshopHands* WH = GetOwner()->FindComponentByClass<UDIWorkshopHands>();
	const ADILoosePart* Carried = WH ? WH->Carrying() : nullptr;
	if (Carried && !(WH && WH->WorkHolding()) && Passes(Wa->TrayAt(), Along) <= 45.f)
	{
		K->ClaimAim(Along, Claim);
		const FString Why = ADIPartsWasher::Refusal(Carried);
		K->SetPrompt(!Why.IsEmpty() ? Why
			: In ? FString::Printf(TEXT("The tray has the %s in it: take it out first"), *In->Label())
			: FString::Printf(TEXT("%s: lay the %s in the parts washer's tray"), *WorkKey, *Carried->Label()));
		if (bJust && !K->WorkPressTaken() && Why.IsEmpty() && !In)
		{
			K->TakeWorkPress(Claim);
			ServerLayInTray();
		}
		return true;
	}
	// A dirty part in the tray, the pump on, empty hands: hold the left mouse on it to scrub it.
	if (!In || Carried || !K->HandsEmpty()) return false;
	UStaticMeshComponent* Mesh = In->MeshComponent();
	if (!Mesh) return false;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIWasherScrub), true, GetOwner());
	const bool bOnPart = Mesh->LineTraceComponent(Hit, Eye, Eye + Dir * Reach, Q);
	if (!bOnPart) return false;
	const bool bDirty = In->Finish().Grime > 0.01f;
	if (!bDirty)
	{
		// (Clean: the click is the workshop's, to pick it up.)
		K->SetPrompt(FString::Printf(TEXT("The %s is clean: %s to pick it up"), *In->Label(), *WorkKey));
		return false;
	}
	K->ClaimAim(FMath::Max(0.f, Hit.Distance - 5.f), Claim);   // (nearer than the part itself: the workshop's hands yield)
	if (K->ClaimedBy() != Claim) return false;
	if (!Scrub.IsValid())
	{
		TSharedPtr<FDISprayJob> J = MakeShared<FDISprayJob>();
		DeadIronWorkshop::Job Wash;
		Wash.Act = DeadIronWorkshop::EAct::Prime;   // (the soft, even fan of the guns: the brush's broad stroke)
		TArray<const AActor*> Ignore;
		Ignore.Add(In);
		Ignore.Add(Wa->Prop());
		if (J->Begin(GetWorld(), Mesh, In->Kind(), In->Part(), Wash, Ignore))
		{
			J->SetWash(In->Finish().Grime);
			Scrub = J;
			Scrubbing = In;
			ShareSent = 0.f;
		}
	}
	const bool bScrub = Wa->PumpOn() && bHeld && Hit.Distance < 140.f;
	if (Scrub.IsValid()) Scrub->Step(Dt, Eye, Dir, bScrub);
	const float Share = ScrubShare();
	if (bHeld || bJust) K->TakeWorkPress(Claim);
	K->SetPrompt(!Wa->PumpOn() ? FString::Printf(TEXT("The %s in the parts washer: turn the pump on at its switch to scrub it (or %s to pick it up)"), *In->Label(), *WorkKey)
		: FString::Printf(TEXT("Hold %s: scrub the %s with the brush (%.0f%% clean; at %.0f%% the rest comes off)"), *WorkKey, *In->Label(), FMath::Max(0.f, Share) * 100.f, ADIPartsWasher::Finish * 100.f));
	// (With the pump off the click picks it up: the workshop's.)
	if (!Wa->PumpOn()) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Share >= 0.f && Share > ShareSent + 0.02f && Now >= SendAt)
	{
		ShareSent = Share;
		SendAt = Now + 0.25;
		ServerScrubbed(In, Share);
	}
	return true;
}

AActor* UDIBenchHands::GeneratorLookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const
{
	UWorld* W = GetWorld();
	const ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!W || !Pw) return nullptr;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBenchGenLook), false, GetOwner());
	FHitResult Hit;
	AActor* Best = nullptr;
	float BestD = Reach;
	const UDIGearSubsystem* Gear = UDIGearSubsystem::Get(this);
	for (AActor* G : Pw->Generators())
	{
		if (Gear && Gear->HolderOf(G)) continue;
		FVector Mid, Half;
		G->GetActorBounds(false, Mid, Half);
		const FVector To = Mid - Eye;
		const float D = float(To.Size());
		if (D >= BestD + Half.Size() * 0.5f || D < 1.f || FVector::DotProduct(To / D, Dir) < 0.9f) continue;
		if (W->LineTraceSingleByChannel(Hit, Eye, Mid, ECC_Visibility, Q) && Hit.GetActor() != G) continue;
		BestD = D;
		Best = G;
	}
	if (Best) Dist = BestD;
	return Best;
}

void UDIBenchHands::Local()
{
	APlayerController* PC = LocalPC();
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	ADIAirCompressor* C = ADIAirCompressor::Find(this);
	if (!PC || !K || PC->bShowMouseCursor || K->PanelOpen()) return;
	if (Washer(PC, LastDt)) return;
	if (Changer(PC, LastDt)) return;
	if (!C || !C->IsInUse()) return;
	const bool bWorkJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bClick = bWorkJust && !K->WorkPressTaken();
	const FString WorkKey = FDIPrompts::Key(EDIKey::Work);
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	const auto Passes = [&](const FVector& P, float& Along) {
		Along = float(FVector::DotProduct(P - Eye, Dir));
		return Along > 0.f && Along <= Reach ? float(FVector::Dist(Eye + Dir * Along, P)) : 1.0e6f;
	};
	float Along = 0.f;
	const FString Tank = FString::Printf(TEXT("%.1f bar%s"), C->Bar(), C->MotorRunning() ? TEXT(", motor running") : TEXT(""));
	// Its plug in these hands: a socket or a generator looked at plugs it in, anywhere else hangs it back.
	if (C->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand) && C->PlugHolder() == GetOwner())
	{
		const ADIWorkPower* Pw = ADIWorkPower::Find(this);
		float SD = Reach, GD = Reach;
		const int32 S = Pw ? Pw->SocketLookedAt(Eye, Dir, Reach, SD) : -1;
		AActor* Gen = GeneratorLookedAt(Eye, Dir, GD);
		const bool bGen = Gen && (S < 0 || GD < SD);
		K->ClaimAim(0.f, Claim);
		const FString What = bGen ? FString::Printf(TEXT("%s: plug it into the %s"), *WorkKey, *ADIWorkPower::NameOf(Gen))
			: S >= 0 ? FString::Printf(TEXT("%s: plug it into the socket"), *WorkKey)
			: TEXT("Look at a wall socket or a generator to plug it in");
		K->SetPrompt(FString::Printf(TEXT("The compressor's 3-pin plug in your hand   %s   %s anywhere else: hang it back on the compressor"), *What, *WorkKey));
		if (bClick)
		{
			K->TakeWorkPress(Claim);
			if (bGen) ServerPlug(-1, Gen);
			else if (S >= 0) ServerPlug(S, nullptr);
			else ServerCoil();
		}
		return;
	}
	// The air hose's end in these hands: a coupler looked at takes it, anywhere else lets it run back on the reel.
	if (C->Hose() == EDIAirHose::Hand && C->HoseHolder() == GetOwner())
	{
		int32 On = -1;
		float Best = 8.f;
		for (int32 I = 0; I < DeadIronBench::Air::Couplers; ++I)
		{
			const float Off = Passes(C->CouplerAt(I), Along);
			if (Off < Best) { Best = Off; On = I; }
		}
		K->ClaimAim(0.f, Claim);
		K->SetPrompt(On >= 0 ? FString::Printf(TEXT("%s: push the impact wrench's hose into this coupler"), *WorkKey)
			: FString::Printf(TEXT("The impact wrench's air hose in your hand: look at a coupler on the compressor's front   %s anywhere else: let it run back on its reel"), *WorkKey));
		if (bClick)
		{
			K->TakeWorkPress(Claim);
			if (On >= 0) ServerCouple(On);
			else ServerReel();
		}
		return;
	}
	// What is looked at: the red switch, the plug where it hangs or is plugged in, the hose's end, the couplers, else
	// the compressor itself.
	enum class EOn { None, Switch, Plug, Hose, Body } Over = EOn::None;
	float Dist = Reach;
	if (Passes(C->SwitchAt(), Along) <= 5.f) { Over = EOn::Switch; Dist = Along; }
	FVector PlugAt;
	FRotator PlugRot;
	C->PlugPlace(PlugAt, PlugRot);
	if (Over == EOn::None && C->PlugAt() != uint8(DeadIronLights::EPlugAt::Hand) && Passes(PlugAt, Along) <= 9.f) { Over = EOn::Plug; Dist = Along; }
	if (Over == EOn::None && C->Reel() && C->Hose() != EDIAirHose::Hand && C->Hose() != EDIAirHose::Tool && Passes(C->HoseEnd(), Along) <= 10.f) { Over = EOn::Hose; Dist = Along; }
	if (Over == EOn::None && Passes(C->Middle(), Along) <= 40.f) { Over = EOn::Body; Dist = Along; }
	if (Over == EOn::None) return;
	K->ClaimAim(Dist, Claim);
	if (K->ClaimedBy() != Claim) return;
	switch (Over)
	{
	case EOn::Switch:
		K->SetPrompt(FString::Printf(TEXT("%s on the red switch: switch the compressor %s   (%s%s)"), *WorkKey, C->IsOn() ? TEXT("off") : TEXT("on"), *Tank,
			C->HasPower() ? TEXT("") : TEXT("; no power: plug it in")));
		if (bClick)
		{
			K->TakeWorkPress(Claim);
			ServerSwitch();
		}
		break;
	case EOn::Plug:
		K->SetPrompt(C->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled)
				? FString::Printf(TEXT("The compressor's plug%s   %s: pull it out"), C->HasPower() ? TEXT(" (it has power)") : TEXT(""), *WorkKey)
				: FString::Printf(TEXT("The compressor's 3-pin plug   %s: take it, to plug it into a wall socket or a generator"), *WorkKey));
		if (bClick)
		{
			K->TakeWorkPress(Claim);
			if (C->PlugAt() != uint8(DeadIronLights::EPlugAt::Coiled)) ServerCoil();
			else ServerTakePlug();
		}
		break;
	case EOn::Hose:
		// (0.13.0: the hose goes on the impact wrench itself, taken in hand near the reel; one left in a coupler
		// by an older save is pulled out.)
		if (C->Hose() == EDIAirHose::Coupler)
		{
			K->SetPrompt(FString::Printf(TEXT("The impact wrench's hose, in the compressor   %s: pull it out"), *WorkKey));
			if (bClick)
			{
				K->TakeWorkPress(Claim);
				ServerReel();
			}
		}
		else K->SetPrompt(TEXT("The impact wrench's air hose: take the impact wrench in hand (your backpack's tools) and the hose goes on it"));
		break;
	default:
		K->SetPrompt(FString::Printf(TEXT("Compressor, %s%s. Plug it in and switch it on at its red switch: the impact wrench and tyre pump run on its air"), *Tank,
			C->HasPower() ? TEXT("") : TEXT(" (no power)")));
		break;
	}
}

void UDIBenchHands::ServerTakePlug_Implementation()
{
	ADIAirCompressor* C = ADIAirCompressor::Find(this);
	APawn* Who = Cast<APawn>(GetOwner());
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (!C || !C->IsInUse() || !Who || FVector::Dist(Who->GetActorLocation(), C->Middle()) > HostNear) return;
	if (C->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand)) return;
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to take the plug"));
		return;
	}
	C->HostTakePlug(Who);
}

void UDIBenchHands::ServerPlug_Implementation(int32 Socket, AActor* Gen)
{
	APawn* Who = Cast<APawn>(GetOwner());
	ADIAirCompressor* C = ADIAirCompressor::Find(this);
	ADIWorkPower* Pw = ADIWorkPower::Find(this);
	if (!Who || !C || !Pw || C->PlugHolder() != Who) return;
	FVector At;
	FRotator Rot;
	if (Gen ? !Pw->GenOutlet(Gen, 0, At, Rot) : !Pw->SocketOutlet(Socket, 0, At, Rot)) return;
	if (FVector::Dist(Who->GetActorLocation(), At) > HostNear) return;
	int32 Outlet = 0;
	FString Why;
	if (!Pw->CanPlugThing(C, Socket, Gen, Outlet, Why))
	{
		ClientSay(Why);
		return;
	}
	if (Gen)
	{
		C->HostPlugGenerator(Gen, Outlet);
		ClientSay(FString::Printf(TEXT("The compressor is plugged into the %s: switch it on at its red switch"), *ADIWorkPower::NameOf(Gen)));
	}
	else
	{
		C->HostPlugWall(Socket, Outlet);
		ClientSay(TEXT("The compressor is plugged in: switch it on at its red switch"));
	}
}

void UDIBenchHands::ServerCoil_Implementation()
{
	ADIAirCompressor* C = ADIAirCompressor::Find(this);
	if (!C || !GetOwner()) return;
	if (C->PlugAt() == uint8(DeadIronLights::EPlugAt::Hand) && C->PlugHolder() != GetOwner()) return;
	if (C->PlugAt() != uint8(DeadIronLights::EPlugAt::Hand) && FVector::Dist(GetOwner()->GetActorLocation(), C->Middle()) > HostNear + ADIWorkPower::Rules().CableCm) return;
	C->HostCoil();
}

void UDIBenchHands::ServerSwitch_Implementation()
{
	ADIAirCompressor* C = ADIAirCompressor::Find(this);
	if (!C || !C->IsInUse() || !GetOwner() || FVector::Dist(GetOwner()->GetActorLocation(), C->Middle()) > HostNear) return;
	C->HostSwitch();
	ClientSay(!C->IsOn() ? FString(TEXT("The compressor is off"))
		: C->HasPower() ? FString(TEXT("The compressor is on: it pumps its tank up to 8 bar"))
		: FString(TEXT("The compressor is switched on, but it has no power: plug it in")));
}

void UDIBenchHands::ServerTakeHose_Implementation()
{
	ADIAirCompressor* C = ADIAirCompressor::Find(this);
	APawn* Who = Cast<APawn>(GetOwner());
	UDIKitComponent* K = UDIKitComponent::Of(Who);
	if (!C || !C->Reel() || !Who || FVector::Dist(Who->GetActorLocation(), C->HoseEnd()) > HostNear) return;
	if (C->Hose() == EDIAirHose::Hand)
	{
		ClientSay(TEXT("Someone else has the air hose"));
		return;
	}
	if (K && !K->HandsEmpty())
	{
		ClientSay(TEXT("Empty your hands first (1) to take the hose"));
		return;
	}
	C->HostTakeHose(Who);
}

void UDIBenchHands::ServerCouple_Implementation(int32 Coupler)
{
	ADIAirCompressor* C = ADIAirCompressor::Find(this);
	if (!C || C->HoseHolder() != GetOwner() || C->Hose() != EDIAirHose::Hand) return;
	if (FVector::Dist(GetOwner()->GetActorLocation(), C->CouplerAt(Coupler)) > HostNear) return;
	if (!C->HostCouple(Coupler)) return;
	ClientSay(C->HasAir() ? FString(TEXT("The impact wrench has air: bolts and wheel nuts come undone four times as fast"))
		: FString(TEXT("The hose is in: switch the compressor on and let it pump up for the impact wrench")));
}

void UDIBenchHands::ServerReel_Implementation()
{
	ADIAirCompressor* C = ADIAirCompressor::Find(this);
	if (!C || !GetOwner()) return;
	if (C->Hose() == EDIAirHose::Hand && C->HoseHolder() != GetOwner()) return;
	C->HostReel();
}

void UDIBenchHands::ServerLayInTray_Implementation()
{
	ADIPartsWasher* Wa = ADIPartsWasher::Find(this);
	UDIWorkshopHands* WH = GetOwner() ? GetOwner()->FindComponentByClass<UDIWorkshopHands>() : nullptr;
	ADILoosePart* L = WH ? WH->Carrying() : nullptr;
	if (!Wa || !Wa->IsInUse() || !L || FVector::Dist(GetOwner()->GetActorLocation(), Wa->TrayAt()) > HostNear) return;
	FString Why = ADIPartsWasher::Refusal(L);
	if (Why.IsEmpty())
		if (const ADILoosePart* In = Wa->InTray()) Why = FString::Printf(TEXT("The tray has the %s in it: take it out first"), *In->Label());
	if (!Why.IsEmpty())
	{
		ClientSay(Why);
		return;
	}
	ADILoosePart* Let = WH->HostHandOver();
	if (!Let) return;
	if (!Wa->HostLay(Let, Why))
	{
		Let->HostDrop();
		ClientSay(Why);
		return;
	}
	ClientSay(Let->Finish().Grime > 0.01f ? (Wa->PumpOn() ? FString::Printf(TEXT("The %s is in the tray: hold the left mouse on it to scrub it"), *Let->Label())
														  : FString::Printf(TEXT("The %s is in the tray: turn the pump on at its switch, then scrub it"), *Let->Label()))
		: FString::Printf(TEXT("The %s is clean already"), *Let->Label()));
}

void UDIBenchHands::ServerPump_Implementation()
{
	ADIPartsWasher* Wa = ADIPartsWasher::Find(this);
	if (!Wa || !Wa->IsInUse() || !GetOwner() || FVector::Dist(GetOwner()->GetActorLocation(), Wa->SwitchAt()) > HostNear) return;
	Wa->HostSwitch();
}

void UDIBenchHands::ServerScrubbed_Implementation(ADILoosePart* L, float Share)
{
	ADIPartsWasher* Wa = ADIPartsWasher::Find(this);
	if (!Wa || !L || !Wa->PumpOn() || L != Wa->InTray() || FVector::Dist(GetOwner()->GetActorLocation(), Wa->TrayAt()) > HostNear) return;
	const bool bWasDirty = L->Finish().Grime > 0.01f;
	Wa->HostScrubbed(L, Share);
	if (bWasDirty && L->Finish().Grime <= 0.01f) ClientSay(FString::Printf(TEXT("The %s is clean: every mark of its rust and paint shows"), *L->Label()));
}

bool UDIBenchHands::Changer(APlayerController* PC, float Dt)
{
	ADITyreChanger* Ch = ADITyreChanger::Find(this);
	UDIKitComponent* K = UDIKitComponent::Of(GetOwner());
	if (!Ch || !Ch->IsInUse() || !K) return false;
	const FString WorkKey = FDIPrompts::Key(EDIKey::Work);
	const bool bJust = FDIKeys::Just(PC, EDIKey::Work) || FDIKeys::PadJust(PC, EDIKey::Work);
	const bool bHeld = FDIKeys::Down(PC, EDIKey::Work) || FDIKeys::PadDown(PC, EDIKey::Work);
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	const auto Passes = [&](const FVector& P, float& Along) {
		Along = float(FVector::DotProduct(P - Eye, Dir));
		return Along > 0.f && Along <= Reach ? float(FVector::Dist(Eye + Dir * Along, P)) : 1.0e6f;
	};
	float Along = 0.f;
	const ADILoosePart* On = Ch->OnTable();
	// Its four buttons, 5 cm apart up the column: the nearest the look within 2.5 cm.
	int32 Button = -1;
	float Best = 2.5f;
	for (int32 B = 0; B < 4; ++B)
	{
		float A = 0.f;
		const float D = Passes(Ch->ButtonAt(B), A);
		if (D < Best)
		{
			Best = D;
			Button = B;
			Along = A;
		}
	}
	if (Button >= 0)
	{
		K->ClaimAim(Along, Claim);
		if (K->ClaimedBy() != Claim) return false;
		const FString Name = ADITyreChanger::ButtonName(Button);
		const double Need = On ? DeadIronBench::Tyres::HoldFor(DeadIronBench::Tyres::EStep(Ch->Step()), DeadIronBench::Tyres::EButton(Button)) : -1.0;
		if (Need < 0) K->SetPrompt(FString::Printf(TEXT("%s: not now. %s"), *Name, *Ch->NextWords()));
		else if (Need <= 0.0) K->SetPrompt(FString::Printf(TEXT("%s: press %s"), *WorkKey, *Name));
		else K->SetPrompt(FString::Printf(TEXT("Hold %s on %s (%.0f%%)"), *WorkKey, *Name, Ch->Work() * 100.f));
		if (bJust && !K->WorkPressTaken())
		{
			K->TakeWorkPress(Claim);
			ChangerHeld = 0.f;
			ChangerSendAt = GetWorld()->GetTimeSeconds() + 0.25;
			ServerChangerButton(Button, 0.f);
		}
		else if (bHeld && Need > 0.0)
		{
			K->TakeWorkPress(Claim);
			ChangerHeld += Dt;
			const double Now = GetWorld()->GetTimeSeconds();
			if (Now >= ChangerSendAt)
			{
				ChangerSendAt = Now + 0.25;
				ServerChangerButton(Button, ChangerHeld);
				ChangerHeld = 0.f;
			}
		}
		return true;
	}
	// Carrying a wheel: the turntable takes it.
	const UDIWorkshopHands* WH = GetOwner()->FindComponentByClass<UDIWorkshopHands>();
	const ADILoosePart* Carried = WH ? WH->Carrying() : nullptr;
	if (Carried && !(WH && WH->WorkHolding()) && Passes(Ch->ChuckAt(), Along) <= 50.f)
	{
		K->ClaimAim(Along, Claim);
		const FString Why = ADITyreChanger::Refusal(Carried);
		const float Tread = Carried->FaultOf(TEXT("tread"));
		K->SetPrompt(!Why.IsEmpty() ? Why
			: On ? FString::Printf(TEXT("The turntable has the %s on it: take it off first"), *On->Label())
			: FString::Printf(TEXT("%s: lay the %s on the tyre changer (its tyre: %hs)"), *WorkKey, *Carried->Label(),
				Carried->FaultOf(TEXT("noTyre")) > 0.5f ? "none" : Carried->FaultOf(TEXT("perished")) > 0.f ? "perished" : DeadIronBench::Tyres::Words(Tread)));
		if (bJust && !K->WorkPressTaken() && Why.IsEmpty() && !On)
		{
			K->TakeWorkPress(Claim);
			ServerLayOnChanger();
		}
		return true;
	}
	// A wheel clamped on it: the click isn't the workshop's (it can't be picked up until it's let go).
	if (On && Ch->Step() != int32(DeadIronBench::Tyres::EStep::Laid) && Passes(Ch->ChuckAt(), Along) <= 60.f)
	{
		K->ClaimAim(FMath::Max(0.f, Along - 80.f), Claim);   // (nearer than the wheel's own face: the workshop's hands yield)
		if (K->ClaimedBy() != Claim) return false;
		K->SetPrompt(FString::Printf(TEXT("The %s is clamped on the tyre changer. %s"), *On->Label(), *Ch->NextWords()));
		if (bJust && !K->WorkPressTaken()) K->TakeWorkPress(Claim);
		return true;
	}
	return false;
}

void UDIBenchHands::ServerLayOnChanger_Implementation()
{
	ADITyreChanger* Ch = ADITyreChanger::Find(this);
	UDIWorkshopHands* WH = GetOwner() ? GetOwner()->FindComponentByClass<UDIWorkshopHands>() : nullptr;
	ADILoosePart* L = WH ? WH->Carrying() : nullptr;
	if (!Ch || !Ch->IsInUse() || !L || FVector::Dist(GetOwner()->GetActorLocation(), Ch->ChuckAt()) > HostNear) return;
	FString Why = ADITyreChanger::Refusal(L);
	if (Why.IsEmpty())
		if (const ADILoosePart* In = Ch->OnTable()) Why = FString::Printf(TEXT("The turntable has the %s on it: take it off first"), *In->Label());
	if (!Why.IsEmpty())
	{
		ClientSay(Why);
		return;
	}
	ADILoosePart* Let = WH->HostHandOver();
	if (!Let) return;
	if (!Ch->HostLay(Let, Why))
	{
		Let->HostDrop();
		ClientSay(Why);
		return;
	}
	ClientSay(FString::Printf(TEXT("The %s is on the turntable: %s"), *Let->Label(), *Ch->NextWords().ToLower()));
}

void UDIBenchHands::ServerChangerButton_Implementation(int32 Button, float Held)
{
	ADITyreChanger* Ch = ADITyreChanger::Find(this);
	if (!Ch || !Ch->IsInUse() || !GetOwner() || FVector::Dist(GetOwner()->GetActorLocation(), Ch->ButtonAt(Button)) > HostNear) return;
	const int32 Was = Ch->Step();
	FString Why;
	if (!Ch->HostButton(Button, FMath::Clamp(Held, 0.f, 0.5f), Why))
	{
		if (Held <= 0.f) ClientSay(Why);
		return;
	}
	if (Ch->Step() != Was)
		ClientSay(Ch->Step() == int32(DeadIronBench::Tyres::EStep::Laid) && Was == int32(DeadIronBench::Tyres::EStep::Done)
			? FString(TEXT("A new tyre on it, blown up: left click the wheel to pick it up")) : Ch->NextWords());
}

void UDIBenchHands::ClientSay_Implementation(const FString& S)
{
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S);
}
