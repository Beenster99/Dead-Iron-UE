#include "Push/DIPushSubsystem.h"

#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Lights/DIWorkPower.h"
#include "Push/DIPushHands.h"
#include "Push/DIPushTest.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"

UDIPushSubsystem* UDIPushSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIPushSubsystem>() : nullptr;
}

bool UDIPushSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIPushSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIPushSubsystem, STATGROUP_Tickables); }

void UDIPushSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ADIPushTest::StartIfAsked(&InWorld);   // (-DIPushTest: the guest's copy too)
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
}

void UDIPushSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
	{
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
		if (bPulls)
			if (UDITruckSubsystem* T = UDITruckSubsystem::Get(W)) T->RemovePulls(this);
	}
	bPulls = false;
	Super::Deinitialize();
}

void UDIPushSubsystem::FitOut(AActor* A)
{
	ADICharacter* P = Cast<ADICharacter>(A);
	if (!P || UDIPushHands::Of(P)) return;
	UDIPushHands* H = NewObject<UDIPushHands>(P, TEXT("PushHands"));
	P->AddInstanceComponent(H);
	H->RegisterComponent();
	All.Add(H);
}

void UDIPushSubsystem::HostChanged(UDIPushHands* Hands)
{
	if (Hands) All.AddUnique(Hands);
}

DeadIronPush::EPlace UDIPushSubsystem::PlaceOf(const ADITruck* Truck) const
{
	using DeadIronPush::EPlace;
	if (!Truck) return EPlace::Field;
	const FVector At = Truck->GetActorLocation();
	if (const ADIWorkPower* Pw = ADIWorkPower::Find(this); Pw && Pw->InShed(At)) return EPlace::Shed;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	const DeadIronSim::TruckState* S = Truck->SimState();
	if (!Trucks || !S) return EPlace::Field;
	const DeadIronSim::ITerrain& G = Trucks->GroundAround(S->Pos.y);
	return G.Surface(S->Pos.x, S->Pos.z) == DeadIronSim::SurfaceHard && G.Softness(S->Pos.x, S->Pos.z) < 0.1 ? EPlace::Hard : EPlace::Field;
}

int32 UDIPushSubsystem::TeamOn(const ADITruck* Truck) const
{
	const FTeam* T = Teams.Find(TWeakObjectPtr<ADITruck>(const_cast<ADITruck*>(Truck)));
	return T ? int32(T->Ps.size()) : 0;
}

DeadIronPush::EWhy UDIPushSubsystem::WhyOf(const ADITruck* Truck) const
{
	const FTeam* T = Teams.Find(TWeakObjectPtr<ADITruck>(const_cast<ADITruck*>(Truck)));
	return T ? T->Why : DeadIronPush::EWhy::Ok;
}

void UDIPushSubsystem::Tick(float)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	if (Arrived.Num() > 0)
	{
		TArray<TWeakObjectPtr<AActor>> Now = MoveTemp(Arrived);
		Arrived.Reset();
		for (const TWeakObjectPtr<AActor>& A : Now)
			if (A.IsValid()) FitOut(A.Get());
	}
	if (!bPulls)
		if (UDITruckSubsystem* T = UDITruckSubsystem::Get(W))
		{
			T->AddPulls(this);
			bPulls = true;
		}

	// Who leans on what, where their hands are and how hard they shove (sim's frame).
	Teams.Reset();
	TArray<TPair<UDIPushHands*, ADITruck*>> Off;   // (leaning on her but not touching)
	for (int32 I = All.Num() - 1; I >= 0; --I)
	{
		UDIPushHands* H = All[I].Get();
		if (!H)
		{
			All.RemoveAtSwap(I);
			continue;
		}
		ADITruck* T = H->Pushing();
		if (!T || !T->SimState()) continue;
		FVector At, Dir;
		float Effort = 0.f;
		if (!H->HostPusher(At, Dir, Effort))
		{
			Off.Add({H, T});
			continue;
		}
		FTeam& Team = Teams.FindOrAdd(TWeakObjectPtr<ADITruck>(T));
		Team.Ps.push_back({DITruckFrame::FromUnreal(At), DeadIronSim::V3(Dir.X, 0.0, Dir.Y), double(Effort)});
		Team.Hands.Add(H);
	}
	// How it goes, told to each of them.
	for (auto& It : Teams)
	{
		ADITruck* T = It.Key.Get();
		FTeam& Team = It.Value;
		const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
		if (!S) continue;
		Team.Place = PlaceOf(T);
		Team.Why = DeadIronPush::Check(*S, int32(Team.Ps.size()));
		FDIPushShown Sh;
		Sh.Why = uint8(Team.Why);
		Sh.Team = uint8(FMath::Min<size_t>(Team.Ps.size(), 255));
		Sh.Want = uint8(S->Spec ? DeadIronPush::Needed(*S->Spec, DeadIronPush::MassOf(*S)) : 0);
		Sh.Place = uint8(Team.Place);
		Sh.Speed = uint8(FMath::Clamp(FMath::RoundToInt(FMath::Sqrt(S->Vel.x * S->Vel.x + S->Vel.z * S->Vel.z) * 100.0), 0, 255));
		for (const TWeakObjectPtr<UDIPushHands>& H : Team.Hands)
			if (H.IsValid()) H->HostSetShown(Sh);
	}
	for (const TPair<UDIPushHands*, ADITruck*>& O : Off)
	{
		FDIPushShown Sh;
		Sh.Why = FDIPushShown::NotTouching;
		Sh.Team = uint8(TeamOn(O.Value));
		O.Key->HostSetShown(Sh);
	}
}

void UDIPushSubsystem::AddPulls(ADITruck* Truck, DeadIronSim::TruckState& S, std::vector<DeadIronSim::OutsideForce>& Out)
{
	FTeam* Team = Teams.Find(TWeakObjectPtr<ADITruck>(Truck));
	if (!Team || Team->Ps.empty()) return;
	Team->Why = DeadIronPush::Forces(S, Team->Ps, Team->Place, Out);
}
