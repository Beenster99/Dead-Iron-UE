#include "Props/DIPropCheck.h"

#include "DeadIron.h"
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
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (!A || A->IsHidden() || A == this) continue;
		TInlineComponentArray<UStaticMeshComponent*> Comps(A);
		for (UStaticMeshComponent* C : Comps)
		{
			if (!C || !C->IsRegistered() || !C->IsVisible()) continue;   // (in a game, IsVisible is false when hidden in game too)
			if (C->bOwnerNoSee && Me && (A == Me || A->GetOwner() == Me)) continue;   // only the others see it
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
	// tagged DIStands by Tools/shed/ue_shed.py): what's under the middle of its bottom is within 3 cm.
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
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIPropStands), true, A);
		const bool bHit = World->LineTraceSingleByChannel(Hit, Foot + FVector(0, 0, 10), Foot - FVector(0, 0, 200), ECC_Visibility, Q);
		const float Gap = bHit ? float(Hit.Distance) - 10.f : 200.f;
		if (Gap <= 3.f) continue;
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
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS props:%s: %d meshes, no placeholders, %d standing props on what's under them%s"), *Map, Meshes, Standing, *KnownText);
		return;
	}
	for (const FString& B : Bad) UE_LOG(LogDeadIron, Warning, TEXT("props: placeholder %s"), *B);
	TArray<FString> First(Bad.GetData(), FMath::Min(Bad.Num(), 12));
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED props:%s: %d placeholders or floating props in %d meshes: %s%s%s"), *Map, Bad.Num(), Meshes,
		*FString::Join(First, TEXT("; ")), Bad.Num() > First.Num() ? TEXT("; ...") : TEXT(""), *KnownText);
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
