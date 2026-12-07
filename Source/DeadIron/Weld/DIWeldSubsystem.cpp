#include "Weld/DIWeldSubsystem.h"
#include "Vehicle/DIPartIds.h"

#include "Condition/DIConditionShapes.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Misc/Paths.h"
#include "Vehicle/SimJson.h"
#include "Weld/DIWeldHands.h"
#include "Workshop/DIPartShapes.h"
#include "Weld/DIWeldTest.h"
#include "Weld/DIWelder.h"
#include "Workshop/DIPartShapes.h"
#include "Sim/Workshop/Finish.h"

#include <map>
#include <string>
#include <tuple>

namespace DIWeldSubsystemDetail
{
// The cart's tags: the shed builder's Prop:<prop>, or a level actor's DIGearKind_<prop>. (Its DIUpgrade_welder tag
// shows or hides it with the upgrade: Upgrades/.)
bool IsCart(const AActor* A)
{
	static const FName Prop(TEXT("Prop:portable_welding_cart"));
	static const FName Gear(TEXT("DIGearKind_portable_welding_cart"));
	return A && (A->ActorHasTag(Prop) || A->ActorHasTag(Gear));
}
} // namespace DIWeldSubsystemDetail
using namespace DIWeldSubsystemDetail;

UDIWeldSubsystem* UDIWeldSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIWeldSubsystem>() : nullptr;
}

bool UDIWeldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIWeldSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIWeldSubsystem, STATGROUP_Tickables); }

const DeadIronWeld::WeldTuning& UDIWeldSubsystem::Tune()
{
	static DeadIronWeld::WeldTuning T;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Weld/weld.json"));
		DeadIronSim::Json J;
		std::string Err;
		if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !DeadIronWeld::ReadWeld(J, T, &Err))
		{
			T = DeadIronWeld::WeldTuning();
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] weld: can't read %s (%s): its defaults"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		}
	}
	return T;
}

const std::vector<DeadIronWeld::Spot>& UDIWeldSubsystem::SpotsOf(FName Kind, FName Part, const DeadIronWorkshop::PartFinish& F, const UStaticMesh* Mesh)
{
	// (Kept for each part and how open its holes are, in steps of a thousandth: a panel's spots take a moment to find.)
	// (Build 26: a rebuilt truck's holes were sought on the old truck's shape, not where they are drawn.)
	static std::map<std::tuple<std::string, std::string, int>, std::vector<DeadIronWeld::Spot>> Kept;
	static const std::vector<DeadIronWeld::Spot> None;
	const double Cut = DeadIronWeld::OpenCutOf(F);
	if (Cut <= 0.0) return None;
	const bool bRebuilt = DIPartShapes::IsRebuilt(Mesh);
	const auto Key = std::make_tuple(DIPartIds::Std(Kind) + (bRebuilt ? "@rebuild" : ""), DIPartIds::Std(Part), int(FMath::RoundToInt(Cut * 1000.0)));
	auto It = Kept.find(Key);
	if (It != Kept.end()) return It->second;
	const FDIConditionShape* S = DIConditionShapes::ShapeOf(Kind, Part, Mesh);
	DeadIronSim::V3 Pivot;
	if (const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(Kind, Part)) Pivot = P->Pivot;
	std::vector<DeadIronWeld::Spot> Open;
	if (S) Open = DeadIronWeld::OpenSpots(S->Prims, std::get<1>(Key), Pivot, Cut, Tune().SampleCm / 100.0);
	if (Kept.size() > 64) Kept.clear();
	return Kept.emplace(Key, std::move(Open)).first->second;
}

void UDIWeldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Tune();
	if (InWorld.GetNetMode() == NM_Client) return;
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* A) { Arrived.Add(A); }));
	for (TActorIterator<ADICharacter> It(&InWorld); It; ++It) Arrived.Add(*It);
	ADIWeldTest::StartIfAsked(&InWorld);
}

void UDIWeldSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
		if (SpawnedHandle.IsValid()) W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	Super::Deinitialize();
}

void UDIWeldSubsystem::Tick(float)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() == NM_Client) return;
	const double Now = W->GetTimeSeconds();
	if (Now - LookedAt > 3.0)
	{
		LookedAt = Now;
		FindCarts(*W);
	}
	if (Arrived.Num() == 0) return;
	TArray<TWeakObjectPtr<AActor>> Got = MoveTemp(Arrived);
	Arrived.Reset();
	for (const TWeakObjectPtr<AActor>& A : Got)
	{
		ADICharacter* P = Cast<ADICharacter>(A.Get());
		if (!P || P->FindComponentByClass<UDIWeldHands>()) continue;
		UDIWeldHands* H = NewObject<UDIWeldHands>(P, TEXT("WeldHands"));
		P->AddInstanceComponent(H);
		H->RegisterComponent();
	}
}

void UDIWeldSubsystem::FindCarts(UWorld& W)
{
	TSet<AActor*> Have;
	for (int32 I = Made.Num() - 1; I >= 0; --I)
	{
		ADIWelder* Wd = Made[I].Get();
		if (!Wd || !IsValid(Wd->CartOf()))
		{
			if (Wd) Wd->Destroy();
			Made.RemoveAt(I);
			continue;
		}
		Have.Add(Wd->CartOf());
	}
	for (TActorIterator<AActor> It(&W); It; ++It)
	{
		AActor* A = *It;
		if (!IsCart(A) || Have.Contains(A) || A->IsA<ADIWelder>()) continue;
		if (ADIWelder* Wd = ADIWelder::SpawnFor(A))
		{
			Made.Add(Wd);
			Have.Add(A);
		}
	}
}

TArray<ADIWelder*> UDIWeldSubsystem::Welders() const
{
	TArray<ADIWelder*> Out;
	for (const TWeakObjectPtr<ADIWelder>& W : Made)
		if (W.IsValid()) Out.Add(W.Get());
	return Out;
}
