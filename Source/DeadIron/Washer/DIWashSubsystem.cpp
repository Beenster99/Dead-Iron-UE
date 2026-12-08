#include "Washer/DIWashSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Mud/DIMudSubsystem.h"
#include "Misc/Paths.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/SimJson.h"
#include "Washer/DIPressureWasher.h"
#include "Washer/DIWashTest.h"
#include "Washer/DIWasherHands.h"
#include "Wet/DIWetSubsystem.h"

namespace DIWashSubsystemDetail
{
// The machine's tags: the shed builder's Prop:<prop>, or a level actor's DIGearKind_<prop>. (Its DIUpgrade_wash_bay
// tag shows or hides it with the upgrade: Upgrades/.)
bool IsMachine(const AActor* A)
{
	static const FName Prop(TEXT("Prop:pressure_washer"));
	static const FName Gear(TEXT("DIGearKind_pressure_washer"));
	return A && (A->ActorHasTag(Prop) || A->ActorHasTag(Gear));
}
} // namespace DIWashSubsystemDetail
using namespace DIWashSubsystemDetail;

UDIWashSubsystem* UDIWashSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIWashSubsystem>() : nullptr;
}

bool UDIWashSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIWashSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWashSubsystem, STATGROUP_Tickables); }

const DeadIronWash::WashTuning& UDIWashSubsystem::Tune()
{
	static DeadIronWash::WashTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Washer/washer.json"));
		DeadIronSim::Json J;
		std::string Err;
		if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !DeadIronWash::ReadWash(J, T, &Err))
		{
			T = DeadIronWash::WashTuning();
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] washer: can't read %s (%s): its defaults"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		}
	}
	return T;
}

void UDIWashSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Tune();
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
	ADIWashTest::StartIfAsked(&InWorld);
}

void UDIWashSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIWashSubsystem::Tick(float)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	const double Now = W->GetTimeSeconds();
	if (Now - LookedAt > 3.0)
	{
		LookedAt = Now;
		FindMachines(*W);
		for (auto It = Maps.CreateIterator(); It; ++It)
			if (!It.Key().IsValid()) It.RemoveCurrent();
	}
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Got = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Got)
	{
		ADICharacter* P = Cast<ADICharacter>(A.Get());
		if (!P || P->FindComponentByClass<UDIWasherHands>()) continue;
		UDIWasherHands* H = NewObject<UDIWasherHands>(P, TEXT("WasherHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

void UDIWashSubsystem::FindMachines(UWorld& W)
{
	TSet<AActor*> Have;
	for (int32 I = Made.Num() - 1; I >= 0; --I)
	{
		ADIPressureWasher* Wa = Made[I].Get();
		if (!Wa || !IsValid(Wa->MachineOf()))
		{
			if (Wa) Wa->Destroy();
			Made.RemoveAt(I);
			continue;
		}
		Have.Add(Wa->MachineOf());
	}
	for (TActorIterator<AActor> It(&W); It; ++It)
	{
		AActor* A = *It;
		if (!IsMachine(A) || Have.Contains(A) || A->IsA<ADIPressureWasher>()) continue;
		if (ADIPressureWasher* Wa = ADIPressureWasher::SpawnFor(A))
		{
			Made.Add(Wa);
			Have.Add(A);
		}
	}
}

TArray<ADIPressureWasher*> UDIWashSubsystem::Washers() const
{
	TArray<ADIPressureWasher*> Out;
	for (const TWeakObjectPtr<ADIPressureWasher>& W : Made)
		if (W.IsValid()) Out.Add(W.Get());
	return Out;
}

const DeadIronWash::WashMap* UDIWashSubsystem::MapOf(const ADITruck* Truck) const
{
	const FTruckWash* E = Maps.Find(TWeakObjectPtr<ADITruck>(const_cast<ADITruck*>(Truck)));
	return E ? &E->Map : nullptr;
}

void UDIWashSubsystem::Extent(const ADITruck* Truck, double& Z0, double& Z1, double& HalfX)
{
	// Her part's boxes in her design frame (Unreal axes, cm: X across, Y along, Z up), as the mud does (Mud/).
	const FTransform Design = Truck->DesignFrame();
	TArray<UStaticMeshComponent*> Meshes;
	Truck->GetComponents<UStaticMeshComponent>(Meshes);
	FBox All(ForceInit);
	for (UStaticMeshComponent* C : Meshes)
	{
		if (!C || !C->IsVisible() || C->bHiddenInGame || !C->GetStaticMesh()) continue;
		const FBox U = C->CalcBounds(C->GetComponentTransform().GetRelativeTransform(Design)).GetBox();
		// (Not her: anything bigger than a truck, or kept well off her, such as an instanced mesh left at the
		// world's origin with its spare instances parked far off: 0.11.0 build 23's exhaust puffs stretched her
		// "along" to 2.8 km, so every wash cell was kilometres long.)
		if (!U.IsValid || U.GetSize().GetMax() > 1500.0 || U.ComputeSquaredDistanceToPoint(FVector::ZeroVector) > FMath::Square(1500.0)) continue;
		if (C->IsA<UInstancedStaticMeshComponent>()) continue;
		All += U;
	}
	if (!All.IsValid) All = FBox(FVector(-100, -250, 0), FVector(100, 250, 200));
	Z0 = All.Min.Y / 100.0;
	Z1 = All.Max.Y / 100.0;
	HalfX = FMath::Max(FMath::Abs(All.Min.X), FMath::Abs(All.Max.X)) / 100.0;
}

ADITruck* UDIWashSubsystem::HostSprayed(ADIPressureWasher* W, float Held)
{
	if (!W || !W->HasAuthority() || !W->HasPower() || !W->GunHolder()) return nullptr;
	W->HostSpray();
	const DeadIronWash::WashTuning& T = Tune();
	const FDIWasherHit H = W->AimHit();
	ADITruck* Truck = H.Truck.Get();
	UDIWetSubsystem* Wet = UDIWetSubsystem::Get(this);
	DeadIronSim::FBodyWet Body;
	// (Off her a moment, past her end on a sweep, or between her and the next: the washer still tells her share,
	// the truck it was washing, until the jet meets another. Her share is hers, not where it's aimed.)
	if (!Truck || !Wet || !Wet->HostBody(Truck, Body)) return nullptr;
	FTruckWash& E = Maps.FindOrAdd(Truck);
	// Begun again when she's been out in the mud since (any band muddier than when last sprayed), or never begun.
	bool bMuddier = false;
	for (int32 B = 0; B < DeadIronSim::WetBands; ++B) bMuddier = bMuddier || Body.Dirt[size_t(B)] > E.Seen[size_t(B)] + T.MuddierBy;
	if (!E.Map.bBegun || bMuddier)
	{
		double Z0 = 0, Z1 = 0, HalfX = 1;
		Extent(Truck, Z0, Z1, HalfX);
		DeadIronWash::Begin(E.Map, Body.Dirt, Z0, Z1, HalfX, T);
		E.bSaidClean = false;
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] washer: washing %s (%.1f to %.1f m along, %d cells a side, %.0f%% clean)"), *Truck->GetName(), Z0, Z1, E.Map.Cols,
			DeadIronWash::CleanShare(E.Map, T) * 100.0);
	}
	// Clean already (or washed clean, until she's muddy again): say so once, nothing more to do.
	if (E.bSaidClean || DeadIronWash::CleanShare(E.Map, T) >= 1.0)
	{
		W->HostWashing(Truck, 1.0);
		if (!E.bSaidClean)
			if (APawn* By = W->GunHolder())
				if (UDIWasherHands* Hands = By->FindComponentByClass<UDIWasherHands>()) Hands->ClientSay(TEXT("She's clean already"));
		E.bSaidClean = true;
		return Truck;
	}
	E.Seen = Body.Dirt;
	// Where the jet's drops struck her, as this machine's GPU found them (each traced to her real shape: under her
	// arches, her wheels), each a drop's share of a second's washing there: so what the host counts washed is
	// where her coat came clean on its screen, and no more than struck her. (Her frame: m, x across, y up from
	// her ground line, z along.) A dedicated server draws nothing: there, where the jet's aim meets her.
	TArray<FVector> Struck;
	UDIMudSubsystem* Mud = UDIMudSubsystem::Get(this);
	if (Mud && Mud->TakeJetHitsOn(Truck, Struck))
	{
		for (const FVector& At : Struck)
			DeadIronWash::WashAt(E.Map, DITruckFrame::FromUnreal(Truck->DesignFrame().InverseTransformPosition(At)), 1.0 / UDIMudSubsystem::JetDropsPerS, T);
	}
	else
	{
		const DeadIronSim::V3 P = DITruckFrame::FromUnreal(Truck->DesignFrame().InverseTransformPosition(H.At));
		DeadIronWash::WashAt(E.Map, P, FMath::Clamp<double>(Held, 0.0, 0.5), T);
	}
	// Her bands' dirt is left as it was until the finish: lowered band by band it showed her wheels coming clean
	// wherever the jet was aimed (0.8.0). Nor is she made wet all over: wet, her mud and tyres turn near black and
	// read as clean (0.9.0, "wheels instantly clean"). What comes off is the mud where the jet hits, her coat and
	// her band mud there (the coat's A, washed by the Niagara system's drops where they strike: UDIMudSubsystem::JetWater; drawn by Tools/mud/mud_look.hlsl), each machine its own
	// (ADIPressureWasher::Spraying), soaked just there.
	const double Share = DeadIronWash::CleanShare(E.Map, T);
	W->HostWashing(Truck, Share);
	if (DeadIronWash::Done(E.Map, T))
	{
		// 80%: the rest comes off by itself (the wash bay's full hose-down), and every machine clears her coat.
		Wet->HostHoseDown(Truck);
		W->HostFinished(Truck);
		E.bSaidClean = true;
		// (Her map stays, clean, so the jet on her again says she's clean until she's muddy again.)
		std::array<double, DeadIronSim::WetBands> Clean{};
		Clean.fill(-DeadIronSim::BodyWetConfig().MostClean);
		DeadIronWash::Begin(E.Map, Clean, E.Map.Z0, E.Map.Z1, E.Map.HalfX, T);
		E.Seen = Clean;
	}
	return Truck;
}
