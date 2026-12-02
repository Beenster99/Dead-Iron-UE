#include "Fix/DIMachineLook.h"

#include <cstring>

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Engine/World.h"
#include "Game/DISoundReach.h"
#include "Net/UnrealNetwork.h"
#include "Repair/DIRepairSound.h"
#include "Sim/Recovery/RecoveryTuning.h"
#include "Sim/Vehicle/Truck.h"
#include "Sound/SoundBase.h"
#include "Trailer/DITrailerComponent.h"
#include "Vehicle/DITruck.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"

namespace DIMachineLookDetail
{
namespace M = DeadIronFix::Machine;
constexpr float PublishEvery = 0.25f;
constexpr double SimTick = 1.0 / 60.0;

FString Side(int32 S) { return S == 0 ? TEXT("LEFT") : TEXT("RIGHT"); }
FName Slot(const char* Base, int32 S) { return FName(FString(UTF8_TO_TCHAR(Base)) + (S == 0 ? TEXT("L") : TEXT("R"))); }
FString Words(const char* Answer)
{
	// What is seen, in words, for each answer of the machines chart (Data/Diagnosis/machines.json).
	static const TMap<FString, FString> W = {
		{TEXT("on"), TEXT("On its sprocket")},
		{TEXT("off-whole"), TEXT("Off its sprocket, in one piece")},
		{TEXT("parted"), TEXT("Off her, parted at a link")},
		{TEXT("few-cm"), TEXT("Its top run sags a few centimetres")},
		{TEXT("hand-breadth"), TEXT("Its top run sags a hand's breadth")},
		{TEXT("holds"), TEXT("Holds")},
		{TEXT("weeps"), TEXT("Grease weeps out round its ram")},
		{TEXT("square"), TEXT("Teeth square-topped")},
		{TEXT("hooked"), TEXT("Teeth hooked and sharp")},
		{TEXT("all-warm"), TEXT("Hubs warm")},
		{TEXT("one-side-hot"), TEXT("A hub hot to the touch")},
		{TEXT("turns"), TEXT("Turns")},
		{TEXT("still"), TEXT("Stands still")},
		{TEXT("clicks"), TEXT("Its control clicks; the motor doesn't turn")},
		{TEXT("sound"), TEXT("The cable's sound, no broken strands")},
		{TEXT("broken-strands"), TEXT("Broken strands stand out of the cable like whiskers")},
		{TEXT("dry"), TEXT("Its ram's rod is dry")},
		{TEXT("oily"), TEXT("Its ram's rod is wet with hydraulic oil")},
		{TEXT("drop"), TEXT("Its legs come down")},
		{TEXT("stay-up"), TEXT("Its legs stay up")},
		{TEXT("tight"), TEXT("The drawbar's tight on its pin")},
		{TEXT("clunks"), TEXT("The drawbar clunks back and forth on its pin")},
		{TEXT("bright"), TEXT("Its pins are bright")},
		{TEXT("green"), TEXT("Its pins are crusted green")},
		{TEXT("none"), TEXT("No hiss")},
		{TEXT("hiss"), TEXT("A hiss at the palm coupling")},
		{TEXT("clear"), TEXT("Its fuse holder's glass is clear")},
		{TEXT("blackened"), TEXT("Its fuse holder's glass is blackened")},
	};
	const FString A = UTF8_TO_TCHAR(Answer);
	const FString* F = W.Find(A);
	return F ? *F : A;
}
} // namespace DIMachineLookDetail
using namespace DIMachineLookDetail;

UDIMachineLook::UDIMachineLook()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

void UDIMachineLook::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDIMachineLook, Seen);
	DOREPLIFETIME(UDIMachineLook, Dead);
	DOREPLIFETIME(UDIMachineLook, bHiss);
}

UDIMachineLook* UDIMachineLook::Of(const AActor* Truck) { return Truck ? Truck->FindComponentByClass<UDIMachineLook>() : nullptr; }

ADITruck* UDIMachineLook::Truck() const { return Cast<ADITruck>(GetOwner()); }

void UDIMachineLook::BeginPlay()
{
	Super::BeginPlay();
	if (ADITruck* T = Truck())
	{
		if (GetOwnerRole() == ROLE_Authority) TickedHandle = T->OnSimTicked.AddUObject(this, &UDIMachineLook::HostAfterTick);
		EventsHandle = T->OnEvents.AddUObject(this, &UDIMachineLook::OnTruckEvents);
	}
}

void UDIMachineLook::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ADITruck* T = Truck())
	{
		T->OnSimTicked.Remove(TickedHandle);
		T->OnEvents.Remove(EventsHandle);
	}
	Super::EndPlay(Reason);
}

const FDIMachineReading* UDIMachineLook::ReadingAt(FName Place) const
{
	for (const FDIMachineReading& R : Seen)
		if (R.Place == Place) return &R;
	return nullptr;
}

FName UDIMachineLook::AnswerTo(FName Check) const
{
	for (const FDIMachineReading& R : Seen)
		if (R.Check == Check) return R.Answer;
	return NAME_None;
}

bool UDIMachineLook::PlugPasses() const
{
	const FDIMachineReading* R = ReadingAt(TEXT("trailerPlug"));
	return !R || R->Answer != FName(TEXT("green"));
}

bool UDIMachineLook::Electric() const
{
	const UDIVehicleUpgradeSubsystem* Ups = UDIVehicleUpgradeSubsystem::Get(this);
	const DeadIronSim::RecoverySpec* R = Ups ? Ups->RecoveryOf(Truck()) : nullptr;
	return R && R->Winch.Electric;
}

// ---- where her places are ----

FBox UDIMachineLook::LocalBox() const
{
	const ADITruck* T = Truck();
	if (!T) return FBox(FVector(-200, -100, -50), FVector(200, 100, 150));
	if (!bBox || !CachedBox.IsValid)
	{
		CachedBox = T->CalculateComponentsBoundingBoxInLocalSpace(true, false);
		bBox = CachedBox.IsValid && CachedBox.GetSize().X > 50.0;
		if (!bBox) return FBox(FVector(-200, -100, -50), FVector(200, 100, 150));
	}
	return CachedBox;
}

bool UDIMachineLook::PlaceAt(FName Place, FVector& Out) const
{
	const ADITruck* T = Truck();
	if (!T) return false;
	const FString P = Place.ToString();
	// An upgrade's part: where its mesh is drawn on her (gone: nowhere).
	if (P.StartsWith(TEXT("upg_")))
	{
		const TObjectPtr<UStaticMeshComponent>* C = T->PartMeshes().Find(Place);
		if (!C || !ADITruck::PartShown(C->Get())) return false;
		Out = (*C)->Bounds.Origin;
		return true;
	}
	if (P == TEXT("coupling") || P == TEXT("trailerPlug"))
		if (const UDITrailerComponent* Tr = T->FindComponentByClass<UDITrailerComponent>())
		{
			Out = Tr->CouplingAt() + (P == TEXT("trailerPlug") ? T->GetActorRightVector() * 18.f + FVector(0, 0, 8) : FVector::ZeroVector);
			return true;
		}
	// The rest from her own box (her frame, cm): the tracks along her sides, the winch at her front.
	const FBox B = LocalBox();
	const FVector Lo = B.Min, Hi = B.Max, Mid = B.GetCenter();
	const double Len = Hi.X - Lo.X, H = Hi.Z - Lo.Z;
	auto SideY = [&](int32 S) { return S == 0 ? Lo.Y + 15.0 : Hi.Y - 15.0; };
	const int32 S = P.EndsWith(TEXT("R")) ? 1 : 0;
	FVector L;
	if (P.StartsWith(TEXT("track"))) L = FVector(Mid.X, SideY(S), Lo.Z + 0.32 * H);
	else if (P.StartsWith(TEXT("tensioner"))) L = FVector(Hi.X - 0.12 * Len, SideY(S), Lo.Z + 0.22 * H);
	else if (P.StartsWith(TEXT("sprocket"))) L = FVector(Lo.X + 0.12 * Len, SideY(S), Lo.Z + 0.25 * H);
	else if (P.StartsWith(TEXT("wheels"))) L = FVector(Mid.X - 0.15 * Len, SideY(S), Lo.Z + 0.12 * H);
	else if (P == TEXT("winch")) L = FVector(Hi.X - 10.0, 0.0, Lo.Z + 0.3 * H);
	else if (P == TEXT("pto")) L = FVector(Mid.X + 0.1 * Len, 0.0, Lo.Z + 0.12 * H);
	else if (P == TEXT("coupling")) L = FVector(Hi.X - 5.0, 0.0, Lo.Z + 0.25 * H);
	else if (P == TEXT("trailerPlug")) L = FVector(Hi.X - 15.0, 18.0, Lo.Z + 0.3 * H);
	else return false;
	Out = T->GetActorTransform().TransformPosition(L);
	return true;
}

// ---- host ----

void UDIMachineLook::HostAfterTick(ADITruck* T)
{
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S) return;
	const uint32 Ev = M::StepMachines(*S, Ticks, SimTick);
	const bool bNowHiss = (Ev & M::MvHiss) != 0;
	if (bNowHiss != bHiss)
	{
		bHiss = bNowHiss;
		OnRep_Hiss();
	}
	const int32 Shots = int32(Ev & (M::MvJump | M::MvFreed));
	if (Shots)
	{
		// (Which side jumped or came free: the first with a worn sprocket or an oiled wheel.)
		int32 Side = 0;
		for (int32 i = 0; i < 2; i++)
			if (M::SprocketHooked(*S, i)) { Side = i; break; }
		MulticastMachine(Shots, Side);
	}
}

void UDIMachineLook::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwnerRole() == ROLE_Authority)
	{
		PublishClock += DeltaTime;
		if (PublishClock >= PublishEvery)
		{
			PublishClock = 0.f;
			HostPublish();
		}
	}
	if (HissLoop && bHiss)
	{
		FVector At;
		if (PlaceAt(TEXT("upg_compressor"), At)) HissLoop->SetWorldLocation(At);
	}
}

void UDIMachineLook::HostPublish()
{
	const ADITruck* T = Truck();
	const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S || !S->Spec) return;
	TArray<FDIMachineReading> R;
	auto Add = [&R](const FName& Place, const FString& Title, const char* Check, const char* Answer, const FString& Extra = FString()) {
		FDIMachineReading X;
		X.Place = Place;
		X.Title = Title;
		X.Check = FName(UTF8_TO_TCHAR(Check));
		X.Answer = FName(UTF8_TO_TCHAR(Answer));
		X.Seen = Words(Answer) + Extra;
		R.Add(X);
	};
	const DeadIronSim::VehicleSpec& V = *S->Spec;
	if (V.Tracked)
		for (int32 i = 0; i < 2; i++)
		{
			const char* Lying = M::Read::TrackLying(*S, i);
			const char* Sag = M::Read::SagAnswer(M::TrackSag(*S, i));
			Add(Slot("track", i), Side(i) + TEXT(" TRACK"), "track-lying", Lying, FString(TEXT(".  ")) + (std::strcmp(Sag, "off") == 0 ? FString() : Words(Sag)));
			Add(Slot("tensioner", i), Side(i) + TEXT(" TENSIONER"), "tensioner-holds", M::Read::TensionerHolds(*S, i));
			Add(Slot("sprocket", i), Side(i) + TEXT(" SPROCKET"), "sprocket-teeth", M::Read::SprocketTeeth(*S, i));
			Add(Slot("wheels", i), Side(i) + TEXT(" ROAD WHEELS"), "hub-heat", M::HubHot(*S, i) ? "one-side-hot" : "all-warm");
		}
	if (V.HasSlot("winch"))
	{
		const bool bEl = Electric();
		Add(TEXT("winch"), TEXT("WINCH"), "winch-drum", M::Read::WinchDrum(*S, bEl),
			FString(TEXT(".  ")) + Words(M::Read::CableStrands(*S)));
	}
	if (V.HasSlot("pto")) Add(TEXT("pto"), TEXT("POWER TAKE-OFF"), "pto-shaft", S->Engine.Running ? M::Read::PtoShaft(*S) : "still", S->Engine.Running ? FString() : FString(TEXT(" (her engine's stopped)")));
	for (const std::string& P : M::CranePlaces())
		if (T->PartMeshes().Contains(FName(UTF8_TO_TCHAR(P.c_str()))) && !S->IsGone(P.c_str()))
			Add(FName(UTF8_TO_TCHAR(P.c_str())), TEXT("CRANE"), "ram-look", M::Read::RamLook(*S));
	for (const std::string& P : M::LegPlaces())
		if (T->PartMeshes().Contains(FName(UTF8_TO_TCHAR(P.c_str()))) && !S->IsGone(P.c_str()))
			Add(FName(UTF8_TO_TCHAR(P.c_str())), TEXT("STABILISER LEGS"), "legs-drop", M::Read::LegsDrop(*S));
	if (V.HasSlot("coupling")) Add(TEXT("coupling"), TEXT("COUPLING"), "drawbar-play", M::Read::DrawbarPlay(*S));
	if (V.HasSlot("trailerPlug")) Add(TEXT("trailerPlug"), TEXT("TRAILER PLUG"), "plug-pins", M::Read::PlugPins(*S));
	TArray<FName> D;
	if (T->PartMeshes().Contains(FName(TEXT("upg_compressor"))))
	{
		Add(TEXT("upg_compressor"), TEXT("COMPRESSOR"), "air-hiss", S->Engine.Running ? M::Read::AirHissAt(*S) : "none", S->Engine.Running ? FString() : FString(TEXT(" (her engine's stopped)")));
		if (M::UpgradeWorks(*S, M::CompressorPlace) <= 0) D.Add(TEXT("upg_compressor"));
	}
	for (const std::string& P : M::LampPlaces())
	{
		const FName N(UTF8_TO_TCHAR(P.c_str()));
		if (!T->PartMeshes().Contains(N)) continue;
		Add(N, TEXT("LAMP KIT"), "kit-fuse", M::KitLampLit(*S, P) ? "clear" : "blackened");
		if (!M::KitLampLit(*S, P)) D.Add(N);
	}
	Seen = MoveTemp(R);
	Dead = MoveTemp(D);
}

TArray<TPair<FString, FString>> UDIMachineLook::HostAnswersAt(FName Place) const
{
	TArray<TPair<FString, FString>> Out;
	const ADITruck* T = Truck();
	const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S) return Out;
	auto Put = [&Out](const char* Check, const char* Answer) { Out.Emplace(UTF8_TO_TCHAR(Check), UTF8_TO_TCHAR(Answer)); };
	const FString P = Place.ToString();
	const int32 Sd = P.EndsWith(TEXT("R")) ? 1 : 0;
	if (P.StartsWith(TEXT("track")))
	{
		Put("track-lying", M::Read::TrackLying(*S, Sd));
		Put("track-sag", M::Read::SagAnswer(M::TrackSag(*S, Sd)));
	}
	else if (P.StartsWith(TEXT("sprocket"))) Put("sprocket-teeth", M::Read::SprocketTeeth(*S, Sd));
	else if (P.StartsWith(TEXT("wheels"))) Put("hub-heat", M::Read::HubHeat(*S));
	else if (P == TEXT("winch"))
	{
		Put("winch-drum", M::Read::WinchDrum(*S, Electric()));
		Put("cable-strands", M::Read::CableStrands(*S));
	}
	else if (P == TEXT("pto") && S->Engine.Running) Put("pto-shaft", M::Read::PtoShaft(*S));
	else if (P == TEXT("coupling")) Put("drawbar-play", M::Read::DrawbarPlay(*S));
	else if (P == TEXT("trailerPlug")) Put("plug-pins", M::Read::PlugPins(*S));
	else if (P == TEXT("upg_compressor") && S->Engine.Running) Put("air-hiss", M::Read::AirHissAt(*S));
	else if (const FDIMachineReading* R = ReadingAt(Place))
		if (R->Check == FName(TEXT("ram-look")) || R->Check == FName(TEXT("legs-drop")) || R->Check == FName(TEXT("kit-fuse")))
			Out.Emplace(R->Check.ToString(), R->Answer.ToString());
	return Out;
}

FString UDIMachineLook::HostFit(FName Item, FName Place)
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S) return FString();
	const std::string Why = M::FitSpare(*S, TCHAR_TO_UTF8(*Item.ToString()), TCHAR_TO_UTF8(*Place.ToString()));
	HostPublish();
	if (!Why.empty()) return FString(UTF8_TO_TCHAR(Why.c_str()));
	const M::SpareFor* Sp = M::SpareOf(TCHAR_TO_UTF8(*Item.ToString()));
	const FString Name = Sp ? FString(UTF8_TO_TCHAR(Sp->Name)) : FString(TEXT("part"));
	FVector At;
	if (PlaceAt(Place, At)) DIRepairSound::Play(this, EDIRepairSound::Clunk, At, 0.f);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] machine: %s fitted a new %s at %s"), *T->GetName(), *Name, *Place.ToString());
	if (Item == FName(TEXT("trackLink"))) return TEXT("A new link in: slacken her tensioner, walk the track on slowly in first, take it up");
	if (Item == FName(TEXT("tensioner"))) return TEXT("A new tensioner on: take it up with the torque wrench");
	return FString::Printf(TEXT("A new %s fitted"), *Name);
}

FString UDIMachineLook::HostTension(int32 Side, bool bTight)
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S) return FString();
	// (Taking it up is the board's test of it: tensioner-holds, read before it's set, as she was.)
	if (bTight)
		if (UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this)) D->HostLookedAt(T, TEXT("check:tensioner-holds"), TEXT("someone"));
	const std::string Why = M::SetTensioner(*S, Side, bTight);
	HostPublish();
	if (!Why.empty())
	{
		const FString W = UTF8_TO_TCHAR(Why.c_str());
		return W.Left(1).ToUpper() + W.Mid(1);
	}
	FVector At;
	if (PlaceAt(Slot("tensioner", Side), At)) DIRepairSound::Play(this, EDIRepairSound::Stroke, At, 0.f);
	return bTight ? TEXT("Taken up: a few centimetres of sag") : TEXT("Slackened: the idler goes back");
}

FString UDIMachineLook::HostOil(int32 Side)
{
	ADITruck* T = Truck();
	DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S || !S->Spec) return FString();
	const bool bDid = M::OilRoadWheels(*S, Side, S->Spec->Track.OilFrees);
	HostPublish();
	return bDid ? TEXT("Penetrating oil into her hubs: drive her gently to and fro") : TEXT("Oiled: they don't take any more");
}

// ---- every machine: the faults' sounds, layers over her own ----

void UDIMachineLook::PlayLayer(const TCHAR* Name, int32 Variants, const FVector& At, float Volume)
{
	const FString N = FString::Printf(TEXT("%s_%d"), Name, FMath::RandRange(0, FMath::Max(0, Variants - 1)));
	if (USoundBase* Snd = DIRepairSound::Load(*N)) DISoundReach::PlayAt(this, Snd, At, DeadIronSim::EReach::Loud, Volume, FMath::FRandRange(0.96f, 1.04f));
}

// (Layers the host hears of her own events: bits over the machine events'.)
namespace DIMachineLookDetail
{
constexpr int32 LayerSqueal = 1 << 8, LayerPing = 1 << 9, LayerClunk = 1 << 10;
}

void UDIMachineLook::MulticastMachine_Implementation(int32 Events, int32 Side)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	FVector At;
	if ((Events & M::MvJump) && PlaceAt(Slot("sprocket", Side), At)) PlayLayer(TEXT("sprocket_clack"), 2, At, 1.f);
	if ((Events & M::MvFreed) && PlaceAt(Slot("wheels", Side), At)) DIRepairSound::Play(this, EDIRepairSound::Creak, At, 0.f);
	if ((Events & LayerClunk) && PlaceAt(TEXT("coupling"), At)) PlayLayer(TEXT("coupling_clunk"), 2, At, 0.9f);
	if ((Events & LayerPing) && PlaceAt(TEXT("winch"), At)) PlayLayer(TEXT("cable_ping"), 1, At, 0.9f);
	if ((Events & LayerSqueal) && PlaceAt(TEXT("winch"), At)) PlayLayer(TEXT("winch_squeal"), 1, At, 0.7f);
}

void UDIMachineLook::OnTruckEvents(int32 Events)
{
	// The host hears her own events (her clunk, her winch's slip: each plays as it always has, from her
	// own sounds) and adds a fault's layer over it for everyone while the fault is there.
	if (GetOwnerRole() != ROLE_Authority) return;
	const ADITruck* T = Truck();
	const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	if (!S) return;
	int32 Layers = 0;
	if ((Events & DeadIronSim::EvClunk) && S->FaultIn("coupling", "worn") > 0) Layers |= LayerClunk;
	if (Events & DeadIronSim::EvWinchSlip)
	{
		if (M::CableFrayed(*S)) Layers |= LayerPing;
		else if (S->FaultIn("winch", "clutch") > 0) Layers |= LayerSqueal;
	}
	if (Layers) MulticastMachine(Layers, 0);
}

void UDIMachineLook::OnRep_Hiss()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (bHiss && !HissLoop)
	{
		USoundBase* Snd = DIRepairSound::Load(TEXT("air_hiss_0"));
		if (!Snd || !GetOwner()) return;
		HissLoop = NewObject<UAudioComponent>(GetOwner(), TEXT("AirHiss"));
		HissLoop->SetupAttachment(GetOwner()->GetRootComponent());
		HissLoop->SetSound(Snd);
		HissLoop->bAutoActivate = false;
		HissLoop->SetVolumeMultiplier(0.45f);
		DISoundReach::Apply(HissLoop, DeadIronSim::EReach::Machine);
		HissLoop->RegisterComponent();
	}
	if (!HissLoop) return;
	if (bHiss && !HissLoop->IsPlaying()) HissLoop->Play();
	if (!bHiss && HissLoop->IsPlaying()) HissLoop->Stop();
}
