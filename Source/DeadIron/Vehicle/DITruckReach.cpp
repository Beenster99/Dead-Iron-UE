#include "Vehicle/DITruckReach.h"
#include "Vehicle/DIPartIds.h"

#include "DeadIron.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Sim/Vehicle/BodyReach.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"

UDITruckReach::UDITruckReach()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;   // (a part comes off and its box goes with it, near enough at once)
	SetIsReplicatedByDefault(false);
}

ADITruck* UDITruckReach::Truck() const { return Cast<ADITruck>(GetOwner()); }

UBoxComponent* UDITruckReach::NewBox(ADITruck* T, USceneComponent* Parent, const FName Name, const FBox& Local)
{
	UBoxComponent* B = NewObject<UBoxComponent>(T, Name);
	B->SetupAttachment(Parent);
	B->SetRelativeLocation(Local.GetCenter());
	B->SetBoxExtent(Local.GetExtent().ComponentMax(FVector(1.f)), false);
	// People on foot only: everything else (traces, the camera, things of the kit) goes on as before.
	B->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	B->SetCollisionObjectType(ECC_WorldDynamic);
	B->SetCollisionResponseToAllChannels(ECR_Ignore);
	B->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	B->SetGenerateOverlapEvents(false);
	// (Stepped up onto, a bumper or a step; climbed onto with the Jump key, a wing or a tyre: Game/DICharacter.)
	B->CanCharacterStepUpOn = ECB_Yes;
	B->SetHiddenInGame(true);
	B->RegisterComponent();
	return B;
}

bool UDITruckReach::Build(const FVector& BodyLoM, const FVector& BodyHiM)
{
	ADITruck* T = Truck();
	if (!T || T->ModelParts() == 0 || !T->Sim()) return false;
	using DeadIronSim::V3;
	const V3 Com = T->Sim()->Kit().Com;
	// Each part's box as she hangs it, in her design frame (for the cut), and on the part itself.
	std::vector<DeadIronSim::ReachBox> Parts;
	for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& P : T->PartMeshes())
	{
		UStaticMeshComponent* C = P.Value;
		if (!C || !C->GetStaticMesh()) continue;
		const FBox Local = C->GetStaticMesh()->GetBoundingBox();
		const FBox InTruck = Local.TransformBy(C->GetRelativeTransform());
		DeadIronSim::ReachBox R;
		R.Part = DIPartIds::Std(P.Key);
		const V3 A = DITruckFrame::FromUnreal(InTruck.Min) + Com, B = DITruckFrame::FromUnreal(InTruck.Max) + Com;
		R.Lo = V3(FMath::Min(A.x, B.x), FMath::Min(A.y, B.y), FMath::Min(A.z, B.z));
		R.Hi = V3(FMath::Max(A.x, B.x), FMath::Max(A.y, B.y), FMath::Max(A.z, B.z));
		Parts.push_back(R);
		if (DeadIronSim::IsWholeBodyPart(R.Part)) continue;
		if (UBoxComponent* Box = NewBox(T, C, *FString::Printf(TEXT("Reach_%s"), *P.Key.ToString()), Local))
		{
			Made.Add(Box);
			Boxes.Add({C, Box, P.Key});
		}
	}
	const DeadIronSim::BodyCut Cut = DeadIronSim::CutBodyAtBay(V3(BodyLoM.X, BodyLoM.Y, BodyLoM.Z), V3(BodyHiM.X, BodyHiM.Y, BodyHiM.Z), Parts);
	bCut = Cut.bCut;
	// (Her design frame about her centre of mass is her actor's frame: ToUnreal(P - Com).)
	const FVector Lo = DITruckFrame::ToUnreal(Cut.Lo - Com), Hi = DITruckFrame::ToUnreal(Cut.Hi - Com);
	FBox Box(Lo.ComponentMin(Hi), Lo.ComponentMax(Hi));
	Body = NewBox(T, T->GetRootComponent(), TEXT("Reach_Body"), Box);
	UE_LOG(LogDeadIron, Log, TEXT("%s: %d part boxes for people on foot, her body box %s"), *T->GetName(), Boxes.Num(), bCut ? TEXT("cut back behind her engine") : TEXT("whole"));
	return true;
}

void UDITruckReach::PartBoxes(TArray<const UBoxComponent*>& Out) const
{
	for (const FPartBox& B : Boxes)
		if (const UBoxComponent* Box = B.Box.Get())
			if (Box->IsRegistered() && Box->IsCollisionEnabled()) Out.Add(Box);
}

UBoxComponent* UDITruckReach::BoxOf(FName Part) const
{
	for (const FPartBox& B : Boxes)
		if (B.Id == Part) return B.Box.Get();
	return nullptr;
}

void UDITruckReach::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// A part off her (the teardown hides it here: ADITruck::ShowPart): nothing to bump into there.
	for (const FPartBox& B : Boxes)
		if (UBoxComponent* Box = B.Box.Get())
		{
			const ECollisionEnabled::Type Want = ADITruck::PartShown(B.Part.Get()) ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision;
			if (Box->GetCollisionEnabled() != Want) Box->SetCollisionEnabled(Want);
		}
}
