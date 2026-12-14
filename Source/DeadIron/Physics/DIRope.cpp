#include "Physics/DIRope.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Physics/DIPhysics.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Sim/Physics/PhysicsData.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckPhysics.h"

namespace DIRopeDetail
{
// What the beads are to everything else: a physics body that ignores people (a line across the yard never
// trips anyone), looks and clicks (the line never hides the hook or a truck behind it) and its own kind (a
// winch reeled in packs its beads closer than they are thick). Destructible is the channel nothing else in the
// game uses (UDIRopeComponent::BeadChannel). The shed's gear ignores it too (Gear/DIGearSubsystem SetSim).
constexpr ECollisionChannel BeadChannel = UDIRopeComponent::BeadChannel;

// The engine's cylinder, for a rope whose model isn't imported yet: 100 cm long along Z, 100 across.
const TCHAR* const Cylinder = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
const TCHAR* const PlainLook = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
} // namespace DIRopeDetail
using namespace DIRopeDetail;

UDIRopeComponent::UDIRopeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the physics step: the beads have moved, so they are drawn where they are, and the ends are sent
	// on to where their fastenings are now for the next step.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	bAutoActivate = true;
}

UDIRopeComponent* UDIRopeComponent::Make(AActor* Owner, FName InKind, float InMaxCm)
{
	if (!Owner) return nullptr;
	UDIRopeComponent* C = NewObject<UDIRopeComponent>(Owner);
	C->Init(InKind, InMaxCm);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	if (USceneComponent* Root = Owner->GetRootComponent()) C->SetupAttachment(Root);
	C->RegisterComponent();
	Owner->AddInstanceComponent(C);
	C->EnsureBuilt();
	return C;
}

void UDIRopeComponent::Init(FName InKind, float InMaxCm)
{
	RopeKind = InKind;
	MaxCm = FMath::Max(50.f, InMaxCm);
	LengthCm = MaxCm;
	// (Its own place means nothing to it: its beads, spline and pieces are in the world. A machine may put it
	// where its lead leaves it and read that back.)
}

void UDIRopeComponent::EnsureBuilt()
{
	if (bBuilt || !GetOwner() || !IsRegistered()) return;
	bBuilt = true;
	const DeadIronPhysics::Rope* R = DIPhysics::Rope(RopeKind);
	if (!R)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] rope: no %s in Data/Physics/ropes.json"), *RopeKind.ToString());
		return;
	}
	DiaCm = float(R->DiaCm);
	// Its look: the model laid along it, or the engine's cylinder until the model is imported.
	const FString Path = FString::Printf(TEXT("/Game/Physics/Ropes/%s.%s"), UTF8_TO_TCHAR(R->Model.c_str()), UTF8_TO_TCHAR(R->Model.c_str()));
	Model = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Model)
	{
		// Its length is its longest side, however the importer turned it (Tools/physics/make_rope_models.py
		// makes each along its own +x); its thickness the wider of the other two (a strap's width).
		const FVector Sz = Model->GetBoundingBox().GetSize();
		ModelAxis = Sz.X >= Sz.Y && Sz.X >= Sz.Z ? 0 : (Sz.Y >= Sz.Z ? 1 : 2);
		ModelLong = float(FMath::Max(1.0, Sz[ModelAxis]));
		ModelDia = float(FMath::Max(0.05, FMath::Max(Sz[(ModelAxis + 1) % 3], Sz[(ModelAxis + 2) % 3])));
	}
	else
	{
		static bool bSaid = false;
		if (!bSaid)
		{
			bSaid = true;
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] rope: %s isn't imported (Tools/physics/ue_import_ropes.py): drawn as plain cylinders"), *Path);
		}
		Model = LoadObject<UStaticMesh>(nullptr, Cylinder);
		ModelAxis = 2;
		ModelLong = 100.f;
		ModelDia = 100.f;
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, UTF8_TO_TCHAR(R->Material.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Base) Base = LoadObject<UMaterialInterface>(nullptr, PlainLook);
	if (Base)
	{
		Look = UMaterialInstanceDynamic::Create(Base, this);
		Look->SetVectorParameterValue(TEXT("Color"), ColourOverride.Get(FLinearColor(float(R->Colour[0]), float(R->Colour[1]), float(R->Colour[2]))));
	}
	Build(DeadIronPhysics::BeadsFor(*R, MaxCm / 100.0));
}

void UDIRopeComponent::Build(int32 Count)
{
	AActor* Owner = GetOwner();
	const DeadIronPhysics::Rope* R = DIPhysics::Rope(RopeKind);
	if (!Owner || !R) return;
	const float Radius = float(DeadIronPhysics::CollideRadiusCm(*R));
	BeadKg = float(DeadIronPhysics::BeadKg(*R, MaxCm / 100.0, Count));
	for (int32 i = 0; i < Count; i++)
	{
		USphereComponent* B = NewObject<USphereComponent>(Owner);
		B->InitSphereRadius(Radius);
		B->SetUsingAbsoluteLocation(true);
		B->SetUsingAbsoluteRotation(true);
		B->SetUsingAbsoluteScale(true);
		B->SetHiddenInGame(true);
		B->SetCastShadow(false);
		B->SetCollisionObjectType(BeadChannel);
		B->SetCollisionResponseToAllChannels(ECR_Block);
		B->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		B->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		B->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		B->SetCollisionResponseToChannel(BeadChannel, ECR_Ignore);
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		B->SetGenerateOverlapEvents(false);
		B->CanCharacterStepUpOn = ECB_No;
		// A bead that finds itself inside something (laid through a bumper, its machine put down over it) comes out
		// slowly, never shoving what it is in: a 0.1 kg bead pushed a parked Ranger away at 1.5 m/s (9 Dec).
		B->BodyInstance.SetOverrideMaxDepenetrationVelocity(true);
		B->BodyInstance.SetMaxDepenetrationVelocity(20.f);
		B->RegisterComponent();
		Owner->AddInstanceComponent(B);
		B->SetPhysMaterialOverride(DIPhysics::Material(TEXT("rope")));
		B->SetMassOverrideInKg(NAME_None, BeadKg, true);
		// A rope loses its swing quickly (its strands rub, the air drags on its length).
		B->SetLinearDamping(0.35f);
		B->SetAngularDamping(1.f);
		Beads.Add(B);
	}
	for (int32 i = 0; i + 1 < Count; i++)
	{
		UPhysicsConstraintComponent* L = NewObject<UPhysicsConstraintComponent>(Owner);
		L->SetUsingAbsoluteLocation(true);
		L->SetUsingAbsoluteRotation(true);
		L->RegisterComponent();
		Owner->AddInstanceComponent(L);
		// Free to turn every way; never further apart than a link (a rope gives no push, only a pull).
		L->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Free, 0.f);
		L->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Free, 0.f);
		L->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Free, 0.f);
		L->SetDisableCollision(true);
		// (Projection pulls a link the solver left stretched back in, so a long line never droops longer
		// than it is.)
		L->ConstraintInstance.ProfileInstance.bEnableProjection = true;
		Links.Add(L);
	}
	Spline = NewObject<USplineComponent>(Owner);
	Spline->SetUsingAbsoluteLocation(true);
	Spline->SetUsingAbsoluteRotation(true);
	Spline->SetUsingAbsoluteScale(true);
	Spline->RegisterComponent();
	Owner->AddInstanceComponent(Spline);
	Spline->SetWorldTransform(FTransform::Identity);
	for (int32 i = 0; i + 1 < Count; i++)
	{
		USplineMeshComponent* P = NewObject<USplineMeshComponent>(Owner);
		P->SetMobility(EComponentMobility::Movable);
		P->SetUsingAbsoluteLocation(true);
		P->SetUsingAbsoluteRotation(true);
		P->SetUsingAbsoluteScale(true);
		P->SetStaticMesh(Model);
		P->SetForwardAxis(ModelAxis == 0 ? ESplineMeshAxis::X : (ModelAxis == 1 ? ESplineMeshAxis::Y : ESplineMeshAxis::Z), false);
		if (LookOverride) P->SetMaterial(0, LookOverride);
		else if (Look) P->SetMaterial(0, Look);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetCastShadow(true);
		P->SetVisibility(false);
		P->RegisterComponent();
		Owner->AddInstanceComponent(P);
		P->SetWorldTransform(FTransform::Identity);
		// Its thickness (the model's across, scaled to this rope's; a strap is wide, not round).
		const float S = DiaCm / FMath::Max(0.05f, ModelDia);
		P->SetStartScale(FVector2D(S, S), false);
		P->SetEndScale(FVector2D(S, S), false);
		Pieces.Add(P);
	}
}

void UDIRopeComponent::OnUnregister()
{
	// (Its beads, links and pieces are the owner's components: they go with this rope.)
	for (TObjectPtr<UPhysicsConstraintComponent>& L : Links)
		if (L) L->DestroyComponent();
	for (TObjectPtr<USphereComponent>& B : Beads)
		if (B) B->DestroyComponent();
	for (TObjectPtr<USplineMeshComponent>& P : Pieces)
		if (P) P->DestroyComponent();
	if (Spline) Spline->DestroyComponent();
	Links.Reset();
	Beads.Reset();
	Pieces.Reset();
	Spline = nullptr;
	Super::OnUnregister();
}

FVector UDIRopeComponent::FEnd::Where() const
{
	if (const USceneComponent* C = To.Get())
		return Socket.IsNone() ? C->GetComponentTransform().TransformPosition(Local) : C->GetSocketTransform(Socket).TransformPosition(Local);
	return At;
}

void UDIRopeComponent::Lay(const FVector& From, const FVector& To, float InLengthCm)
{
	SetEnd(0, From);
	SetEnd(1, To);
	SetLength(FMath::Max(InLengthCm, float(FVector::Dist(From, To))));
	SetShown(true);
}

void UDIRopeComponent::OnVisibilityChanged()
{
	Super::OnVisibilityChanged();
	Show(bLaid && IsVisible());
}

void UDIRopeComponent::SetEnd(int32 End, const FVector& World)
{
	if (End < 0 || End > 1) return;
	FEnd& E = Ends[End];
	E.bFree = false;
	E.To = nullptr;
	E.At = World;
}

void UDIRopeComponent::BindEnd(int32 End, USceneComponent* To, FName Socket, const FVector& Local)
{
	if (End < 0 || End > 1) return;
	FEnd& E = Ends[End];
	E.bFree = false;
	E.To = To;
	E.Socket = Socket;
	E.Local = Local;
}

void UDIRopeComponent::FreeEnd(int32 End)
{
	if (End < 0 || End > 1 || Beads.Num() < 2) return;
	bFresh = true;
	Ends[End].bFree = true;
	Ends[End].To = nullptr;
	USphereComponent* B = End == 0 ? Beads[0].Get() : Beads.Last().Get();
	if (B && bShown) B->SetSimulatePhysics(true);
}

void UDIRopeComponent::SetLength(float Cm)
{
	LengthCm = FMath::Clamp(Cm, 1.f, MaxCm);
	ApplyLinks(false);
}

void UDIRopeComponent::ApplyLinks(bool bForce)
{
	if (Links.Num() == 0) return;
	const float Link = float(DeadIronPhysics::LinkCm(LengthCm / 100.0, Beads.Num()));
	// (Only when it has changed by more than a millimetre or half a percent: each change re-sets the constraint.)
	if (!bForce && LinkNow > 0.f && FMath::Abs(Link - LinkNow) < FMath::Max(0.1f, LinkNow * 0.005f)) return;
	LinkNow = Link;
	for (TObjectPtr<UPhysicsConstraintComponent>& L : Links)
	{
		if (!L) continue;
		L->SetLinearXLimit(ELinearConstraintMotion::LCM_Limited, Link);
		L->SetLinearYLimit(ELinearConstraintMotion::LCM_Limited, Link);
		L->SetLinearZLimit(ELinearConstraintMotion::LCM_Limited, Link);
	}
}

void UDIRopeComponent::LayStraight()
{
	// From one end to the other with the slack hanging in a gentle dip, every bead at rest: a rope coming out
	// for the first time (or again after it was put away) starts from a shape Chaos can settle at once.
	const FVector A = Ends[0].Where(), B = Ends[1].Where();
	const int32 N = Beads.Num();
	Clearing.Reset();
	ClearIn = 0.f;
	const double Gap = FVector::Dist(A, B);
	const double Dip = FMath::Sqrt(FMath::Max(0.0, double(LengthCm) * double(LengthCm) - Gap * Gap)) * 0.5;
	for (int32 i = 0; i < N; i++)
	{
		USphereComponent* Bd = Beads[i];
		if (!Bd) continue;
		const double T = N > 1 ? double(i) / double(N - 1) : 0.0;
		const FVector P = FMath::Lerp(A, B, T) - FVector(0, 0, Dip * 4.0 * T * (1.0 - T));
		Bd->SetSimulatePhysics(false);
		// (Solid before it is linked: a constraint only takes bodies that have physics.)
		Bd->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Bd->SetWorldLocation(P, false, nullptr, ETeleportType::ResetPhysics);
	}
	// Each link's two frames at its beads' middles, so its limit is the distance between them.
	for (int32 i = 0; i < Links.Num(); i++)
	{
		UPhysicsConstraintComponent* L = Links[i];
		if (!L) continue;
		L->SetWorldLocation(Beads[i]->GetComponentLocation());
		L->SetConstrainedComponents(Beads[i], NAME_None, Beads[i + 1], NAME_None);
		L->ConstraintInstance.SetRefFrame(EConstraintFrame::Frame1, FTransform::Identity);
		L->ConstraintInstance.SetRefFrame(EConstraintFrame::Frame2, FTransform::Identity);
	}
	ApplyLinks(true);
	bFresh = true;
	for (int32 i = 0; i < N; i++)
	{
		USphereComponent* Bd = Beads[i];
		if (!Bd) continue;
		const bool bEnd = (i == 0 && !Ends[0].bFree) || (i == N - 1 && !Ends[1].bFree);
		// The fastened ends and the bead beside each meet only the ground: fastened inside a machine or a truck (a
		// lead into its cart, a winch line at her fairlead), they'd be held in it for ever, pushing it on and on
		// (a winch line at home pushed a parked Ranger away, 9 Dec).
		const bool bNearEnd = (i <= 1 && !Ends[0].bFree) || (i >= N - 2 && !Ends[1].bFree);
		Bd->SetCollisionResponseToAllChannels(bNearEnd ? ECR_Ignore : ECR_Block);
		Bd->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		if (!bNearEnd)
		{
			Bd->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			Bd->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
			Bd->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			Bd->SetCollisionResponseToChannel(BeadChannel, ECR_Ignore);
			// Laid inside a truck (a line from her fairlead to a hand across her deck, the slack of a lead dipping
			// into a bed): out of trucks until it is clear, or Chaos pushes the two apart and the truck moves off
			// with every bead held in her (the Carrier, its deck winch hook taken: 0.13.0 playtest, "physics issue
			// when i picked up winch from Lomond carrier").
			// (0.15.1 playtest: a winch hook carried round her, its line drawn through her, threw a truck into the
			// air, "sometimes ... throws a vehicle in the air". So a rope never meets a truck at all: it passes through
			// her bodywork rather than shove her. What it pulls is the recovery sim's cable tension. Park test
			// park:<kind>:winch. Still counted, for the log, when laid inside one.)
			Bd->SetCollisionResponseToChannel(DITruckPhysics::TruckChannel, ECR_Ignore);
			if (InTruck(Bd)) Clearing.Add(i);
		}
		// The fastened ends are moved there (kinematic); the rest is Chaos's.
		Bd->SetSimulatePhysics(!bEnd);
		Bd->SetEnableGravity(true);
	}
	// (Said once a rope; laid again as it is wound in or paid out, it says so only in a verbose log.)
	if (Clearing.Num() > 0)
	{
		if (!bSaidInside)
		{
			UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] rope: %d of a %s's %d beads laid inside a truck (ropes pass through trucks)"), Clearing.Num(), *RopeKind.ToString(), N);
		}
		else
		{
			UE_LOG(LogDeadIron, Verbose, TEXT("[DeadIron] rope: %d of a %s's %d beads laid inside a truck"), Clearing.Num(), *RopeKind.ToString(), N);
		}
		bSaidInside = true;
	}
	// (Nothing to let back in: a rope never meets trucks now.)
	Clearing.Reset();
}

bool UDIRopeComponent::InTruck(const USphereComponent* B, float MarginCm) const
{
	UWorld* W = GetWorld();
	if (!W || !B) return false;
	// Each truck's own shapes, tested one by one by their collision (boxes, spheres, capsules and hulls; 0 inside).
	// (Not a scene query, nor a part's own overlap test: her parts are welded to her body, whose root takes physics
	// only, so a query by her channel finds her ramps and nothing of her deck. Laid 40 cm
	// inside her deck, a winch line's beads went unseen and shoved the Carrier off them, haul test hook-held.)
	const FVector P = B->GetComponentLocation();
	const FCollisionShape Ball = FCollisionShape::MakeSphere(B->GetScaledSphereRadius() + MarginCm);
	for (TActorIterator<ADITruck> It(W); It; ++It)
	{
		if (FVector::DistSquared(It->GetActorLocation(), P) > FMath::Square(1500.0)) continue;
		TInlineComponentArray<UPrimitiveComponent*> Cs(*It);
		for (UPrimitiveComponent* C : Cs)
		{
			if (!C || C->GetCollisionObjectType() != DITruckPhysics::TruckChannel || !C->IsCollisionEnabled()) continue;
			if (FVector::DistSquared(C->Bounds.Origin, P) > FMath::Square(C->Bounds.SphereRadius + Ball.GetSphereRadius())) continue;
			const UBodySetup* Bs = C->GetBodySetup();
			if (Bs && Bs->GetShortestDistanceToPoint(P, C->GetComponentTransform(), true) <= Ball.GetSphereRadius()) return true;
		}
	}
	return false;
}

void UDIRopeComponent::CheckClearing(float Dt)
{
	if (Clearing.Num() == 0) return;
	// (Ten times a second is plenty: a bead comes out of a truck by falling or being drawn out, not in a frame.)
	ClearIn -= Dt;
	if (ClearIn > 0.f) return;
	ClearIn = 0.1f;
	for (int32 k = Clearing.Num() - 1; k >= 0; k--)
	{
		USphereComponent* B = Beads.IsValidIndex(Clearing[k]) ? Beads[Clearing[k]].Get() : nullptr;
		// (Clear by a hand's breadth before she meets it again: let back in while still grazing her, a bead drawn
		// back against her gave her a knock, the Carrier 11 cm in one hook-held run of four.)
		if (B && InTruck(B, 5.f)) continue;
		Clearing.RemoveAtSwap(k);
	}
}

void UDIRopeComponent::SetShown(bool bShow)
{
	bLaid = bShow;
	Show(bShow && IsVisible());
}

void UDIRopeComponent::Show(bool bShow)
{
	if (bShow) EnsureBuilt();
	if (bShow == bShown || Beads.Num() < 2) return;
	bShown = bShow;
	if (bShow)
	{
		if (bStowed) BeadsOut();
		else LayStraight();
		Draw();
		return;
	}
	BeadsOut();
	for (TObjectPtr<USplineMeshComponent>& P : Pieces)
		if (P) P->SetVisibility(false);
}

void UDIRopeComponent::BeadsOut()
{
	Clearing.Reset();
	for (TObjectPtr<USphereComponent>& B : Beads)
		if (B)
		{
			B->SetSimulatePhysics(false);
			B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
}

void UDIRopeComponent::SetStowed(bool bStow)
{
	if (bStow == bStowed) return;
	bStowed = bStow;
	bFresh = true;
	if (!bShown) return;
	// (Stowed: out of Chaos and drawn end to end. Paid out again: laid in a line from its ends, Chaos's again.)
	if (bStowed) BeadsOut();
	else LayStraight();
	Draw();
}

void UDIRopeComponent::GetPoints(TArray<FVector>& Out) const
{
	Out.Reset();
	if (bStowed)
	{
		Out.Add(Ends[0].Where());
		Out.Add(Ends[1].Where());
		return;
	}
	const int32 N = Beads.Num();
	for (int32 i = 0; i < N; i++)
	{
		if (i == 0 && !Ends[0].bFree) Out.Add(Ends[0].Where());
		else if (i == N - 1 && !Ends[1].bFree) Out.Add(Ends[1].Where());
		else if (Beads[i]) Out.Add(Beads[i]->GetComponentLocation());
	}
}

void UDIRopeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// (Its machine hidden, not owned: put away, so its beads aren't lying about unseen for things to hit.)
	const AActor* Owner = GetOwner();
	const bool bWant = bLaid && IsVisible() && !(Owner && Owner->IsHidden());
	if (bWant != bShown) Show(bWant);
	if (!bShown || Beads.Num() < 2) return;
	// Stowed: drawn again only when its ends have moved (her truck driving off with it).
	if (bStowed)
	{
		if (!bFresh && Ends[0].Where().Equals(DrawnEnds[0], 0.05) && Ends[1].Where().Equals(DrawnEnds[1], 0.05)) return;
		bFresh = false;
		DrawnEnds[0] = Ends[0].Where();
		DrawnEnds[1] = Ends[1].Where();
		Draw();
		return;
	}
	// An end that has jumped (its machine carried or put somewhere in one go, a torch snapped from its cart to a
	// hand) further in a frame than a hand moves one: the whole rope laid out again from where its ends are now.
	// Dragged there as a kinematic target, the end bead flew metres in one step and tore the chain behind it
	// apart (PR 555's weld test: the welder's mains lead and torch lead, "beads flew apart", when the test carries
	// the cart to the truck).
	{
		const DeadIronPhysics::Rope* R = DIPhysics::Rope(RopeKind);
		const double JumpCm = FMath::Max(50.0, R ? 2.0 * R->BeadCm : 50.0);
		bool bJumped = false;
		for (int32 e = 0; e < 2 && !bJumped; e++)
		{
			const USphereComponent* B = e == 0 ? Beads[0].Get() : Beads.Last().Get();
			// What its anchor moves in a frame when driven (a tow rope on a truck at speed, a slow frame) is a move,
			// not a jump: allowed on top.
			const AActor* On = Ends[e].To.IsValid() ? Ends[e].To->GetOwner() : nullptr;
			const double Moves = On ? 1.5 * On->GetVelocity().Size() * DeltaTime : 0.0;
			bJumped = !Ends[e].bFree && B && FVector::DistSquared(B->GetComponentLocation(), Ends[e].Where()) > FMath::Square(JumpCm + Moves);
		}
		if (bJumped) LayStraight();
	}
	CheckClearing(DeltaTime);
	// The fastened ends on to where they are fastened now (a kinematic target: Chaos moves them there over the
	// next step with a velocity, and the beads behind are drawn after them).
	for (int32 e = 0; e < 2; e++)
	{
		if (Ends[e].bFree) continue;
		USphereComponent* B = e == 0 ? Beads[0].Get() : Beads.Last().Get();
		if (!B) continue;
		B->SetWorldLocation(Ends[e].Where(), false, nullptr, ETeleportType::None);
	}
	// Drawn again only while it moves: a lead lying still on the floor (its beads asleep, its ends where they
	// were) costs nothing a frame.
	bool bMoving = false;
	for (int32 e = 0; e < 2 && !bMoving; e++)
		bMoving = !Ends[e].bFree && !Ends[e].Where().Equals(DrawnEnds[e], 0.05);
	for (int32 i = 1; i + 1 < Beads.Num() && !bMoving; i++)
		bMoving = Beads[i] && Beads[i]->IsSimulatingPhysics() && Beads[i]->RigidBodyIsAwake();
	if (!bMoving && !bFresh) return;
	bFresh = false;
	DrawnEnds[0] = Ends[0].Where();
	DrawnEnds[1] = Ends[1].Where();
	Draw();
}

void UDIRopeComponent::Draw()
{
	if (!Spline || Pieces.Num() == 0) return;
	TArray<FVector> Pts;
	GetPoints(Pts);
	// (A rope that has fallen to bits in the solver, a bead flung kilometres: put back in a line, not drawn.)
	for (const FVector& P : Pts)
		if (P.ContainsNaN() || FVector::DistSquared(P, Pts[0]) > FMath::Square(double(MaxCm) * 3.0 + 1000.0))
		{
			UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] rope: a %s's beads flew apart; laid out again"), *RopeKind.ToString());
			LayStraight();
			GetPoints(Pts);
			break;
		}
	// Drawn through every Step-th bead, so a piece is about its kind's bead length long. A short lead's beads (made
	// for its longest, packed close when it is laid short: 2 or 3 cm apart for a 1 m lead) each rest where they
	// fall, and drawn through every one of them the lead showed sharp zigzags on the floor (PR 555, the welding
	// cart's lead on screen). The ends stay exactly where they are fastened.
	const DeadIronPhysics::Rope* R = DIPhysics::Rope(RopeKind);
	const int32 Step = (R && LinkNow > 0.f) ? FMath::Clamp(FMath::RoundToInt(float(R->BeadCm) / LinkNow), 1, FMath::Max(1, (Pts.Num() - 1) / 2)) : 1;
	if (Step > 1)
	{
		TArray<FVector> Sub;
		for (int32 i = 0; i < Pts.Num() - 1; i += Step) Sub.Add(Pts[i]);
		Sub.Add(Pts.Last());
		Pts = MoveTemp(Sub);
	}
	// Lying on the floor it is drawn on it, never through it (0.13.0 playtest: "power cables still clip through the
	// floor"). Two ways it went under: a bead resting on the floor's collision under a floor drawn higher (the
	// shed's displaced concrete), and the curve between two points on the floor bowing down below them where
	// it came off a hang. So each point between the ends is kept its half thickness and FloorLiftCm over the
	// ground under it (the world's static things only: not a truck, not another bead), and on the floor its
	// curve runs level.
	TArray<bool> OnFloor;
	OnFloor.Init(false, Pts.Num());
	if (UWorld* W = GetWorld())
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DIRopeFloor), false, GetOwner());
		const FCollisionObjectQueryParams Static(ECC_WorldStatic);
		const double Over = 0.5 * DiaCm + FloorLiftCm;
		for (int32 i = 1; i + 1 < Pts.Num(); i++)
		{
			FHitResult H;
			if (!W->LineTraceSingleByObjectType(H, Pts[i] + FVector(0, 0, 25.0), Pts[i] - FVector(0, 0, 25.0), Static, Q)) continue;
			const double MinZ = H.ImpactPoint.Z + Over;
			if (Pts[i].Z < MinZ + 1.0) OnFloor[i] = true;
			if (Pts[i].Z < MinZ) Pts[i].Z = MinZ;
		}
	}
	Spline->SetSplinePoints(Pts, ESplineCoordinateSpace::World, true);
	for (int32 i = 1; i + 1 < Pts.Num(); i++)
		if (OnFloor[i])
		{
			FVector T = Spline->GetTangentAtSplinePoint(i, ESplineCoordinateSpace::World);
			// (Level where it lies, or rising off the floor where a neighbour is up: never heading down into it.)
			T.Z = (OnFloor[i - 1] && OnFloor[i + 1]) ? 0.0 : FMath::Max(T.Z, 0.0);
			Spline->SetTangentAtSplinePoint(i, T, ESplineCoordinateSpace::World, false);
		}
	Spline->UpdateSpline();
	for (int32 i = 0; i < Pieces.Num(); i++)
	{
		USplineMeshComponent* P = Pieces[i];
		if (!P) continue;
		if (i + 1 >= Pts.Num())
		{
			if (P->IsVisible()) P->SetVisibility(false);
			continue;
		}
		FVector A, TA, B, TB;
		Spline->GetLocationAndTangentAtSplinePoint(i, A, TA, ESplineCoordinateSpace::World);
		Spline->GetLocationAndTangentAtSplinePoint(i + 1, B, TB, ESplineCoordinateSpace::World);
		P->SetStartAndEnd(A, TA, B, TB, true);
		if (!P->IsVisible()) P->SetVisibility(true);
	}
}

void UDIRopeComponent::SetColour(const FLinearColor& C)
{
	ColourOverride = C;
	if (Look) Look->SetVectorParameterValue(TEXT("Color"), C);
}

void UDIRopeComponent::SetLookMaterial(UMaterialInterface* M)
{
	if (!M) return;
	LookOverride = M;
	for (TObjectPtr<USplineMeshComponent>& P : Pieces)
		if (P) P->SetMaterial(0, M);
}

// ---- a load on a hook ----

UPhysicsConstraintComponent* UDIRopeComponent::Hang(AActor* Owner, UPrimitiveComponent* Hook, const FVector& HookWorld, UPrimitiveComponent* Load, const FVector& LoadWorld, float InLengthCm, FName InKind)
{
	if (!Owner || !Load || !Load->IsSimulatingPhysics()) return nullptr;
	UPhysicsConstraintComponent* C = NewObject<UPhysicsConstraintComponent>(Owner);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->RegisterComponent();
	Owner->AddInstanceComponent(C);
	C->SetWorldLocation(HookWorld);
	C->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Free, 0.f);
	C->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Free, 0.f);
	C->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Free, 0.f);
	C->SetDisableCollision(true);
	C->ConstraintInstance.ProfileInstance.bEnableProjection = true;
	// The load first (its body is the one that moves), the hook second (or nothing: the world, at the hook).
	C->SetConstrainedComponents(Load, NAME_None, Hook, NAME_None);
	C->ConstraintInstance.SetRefFrame(EConstraintFrame::Frame1, FTransform(Load->GetComponentTransform().InverseTransformPosition(LoadWorld)));
	if (Hook) C->ConstraintInstance.SetRefFrame(EConstraintFrame::Frame2, FTransform(Hook->GetComponentTransform().InverseTransformPosition(HookWorld)));
	// Not Chaos's own breaking: a joint's first solve reads one step's spike far over any load (PR 567's ratchet
	// straps snapped on a truck at rest). A load too heavy for the lift is refused before it is hung.
	(void)InKind;
	C->SetLinearBreakable(false, 0.f);
	SetHangLength(C, InLengthCm);
	return C;
}

void UDIRopeComponent::SetHangLength(UPhysicsConstraintComponent* C, float InLengthCm)
{
	if (!C) return;
	const float L = FMath::Max(0.5f, InLengthCm);
	C->SetLinearXLimit(ELinearConstraintMotion::LCM_Limited, L);
	C->SetLinearYLimit(ELinearConstraintMotion::LCM_Limited, L);
	C->SetLinearZLimit(ELinearConstraintMotion::LCM_Limited, L);
}
