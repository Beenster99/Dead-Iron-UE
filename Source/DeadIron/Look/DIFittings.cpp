#include "Look/DIFittings.h"

#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"

namespace DIFittings
{
UStaticMesh* Mesh(const TCHAR* Name)
{
	static TMap<FString, TWeakObjectPtr<UStaticMesh>> Loaded;
	static TSet<FString> Told;
	const FString Key(Name);
	if (const TWeakObjectPtr<UStaticMesh>* Have = Loaded.Find(Key))
		if (Have->IsValid()) return Have->Get();
	const FString Path = FString::Printf(TEXT("/Game/Fittings/SM_%s.SM_%s"), Name, Name);
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (M) Loaded.Add(Key, M);
	else if (!Told.Contains(Key))
	{
		Told.Add(Key);
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] fittings: %s isn't imported, nothing drawn there (run Tools/fittings/ue_import_fittings.py)"), *Path);
	}
	return M;
}

FTransform Frame(const UStaticMesh* M)
{
	if (const UStaticMeshSocket* S = M ? M->FindSocket(TEXT("Frame")) : nullptr) return FTransform(S->RelativeRotation, S->RelativeLocation);
	return FTransform::Identity;
}

FTransform Put(const UStaticMesh* M, const FTransform& Want, const FVector& Scale)
{
	// The frame turns the model's axes onto the mesh's (a quarter-turn rotation: each model axis lies along one
	// of the mesh's), so a stretch along a model axis is one along the mesh axis it lies on.
	const FTransform F = Frame(M);
	const FQuat R = F.GetRotation();
	FVector S(1.0);
	for (int32 k = 0; k < 3; k++)
	{
		const FVector A = R.RotateVector(FVector(k == 0 ? 1.0 : 0.0, k == 1 ? 1.0 : 0.0, k == 2 ? 1.0 : 0.0)).GetAbs();
		const int32 j = A.X >= A.Y && A.X >= A.Z ? 0 : (A.Y >= A.Z ? 1 : 2);
		S[j] = Scale[k];
	}
	const FQuat Rot = Want.GetRotation() * R.Inverse();
	const FVector Loc = Want.GetLocation() - Rot.RotateVector(S * F.GetLocation());
	return FTransform(Rot, Loc, S);
}

FVector At(const UStaticMesh* M, FName Socket, const FVector& Else)
{
	const UStaticMeshSocket* S = M ? M->FindSocket(Socket) : nullptr;
	return S ? Frame(M).InverseTransformPosition(S->RelativeLocation) : Else;
}
} // namespace DIFittings
