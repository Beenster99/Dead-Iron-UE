#include "Game/DICharacter.h"

#include "Avatar/DIAvatarComponent.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerState.h"
#include "Compass/DIHandCompass.h"
#include "Kit/DIKitComponent.h"
#include "Gear/DIGearSubsystem.h"
#include "Lie/DICreeper.h"
#include "Sim/Lie/Lie.h"
#include "UI/DIPrompts.h"
#include "Game/DISettings.h"
#include "Pad/DIPad.h"
#include "Vehicle/DITruck.h"
#include "Recovery/DILiftBagHands.h"
#include "Sim/Vehicle/BodyReach.h"
#include "Vehicle/DITruckReach.h"
#include "Wade/DIWadeComponent.h"
#include "Camera/CameraComponent.h"
#include "Bike/DIBike.h"
#include "Bike/DIBikeHands.h"
#include "Bike/DIBikeSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Game/DIPlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ADICharacter::ADICharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	// A person 1.8 m tall: the capsule's half height includes its round ends.
	GetCapsuleComponent()->InitCapsuleSize(34.f, 90.f);
	// Felt by traces and sweeps only, never a solid body in Chaos: a capsule set somewhere (lying down onto the
	// creeper under a truck, standing up, a teleport) would otherwise be an unstoppable kinematic shape that the
	// solver pushes trucks and gear out of. What a person does to loose things is the movement's push below.
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxWalkSpeedCrouched = 200.f;
	Move->JumpZVelocity = 380.f;     // about 0.4 m: a step up onto a bumper, not a leap
	Move->AirControl = 0.2f;
	Move->BrakingDecelerationWalking = 1800.f;
	Move->GetNavAgentPropertiesRef().bCanCrouch = true;
	Move->bCanWalkOffLedgesWhenCrouching = true;
	Move->SetWalkableFloorAngle(50.f);   // steep banks and ramps, not walls
	Move->MaxStepHeight = 40.f;           // up onto a kerb, a pallet, a truck's step
	// Walking into loose things pushes them as a person would: with a person's strength, about 300 N, whatever
	// they weigh, so a generator is leant on rather than kicked and a truck does not move at all. (Unreal's
	// default leans 750000 kg cm/s2 = 7500 N on any physics body it touches: 0.13.0, the person: "large generator
	// bounces about when you bump into it", and the creeper under a truck shoved it about.)
	Move->bEnablePhysicsInteraction = true;
	Move->bPushForceScaledToMass = false;
	Move->PushForceFactor = 30000.f;      // kg cm/s2 = 300 N, while leaning on it
	Move->InitialPushForceFactor = 500.f; // kg cm/s from the first touch (5 cm/s on a 100 kg generator)
	Move->bPushForceUsingZOffset = false;
	Move->bScalePushForceToVelocity = true;

	// The view from the eyes, 1.56 m up (the capsule's middle is 0.9 m up): the avatar's eye (Sim/Avatar BodyScale).
	Eyes = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
	Eyes->SetupAttachment(GetCapsuleComponent());
	Eyes->SetRelativeLocation(FVector(8.f, 0.f, 66.f));
	Eyes->bUsePawnControlRotation = true;
	Eyes->SetFieldOfView(90.f);
	BaseEyeHeight = 66.f;
	CrouchedEyeHeight = 35.f;
	NormalCrouchHalf = Move->GetCrouchedHalfHeight();

	// Placeholder body for the others to see: engine basic shapes, coloured per player.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Shape(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Wade = CreateDefaultSubobject<UDIWadeComponent>(TEXT("Wade"));
	LiftBagHands = CreateDefaultSubobject<UDILiftBagHands>(TEXT("LiftBagHands"));
	Avatar = CreateDefaultSubobject<UDIAvatarComponent>(TEXT("Avatar"));
	HandCompass = CreateDefaultSubobject<UDIHandCompass>(TEXT("HandCompass"));
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(GetCapsuleComponent());
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetOwnerNoSee(true);
	Body->bCastHiddenShadow = true;   // the owner still sees their own shadow
	if (Cylinder.Succeeded()) Body->SetStaticMesh(Cylinder.Object);
	if (Shape.Succeeded()) Body->SetMaterial(0, Shape.Object);
	// The cylinder is 1 m across and 1 m tall: a body 0.6 m across, 1.45 m from the feet up.
	Body->SetRelativeScale3D(FVector(0.6f, 0.45f, 1.45f));
	Body->SetRelativeLocation(FVector(0.f, 0.f, -90.f + 72.5f));

	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
	Head->SetupAttachment(GetCapsuleComponent());
	Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Head->SetOwnerNoSee(true);
	Head->bCastHiddenShadow = true;
	if (Sphere.Succeeded()) Head->SetStaticMesh(Sphere.Object);
	if (Shape.Succeeded()) Head->SetMaterial(0, Shape.Object);
	// Kept clear of the body (a 3 cm gap) so the two never share a surface.
	Head->SetRelativeScale3D(FVector(0.24f, 0.22f, 0.27f));
	Head->SetRelativeLocation(FVector(0.f, 0.f, -90.f + 145.f + 3.f + 13.5f));

	NameTag = CreateDefaultSubobject<UTextRenderComponent>(TEXT("NameTag"));
	NameTag->SetupAttachment(GetCapsuleComponent());
	NameTag->SetRelativeLocation(FVector(0.f, 0.f, 112.f));
	NameTag->SetHorizontalAlignment(EHTA_Center);
	NameTag->SetVerticalAlignment(EVRTA_TextBottom);
	NameTag->SetWorldSize(16.f);
	NameTag->SetOwnerNoSee(true);
	NameTag->SetCastShadow(false);
}

void ADICharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADICharacter, bRunning, COND_SkipOwner);
	DOREPLIFETIME(ADICharacter, bLying);
	DOREPLIFETIME(ADICharacter, Creeper);
	DOREPLIFETIME(ADICharacter, RideTruck);
	DOREPLIFETIME(ADICharacter, RideSeat);
}

void ADICharacter::BeginPlay()
{
	Super::BeginPlay();
	if (Body && Body->GetMaterial(0)) BodyMaterial = Body->CreateDynamicMaterialInstance(0);
	if (Head && BodyMaterial) Head->SetMaterial(0, BodyMaterial);
	RefreshLook();
}

void ADICharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	RefreshLook();   // the host's own and its players' characters
}

void ADICharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	RefreshLook();
}

void ADICharacter::RefreshLook()
{
	const ADIPlayerState* PS = GetPlayerState<ADIPlayerState>();
	if (!PS) return;
	if (BodyMaterial) BodyMaterial->SetVectorParameterValue(TEXT("Color"), PS->GetColour());
	if (Avatar) Avatar->SetJacket(PS->GetColour());
	if (ShownName != PS->GetPlayerName())
	{
		ShownName = PS->GetPlayerName();
		NameTag->SetText(FText::FromString(ShownName));
		NameTag->SetTextRenderColor(PS->GetColour().ToFColor(true));
	}
}

void ADICharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Names change after the character arrives (InitNewPlayer, a rename): pick them up.
	if (const APlayerState* PS = GetPlayerState())
		if (PS->GetPlayerName() != ShownName) RefreshLook();
	ShowBody();
	// Upright on his feet (0.6.0: out of a truck on her side he kept her roll, and the view with him):
	// sat in a truck he turns with her; out, only his heading is kept, and his look has no roll.
	if (!GetAttachParentActor())
	{
		const FRotator R = GetActorRotation();
		if (!FMath::IsNearlyZero(R.Pitch, 0.01f) || !FMath::IsNearlyZero(R.Roll, 0.01f))
			if (HasAuthority() || IsLocallyControlled()) SetActorRotation(FRotator(0.f, R.Yaw, 0.f));
		if (AController* C = IsLocallyControlled() ? GetController() : nullptr)
		{
			const FRotator Look = C->GetControlRotation();
			if (!FMath::IsNearlyZero(Look.Roll, 0.01f)) C->SetControlRotation(FRotator(Look.Pitch, Look.Yaw, 0.f));
		}
	}
	// [M3] Thrown off a motorbike: once the body has come to rest (or after a while), the capsule stood up where it lies,
	// by host and owner both (each runs the same ragdoll from the same start), so he walks on from there.
	if (HasAuthority() || IsLocallyControlled())
		if (UDIAvatarComponent* A = UDIAvatarComponent::Of(this); A && A->ReadyToStand() && !GetAttachParentActor())
		{
			const FVector Mid = A->ThrownAt();
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIThrownStand), false, this);
			FHitResult H;
			const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const FVector G = GetWorld()->LineTraceSingleByChannel(H, Mid + FVector(0, 0, 80), Mid - FVector(0, 0, 400), ECC_Visibility, Q) && !H.bStartPenetrating ? H.ImpactPoint : Mid;
			if (FVector::Dist2D(GetActorLocation(), Mid) >= 100.0)
				SetActorLocation(G + FVector(0, 0, Half + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
	// Lying: any truck that came since is ignored too (host and owner move him; both must agree).
	if (bLying && (HasAuthority() || IsLocallyControlled()) && GetWorld()->GetTimeSeconds() - TrucksCheckedAt > 1.f) IgnoreTrucks(true);
	if (IsLocallyControlled())
	{
		if (RideTruck)
		{
			RidePrompt();
			if (const APlayerController* RPC = Cast<APlayerController>(GetController()))
				if (FDIKeys::Just(RPC, EDIKey::ChangeSeat)) ServerChangeSeat();
		}
		PadButtons();
		Lean(DeltaSeconds);
		LiePrompt();
		return;
	}
	// The head nods with where they look (the pitch every pawn sends), the name turns to our camera.
	const FRotator Aim = GetBaseAimRotation();
	if (Head->IsVisible()) Head->SetWorldRotation(FRotator(Aim.Pitch, Aim.Yaw, 0.f));
	if (const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		if (PC->PlayerCameraManager)
		{
			const FVector ToCam = PC->PlayerCameraManager->GetCameraLocation() - NameTag->GetComponentLocation();
			NameTag->SetWorldRotation(FRotator(0.f, ToCam.Rotation().Yaw, 0.f));
		}
}

void ADICharacter::Lean(float DeltaSeconds)
{
	// Where the eyes stand (the constructor's place), and how far along the look they lean.
	static const FVector EyesRest(8.f, 0.f, 66.f);
	using DeadIronSim::FLean;
	UCapsuleComponent* Cap = GetCapsuleComponent();
	FVector Want = FVector::ZeroVector;
	if (bLying && Cap && Eyes)
	{
		// Lying: the eyes down by the floor (or the creeper's pad), over where the capsule's ball is, lower
		// as his head tips back to look along the floor.
		const float Half = Cap->GetUnscaledCapsuleHalfHeight();
		LeanNow = FVector::ZeroVector;
		const double Pitch = FRotator::NormalizeAxis(GetControlRotation().Pitch);
		Eyes->SetRelativeLocation(FVector(0.f, 0.f, float(DeadIronLie::EyeHeight(Creeper != nullptr, Pitch)) - Half));
		return;
	}
	if (Cap && Eyes && !GetAttachParentActor())
	{
		const FRotator Look = GetControlRotation();
		const double A = FLean::Amount(-FRotator::NormalizeAxis(Look.Pitch));
		if (A > 0.0)
		{
			const FTransform Frame = Cap->GetComponentTransform();
			const FVector From = Frame.TransformPosition(EyesRest);
			const FVector Dir = Look.Vector();
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DILean), false, this);
			TArray<AActor*> Held;   // (what is in the hands goes with the head)
			GetAttachedActors(Held);
			Q.AddIgnoredActors(Held);
			// Only into a truck (her parts are what a person bumps into, Vehicle/DITruckReach): nowhere else.
			FHitResult Into;
			if (GetWorld()->LineTraceSingleByChannel(Into, From, From + Dir * (FLean::LookFor * 100.0), ECC_Pawn, Q) && Cast<ADITruck>(Into.GetActor()))
			{
				// Along the look, so what is looked at stays under the dot; as far as the head goes clear.
				FVector To = From + Dir * (FLean::Reach * A * 100.0);
				FHitResult Hit;
				if (GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(float(FLean::HeadRadius * 100.0)), Q))
					To = Hit.bStartPenetrating ? From : Hit.Location;
				Want = Frame.InverseTransformVectorNoScale(To - From);
			}
		}
	}
	// (Eased, so the head bends rather than jumps; quicker back.)
	LeanNow = FMath::VInterpTo(LeanNow, Want, DeltaSeconds, Want.SizeSquared() < LeanNow.SizeSquared() ? 20.f : 6.f);
	// The eyes walking (Docs/Camera.md): the bob, a landing's dip and a crouch eased in, on his feet only.
	FVector Walk = FVector::ZeroVector;
	if (!GetAttachParentActor())
	{
		const UCharacterMovementComponent* Move = GetCharacterMovement();
		const bool bGround = Move && Move->IsMovingOnGround();
		if (Move && Move->IsFalling()) FallSpeed = FMath::Max(0.f, float(-Move->Velocity.Z) / 100.f);
		Bob.Step(GetVelocity().Size2D() / 100.0, bGround, DeltaSeconds);
		const DeadIronCamera::V3 B = Bob.Offset();
		Walk = FVector(B.x, B.y, B.z) * (100.0 * FDISettings::Get().HeadMotion);
	}
	if (Eyes) Eyes->SetRelativeLocation(EyesRest + LeanNow + Walk);
}

void ADICharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (IsLocallyControlled()) Bob.Land(FallSpeed);
	FallSpeed = 0.f;
}

void ADICharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	// The capsule shrank and the eyes dropped with it at once: start them where they were and ease down.
	if (IsLocallyControlled()) Bob.Crouched(-ScaledHalfHeightAdjust / 100.0);
}

void ADICharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (IsLocallyControlled()) Bob.Crouched(ScaledHalfHeightAdjust / 100.0);
}

float ADICharacter::CameraRoll() const
{
	return bLying || GetAttachParentActor() ? 0.f : float(Bob.RollDeg()) * FDISettings::Get().HeadMotion;
}

float ADICharacter::CameraFovAdd() const
{
	return bLying || GetAttachParentActor() ? 0.f : float(Bob.FovAdd()) * FDISettings::Get().HeadMotion;
}

bool ADICharacter::RoomAt(const FVector& At) const
{
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	if (!Cap) return false;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIClimbRoom), false, this);
	return !GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius() - 1.f, Cap->GetScaledCapsuleHalfHeight() - 1.f), Q);
}

bool ADICharacter::FindClimb(FVector& OutTo) const
{
	using DeadIronSim::V3;
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	if (!Cap || !Controller || GetAttachParentActor() || bLying) return false;
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move && !Move->IsMovingOnGround()) return false;
	const float Half = Cap->GetScaledCapsuleHalfHeight();
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, Half);
	const FVector Fwd = FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f).Vector();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIClimb), false, this);
	TArray<AActor*> Held;
	GetAttachedActors(Held);
	Q.AddIgnoredActors(Held);
	// The climb is Sim/Vehicle/BodyReach's FindClimbPath (the rule the tests drive on her part boxes), in
	// a frame with y up in metres: (X, Z, Y) / 100. A truck's part boxes are what a person climbs
	// (Vehicle/DITruckReach): her wing, her bumper, a tyre, her bonnet.
	auto ToSim = [](const FVector& P) { return V3(P.X / 100.0, P.Z / 100.0, P.Y / 100.0); };
	auto ToUE = [](const V3& P) { return FVector(float(P.x * 100.0), float(P.z * 100.0), float(P.y * 100.0)); };
	const DeadIronSim::ClimbRay Ray = [&](const V3& A, const V3& B, DeadIronSim::ClimbHit& Out) {
		FHitResult H;
		if (!GetWorld()->LineTraceSingleByChannel(H, ToUE(A), ToUE(B), ECC_Pawn, Q)) return false;
		Out.At = ToSim(H.ImpactPoint);
		Out.Normal = V3(H.ImpactNormal.X, H.ImpactNormal.Z, H.ImpactNormal.Y);
		Out.bTruck = Cast<ADITruck>(H.GetActor()) != nullptr;
		Out.bStartInside = H.bStartPenetrating;
		Out.bFloor = H.GetComponent() && H.GetComponent()->ComponentHasTag(UDITruckReach::FloorTag);
		return true;
	};
	const DeadIronSim::ClimbRoom Room = [&](const V3& On) { return RoomAt(ToUE(On) + FVector(0.f, 0.f, Half + 2.f)); };
	DeadIronSim::ClimbPath Path;
	if (!DeadIronSim::FindClimbPath(ToSim(Feet), V3(Fwd.X, 0.0, Fwd.Y).Normalized(), Cap->GetScaledCapsuleRadius() / 100.0, Ray, Room, Path)) return false;
	OutTo = ToUE(Path.Feet) + FVector(0.f, 0.f, Half + 2.f);
	return true;
}

void ADICharacter::Jump()
{
	// Lying, Jump only gets you up (no hop, no climb: Dead Iron's).
	if (bLying)
	{
		if (IsLocallyControlled()) ToggleLie(false);
		return;
	}
	FVector To;
	if (IsLocallyControlled() && FindClimb(To))
	{
		// Up her side: there at once on this machine, and the host moves them too.
		SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
		if (UCharacterMovementComponent* Move = GetCharacterMovement()) Move->SetMovementMode(MOVE_Falling);
		if (!HasAuthority()) ServerClimb(To);
		return;
	}
	Super::Jump();
}

void ADICharacter::ServerClimb_Implementation(FVector_NetQuantize To)
{
	// (Near where they are, and room for them there.)
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	const float Half = Cap ? Cap->GetScaledCapsuleHalfHeight() : 90.f;
	const FVector From = GetActorLocation();
	if (FVector::Dist2D(From, To) > 300.f || To.Z - From.Z > float(DeadIronSim::FClimb::MostScramble * 100.0) + 10.f || To.Z < From.Z - Half || !RoomAt(To)) return;
	SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Move = GetCharacterMovement()) Move->SetMovementMode(MOVE_Falling);
}

void ADICharacter::ShowBody()
{
	// Sat in a truck (Vehicle/DITruck Board attaches him to her): his body is in her seat, so neither the
	// stand-in nor his name stays at her door.
	const bool bSeated = GetAttachParentActor() != nullptr;
	const bool bStandIn = !bSeated && !(Avatar && Avatar->IsReady());
	if (Body->IsVisible() != bStandIn) Body->SetVisibility(bStandIn);
	if (Head->IsVisible() != bStandIn) Head->SetVisibility(bStandIn);
	// (A hidden shadow is cast even while the shape isn't drawn at all: 0.7.1's stand-in, never shown beside
	// the avatar, still threw a man's shadow at the truck's door while he sat in her. Only the stand-in shown
	// casts one.)
	if (Body->CastShadow != bStandIn) Body->SetCastShadow(bStandIn);
	if (Head->CastShadow != bStandIn) Head->SetCastShadow(bStandIn);
	if (NameTag->IsVisible() == bSeated) NameTag->SetVisibility(!bSeated);
	if (UDIKitComponent* Kit = UDIKitComponent::Of(this)) Kit->HideInHand(bSeated);
}

void ADICharacter::MakeInput()
{
	if (Mapping) return;
	Mapping = NewObject<UInputMappingContext>(this, TEXT("DIOnFoot"));
	MoveAction = NewObject<UInputAction>(this, TEXT("DIMove"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;
	LookAction = NewObject<UInputAction>(this, TEXT("DILook"));
	LookAction->ValueType = EInputActionValueType::Axis2D;
	PadMoveAction = NewObject<UInputAction>(this, TEXT("DIPadMove"));
	PadMoveAction->ValueType = EInputActionValueType::Axis2D;
	PadLookAction = NewObject<UInputAction>(this, TEXT("DIPadLook"));
	PadLookAction->ValueType = EInputActionValueType::Axis2D;
	JumpAction = NewObject<UInputAction>(this, TEXT("DIJump"));
	JumpAction->ValueType = EInputActionValueType::Boolean;
	RunAction = NewObject<UInputAction>(this, TEXT("DIRun"));
	RunAction->ValueType = EInputActionValueType::Boolean;
	CrouchAction = NewObject<UInputAction>(this, TEXT("DICrouch"));
	CrouchAction->ValueType = EInputActionValueType::Boolean;
	BoardAction = NewObject<UInputAction>(this, TEXT("DIBoard"));
	BoardAction->ValueType = EInputActionValueType::Boolean;
	LieAction = NewObject<UInputAction>(this, TEXT("DILie"));
	LieAction->ValueType = EInputActionValueType::Boolean;

	MapKeys();
	// Settings > Controller (key bindings, look speeds): mapped again at once.
	FDIKeys::OnChanged().AddWeakLambda(this, [this]() {
		MapKeys();
		const APlayerController* PC = Cast<APlayerController>(GetController());
		const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
		if (UEnhancedInputLocalPlayerSubsystem* Input = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr)
			Input->RequestRebuildControlMappings();
	});
}

void ADICharacter::MapKeys()
{
	if (!Mapping) return;
	Mapping->UnmapAll();
	// The keys from Settings > Controller > Key bindings (Game/DIKeys.h). WASD into one 2D value: W is
	// +Y, D is +X (back and left negated, forward and back swizzled onto Y).
	auto Swizzle = [this]() {
		UInputModifierSwizzleAxis* M = NewObject<UInputModifierSwizzleAxis>(this);
		M->Order = EInputAxisSwizzle::YXZ;
		return M;
	};
	auto Negate = [this]() { return NewObject<UInputModifierNegate>(this); };
	FDIKeys::MapInto(Mapping, MoveAction, EDIKey::WalkForward, [&](FEnhancedActionKeyMapping& M) { M.Modifiers.Add(Swizzle()); });
	FDIKeys::MapInto(Mapping, MoveAction, EDIKey::WalkBack, [&](FEnhancedActionKeyMapping& M) {
		M.Modifiers.Add(Swizzle());
		M.Modifiers.Add(Negate());
	});
	FDIKeys::MapInto(Mapping, MoveAction, EDIKey::WalkRight);
	FDIKeys::MapInto(Mapping, MoveAction, EDIKey::WalkLeft, [&](FEnhancedActionKeyMapping& M) { M.Modifiers.Add(Negate()); });
	// The controller's sticks: raw here, shaped as Dead Iron's in PadMove / PadLook (Pad/DIPad.h).
	Mapping->MapKey(PadMoveAction, EKeys::Gamepad_Left2D);
	Mapping->MapKey(PadLookAction, EKeys::Gamepad_Right2D);
	// Mouse: up is +Y, which looks up (pitch input is negated in Look). Settings' look speeds and invert.
	const FDISettings& S = FDISettings::Get();
	auto Scale = [this](const FVector& V) {
		UInputModifierScalar* M = NewObject<UInputModifierScalar>(this);
		M->Scalar = V;
		return M;
	};
	Mapping->MapKey(LookAction, EKeys::Mouse2D).Modifiers.Add(Scale(S.LookScale(false)));
	FDIKeys::MapInto(Mapping, JumpAction, EDIKey::Jump);
	FDIKeys::MapInto(Mapping, RunAction, EDIKey::Run);
	FDIKeys::MapInto(Mapping, CrouchAction, EDIKey::Crouch);
	FDIKeys::MapInto(Mapping, BoardAction, EDIKey::Board);
	FDIKeys::MapInto(Mapping, LieAction, EDIKey::Lie);
}

void ADICharacter::AddMapping()
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Input = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Input) return;
	MakeInput();
	if (!Input->HasMappingContext(Mapping)) Input->AddMappingContext(Mapping, 0);
}

void ADICharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	AddMapping();
}

void ADICharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	MakeInput();
	UEnhancedInputComponent* In = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!In) return;
	In->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ADICharacter::Move);
	In->BindAction(LookAction, ETriggerEvent::Triggered, this, &ADICharacter::Look);
	In->BindAction(PadMoveAction, ETriggerEvent::Triggered, this, &ADICharacter::PadMove);
	In->BindAction(PadMoveAction, ETriggerEvent::Completed, this, &ADICharacter::PadMoveOff);
	In->BindAction(PadLookAction, ETriggerEvent::Triggered, this, &ADICharacter::PadLook);
	In->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
	In->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	In->BindAction(RunAction, ETriggerEvent::Started, this, &ADICharacter::RunOn);
	In->BindAction(RunAction, ETriggerEvent::Completed, this, &ADICharacter::RunOff);
	In->BindAction(CrouchAction, ETriggerEvent::Started, this, &ADICharacter::ToggleCrouch);
	In->BindAction(BoardAction, ETriggerEvent::Started, this, &ADICharacter::Board);
	In->BindAction(LieAction, ETriggerEvent::Started, this, &ADICharacter::LieOnPadOrKey);
	AddMapping();
}

bool ADICharacter::IsThrown() const
{
	const UDIAvatarComponent* A = UDIAvatarComponent::Of(this);
	return A && A->IsThrown();
}

void ADICharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	const UDIAvatarComponent* A = UDIAvatarComponent::Of(this);
	if (!A || !A->IsThrown()) return;
	// 3.5 m back along his look from his middle and a little up, kept out of walls and the ground.
	const FVector Mid = A->ThrownAt() + FVector(0, 0, 30);
	const FVector Want = Mid - GetControlRotation().Vector() * 350.0 + FVector(0, 0, 90);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIThrownView), false, this);
	FHitResult H;
	const FVector Cam = GetWorld()->SweepSingleByChannel(H, Mid, Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(15.f), Q) ? H.Location : Want;
	OutResult.Location = Cam;
	OutResult.Rotation = (Mid - Cam).Rotation();
}

void ADICharacter::Move(const FInputActionValue& Value)
{
	const FVector2D V = Value.Get<FVector2D>();
	if (!Controller || IsThrown()) return;
	const FRotator Yaw(0.f, Controller->GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), V.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), V.X);
}

void ADICharacter::Look(const FInputActionValue& Value)
{
	const FVector2D V = Value.Get<FVector2D>();
	// A menu or panel up has the mouse: the view stays put behind it.
	if (const ADIPlayerController* PC = Cast<ADIPlayerController>(Controller); PC && PC->IsMenuUp()) return;
	if (bLookHeld)
	{
		LookHeld += V;
		return;
	}
	AddControllerYawInput(V.X);
	AddControllerPitchInput(-V.Y);
}

void ADICharacter::PadButtons()
{
	// The controller's buttons, as rebound in Settings > Controller > Key bindings (Dead Iron's layout by
	// default: X jumps, the right stick's click crouches, Y gets in). Read here, not as Enhanced Input
	// mappings, so Dead Iron's LB rules hold (a combo is never its plain button too).
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	if (FDIKeys::PadJust(PC, EDIKey::Jump)) Jump();
	else if (bPressedJump && !FDIKeys::PadDown(PC, EDIKey::Jump) && !FDIKeys::Down(PC, EDIKey::Jump)) StopJumping();
	if (FDIKeys::PadJust(PC, EDIKey::Crouch)) ToggleCrouch(FInputActionValue());
	if (FDIKeys::PadJust(PC, EDIKey::Lie)) ToggleLie(false);
	if (FDIKeys::PadJust(PC, EDIKey::Board)) ServerBoard();
}

void ADICharacter::PadMove(const FInputActionValue& Value)
{
	const FVector2D Raw = Value.Get<FVector2D>();
	const FVector2D V = FDIPad::Walk(Raw);
	if (Controller && !V.IsZero() && !IsThrown())
	{
		const FRotator Yaw(0.f, Controller->GetControlRotation().Yaw, 0.f);
		AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), V.Y);
		AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), V.X);
	}
	// Dead Iron: the left stick pushed right over runs (its click is kept for the tag).
	const bool bRun = FDIPad::Runs(Raw);
	if (bRun != bPadRunning)
	{
		bPadRunning = bRun;
		SetRunning(bRun);
	}
}

void ADICharacter::PadMoveOff(const FInputActionValue&)
{
	if (!bPadRunning) return;
	bPadRunning = false;
	SetRunning(false);
}

void ADICharacter::PadLook(const FInputActionValue& Value)
{
	FDIPad::Look(this, Value.Get<FVector2D>());
}

void ADICharacter::SetRunning(bool bOn)
{
	if (bRunning == bOn) return;
	bRunning = bOn;
	ApplyRunning();
	if (!HasAuthority()) ServerSetRunning(bOn);
}

void ADICharacter::RunOn(const FInputActionValue&)
{
	SetRunning(true);
}

void ADICharacter::RunOff(const FInputActionValue&)
{
	// (Still running while the stick is right over.)
	SetRunning(bPadRunning);
}

void ADICharacter::ServerSetRunning_Implementation(bool bOn)
{
	bRunning = bOn;
	ApplyRunning();
}

void ADICharacter::OnRep_Running()
{
	ApplyRunning();
}

void ADICharacter::ApplyRunning()
{
	GetCharacterMovement()->MaxWalkSpeed = (bRunning ? RunSpeed : WalkSpeed) * WaterPace * PushPace;
}

void ADICharacter::SetPushPace(float Pace)
{
	PushPace = FMath::Clamp(Pace, 0.05f, 1.f);
	ApplyRunning();
}

void ADICharacter::SetWaterPace(float Pace)
{
	WaterPace = FMath::Clamp(Pace, 0.05f, 1.f);
	ApplyRunning();
}

void ADICharacter::ToggleCrouch(const FInputActionValue&)
{
	// Lying, Crouch gets you up to a crouch (Dead Iron's).
	if (bLying)
	{
		ToggleLie(true);
		return;
	}
	if (bIsCrouched) UnCrouch();
	else Crouch();
}

void ADICharacter::Board(const FInputActionValue&)
{
	ServerBoard();
}

void ADICharacter::ServerBoard_Implementation()
{
	if (bLying) return;   // (get up first)
	// Riding: the same key gets out.
	if (RideTruck)
	{
		RideTruck->HostUnride(this);
		return;
	}
	// [M3] Just thrown off a motorbike: straight back on it, wherever it lies (Bike/DIBike RespawnOn).
	if (UDIBikeSubsystem* Bikes = UDIBikeSubsystem::Get(this))
		for (ADIBike* Bike : Bikes->All())
			if (IsValid(Bike) && Bike->CanRespawn(this))
			{
				Bike->RespawnOn(this);
				return;
			}
	// The truck whose driver's or passenger's door is nearest, if you stand by one: the seat by that door,
	// else the other (the driver's taken: a passenger seat; the passenger seats taken: the driver's).
	ADITruck* Best = nullptr;
	bool bPassengerSide = false;
	double BestDist = TNumericLimits<double>::Max();
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
	{
		const bool bDriver = It->NearDoor(GetActorLocation());
		const bool bPassenger = !bDriver && It->NearPassengerDoor(GetActorLocation());
		if (!bDriver && !bPassenger) continue;
		const double D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
		if (D < BestDist)
		{
			Best = *It;
			BestDist = D;
			bPassengerSide = bPassenger;
		}
	}
	// A back door (the Wayfarer's; the person, 15 Dec 2026: "The rear passenger doors should work and I should be
	// able to sit in the back seats"): the back seat on that side, else any passenger seat, else the driver's;
	// when it is nearer than the front door found above.
	ADITruck* Rear = nullptr;
	int32 RearSeat = -1;
	double RearDist = TNumericLimits<double>::Max();
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
	{
		double D = 0.0;
		const int32 I = It->NearRearDoor(GetActorLocation(), D);
		if (I >= 0 && D < RearDist)
		{
			Rear = *It;
			RearSeat = I;
			RearDist = D;
		}
	}
	// A motorbike's seat within reach (Docs/Bikes.md), nearer than the truck door found: on it, or a fallen one picked up.
	if (UDIBikeSubsystem* Bikes = UDIBikeSubsystem::Get(this))
		if (ADIBike* Bike = Bikes->InReach(GetActorLocation()))
		{
			const double BikeD = FVector::Dist2D(Bike->GetActorLocation(), GetActorLocation());
			const double DoorD = Best ? FVector::Dist2D(bPassengerSide ? Best->PassengerDoorPoint() : Best->DoorPoint(), GetActorLocation()) : 1e18;
			if (BikeD < DoorD)
			{
				if (Bike->IsDown()) Bike->StandUp();
				else if (const FString Why = ADIBike::TooLaden(this); !Why.IsEmpty())
				{
					if (UDIBikeHands* BH = UDIBikeHands::Of(this)) BH->Tell(Why);
				}
				else Bike->Board(this);
				return;
			}
		}
	if (Rear)
	{
		const FVector Front = Best ? (bPassengerSide ? Best->PassengerDoorPoint() : Best->DoorPoint()) : FVector::ZeroVector;
		if (!Best || RearDist < FVector::Dist2D(Front, GetActorLocation()))
		{
			if (!Rear->HostRide(this, RearSeat) && !Rear->HostRide(this)) Rear->Board(this);
			return;
		}
	}
	if (!Best) return;
	if (bPassengerSide) { if (!Best->HostRide(this)) Best->Board(this); }
	else if (!Best->Board(this)) Best->HostRide(this);
}

// ---- Riding as a passenger (Docs/Passengers.md) ----

void ADICharacter::HostSitIn(ADITruck* T, int32 Seat)
{
	if (!HasAuthority() || !T) return;
	RideTruck = T;
	RideSeat = Seat;
	ApplyRide();
}

void ADICharacter::HostStandUpFrom(ADITruck* T, bool bOut, const FVector& At)
{
	if (!HasAuthority() || RideTruck != T) return;
	RideTruck = nullptr;
	RideSeat = -1;
	ApplyRide();
	if (bOut)
	{
		SetActorLocationAndRotation(At, FRotator(0.f, GetActorRotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = GetController())
		{
			const FRotator Look = C->GetControlRotation();
			C->SetControlRotation(FRotator(FMath::ClampAngle(Look.Pitch, -60.f, 60.f), Look.Yaw, 0.f));
		}
	}
}

void ADICharacter::OnRep_Ride()
{
	ApplyRide();
}

void ADICharacter::ApplyRide()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (RideTruck && RideSeat >= 0)
	{
		bRideApplied = true;
		// Still: his walking off (and its moves never sent: the host's seat is where he is), and through her.
		if (Move)
		{
			Move->StopMovementImmediately();
			Move->DisableMovement();
			Move->SetComponentTickEnabled(false);
		}
		SetActorEnableCollision(false);
		// His eye at the seat's (the camera is BaseEyeHeight over his middle), facing her nose. (The host's
		// attachment comes to the others too; each machine stands him there itself as well.)
		const FVector Eye = RideTruck->RiderEyeWorld(RideSeat);
		const FVector Nose = RideTruck->GetActorRotation().RotateVector(FVector(0.f, -1.f, 0.f));
		if (GetAttachParentActor()) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		SetActorLocationAndRotation(Eye - FVector(0.f, 0.f, BaseEyeHeight), FRotator(0.f, Nose.Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		AttachToActor(RideTruck, FAttachmentTransformRules::KeepWorldTransform);
		if (IsLocallyControlled())
			if (AController* C = GetController()) C->SetControlRotation(FRotator(-5.f, Nose.Rotation().Yaw, 0.f));
		return;
	}
	if (!bRideApplied) return;
	bRideApplied = false;
	// Out of a passenger seat: the host lets go of her (the others follow its attachment; it may be going
	// straight into her driving seat, Board attaching him again).
	if (HasAuthority() && Cast<ADITruck>(GetAttachParentActor())) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorEnableCollision(true);
	if (Move)
	{
		Move->SetComponentTickEnabled(true);
		Move->SetMovementMode(MOVE_Walking);
	}
}

void ADICharacter::ServerChangeSeat_Implementation()
{
	ADITruck* T = RideTruck;
	if (!T) return;
	// Her driving seat when it's free, else her next free passenger seat round from his.
	if (!T->GetController())
	{
		T->HostUnride(this, false);
		if (!T->Board(this)) T->HostRide(this);
		return;
	}
	const int32 N = T->RiderSeats();
	for (int32 K = 1; K < N; ++K)
	{
		const int32 Next = (RideSeat + K) % N;
		if (T->RiderIn(Next)) continue;
		T->HostUnride(this, false);
		T->HostRide(this, Next);
		return;
	}
}

void ADICharacter::RidePrompt()
{
	if (!RideTruck) return;
	if (UDIKitComponent* Kit = UDIKitComponent::Of(this))
		Kit->Say(FDIPrompts::Resolve(FString::Printf(TEXT("A passenger in the %s.   {Board}: get out   {ChangeSeat}: change seat"), *RideTruck->KindTitle())), 0.2f);
}

// ---- Lying on your back (Docs/Lie.md) ----

void ADICharacter::LieOnPadOrKey(const FInputActionValue&)
{
	ToggleLie(false);
}

bool ADICharacter::RoomToStand() const
{
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	if (!Cap) return false;
	// A standing capsule with its feet where his are now (trucks count: that is the point).
	const float Stand = GetClass()->GetDefaultObject<ADICharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, Cap->GetScaledCapsuleHalfHeight());
	const FVector At = Feet + FVector(0.f, 0.f, Stand + 1.f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DILieRoom), false, this);
	TArray<AActor*> Held;
	GetAttachedActors(Held);
	Q.AddIgnoredActors(Held);
	if (Creeper) Q.AddIgnoredActor(Creeper);
	return !GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius() - 2.f, Stand - 2.f), Q);
}

bool ADICharacter::ToggleLie(bool bToCrouch)
{
	if (GetAttachParentActor()) return false;   // (in a seat)
	UDIKitComponent* Kit = UDIKitComponent::Of(this);
	AActor* Want = nullptr;
	const bool bRoom = !bLying || RoomToStand();
	if (!bLying)
	{
		FVector Eye;
		FRotator Look;
		GetActorEyesViewPoint(Eye, Look);
		if (const APlayerController* PC = Cast<APlayerController>(GetController())) PC->GetPlayerViewPoint(Eye, Look);
		Want = FDICreeper::FindFor(this, Eye, Look.Vector());
	}
	using DeadIronLie::EAct;
	const EAct Act = DeadIronLie::OnKeys(bLying, !bToCrouch, false, bToCrouch, bRoom, Want != nullptr);
	switch (Act)
	{
	case EAct::NoRoom:
		if (Kit) Kit->Say(TEXT("No room to get up under her: slide out first."));
		return false;
	case EAct::LieDown:
	case EAct::LieOnCreeper:
		// (Equipment in your arms goes down first: Gear/DICarryHands.)
		if (const UDIGearSubsystem* G = UDIGearSubsystem::Get(this))
			if (AActor* Held = G->HeldBy(this))
			{
				if (Kit) Kit->Say(FString::Printf(TEXT("Put the %s down first"), *G->Label(Held)));
				return false;
			}
		if (HasAuthority()) HostLie(true, Want);
		else
		{
			ServerLie(true, Want, false);
			// (Down at once on this machine, so the movement's prediction agrees with the host's; onto the
			// creeper when the host has put him on it.)
			bLying = true;
			ApplyLying();
		}
		return true;
	case EAct::GetUp:
	case EAct::GetUpCrouched:
		if (HasAuthority()) HostLie(false, nullptr, Act == EAct::GetUpCrouched);
		else
		{
			// (Up when the host says so: it may find a truck over him after all.)
			bUpToCrouch = Act == EAct::GetUpCrouched;
			ServerLie(false, nullptr, bUpToCrouch);
		}
		return true;
	default:
		return false;
	}
}

void ADICharacter::ServerLie_Implementation(bool bOn, AActor* OnCreeper, bool bToCrouch)
{
	HostLie(bOn, OnCreeper, bToCrouch);
}

void ADICharacter::HostLie(bool bOn, AActor* OnCreeper, bool bToCrouch)
{
	if (!HasAuthority() || GetAttachParentActor()) return;
	if (bOn == bLying && OnCreeper == Creeper) return;
	if (!bOn)
	{
		if (!RoomToStand())
		{
			// (Under a truck after all: lying still. The owner's machine gets it back.)
			ForceNetUpdate();
			return;
		}
		if (Creeper) FDICreeper::HostGetOff(this, Creeper);
		bLying = false;
		Creeper = nullptr;
		ApplyLying(bToCrouch);
		ForceNetUpdate();
		return;
	}
	if (bLying) return;   // (get up first to change where you lie)
	FString Why;
	if (OnCreeper && !FDICreeper::HostLieOn(this, OnCreeper, Why))
	{
		if (UDIKitComponent* Kit = UDIKitComponent::Of(this)) Kit->ClientSay(Why);
		OnCreeper = nullptr;
	}
	bLying = true;
	Creeper = OnCreeper;
	ApplyLying();
	ForceNetUpdate();
}

void ADICharacter::OnRep_Lying()
{
	ApplyLying(!bLying && IsLocallyControlled() && bUpToCrouch);
	bUpToCrouch = false;
}

void ADICharacter::OnRep_IsCrouched()
{
	// (A lying crouch is a smaller capsule: set before the crouch is applied, whichever came first.)
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
		Move->SetCrouchedHalfHeight(bLying ? float(DeadIronLie::CapsuleHalf) : NormalCrouchHalf);
	Super::OnRep_IsCrouched();
}

void ADICharacter::ApplyLying(bool bToCrouch)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	UCapsuleComponent* Cap = GetCapsuleComponent();
	if (!Move || !Cap) return;
	const float LieHalf = float(DeadIronLie::CapsuleHalf);
	const bool bMoves = HasAuthority() || IsLocallyControlled();
	if (bLying)
	{
		Move->MaxWalkSpeedCrouched = float(DeadIronLie::Pace(Creeper != nullptr));
		IgnoreTrucks(true);
		if (FMath::IsNearlyEqual(Cap->GetUnscaledCapsuleHalfHeight(), LieHalf)) return;
		// From standing or a crouch straight down to lying: any crouch undone at once, then crouched again
		// with the lying capsule (the movement's own crouch, so its prediction carries it).
		if (bIsCrouched) Move->UnCrouch(!bMoves);
		Move->SetCrouchedHalfHeight(LieHalf);
		if (bMoves) Crouch();
		else Move->Crouch(true);
		return;
	}
	Move->MaxWalkSpeedCrouched = 200.f;
	IgnoreTrucks(false);
	if (!FMath::IsNearlyEqual(Cap->GetUnscaledCapsuleHalfHeight(), LieHalf) && !FMath::IsNearlyEqual(Move->GetCrouchedHalfHeight(), LieHalf)) return;
	// Up: to standing, or to an ordinary crouch. (Elsewhere the crouch replicated says which.)
	const bool bRepCrouched = bIsCrouched;
	Move->UnCrouch(!bMoves);
	Move->SetCrouchedHalfHeight(NormalCrouchHalf);
	if (!bMoves)
	{
		if (bRepCrouched && !FMath::IsNearlyEqual(Cap->GetUnscaledCapsuleHalfHeight(), LieHalf)) Move->Crouch(true);
		return;
	}
	if (bToCrouch) Crouch();
	else UnCrouch();
}

void ADICharacter::IgnoreTrucks(bool bIgnore)
{
	UCapsuleComponent* Cap = GetCapsuleComponent();
	if (!Cap || !GetWorld()) return;
	if (!bIgnore)
	{
		for (const TWeakObjectPtr<AActor>& T : TrucksIgnored)
			if (T.IsValid()) Cap->IgnoreActorWhenMoving(T.Get(), false);
		TrucksIgnored.Reset();
		return;
	}
	TrucksCheckedAt = GetWorld()->GetTimeSeconds();
	// Her body is above him lying down: he slides under her (Dead Iron's), wheels and all.
	for (TActorIterator<ADITruck> It(GetWorld()); It; ++It)
	{
		if (TrucksIgnored.Contains(*It)) continue;
		Cap->IgnoreActorWhenMoving(*It, true);
		TrucksIgnored.Add(*It);
	}
}

void ADICharacter::LiePrompt()
{
	if (!bLying) return;
	FDIPrompts::Add(UTF8_TO_TCHAR(DeadIronLie::Prompt(Creeper != nullptr, RoomToStand())));
}
