// Mud stuck on walls, posts and buildings (DIMudStuck.h).
#include "Mud/DIMudStuck.h"

#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Vehicle/DITruck.h"
#include "Weather/DIWeather.h"

using namespace DeadIronSim;

namespace
{
const TCHAR* MaterialPackage = TEXT("/Game/Mud/M_MudStuck");
const TCHAR* MaterialPath = TEXT("/Game/Mud/M_MudStuck.M_MudStuck");
V3 ToV3(const FVector& V) { return V3(V.X, V.Y, V.Z); }
FVector ToVec(const V3& V) { return FVector(V.x, V.y, V.z); }
// (The decal's box: past its streak's start by its tail, past its blob by flecks' reach; this wide each way.)
constexpr double FleckReach = 1.6;
constexpr double DepthCm = 4.0;

bool IsGround(const UPrimitiveComponent* C, const AActor* A)
{
	static const FName Estate(TEXT("DIEstateGround"));
	if (C && C->ComponentHasTag(Estate)) return true;
	if (A && A->ActorHasTag(Estate)) return true;
	// (Unreal's own terrain, the water/terrain thread's Landscape; by name: no Landscape module here.)
	return A && A->GetClass()->GetName().Contains(TEXT("Landscape"));
}
} // namespace

void FDIMudStuck::Start(AActor* InOwner)
{
	Owner = InOwner;
	Material.Reset(FPackageName::DoesPackageExist(MaterialPackage)
		? LoadObject<UMaterialInterface>(nullptr, MaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet)
		: nullptr);
	if (!Material.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[DeadIron] mud: no /Game/Mud/M_MudStuck (run Tools/ue_build_mud.py): no mud sticks to walls and posts"));
	}
}

void FDIMudStuck::Strike(UWorld* World, const FVector& At, const FVector& Vel, int32 Kind, double SizeCm)
{
	AActor* Own = Owner.Get();
	if (!World || !Own || !Material.IsValid()) return;
	if (TraceBudget < 1.0)
	{
		++Missed;
		return;
	}
	TraceBudget -= 1.0;
	// What it struck: the GPU's ray met a face here, along its way. (A short trace either side of the point: the
	// ray tracing scene and the collision are near enough the same shapes.)
	const FVector Dir = Vel.GetSafeNormal(1e-3, FVector::DownVector);
	FCollisionQueryParams Params(FName(TEXT("DIMudStuck")), true, Own);
	Params.bReturnPhysicalMaterial = false;
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, At - Dir * 25.0, At + Dir * 25.0, ECC_Visibility, Params))
	{
		++SkippedOther;
		return;
	}
	UPrimitiveComponent* C = Hit.GetComponent();
	AActor* A = Hit.GetActor();
	// Not the ground (it is mud already; the ruts and wet tracks are the ground's), not a truck (her coat takes it;
	// a truck past the eight with a coat takes none rather than decals that would slide off as she moves), and never
	// a person (the person: "we do not expect mud to land on avatars").
	if (!C || IsGround(C, A))
	{
		++SkippedGround;
		return;
	}
	if ((A && (A->IsA<ADITruck>() || A->IsA<APawn>())) || (A && A->GetOwner() && A->GetOwner()->IsA<ADITruck>()))
	{
		++SkippedOther;
		return;
	}
	FMudStrike S;
	S.At = ToV3(Hit.ImpactPoint);
	S.Normal = ToV3(Hit.ImpactNormal.GetSafeNormal(1e-3, -Dir));
	// (Its velocity relative to the face: walls and posts stand still; a shed door swinging, near enough.)
	S.VelRel = ToV3(Vel);
	S.SizeCm = SizeCm;
	S.Kind = Kind <= 0 ? EMudBit::Clod : (Kind == 1 ? EMudBit::Glob : EMudBit::Spray);
	S.Surface = uint64(C->GetUniqueID());
	S.Wet = 0.9;
	// Open to the sky (the rain washes it): nothing over it within 40 m. (At most 60 of these a second: the rest
	// take the last answer near by.)
	S.bOpen = true;
	if (OpenBudget >= 1.0)
	{
		OpenBudget -= 1.0;
		FHitResult Over;
		const FVector From = Hit.ImpactPoint + Hit.ImpactNormal * 5.0;
		S.bOpen = !World->LineTraceSingleByChannel(Over, From, From + FVector(0, 0, 4000.0), ECC_Visibility, Params);
	}
	else
		for (const FMudSplat& K : Model.Splats())
			if (K.Surface == S.Surface)
			{
				S.bOpen = K.bOpen;
				break;
			}
	Surfaces.Add(S.Surface, C);
	Model.Add(S);
}

void FDIMudStuck::Place(UDecalComponent* D, const FMudSplat& S) const
{
	// Its box: from its tail's start (At, less its tail) to past its blob (by the flecks' reach), as wide as its
	// flecks reach either side. Local X into the face; the decal's U runs along its Z (Unreal's DeferredDecal: UV
	// from the box's z and y), so Z goes along the streak, its start at U 0 and its blob toward U 1.
	const FVector N = ToVec(S.Normal);
	const FVector Along = ToVec(S.Along);
	const double HalfW = FleckReach * S.BlotCm;
	const double Total = S.TailCm + S.LengthCm + FleckReach * S.BlotCm;
	const FVector Start = ToVec(S.At) - Along * S.TailCm;
	const FVector Mid = Start + Along * (Total * 0.5);
	D->SetWorldLocationAndRotation(Mid, FRotationMatrix::MakeFromXZ(-N, Along).Rotator());
	D->DecalSize = FVector(DepthCm, HalfW, Total * 0.5);
	D->MarkRenderStateDirty();
}

void FDIMudStuck::Look(UDecalComponent* D, const FMudSplat& S) const
{
	// (Its look to M_MudStuck through the decal's colour: R thick, G wet, B its own seed, A its length over its
	// width, for Tools/mud/stuck.hlsl's shape. The box's own size is set by Place.)
	const double HalfW = FleckReach * S.BlotCm;
	const double HalfL = (S.TailCm + S.LengthCm + FleckReach * S.BlotCm) * 0.5;
	D->SetDecalColor(FLinearColor(float(S.Thick), float(S.Wet), float(S.Seed), float(FMath::Max(1.0, HalfL / FMath::Max(0.1, HalfW)))));
}

void FDIMudStuck::Tick(UWorld* World, double Dt)
{
	AActor* Own = Owner.Get();
	if (!World || !Own || !Material.IsValid() || Dt <= 0) return;
	TraceBudget = FMath::Min(TraceBudget + 400.0 * Dt, 40.0);
	OpenBudget = FMath::Min(OpenBudget + 60.0 * Dt, 10.0);
	double Rain = 0.0, Drying = 1.0;
	if (const ADIWeather* Wx = ADIWeather::Get(World))
	{
		Rain = FMath::Clamp(double(Wx->GetNow().Rain), 0.0, 1.0);
		// (Drying: slower at night and in the wet, faster in the sun.)
		Drying = FMath::Clamp(0.4 + 0.8 * Wx->GetDayLight() - Rain, 0.1, 1.5);
	}
	Model.Step(Dt, Rain, Drying);

	for (const int32 Id : Model.TakeRemoved())
	{
		TWeakObjectPtr<UDecalComponent> D;
		if (Decals.RemoveAndCopyValue(Id, D) && D.IsValid()) D->DestroyComponent();
	}
	for (const int32 Id : Model.TakeDirty())
	{
		const FMudSplat* S = Model.Find(Id);
		if (!S) continue;
		TWeakObjectPtr<UDecalComponent>& Have = Decals.FindOrAdd(Id);
		UDecalComponent* D = Have.Get();
		if (!D)
		{
			D = NewObject<UDecalComponent>(Own);
			D->SetDecalMaterial(Material.Get());
			D->SetFadeScreenSize(0.002f); // (far off, a few pixels: not drawn)
			D->SortOrder = 1;
			// (Moving things carry theirs: a shed door, a gate.)
			UPrimitiveComponent* On = Surfaces.FindRef(S->Surface).Get();
			if (On && On->Mobility == EComponentMobility::Movable)
				D->SetupAttachment(On);
			else
				D->SetupAttachment(Own->GetRootComponent());
			D->RegisterComponent();
			Have = D;
		}
		Place(D, *S);
		Look(D, *S);
	}
}

void FDIMudStuck::Clear()
{
	Model.Clear();
	Model.TakeRemoved();
	for (auto& It : Decals)
		if (It.Value.IsValid()) It.Value->DestroyComponent();
	Decals.Reset();
	Surfaces.Reset();
}

FString FDIMudStuck::Describe() const
{
	return FString::Printf(TEXT("stuck on walls and posts: %d decals (%d struck, %d thickened, %d ground, %d skipped, %d over budget)%s"), Decals.Num(),
		Model.Added(), Model.Merged(), SkippedGround, SkippedOther, Missed, Material.IsValid() ? TEXT("") : TEXT(", NO M_MudStuck"));
}
