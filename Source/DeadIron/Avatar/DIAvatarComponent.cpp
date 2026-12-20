// The player's body (DIAvatarComponent.h, Docs/Avatar.md).
#include "Avatar/DIAvatarComponent.h"
#include "Sim/Lie/Lie.h"

#include <cmath>
#include <map>
#include <string>

#include "DeadIron.h"
#include "Avatar/AvatarBody.h"
#include "Avatar/ToolGrip.h"
#include "Camera/CameraComponent.h"
#include "Compass/DIHandCompass.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/World.h"
#include "Game/DICharacter.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kit/DIKitComponent.h"
#include "Push/DIPushHands.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Vehicle/Cab.h"
#include "Vehicle/DITruck.h"
#include "Bike/DIBike.h"
#include "Vehicle/DITruckFrame.h"

namespace DIAvatarDetail
{
const TCHAR* const MeshPath = TEXT("/Game/Avatar/SK_Worker.SK_Worker");
const TCHAR* const MaterialPath = TEXT("/Game/Avatar/MI_Worker.MI_Worker");

FString DataPath(const TCHAR* Rel) { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Rel); }

// Data/Avatar/avatar.json, read once for everyone.
const DeadIronAvatar::FBody* TheBody(FString& Why)
{
	static DeadIronAvatar::FBody Body;
	static bool bRead = false, bOk = false;
	static FString Error;
	if (!bRead)
	{
		bRead = true;
		const FString Path = DataPath(TEXT("Data/Avatar/avatar.json"));
		std::string E;
		bOk = DeadIronAvatar::ReadAvatarFile(TCHAR_TO_UTF8(*Path), Body, &E);
		if (!bOk) Error = Path + TEXT(": ") + UTF8_TO_TCHAR(E.c_str());
	}
	Why = Error;
	return bOk ? &Body : nullptr;
}

const std::map<std::string, double>& Cushions()
{
	static std::map<std::string, double> Out;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		DeadIronAvatar::ReadSeatCushions(TCHAR_TO_UTF8(*DataPath(TEXT("Data/Avatar/seats.json"))), Out);
	}
	return Out;
}

const std::map<std::string, double>& Floors()
{
	static std::map<std::string, double> Out;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = DataPath(TEXT("Data/Avatar/seats.json"));
		std::string E;
		if (!DeadIronAvatar::ReadSeatFloors(TCHAR_TO_UTF8(*Path), Out, &E))
			{ UE_LOG(LogDeadIron, Warning, TEXT("avatar: %s: %s (cab floors at their default)"), *Path, UTF8_TO_TCHAR(E.c_str())); }
	}
	return Out;
}

// Every hand tool's handle (Data/Tools/tools.json "hold"; Docs/Avatar.md "Tool grips"), by its kind in
// lower case (an FName keeps the case it was first made with).
const std::map<std::string, DeadIronAvatar::FToolHold>& ToolHolds()
{
	static std::map<std::string, DeadIronAvatar::FToolHold> Out;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = DataPath(TEXT("Data/Tools/tools.json"));
		std::map<std::string, DeadIronAvatar::FToolHold> Read;
		std::string E;
		if (!DeadIronAvatar::ReadToolHolds(TCHAR_TO_UTF8(*Path), Read, &E))
			{ UE_LOG(LogDeadIron, Warning, TEXT("avatar: %s: %s (tools held the old way)"), *Path, UTF8_TO_TCHAR(E.c_str())); }
		for (const auto& KV : Read) Out[TCHAR_TO_UTF8(*FString(UTF8_TO_TCHAR(KV.first.c_str())).ToLower())] = KV.second;
	}
	return Out;
}

FVector ToF(const DeadIronSim::V3& V) { return FVector(V.x, V.y, V.z); }
DeadIronSim::V3 ToV(const FVector& V) { return DeadIronSim::V3(V.X, V.Y, V.Z); }
FQuat ToF(const DeadIronSim::Quat& Q) { return FQuat(Q.x, Q.y, Q.z, Q.w); }   // (both Hamilton, same axes)

// The local player's camera (none on a dedicated host).
bool LocalCamera(const UWorld* W, FVector& At)
{
	const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return false;
	At = PC->PlayerCameraManager->GetCameraLocation();
	return true;
}
} // namespace DIAvatarDetail

using namespace DIAvatarDetail;

UDIAvatarComponent::UDIAvatarComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the character has moved and the truck has stepped; the cameras update after every group.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(false);   // (nothing of its own goes over the network)
}

UDIAvatarComponent* UDIAvatarComponent::Of(const AActor* Owner) { return Owner ? Owner->FindComponentByClass<UDIAvatarComponent>() : nullptr; }

void UDIAvatarComponent::BeginPlay()
{
	Super::BeginPlay();
	bReady = Setup();
	if (!bReady)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("avatar: %s has no body: %s"), *GetNameSafe(GetOwner()), *Why);
		if (Body) Body->SetVisibility(false), Body->SetCastShadow(false);
		if (Self) Self->SetVisibility(false);
	}
}

void UDIAvatarComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Body) Body->DestroyComponent();
	if (Self) Self->DestroyComponent();
	if (Helmet) Helmet->DestroyComponent();
	Helmet = nullptr;
	Body = Self = nullptr;
	Super::EndPlay(Reason);
}

bool UDIAvatarComponent::Setup()
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent()) return Why = TEXT("no owner"), false;
	const DeadIronAvatar::FBody* B = TheBody(Why);
	if (!B) return false;
	Poser_ = MakeUnique<DeadIronAvatar::FPoser>(*B);
	if (!Poser_->Ok()) return Why = TEXT("the pose can't use avatar.json's bones"), false;
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, MeshPath);
	if (!Mesh) return Why = FString::Printf(TEXT("%s not imported (Tools/avatar/ue_import_avatar.py)"), MeshPath), false;
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (Mat) Material = UMaterialInstanceDynamic::Create(Mat, this);

	auto Make = [&](const TCHAR* Name) {
		UPoseableMeshComponent* M = NewObject<UPoseableMeshComponent>(Owner, Name);
		M->SetupAttachment(Owner->GetRootComponent());
		// Placed in the world each frame (on foot under the capsule, sat at a truck's seat).
		M->SetUsingAbsoluteLocation(true);
		M->SetUsingAbsoluteRotation(true);
		M->SetUsingAbsoluteScale(true);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetGenerateOverlapEvents(false);
		M->SetCanEverAffectNavigation(false);
		M->SetSkinnedAssetAndUpdate(Mesh, true);
		M->SetBoundsScale(1.4f);   // (bent into a seat or a crouch, he leaves the rest pose's box)
		M->RegisterComponent();
		if (Material)
			for (int32 I = 0; I < M->GetNumMaterials(); ++I) M->SetMaterial(I, Material);
		return M;
	};
	Body = Make(TEXT("AvatarBody"));
	Self = Make(TEXT("AvatarSelf"));
	Body->bCastHiddenShadow = true;   // his own shadow, whole, while he sees through his eyes
	Self->SetCastShadow(false);
	Self->SetVisibility(false);
	if (!FindFrame()) return false;
	SetJacket(Jacket);
	SetupHelmet();
	return true;
}

void UDIAvatarComponent::SetupHelmet()
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Bikes/Rider/SM_Helmet.SM_Helmet"));
	FString Unused;
	const DeadIronAvatar::FBody* B = TheBody(Unused);
	if (!Mesh || !B) return;
	HeadBody = B->Find("head");
	if (HeadBody < 0) return;
	// (Its sockets: 1 cm along where Blender's x forward, y left and z up landed in the mesh; his body frame is x forward,
	// y right, z up. Row vectors: the mesh's axes back to Blender's, then Blender's to his.)
	FVector Ax[3];
	const TCHAR* Names[3] = {TEXT("AxisX"), TEXT("AxisY"), TEXT("AxisZ")};
	bool bAxes = true;
	for (int32 I = 0; I < 3; ++I)
	{
		const UStaticMeshSocket* S = Mesh->FindSocket(FName(Names[I]));
		if (!S || S->RelativeLocation.IsNearlyZero()) { bAxes = false; break; }
		Ax[I] = S->RelativeLocation.GetSafeNormal();
	}
	if (bAxes)
	{
		const FMatrix A(Ax[0], Ax[1], Ax[2], FVector::ZeroVector);
		const FMatrix Bm(FVector(1, 0, 0), FVector(0, -1, 0), FVector(0, 0, 1), FVector::ZeroVector);
		HelmetTurn = FTransform(A.Inverse() * Bm).GetRotation();
	}
	Helmet = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("AvatarHelmet"));
	Helmet->SetupAttachment(GetOwner()->GetRootComponent());
	Helmet->SetUsingAbsoluteLocation(true);
	Helmet->SetUsingAbsoluteRotation(true);
	Helmet->SetUsingAbsoluteScale(true);
	Helmet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Helmet->SetGenerateOverlapEvents(false);
	Helmet->SetCanEverAffectNavigation(false);
	Helmet->SetStaticMesh(Mesh);
	Helmet->bCastHiddenShadow = true;   // (his own, seen from his eyes: its shadow, as Body's)
	Helmet->SetVisibility(false);
	Helmet->SetCastShadow(false);
	Helmet->RegisterComponent();
}

void UDIAvatarComponent::StartThrow()
{
	FString Unused;
	const DeadIronAvatar::FBody* B = TheBody(Unused);
	if (!B || BikePose.Pos.empty()) return;
	if (!Rag) Rag = MakeUnique<DeadIronAvatar::FRagdoll>(*B);
	if (!Rag->Ok()) return;
	// Off the seat at the speed it went, lifted a little (the bike kicks him up as it goes down), tumbling forward
	// over the bars the faster it was going.
	FVector V = RideVel.GetClampedToMaxSize(3000.0);
	V.Z = FMath::Max(V.Z, 0.0) + 150.0;
	const FVector Right = BikeFrame.GetRotation().GetRightVector();
	const FVector Spin = Right * FMath::Clamp(RideVel.Size2D() / 350.0, 0.5, 6.0);
	const FQuat R = BikeFrame.GetRotation();
	Rag->Start(BikePose, ToV(BikeFrame.GetLocation()), DeadIronSim::Quat(R.X, R.Y, R.Z, R.W), ToV(V), ToV(Spin));
	bThrown = true;
	ThrownFor = 0.f;
}

bool UDIAvatarComponent::StepThrown(float Dt)
{
	ThrownFor += Dt;
	// Over: his capsule stood up where he lies (ADICharacter: host and owner), or long enough.
	const FVector Mid = ThrownAt();
	const AActor* Me = GetOwner();
	if (!Rag || ThrownFor > 8.f || (ThrownFor > 0.5f && Rag->AtRest() && FVector::Dist2D(Me->GetActorLocation(), Mid) < 150.0))
	{
		bThrown = false;
		LastBike = nullptr;
		return false;
	}
	// The ground under each of his points: the first face looking up below a little over his middle (not a roof
	// over him), nothing of his own nor the bike that threw him.
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRagdoll), false, Me);
	if (ADIBike* B = LastBike.Get()) Q.AddIgnoredActor(B);
	UWorld* W = GetWorld();
	const double RefZ = Mid.Z;
	const DeadIronAvatar::FGroundAt Ground = [&](double X, double Y, double& Z, DeadIronSim::V3& N) {
		FHitResult H;
		if (!W->LineTraceSingleByChannel(H, FVector(X, Y, RefZ + 80.0), FVector(X, Y, RefZ - 3000.0), ECC_Visibility, Q) || H.bStartPenetrating) return false;
		Z = H.ImpactPoint.Z;
		N = ToV(H.ImpactNormal.Z > 0.2 ? FVector(H.ImpactNormal) : FVector::UpVector);
		return true;
	};
	Rag->Step(Dt, Ground);
	Rag->PoseOut(Posed);
	Frame = FTransform::Identity;   // (the ragdoll's pose is in the world frame)
	Nudge = FVector::ZeroVector;
	return true;
}

FVector UDIAvatarComponent::ThrownAt() const { return Rag ? ToF(Rag->Pelvis()) : GetOwner()->GetActorLocation(); }

bool UDIAvatarComponent::ReadyToStand() const { return bThrown && Rag && ((Rag->AtRest() && ThrownFor > 0.5f) || ThrownFor > 5.f); }

void UDIAvatarComponent::PlaceHelmet()
{
	if (!Helmet) return;
	const bool bOn = (Bike.IsValid() || bThrown) && HeadBody >= 0 && HeadBody < int32(Posed.Pos.size());
	if (Helmet->IsVisible() != (bOn && !bFirstPerson)) Helmet->SetVisibility(bOn && !bFirstPerson);
	if (Helmet->CastShadow != bOn) Helmet->SetCastShadow(bOn);
	if (!bOn) return;
	// (Posed in his body frame, which Frame lays in the world: the head bone's joint and its turn from rest.)
	const FQuat Q = Frame.GetRotation() * ToF(Posed.W[HeadBody]) * HelmetTurn;
	Helmet->SetWorldLocationAndRotation(Frame.TransformPosition(ToF(Posed.Pos[HeadBody])), Q);
}

bool UDIAvatarComponent::FindFrame()
{
	FString Unused;
	const DeadIronAvatar::FBody& B = *TheBody(Unused);
	const USkinnedAsset* Asset = Body->GetSkinnedAsset();
	if (!Asset) return Why = TEXT("no mesh"), false;
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const int32 N = Ref.GetNum();
	const TArray<FTransform>& RefLocal = Ref.GetRefBonePose();
	MeshRest.SetNum(N);
	for (int32 I = 0; I < N; ++I)
	{
		const int32 P = Ref.GetParentIndex(I);
		MeshRest[I] = P >= 0 ? RefLocal[I] * MeshRest[P] : RefLocal[I];
	}
	BodyOf.Init(-1, N);
	MeshOf.Init(-1, B.Num());
	for (int32 I = 0; I < B.Num(); ++I)
	{
		const int32 K = Ref.FindBoneIndex(FName(UTF8_TO_TCHAR(B.Name[I].c_str())));
		if (K == INDEX_NONE) return Why = FString::Printf(TEXT("the mesh has no bone %s"), UTF8_TO_TCHAR(B.Name[I].c_str())), false;
		MeshOf[I] = K;
		BodyOf[K] = I;
	}
	for (int32 I = 0; I < B.Num(); ++I)
		if (B.Parent[I] >= 0 && Ref.GetParentIndex(MeshOf[I]) != MeshOf[B.Parent[I]])
			return Why = FString::Printf(TEXT("the mesh's %s hangs off another bone"), UTF8_TO_TCHAR(B.Name[I].c_str())), false;
	auto MeshAt = [&](const char* Name) { return MeshRest[MeshOf[B.Find(Name)]].GetLocation(); };
	auto BodyAt = [&](const char* Name) { return ToF(B.Rest[B.Find(Name)]); };
	// Up his spine and forward along his feet, in both frames.
	const FVector UpB = BodyAt("head") - BodyAt("pelvis"), UpM = MeshAt("head") - MeshAt("pelvis");
	const FVector FwdB = BodyAt("ball_l") - BodyAt("foot_l") + BodyAt("ball_r") - BodyAt("foot_r");
	const FVector FwdM = MeshAt("ball_l") - MeshAt("foot_l") + MeshAt("ball_r") - MeshAt("foot_r");
	if (UpB.Size() < 1.0 || UpM.Size() < 1e-3) return Why = TEXT("the mesh's spine has no length"), false;
	MeshScale = UpM.Size() / UpB.Size();
	const FQuat QB = FRotationMatrix::MakeFromZX(UpB, FwdB).ToQuat();
	const FQuat QM = FRotationMatrix::MakeFromZX(UpM, FwdM).ToQuat();
	ToMesh = QM * QB.Inverse();
	ToMesh.Normalize();
	// His right in the mesh is still his right (an import that mirrored him would swap his hands).
	if (FVector::DotProduct(ToMesh.RotateVector(FVector(0, 1, 0)), MeshAt("thigh_r") - MeshAt("thigh_l")) <= 0.0)
		return Why = TEXT("the mesh is mirrored (his right thigh is on his left)"), false;
	MeshOffset = MeshAt("pelvis") - ToMesh.RotateVector(BodyAt("pelvis") * MeshScale);
	RestMiss = 0.f;
	for (int32 I = 0; I < B.Num(); ++I)
	{
		const FVector Want = MeshOffset + ToMesh.RotateVector(ToF(B.Rest[I]) * MeshScale);
		RestMiss = FMath::Max(RestMiss, float((Want - MeshRest[MeshOf[I]].GetLocation()).Size() / MeshScale));
	}
	HeadBone = MeshOf[B.Find("head")];
	FootBody[0] = B.Find("foot_l");
	FootBody[1] = B.Find("foot_r");
	CS.SetNum(N);
	Local.SetNum(N);
	UE_LOG(LogDeadIron, Log, TEXT("avatar: %s: %d bones, scale %.3f, rest bones within %.2f cm of avatar.json"), *GetNameSafe(GetOwner()), N, MeshScale, RestMiss);
	if (RestMiss > 3.f) return Why = FString::Printf(TEXT("the mesh's bones are %.1f cm from avatar.json's (imported from another worker.glb?)"), RestMiss), false;
	return true;
}

void UDIAvatarComponent::SetJacket(const FLinearColor& Colour)
{
	Jacket = Colour;
	if (Material) Material->SetVectorParameterValue(TEXT("Jacket"), Colour);
}

FVector UDIAvatarComponent::WorldEye() const { return Frame.TransformPosition(ToF(Posed.Eye)); }

void UDIAvatarComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bReady || !Body || !Self) return;
	const double T0 = FPlatformTime::Seconds();
	APawn* Pawn = Cast<APawn>(GetOwner());

	// Sat in a truck: attached to her (Vehicle/DITruck Board) on every machine.
	ADITruck* Now = Cast<ADITruck>(GetOwner()->GetAttachParentActor());
	if (Now != Truck.Get())
	{
		if (ADITruck* Was = Truck.Get()) PrimaryComponentTick.RemovePrerequisite(Was, Was->PrimaryActorTick);
		if (Now) PrimaryComponentTick.AddPrerequisite(Now, Now->PrimaryActorTick);
		Truck = Now;
		Hands = DeadIronAvatar::FCabHands();
	}
	if (Now && !Now->Seat())
	{
		// (A kind with no seat in cabs.json: not drawn, nor his shadow, as before there were bodies.)
		Body->SetVisibility(false);
		Self->SetVisibility(false);
		if (Body->CastShadow) Body->SetCastShadow(false);
		return;
	}
	if (!Body->CastShadow) Body->SetCastShadow(true);
	// Sat on a motorbike: attached to it (Bike/DIBike Board) on every machine.
	ADIBike* OnBike = Now ? nullptr : Cast<ADIBike>(GetOwner()->GetAttachParentActor());
	if (OnBike != Bike.Get())
	{
		if (ADIBike* Was = Bike.Get()) PrimaryComponentTick.RemovePrerequisite(Was, Was->PrimaryActorTick);
		if (OnBike) PrimaryComponentTick.AddPrerequisite(OnBike, OnBike->PrimaryActorTick);
		Bike = OnBike;
	}
	// [M3] Thrown off it: the bike says whom it threw (FellRider), on clients perhaps a moment after he is let go.
	if (OnBike || Now)
	{
		bThrown = false;
		LastBike = OnBike;
		OffBikeFor = 0.f;
	}
	else if (LastBike.IsValid() && !bThrown)
	{
		OffBikeFor += DeltaTime;
		if (LastBike->FellOff() == Pawn && bRode) StartThrow();
		else if (OffBikeFor > 1.f) LastBike = nullptr;
	}
	if (!OnBike) bRode = false;
	if (bThrown)
	{
		bFirstPerson = false;   // (he sees himself fall: ADICharacter's fall camera)
		if (StepThrown(DeltaTime))
		{
			Place();
			if (!Body->IsVisible()) Body->SetVisibility(true);
			if (Self->IsVisible()) Self->SetVisibility(false);
			Apply(Body, false);
			PlaceHelmet();
			CostMs = (FPlatformTime::Seconds() - T0) * 1000.0;
			return;
		}
	}

	// Whose eyes: his own view (on his machine, looking from his eyes or from her cab).
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const AActor* Viewing = PC ? PC->GetViewTarget() : nullptr;
	// (A passenger: attached to her too, but still his own pawn, seeing from his own eyes in her seat.)
	const int32 RideSeat = Now ? Now->RiderSeatOf(Pawn) : -1;
	if (OnBike) bFirstPerson = OnBike->IsLocallyControlled() && OnBike->InFirstPerson() && Viewing == OnBike;
	else bFirstPerson = Now && RideSeat < 0 ? (Now->IsLocallyControlled() && Now->InCabView() && Viewing == Now)
					   : (Pawn && Pawn->IsLocallyControlled() && Viewing == Pawn);

	// Far from the camera: posed 20 times a second.
	FVector Cam;
	const bool bCam = LocalCamera(GetWorld(), Cam);
	Skipped += DeltaTime;
	if (!bFirstPerson && bCam && !Posed.Pos.empty() && FVector::DistSquared(Cam, WorldEye()) > FMath::Square(4000.0) && Skipped < 0.05f) return;
	const float Dt = FMath::Min(Skipped, 0.1f);
	Skipped = 0.f;

	if (Now) GatherSeated(Now, Dt, RideSeat);
	else if (OnBike) GatherOnBike(OnBike, Dt);
	else Gather(Dt);
	Poser_->Step(In, Posed);
	// (Lying, he reaches 1.6 m back from where he stands: his bounds grown so his legs aren't culled.)
	const float Bounds = In.bLying ? 2.4f : 1.4f;
	if (Body->BoundsScale != Bounds)
	{
		Body->SetBoundsScale(Bounds);
		Self->SetBoundsScale(Bounds);
	}
	Place();
	if (OnBike)
	{
		// (What a throw starts from: this pose, its frame, and how fast he went, eased over a few frames.)
		const FVector Was = BikeFrame.GetLocation();
		BikePose = Posed;
		BikeFrame = Frame;
		if (bRode && Dt > 0.f) RideVel = FMath::Lerp(RideVel, (Frame.GetLocation() - Was) / Dt, 0.4f);
		else RideVel = FVector::ZeroVector;
		bRode = true;
	}
	if (Body->IsVisible() == bFirstPerson) Body->SetVisibility(!bFirstPerson);
	if (Self->IsVisible() != bFirstPerson) Self->SetVisibility(bFirstPerson);
	Apply(Body, false);
	if (bFirstPerson) Apply(Self, true);
	PlaceHelmet();
	CostMs = (FPlatformTime::Seconds() - T0) * 1000.0;
}

void UDIAvatarComponent::Gather(float Dt)
{
	In = DeadIronAvatar::FAvatarIn();
	In.Dt = Dt;
	const ACharacter* Ch = Cast<ACharacter>(GetOwner());
	const UCapsuleComponent* Cap = Ch ? Ch->GetCapsuleComponent() : nullptr;
	const FVector CapFeet = Cap ? Cap->GetComponentLocation() - FVector(0, 0, Cap->GetScaledCapsuleHalfHeight()) : GetOwner()->GetActorLocation();
	FVector Feet = CapFeet;
	// Someone else's character: stood on the floor under his capsule, whatever this machine's copy of his
	// capsule says (0.5.2 co-op: after each crouch the friend's copy sank, to his knees by the third). His
	// own machine keeps the capsule's, which his camera is on.
	const APawn* AsPawn = Cast<APawn>(GetOwner());
	const UCharacterMovementComponent* Walk = Ch ? Ch->GetCharacterMovement() : nullptr;
	FloorFix = 0.0;
	const ADICharacter* AsDI = Cast<ADICharacter>(GetOwner());
	if (Cap && AsPawn && !AsPawn->IsLocallyControlled() && Walk && Walk->IsMovingOnGround() && !(AsDI && AsDI->IsLying()))
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIAvatarFloor), false, GetOwner());
		FCollisionResponseParams R;
		Cap->InitSweepCollisionParams(Q, R);
		Q.AddIgnoredActor(GetOwner());
		FHitResult Hit;
		const FVector Mid = Cap->GetComponentLocation();
		// (The floor under his whole foot, as his capsule finds it: a ball a little narrower than it swept down
		// from his middle. A line down his middle missed the slab he stood on at its edge and found the one beside
		// it 5 cm lower, so the friend's body stood sunk 5 cm into the yard: coop:crouch, 0.18.0, body -5.0 cm.)
		const float Radius = Cap->GetScaledCapsuleRadius() * 0.9f;
		const double Down = Cap->GetScaledCapsuleHalfHeight() - Radius + 70.0;
		if (GetWorld()->SweepSingleByChannel(Hit, Mid, Mid - FVector(0, 0, Down), FQuat::Identity, Cap->GetCollisionObjectType(), FCollisionShape::MakeSphere(Radius), Q, R) &&
			!Hit.bStartPenetrating && FMath::Abs(Hit.ImpactPoint.Z - CapFeet.Z) > 3.0)
		{
			Feet.Z = Hit.ImpactPoint.Z;
			FloorFix = Feet.Z - CapFeet.Z;
		}
	}
	const FQuat Yaw = FRotator(0.f, GetOwner()->GetActorRotation().Yaw, 0.f).Quaternion();
	Frame = FTransform(Yaw, Feet);
	In.Velocity = ToV(Yaw.UnrotateVector(GetOwner()->GetVelocity()));
	const UCharacterMovementComponent* Move = Ch ? Ch->GetCharacterMovement() : nullptr;
	In.bInAir = Move && Move->IsFalling();
	// Lying on his back (Game/DICharacter, Docs/Lie.md): on the floor or a creeper's pad.
	const ADICharacter* Lier = Cast<ADICharacter>(GetOwner());
	In.bLying = Lier && Lier->IsLying();
	In.LieBack = In.bLying ? DeadIronLie::BackHeight(Lier->LyingOn() != nullptr) : 0.0;
	// His eye where the camera is: the crouch bends his knees to it.
	if (const UCameraComponent* Eyes = GetOwner()->FindComponentByClass<UCameraComponent>())
		In.EyeHeight = In.bLying ? FMath::Clamp(Eyes->GetComponentLocation().Z - CapFeet.Z, 10.0, 80.0)
								 : FMath::Clamp(Eyes->GetComponentLocation().Z - CapFeet.Z, 60.0, 175.0);   // (over his capsule's feet)
	if (const APawn* P = Cast<APawn>(GetOwner()))
		In.LookPitch = FMath::Clamp(FRotator::NormalizeAxis(P->GetBaseAimRotation().Pitch), -80.0, 80.0);
	// Leaning in over an engine bay or a wheel (on his own machine): he bends from the hips to his eyes.
	if (const ADICharacter* DC = Cast<ADICharacter>(GetOwner()))
		In.EyeForward = FMath::Max(0.0, (double)DC->LeanOffset().X);

	// The ground under each foot: what his capsule stands on (its own channel and responses: a floor
	// that blocks walking but not sight is still a floor), from a little over his feet down a little
	// under them. The camera doesn't drop into a dip, so neither does he much: a step down of more than
	// 12 cm is left to the foot (0.4.0: the estate's shed floor read as a 22 cm drop and took his eye
	// with it).
	if (!In.bInAir && !In.bLying && Cap)
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIAvatarFeet), false, GetOwner());
		FCollisionResponseParams R;
		Cap->InitSweepCollisionParams(Q, R);
		Q.AddIgnoredActor(GetOwner());
		const ECollisionChannel Channel = Cap->GetCollisionObjectType();
		for (int32 S = 0; S < 2; ++S)
		{
			double X = 0.0;
			if (!Posed.Pos.empty() && FootBody[S] >= 0) X = FMath::Clamp(Posed.Pos[FootBody[S]].x, -45.0, 45.0);
			const FVector At = Frame.TransformPosition(FVector(X, S ? 12.0 : -12.0, 0.0));
			FHitResult Hit;
			double G = 0.0;
			if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 30), At - FVector(0, 0, 20), Channel, Q, R) && !Hit.bStartPenetrating)
				G = FMath::Clamp(Hit.ImpactPoint.Z - Feet.Z, -12.0, 25.0);
			(S ? In.GroundR : In.GroundL) = G;
		}
	}
	HandToTool();
	LeftHandToCompass(false);
	HandsToPush();
}

void UDIAvatarComponent::HandsToPush()
{
	// Leaning on a vehicle to push her (Push/DIPushHands, replicated, so everyone sees it): he leans in, his
	// palms flat on her where his reach meets her (the same trace on every machine), shoulder width apart.
	const UDIPushHands* Push = UDIPushHands::Of(GetOwner());
	if (!Push || !Push->Pushing() || In.bLying || In.bInAir) return;
	In.PushLean = Push->Lean();
	FVector At, Dir;
	double Ahead = 50.0, Up = 118.0;
	if (UDIPushHands::Touch(GetOwner(), Push->Pushing(), At, Dir))
	{
		const FVector L = Frame.InverseTransformPosition(At);
		Ahead = FMath::Clamp(L.X - 1.5, 30.0, 62.0);
		Up = FMath::Clamp(L.Z + 8.0, 95.0, 140.0);
	}
	for (int32 S = 0; S < 2; ++S)
	{
		DeadIronAvatar::FHandTarget& T = In.Hand[S];
		T.bOn = true;
		T.At = DeadIronSim::V3(Ahead, S ? 22.0 : -22.0, Up);
		T.Fingers = DeadIronSim::V3(0.1, 0.0, 1.0);
		T.Palm = DeadIronSim::V3(1.0, 0.0, 0.0);
		T.Grip = 0.1;
	}
}

void UDIAvatarComponent::HandToTool()
{
	LeftHandToTorch();
	// The tool in his hand (Kit/DIKitComponent draws it: before his eyes for him, at his hip for the
	// others): his right hand round its grip. The Grip socket: X its working end, Z its top, Y its right.
	const UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	const UStaticMeshComponent* M = Kit ? Kit->InHandMesh() : nullptr;
	if (!M || !M->IsVisible() || M->bHiddenInGame || !M->DoesSocketExist(TEXT("Grip"))) return;
	const FTransform G = M->GetSocketTransform(TEXT("Grip"));
	const FTransform Base(Frame.GetRotation(), Frame.GetLocation() + (bFirstPerson ? Nudge : FVector::ZeroVector));
	const FTransform L = G.GetRelativeTransform(Base);
	// Its handle's own hold: the palm on it, the fingers curled round one way and the thumb the other
	// (Sim/Avatar/ToolGrip; SimTest/Avatar/grip_test checks every tool's on its model).
	const auto H = ToolHolds().find(TCHAR_TO_UTF8(*Kit->InHand().ToString().ToLower()));
	if (H != ToolHolds().end())
	{
		const FQuat Q = L.GetRotation();
		In.Hand[1] = DeadIronAvatar::HoldTarget(H->second, DeadIronSim::Quat(Q.X, Q.Y, Q.Z, Q.W), ToV(L.GetLocation()));
		return;
	}
	const FVector Y = L.GetUnitAxis(EAxis::Y), Z = L.GetUnitAxis(EAxis::Z);
	DeadIronAvatar::FHandTarget& T = In.Hand[1];
	T.bOn = true;
	// The palm on the handle's right side, the fingers down round it, the thumb over the top.
	T.At = ToV(L.GetLocation() + Y * 2.4);
	T.Palm = ToV(-Y);
	T.Fingers = ToV(-Z);
	T.Grip = 0.9;
}

void UDIAvatarComponent::LeftHandToTorch()
{
	// The torch in his LEFT hand (Kit/DIKitComponent TorchInLeft, drawn mirrored from the right hand's place):
	// his left hand round its grip as his right would be round it in the mirror. The right hand's hold
	// (Sim/Avatar/ToolGrip HoldTarget) worked out on the torch mirrored across his up-ahead plane, then mirrored back.
	const UDIKitComponent* Kit = UDIKitComponent::Of(GetOwner());
	const UStaticMeshComponent* M = Kit ? Kit->LeftHandMesh() : nullptr;
	if (!M || !M->IsVisible() || M->bHiddenInGame || !M->DoesSocketExist(TEXT("Grip"))) return;
	const auto H = ToolHolds().find("torch");
	if (H == ToolHolds().end()) return;
	const FTransform G = M->GetSocketTransform(TEXT("Grip"));
	const FTransform Base(Frame.GetRotation(), Frame.GetLocation() + (bFirstPerson ? Nudge : FVector::ZeroVector));
	LeftHandHold(G.GetRelativeTransform(Base), "torch");
}

void UDIAvatarComponent::LeftHandToCompass(bool bSeated)
{
	// The hand compass (Compass/DIHandCompass): seen from his own eyes, where it is drawn before them; else in front of
	// his chest as the others see it, from his eye (seated, Frame is still at his eye here: GatherSeated, Place).
	const UDIHandCompass* C = UDIHandCompass::Of(GetOwner());
	if (!C || !C->IsShown()) return;
	FTransform G;
	if (bFirstPerson && C->ViewGrip(G))
	{
		const FTransform Base(Frame.GetRotation(), Frame.GetLocation() + (bFirstPerson && !bSeated ? Nudge : FVector::ZeroVector));
		LeftHandHold(G.GetRelativeTransform(Base), "compass");
		return;
	}
	FTransform L = C->FrontPlace();
	if (!bSeated) L.AddToTranslation(ToF(Posed.Eye));
	LeftHandHold(L, "compass");
}

void UDIAvatarComponent::LeftHandHold(const FTransform& L, const char* Hold)
{
	const auto H = ToolHolds().find(Hold);
	if (H == ToolHolds().end()) return;
	const FQuat Q = L.GetRotation();
	const FVector P = L.GetLocation();
	// (A reflection across the XZ plane: y negated; a turn reflected so, its x and z parts negated.)
	DeadIronAvatar::FHandTarget T = DeadIronAvatar::HoldTarget(H->second, DeadIronSim::Quat(-Q.X, Q.Y, -Q.Z, Q.W), DeadIronSim::V3(P.X, -P.Y, P.Z));
	auto Flip = [](DeadIronSim::V3& V) { V.y = -V.y; };
	Flip(T.At);
	Flip(T.Fingers);
	Flip(T.Palm);
	Flip(T.Mid);
	Flip(T.Along);
	Flip(T.ForeDir);
	In.Hand[0] = T;
}

void UDIAvatarComponent::GatherSeated(ADITruck* T, float Dt, int32 Seat)
{
	In = DeadIronAvatar::FAvatarIn();
	In.Dt = Dt;
	const DeadIronSim::CabSeat& Driver = *T->Seat();
	if (Seat >= 0 && Seat < int32(Driver.Riders.size()))
	{
		// A passenger (Docs/Passengers.md): sat as her driver sits, at his own seat's eye, his hands in his
		// lap and his feet where the driver's rest with nothing pressed, looking where he looks.
		DeadIronSim::CabSeat S = Driver;
		S.Eye = Driver.Riders[size_t(Seat)];
		const FTransform D = T->DesignFrame();
		const FQuat Rot = D.GetRotation() * FRotator(0.f, -90.f, 0.f).Quaternion();
		Frame = FTransform(Rot, D.TransformPosition(DITruckFrame::ToUnreal(S.Eye)));
		const std::string KindId = T->SeatId();
		Hands.FloorBelowEye = DeadIronAvatar::SeatFloor(Floors(), KindId);
		Hands.CushionBelowEye = DeadIronAvatar::SeatCushion(Cushions(), KindId);
		DeadIronAvatar::FCabControls Rest;
		Rest.bHandbrake = true;
		Hands.Step(Driver, Rest, Dt, In);   // (his feet as hers rest: relative to the eye, so they come with him)
		for (int32 H = 0; H < 2; ++H)
		{
			In.Hand[H] = DeadIronAvatar::FHandTarget();
			In.Hand[H].bOn = true;
			In.Hand[H].At = DeadIronAvatar::V3(30.0, H == 0 ? -14.0 : 14.0, -58.0);
			In.Hand[H].Fingers = DeadIronAvatar::V3(1, 0, 0);
			In.Hand[H].Palm = DeadIronAvatar::V3(0, 0, -1);
			In.Hand[H].Grip = 0.3;
		}
		const AController* Ctl = Cast<APawn>(GetOwner()) ? Cast<APawn>(GetOwner())->GetController() : nullptr;
		const FRotator Look = Ctl ? Ctl->GetControlRotation() : Cast<APawn>(GetOwner())->GetBaseAimRotation();
		const FVector Dir = Rot.UnrotateVector(Look.Vector());
		In.LookPitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1.0, 1.0))), -60.0, 60.0);
		In.LookYaw = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), -75.0, 75.0);
		LeftHandToCompass(true);
		return;
	}
	const DeadIronSim::CabSeat& S = Driver;
	// His body frame in her cab: his nose her nose (her design frame's local -Y), his right her +X.
	const FTransform D = T->DesignFrame();
	const FQuat Rot = D.GetRotation() * FRotator(0.f, -90.f, 0.f).Quaternion();
	Frame = FTransform(Rot, D.TransformPosition(DITruckFrame::ToUnreal(S.Eye)));   // (the eye's place for now: Place moves it)

	const FDITruckControls& C = T->ShownControls();
	DeadIronAvatar::FCabControls CC;
	CC.Steer = C.Steer;
	CC.Throttle = C.Throttle;
	CC.Brake = C.Brake;
	CC.HandThrottle = C.HandThrottle;
	CC.Gear = C.Gear;
	CC.Range = C.Range;
	CC.bHandbrake = C.bHandbrake;
	CC.bFourWD = C.bFourWD;
	CC.bDiffLock = C.bDiffLock;
	CC.bMaster = C.bMaster;
	CC.bStarter = C.bStarter;
	CC.bStop = C.bStop;
	const std::string KindId = T->SeatId();   // ("scout@rebuild" in the rebuilt Scout: its own floor and cushion)
	Hands.FloorBelowEye = DeadIronAvatar::SeatFloor(Floors(), KindId);
	Hands.CushionBelowEye = DeadIronAvatar::SeatCushion(Cushions(), KindId);   // (he sits on it: 0.4.0 sat through it)
	Hands.Step(S, CC, Dt, In);

	// Where he looks: his driver's view on his machine, the pitch every pawn sends on the others'.
	const AController* Ctl = T->GetController();
	if (T->IsLocallyControlled() && Ctl)
	{
		const FVector Dir = Rot.UnrotateVector(Ctl->GetControlRotation().Vector());
		In.LookPitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1.0, 1.0))), -60.0, 60.0);
		In.LookYaw = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), -75.0, 75.0);
	}
	else
	{
		const double Nose = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Rot.GetForwardVector().Z, -1.0, 1.0)));
		In.LookPitch = FMath::Clamp(FRotator::NormalizeAxis(T->GetBaseAimRotation().Pitch) - Nose, -60.0, 60.0);
	}
	// The hand compass held up: his left hand off her wheel to hold it (she steers on his right).
	LeftHandToCompass(true);
}

void UDIAvatarComponent::GatherOnBike(ADIBike* B, float Dt)
{
	// Sat on it or stood on the pegs: his eye where the bike puts it (RiderPlaces: the stance), his hands round the grips
	// with his elbows up and out (M3, the motocross attack position), the balls of his feet on the pegs, all relative to
	// his eye; the inside foot out in a slow tight turn, and a foot down when stopped (both on soft ground).
	In = DeadIronAvatar::FAvatarIn();
	In.Dt = Dt;
	In.bSeated = true;
	ADIBike::FRiderPlaces P;
	if (!B->RiderPlaces(P))
	{
		Gather(Dt);
		return;
	}
	Frame = P.Eye;
	auto Rel = [this](const FVector& W) { return ToV(Frame.InverseTransformPosition(W)); };
	for (int32 H = 0; H < 2; ++H)
	{
		DeadIronAvatar::FHandTarget& T = In.Hand[H];
		T.bOn = true;
		// (A round grip, 32 mm across, along the bars: the palm on its top, the fingers round it.)
		const DeadIronAvatar::V3 Mid = Rel(P.Grip[H]);
		T.Mid = Mid;
		T.Along = (Rel(P.Grip[1]) - Rel(P.Grip[0])).Normalized();
		T.Half = T.Wide = T.Round = 1.6;
		T.At = Mid + DeadIronAvatar::V3(0.0, 0.0, 1.6);
		T.Palm = DeadIronAvatar::V3(0, 0, -1);
		T.Fingers = DeadIronAvatar::V3(1, 0, 0);
		T.Grip = 0.9;
		// (The ankle over the peg: a little back of it and up, the ball of the foot on it.)
		In.Foot[H] = Rel(P.Peg[H]) + DeadIronAvatar::V3(-9.0, 0.0, 8.5);
	}
	{
		const FDIBikeShow& S = B->Shown();
		const float V = FMath::Abs(S.Speed);
		const FQuat R = P.Eye.GetRotation();
		const FVector Fwd = R.GetAxisX(), Right = R.GetAxisY();
		const int32 Low = S.Lean > 0.f ? 1 : 0;   // (+ lean: over to the right)
		const bool bSoft = S.Soft[0] > 128 || S.Soft[1] > 128;
		for (int32 H = 0; H < 2; ++H)
		{
			const float Out = H == 1 ? 1.f : -1.f;
			// In a slow tight turn, the inside foot out and forward, skimming the ground (a save if the front washes out).
			const float Turn = FMath::Clamp((FMath::Abs(S.Lean) - 0.25f) / 0.15f, 0.f, 1.f) * FMath::Clamp((11.f - V) / 3.f, 0.f, 1.f) *
							   FMath::Clamp((V - 1.5f) / 1.f, 0.f, 1.f) * (H == Low ? 1.f : 0.f);
			// Stopped (not on its stand): a foot down on the low side, both on soft ground.
			const bool bStop = V < 1.2f && !S.bStand && !S.bCrashed && (H == Low || bSoft);
			const float Want = (bStop || Turn > 0.f) && !S.bStanding ? FMath::Max(Turn, bStop ? 1.f : 0.f) : 0.f;
			FootOut[H] = FMath::FInterpTo(FootOut[H], Want, Dt, 8.f);
			if (FootOut[H] < 0.01f) continue;
			FVector To = P.Peg[H] + Fwd * (bStop ? 6.f : 30.f) + Right * Out * (bStop ? 22.f : 18.f);
			if (bStop)
			{
				// (On the ground below there, the ankle a little over it.)
				FHitResult Hit;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRiderFoot), false, B);
				Q.AddIgnoredActor(GetOwner());
				if (GetWorld()->LineTraceSingleByChannel(Hit, To + FVector(0, 0, 40), To - FVector(0, 0, 120), ECC_Visibility, Q)) To = Hit.ImpactPoint + FVector(0, 0, 9);
				else To.Z -= 30.f;
			}
			else To.Z -= 15.f;
			In.Foot[H] = In.Foot[H] + (Rel(To) - In.Foot[H]) * double(FootOut[H]);
		}
		In.ElbowsUp = S.bStanding ? 1.0 : 0.75;
	}
	In.bFeetOnFloor = true;
	In.SeatBelowEye = B->Shown().bStanding ? 0.0 : -Rel(P.Seat).z;   // (stood up on the pegs: off the seat)
	const FRotator Look = B->IsLocallyControlled() ? B->RiderLook() : FRotator::ZeroRotator;
	In.LookPitch = FMath::Clamp(double(Look.Pitch), -60.0, 60.0);
	In.LookYaw = FMath::Clamp(double(Look.Yaw), -75.0, 75.0);
}

void UDIAvatarComponent::Place()
{
	if (Truck.IsValid() || Bike.IsValid())
	{
		// His eye at her seat's.
		const FVector EyeAt = Frame.GetLocation();
		Frame.SetLocation(EyeAt - Frame.GetRotation().RotateVector(ToF(Posed.Eye)));
		Nudge = FVector::ZeroVector;
	}
	else if (bFirstPerson)
	{
		// The copy he sees under the camera: whatever the pose's eye lags the camera by.
		const UCameraComponent* Eyes = GetOwner()->FindComponentByClass<UCameraComponent>();
		Nudge = Eyes ? (Eyes->GetComponentLocation() - WorldEye()).GetClampedToMaxSize(30.0) : FVector::ZeroVector;
	}
	else
		Nudge = FVector::ZeroVector;
	// Mesh space is his body frame turned (and scaled) by ToMesh: the component turns it back.
	const FQuat CompRot = Frame.GetRotation() * ToMesh.Inverse();
	const FVector Scale(1.0 / MeshScale);
	const FVector At = Frame.GetLocation() - CompRot.RotateVector(MeshOffset / MeshScale);
	Body->SetWorldLocationAndRotation(At, CompRot);
	Body->SetWorldScale3D(Scale);
	Self->SetWorldLocationAndRotation(At + Nudge, CompRot);
	Self->SetWorldScale3D(Scale);
}

void UDIAvatarComponent::Apply(UPoseableMeshComponent* M, bool bNoHead)
{
	const USkinnedAsset* Asset = M->GetSkinnedAsset();
	if (!Asset || int32(Posed.W.size()) != MeshOf.Num()) return;
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const TArray<FTransform>& RefLocal = Ref.GetRefBonePose();
	const int32 N = CS.Num();
	if (M->BoneSpaceTransforms.Num() != N) return;
	const FQuat Back = ToMesh.Inverse();
	for (int32 K = 0; K < N; ++K)
	{
		const int32 P = Ref.GetParentIndex(K);
		const int32 B = BodyOf[K];
		if (B >= 0)
		{
			FQuat Q = ToMesh * ToF(Posed.W[B]) * Back * MeshRest[K].GetRotation();
			Q.Normalize();
			const FVector L = MeshOffset + ToMesh.RotateVector(ToF(Posed.Pos[B]) * MeshScale);
			if (L.ContainsNaN() || Q.ContainsNaN()) return;   // (never draw a broken pose)
			CS[K] = FTransform(Q, L, MeshRest[K].GetScale3D());
		}
		else
			CS[K] = P >= 0 ? RefLocal[K] * CS[P] : RefLocal[K];
		Local[K] = P >= 0 ? CS[K].GetRelativeTransform(CS[P]) : CS[K];
	}
	// His own copy: the head folded into the neck, so his eyes are not inside it.
	if (bNoHead && HeadBone != INDEX_NONE) Local[HeadBone].SetScale3D(FVector(0.02));
	M->BoneSpaceTransforms = Local;
	M->MarkRefreshTransformDirty();
}
