#include "Cargo/DIStrapLook.h"

#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Kit/DIKitItem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Physics/DIPhysics.h"
#include "Physics/PhysicsData.h"

namespace DIStrapLookDetail
{
const FName Kind(TEXT("ratchetStrap"));
// The buckle: the ratchet strap's own model (Tools/tools/blender_hand_tools.py "ratchetBuckle").
const FName BuckleKind(TEXT("ratchetBuckle"));
// Its J hooks, on the truck's rails at each end ("ratchetHook").
const FName HookKind(TEXT("ratchetHook"));
} // namespace DIStrapLookDetail
using namespace DIStrapLookDetail;

UDIStrapLook::UDIStrapLook()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
}

void UDIStrapLook::EnsureLook()
{
	if (bLook || !GetOwner()) return;
	bLook = true;
	const DeadIronPhysics::Rope* R = DIPhysics::Rope(Kind);
	if (!R) return;
	WideCm = float(R->DiaCm);
	const FString Path = FString::Printf(TEXT("/Game/Physics/Ropes/%s.%s"), UTF8_TO_TCHAR(R->Model.c_str()), UTF8_TO_TCHAR(R->Model.c_str()));
	Model = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Model)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] cargo: %s isn't imported (Tools/physics/ue_import_ropes.py): ratchet straps aren't drawn"), *Path);
		return;
	}
	// (Along its longest side; its width the wider of the other two: Physics/DIRope does the same.)
	const FVector Sz = Model->GetBoundingBox().GetSize();
	ModelAxis = Sz.X >= Sz.Y && Sz.X >= Sz.Z ? 0 : (Sz.Y >= Sz.Z ? 1 : 2);
	ModelLong = float(FMath::Max(1.0, Sz[ModelAxis]));
	ModelWide = float(FMath::Max(0.05, FMath::Max(Sz[(ModelAxis + 1) % 3], Sz[(ModelAxis + 2) % 3])));
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, UTF8_TO_TCHAR(R->Material.c_str()), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Look = UMaterialInstanceDynamic::Create(Base, this);
		Look->SetVectorParameterValue(TEXT("Color"), FLinearColor(float(R->Colour[0]), float(R->Colour[1]), float(R->Colour[2])));
	}
	if (UStaticMesh* B = ADIKitItem::ModelOf(BuckleKind))
	{
		Buckle = Fitting(B);
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] cargo: no ratchetBuckle model (Tools/tools/ue_import_tools.py): straps drawn without their buckle"));
	}
	if (UStaticMesh* J = ADIKitItem::ModelOf(HookKind))
	{
		for (int32 e = 0; e < 2; e++) Hooks.Add(Fitting(J));
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] cargo: no ratchetHook model (Tools/tools/ue_import_tools.py): straps drawn without their hooks"));
	}
}

UStaticMeshComponent* UDIStrapLook::Fitting(UStaticMesh* M)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner());
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetStaticMesh(M);
	C->SetupAttachment(this);
	C->RegisterComponent();
	return C;
}

USplineMeshComponent* UDIStrapLook::Piece(int32 i)
{
	while (Pieces.Num() <= i)
	{
		USplineMeshComponent* P = NewObject<USplineMeshComponent>(GetOwner());
		P->SetMobility(EComponentMobility::Movable);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetStaticMesh(Model);
		P->SetForwardAxis(ESplineMeshAxis::Type(ModelAxis), false);
		if (Look) P->SetMaterial(0, Look);
		// (Its thickness as the webbing's width over the model's, its own thinness kept.)
		const float S = WideCm / ModelWide;
		P->SetStartScale(FVector2D(S, S), false);
		P->SetEndScale(FVector2D(S, S), false);
		P->SetupAttachment(this);
		P->RegisterComponent();
		Pieces.Add(P);
	}
	return Pieces[i];
}

void UDIStrapLook::Draw(const TArray<FVector>& Path, int32 BuckleSeg, const FVector& Around, const FVector& Centre)
{
	EnsureLook();
	if (!Model || Path.Num() < 2) return;
	// A segment's face: square to it and to the axis it wraps round, the way away from the load's middle.
	auto FaceOf = [&](const FVector& A, const FVector& B)
	{
		FVector N = FVector::CrossProduct(B - A, Around).GetSafeNormal();
		if (FVector::DotProduct(N, (A + B) * 0.5 - Centre) < 0.0) N = -N;
		return N;
	};
	int32 Used = 0;
	for (int32 s = 0; s + 1 < Path.Num(); ++s)
	{
		const FVector A = Path[s], B = Path[s + 1];
		const FVector D = B - A;
		const double Len = D.Size();
		if (Len < 0.5) continue;
		const FVector Out = FaceOf(A, B);
		// (Pieces no longer than the model, so its weave isn't stretched.)
		const int32 N = FMath::Max(1, FMath::CeilToInt(Len / double(ModelLong)));
		const FVector Step = D / double(N);
		for (int32 k = 0; k < N; ++k)
		{
			USplineMeshComponent* P = Piece(Used++);
			const FVector P0 = A + Step * double(k), P1 = P0 + Step;
			P->SetStartAndEnd(P0, Step, P1, Step, false);
			// (Flat side against the load: its up the way out from the load.)
			P->SetSplineUpDir(Out.GetSafeNormal(), false);
			P->UpdateMesh();
			if (!P->IsVisible()) P->SetVisibility(true);
		}
	}
	for (int32 i = Used; i < Pieces.Num(); ++i)
		if (Pieces[i] && Pieces[i]->IsVisible()) Pieces[i]->SetVisibility(false);
	if (Buckle && Path.IsValidIndex(BuckleSeg + 1))
	{
		// A third of the way down from the load's edge (the handle where a hand reaches it), on the webbing.
		const FVector A = Path[BuckleSeg], B = Path[BuckleSeg + 1];
		const FVector Mid = FMath::Lerp(B, A, 0.4);
		const FVector Along = (B - A).GetSafeNormal();
		// (The buckle model: along its x, its face up its z: Tools/tools/blender_hand_tools.py.)
		Buckle->SetWorldLocationAndRotation(Mid + FaceOf(A, B) * 0.4, FRotationMatrix::MakeFromXZ(Along, FaceOf(A, B)).ToQuat());
		if (!Buckle->IsVisible()) Buckle->SetVisibility(true);
	}
	// The J hooks on the rails: over the rail and down its outside (the model's eye at its middle, the hook on
	// along +x, its face z), the webbing coming up to the eye from the load.
	for (int32 e = 0; e < Hooks.Num() && e < 2; e++)
	{
		UStaticMeshComponent* J = Hooks[e];
		if (!J) continue;
		const FVector End = e == 0 ? Path[0] : Path.Last();
		const FVector In = e == 0 ? Path[1] : Path[Path.Num() - 2];
		FVector Out = End - In;
		Out -= Around * FVector::DotProduct(Out, Around.GetSafeNormal());
		Out.Z = 0.0;
		Out = Out.GetSafeNormal();
		// (Over and down: outward and well down, as a hook hangs on a rail's edge.)
		const FVector Down = (Out * 0.45 - FVector::UpVector * 0.9).GetSafeNormal();
		J->SetWorldLocationAndRotation(End + FVector::UpVector * 0.8, FRotationMatrix::MakeFromXY(Down, Around.GetSafeNormal()).ToQuat());
		if (!J->IsVisible()) J->SetVisibility(true);
	}
}

void UDIStrapLook::Hide()
{
	for (TObjectPtr<USplineMeshComponent>& P : Pieces)
		if (P && P->IsVisible()) P->SetVisibility(false);
	if (Buckle && Buckle->IsVisible()) Buckle->SetVisibility(false);
	for (TObjectPtr<UStaticMeshComponent>& J : Hooks)
		if (J && J->IsVisible()) J->SetVisibility(false);
}

void UDIStrapLook::OnUnregister()
{
	for (TObjectPtr<USplineMeshComponent>& P : Pieces)
		if (P) P->DestroyComponent();
	Pieces.Reset();
	if (Buckle) Buckle->DestroyComponent();
	Buckle = nullptr;
	for (TObjectPtr<UStaticMeshComponent>& J : Hooks)
		if (J) J->DestroyComponent();
	Hooks.Reset();
	Super::OnUnregister();
}
