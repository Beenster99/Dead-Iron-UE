#include "Props/DIPropCheck.h"

#include "DeadIron.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Shop/Catalogue.h"

namespace
{
struct FAllowed
{
	FString Class, Owner;
	int32 Seen = 0;
};

TArray<FAllowed> LoadAllowed()
{
	TArray<FAllowed> Out;
	FString Text;
	const FString Path = FPaths::ProjectDir() / TEXT("Data/Shed/placeholder_allow.json");
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("props: no %s, every placeholder fails"), *Path);
		return Out;
	}
	TSharedPtr<FJsonObject> Root;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("allowed"), List))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("props: %s doesn't parse, every placeholder fails"), *Path);
		return Out;
	}
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (!V->TryGetObject(O)) continue;
		FAllowed A;
		(*O)->TryGetStringField(TEXT("class"), A.Class);
		(*O)->TryGetStringField(TEXT("owner"), A.Owner);
		if (!A.Class.IsEmpty()) Out.Add(A);
	}
	return Out;
}

bool IsKindOf(const UObject* O, const FString& ClassName)
{
	for (const UClass* C = O ? O->GetClass() : nullptr; C; C = C->GetSuperClass())
		if (C->GetName() == ClassName) return true;
	return false;
}

// A grey-box material: the basic shapes' own, any engine material, or the Stage 0 yard's M_GreyBox.
// Hidden until bought or stocked, and still what the shop sells: a shed upgrade's props (DIUpgrade_<id>)
// and the stock on the supplies shelves (DIShopStock_<class>). Judged as they'd be when shown.
bool ShownLater(const AActor* A)
{
	for (const FName& T : A->Tags)
	{
		const FString Tag = T.ToString();
		if (Tag.StartsWith(TEXT("DIUpgrade_")) || Tag.StartsWith(TEXT("DIShopStock_"))) return true;
	}
	return false;
}

bool IsGreyBox(const UMaterialInterface* M)
{
	// GetBaseMaterial isn't const in UE 5.8.
	const UMaterial* Base = M ? const_cast<UMaterialInterface*>(M)->GetBaseMaterial() : nullptr;
	if (!Base) return true;
	const FString P = Base->GetPathName();
	return P.StartsWith(TEXT("/Engine/")) || P.StartsWith(TEXT("/Game/Yard/Materials/M_GreyBox"));
}
}

ADIPropCheck::ADIPropCheck()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

FString ADIPropCheck::Verdict(const UStaticMeshComponent* C)
{
	const UStaticMesh* Mesh = C->GetStaticMesh();
	if (!Mesh) return TEXT("no mesh");
	const int32 N = FMath::Max(1, C->GetNumMaterials());
	const UMaterial* Checker = UMaterial::GetDefaultMaterial(MD_Surface);
	bool bAllGrey = true;
	for (int32 i = 0; i < N; i++)
	{
		const UMaterialInterface* M = C->GetMaterial(i);
		if (!M || const_cast<UMaterialInterface*>(M)->GetBaseMaterial() == Checker) return FString::Printf(TEXT("slot %d draws the checker"), i);
		bAllGrey &= IsGreyBox(M);
	}
	if (Mesh->GetPathName().StartsWith(TEXT("/Engine/BasicShapes/")) && bAllGrey)
		return FString::Printf(TEXT("grey-box %s"), *Mesh->GetName());
	return FString();
}

void ADIPropCheck::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (!bDone && Age >= WaitSeconds)
	{
		bDone = true;
		Run();
		UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
	}
}

void ADIPropCheck::Run()
{
	UWorld* World = GetWorld();
	const FString Map = FPackageName::GetShortName(World->GetPackage()->GetName()).Replace(TEXT("UEDPIE_0_"), TEXT(""));
	const APlayerController* PC = World->GetFirstPlayerController();
	const APawn* Me = PC ? PC->GetPawn() : nullptr;
	TArray<FAllowed> Allowed = LoadAllowed();
	TArray<FString> Bad;
	int32 Meshes = 0;
	// Everything the shop sells, made as the van would bring it (the person, 2026-11-30: "a grey box has
	// been delivered which should obviously have looked like the item"). Deliveries are made long after
	// the level loads, so the sweep below never saw them, and no allow-list excuses them.
	const int32 Sold = CheckShop(Bad);
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A || A == this) continue;
		const bool bLater = A->IsHidden() && ShownLater(A);
		if (A->IsHidden() && !bLater) continue;
		TInlineComponentArray<UStaticMeshComponent*> Comps(A);
		for (UStaticMeshComponent* C : Comps)
		{
			if (!C || !C->IsRegistered()) continue;
			// (In a game, IsVisible is false when hidden in game too; what is shown later is judged by its own flag.)
			if (bLater ? !C->GetVisibleFlag() : !C->IsVisible()) continue;
			if (C->bOwnerNoSee && Me && (A == Me || A->GetOwner() == Me)) continue;   // only the others see it
			// The Water plugin's own helper meshes (WaterInfoMeshComponent, DilatedWaterInfoMeshComponent) only
			// draw into its water-info pass and are given their mesh by the plugin as the zone rebuilds: not props.
			// Judged by the component's own name as well as its class: in the packaged game (0.17.0-0.19.0) the
			// class test alone let all 14 on the 7 lochs through ("no mesh").
			if (C->GetClass()->GetName().Contains(TEXT("WaterInfoMesh")) || C->GetName().Contains(TEXT("WaterInfoMesh"))) continue;
			if (A->GetClass()->GetName().StartsWith(TEXT("WaterBody")) && !C->GetStaticMesh()) continue;
			++Meshes;
			const FString Why = Verdict(C);
			if (Why.IsEmpty()) continue;
			FAllowed* Ok = Allowed.FindByPredicate([A](const FAllowed& X) { return IsKindOf(A, X.Class); });
			if (Ok)
			{
				Ok->Seen++;
				continue;
			}
			Bad.Add(FString::Printf(TEXT("%s.%s (%s): %s"), *A->GetName(), *C->GetName(), *A->GetClass()->GetName(), *Why));
		}
	}
	// Nothing the shed stands on a floor or a top floats (Data/Shed/layout.json's floor and "on" props,
	// tagged DIStands by Tools/shed/ue_shed.py): what's under the middle of its bottom is within 3 cm, or
	// what's under all four corners of it (5 cm in) is: a plate over a hole stands on the hole's edges.
	static const FName Stands(TEXT("DIStands"));
	int32 Standing = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A || A->IsHidden() || !A->ActorHasTag(Stands)) continue;
		++Standing;
		FVector Mid, Half;
		A->GetActorBounds(false, Mid, Half);
		const FVector Foot(Mid.X, Mid.Y, Mid.Z - Half.Z);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPropStands), true, A);
		auto GapUnder = [&](const FVector& At)
		{
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 10), At - FVector(0, 0, 200), ECC_Visibility, Q);
			return bHit ? float(Hit.Distance) - 10.f : 200.f;
		};
		const float Gap = GapUnder(Foot);
		if (Gap <= 3.f) continue;
		// (Its corners in its own frame: the shed is turned on the estate, so the world box's corners aren't its.)
		const FBox Local = A->CalculateComponentsBoundingBoxInLocalSpace();
		bool bCorners = Local.IsValid != 0;
		for (int32 K = 0; bCorners && K < 4; ++K)
		{
			const double X = (K & 1) ? FMath::Min(Local.Min.X + 5.0, Local.GetCenter().X) : FMath::Max(Local.Max.X - 5.0, Local.GetCenter().X);
			const double Y = (K & 2) ? FMath::Min(Local.Min.Y + 5.0, Local.GetCenter().Y) : FMath::Max(Local.Max.Y - 5.0, Local.GetCenter().Y);
			const FVector Corner = A->GetActorTransform().TransformPosition(FVector(X, Y, Local.Min.Z));
			bCorners = GapUnder(Corner) <= 3.f;
		}
		if (bCorners) continue;
		FString Prop = A->GetName();
		for (const FName& T : A->Tags)
			if (T.ToString().StartsWith(TEXT("Prop:"))) Prop = T.ToString();
		Bad.Add(FString::Printf(TEXT("%s at %s floats %.0f cm over what's under it"), *Prop, *Foot.ToString(), Gap));
	}
	TArray<FString> Known;
	for (const FAllowed& X : Allowed)
		if (X.Seen) Known.Add(FString::Printf(TEXT("%d %s [%s]"), X.Seen, *X.Class, *X.Owner));
	const FString KnownText = Known.Num() ? FString::Printf(TEXT(" (%s known: %s)"), *FString::FromInt(Known.Num()), *FString::Join(Known, TEXT(", "))) : FString();
	if (Meshes == 0)
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED props:%s: no meshes at all"), *Map);
		return;
	}
	if (Bad.Num() == 0)
	{
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS props:%s: %d meshes, no placeholders, %d things the shop sells made as their real models, %d standing props on what's under them%s"), *Map, Meshes, Sold, Standing, *KnownText);
		return;
	}
	for (const FString& B : Bad) UE_LOG(LogDeadIron, Warning, TEXT("props: placeholder %s"), *B);
	TArray<FString> First(Bad.GetData(), FMath::Min(Bad.Num(), 12));
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED props:%s: %d placeholders or floating props in %d meshes: %s%s%s"), *Map, Bad.Num(), Meshes,
		*FString::Join(First, TEXT("; ")), Bad.Num() > First.Num() ? TEXT("; ...") : TEXT(""), *KnownText);
}

int32 ADIPropCheck::CheckShop(TArray<FString>& Bad)
{
	UWorld* World = GetWorld();
	UDIShopSubsystem* Shop = UDIShopSubsystem::Get(this);
	if (!World || !Shop)
	{
		Bad.Add(TEXT("shop: no shop here to check what it delivers"));
		return 0;
	}
	int32 Made = 0;
	// (Far over the level, one at a time, judged and gone in the same frame.)
	const FTransform At(FRotator::ZeroRotator, FVector(0.0, 0.0, 200000.0));
	for (const DeadIronShop::Item& I : UDIShopSubsystem::Catalogue().All())
	{
		const FString Sku = UTF8_TO_TCHAR(I.Sku.c_str());
		if (I.bShelf) continue;                                                     // tins for the shelf: never a thing
		if (!I.Stands.empty()) continue;                                            // the engine crane: its own actor, checked by crane_test
		const bool bThing = I.Aisle == DeadIronShop::EAisle::Parts || I.Aisle == DeadIronShop::EAisle::Upgrades || !I.KitId.empty();
		if (!bThing)
		{
			// (A consumable that comes as nothing yet must not be for sale.)
			if (I.bSold) Bad.Add(FString::Printf(TEXT("shop %s: sold, but comes as no thing at all"), *Sku));
			continue;
		}
		AActor* A = Shop->HostMakeSample(I, At);
		if (!A)
		{
			if (I.bSold) Bad.Add(FString::Printf(TEXT("shop %s: sold, but nothing could be made (no model?)"), *Sku));
			continue;
		}
		++Made;
		int32 Drawn = 0;
		TInlineComponentArray<UPrimitiveComponent*> Prims(A);
		for (UPrimitiveComponent* P : Prims)
			if (P && P->IsRegistered() && P->IsVisible()) ++Drawn;
		if (Drawn == 0) Bad.Add(FString::Printf(TEXT("shop %s (%s): arrives as nothing you can see"), *Sku, *A->GetClass()->GetName()));
		TInlineComponentArray<UStaticMeshComponent*> Comps(A);
		for (UStaticMeshComponent* C : Comps)
		{
			if (!C || !C->IsRegistered() || !C->IsVisible()) continue;
			const FString Why = Verdict(C);
			if (!Why.IsEmpty()) Bad.Add(FString::Printf(TEXT("shop %s (%s.%s): %s"), *Sku, *A->GetClass()->GetName(), *C->GetName(), *Why));
		}
		A->Destroy();
	}
	return Made;
}

void UDIPropCheckSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!FParse::Param(FCommandLine::Get(), TEXT("DIPropCheck")) && !FCString::Strifind(FCommandLine::Get(), TEXT("-DIPropCheck="))) return;
	if (InWorld.GetNetMode() == NM_Client) return;
	float Wait = 15.f;
	FParse::Value(FCommandLine::Get(), TEXT("DIPropCheck="), Wait);
	if (ADIPropCheck* T = InWorld.SpawnActor<ADIPropCheck>())
	{
		T->WaitSeconds = FMath::Max(2.f, Wait);
		UE_LOG(LogDeadIron, Log, TEXT("DI TEST start: props in %.0f s"), T->WaitSeconds);
	}
}
