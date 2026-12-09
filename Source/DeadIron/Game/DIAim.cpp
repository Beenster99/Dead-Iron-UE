#include "Game/DIAim.h"

#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"

namespace DIAim
{
bool Hit(const AActor* A, const FVector& Eye, const FVector& Dir, float MaxCm, float PadCm, float& OutCm)
{
	if (!A) return false;
	bool bAny = false;
	float Best = MaxCm;
	TInlineComponentArray<UPrimitiveComponent*> Prims(A);
	for (const UPrimitiveComponent* C : Prims)
	{
		if (!C || !C->IsRegistered() || !C->IsVisible()) continue;
		// The mesh's own box (its local bounds), and the line in the mesh's frame.
		const FBox Local = C->CalcBounds(FTransform::Identity).GetBox();
		if (!Local.IsValid) continue;
		const FTransform& T = C->GetComponentTransform();
		const FVector S = T.GetScale3D().GetAbs();
		const FVector Pad(PadCm / FMath::Max(S.X, 0.01), PadCm / FMath::Max(S.Y, 0.01), PadCm / FMath::Max(S.Z, 0.01));
		const FBox Box(Local.Min - Pad, Local.Max + Pad);
		const FVector From = T.InverseTransformPosition(Eye);
		const FVector To = T.InverseTransformPosition(Eye + Dir * Best);
		// The slab test along From..To (0..1 of Best).
		const FVector D = To - From;
		double T0 = 0.0, T1 = 1.0;
		bool bMiss = false;
		for (int32 Ax = 0; Ax < 3 && !bMiss; ++Ax)
		{
			const double O = From[Ax], V = D[Ax], Lo = Box.Min[Ax], Hi = Box.Max[Ax];
			if (FMath::Abs(V) < 1e-9)
			{
				if (O < Lo || O > Hi) bMiss = true;
				continue;
			}
			double A0 = (Lo - O) / V, A1 = (Hi - O) / V;
			if (A0 > A1) Swap(A0, A1);
			T0 = FMath::Max(T0, A0);
			T1 = FMath::Min(T1, A1);
			if (T0 > T1) bMiss = true;
		}
		if (bMiss) continue;
		const float Cm = float(T0 * Best);
		if (Cm < Best)
		{
			Best = Cm;
			bAny = true;
		}
	}
	if (bAny) OutCm = Best;
	return bAny;
}
} // namespace DIAim
