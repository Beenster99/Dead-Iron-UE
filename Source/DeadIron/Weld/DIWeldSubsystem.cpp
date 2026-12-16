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
// (Stepped when SpotsOf lets its lists go: UnderOf's kept answer is for one of them.)
int32 SpotsAge = 0;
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
	if (Kept.size() > 64)
	{
		Kept.clear();
		++SpotsAge;
	}
	return Kept.emplace(Key, std::move(Open)).first->second;
}

const std::vector<bool>& UDIWeldSubsystem::UnderOf(const std::vector<DeadIronWeld::Spot>& Open, const std::vector<DeadIronWeld::PartPlate>& Already)
{
	static const std::vector<DeadIronWeld::Spot>* Of = nullptr;
	static int32 Age = -1;
	static std::vector<DeadIronWeld::PartPlate> With;
	static std::vector<bool> Under;
	if (Of != &Open || Age != SpotsAge || Under.size() != Open.size() || With != Already)
	{
		Under = DeadIronWeld::UnderPlates(Open, Already, false, LinkM());
		Of = &Open;
		Age = SpotsAge;
		With = Already;
	}
	return Under;
}

const DeadIronWeld::Panel* UDIWeldSubsystem::PanelOf(FName Kind, FName Part, const UStaticMesh* Mesh)
{
	static std::map<std::string, DeadIronWeld::Panel> Kept;
	const std::string Key = DIPartIds::Std(Kind) + (DIPartShapes::IsRebuilt(Mesh) ? "@rebuild/" : "/") + DIPartIds::Std(Part);
	auto It = Kept.find(Key);
	if (It != Kept.end()) return It->second.Empty() ? nullptr : &It->second;
	DeadIronWeld::Panel Pn;
	if (const FDIConditionShape* S = DIConditionShapes::ShapeOf(Kind, Part, Mesh)) Pn.From(S->Prims);
	if (Kept.size() > 96) Kept.clear();
	const DeadIronWeld::Panel& Got = Kept.emplace(Key, std::move(Pn)).first->second;
	return Got.Empty() ? nullptr : &Got;
}

const DeadIronWeld::Drape& UDIWeldSubsystem::DrapeOf(FName Kind, FName Part, const DeadIronWeld::PartPlate& P, const UStaticMesh* Mesh)
{
	// (The last few asked for: the ghost in hand moves every frame, and each part's plates are drawn again when its
	// finish changes. Welded bits and coat don't change where it lies: left out of the match.)
	struct FKept
	{
		std::string Part;
		DeadIronWeld::PartPlate P;
		DeadIronWeld::Drape D;
	};
	static TArray<FKept> Kept;
	static const DeadIronWeld::Drape None;
	const std::string Key = DIPartIds::Std(Kind) + (DIPartShapes::IsRebuilt(Mesh) ? "@rebuild/" : "/") + DIPartIds::Std(Part);
	DeadIronWeld::PartPlate Where = P;
	Where.Welded = 0;
	Where.Sig = 0;
	for (int32 I = Kept.Num() - 1; I >= 0; --I)
		if (Kept[I].Part == Key && Kept[I].P == Where) return Kept[I].D;
	const DeadIronWeld::Panel* Pn = PanelOf(Kind, Part, Mesh);
	if (!Pn) return None;
	if (Kept.Num() >= 48) Kept.RemoveAt(0, 16);
	FKept& K = Kept.AddDefaulted_GetRef();
	K.Part = Key;
	K.P = Where;
	K.D = DeadIronWeld::DrapeOn(*Pn, P, 0.01);
	return K.D;
}

bool UDIWeldSubsystem::PlaceOn(FName Kind, FName Part, const UStaticMesh* Mesh, const std::vector<DeadIronWeld::Spot>& Open,
	const std::vector<DeadIronWeld::PartPlate>& Already, const DeadIronSim::V3& At, const DeadIronSim::V3& Toward, double Turn, double HalfU, double HalfV,
	DeadIronWeld::PartPlate& Out, std::string* Why, bool bCut)
{
	const DeadIronWeld::WeldTuning& T = Tune();
	const std::vector<bool>& Under = UnderOf(Open, Already);
	DeadIronWeld::PartPlate P;
	if (!DeadIronWeld::PlaceFree(Open, Already, At, Toward, Turn, HalfU, HalfV, T, P, Why, &Under)) return false;
	// Brought down onto the face it lies on (a curve's mean), then placed again on that face: its turn kept.
	if (const DeadIronWeld::Panel* Pn = PanelOf(Kind, Part, Mesh))
	{
		const DeadIronWeld::Drape D = DeadIronWeld::DrapeOn(*Pn, P, 0.02);
		if (D.Valid())
		{
			DeadIronWeld::PartPlate Laid = P;
			DeadIronWeld::LieOn(Laid, D, ThickM());
			DeadIronWeld::PartPlate Again;
			if (DeadIronWeld::PlaceFree(Open, Already, At, Laid.N, Turn, HalfU, HalfV, T, Again, nullptr, &Under)) P = Again;
		}
		// (Twice at most: cut back, it can lie a little differently.)
		for (int32 I = 0; bCut && I < 2; ++I)
		{
			const DeadIronWeld::Drape& D2 = DrapeOf(Kind, Part, P, Mesh);
			DeadIronWeld::PartPlate Trim = P, Again;
			if (!D2.Valid() || D2.Missed <= 0.05 || !DeadIronWeld::TrimToPanel(Trim, D2, T.SmallestCm / 200.0)) break;
			if (!DeadIronWeld::PlaceFree(Open, Already, Trim.C - Trim.N * (ThickM() / 2 + 0.0008), Trim.N, DeadIronWeld::TurnOf(Trim.N, Trim.U), Trim.HalfU, Trim.HalfV, T, Again, nullptr, &Under)) break;
			P = Again;
		}
		const DeadIronWeld::Drape& On = DrapeOf(Kind, Part, P, Mesh);
		// (The player's own shape only. A cut on a lip thinner than the smallest plate always hangs over: refused, the Ranger's
		// and the Surveyor's doors could never be made sound, 14 Dec 2026.)
		if (!bCut && On.Valid() && On.Missed > 0.3)
		{
			if (Why) *Why = "It hangs off the panel's edge: bring it in, or make it smaller.";
			return false;
		}
	}
	Out = P;
	return true;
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
