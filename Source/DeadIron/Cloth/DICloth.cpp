#include "Cloth/DICloth.h"

#include "ChaosClothAsset/ClothAsset.h"
#include "ChaosClothAsset/ClothComponent.h"
#include "ChaosClothAsset/CollectionClothFacade.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WindDirectionalSourceComponent.h"
#include "DeadIron.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeExit.h"
#include "Engine/WindDirectionalSource.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Dataflow/DataflowInstance.h"
#include "Dataflow/DataflowObject.h"
#include "Rendering/SkeletalMeshRenderData.h"
#if WITH_EDITOR
#include "ChaosClothAsset/WeightMapNode.h"
#include "Dataflow/DataflowToolNode.h"
#endif

namespace DIClothDetail
{
// The parts whose canvas is cloth.
const FName Parts[] = {FName(TEXT("upg_canvasTilt"))};

// Each cloth fitted, with the part it is the canvas of (to wear its paint).
struct FFitted
{
	TWeakObjectPtr<UChaosClothComponent> Cloth;
	TWeakObjectPtr<UStaticMeshComponent> Part;
	// (Asleep: its simulation suspended by Sleep below, and where it was when it went to sleep.)
	bool bAsleep = false;
	FTransform At;
};
TArray<FFitted>& Fitted()
{
	static TArray<FFitted> L;
	return L;
}

// The part's paint, as her paint system draws it (DIWorkshopLook::Apply sets these on its 'paint' slot's MID, on
// M_DIVehicleSurface or M_DIVehiclePaint): its colour and finish carried onto the canvas. Not its rust, bare metal,
// dents or work maps: those are steel's and in the part mesh's own UVs, and canvas fades and gets dirty instead.
const TCHAR* const Colours[] = {TEXT("Color"), TEXT("PaintColor"), TEXT("PrimerColor"), TEXT("Finish"), TEXT("WorkFinish")};
constexpr float Lighter = 1.2f;
const TCHAR* const Scalars[] = {TEXT("Roughness"), TEXT("Grime"), TEXT("Patchy"), TEXT("Primed"), TEXT("PaintRough")};

// Its 'paint' slot's material: her paint system's dynamic one once it has drawn the part, else the part's own
// (its export's colour, as the tilt is drawn when nothing has repainted it).
UMaterialInterface* PaintOf(const UStaticMeshComponent* Part)
{
	for (const FName& Slot : Part->GetMaterialSlotNames())
		if (Slot.ToString().StartsWith(TEXT("paint")))
			if (UMaterialInterface* M = Part->GetMaterial(Part->GetMaterialIndex(Slot)))
				return M;
	return nullptr;
}
// A canvas nobody can see doesn't simulate (the 14 Dec shed profile: seven Ranger tilts, most of them hidden
// add-ons or out of view, cost 14 ms of worker time each and held the game thread 9 ms a frame). It is suspended,
// held in its last pose, and woken the frame it is drawn again, so every tilt on screen moves exactly as before.
// One that moved while asleep is carried to where it is now (a teleport, keeping its shape), not dragged there.
TAutoConsoleVariable<int32> CVarClothSleep(TEXT("di.ClothSleep"), 1,
	TEXT("1: a canvas cloth that isn't shown or wasn't drawn in the last frames doesn't simulate. 0: every one always does (for comparing)."));
constexpr float SeenWithin = 0.1f;   // s: drawn in the last few frames
constexpr double MovedWhileAsleepCm = 20.0;

void Sleep(UWorld* W)
{
	const bool bOn = CVarClothSleep.GetValueOnGameThread() != 0;
	int32 Awake = 0, All = 0;
	ON_SCOPE_EXIT
	{
		// (Said when it changes, so a profile's log shows how many canvases were simulating.)
		static int32 SaidAwake = -1, SaidAll = -1;
		if (Awake != SaidAwake || All != SaidAll)
		{
			SaidAwake = Awake;
			SaidAll = All;
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cloth: %d of %d canvases simulating (the rest unseen, asleep)"), Awake, All);
		}
	};
	for (FFitted& F : Fitted())
	{
		UChaosClothComponent* C = F.Cloth.Get();
		if (!C || C->GetWorld() != W) continue;
		const bool bShown = static_cast<const USceneComponent*>(C)->IsVisible() && C->GetOwner() && !C->GetOwner()->IsHidden();
		// (A suspended cloth is still drawn in its last pose, so WasRecentlyRendered still tells when it comes into view.)
		const bool bWanted = !bOn || (bShown && C->WasRecentlyRendered(SeenWithin));
		if (!bWanted && !F.bAsleep)
		{
			C->SuspendSimulation();
			F.bAsleep = true;
			F.At = C->GetComponentTransform();
		}
		else if (bWanted && F.bAsleep)
		{
			F.bAsleep = false;
			if (!F.At.GetLocation().Equals(C->GetComponentLocation(), MovedWhileAsleepCm) || !F.At.GetRotation().Equals(C->GetComponentQuat(), 0.02))
				C->ForceNextUpdateTeleport();
			C->ResumeSimulation();
		}
		All++;
		if (!F.bAsleep) Awake++;
	}
}
} // namespace DIClothDetail

bool DICloth::Wear(UChaosClothComponent* Cloth, const UStaticMeshComponent* Part)
{
	if (!Cloth || !Part) return false;
	const UMaterialInterface* Paint = DIClothDetail::PaintOf(Part);
	// (Said when what it wears changes: what its part's paint is, so the log shows where its colour comes from.)
	static TMap<TWeakObjectPtr<UChaosClothComponent>, TWeakObjectPtr<const UMaterialInterface>> Said;
	if (!Said.Contains(Cloth) || Said[Cloth].Get() != Paint)
	{
		Said.Add(Cloth, Paint);
		FString Slots;
		for (const FName& Slot : Part->GetMaterialSlotNames())
		{
			const UMaterialInterface* M = Part->GetMaterial(Part->GetMaterialIndex(Slot));
			Slots += FString::Printf(TEXT(" %s=%s(%s)"), *Slot.ToString(), M ? *M->GetName() : TEXT("none"), M ? *M->GetClass()->GetName() : TEXT("-"));
		}
		FLinearColor Col(0, 0, 0, 0);
		if (Paint) Paint->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Col);
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cloth: %s wears %s (Color %s); part's slots:%s; cloth's material %s"), *Cloth->GetName(),
			Paint ? *Paint->GetName() : TEXT("nothing yet"), *Col.ToString(), *Slots, Cloth->GetMaterial(0) ? *Cloth->GetMaterial(0)->GetName() : TEXT("none"));
	}
	if (!Paint) return false;
	// (Its canvas material made dynamic when fitted: Fit.)
	UMaterialInstanceDynamic* Canvas = Cast<UMaterialInstanceDynamic>(Cloth->GetMaterial(0));
	if (!Canvas) return false;
	for (const TCHAR* N : DIClothDetail::Colours)
	{
		FLinearColor V;
		if (!Paint->GetVectorParameterValue(FHashedMaterialParameterInfo(N), V)) continue;
		// (A touch lighter than her paint: her panels' paint textures and wear lift them, which the canvas, in its
		// own UVs, doesn't get; still a little darker than them, as olive duck is.)
		if (FCString::Strcmp(N, TEXT("Color")) == 0) V = FLinearColor(V.R * DIClothDetail::Lighter, V.G * DIClothDetail::Lighter, V.B * DIClothDetail::Lighter, V.A);
		Canvas->SetVectorParameterValue(N, V);
	}
	for (const TCHAR* N : DIClothDetail::Scalars)
	{
		float V;
		if (Paint->GetScalarParameterValue(FHashedMaterialParameterInfo(N), V)) Canvas->SetScalarParameterValue(N, V);
	}
	// (Canvas: never metal, never rusted through or bare.)
	Canvas->SetScalarParameterValue(TEXT("Metallic"), 0.f);
	Canvas->SetScalarParameterValue(TEXT("Rust"), 0.f);
	Canvas->SetScalarParameterValue(TEXT("Bare"), 0.f);
	return true;
}

bool DICloth::IsCloth(FName Id)
{
	for (const FName& P : DIClothDetail::Parts)
		if (P == Id) return true;
	return false;
}

FString DICloth::AssetPath(FName Id, const FString& Kind)
{
	const FString Name = FString::Printf(TEXT("CA_DI_%s_%s"), *Id.ToString(), *Kind.ToLower());
	return FString::Printf(TEXT("/Game/Authored/Cloth/%s.%s"), *Name, *Name);
}

UChaosClothComponent* DICloth::Fit(AActor* Truck, UStaticMeshComponent* Part, FName Id, const FString& Kind)
{
	if (!Truck || !Part || !IsCloth(Id)) return nullptr;
	const FString Path = AssetPath(Id, Kind);
	UChaosClothAsset* Asset = LoadObject<UChaosClothAsset>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Asset)
	{
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] cloth: %s isn't there (made in the editor: Docs/Authoring/cloth_canvas_tilt.py): %s's %s has no canvas"),
			   *Path, *Kind, *Id.ToString());
		return nullptr;
	}
	UChaosClothComponent* C = NewObject<UChaosClothComponent>(Truck, FName(*(Id.ToString() + TEXT("_cloth"))));
	C->SetupAttachment(Part);
	C->SetRelativeTransform(FTransform::Identity);
	C->SetAsset(Asset);
	// (No collision with the world: it is tied over the hoops and kept to them by its max distance.)
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCollideWithEnvironment(false);
	// (Her body's moves are big and quick on rough ground: only a real jump, a righting or a teleport, resets it.)
	C->SetTeleportDistanceThreshold(300.f);
	C->SetTeleportRotationThreshold(60.f);
	C->RegisterComponent();
	Truck->AddInstanceComponent(C);
	C->SetVisibility(Part->IsVisible());
	// Its own canvas material (two-sided, MI_DI_<part>_<kind>_canvas), dynamic so it can wear her paint. (The
	// cloth's GetMaterial(0) is empty this early: the asset's materials come with its render data.)
	const FString CanvasName = FString::Printf(TEXT("MI_DI_%s_%s_canvas"), *Id.ToString(), *Kind.ToLower());
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Authored/Cloth/%s.%s"), *CanvasName, *CanvasName), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		C->SetMaterial(0, UMaterialInstanceDynamic::Create(Base, C));
	}
	else
	{
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] cloth: no %s (Docs/Authoring/cloth_canvas_tilt.py): %s's canvas won't wear her paint"), *CanvasName, *Kind);
	}
	DICloth::Wear(C, Part);
	DIClothDetail::Fitted().Add({C, Part});
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] cloth: %s's %s is Chaos Cloth (%s)"), *Kind, *Id.ToString(), *Path);
	return C;
}

// ---- the wind ----

bool UDIClothWind::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE);
}

void UDIClothWind::Tick(float DeltaTime)
{
	// (Each frame: only the canvases being drawn simulate.)
	if (UWorld* World = GetWorld(); World && World->HasBegunPlay()) DIClothDetail::Sleep(World);
	Since += DeltaTime;
	if (Since < 0.5f) return;
	Since = 0.f;
	UWorld* W = GetWorld();
	if (!W || !W->HasBegunPlay()) return;
	// (Her canvas follows her paint: a repaint, or the look set after the cloth was fitted.)
	TArray<DIClothDetail::FFitted>& L = DIClothDetail::Fitted();
	for (int32 I = L.Num() - 1; I >= 0; --I)
	{
		UChaosClothComponent* Cloth = L[I].Cloth.Get();
		const UStaticMeshComponent* Part = L[I].Part.Get();
		if (!Cloth || !Part) L.RemoveAtSwap(I);
		else if (Cloth->GetWorld() == W && static_cast<const USceneComponent*>(Cloth)->IsVisible()) DICloth::Wear(Cloth, Part);
	}
	static TWeakObjectPtr<UMaterialParameterCollection> Mpc;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		Mpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Weather/MPC_Weather.MPC_Weather"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	float Strength = 0.25f, X = 0.8f, Y = 0.6f;
	if (Mpc.IsValid())
		if (UMaterialParameterCollectionInstance* I = W->GetParameterCollectionInstance(Mpc.Get()))
		{
			I->GetScalarParameterValue(TEXT("Wind"), Strength);
			I->GetScalarParameterValue(TEXT("WindX"), X);
			I->GetScalarParameterValue(TEXT("WindY"), Y);
		}
	const FVector2D D = FVector2D(X, Y).GetSafeNormal();
	// (A still day is still; a gale is 12 m/s and gusting.)
	const float Ms = 12.f * FMath::Clamp(Strength, 0.f, 1.f);
	Wind = bHeld ? Held : FVector(D.X * Ms, D.Y * Ms, 0.f);
	if (!Source.IsValid())
	{
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		Source = W->SpawnActor<AWindDirectionalSource>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
		if (!Source.IsValid()) return;
	}
	UWindDirectionalSourceComponent* C = Source->GetComponent();
	if (!C) return;
	const double Speed = Wind.Size();
	if (Speed > 0.01) Source->SetActorRotation(Wind.Rotation());
	// (The scene's wind speed is in m/s; Chaos Cloth multiplies its direction by it: ClothSimulationContext.)
	C->SetSpeed(float(Speed));
	C->SetMinimumGustAmount(float(Speed) * 0.1f);
	C->SetMaximumGustAmount(float(Speed) * 0.4f);
}

// ---- editor hooks ----

bool UDIClothTools::Rebuild(UChaosClothAsset* Asset)
{
#if WITH_EDITOR
	if (!Asset) return false;
	Asset->GetDataflowInstance().UpdateOwnerAsset(true);
	Asset->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

TArray<FVector> UDIClothTools::SimPoints(UChaosClothAsset* Asset)
{
	TArray<FVector> Out;
	if (!Asset) return Out;
	const TArray<TSharedRef<const FManagedArrayCollection>>& All = Asset->GetCollections(0);
	if (All.IsEmpty()) return Out;
	UE::Chaos::ClothAsset::FCollectionClothConstFacade Cloth(All[0]);
	for (const FVector3f& P : Cloth.GetSimPosition3D()) Out.Add(FVector(P));
	return Out;
}

bool UDIClothTools::SetGraph(UChaosClothAsset* Asset, UDataflow* Graph, FName Terminal)
{
#if WITH_EDITOR
	if (!Asset || !Graph) return false;
	Asset->Modify();
	FDataflowInstance& I = Asset->GetDataflowInstance();
	I.SetDataflowAsset(Graph);
	I.SetDataflowTerminal(Terminal);
	Asset->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

bool UDIClothTools::SetWeightMap(UDataflow* Graph, FName Node, const TArray<float>& Weights)
{
#if WITH_EDITOR
	if (!Graph) return false;
	const TSharedPtr<UE::Dataflow::FGraph> G = Graph->GetDataflow();
	const TSharedPtr<FDataflowNode> N = G ? G->FindBaseNode(Node) : nullptr;
	FChaosClothAssetWeightMapNode* W = N ? N->AsType<FChaosClothAssetWeightMapNode>() : nullptr;
	if (!W) return false;
	Graph->Modify();
	// (Kept as the node's own list of weights, one per sim point, which it reads when it has no active paint-tool
	// snapshot: a snapshot made from here wasn't kept active through a save. The node's setter is private, so its
	// properties are reached through reflection; any snapshots it has are cleared so the list is the one read.)
	const UScriptStruct* T = W->TypedScriptStruct();
	const FArrayProperty* VP = CastField<FArrayProperty>(T->FindPropertyByName(TEXT("VertexWeights")));
	const FStructProperty* SP = CastField<FStructProperty>(T->FindPropertyByName(TEXT("Snapshots")));
	if (!VP || !CastField<FFloatProperty>(VP->Inner) || !SP || SP->Struct != FDataflowToolNodeSnapshotSet::StaticStruct()) return false;
	*SP->ContainerPtrToValuePtr<FDataflowToolNodeSnapshotSet>(W) = FDataflowToolNodeSnapshotSet();
	*VP->ContainerPtrToValuePtr<TArray<float>>(W) = Weights;
	W->Invalidate();
	Graph->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

TArray<FString> UDIClothTools::Nodes(UDataflow* Graph)
{
	TArray<FString> Out;
	const TSharedPtr<UE::Dataflow::FGraph> G = Graph ? Graph->GetDataflow() : nullptr;
	if (!G) return Out;
	for (const TSharedPtr<FDataflowNode>& N : G->GetNodes())
		if (N) Out.Add(FString::Printf(TEXT("%s %s"), *N->GetName().ToString(), N->TypedScriptStruct() ? *N->TypedScriptStruct()->GetName() : TEXT("?")));
	return Out;
}

TArray<FString> UDIClothTools::NodeProperties(UDataflow* Graph, FName Node)
{
	TArray<FString> Out;
	const TSharedPtr<UE::Dataflow::FGraph> G = Graph ? Graph->GetDataflow() : nullptr;
	const TSharedPtr<FDataflowNode> N = G ? G->FindBaseNode(Node) : nullptr;
	const UScriptStruct* S = N ? N->TypedScriptStruct() : nullptr;
	if (!S) return Out;
	for (TFieldIterator<FProperty> It(S); It; ++It)
	{
		FString V;
		It->ExportTextItem_Direct(V, It->ContainerPtrToValuePtr<void>(N.Get()), nullptr, nullptr, PPF_None);
		if (V.Len() > 400) V = V.Left(400) + TEXT("...");
		Out.Add(FString::Printf(TEXT("%s = %s"), *It->GetName(), *V));
	}
	return Out;
}

FString UDIClothTools::Describe(UChaosClothAsset* Asset)
{
	if (!Asset) return TEXT("none");
	const TArray<TSharedRef<const FManagedArrayCollection>>& All = Asset->GetCollections(0);
	FString S = FString::Printf(TEXT("%d LOD collections"), All.Num());
	if (All.Num())
	{
		UE::Chaos::ClothAsset::FCollectionClothConstFacade Cloth(All[0]);
		S += FString::Printf(TEXT("; LOD 0: %d sim points, %d sim faces, %d render points, %d render faces, %d render patterns"),
			Cloth.GetNumSimVertices3D(), Cloth.GetNumSimFaces(), Cloth.GetNumRenderVertices(), Cloth.GetNumRenderFaces(), Cloth.GetNumRenderPatterns());
		for (const FName& M : Cloth.GetWeightMapNames())
		{
			const TConstArrayView<float> V = Cloth.GetWeightMap(M);
			float Lo = 1e9f, Hi = -1e9f; double Sum = 0.0;
			for (float F : V) { Lo = FMath::Min(Lo, F); Hi = FMath::Max(Hi, F); Sum += F; }
			S += FString::Printf(TEXT("; map %s: %d values %.2f..%.2f, mean %.2f"), *M.ToString(), V.Num(), V.Num() ? Lo : 0.f, V.Num() ? Hi : 0.f, V.Num() ? Sum / V.Num() : 0.0);
		}
	}
	const FSkeletalMeshRenderData* R = Asset->GetResourceForRendering();
	S += FString::Printf(TEXT("; render data %s, first valid LOD %d, %d materials"), R ? TEXT("yes") : TEXT("no"),
		R ? R->GetFirstValidLODIdx(0) : -1, Asset->GetMaterials().Num());
	return S;
}
