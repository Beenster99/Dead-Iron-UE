#include "Physics/DIPhysics.h"

#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodySetup.h"
#include "Sim/Physics/PhysicsData.h"
#include "Sim/Vehicle/SimJson.h"

namespace DIPhysics
{
const DeadIronPhysics::Table& Table()
{
	static DeadIronPhysics::Table T;
	static bool bRead = false;
	if (bRead) return T;
	bRead = true;
	for (const TCHAR* File : {TEXT("materials.json"), TEXT("ropes.json")})
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Physics") / File);
		DeadIronSim::Json J;
		std::string Err;
		const bool bMats = FCString::Strcmp(File, TEXT("materials.json")) == 0;
		if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) ||
			!(bMats ? DeadIronPhysics::ReadMaterials(J, T, &Err) : DeadIronPhysics::ReadRopes(J, T, &Err)))
		{
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] physics: can't read %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str()));
		}
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] physics: %d materials, %d ropes"), int32(T.Materials.size()), int32(T.Ropes.size()));
	return T;
}

const DeadIronPhysics::Rope* Rope(FName Name) { return Table().FindRope(TCHAR_TO_UTF8(*Name.ToString())); }

UPhysicalMaterial* Material(FName Name)
{
	static TMap<FName, TObjectPtr<UPhysicalMaterial>> Made;
	if (TObjectPtr<UPhysicalMaterial>* Found = Made.Find(Name)) return *Found;
	const DeadIronPhysics::Material* M = Table().FindMaterial(TCHAR_TO_UTF8(*Name.ToString()));
	if (!M && Name != FName(TEXT("steel"))) return Material(TEXT("steel"));
	UPhysicalMaterial* P = NewObject<UPhysicalMaterial>(GetTransientPackage(), *FString::Printf(TEXT("PM_DI_%s"), *Name.ToString()));
	if (M)
	{
		P->Friction = float(M->Friction);
		P->StaticFriction = float(M->Static);
		P->Restitution = float(M->Bounce);
		// (Two things touching: their frictions and bounces averaged, Chaos's default, said so it stays so.)
		P->FrictionCombineMode = EFrictionCombineMode::Average;
		P->RestitutionCombineMode = EFrictionCombineMode::Average;
	}
	// (Kept for the game's life: every loose thing points at these.)
	P->AddToRoot();
	Made.Add(Name, P);
	return P;
}

bool CanSimulate(const UPrimitiveComponent* C)
{
	if (!C) return false;
	const UStaticMeshComponent* S = Cast<UStaticMeshComponent>(C);
	if (!S) return true;   // (shapes: spheres, boxes, capsules)
	const UStaticMesh* M = S->GetStaticMesh();
	const UBodySetup* B = M ? M->GetBodySetup() : nullptr;
	if (!B) return false;
	if (B->CollisionTraceFlag == CTF_UseComplexAsSimple) return false;
	return B->AggGeom.GetElementCount() > 0;
}

void MakeBody(UPrimitiveComponent* C, const FBody& B)
{
	if (!C) return;
	C->SetPhysMaterialOverride(Material(B.Material));
	C->SetMassOverrideInKg(NAME_None, FMath::Max(0.05f, B.Kg), true);
	// Air and a little give at the contacts: a thing set rolling slows as a real one does, and it settles
	// instead of chattering on a concrete floor.
	C->SetLinearDamping(0.05f);
	C->SetAngularDamping(0.25f);
	C->BodyInstance.bUseCCD = B.bCCD;
	C->BodyInstance.bStartAwake = !B.bStartAsleep;
	C->SetNotifyRigidBodyCollision(true);
}
}
