#include "Recovery/DIRecoveryPiece.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Recovery/DIRecoverySubsystem.h"

ADIRecoveryPiece::ADIRecoveryPiece() {}

void ADIRecoveryPiece::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIRecoveryPiece, Piece);
	DOREPLIFETIME(ADIRecoveryPiece, PieceHealth);
	DOREPLIFETIME(ADIRecoveryPiece, bHeldLaid);
}

void ADIRecoveryPiece::OnTaken(APawn* Who)
{
	Last = Who;
	bHeldLaid = false;
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this)) R->OnPieceTaken(this, Who);
}

void ADIRecoveryPiece::OnLaid(const FTransform& At)
{
	if (UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this)) R->OnPieceLaid(this, Last.Get(), At);
}

void ADIRecoveryPiece::HostHoldLaid(const FTransform& At)
{
	if (!HasAuthority() || !Mesh) return;
	if (!bHeldLaid)
	{
		bHeldLaid = true;
		Mesh->SetSimulatePhysics(false);
		OnRep_Look();
	}
	// (Moved, not swept: the sim has already said where it lies, and the wheels are on it.)
	SetActorTransform(At, false, nullptr, ETeleportType::TeleportPhysics);
}

void ADIRecoveryPiece::HostLetLie()
{
	if (!HasAuthority() || !Mesh || !bHeldLaid) return;
	bHeldLaid = false;
	if (!Holder())
	{
		Mesh->SetSimulatePhysics(true);
		Mesh->WakeAllRigidBodies();
	}
	OnRep_Look();
}

void ADIRecoveryPiece::HostSetHealth(float H)
{
	if (!HasAuthority() || FMath::IsNearlyEqual(H, PieceHealth, 0.02f)) return;
	PieceHealth = H;
	OnRep_Look();
}

void ADIRecoveryPiece::OnRep_Look()
{
	Built = NAME_None;
	BuildShape();
}

void ADIRecoveryPiece::BuildShape()
{
	const FName K = Kind();
	if (!Mesh || K.IsNone()) return;
	// (Redrawn only when it changes: a plank that cracks goes darker.)
	const FName Key(*FString::Printf(TEXT("%s_%d"), *K.ToString(), PieceHealth > 0.f ? 1 : 0));
	if (Built == Key) return;
	Built = Key;
	// Its real model (Tools/tools/blender_hand_tools.py, /Game/Tools/SM_<Kind>: the shovel, the plank and
	// a broken one, the strap and block, the kinetic rope), its own material, size and collision. (The
	// plank's is the sim's size.)
	const bool bBrokenPlank = K == FName(TEXT("plank")) && PieceHealth <= 0.f;
	if (UStaticMesh* Model = ModelOf(bBrokenPlank ? FName(TEXT("plankBroken")) : K))
	{
		Mesh->SetStaticMesh(Model);
		Mesh->EmptyOverrideMaterials();
		Mesh->SetWorldScale3D(FVector::OneVector);
		Look = nullptr;
		if (HasAuthority() && Mesh->IsSimulatingPhysics()) Mesh->SetMassOverrideInKg(NAME_None, FMath::Max(0.5f, Mass()), true);
		return;
	}
	const UDIRecoverySubsystem* R = UDIRecoverySubsystem::Get(this);
	const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* Shape = Cube;
	FVector Size(20.f, 20.f, 20.f);
	FLinearColor Colour(0.3f, 0.3f, 0.3f);
	DeadIronSim::EKit Kit;
	if (UDIRecoverySubsystem::KindOfItem(K, Kit))
		switch (Kit)
		{
		case DeadIronSim::EKit::Plank:
		{
			// Dead Iron's plank, its own size (CONFIG.kit.plank), along its length as a truck's heading.
			const auto& P = R ? R->KitTuning().Plank : DeadIronSim::KitTuning().Plank;
			Size = FVector(P.Length * 100.0, P.Width * 100.0, P.Thick * 100.0);
			Colour = PieceHealth > 0.f ? FLinearColor(0.42f, 0.27f, 0.12f) : FLinearColor(0.18f, 0.12f, 0.06f);
			break;
		}
		case DeadIronSim::EKit::Shovel:
			Size = FVector(115.f, 22.f, 5.f);
			Colour = FLinearColor(0.32f, 0.3f, 0.26f);
			break;
		case DeadIronSim::EKit::Strap:
			Shape = Cyl;
			Size = FVector(28.f, 28.f, 9.f);
			Colour = FLinearColor(0.85f, 0.7f, 0.05f);
			break;
		case DeadIronSim::EKit::Rope:
			Shape = Cyl;
			Size = FVector(42.f, 42.f, 16.f);
			Colour = FLinearColor(0.8f, 0.32f, 0.05f);
			break;
		}
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Shape)) Mesh->SetStaticMesh(M);
	Mesh->SetWorldScale3D(Size / 100.f);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		if (!Look) Look = UMaterialInstanceDynamic::Create(Base, this);
		Look->SetVectorParameterValue(TEXT("Color"), Colour);
		Mesh->SetMaterial(0, Look);
	}
	if (HasAuthority() && Mesh->IsSimulatingPhysics()) Mesh->SetMassOverrideInKg(NAME_None, FMath::Max(0.5f, Mass()), true);
}
