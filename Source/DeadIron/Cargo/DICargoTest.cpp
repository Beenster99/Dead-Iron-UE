#include "Cargo/DICargoTest.h"

#include "Camera/CameraActor.h"
#include "Cargo/DICargoComponent.h"
#include "Cargo/DIStrapLook.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gear/DILoadSpace.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kit/DIKitComponent.h"
#include "Misc/CommandLine.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Workshop/DILoosePart.h"

namespace DICargoTestDetail
{
const TCHAR* const TestTag = TEXT("cargo");
constexpr double TimeoutS = 180.0;
} // namespace DICargoTestDetail
using namespace DICargoTestDetail;

bool ADICargoTest::IsAsked() { return FParse::Param(FCommandLine::Get(), TEXT("DICargoTest")); }

ADICargoTest::ADICargoTest()
{
	PrimaryActorTick.bCanEverTick = true;
	// (After physics: what Chaos did this frame is seen.)
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ADICargoTest::Next()
{
	Step++;
	StepAge = 0.0;
}

void ADICargoTest::Pass(const FString& S) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s:%s"), TestTag, *S); }

void ADICargoTest::Fail(const FString& S, const FString& Why)
{
	bAll = false;
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED %s:%s: %s"), TestTag, *S, *Why);
	Quit();
}

void ADICargoTest::Quit()
{
	if (bDone) return;
	bDone = true;
	if (bAll) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS %s"), TestTag); }
	UKismetSystemLibrary::QuitGame(this, GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}

void ADICargoTest::LookAtBed()
{
	ADITruck* T = Truck.Get();
	const ADILoosePart* S = Strapped.Get();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!T || !S || !PC) return;
	// From the bed's near rear corner, 1.5 m up, looking along the bed at the strapped door's middle, so both bed
	// sides, the hooks on their rails and the near-side buckle are in view (a camera, not the player: someone stood
	// by the bed would knock the loose doors about). The truck's nose is its -Y, so behind is +Y (right vector).
	const FVector Mid = S->GetComponentsBoundingBox(false).GetCenter();
	const FVector Eye = Mid + T->GetActorRightVector() * 380.0 + T->GetActorForwardVector() * 160.0 + FVector(0, 0, 150.0);
	ACameraActor* Cam = GetWorld()->SpawnActor<ACameraActor>(Eye, (Mid - Eye).Rotation());
	if (Cam) PC->SetViewTarget(Cam);
}

FVector ADICargoTest::OnHer(const AActor* A) const
{
	return Truck.IsValid() && A ? Truck->GetActorTransform().InverseTransformPosition(A->GetComponentsBoundingBox(false).GetCenter()) : FVector::ZeroVector;
}

ADILoosePart* ADICargoTest::Door(const FVector& At, FName Part)
{
	UStaticMeshComponent* M = Truck.IsValid() ? Truck->PartMesh(Part) : nullptr;
	UStaticMesh* Mesh = M ? M->GetStaticMesh().Get() : nullptr;
	if (!Mesh) return nullptr;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// (Its middle at At: a part's mesh is built where it sits on her, so spawned at her own spot it lies in her body,
	// and on a Chaos truck that kicks her about.)
	ADILoosePart* L = GetWorld()->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(At - Mesh->GetBounds().Origin), SP);
	if (!L) return nullptr;
	L->HostInit(TEXT("ranger"), Part, Mesh, 28.f, FDIPartFinish());
	L->HostDrop();
	return L;
}

void ADICargoTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone) return;
	Age += DeltaSeconds;
	StepAge += DeltaSeconds;
	if (Age > TimeoutS) return Fail(TEXT("time"), FString::Printf(TEXT("still on step %d after %.0f s"), Step, TimeoutS));
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	ADITruck* T = Truck.Get();
	UDICargoComponent* C = UDICargoComponent::Of(T);
	switch (Step)
	{
	case 0:   // stand: a Ranger in front of the player
	{
		if (!Me || !Trucks || Me->IsA<ADITruck>() || StepAge < 3.0) return;
		const FVector Fwd = Me->GetActorForwardVector().GetSafeNormal2D();
		Truck = Trucks->Spawn(TEXT("ranger"), Me->GetActorLocation() + Fwd * 900.0 + FVector(0, 0, 60.0), float(Fwd.Rotation().Yaw));
		if (!Truck.IsValid()) return Fail(TEXT("stand"), TEXT("no Ranger could be stood in front of the player"));
		Next();
		return;
	}
	case 1:
	{
		if (StepAge < 2.0) return;
		if (!T || !T->UsesPhysicsBody()) return Fail(TEXT("stand"), TEXT("the Ranger isn't a Chaos body"));
		if (!C) return Fail(TEXT("stand"), TEXT("the Ranger has no load floor"));
		// Settled on her wheels and still for half a second (not a time: at a few frames a second on a busy PC she
		// was still coming down from being placed, and her bed threw a door off: PR 567, 9 Dec).
		if (const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(T->GetRootComponent()))
		{
			const bool bStill = Body->GetPhysicsLinearVelocity().Size() < 5.0 && Body->GetPhysicsAngularVelocityInDegrees().Size() < 1.0;
			StillFor = bStill ? StillFor + DeltaSeconds : 0.0;
			if (StillFor < 0.5)
			{
				if (StepAge > 40.0) return Fail(TEXT("stand"), FString::Printf(TEXT("she never came to rest (%.0f cm/s)"), Body->GetPhysicsLinearVelocity().Size()));
				return;
			}
		}
		Pass(TEXT("stand"));
		Next();
		return;
	}
	case 2:   // load: two doors in her bed, loose
	{
		// (Made well clear of her, then put in her bed.)
		const FVector Beside = T->GetActorLocation() + T->GetActorForwardVector() * 600.0 + FVector(0, 0, 150.0);
		Loose = Door(Beside + FVector(0, 0, 0), TEXT("doorL"));
		Strapped = Door(Beside + FVector(0, 0, 80.0), TEXT("doorR"));
		if (!Loose.IsValid() || !Strapped.IsValid()) return Fail(TEXT("load"), TEXT("the Ranger's doors have no meshes to make loose parts of"));
		// (The first at the back of her bed, the second at the front, each asked for from behind her.)
		const FVector Back = T->GetActorTransform().TransformPosition(FVector(0.0, 600.0, 0.0));
		FString Why = C->HostLoad(Loose.Get(), Back);
		if (Why.IsEmpty()) Why = C->HostLoad(Strapped.Get(), T->GetActorLocation());
		if (!Why.IsEmpty()) return Fail(TEXT("load"), Why);
		Next();
		return;
	}
	case 3:
	{
		if (StepAge < 3.0) return;
		for (const ADILoosePart* L : {Loose.Get(), Strapped.Get()})
		{
			if (!L || L->StowedOn() != T || !L->LooseOnLoad()) return Fail(TEXT("load"), TEXT("a door put in her bed isn't loose on her"));
			if (!L->MeshComponent() || !L->MeshComponent()->IsSimulatingPhysics()) return Fail(TEXT("load"), TEXT("a door in her bed isn't a Chaos body"));
			if (!FDILoadSpace::Holds(T, L)) return Fail(TEXT("load"), FString::Printf(TEXT("a door fell off her bed as it settled (%s in her frame)"), *OnHer(L).ToCompactString()));
		}
		if (const DeadIronSim::TruckState* S = T->SimState())
			if (S->Cargo > 0.5) return Fail(TEXT("load"), FString::Printf(TEXT("%.1f kg on her sim's Cargo as well as on her through Chaos"), S->Cargo));
		Pass(TEXT("load"));
		Next();
		return;
	}
	case 4:   // strap: the second door strapped down
	{
		UDIKitComponent* K = UDIKitComponent::Of(Me);
		if (!K) return Fail(TEXT("strap"), TEXT("no kit on the player"));
		K->HostSetTool(UDICargoComponent::StrapKind);
		if (K->InHand() != UDICargoComponent::StrapKind) return Fail(TEXT("strap"), TEXT("the ratchet strap won't come to hand (every player carries one)"));
		Me->SetActorLocation(Strapped->GetActorLocation() + FVector(0, 0, 100.0) - T->GetActorForwardVector() * 50.0, false, nullptr, ETeleportType::TeleportPhysics);
		const FString Why = C->HostStrap(Me, Strapped.Get());
		if (!Why.IsEmpty()) return Fail(TEXT("strap"), Why);
		if (K->InHand() != UDICargoComponent::StrapKind) return Fail(TEXT("strap"), TEXT("strapping used the strap up: straps are endless"));
		if (!C->IsStrapped(Strapped.Get()) || !C->StrapJoint(Strapped.Get())) return Fail(TEXT("strap"), TEXT("no Chaos joint holds the strapped door"));
		// Stood back off her (not on her bed among the loads), and the camera on the strap.
		Me->SetActorLocation(T->GetActorLocation() + T->GetActorForwardVector() * 600.0 + FVector(0, 0, 100.0), false, nullptr, ETeleportType::TeleportPhysics);
		LookAtBed();
		Next();
		return;
	}
	case 5:
	{
		if (StepAge < 2.0) return;
		LooseWas = OnHer(Loose.Get());
		StrappedWas = OnHer(Strapped.Get());
		// Seen: the webbing drawn over it with its ratchet buckle (0.18.0 playtest: strapped, but no strap showed).
		{
			const UDIStrapLook* Look = C->StrapLook(Strapped.Get());
			if (!Look || Look->Drawn() == 0) return Fail(TEXT("strap"), TEXT("the strap holds the door but isn't drawn"));
			if (!Look->HasBuckle()) return Fail(TEXT("strap"), TEXT("the strap is drawn without its ratchet buckle"));
			// Hooked on her floor, not up a side or on her roof (0.19.0: "you strap them to the floor!"): both ends no
			// higher, along her up, than a few cm above the load's own foot.
			const UPrimitiveComponent* SB = Cast<UPrimitiveComponent>(Strapped->GetRootComponent());
			const FVector Up = T->GetActorQuat().GetUpVector();
			const FVector Foot = SB ? SB->Bounds.Origin - Up * SB->Bounds.BoxExtent.Z : Strapped->GetActorLocation();
			for (int32 e = 0; e < 2; e++)
			{
				const double Above = FVector::DotProduct(Look->EndAt(e) - Foot, Up);
				if (Above > 8.0)
					return Fail(TEXT("strap"), FString::Printf(TEXT("the strap's %s end is hooked %.0f cm above the load's foot, not on her floor"), e ? TEXT("far") : TEXT("near"), Above));
			}
		}
		Pass(TEXT("strap"));
		Next();
		return;
	}
	case 6:   // shunt: shoved hard forward for half a second (2 g, as a bump from behind; her nose is her -Y)
	{
		UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(T->GetRootComponent());
		if (!Body) return Fail(TEXT("shunt"), TEXT("no body"));
		if (StepAge < 0.5)
		{
			Body->AddForce(-T->GetActorRightVector() * 2000.0, NAME_None, true);
			return;
		}
		Next();
		return;
	}
	case 7:
	{
		if (StepAge < 4.0) return;
		const ADILoosePart* L = Loose.Get();
		const double LooseMoved = L && L->StowedOn() == T ? FVector::Dist(OnHer(L), LooseWas) : 1e9;
		const double StrapMoved = FVector::Dist(OnHer(Strapped.Get()), StrappedWas);
		const FString Said = FString::Printf(TEXT("the loose door moved %.0f cm on her bed%s, the strapped one %.1f cm"), FMath::Min(LooseMoved, 9999.0),
											 L && L->StowedOn() != T ? TEXT(" and off her") : TEXT(""), StrapMoved);
		if (!C->IsStrapped(Strapped.Get())) return Fail(TEXT("shunt"), TEXT("the strap snapped: ") + Said);
		if (LooseMoved < 15.0) return Fail(TEXT("shunt"), TEXT("the loose door didn't slide: ") + Said);
		if (StrapMoved > 8.0) return Fail(TEXT("shunt"), TEXT("the strapped door didn't stay put: ") + Said);
		Pass(TEXT("shunt (") + Said + TEXT(")"));
		Next();
		return;
	}
	case 8:   // unstrap
	{
		UDIKitComponent* K = UDIKitComponent::Of(Me);
		const FString Why = C->HostUnstrap(Me, Strapped.Get());
		if (!Why.IsEmpty()) return Fail(TEXT("unstrap"), Why);
		if (!K) return Fail(TEXT("unstrap"), TEXT("no kit on the player"));
		Next();
		return;
	}
	case 9:
	{
		if (StepAge < 0.5) return;
		if (C->StrapJoint(Strapped.Get())) return Fail(TEXT("unstrap"), TEXT("the joint is still there"));
		Pass(TEXT("unstrap"));
		Quit();
		return;
	}
	default:
		return;
	}
}

void UDICargoTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!ADICargoTest::IsAsked() || InWorld.GetNetMode() == NM_Client) return;
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	InWorld.SpawnActor<ADICargoTest>(ADICargoTest::StaticClass(), FTransform::Identity, P);
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: cargo on %s"), *InWorld.GetMapName());
}

bool UDICargoTestSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
