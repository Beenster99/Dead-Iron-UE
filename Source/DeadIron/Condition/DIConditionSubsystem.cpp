#include "Condition/DIConditionSubsystem.h"
#include "Vehicle/DIPartIds.h"

#include "Condition/DIConditionLook.h"
#include "Condition/DIConditionShapes.h"
#include "Engine/World.h"
#include "Repair/DIRepairSubsystem.h"
#include "Sim/Condition/Condition.h"
#include "Sim/Repair/Repair.h"
#include "Sim/Vehicle/Truck.h"
#include "Sim/Workshop/Finish.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"

namespace DIConditionDetail
{
// Every part of a kind that can carry a dent, with its shape: her body's places and her shell.
TArray<FName> DentableParts(FName Kind)
{
	TArray<FName> Out;
	const DeadIronWorkshop::Register* R = DIPartShapes::RegisterOf(Kind);
	if (!R) return Out;
	for (const DeadIronWorkshop::Place& P : R->Places)
		if (P.Paintable() && DeadIronCondition::Dentable(P.Id)) Out.Add(FName(UTF8_TO_TCHAR(P.Id.c_str())));
	for (const DeadIronWorkshop::Fixed& F : R->Shells)
		if (DeadIronCondition::Dentable(F.Id)) Out.Add(FName(UTF8_TO_TCHAR(F.Id.c_str())));
	return Out;
}
} // namespace DIConditionDetail

UDIConditionSubsystem* UDIConditionSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIConditionSubsystem>() : nullptr;
}

bool UDIConditionSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIConditionSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIConditionSubsystem, STATGROUP_Tickables); }

void UDIConditionSubsystem::Deinitialize()
{
	for (const TSharedPtr<FWatched>& W : Watched)
		if (ADITruck* T = W->Truck.Get()) T->OnSimTicked.Remove(W->Handle);
	Watched.Reset();
	Super::Deinitialize();
}

void UDIConditionSubsystem::DealStart(FName Kind, float Age, int32 Seed, TMap<FName, DeadIronWorkshop::PartFinish>& Finishes)
{
	// Each part its own age, give or take: its rust and how far it has rusted through.
	for (auto& KV : Finishes) DeadIronCondition::Starting(KV.Value, DIPartIds::Std(KV.Key), Age, Seed);
	// An old wreck's bent panels (Sim/Repair): straightened with the winch, jack, press or ram.
	{
		std::vector<std::string> Names;
		TArray<FName> Keys;
		for (auto& KV : Finishes) Names.push_back(DIPartIds::Std(KV.Key)), Keys.Add(KV.Key);
		const std::vector<double> Bends = DeadIronRepair::DealBends(Names, Age, Seed);
		for (int32 I = 0; I < Keys.Num() && size_t(I) < Bends.size(); ++I)
			if (Bends[size_t(I)] > 0) Finishes[Keys[I]].Bend = std::max(Finishes[Keys[I]].Bend, Bends[size_t(I)]);
	}
	// An old wreck's years of knocks, dealt over the panels that take them most.
	std::vector<DeadIronCondition::PartGeom> Geoms;
	TArray<FName> Ids;
	{
		TArray<FName> Dentable;
		for (const FName& P : DIConditionDetail::DentableParts(Kind))
			if (Finishes.Contains(P)) Dentable.Add(P);
		DIConditionShapes::ReadAll(Kind, Dentable);
	}
	for (const FName& P : DIConditionDetail::DentableParts(Kind))
		if (Finishes.Contains(P))
			if (const FDIConditionShape* S = DIConditionShapes::ShapeOf(Kind, P))
			{
				Geoms.push_back(S->Geom);
				Ids.Add(P);
			}
	if (Geoms.empty()) return;
	const std::vector<std::vector<DeadIronCondition::PartDent>> Dealt = DeadIronCondition::DealWreck(Geoms, Age, Seed);
	for (int32 I = 0; I < Ids.Num() && size_t(I) < Dealt.size(); ++I)
		for (const DeadIronCondition::PartDent& D : Dealt[size_t(I)]) DeadIronCondition::AddDent(Finishes[Ids[I]], D);
}

bool UDIConditionSubsystem::PutKnock(ADITruck* T, const DeadIronCondition::Knock& K)
{
	UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	if (!Td) return false;
	bool bAny = false;
	// A guard on her (a bullbar, a sump guard, rock sliders: vehicle upgrades) takes its share of a
	// knock in its zone, and is bent by it; her panels behind it get what is left.
	FName Guard;
	DeadIronCondition::Knock Left = K;
	if (UDIVehicleUpgradeSubsystem* VU = UDIVehicleUpgradeSubsystem::Get(T))
		Left.Depth = K.Depth * (1.0 - VU->HostGuard(T, K.At, K.Into, K.Depth, Guard));
	const bool bPanels = Left.Depth >= DeadIronCondition::Damage().Least;
	for (const FName& P : DIConditionDetail::DentableParts(T->Kind))
	{
		if (Td->IsGone(P)) continue;
		if (P != Guard && !bPanels) continue;
		DeadIronWorkshop::PartFinish* F = Td->HostFinishFor(P);
		const FDIConditionShape* S = F ? DIConditionShapes::ShapeOf(T->Kind, P) : nullptr;
		DeadIronCondition::PartDent D;
		if (!S || !DeadIronCondition::DentOn(P == Guard ? K : Left, S->Geom, D)) continue;
		D.Since = 0;
		DeadIronCondition::AddDent(*F, D);
		// (A hard enough knock bends it too: Sim/Repair.)
		F->Bend = std::max(F->Bend, DeadIronRepair::BendFromKnock(DIPartIds::Std(P), D.Depth));
		bAny = true;
	}
	// Her track rod, if the knock was low at her front.
	if (UDIRepairSubsystem* R = UDIRepairSubsystem::Get(T)) R->HostKnock(T, Left);
	if (bAny || !Guard.IsNone()) Td->HostFinishChanged();
	return bAny;
}

int32 UDIConditionSubsystem::KnocksOn(const ADITruck* T) const
{
	for (const TSharedPtr<FWatched>& W : Watched)
		if (W->Truck.Get() == T) return int32(W->Knocks.size());
	return 0;
}

void UDIConditionSubsystem::Tick(float)
{
	UWorld* World = GetWorld();
	if (World && World->GetNetMode() != NM_Client)
		if (UDITruckSubsystem* TS = UDITruckSubsystem::Get(this))
		{
			// Every truck with a damage skin watched, once, from her first tick.
			for (const TObjectPtr<ADITruck>& T : TS->AllTrucks())
			{
				if (!IsValid(T) || !T->Sim() || !DeadIronCondition::HasSkin(TCHAR_TO_UTF8(*T->Kind.ToString()))) continue;
				bool bHave = false;
				for (const TSharedPtr<FWatched>& W : Watched) bHave |= W->Truck.Get() == T.Get();
				if (bHave) continue;
				TSharedPtr<FWatched> W = MakeShared<FWatched>();
				W->Truck = T.Get();
				W->Handle = T->OnSimTicked.AddUObject(this, &UDIConditionSubsystem::OnTicked);
				Watched.Add(W);
			}
			Watched.RemoveAll([](const TSharedPtr<FWatched>& W) { return !W->Truck.IsValid(); });
		}
	DIConditionLook::SyncTwins();
}

void UDIConditionSubsystem::OnTicked(ADITruck* T)
{
	FWatched* W = nullptr;
	for (const TSharedPtr<FWatched>& X : Watched)
		if (X->Truck.Get() == T) W = X.Get();
	const DeadIronSim::TruckState* S = T ? T->SimState() : nullptr;
	UDITruckSubsystem* TS = UDITruckSubsystem::Get(this);
	if (!W || !S || !T->Sim() || !TS) return;
	// Her speed as this tick began (her contact springs all but stop her within it).
	DeadIronCondition::Pose P;
	P.Pos = S->Pos, P.Rot = S->Rot;
	P.Vel = W->bSeen ? W->Vel : S->Vel;
	P.AngVel = W->bSeen ? W->AngVel : S->AngVel;
	W->Vel = S->Vel, W->AngVel = S->AngVel, W->bSeen = true;
	const std::vector<DeadIronCondition::Knock> Was = W->Knocks;
	const double Mass = FMath::Max(100.0, T->Sim()->Spec().Mass - S->MassOff);
	const std::vector<double> Hits = DeadIronCondition::StepDamage(TCHAR_TO_UTF8(*T->Kind.ToString()), P, T->Sim()->Kit().Com, Mass, TS->GroundAround(S->Pos.y), W->Knocks, W->Memory);
	if (Hits.empty()) return;
	// Each new or deeper knock onto the parts it reaches.
	for (const DeadIronCondition::Knock& K : W->Knocks)
	{
		bool bOld = false;
		for (const DeadIronCondition::Knock& O : Was) bOld |= O.Seed == K.Seed && O.Depth >= K.Depth && O.R >= K.R;
		if (!bOld) PutKnock(T, K);
	}
}
