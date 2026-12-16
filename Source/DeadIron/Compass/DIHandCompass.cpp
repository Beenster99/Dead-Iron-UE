#include "Compass/DIHandCompass.h"

#include <cmath>

#include "Avatar/DIAvatarComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/DICharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kit/DIKitItem.h"
#include "Net/UnrealNetwork.h"
#include "Vehicle/DITruck.h"

namespace DIHandCompassDetail
{
FTransform PlaceOf(const DeadIronCompass::FHeld& H)
{
	return FTransform(FRotator(H.Pitch, H.Yaw, H.Roll), FVector(H.X, H.Y, H.Z));
}
// Unreal's north (the paper map's, UI/DIHUD DrawCompass): -Y.
const FVector North(0.0, -1.0, 0.0);
} // namespace DIHandCompassDetail
using namespace DIHandCompassDetail;

UDIHandCompass::UDIHandCompass()
{
	PrimaryComponentTick.bCanEverTick = true;
	// (After the truck sat in has moved, as the avatar is; the avatar after this, for its left hand.)
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

UDIHandCompass* UDIHandCompass::Of(const AActor* Owner) { return Owner ? Owner->FindComponentByClass<UDIHandCompass>() : nullptr; }

ADICharacter* UDIHandCompass::WalkerOf(const APlayerController* PC)
{
	APawn* P = PC ? PC->GetPawn() : nullptr;
	if (ADICharacter* C = Cast<ADICharacter>(P)) return C;
	// Driving: the character sat in her driving seat (Vehicle/DITruck Board attaches him to her on every machine;
	// her passengers are their own pawns, so not this).
	if (ADITruck* T = Cast<ADITruck>(P))
	{
		TArray<AActor*> On;
		T->GetAttachedActors(On);
		for (AActor* A : On)
			if (ADICharacter* C = Cast<ADICharacter>(A))
				if (T->RiderSeatOf(C) < 0) return C;
	}
	return nullptr;
}

void UDIHandCompass::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDIHandCompass, bUp);
}

void UDIHandCompass::BeginPlay()
{
	Super::BeginPlay();
	for (TObjectPtr<UStaticMeshComponent>* M : {&Case, &Card})
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner(), M == &Case ? TEXT("HandCompassCase") : TEXT("HandCompassCard"));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetGenerateOverlapEvents(false);
		C->SetupAttachment(GetOwner()->GetRootComponent());
		C->RegisterComponent();
		C->SetVisibility(false);
		*M = C;
	}
	// The avatar's left hand goes to it: posed after this has placed it.
	if (UDIAvatarComponent* A = UDIAvatarComponent::Of(GetOwner())) A->AddTickPrerequisiteComponent(this);
}

void UDIHandCompass::HostSetUp(bool bInUp)
{
	if (bUp == bInUp) return;
	bUp = bInUp;
	if (AActor* O = GetOwner()) O->ForceNetUpdate();
}

void UDIHandCompass::SetHeldHere(bool bHeld)
{
	bHeldHere = bHeld;
	HeldFrame = GFrameCounter;
}

bool UDIHandCompass::IsHeld() const
{
	// (Its owner's controller says so every frame; a frame or two late is still it.)
	const bool bMine = HeldFrame != 0 && GFrameCounter - HeldFrame <= 2;
	return bMine ? bHeldHere : bUp;
}

double UDIHandCompass::Reading() const
{
	// The card's north is Swing.Angle clockwise of the lubber mark, so the mark is that much anticlockwise of north.
	double B = std::fmod(-Swing.Angle, 360.0);
	if (B < 0.0) B += 360.0;
	return B >= 360.0 ? 0.0 : B;
}

FTransform UDIHandCompass::FrontPlace() const
{
	return PlaceOf(DeadIronCompass::InFront(Raise.Eased()));
}

bool UDIHandCompass::ViewGrip(FTransform& Out) const
{
	if (!bInView || !Raise.Shown() || !Case || !Case->IsVisible()) return false;
	const UStaticMesh* M = Case->GetStaticMesh();
	Out = M && Case->DoesSocketExist(TEXT("Grip")) ? Case->GetSocketTransform(TEXT("Grip")) : Case->GetComponentTransform();
	return true;
}

void UDIHandCompass::FindModels()
{
	if (bModels) return;
	bModels = true;
	CaseModel = ADIKitItem::ModelOf(FName(TEXT("compassCase")));
	CardModel = ADIKitItem::ModelOf(FName(TEXT("compassCard")));
	if (!CaseModel.IsValid())
	{
		// (Not yet imported on this PC: the whole pocket compass, its card painted on, without a card of its own.)
		CaseModel = ADIKitItem::ModelOf(FName(TEXT("compass")));
		CardModel = nullptr;
	}
	if (Case && CaseModel.IsValid()) Case->SetStaticMesh(CaseModel.Get());
	if (Card && CardModel.IsValid()) Card->SetStaticMesh(CardModel.Get());
}

void UDIHandCompass::Hide()
{
	if (Case && Case->IsVisible()) Case->SetVisibility(false);
	if (Card && Card->IsVisible()) Card->SetVisibility(false);
	bInView = false;
}

void UDIHandCompass::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* Me = GetOwner();
	if (!Me || !Case || !Card) return;

	// Sat in a truck: ticked after her, so it is where her cab is this frame.
	AActor* Truck = Me->GetAttachParentActor();
	if (Truck != After.Get())
	{
		if (AActor* Was = After.Get()) PrimaryComponentTick.RemovePrerequisite(Was, Was->PrimaryActorTick);
		if (Truck) PrimaryComponentTick.AddPrerequisite(Truck, Truck->PrimaryActorTick);
		After = Truck;
	}

	const bool bHeld = IsHeld();
	Raise.Step(bHeld, DeltaTime);
	if (!Raise.Shown())
	{
		Hide();
		Swing.Reset();
		return;
	}
	FindModels();
	if (!CaseModel.IsValid())
	{
		Hide();
		return;
	}

	// Its owner's machine: before the eyes of whatever camera is looked through.
	const bool bMine = HeldFrame != 0 && GFrameCounter - HeldFrame <= 2;
	if (bMine)
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		AActor* Viewing = PC ? PC->GetViewTarget() : nullptr;
		UCameraComponent* Cam = nullptr;
		if (Viewing)
		{
			TArray<UCameraComponent*> Cams;
			Viewing->GetComponents<UCameraComponent>(Cams);
			for (UCameraComponent* C : Cams)
				if (C->IsActive())
				{
					Cam = C;
					break;
				}
		}
		if (Cam)
		{
			const float Fov = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : Cam->FieldOfView;
			bInView = true;
			Draw(Cam, PlaceOf(DeadIronCompass::InView(Raise.Eased(), Fov)), DeltaTime);
			return;
		}
	}
	// Everyone else's: in his left hand in front of his chest, from his body at his eye (Avatar/DIAvatarComponent).
	const UDIAvatarComponent* A = UDIAvatarComponent::Of(Me);
	if (!A || !A->IsReady())
	{
		Hide();
		return;
	}
	bInView = false;
	const FTransform Eye(A->BodyFrame().GetRotation(), A->WorldEye());
	Draw(nullptr, FrontPlace() * Eye, DeltaTime);
}

void UDIHandCompass::Draw(USceneComponent* Parent, const FTransform& CaseGrip, float Dt)
{
	// Attached to the camera (its owner's) or to his own root (the others'), placed by its middle (Kit/DIKitItem GripAt).
	USceneComponent* To = Parent ? Parent : GetOwner()->GetRootComponent();
	for (UStaticMeshComponent* C : {Case.Get(), Card.Get()})
		if (C->GetAttachParent() != To) C->AttachToComponent(To, FAttachmentTransformRules::KeepRelativeTransform);
	UStaticMesh* CaseM = CaseModel.Get();
	const FTransform CaseWorld = Parent ? CaseGrip * Parent->GetComponentTransform() : CaseGrip;
	if (Parent) Case->SetRelativeTransform(ADIKitItem::GripAt(CaseM, CaseGrip));
	else Case->SetWorldTransform(ADIKitItem::GripAt(CaseM, CaseGrip));
	if (!Case->IsVisible()) Case->SetVisibility(true);

	// Where north is in the case: the world's north brought into the case's frame, its angle about the case's face
	// (x the lubber mark, y to its right: clockwise seen from above, as bearings go).
	const FVector N = CaseWorld.InverseTransformVectorNoScale(North);
	if (FMath::Abs(N.X) + FMath::Abs(N.Y) > 1e-3) Want = FMath::RadiansToDegrees(FMath::Atan2(N.Y, N.X));
	Swing.Step(Want, Dt);

	UStaticMesh* CardM = CardModel.Get();
	if (!CardM)
	{
		if (Card->IsVisible()) Card->SetVisibility(false);
		return;
	}
	const FTransform CardGrip = FTransform(FRotator(0.0, Swing.Angle, 0.0)) * CaseGrip;
	if (Parent) Card->SetRelativeTransform(ADIKitItem::GripAt(CardM, CardGrip));
	else Card->SetWorldTransform(ADIKitItem::GripAt(CardM, CardGrip));
	if (!Card->IsVisible()) Card->SetVisibility(true);
}
