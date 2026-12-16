// Mud stuck on walls, posts and buildings (DIMudStuck.h).
#include "Mud/DIMudStuck.h"

#include "DeadIron.h"

#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
	// Not the ground (it is mud already; the ruts and wet tracks are the ground's), and never a person (the
	// person: "we do not expect mud to land on avatars").
	if (!C || IsGround(C, A))
	{
		++SkippedGround;
		return;
	}
	// (A truck's parts have no collision of their own (her boxes stand for them): what the trace meets on her is
	// a box, not her face. Her own streaks come by StrikeTruck instead, from the face the GPU met.)
	if (A && (A->IsA<APawn>() || (A->GetOwner() && A->GetOwner()->IsA<ADITruck>())))
	{
		++SkippedOther;
		return;
	}
	FMudStrike S;
	S.Kind = Kind <= 0 ? EMudBit::Clod : (Kind == 1 ? EMudBit::Glob : EMudBit::Spray);
	S.SizeCm = SizeCm;
	S.Surface = uint64(C->GetUniqueID());
	S.Wet = 0.9;
	S.At = ToV3(Hit.ImpactPoint);
	S.Normal = ToV3(Hit.ImpactNormal.GetSafeNormal(1e-3, -Dir));
	// (Its velocity relative to the face: walls and posts stand still; a shed door swinging, near enough.)
	S.VelRel = ToV3(Vel);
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

void FDIMudStuck::StrikeTruck(ADITruck* Truck, const FVector& At, const FVector& Normal, const FVector& Vel, const FVector& TruckVel, int32 Kind, double SizeCm)
{
	if (!Truck || !Material.IsValid()) return;
	// On a truck (0.17.0, the person: the coat's blots were "far too low def and they do not streak given the
	// velocity and direction in which they hit the body"): its streak drawn as a splat of its own on the part it
	// struck, carried with her, so its shape (a blob where it stopped, a tail tapering and fraying back to where it
	// struck) is drawn at the screen's own detail, not her coat's few-cm texels. Her coat keeps the film and the
	// packed mud. The part: the smallest of hers whose bounds hold the point (her parts have no collision of their
	// own to trace); not her wheels (their coat turns with them), not inside her cab; only some in her engine bay.
	UStaticMeshComponent* Best = nullptr;
	double BestVolume = 1e30;
	TArray<UStaticMeshComponent*> Meshes;
	Truck->GetComponents<UStaticMeshComponent>(Meshes);
	for (UStaticMeshComponent* C : Meshes)
	{
		if (!C || !C->IsVisible() || !C->GetStaticMesh() || Truck->IsWheelMesh(C)) continue;
		const FBox B = C->Bounds.GetBox().ExpandBy(3.0);
		if (!B.IsInside(At)) continue;
		const double V = B.GetVolume();
		if (V < BestVolume) BestVolume = V, Best = C;
	}
	if (!Best)
	{
		++SkippedOther;
		return;
	}
	if (Best->ComponentHasTag(FName(TEXT("DIMudCab"))) || (Best->ComponentHasTag(FName(TEXT("DIMudBay"))) && FMath::FRand() > 0.3f))
	{
		++SkippedOther;
		return;
	}
	FMudStrike S;
	S.Kind = Kind <= 0 ? EMudBit::Clod : (Kind == 1 ? EMudBit::Glob : EMudBit::Spray);
	S.SizeCm = SizeCm;
	S.Surface = uint64(Best->GetUniqueID());
	S.Wet = 0.9;
	// Its velocity relative to her (her own speed taken off), all in the struck part's own frame, which moves
	// with her: a splat stays where it struck as she drives on.
	// (Without its scale: her parts are scaled meshes, and a splat's sums are in cm.)
	FTransform Part = Best->GetComponentTransform();
	Part.SetScale3D(FVector::OneVector);
	S.At = ToV3(Part.InverseTransformPosition(At));
	S.Normal = ToV3(Part.InverseTransformVectorNoScale(Normal.GetSafeNormal(1e-3, FVector::UpVector)));
	S.VelRel = ToV3(Part.InverseTransformVectorNoScale(Vel - TruckVel));
	S.Truck = uint64(Truck->GetUniqueID());
	S.HeightM = Truck->DesignFrame().InverseTransformPosition(At).Z / 100.0;
	// (Her bands' washing takes it off in the rain and fords, as her coat's: not the sky's.)
	S.bOpen = false;
	++OnTrucks;
	Surfaces.Add(S.Surface, Best);
	Model.Add(S);
}

void FDIMudStuck::StrikeFan(ADITruck* Truck, const FDIDrawnWheel& Wheel, int32 WheelNo, double LoX, double HiX, int32 Kind, double SizeCm)
{
	USceneComponent* Root = Truck ? Truck->GetRootComponent() : nullptr;
	UPrimitiveComponent* RootP = Cast<UPrimitiveComponent>(Root);
	if (!Truck || !RootP || !Material.IsValid() || Wheel.Radius <= 0.f) return;
	// Her design frame: X across her, Y along, Z up (Vehicle/DITruckFrame).
	const FTransform F = Truck->DesignFrame();
	const FVector Hub = F.InverseTransformPosition(Wheel.Hub);
	const double R = Wheel.Radius * 100.0;
	// Her side beside the wheel, looking out: the side of her it is on (her coat box only bounds the panel search).
	const double Out = Hub.X >= 0.5 * (LoX + HiX) * 100.0 ? 1.0 : -1.0;
	const double SideX = (Out > 0 ? HiX : LoX) * 100.0;
	// Back, the way the tread throws (behind her rolling forward, ahead of her rolling back), and up.
	FVector Fwd = F.InverseTransformVectorNoScale(Wheel.Forward);
	Fwd.X = 0.0;
	Fwd = Fwd.GetSafeNormal(1e-3, FVector(0, 1, 0));
	const FVector Back = Fwd * (Wheel.Spin >= 0.f ? -1.0 : 1.0);
	const FVector Up(0, 0, 1);
	// Its way out from the hub: low behind to steep up and back, never straight up (the person, 15 Dec: "no
	// splashes should be vertical ... a lot more variation ... more unpredictable"): 8-55 degrees up from straight
	// back, more of them low; from near the tyre's edge out to 2.2 radii, and each start scattered (below), so they
	// don't all ray out from one point like a drawn fan.
	const double Theta = FMath::DegreesToRadians(FMath::Lerp(8.0, 55.0, FMath::Pow(FMath::FRand(), 1.3)));
	const FVector Dir = (Back * FMath::Cos(Theta) + Up * FMath::Sin(Theta)).GetSafeNormal();
	const double R0 = R * FMath::Lerp(1.02, 2.2, FMath::Pow(FMath::FRand(), 1.5));
	FVector At = Hub + Dir * R0 + Back * FMath::FRandRange(-12.0, 25.0) + Up * FMath::FRandRange(-10.0, 15.0);
	if (At.Z < 3.0) return;
	// (Its plane: the panels actually there along its line, looked for near its start (8 cm out) and near its end
	// (35 cm out): at each, her outermost part whose bounds hold that point along and up (a wing, the bed's side, a
	// locker, her shell), not her coat box, whose face is set by her wheels and mirrors, wider than her body. A line
	// crossing from her wing onto her bed's side (6 cm apart on the Gunner) is drawn on both: its decal set between
	// them, deep enough to reach each. Nothing of hers at either: no streak, not one hanging in the air.)
	TArray<UStaticMeshComponent*> Meshes;
	Truck->GetComponents<UStaticMeshComponent>(Meshes);
	const FTransform ToDesign = F.Inverse();
	auto PanelAt = [&](const FVector& Probe, FString& What)
	{
		double Best = -1e30;
		for (UStaticMeshComponent* C : Meshes)
		{
			if (!C || !C->IsVisible() || !C->GetStaticMesh() || Truck->IsWheelMesh(C)) continue;
			if (C->ComponentHasTag(FName(TEXT("DIMudCab")))) continue;
			// (Its pieces' boxes where it has them (Data/Vehicles/<kind>/collision.json: a wing's side, its top, a
			// door's skin, each its own box), else its whole bounds: a wing's bounds reach out over the door behind it,
			// and a fan laid at the wing's face there met nothing.)
			TArray<FBox, TInlineAllocator<16>> Boxes;
			TArray<UBoxComponent*> Pieces;
			Truck->PieceBoxes(C, Pieces);
			for (const UBoxComponent* P : Pieces)
				if (P)
				{
					const FVector E = P->GetUnscaledBoxExtent();
					Boxes.Add(FBox(-E, E).TransformBy(P->GetComponentTransform() * ToDesign));
				}
			if (Boxes.IsEmpty()) Boxes.Add(C->GetStaticMesh()->GetBoundingBox().TransformBy(C->GetComponentTransform() * ToDesign));
			for (const FBox& B : Boxes)
			{
				if (Probe.Y < B.Min.Y - 2.0 || Probe.Y > B.Max.Y + 2.0 || Probe.Z < B.Min.Z - 2.0 || Probe.Z > B.Max.Z + 2.0) continue;
				const double Face = Out > 0 ? B.Max.X : -B.Min.X;
				// (On her side of her middle, and not past her coat box: a part reaching past the tyre is a step or
				// a mirror arm, not a panel.)
				if (Face <= 0.0 || Face > FMath::Abs(SideX)) continue;
				if (Face > Best) Best = Face, What = C->GetName();
			}
		}
		return Best;
	};
	FString NearWhat, FarWhat;
	const double Near = PanelAt(At + Dir * 8.0, NearWhat), Far = PanelAt(At + Dir * 35.0, FarWhat);
	FIntPoint& Tally = FansByWheel.FindOrAdd(WheelNo);
	// (For the log: a wheel's first few, where they went and on what.)
	if (Tally.X + Tally.Y < 3)
	{
		UE_LOG(LogDeadIron, Display, TEXT("mud fan: wheel %d hub %s spin %.1f, out %.0f, way %s, at %s; near %.1f %s, far %.1f %s"), WheelNo,
			*Hub.ToCompactString(), Wheel.Spin, Out, *Dir.ToCompactString(), *At.ToCompactString(), Near, *NearWhat, Far, *FarWhat);
	}
	if (Near < 0.0 && Far < 0.0)
	{
		++SkippedOther;
		++Tally.Y;
		return;
	}
	// (A far face well inside the near one (the bonnet's middle beyond the wing) is not on her side: the near only.)
	const double Hi = FMath::Max(Near, Far);
	const double Lo = (Near < 0.0 || Far < 0.0 || Hi - FMath::Min(Near, Far) > 10.0) ? Hi : FMath::Min(Near, Far);
	// (Its box from 3 cm out past the outer face in to 10 cm inside it: part bounds stand for her panels, and the
	// panel there may sit inboard of the part's widest point: the Gunner's door skin behind her front wing's bounds,
	// 9 cm in; her rear wing 2.6 cm inside her shell. Where a nearer part's own face is further in than that (her
	// door found at its own bounds), 12 cm past that: its bounds stand out by its handle and hinges (1.5 and 4 cm past
	// missed her door's skin). What lies further in faces another way (her dash's top), and M_MudStuck draws only on
	// faces looking out the way its box was laid. 0.17.0.)
	const double OuterX = Hi + 3.0, InnerX = FMath::Min(Lo - 12.0, Hi - 10.0);
	At.X = Out * 0.5 * (OuterX + InnerX);
	// As fast along her as the tread threw it: what slides it on (MudStreak), less what the air and her face took.
	const double TreadMs = FMath::Abs(Wheel.Spin) * Wheel.Radius;
	// (At least 35 cm of streak: a blob of a wheel's mud thrown up her side slides on; the slide's own sums, solved
	// for its speed. Not past the longest.)
	const EMudBit Bit = Kind <= 0 ? EMudBit::Clod : (Kind == 1 ? EMudBit::Glob : EMudBit::Spray);
	const double Share = Bit == EMudBit::Clod ? MudStreakConfig::ClodShare : (Bit == EMudBit::Glob ? MudStreakConfig::GlobShare : MudStreakConfig::SprayShare);
	// (Each its own: at least 8-35 cm, 40-130% of the tread's speed; it slides its own way, up to 18 degrees off
	// the line out from the hub, so they cross and wander rather than ray out like a drawing.)
	const double LeastCm = FMath::Lerp(8.0, 35.0, FMath::FRand());
	const double LeastMs = FMath::Sqrt(LeastCm / (MudStreakConfig::Slide * Share) + MudStreakConfig::FromMs * MudStreakConfig::FromMs);
	const double AlongMs = FMath::Clamp(FMath::Max(TreadMs * FMath::Lerp(0.4, 1.3, FMath::FRand()), LeastMs), 0.0, 14.0);
	const double Turn = FMath::DegreesToRadians(FMath::FRandRange(-18.0, 18.0));
	const double SlideTheta = FMath::Min(Theta + Turn, FMath::DegreesToRadians(75.0));
	const FVector SlideDir = (Back * FMath::Cos(SlideTheta) + Up * FMath::Sin(SlideTheta)).GetSafeNormal();
	FMudStrike S;
	S.Kind = Bit;
	S.SizeCm = SizeCm * 0.5;
	// (Its blob 1.5-3.5 cm in radius (1-2 cm spray), whatever the bit's size: seen from a few metres, not a pixel or
	// two wide (the person: "1 pixel is not enough for a streak"), but a drop at the end of a line, not a blot with
	// a run under it. Its tail tapers back from it to a point in M_MudStuck.)
	// (Sizes spread wide, most small: 0.8-2.5 cm spray, 1-5 cm clods and globs.)
	const double SizeT = FMath::Square(FMath::FRand());
	S.BlotCm = Bit == EMudBit::Spray ? FMath::Lerp(0.8, 2.5, SizeT) : FMath::Lerp(1.0, 5.0, SizeT);
	S.bFan = true;
	// (Some start in their blob and run on thinning (the person: "they dont all end in a blob, some can start in
	// a blob"): a lump that struck and smeared on, against a drop that slid and gathered.)
	S.bBlobFirst = FMath::FRand() < 0.4;
	S.Wheel = WheelNo;
	S.Surface = uint64(RootP->GetUniqueID());
	S.Wet = 0.9;
	// (Kept in her root's frame, unscaled: the frame's sums as hers, put through her design frame to her root's.)
	FTransform RootT = RootP->GetComponentTransform();
	RootT.SetScale3D(FVector::OneVector);
	const FVector AtW = F.TransformPosition(At);
	const FVector NW = F.TransformVectorNoScale(FVector(Out, 0, 0));
	const FVector VW = F.TransformVectorNoScale(SlideDir * AlongMs * 100.0 - FVector(Out, 0, 0) * 150.0);
	S.At = ToV3(RootT.InverseTransformPosition(AtW));
	S.Normal = ToV3(RootT.InverseTransformVectorNoScale(NW));
	S.VelRel = ToV3(RootT.InverseTransformVectorNoScale(VW));
	S.Truck = uint64(Truck->GetUniqueID());
	S.HeightM = At.Z / 100.0;
	// (Out 3 cm past the outer face, in 10 past it (or 12 past an inner one): 9 cm each way of the coat box's
	// face wrapped a rail and the panel above it as one sheet in round 1; the planes now sit at her parts.)
	S.DepthCm = 0.5 * (OuterX - InnerX);
	S.bOpen = false;
	++OnTrucks;
	++Fans;
	Surfaces.Add(S.Surface, RootP);
	// (Laid, not too close to another of that wheel's.)
	if (Model.Add(S) != 0) ++Tally.X;
	if (!FanWheelY.Contains(WheelNo)) FanWheelY.Add(WheelNo, int32(FMath::RoundToInt(Hub.Y)));
}

void FDIMudStuck::Place(UDecalComponent* D, const FMudSplat& S) const
{
	// Its box: from its tail's start (At, less its tail) to past its blob (by the flecks' reach), as wide as its
	// flecks reach either side. Local X into the face; the decal's U runs along its Z (Unreal's DeferredDecal: UV
	// from the box's z and y), so Z goes along the streak, its start at U 0 and its blob toward U 1.
	FVector N = ToVec(S.Normal);
	FVector Along = ToVec(S.Along);
	FVector At = ToVec(S.At);
	// (On a truck its place is kept in the struck part's own frame, without its scale: put in the world by where the
	// part is now, the decal attached to it with its own scale, so the part's scale doesn't stretch it.)
	if (S.Truck)
		if (const USceneComponent* P = Surfaces.FindRef(S.Surface).Get())
		{
			FTransform Part = P->GetComponentTransform();
			Part.SetScale3D(FVector::OneVector);
			At = Part.TransformPosition(At);
			N = Part.TransformVectorNoScale(N);
			Along = Part.TransformVectorNoScale(Along);
		}
	const double HalfW = FleckReach * S.BlotCm;
	const double Total = S.TailCm + S.LengthCm + FleckReach * S.BlotCm;
	// (Its blob first: the same shape turned end for end along the streak, its blob where it struck and its tail
	// running on the way it went.)
	if (S.bBlobFirst)
	{
		const FVector Mid = At + Along * (S.LengthCm + S.TailCm - Total * 0.5);
		D->SetWorldLocationAndRotation(Mid, FRotationMatrix::MakeFromXZ(-N, -Along).Rotator());
	}
	else
	{
		const FVector Start = At - Along * S.TailCm;
		const FVector Mid = Start + Along * (Total * 0.5);
		D->SetWorldLocationAndRotation(Mid, FRotationMatrix::MakeFromXZ(-N, Along).Rotator());
	}
	// (On a truck only a cm and a half deep each way: her panels are thin, and deeper it showed through them.)
	D->DecalSize = FVector(S.DepthCm > 0.0 ? S.DepthCm : (S.Truck ? 1.5 : DepthCm), HalfW, Total * 0.5);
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
	TraceBudget = FMath::Min(TraceBudget + 900.0 * Dt, 90.0);
	OpenBudget = FMath::Min(OpenBudget + 60.0 * Dt, 10.0);
	double Rain = 0.0, Drying = 1.0;
	if (const ADIWeather* Wx = ADIWeather::Get(World))
	{
		Rain = FMath::Clamp(double(Wx->GetNow().Rain), 0.0, 1.0);
		// (Drying: slower at night and in the wet, faster in the sun.)
		Drying = FMath::Clamp(0.4 + 0.8 * Wx->GetDayLight() - Rain, 0.1, 1.5);
	}
	Model.Step(Dt, Rain, Drying);
	// (Each second: a truck's splats whose part went (taken off, her sent away) go with it; their decals would
	// otherwise be left hanging in the air where she was.)
	SweepClock += Dt;
	if (SweepClock >= 1.0)
	{
		SweepClock = 0.0;
		TArray<int32> Gone;
		for (const FMudSplat& K : Model.Splats())
			if (K.Truck && !Surfaces.FindRef(K.Surface).IsValid()) Gone.Add(K.Id);
		for (const int32 Id : Gone) Model.WashSplat(Id, 0.0);
	}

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
			// (Moving things carry theirs: a truck's part, a shed door, a gate.)
			UPrimitiveComponent* On = Surfaces.FindRef(S->Surface).Get();
			if (S->Truck && !On)
			{
				// (Her part went: taken off or her gone. Its splat with it.)
				Model.WashSplat(Id, 0.0);
				Decals.Remove(Id);
				continue;
			}
			D = NewObject<UDecalComponent>(Own);
			D->SetUsingAbsoluteScale(true);
			D->SetDecalMaterial(Material.Get());
			D->SetFadeScreenSize(0.002f); // (far off, a few pixels: not drawn)
			D->SortOrder = 1;
			// (A truck's go on her root, not the part: her parts are scaled meshes, some mirrored (a locker at
			// scale 1,-1,1), and a decal under a mirrored part drew its whole box solid. Her root is unscaled.)
			if (S->Truck && On->GetOwner() && On->GetOwner()->GetRootComponent())
				D->SetupAttachment(On->GetOwner()->GetRootComponent());
			else if (On && On->Mobility == EComponentMobility::Movable)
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

void FDIMudStuck::WashNear(const FVector& At, double RadiusCm, double Keep)
{
	TArray<int32> Hit;
	for (const auto& It : Decals)
	{
		const FMudSplat* S = Model.Find(It.Key);
		if (!S || !S->Truck || !It.Value.IsValid()) continue;
		if (FVector::DistSquared(It.Value->GetComponentLocation(), At) < FMath::Square(RadiusCm + It.Value->DecalSize.Z)) Hit.Add(It.Key);
	}
	for (const int32 Id : Hit) Model.WashSplat(Id, Keep);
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
	int32 OnTrucksNow = 0;
	for (const FMudSplat& K : Model.Splats()) OnTrucksNow += K.Truck ? 1 : 0;
	FString ByWheel;
	for (const auto& It : FansByWheel)
		ByWheel += FString::Printf(TEXT(" w%d (Y %d cm) %d laid/%d no panel"), It.Key, FanWheelY.FindRef(It.Key), It.Value.X, It.Value.Y);
	return FString::Printf(TEXT("stuck: fans by wheel:%s; %d decals, %d of them streaks on trucks (%d struck, %d of those on trucks, %d fanned from wheels (%d too close to another, not laid), %d thickened, %d ground, %d skipped, %d over budget)%s"), *ByWheel, Decals.Num(),
		OnTrucksNow, Model.Added(), OnTrucks, Fans, Model.Crowded(), Model.Merged(), SkippedGround, SkippedOther, Missed, Material.IsValid() ? TEXT("") : TEXT(", NO M_MudStuck"));
}
