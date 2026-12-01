#include "Diagnosis/DIClipboard.h"

#include "Components/StaticMeshComponent.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Engine/StaticMesh.h"

const FName ADIClipboard::HookSpot(TEXT("hook"));

namespace DIClipboardDetail
{
// The hook on the board's model (Tools/diagnosis/blender_board.py fault_board, metres): its arm 1.330 m to
// the right of the board's middle, 0.386 m above its foot, from 0.8 to 6 cm off the wall. The handle's bar
// (7.2 mm round) rests on the arm (5 mm round) 3.3 cm out.
const double ClipHookRight = 133.0, ClipHookUp = 38.6 + 0.5 + 0.72, ClipHookOut = 3.3;
} // namespace DIClipboardDetail
using namespace DIClipboardDetail;

bool ADIClipboard::HookOn(const AActor* Board, FTransform& Out)
{
	const UStaticMeshComponent* Mesh = Board ? Board->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	if (!Mesh || !Mesh->GetStaticMesh()) return false;
	// Which way the board faces, read off its own mesh as the noticeboard's notes are
	// (Contracts/DIContractPinboard::Hang): thin front to back, its back on the wall at its origin.
	const FBox B = Mesh->GetStaticMesh()->GetBoundingBox();
	const FVector Size = B.GetSize();
	const int32 Thin = Size.X < Size.Y ? 0 : 1, Wide = 1 - Thin;
	FVector FrontLocal = FVector::ZeroVector, Foot = FVector::ZeroVector;
	FrontLocal[Thin] = B.Max[Thin] > -B.Min[Thin] ? 1.0 : -1.0;
	Foot.Z = B.Min.Z;
	Foot[Thin] = FrontLocal[Thin] > 0.0 ? B.Min[Thin] : B.Max[Thin];
	Foot[Wide] = 0.0;   // (the board's middle: its origin; the hook makes its bounds lopsided)
	const FTransform T = Mesh->GetComponentTransform();
	const FVector Outward = T.TransformVector(FrontLocal).GetSafeNormal2D();
	if (Outward.IsNearlyZero()) return false;
	const FVector Right = FVector::CrossProduct(Outward, FVector::UpVector).GetSafeNormal();
	const FVector At = T.TransformPosition(Foot) + Right * ClipHookRight + FVector::UpVector * ClipHookUp + Outward * ClipHookOut;
	// The model's frame (Kit/DIKitItem ViewOf): X toward its handle, Z its face. Hung: handle up, face out.
	Out = FTransform(FRotationMatrix::MakeFromXZ(FVector::UpVector, Outward).ToQuat(), At);
	return true;
}

void ADIClipboard::HostHangOn(AActor* Board)
{
	FTransform At;
	if (!HasAuthority() || !HookOn(Board, At)) return;
	Home = Board;
	HostFit(Board, HookSpot, At);
}

void ADIClipboard::OnLaid(const FTransform& At)
{
	// Put down by its hook: back on it.
	AActor* Board = Home.Get();
	if (!Board)
		if (UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this))
			for (const TWeakObjectPtr<AActor>& B : D->Boards())
				if (B.IsValid()) Board = B.Get();
	FTransform Hook;
	if (Board && HookOn(Board, Hook) && FVector::Dist(Hook.GetLocation(), At.GetLocation()) < HangNear) HostHangOn(Board);
}
