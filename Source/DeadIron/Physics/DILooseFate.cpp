#include "Physics/DILooseFate.h"

#include "Chaos/SimCallbackObject.h"
#include "Components/PrimitiveComponent.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "Kit/DIKitItem.h"
#include "Misc/Paths.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"
#include "PBDRigidsSolver.h"
#include "Repair/DIRepairSound.h"
#include "Game/DISoundReach.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruckFrame.h"
#include "Water/DIWaterRipples.h"
#include "Water/DIWaterSubsystem.h"
#include "Workshop/DILoosePart.h"

using DeadIronSim::V3;

// The solver's hook for floating: before each substep integrates, every wet thing's push (as the trucks').
class FDILooseFloatCallback
	: public Chaos::TSimCallbackObject<Chaos::FSimCallbackNoInput, Chaos::FSimCallbackNoOutput, Chaos::ESimCallbackOptions::Presimulate>
{
public:
	UDILooseFateSubsystem* Owner = nullptr; // (cleared by the game thread before the subsystem goes)
	virtual void OnPreSimulate_Internal() override
	{
		if (Owner) Owner->PhysicsSubstep(double(GetDeltaTime_Internal()));
	}
};

namespace
{
template <typename TTable, typename TRead>
TTable ReadTable(const TCHAR* File, TRead Read)
{
	TTable T;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Physics") / File);
	DeadIronSim::Json J;
	std::string Err;
	if (!DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), J, &Err) || !Read(J, T, &Err))
	{
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] loose things: can't read %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str()));
	}
	return T;
}

// (A kit id or material as plain text; a part's place goes by DIPartIds::Std, its own spelling.)
std::string Utf8(FName N) { return N.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*N.ToString())); }
std::string PartStd(FName N) { return N.IsNone() ? std::string() : DIPartIds::Std(N); }

// A sound of a few takes (name_0 .. name_N-1 in /Game/Workshop/Sounds) where it happened, on this machine.
void PlayTake(const UObject* Ctx, const TCHAR* Name, int32 Takes, const FVector& At, float Volume)
{
	const FString N = FString::Printf(TEXT("%s_%d"), Name, FMath::RandRange(0, FMath::Max(0, Takes - 1)));
	if (USoundBase* S = DIRepairSound::Load(*N)) DISoundReach::PlayAt(Ctx, S, At, DeadIronSim::EReach::Loud, Volume, FMath::FRandRange(0.94f, 1.06f));
}
} // namespace

const DeadIronPhysics::BreakTable& UDILooseFateSubsystem::Breakage()
{
	static const DeadIronPhysics::BreakTable T = ReadTable<DeadIronPhysics::BreakTable>(TEXT("breakage.json"),
		[](const DeadIronSim::Json& J, DeadIronPhysics::BreakTable& Out, std::string* Why) { return DeadIronPhysics::ReadBreakage(J, Out, Why); });
	return T;
}

const DeadIronPhysics::FloatTable& UDILooseFateSubsystem::Floating()
{
	static const DeadIronPhysics::FloatTable T = ReadTable<DeadIronPhysics::FloatTable>(TEXT("floating.json"),
		[](const DeadIronSim::Json& J, DeadIronPhysics::FloatTable& Out, std::string* Why) { return DeadIronPhysics::ReadFloating(J, Out, Why); });
	return T;
}

UDILooseFateSubsystem* UDILooseFateSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDILooseFateSubsystem>() : nullptr;
}

void UDILooseFateSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Breakage();
	Floating();
}

void UDILooseFateSubsystem::Deinitialize()
{
	if (Callback)
	{
		Callback->Owner = nullptr;
		UWorld* W = GetWorld();
		FPhysScene* Scene = W ? W->GetPhysicsScene() : nullptr;
		Chaos::FPhysicsSolver* Solver = Scene ? Scene->GetSolver() : nullptr;
		if (Solver) Solver->UnregisterAndFreeSimCallbackObject_External(Callback);
		Callback = nullptr;
	}
	{
		FScopeLock Lock(&JobsLock);
		Jobs.Reset();
	}
	Super::Deinitialize();
}

UDILooseFateSubsystem::FWatched* UDILooseFateSubsystem::Find(const UPrimitiveComponent* Body)
{
	for (FWatched& W : List)
		if (W.Body.Get() == Body) return &W;
	return nullptr;
}

void UDILooseFateSubsystem::Watch(UPrimitiveComponent* Body, const FDILooseWhat& What)
{
	if (!Body) return;
	FWatched* W = Find(Body);
	if (!W)
	{
		W = &List.AddDefaulted_GetRef();
		W->Body = Body;
		// (Breakage is the host's: the others' copies are steered onto its, and what broke is replicated.)
		AActor* Owner = Body->GetOwner();
		if (Owner && Owner->HasAuthority()) Body->OnComponentHit.AddUniqueDynamic(this, &UDILooseFateSubsystem::OnHit);
	}
	W->What = What;
	W->Class = Breakage().ClassOf(Utf8(What.Kit), PartStd(What.Part), Utf8(What.Material));
	W->Since = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	// Its float body: its weight, the water it pushes aside, its box in its own frame.
	const DeadIronPhysics::FloatTable& F = Floating();
	const FBoxSphereBounds Local = Body->CalcBounds(FTransform::Identity);
	const FVector Size = Local.BoxExtent * 2.0 / 100.0;   // m (its own axes; a box is a box whichever way they're named)
	const V3 Box(FMath::Max(0.02, Size.X), FMath::Max(0.02, Size.Z), FMath::Max(0.02, Size.Y));
	W->Float.Half = Box * 0.5;
	W->BoxMidLocal = Local.Origin;
	Weigh(*W, FMath::Max(0.05f, Body->GetMass()));
}

void UDILooseFateSubsystem::Weigh(FWatched& W, double Kg)
{
	// Its weight and the water it pushes aside. Again whenever its weight changes: a body's mass can be set
	// after it is first watched (a plank read 0.1 kg here, not its 22, and lay on the ford's bed), and a can
	// that runs out gets lighter.
	const DeadIronPhysics::FloatTable& F = Floating();
	W.Float.Kg = Kg;
	W.Float.Volume = DeadIronPhysics::DisplacedVolume(Kg, F.DensityFor(Utf8(W.What.Kit), Utf8(W.What.Material)), W.Float.Half * 2.0, F.HollowOf(PartStd(W.What.Part)), W.What.Litres);
}

void UDILooseFateSubsystem::Unwatch(UPrimitiveComponent* Body)
{
	for (int32 I = List.Num() - 1; I >= 0; --I)
		if (List[I].Body.Get() == Body || !List[I].Body.IsValid())
		{
			if (UPrimitiveComponent* B = List[I].Body.Get()) B->OnComponentHit.RemoveDynamic(this, &UDILooseFateSubsystem::OnHit);
			List.RemoveAtSwap(I);
		}
	// (Off the physics thread's list at once: its body may be gone before the next substep.)
	FScopeLock Lock(&JobsLock);
	const FBodyInstance* BI = Body ? Body->GetBodyInstance() : nullptr;
	void* Proxy = BI ? BI->ActorHandle : nullptr;
	if (Proxy) Jobs.RemoveAll([Proxy](const FFloatJob& J) { return J.Proxy == Proxy; });
}

void UDILooseFateSubsystem::HostLeak(AActor* Can, float LitresPerSec)
{
	for (FLeak& L : Leaks)
		if (L.Can.Get() == Can)
		{
			L.Rate = FMath::Max(L.Rate, LitresPerSec);
			return;
		}
	Leaks.Add({Can, LitresPerSec});
}

int32 UDILooseFateSubsystem::WetCount() const
{
	int32 N = 0;
	for (const FWatched& W : List) N += W.bWet ? 1 : 0;
	return N;
}

void UDILooseFateSubsystem::OnHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	FWatched* W = Find(HitComp);
	if (!W || !W->Class || !HitComp) return;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const DeadIronPhysics::BreakTable& T = Breakage();
	if (Now - W->Since < T.Grace) return;
	// (Unreal's impulse is kg cm/s: over its weight, cm/s.) The hit's impulse can be well short of the knock:
	// a body of several hulls is reported a hull at a time, and Chaos stops some of a landing by moving it,
	// not by impulse, over more than one frame (an engine dropped 3 m read 3.5 m/s on its first frame, not its
	// 7.7). So the change of its own speed too, from as it came in (hits come after the physics step; this
	// subsystem ticks after them), taken over a moment and judged in Tick.
	const FVector V = HitComp->GetPhysicsLinearVelocity();
	const double ByImpulse = DeadIronPhysics::DeltaVOf(NormalImpulse.Size() / 100.0, FMath::Max(0.05f, HitComp->GetMass()));
	if (W->bKnocking)
	{
		W->KnockMost = FMath::Max(W->KnockMost, ByImpulse);
		return;
	}
	if (W->LastKnockAt >= 0 && Now - W->LastKnockAt < T.Gap) return;
	const double DeltaV = FMath::Max(ByImpulse, (V - W->LastVel).Size() / 100.0);
	if (DeltaV < T.IgnoreBelow) return;
	W->bKnocking = true;
	W->KnockAt = Now;
	W->KnockMost = DeltaV;
	W->KnockFrom = W->LastVel;
	W->KnockPoint = Hit.ImpactPoint;
	// (Into it: the way the thing it met pushed it.)
	W->KnockInto = NormalImpulse.GetSafeNormal();
}

void UDILooseFateSubsystem::Knock(FWatched& W, double DeltaV, const FVector& At, const FVector& Into)
{
	const DeadIronPhysics::BreakResult R = DeadIronPhysics::Judge(Breakage(), W.Class, DeltaV, PartStd(W.What.Part));
	AActor* Owner = W.Body.IsValid() ? W.Body->GetOwner() : nullptr;
	if (!Owner) return;
	FString Did;
	if (ADILoosePart* P = Cast<ADILoosePart>(Owner)) Did = P->HostKnocked(R, At, Into);
	else if (ADIKitItem* K = Cast<ADIKitItem>(Owner)) Did = K->HostKnocked(R, At);
	// (Heard however it ended: a clang, a smash, a crack.)
	const float Loud = FMath::Clamp(float(DeltaV / 8.0), 0.3f, 1.f);
	switch (R.What)
	{
	case DeadIronPhysics::EBreak::Shatter: PlayTake(Owner, TEXT("glass_smash"), 3, At, 1.f); break;
	case DeadIronPhysics::EBreak::Crack: PlayTake(Owner, W.What.Kit.IsNone() ? TEXT("metal_drop") : TEXT("plastic_crack"), W.What.Kit.IsNone() ? 4 : 2, At, Loud); break;
	case DeadIronPhysics::EBreak::Split: PlayTake(Owner, TEXT("can_split"), 2, At, Loud); break;
	default:
		if (W.Class->Id != "tough") PlayTake(Owner, TEXT("metal_drop"), 4, At, Loud * 0.8f);
		break;
	}
	Last = FString::Printf(TEXT("%s %s at %.1f m/s"), *Owner->GetName(), UTF8_TO_TCHAR(DeadIronPhysics::BreakName(R.What)), DeltaV);
	if (R.What != DeadIronPhysics::EBreak::None)
	{
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] breakage: %s %s, knocked at %.1f m/s (a %.1f m drop): %s"), *Owner->GetName(), UTF8_TO_TCHAR(DeadIronPhysics::BreakName(R.What)),
			DeltaV, DeadIronPhysics::DropFor(DeltaV), *Did);
	}
}

void UDILooseFateSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World) return;
	// Split cans running out (host).
	for (int32 I = Leaks.Num() - 1; I >= 0; --I)
	{
		ADIKitItem* K = Cast<ADIKitItem>(Leaks[I].Can.Get());
		if (!K || K->Holder() || K->Amount() <= 0.f)
		{
			// (Picked up: the hand over the split stops it, as you'd carry one.)
			if (!K || K->Amount() <= 0.f) Leaks.RemoveAtSwap(I);
			continue;
		}
		K->HostSetAmount(K->Amount() - Leaks[I].Rate * DeltaTime);
	}

	// Knocks being felt: the whole change of speed since each came in, less what its fall alone would have
	// added; a moment on (a few frames), judged. Then each watched thing's speed as this frame ends: the next
	// frame's knocks start from it.
	{
		constexpr double KnockMoment = 0.1;   // s
		const double Now = World->GetTimeSeconds();
		const FVector Fall(0.0, 0.0, World->GetGravityZ());
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Felt;
		for (FWatched& W : List)
		{
			const UPrimitiveComponent* B = W.Body.Get();
			const FVector V = B && B->IsSimulatingPhysics() ? B->GetPhysicsLinearVelocity() : FVector::ZeroVector;
			if (W.bKnocking)
			{
				const FVector Free = W.KnockFrom + Fall * (Now - W.KnockAt);
				W.KnockMost = FMath::Max(W.KnockMost, (V - Free).Size() / 100.0);
				if (Now - W.KnockAt >= KnockMoment || !B) Felt.Add(W.Body);
			}
			W.LastVel = V;
		}
		for (const TWeakObjectPtr<UPrimitiveComponent>& Body : Felt)
			if (FWatched* W = Find(Body.Get()))
			{
				W->bKnocking = false;
				W->LastKnockAt = W->KnockAt;
				Knock(*W, W->KnockMost, W->KnockPoint, W->KnockInto);
			}
	}

	// Floating: ten times a second, which watched things are at or in the water; their jobs for the physics thread.
	Water = UDIWaterSubsystem::WaterOf(this);
	CheckIn -= DeltaTime;
	if (CheckIn > 0.0) return;
	CheckIn = 0.1;
	TArray<FFloatJob> Wet;
	const DeadIronPhysics::FloatTable& F = Floating();
	for (int32 I = List.Num() - 1; I >= 0; --I)
	{
		FWatched& W = List[I];
		UPrimitiveComponent* B = W.Body.Get();
		if (!B)
		{
			List.RemoveAtSwap(I);
			continue;
		}
		if (B->IsSimulatingPhysics())
		{
			const double Kg = FMath::Max(0.05f, B->GetMass());
			if (FMath::Abs(Kg - W.Float.Kg) > 0.01 * Kg) Weigh(W, Kg);
		}
		bool bWetNow = false;
		DeadIronSim::WaterHere H;
		const FVector Mid = B->GetComponentTransform().TransformPosition(W.BoxMidLocal);
		const V3 P = DITruckFrame::FromUnreal(Mid);
		if (Water && B->IsSimulatingPhysics() && Water->At(P.x, P.z, H))
			bWetNow = P.y - W.Float.Half.Length() < H.Surface + F.Margin;
		if (bWetNow && !W.bWet)
		{
			// Going in: a ring on the water and a splash, bigger for a bigger, faster thing.
			const float Speed = B->GetPhysicsLinearVelocity().Size() / 100.f;
			const FVector Surf(Mid.X, Mid.Y, H.Surface * 100.0);
			if (ADIWaterRipples* Rp = ADIWaterRipples::Find(this)) Rp->AddDrop(Surf, FMath::Clamp(float(W.Float.Half.Length()) * 1.5f, 0.2f, 1.5f), -FMath::Clamp(0.02f * Speed, 0.01f, 0.08f));
			if (Speed > 0.8f) PlayTake(B, TEXT("loose_splash"), 3, Surf, FMath::Clamp(Speed / 5.f, 0.3f, 1.f) * FMath::Clamp(float(W.Float.Kg) / 20.f, 0.4f, 1.f));
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] floating: %s into the water (%s, %.0f%% under floating)"), *GetNameSafe(B->GetOwner()), W.Float.Floats(F) ? TEXT("floats") : TEXT("sinks"),
				100.0 * W.Float.Under(F));
		}
		W.bWet = bWetNow;
		if (!bWetNow) continue;
		const FBodyInstance* BI = B->GetBodyInstance();
		if (!BI || !BI->ActorHandle) continue;
		FFloatJob J;
		J.Proxy = BI->ActorHandle;
		J.Float = W.Float;
		J.BoxMidLocal = W.BoxMidLocal;
		Wet.Add(J);
	}
	if (Wet.Num() > 0 && !Callback)
	{
		FPhysScene* Scene = World->GetPhysicsScene();
		Chaos::FPhysicsSolver* Solver = Scene ? Scene->GetSolver() : nullptr;
		if (Solver)
		{
			Callback = Solver->CreateAndRegisterSimCallbackObject_External<FDILooseFloatCallback>();
			if (Callback) Callback->Owner = this;
		}
	}
	FScopeLock Lock(&JobsLock);
	Jobs = MoveTemp(Wet);
}

void UDILooseFateSubsystem::PhysicsSubstep(double Dt)
{
	(void)Dt;
	FScopeLock Lock(&JobsLock);
	const DeadIronSim::IWater* W = Water;
	if (!W || Jobs.Num() == 0) return;
	const DeadIronPhysics::FloatTable& F = Floating();
	for (const FFloatJob& J : Jobs)
	{
		Chaos::FSingleParticlePhysicsProxy* Proxy = static_cast<Chaos::FSingleParticlePhysicsProxy*>(J.Proxy);
		Chaos::FRigidBodyHandle_Internal* H = Proxy ? Proxy->GetPhysicsThreadAPI() : nullptr;
		if (!H || H->ObjectState() != Chaos::EObjectStateType::Dynamic) continue;
		const FQuat R = FQuat(H->R());
		const FVector Mid = FVector(H->X()) + R.RotateVector(J.BoxMidLocal);
		const DeadIronPhysics::FloatPush P = DeadIronPhysics::Forces(F, J.Float, *W, DITruckFrame::FromUnreal(Mid), DITruckFrame::FromUnreal(R), DITruckFrame::FromUnreal(FVector(H->V())),
			// (An angular velocity is a pseudo-vector: its axis swapped as a point's and turned round, DITruckPhysics.)
			V3(-H->W().X, -H->W().Z, -H->W().Y));
		if (P.Wet <= 0) continue;
		// N into kg cm/s^2 (Unreal's force), N m into kg cm^2/s^2, the torque's axis back the same way.
		H->AddForce(DITruckFrame::ToUnreal(P.Force), false);
		H->AddTorque(-FVector(P.Torque.x, P.Torque.z, P.Torque.y) * 10000.0, false);
	}
}
