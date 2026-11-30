#include "Pad/DIPad.h"

#include "Game/DISettings.h"
#include "Sim/Pad/PadLayout.h"
#include "EnhancedActionKeyMapping.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

void FDIPad::Look(APawn* Pawn, const FVector2D& Raw)
{
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
	if (!PC || !World || PC->IsLookInputIgnored()) return;
	// Degrees this frame: the stick is a rate, not a distance as the mouse is. (Straight onto the
	// control rotation's input, so the engine's old per-axis input scales don't come into it.)
	const FVector Scale = FDISettings::Get().LookScale(true);   // the speed, and -Y when Invert look is on
	const float Rate = DeadIronPad::LookRateDegrees() * World->GetDeltaSeconds();
	PC->RotationInput.Yaw += DeadIronPad::Shape(float(Raw.X)) * Rate * float(Scale.X);
	// Up on the stick looks up, in every view (the owner, 0.4.0: "When I push up I should look up").
	// Written straight to the rotation input, the stick's +Y has to go in negated: 0.4.0's pad check
	// measured +Y here turning the view 37 degrees DOWN on foot (pad:look-up), and the chase camera's
	// extra flip (0.3.1, #131) made it feel inverted there too.
	PC->RotationInput.Pitch -= DeadIronPad::Shape(float(Raw.Y)) * Rate * float(Scale.Y);
}

FVector2D FDIPad::Walk(const FVector2D& Raw)
{
	return FVector2D(DeadIronPad::Shape(float(Raw.X)), DeadIronPad::Shape(float(Raw.Y)));
}

bool FDIPad::Runs(const FVector2D& Raw)
{
	return DeadIronPad::Runs(float(Raw.X), float(Raw.Y));
}

void FDIPad::MapSteer(UObject* Outer, UInputMappingContext* Mapping, UInputAction* Action)
{
	if (!Mapping || !Action) return;
	const FDISettings& S = FDISettings::Get();
	FEnhancedActionKeyMapping& M = Mapping->MapKey(Action, EKeys::Gamepad_LeftX);
	UInputModifierDeadZone* Dz = NewObject<UInputModifierDeadZone>(Outer);
	Dz->Type = EDeadZoneType::Axial;
	Dz->LowerThreshold = S.SteerDeadZone;
	M.Modifiers.Add(Dz);
	// Dead Iron's: the push raised to 1.7, so small movements near the middle are fine ones.
	UInputModifierResponseCurveExponential* Curve = NewObject<UInputModifierResponseCurveExponential>(Outer);
	Curve->CurveExponent = FVector(DeadIronPad::FTuning::SteerCurve, 1.0, 1.0);
	M.Modifiers.Add(Curve);
	UInputModifierScalar* K = NewObject<UInputModifierScalar>(Outer);
	K->Scalar = FVector(S.SteerResponse, 1.0, 1.0);
	M.Modifiers.Add(K);
}
