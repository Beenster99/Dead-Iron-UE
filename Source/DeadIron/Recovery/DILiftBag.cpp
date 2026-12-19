#include "Recovery/DILiftBag.h"

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fix/DIEngineAudio.h"
#include "Fix/DIFixComponent.h"
#include "Game/DISoundBank.h"
#include "Game/DISoundReach.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Physics/DIRope.h"
#include "Recovery/DILiftBagTest.h"
#include "Sound/SoundWave.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

const FName ADILiftBag::Item(TEXT("liftBag"));

namespace DILiftBagDetail
{
// The bag's tube (Tools/tools/blender_hand_tools.py liftBagTube: blown round, Diameter across and Length long, its
// length along +x, its bottom on z = 0), squashed to its height by scale; a plain box stands in until it is imported.
const TCHAR* TubeMesh = TEXT("/Game/Tools/SM_LiftBagTube.SM_LiftBagTube");
const TCHAR* CubeMesh = TEXT("/Engine/BasicShapes/Cube.Cube");

// The ground as the bag lies on it: traced, as the trucks' bodies meet it (the made ground, not the sim's survey).
struct FTraceGround : DeadIronSim::ITerrain
{
	const UWorld* W = nullptr;
	double Fallback = 0;
	double Height(double X, double Z) const override
	{
		const FVector From = DITruckFrame::ToUnreal(DeadIronSim::V3(X, Fallback + 6, Z)), To = DITruckFrame::ToUnreal(DeadIronSim::V3(X, Fallback - 6, Z));
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DILiftBagGround), false);
		if (W && W->LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return DITruckFrame::FromUnreal(Hit.ImpactPoint).y;
		return Fallback;
	}
	double Softness(double, double) const override { return 0; }
	int Surface(double, double) const override { return 0; }
};
} // namespace DILiftBagDetail
using namespace DILiftBagDetail;

// ---- the bag ----

ADILiftBag::ADILiftBag()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(20.f);
	PrimaryActorTick.bCanEverTick = true;
	// (After the trucks are drawn this frame: its hose leaves her tailpipe where she is shown.)
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void ADILiftBag::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADILiftBag, BagOwner);
	DOREPLIFETIME(ADILiftBag, Middle);
	DOREPLIFETIME(ADILiftBag, Yaw);
	DOREPLIFETIME(ADILiftBag, LiftCm);
	DOREPLIFETIME(ADILiftBag, LoadN);
	DOREPLIFETIME(ADILiftBag, Pressure);
	DOREPLIFETIME(ADILiftBag, Feed);
	DOREPLIFETIME(ADILiftBag, HoseOn);
	DOREPLIFETIME(ADILiftBag, Pumper);
	DOREPLIFETIME(ADILiftBag, bFilling);
}

float ADILiftBag::HalfLengthCm() const
{
	const UDILiftBagSubsystem* S = UDILiftBagSubsystem::Get(this);
	return float((S ? S->Tuning().Length : 2.0) * 50.0);
}

FVector ADILiftBag::Along() const { return FRotator(0.f, Yaw, 0.f).Vector(); }

FVector ADILiftBag::Mouth() const { return FVector(Middle) + Along() * (HalfLengthCm() + 5.f) + FVector(0, 0, 5.f); }

FVector ADILiftBag::Top() const { return FVector(Middle) + FVector(0, 0, LiftCm); }

FVector ADILiftBag::HoseEnd() const
{
	FVector At;
	if (Feed == uint8(DeadIronSim::EBagFeed::Exhaust) && UDILiftBagSubsystem::ExhaustOf(HoseOn, At)) return At;
	if (Feed == uint8(DeadIronSim::EBagFeed::Pump) && IsValid(Pumper))
	{
		// (The pump under the pumper's foot, a little ahead of them.)
		const ACharacter* C = Cast<ACharacter>(Pumper);
		const float Down = C ? C->GetSimpleCollisionHalfHeight() : 90.f;
		return Pumper->GetActorLocation() - FVector(0, 0, Down - 6.f) + Pumper->GetActorForwardVector().GetSafeNormal2D() * 35.f;
	}
	// (Off anything: lying on the ground on from its mouth.)
	return Mouth() + Along() * 120.f;
}

void ADILiftBag::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() == NM_DedicatedServer) return;
	Draw(DeltaSeconds);
	Sounds(DeltaSeconds);
}

void ADILiftBag::Draw(float Dt)
{
	const UDILiftBagSubsystem* S = UDILiftBagSubsystem::Get(this);
	const DeadIronSim::LiftBagTuning T = S ? S->Tuning() : DeadIronSim::LiftBagTuning();
	if (!Tube)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TubeMesh, nullptr, LOAD_Quiet | LOAD_NoWarn);
		bStandIn = !Mesh;
		if (!Mesh)
		{
			UE_LOG(LogDeadIron, Warning, TEXT("Lifting bag: %s isn't imported (Tools/tools/ue_import_tools.py): a box stands in"), TubeMesh);
		}
		if (!Mesh) Mesh = LoadObject<UStaticMesh>(nullptr, CubeMesh);
		Tube = NewObject<UStaticMeshComponent>(this, TEXT("Tube"));
		Tube->SetupAttachment(Root);
		Tube->SetUsingAbsoluteLocation(true);
		Tube->SetUsingAbsoluteRotation(true);
		Tube->SetUsingAbsoluteScale(true);
		Tube->SetStaticMesh(Mesh);
		// (Only seen: the bag's push on a truck is the sim's, and its shape must never shove her.)
		Tube->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Tube->SetCastShadow(true);
		Tube->RegisterComponent();
		Hose = UDIRopeComponent::Make(this, TEXT("bagHose"), float(T.Hose * 100.0) + 100.f);
	}
	// Its height eases to the host's (sent 20 times a second).
	ShownLift = ShownLift < 0.f ? LiftCm : FMath::FInterpTo(ShownLift, LiftCm, Dt, 10.f);
	const double Y = FMath::Clamp(double(ShownLift) / 100.0, T.Flat, T.Diameter);
	const double Wide = DeadIronSim::BagSection(T, Y).Flat + Y;   // across, squashed: its flat and the rounded sides
	const FQuat Rot = FRotator(0.f, Yaw, 0.f).Quaternion();
	if (bStandIn)
	{
		Tube->SetWorldLocationAndRotation(FVector(Middle) + FVector(0, 0, Y * 50.0), Rot);
		Tube->SetWorldScale3D(FVector(T.Length, Wide, Y));
	}
	else
	{
		Tube->SetWorldLocationAndRotation(FVector(Middle), Rot);
		Tube->SetWorldScale3D(FVector(1.0, Wide / T.Diameter, Y / T.Diameter));
	}
	if (Hose) Hose->Lay(Mouth(), HoseEnd(), float(T.Hose * 100.0));
}

UAudioComponent* ADILiftBag::Loop(const TCHAR* Name, const TCHAR* Sound)
{
	USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), Sound);
	if (!S) return nullptr;
	if (USoundWave* Wv = Cast<USoundWave>(S)) Wv->bLooping = true;
	UAudioComponent* A = NewObject<UAudioComponent>(this, Name);
	A->bAutoActivate = false;
	A->bAutoDestroy = false;
	A->SetupAttachment(Root);
	A->SetUsingAbsoluteLocation(true);
	A->SetSound(S);
	A->RegisterComponent();
	DISoundReach::Apply(A, DeadIronSim::EReach::Tool);
	return A;
}

void ADILiftBag::Sounds(float Dt)
{
	// Filling: the rush of gas into it at its mouth (from an exhaust it throbs with her revs); a creak of its rubber now and
	// then as it takes her weight. Hose off with gas in it: its valve's rush, falling away as it goes down. One looping voice
	// each (sounds must not oscillate: a steady loop, not overlapping grains).
	const bool bVent = Feed == uint8(DeadIronSim::EBagFeed::None) && Pressure > 300.f;
	if (bFilling && !FillVoice) FillVoice = Loop(TEXT("BagFill"), TEXT("sc_bag_fill_loop"));
	if (bVent && !VentVoice) VentVoice = Loop(TEXT("BagVent"), TEXT("sc_bag_vent_loop"));
	auto Run = [Dt](UAudioComponent* A, bool bOn, const FVector& At, float Level, float Pitch) {
		if (!A) return;
		A->SetWorldLocation(At);
		if (bOn)
		{
			A->SetVolumeMultiplier(Level);
			A->SetPitchMultiplier(Pitch);
			if (!A->IsPlaying()) A->FadeIn(0.15f, 1.f);
		}
		else if (A->IsPlaying()) A->FadeOut(0.25f, 0.f);
		(void)Dt;
	};
	const float Bar = Pressure / 100000.f;
	float Pitch = 0.9f + 0.4f * FMath::Clamp(Bar, 0.f, 1.f);
	if (Feed == uint8(DeadIronSim::EBagFeed::Exhaust) && IsValid(HoseOn)) Pitch *= FMath::Clamp(0.75f + HoseOn->ShownRpm() / 4000.f, 0.75f, 1.3f);
	Run(FillVoice, bFilling, Mouth(), 0.55f + 0.35f * FMath::Clamp(Bar * 1.5f, 0.f, 1.f), Pitch);
	// (Its valve's rush as the square root of what pushes it out, as a tyre's hiss: loud at first, a sigh at the end.)
	const float Flow = FMath::Sqrt(FMath::Clamp(Pressure / 50000.f, 0.f, 1.f));
	Run(VentVoice, bVent, Mouth(), 0.25f + 0.7f * Flow, 0.8f + 0.25f * Flow);
	// A creak as it takes weight or gives it up.
	CreakFor -= Dt;
	if (LoadN > 2000.f && FMath::Abs(LiftCm - LastLift) > 1.5f && CreakFor <= 0.f)
	{
		DISoundBank::Play(this, TEXT("bag_creak"), Top(), FMath::Clamp(LoadN / 40000.f, 0.4f, 1.2f));
		CreakFor = FMath::FRandRange(1.2f, 2.6f);
		LastLift = LiftCm;
	}
	if (LastLift == 0.f) LastLift = LiftCm;
}

void ADILiftBag::MulticastSound_Implementation(const FString& Name, FVector_NetQuantize At)
{
	if (GetNetMode() != NM_DedicatedServer) DISoundBank::Play(this, Name, At);
}

// ---- the host's bags ----

UDILiftBagSubsystem* UDILiftBagSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDILiftBagSubsystem>() : nullptr;
}

bool UDILiftBagSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDILiftBagSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDILiftBagSubsystem, STATGROUP_Tickables); }

void UDILiftBagSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	std::string Err;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sim/Recovery/liftbag.json"));
	if (!DeadIronSim::LiftBagTuning::LoadFile(TCHAR_TO_UTF8(*Path), T, &Err))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("Lifting bag: %s didn't load (%s): its own numbers instead"), *Path, UTF8_TO_TCHAR(Err.c_str()));
	}
	if (InWorld.GetNetMode() == NM_Client) return;
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
	{
		Trucks->AddPulls(this);
		bHooked = true;
	}
	ADILiftBagTest::StartIfAsked(&InWorld);
}

void UDILiftBagSubsystem::Deinitialize()
{
	if (bHooked)
		if (UWorld* W = GetWorld())
			if (UDITruckSubsystem* Trucks = W->GetSubsystem<UDITruckSubsystem>()) Trucks->RemovePulls(this);
	bHooked = false;
	Host.Reset();
	Laid.Reset();
	PhysBags.Reset();
	PhysBoxes.Reset();
	Super::Deinitialize();
}

ADILiftBag* UDILiftBagSubsystem::BagOf(const APawn* P) const
{
	if (!P) return nullptr;
	// (Clients find theirs among the replicated bags; the host keeps its own list.)
	if (const UWorld* W = GetWorld())
		if (W->GetNetMode() == NM_Client)
		{
			for (TActorIterator<ADILiftBag> It(W); It; ++It)
				if (It->BagOwner == P) return *It;
			return nullptr;
		}
	for (ADILiftBag* B : Laid)
		if (IsValid(B) && B->BagOwner == P) return B;
	return nullptr;
}

bool UDILiftBagSubsystem::ExhaustOf(const ADITruck* Tr, FVector& Out)
{
	const UDIFixComponent* F = IsValid(Tr) ? Tr->FindComponentByClass<UDIFixComponent>() : nullptr;
	if (!F) return false;
	Out = F->ExhaustAt();
	return true;
}

ADITruck* UDILiftBagSubsystem::ExhaustNear(const ADILiftBag* B, FVector* At) const
{
	const UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!B || !Trucks) return nullptr;
	ADITruck* Best = nullptr;
	double BestD = T.Hose * 100.0;
	for (ADITruck* Tr : Trucks->All())
	{
		FVector E;
		if (!ExhaustOf(Tr, E)) continue;
		const double D = FVector::Dist(E, B->Mouth());
		if (D <= BestD)
		{
			BestD = D;
			Best = Tr;
			if (At) *At = E;
		}
	}
	return Best;
}

bool UDILiftBagSubsystem::Near(const APawn* P, const FVector& At, float Cm) const
{
	return P && FVector::Dist2D(P->GetActorLocation(), At) <= Cm;
}

const DeadIronSim::BagBody* UDILiftBagSubsystem::BoxOf(ADITruck* Truck)
{
	if (!IsValid(Truck) || !Truck->Sim()) return nullptr;
	if (const DeadIronSim::BagBody* Had = Boxes.Find(Truck)) return Had;
	// Her whole shape (cab, roof, body), not only the points the sim's body rubs the ground with: the bounds of what
	// collides on her, in her actor's frame (its origin her centre of mass), into her design frame.
	DeadIronSim::BagBody B = DeadIronSim::BodyBoxOf(*Truck->Sim());
	const FBox Local = Truck->CalculateComponentsBoundingBoxInLocalSpace(false, false);
	if (Local.IsValid)
	{
		const DeadIronSim::V3 Com = Truck->Sim()->Kit().Com;
		for (int32 c = 0; c < 8; c++)
		{
			const FVector P((c & 1) ? Local.Max.X : Local.Min.X, (c & 2) ? Local.Max.Y : Local.Min.Y, (c & 4) ? Local.Max.Z : Local.Min.Z);
			const DeadIronSim::V3 D = DITruckFrame::FromUnreal(P) + Com;
			B.Lo = DeadIronSim::V3(FMath::Min(B.Lo.x, D.x), FMath::Min(B.Lo.y, D.y), FMath::Min(B.Lo.z, D.z));
			B.Hi = DeadIronSim::V3(FMath::Max(B.Hi.x, D.x), FMath::Max(B.Hi.y, D.y), FMath::Max(B.Hi.z, D.z));
		}
	}
	// (No more than 5 m up or 8 m along from her middle: a long thing hung on her, a hose or a rope, isn't her shape.)
	const DeadIronSim::V3 C = Truck->Sim()->Kit().Com;
	B.Lo = DeadIronSim::V3(FMath::Max(B.Lo.x, C.x - 2.0), FMath::Max(B.Lo.y, 0.0), FMath::Max(B.Lo.z, C.z - 8.0));
	B.Hi = DeadIronSim::V3(FMath::Min(B.Hi.x, C.x + 2.0), FMath::Min(B.Hi.y, 5.0), FMath::Min(B.Hi.z, C.z + 8.0));
	return &Boxes.Add(Truck, B);
}

void UDILiftBagSubsystem::Publish(ADILiftBag* B, const FHostBag& H)
{
	const DeadIronSim::LiftBag& S = H.Sim;
	const double Gy = (S.Ground[0] + S.Ground[1] + S.Ground[2]) / 3.0;
	B->Middle = DITruckFrame::ToUnreal(DeadIronSim::V3(S.X, Gy, S.Z));
	// (The sim's heading runs along (sin, cos) in x, z; Unreal's x, y are the sim's x, z.)
	B->Yaw = float(FMath::RadiansToDegrees(FMath::Atan2(FMath::Cos(S.Yaw), FMath::Sin(S.Yaw))));
	B->LiftCm = float(S.Lift * 100.0);
	B->LoadN = float(S.Load);
	B->Pressure = float(DeadIronSim::BagPressure(T, S.Gas, S.Lift));
	B->Feed = uint8(S.Feed);
	B->SetActorLocation(FVector(B->Middle));
}

ADILiftBag* UDILiftBagSubsystem::HostLayAt(APawn* P, const DeadIronSim::LiftBag& Sim)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return nullptr;
	FActorSpawnParameters Sp;
	Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADILiftBag* B = W->SpawnActor<ADILiftBag>(ADILiftBag::StaticClass(), FTransform(DITruckFrame::ToUnreal(DeadIronSim::V3(Sim.X, 0, Sim.Z))), Sp);
	if (!B) return nullptr;
	B->BagOwner = P;
	FHostBag H;
	H.Sim = Sim;
	FTraceGround G;
	G.W = W;
	G.Fallback = DITruckFrame::FromUnreal(P ? P->GetActorLocation() : FVector::ZeroVector).y - 1.0;
	DeadIronSim::StepBag(T, H.Sim, 0.0, 0.0, G, {});
	Laid.Add(B);
	Publish(B, Host.Add(B, H));
	return B;
}

const DeadIronSim::LiftBag* UDILiftBagSubsystem::SimOf(const ADILiftBag* B) const
{
	const FHostBag* H = Host.Find(const_cast<ADILiftBag*>(B));
	return H ? &H->Sim : nullptr;
}

bool UDILiftBagSubsystem::HostLay(APawn* P, ADITruck* Truck, FString* Why)
{
	auto No = [Why](const TCHAR* S) {
		if (Why) *Why = S;
		return false;
	};
	UDIKitComponent* K = UDIKitComponent::Of(P);
	if (!K || K->InHand() != ADILiftBag::Item) return No(TEXT("The lifting bag isn't in your hands"));
	if (BagOf(P)) return No(TEXT("Your lifting bag is already laid out: roll it up first"));
	if (!IsValid(Truck) || !Truck->SimState() || !Truck->Sim()) return No(TEXT("No truck there"));
	const float Reach = float((T.LayNear + T.LayReach) * 100.0);
	if (!Near(P, Truck->GetActorLocation(), Reach)) return No(TEXT("Go nearer the truck to lay the bag"));
	const DeadIronSim::BagBody* Box = BoxOf(Truck);
	const DeadIronSim::V3 Me = DITruckFrame::FromUnreal(P->GetActorLocation());
	DeadIronSim::LiftBag Sim;
	if (!Box) return No(TEXT("No truck there"));
	// Lying over: where it stands her up. On her wheels (bogged, or to get planks or a wheel under her): under her
	// chassis at the side or end you stand by, to lift it out of the ruts (the person, 19 Dec 2026).
	Sim.Under = !Truck->IsOver();
	const bool bSpot = Sim.Under ? DeadIronSim::BagSpotUnder(T, *Box, *Truck->Sim(), *Truck->SimState(), Me.x, Me.z, Sim.X, Sim.Z, Sim.Yaw)
								 : DeadIronSim::BagSpot(T, *Box, *Truck->Sim(), *Truck->SimState(), Me.x, Me.z, Sim.X, Sim.Z, Sim.Yaw);
	if (!bSpot) return No(TEXT("The bag won't go under that truck as it lies"));
	// Its mouth (the +along end) toward her exhaust, so its hose reaches it.
	FVector E;
	if (ExhaustOf(Truck, E))
	{
		const DeadIronSim::V3 Ex = DITruckFrame::FromUnreal(E);
		if ((Ex.x - Sim.X) * FMath::Sin(Sim.Yaw) + (Ex.z - Sim.Z) * FMath::Cos(Sim.Yaw) < 0) Sim.Yaw += PI;
	}
	ADILiftBag* B = HostLayAt(P, Sim);
	if (!B) return No(TEXT("The bag couldn't be laid there"));
	K->HostSetTool(NAME_None);
	B->MulticastSound(TEXT("bag_lay"), B->Top());
	UE_LOG(LogDeadIron, Log, TEXT("Lifting bag: %s laid one by %s at %s"), *GetNameSafe(P), *Truck->GetName(), *FVector(B->Middle).ToString());
	return true;
}

bool UDILiftBagSubsystem::HostHoseOn(APawn* P, ADILiftBag* B, FString* Why)
{
	FHostBag* H = Host.Find(B);
	if (!H || !Near(P, B->Mouth(), 400.f))
	{
		if (Why) *Why = TEXT("Go to the bag's hose");
		return false;
	}
	FVector At;
	ADITruck* Tr = ExhaustNear(B, &At);
	if (!Tr)
	{
		if (Why) *Why = FString::Printf(TEXT("No exhaust within the hose's %.0f m: park a running truck by the bag, or tread it up with the foot pump"), T.Hose);
		return false;
	}
	H->Sim.Feed = DeadIronSim::EBagFeed::Exhaust;
	B->HoseOn = Tr;
	B->Pumper = nullptr;
	Publish(B, *H);
	B->MulticastSound(TEXT("bag_hose"), At);
	return true;
}

bool UDILiftBagSubsystem::HostHoseOff(APawn* P, ADILiftBag* B, FString* Why)
{
	FHostBag* H = Host.Find(B);
	if (!H || !(Near(P, B->Mouth(), 400.f) || Near(P, B->HoseEnd(), 400.f)))
	{
		if (Why) *Why = TEXT("Go to the bag's hose");
		return false;
	}
	H->Sim.Feed = DeadIronSim::EBagFeed::None;
	B->MulticastSound(TEXT("bag_hose"), B->HoseEnd());
	B->HoseOn = nullptr;
	B->Pumper = nullptr;
	Publish(B, *H);
	return true;
}

bool UDILiftBagSubsystem::HostPump(APawn* P, ADILiftBag* B, float Seconds, FString* Why)
{
	FHostBag* H = Host.Find(B);
	const UDIKitComponent* K = UDIKitComponent::Of(P);
	if (!H || !K || K->InHand() != FName(TEXT("pump")) || !Near(P, B->Mouth(), 500.f))
	{
		if (Why) *Why = TEXT("Stand by the bag with the foot pump in hand");
		return false;
	}
	// (Its hose comes off an exhaust onto the pump.)
	H->Sim.Feed = DeadIronSim::EBagFeed::Pump;
	B->HoseOn = nullptr;
	B->Pumper = P;
	H->PumpLeft = FMath::Min(H->PumpLeft + double(FMath::Clamp(Seconds, 0.f, 0.3f)), 0.4);
	return true;
}

bool UDILiftBagSubsystem::HostRollUp(APawn* P, ADILiftBag* B, FString* Why)
{
	FHostBag* H = Host.Find(B);
	if (!H || !Near(P, FVector(B->Middle), 500.f))
	{
		if (Why) *Why = TEXT("Go to the bag");
		return false;
	}
	if (B->BagOwner != P)
	{
		if (Why) *Why = TEXT("It's someone else's bag: they roll it up");
		return false;
	}
	if (H->Sim.Feed != DeadIronSim::EBagFeed::None || H->Sim.Lift > T.Diameter * 0.25)
	{
		if (Why) *Why = TEXT("Take its hose off and let it down first");
		return false;
	}
	B->MulticastSound(TEXT("bag_lay"), B->Top());
	Remove(B);
	return true;
}

void UDILiftBagSubsystem::Remove(ADILiftBag* B)
{
	Host.Remove(B);
	Laid.Remove(B);
	if (IsValid(B)) B->Destroy();
}

void UDILiftBagSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client || Laid.Num() == 0) return;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const double Dt = FMath::Min(double(DeltaTime), 0.1);
	TArray<ADILiftBag*> Gone;
	for (ADILiftBag* B : Laid)
	{
		FHostBag* H = IsValid(B) ? Host.Find(B) : nullptr;
		if (!H || !IsValid(B->BagOwner))
		{
			// (Its owner left: it goes with them.)
			Gone.Add(B);
			continue;
		}
		DeadIronSim::LiftBag& S = H->Sim;
		const double P = DeadIronSim::BagPressure(T, S.Gas, S.Lift);
		double In = 0;
		if (S.Feed == DeadIronSim::EBagFeed::Exhaust)
		{
			// Its hose stays on the exhaust while it reaches; pulled past its length (the truck driven off) it comes off.
			FVector E;
			ADITruck* Tr = B->HoseOn;
			if (!ExhaustOf(Tr, E) || FVector::Dist(E, B->Mouth()) > T.Hose * 100.0 + 50.0)
			{
				S.Feed = DeadIronSim::EBagFeed::None;
				B->HoseOn = nullptr;
				B->MulticastSound(TEXT("bag_hose"), B->HoseEnd());
			}
			else if (Tr->SimState()) In = DeadIronSim::ExhaustFlow(T, *Tr->SimState(), P);
		}
		else if (S.Feed == DeadIronSim::EBagFeed::Pump)
		{
			// On the pump while its pumper stands by with it in hand (its valve holds the bag up between treads).
			const UDIKitComponent* K = UDIKitComponent::Of(B->Pumper);
			if (!K || K->InHand() != FName(TEXT("pump")) || !Near(B->Pumper, B->Mouth(), 600.f))
			{
				S.Feed = DeadIronSim::EBagFeed::None;
				B->Pumper = nullptr;
			}
			else if (H->PumpLeft > 0)
			{
				In = DeadIronSim::PumpFlow(T, P);
				H->PumpLeft = FMath::Max(0.0, H->PumpLeft - Dt);
			}
		}
		// What is over it: the trucks near it, with their shapes.
		std::vector<DeadIronSim::BagTruck> Over;
		if (Trucks)
			for (ADITruck* Tr : Trucks->All())
			{
				const DeadIronSim::BagBody* Box = BoxOf(Tr);
				if (!Box || !Tr->SimState() || FVector::Dist2D(Tr->GetActorLocation(), FVector(B->Middle)) > 1500.f) continue;
				Over.push_back({Tr->SimState(), Tr->Sim(), *Box});
			}
		FTraceGround G;
		G.W = W;
		G.Fallback = (S.Ground[0] + S.Ground[1] + S.Ground[2]) / 3.0;
		const double Was = S.Gas;
		DeadIronSim::StepBag(T, S, Dt, In, G, Over);
		B->bFilling = S.Gas > Was + 1e-6;
		Publish(B, *H);
	}
	for (ADILiftBag* B : Gone) Remove(B);
}

void UDILiftBagSubsystem::PrepareStep()
{
	// (Game thread, once a tick: what the physics thread's AddPulls reads.)
	PhysBags.Reset();
	PhysBoxes.Reset();
	for (const TPair<TObjectPtr<ADILiftBag>, FHostBag>& KV : Host)
		if (KV.Value.Sim.Gas > 0) PhysBags.Add(KV.Value.Sim);
	if (PhysBags.Num() == 0) return;
	if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
		for (ADITruck* Tr : Trucks->All())
			if (const DeadIronSim::BagBody* Box = BoxOf(Tr)) PhysBoxes.Add(Tr, *Box);
}

void UDILiftBagSubsystem::AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out)
{
	// (Physics thread with Chaos bodies: only what PrepareStep made ready.)
	if (PhysBags.Num() == 0 || !Truck) return;
	const DeadIronSim::BagBody* Box = PhysBoxes.Find(Truck);
	const DeadIronSim::TruckSim* Sim = Truck->Sim();
	if (!Box || !Sim) return;
	for (const DeadIronSim::LiftBag& B : PhysBags) DeadIronSim::BagPush(T, B, *Box, *Sim, S, Out);
}
