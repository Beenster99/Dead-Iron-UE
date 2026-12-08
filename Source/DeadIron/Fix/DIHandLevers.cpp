#include "Fix/DIHandLevers.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "Look/DIFittings.h"
#include "Recovery/DIRecoveryState.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Sim/Fix/HandLevers.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Workshop/DITeardownComponent.h"

namespace
{
// The winch box's lever (as modelled: its knob's middle 14 cm from its pivot), and where that pivot is on the box
// when the model has no Pivot socket: the middle of its top (the box 17 cm across, 10 high, 3.5 deep behind its
// point). The models keep Dead Iron's colours (HandLever.ts, liveParts.ts, truckView.ts winchBox): bright steel,
// a black primer knob, a red stop knob, a dark grey box with a green knob.
constexpr float BoxLeverCm = 14.f;
const FVector BoxPivotCm(-1.75f, 0.f, 5.f);
} // namespace

UDIHandLevers::UDIHandLevers()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UDIFixComponent* UDIHandLevers::Fix() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UDIFixComponent>() : nullptr;
}

UStaticMeshComponent* UDIHandLevers::Shape(ADITruck* T, const TCHAR* Mesh)
{
	UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(T);
	S->SetupAttachment(T->GetRootComponent());
	S->SetUsingAbsoluteScale(true);
	if (UStaticMesh* M = DIFittings::Mesh(Mesh)) S->SetStaticMesh(M);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetCastShadow(true);
	S->RegisterComponent();
	Made.Add(S);
	return S;
}

void UDIHandLevers::Build(ADITruck* T)
{
	bBuilt = true;
	Primer.Lever = Shape(T, TEXT("PrimerLever"));
	Stop.Lever = Shape(T, TEXT("StopLever"));
	FVector At, Out, Up;
	if (UDIFixComponent* F = Fix())
		if (F->WinchBoxAt(At, Out, Up))
		{
			Box = Shape(T, TEXT("WinchBox"));
			BoxArm.Lever = Shape(T, TEXT("WinchBoxLever"));
		}
}

void UDIHandLevers::Pose(FArm& A, const FVector& Pivot, const FVector& Dir, const FVector& Axis, float LengthCm)
{
	if (!A.Lever) return;
	const FVector D = Dir.GetSafeNormal();
	// (The model's arm along its z, turning about its y: Axis, made square to the arm.)
	FVector Y = Axis - D * FVector::DotProduct(Axis, D);
	if (!Y.Normalize()) Y = FVector::CrossProduct(D, FMath::Abs(D.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
	A.Lever->SetWorldTransform(DIFittings::Put(A.Lever->GetStaticMesh(), FTransform(FRotationMatrix::MakeFromZY(D, Y).ToQuat(), Pivot)));
	A.Knob = Pivot + D * LengthCm;
}

bool UDIHandLevers::WinchKnob(FVector& Out) const
{
	if (!BoxArm.Lever || !BoxArm.Lever->IsVisible()) return false;
	Out = BoxArm.Knob;
	return true;
}

bool UDIHandLevers::EngineKnob(bool bPrimer, FVector& Out) const
{
	const FArm& A = bPrimer ? Primer : Stop;
	if (!A.Lever || !A.Lever->IsVisible()) return false;
	Out = A.Knob;
	return true;
}

void UDIHandLevers::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ADITruck* T = Cast<ADITruck>(GetOwner());
	UDIFixComponent* F = Fix();
	const FDIKindFix* K = F ? F->KindFix() : nullptr;
	if (!T || !F || !K || !T->Sim()) return;
	if (!bBuilt) Build(T);
	const double Dt = DeltaTime;
	const FDIFixView& V = F->View();
	const FTransform& X = T->GetActorTransform();
	const DeadIronSim::V3 Com = T->Sim()->Kit().Com;
	const UDITeardownComponent* TD = GetOwner()->FindComponentByClass<UDITeardownComponent>();
	const bool bEngine = !(TD && TD->NoEngine());

	// ---- the primer: a stroke down and back for each the host counts ----
	if (bFirst)
	{
		// (What was done before she came into view isn't played again.)
		StrokesSeen = V.Strokes;
		WorksSeen = V.StopWorks;
		bFirst = false;
	}
	if (V.Strokes != StrokesSeen)
	{
		StrokesSeen = V.Strokes;
		StrokeAge = 0;
	}
	const double Beat = K->Spec.Tools.PrimeBeat;
	if (StrokeAge >= 0) StrokeAge += Dt;
	if (StrokeAge > Beat) StrokeAge = -1;
	Primer.Swing = DeadIronFix::PrimerSwing(StrokeAge, Beat);

	// ---- the stop lever: as she has it, rocking a while after each bit of work on a seized one ----
	if (V.StopWorks != WorksSeen)
	{
		WorksSeen = V.StopWorks;
		RockLeft = 0.4;
	}
	RockLeft = FMath::Max(0.0, RockLeft - Dt);
	RockPhase = RockLeft > 0 ? RockPhase + Dt : 0;
	const double StopWant = DeadIronFix::StopSwing(V.StopLever, V.bStopSeized, V.StopFree, RockLeft > 0 ? RockPhase : -1);
	Stop.Swing = DeadIronFix::EaseTo(Stop.Swing, StopWant, 20, Dt);

	// (An engine lever turns about her design z: ArmDir swings it in her x-y plane. Each model is made at its
	// shape's length.)
	const FVector EngineAxis = X.TransformVectorNoScale(DITruckFrame::DirToUnreal(DeadIronSim::V3(0, 0, 1))).GetSafeNormal();
	auto DrawEngine = [&](FArm& A, EDIServicePoint P, const DeadIronFix::HandLeverShape& S, bool bThere) {
		const bool bShow = bEngine && bThere;
		if (A.Lever) A.Lever->SetVisibility(bShow);
		if (!bShow) return;
		const FVector Pivot = X.TransformPosition(DITruckFrame::ToUnreal(K->Works.Points[int32(P)] - Com));
		const FVector Dir = X.TransformVectorNoScale(DITruckFrame::DirToUnreal(DeadIronFix::ArmDir(S, A.Swing)));
		Pose(A, Pivot, Dir, EngineAxis, float(S.Length * 100.0));
	};
	DrawEngine(Primer, EDIServicePoint::Primer, DeadIronFix::PrimerShape(), !(TD && TD->IsGone(TEXT("fuelPump"))));
	DrawEngine(Stop, EDIServicePoint::StopLever, DeadIronFix::StopShape(), !(TD && TD->IsGone(TEXT("injection"))));

	// ---- the winch box at her front: its lever goes the way her winch is being worked ----
	FVector At, Out, Up;
	if (Box && F->WinchBoxAt(At, Out, Up))
	{
		int32 Lever = 0;
		if (bLocalHeld) Lever = LocalDir;
		else if (const UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this))
			if (const ADIRecoveryState* S = R->State())
				if (const FDIWinchSnap* W = S->WinchOf(T)) Lever = W->Lever;
		BoxTilt = DeadIronFix::EaseTo(BoxTilt, DeadIronFix::WinchBoxTilt(Lever), 18, Dt);
		// The box: 17 cm across, 10 high, 3.5 deep, standing just behind its point (Dead Iron's): the model's
		// origin on the middle of its face, its x out of it, its z up.
		const FTransform BoxAt(FRotationMatrix::MakeFromXZ(Out, Up).ToQuat(), At);
		const UStaticMesh* BoxM = Box->GetStaticMesh();
		Box->SetWorldTransform(DIFittings::Put(BoxM, BoxAt));
		// The lever up out of the boot on its top: upright at rest, toward her cab to wind in, away from it to pay
		// out (along her length on a box on her side: Sim/Fix/HandLevers WinchBoxWindIn).
		const FVector Pivot = BoxAt.TransformPosition(DIFittings::At(BoxM, TEXT("Pivot"), BoxPivotCm));
		const DeadIronSim::CabSeat* Seat = T->Seat();
		const FVector In = T->GetActorTransform().TransformVectorNoScale(DITruckFrame::DirToUnreal(
			DeadIronFix::WinchBoxWindIn(K->Works.WinchFace, K->Works.WinchBox.z, Seat ? Seat->Eye.z : -1000.0))).GetSafeNormal();
		const FVector Dir = Up * FMath::Cos(float(BoxTilt)) + In * FMath::Sin(float(BoxTilt));
		Pose(BoxArm, Pivot, Dir, FVector::CrossProduct(Up, In), BoxLeverCm);
	}
}
