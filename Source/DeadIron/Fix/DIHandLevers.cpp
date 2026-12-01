#include "Fix/DIHandLevers.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Fix/DIFixComponent.h"
#include "Fix/DIFixSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Recovery/DIRecoveryState.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "Sim/Fix/HandLevers.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DIShapeLook.h"
#include "Vehicle/DITruckFrame.h"
#include "Workshop/DITeardownComponent.h"

namespace
{
const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder"); // 100 cm tall, 100 across, about its middle
const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");     // 100 cm across
const TCHAR* CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");           // 100 cm each way
// Dead Iron's colours (HandLever.ts, liveParts.ts, truckView.ts winchBox).
constexpr uint32 RodHex = 0x8a8d8f, PrimerKnobHex = 0x1c1e20, StopKnobHex = 0xa32e24, BoxHex = 0x23282c, BoxKnobHex = 0x2f6b34;
constexpr float BoxLeverCm = 14.f;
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

UStaticMeshComponent* UDIHandLevers::Shape(ADITruck* T, const TCHAR* Mesh, uint32 Hex)
{
	UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(T);
	S->SetupAttachment(T->GetRootComponent());
	S->SetUsingAbsoluteScale(true);
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Mesh)) S->SetStaticMesh(M);
	S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S->SetCastShadow(true);
	// (Her own metal look in Dead Iron's colour, not a grey box: the rod bright steel, knobs and box painted.)
	const bool bRod = FCString::Strcmp(Mesh, CylinderPath) == 0;
	const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor(uint8((Hex >> 16) & 0xff), uint8((Hex >> 8) & 0xff), uint8(Hex & 0xff)));
	if (UMaterialInstanceDynamic* M = DIShapeLook::Make(this, Colour, bRod ? TEXT("Steel") : TEXT("BlackMetal"), bRod ? 0.8f : 0.f, bRod ? 0.35f : 0.5f))
	{
		S->SetMaterial(0, M);
		Looks.Add(M);
	}
	S->RegisterComponent();
	Made.Add(S);
	return S;
}

void UDIHandLevers::Build(ADITruck* T)
{
	bBuilt = true;
	Primer.Rod = Shape(T, CylinderPath, RodHex);
	Primer.Knob = Shape(T, SpherePath, PrimerKnobHex);
	Stop.Rod = Shape(T, CylinderPath, RodHex);
	Stop.Knob = Shape(T, SpherePath, StopKnobHex);
	FVector At, Out, Up;
	if (UDIFixComponent* F = Fix())
		if (F->WinchBoxAt(At, Out, Up))
		{
			Box = Shape(T, CubePath, BoxHex);
			BoxArm.Rod = Shape(T, CylinderPath, RodHex);
			BoxArm.Knob = Shape(T, SpherePath, BoxKnobHex);
		}
}

void UDIHandLevers::Pose(FArm& A, const FVector& Pivot, const FVector& Dir, float LengthCm, float KnobCm, float RodCm)
{
	if (!A.Rod || !A.Knob) return;
	const FVector D = Dir.GetSafeNormal();
	A.Rod->SetWorldLocationAndRotation(Pivot + D * (LengthCm * 0.5f), FRotationMatrix::MakeFromZ(D).ToQuat());
	A.Rod->SetWorldScale3D(FVector(RodCm / 100.f, RodCm / 100.f, LengthCm / 100.f));
	A.Knob->SetWorldLocation(Pivot + D * LengthCm);
	A.Knob->SetWorldScale3D(FVector(KnobCm * 2.f / 100.f));
}

bool UDIHandLevers::WinchKnob(FVector& Out) const
{
	if (!BoxArm.Knob || !BoxArm.Knob->IsVisible()) return false;
	Out = BoxArm.Knob->GetComponentLocation();
	return true;
}

bool UDIHandLevers::EngineKnob(bool bPrimer, FVector& Out) const
{
	const FArm& A = bPrimer ? Primer : Stop;
	if (!A.Knob || !A.Knob->IsVisible()) return false;
	Out = A.Knob->GetComponentLocation();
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

	auto DrawEngine = [&](FArm& A, EDIServicePoint P, const DeadIronFix::HandLeverShape& S, bool bThere) {
		const bool bShow = bEngine && bThere;
		if (A.Rod) A.Rod->SetVisibility(bShow);
		if (A.Knob) A.Knob->SetVisibility(bShow);
		if (!bShow) return;
		const FVector Pivot = X.TransformPosition(DITruckFrame::ToUnreal(K->Works.Points[int32(P)] - Com));
		const FVector Dir = X.TransformVectorNoScale(DITruckFrame::DirToUnreal(DeadIronFix::ArmDir(S, A.Swing)));
		Pose(A, Pivot, Dir, float(S.Length * 100.0), float(S.Knob * 100.0), 2.f);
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
		// The box: 17 cm across, 10 high, 3.5 deep, standing just behind its point (Dead Iron's).
		Box->SetWorldLocationAndRotation(At - Out * 1.75f, FRotationMatrix::MakeFromXZ(Out, Up).ToQuat());
		Box->SetWorldScale3D(FVector(0.035f, 0.17f, 0.10f));
		// The lever on its top: upright at rest, toward her cab to wind in, away from it to pay out (along her
		// length on a box on her side: Sim/Fix/HandLevers WinchBoxWindIn).
		const FVector Pivot = At + Up * 5.f;
		const DeadIronSim::CabSeat* Seat = T->Seat();
		const FVector In = T->GetActorTransform().TransformVectorNoScale(DITruckFrame::DirToUnreal(
			DeadIronFix::WinchBoxWindIn(K->Works.WinchFace, K->Works.WinchBox.z, Seat ? Seat->Eye.z : -1000.0))).GetSafeNormal();
		const FVector Dir = Up * FMath::Cos(float(BoxTilt)) + In * FMath::Sin(float(BoxTilt));
		Pose(BoxArm, Pivot, Dir, BoxLeverCm, 2.4f, 2.f);
	}
}
