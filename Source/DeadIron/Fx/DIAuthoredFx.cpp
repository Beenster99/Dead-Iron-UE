#include "Fx/DIAuthoredFx.h"

#include "DeadIron.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFloat.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"

namespace DIAuthoredFx
{
namespace
{
using P = EParam;

// The jets' shared parameters (NS_DIBlast, NS_DIPaintSpray, NS_DIOilSpray): Jet/DIJetFxNiagara.cpp sets them.
TArray<FParam> JetParams()
{
	return {
		{TEXT("Nozzle"), P::Position, TEXT("the nozzle's tip (world, cm)")},
		{TEXT("Aim"), P::Vec3, TEXT("the way it points (unit)")},
		{TEXT("Firing"), P::Float, TEXT("the trigger, 0..1: eases in over ~0.12 s and out over ~0.2 s; 0 = nothing new comes out")},
		{TEXT("Rate"), P::Float, TEXT("particles a second out of the nozzle at full trigger (the game's tuning, Sim/Jet JetTuning::Rate; scale it up for fine detail, keep the ratio)")},
		{TEXT("Speed"), P::Float, TEXT("cm/s out of the nozzle (JetTuning::Speed)")},
		{TEXT("Cone"), P::Float, TEXT("the jet's half angle, radians (JetTuning::Cone)")},
		{TEXT("Reach"), P::Float, TEXT("cm a particle flies when it meets nothing (JetTuning::Reach)")},
		{TEXT("Hit"), P::Float, TEXT("1 when the jet meets a surface within its reach, else 0")},
		{TEXT("HitAt"), P::Position, TEXT("where the jet's middle meets the surface (world, cm)")},
		{TEXT("HitNormal"), P::Vec3, TEXT("that surface's normal (unit)")},
		{TEXT("FloorZ"), P::Float, TEXT("the floor's height under the jet (world z, cm): dust and drips settle on it")},
		{TEXT("Colour"), P::Colour, TEXT("blast: the colour of what comes off (rust, then grey steel); paint and primer: the paint; oil: the oil")},
	};
}

TArray<FContract> Make()
{
	TArray<FContract> Out;
	{
		FContract C{TEXT("NS_DIBlast"), TEXT("Sandblasting: grit streaks that ricochet off the part, rust dust blown out along the surface, the billowing cloud, dust settling on the floor"), JetParams()};
		Out.Add(C);
	}
	{
		FContract C{TEXT("NS_DIPaintSpray"), TEXT("Primer and paint: an atomised fan of droplets that stick where they land, bounce-back overspray mist in the paint's colour"), JetParams()};
		Out.Add(C);
	}
	{
		FContract C{TEXT("NS_DIOilSpray"), TEXT("The penetrating oil can: a thin wet amber jet from the straw that droops, beads where it lands, a faint mist"), JetParams()};
		Out.Add(C);
	}
	Out.Add(FContract{TEXT("NS_DIWeld"), TEXT("MIG welding: hot sparks that cool and bounce, spatter glowing on the plate, a thin fume rising, the pool's glow, sparks' own light"),
		{
			{TEXT("Arc"), P::Position, TEXT("where the arc meets the metal (world, cm)")},
			{TEXT("Normal"), P::Vec3, TEXT("the metal's normal there (unit)")},
			{TEXT("Torch"), P::Vec3, TEXT("the way the torch points, from its tip to the arc (unit)")},
			{TEXT("Arcing"), P::Float, TEXT("1 while the arc is struck, else 0 (it is struck for 0.4 s after each run is laid)")},
			{TEXT("Heat"), P::Float, TEXT("0..1: how hot the pool and plate are (rises over ~3 s of welding, falls over ~6 s after)")},
			{TEXT("FloorZ"), P::Float, TEXT("the floor's height under the arc (world z, cm): sparks bounce and die on it")},
		}});
	Out.Add(FContract{TEXT("NS_DIDrip"), TEXT("Leaks: the bead swelling where it leaks, drops falling, stretching and splashing, and the puddles as spreading decals"),
		{
			{TEXT("Beads"), P::Int, TEXT("how many beads are hanging this frame")},
			{TEXT("BeadAt"), P::ArrayVec4, TEXT("each bead: xyz where it hangs (world, cm), w its radius (cm)")},
			{TEXT("BeadLook"), P::ArrayVec4, TEXT("each bead: rgb its fluid's colour (linear), w the fluid (0 oil, 1 coolant, 2 fuel, 3 water)")},
			{TEXT("Born"), P::Int, TEXT("drops let go this frame (spawn exactly these)")},
			{TEXT("BornAt"), P::ArrayVec4, TEXT("each new drop: xyz (world, cm), w its radius (cm)")},
			{TEXT("BornVel"), P::ArrayVec4, TEXT("each new drop: xyz its velocity (cm/s), w the ground's height under it (world z, cm)")},
			{TEXT("BornLook"), P::ArrayVec4, TEXT("each new drop: rgb its colour (linear), w the fluid")},
			{TEXT("Puddles"), P::Int, TEXT("how many puddles there are to draw this frame")},
			{TEXT("PuddleAt"), P::ArrayVec4, TEXT("each puddle: xyz its middle (world, cm), w its radius (cm)")},
			{TEXT("PuddleShape"), P::ArrayVec4, TEXT("each puddle: xyz the ground's normal there (unit), w a seed 0..1 for its outline")},
			{TEXT("PuddleLook"), P::ArrayVec4, TEXT("each puddle: rgb its colour (linear), w the fluid")},
			{TEXT("FluidFinish"), P::ArrayVec4, TEXT("by fluid (4 entries, oil coolant fuel water): x opacity, y roughness, z oil sheen 0..1, w 1 if clear")},
		}});
	Out.Add(FContract{TEXT("NS_DIWheelSpray"), TEXT("Water off the wheels and bodies: spray and sheets off the tread, the bow wave breaking, plunges, mist, drips after"),
		{
			{TEXT("Born"), P::Int, TEXT("drops thrown this frame (spawn exactly these, then fly them on the GPU)")},
			{TEXT("BornAt"), P::ArrayVec4, TEXT("each new drop: xyz (world, cm), w its size (cm)")},
			{TEXT("BornVel"), P::ArrayVec4, TEXT("each new drop: xyz its velocity (cm/s), w how long it may fly (s)")},
			{TEXT("BornWater"), P::ArrayFloat, TEXT("each new drop: the water's surface under where it was thrown (world z, cm): it splashes back there")},
			{TEXT("Mist"), P::Int, TEXT("mist puffs started this frame")},
			{TEXT("MistAt"), P::ArrayVec4, TEXT("each new puff: xyz (world, cm), w its strength 0..1")},
			{TEXT("MistVel"), P::ArrayVec4, TEXT("each new puff: xyz its velocity (cm/s), w its life (s)")},
		}});
	// The pressure washer (the person, 0.17.0: "far too puny - it needs be high velocity water spray, mist and
	// bouncing off surfaces - really take advantage of niagara to get a great effect like you have with sand
	// blasting"; Washer/ADIPressureWasher DrawJet sets these). The jets' parameters, and the fan tip's own.
	{
		FContract C{TEXT("NS_DIWasher"), TEXT("The pressure washer: a fast flat fan of water from the lance, atomising at its edges, smashing into spray and sheets that bounce and run off what it meets, a drifting mist"), JetParams()};
		for (FParam& Q : C.Params)
		{
			if (FCString::Strcmp(Q.Name, TEXT("Colour")) == 0) Q.What = TEXT("the water's colour where it bounces off (linear): clear, browned by the mud it is knocking off there");
			if (FCString::Strcmp(Q.Name, TEXT("Cone")) == 0) Q.What = TEXT("the fan's half thickness, radians (square to FanAxis)");
		}
		C.Params.Add({TEXT("Fan"), P::Float, TEXT("the fan's half angle in its plane, radians (a 25 degree tip: 0.218)")});
		C.Params.Add({TEXT("FanAxis"), P::Vec3, TEXT("the way the fan spreads (unit, square to Aim): across the lance")});
		Out.Add(C);
	}
	// (The person, 0.16.0: "the sander should change the colour of the filled parts and there should be lots of
	// dust created"; Workshop/DIWorkshopHands TickDust sets these.)
	Out.Add(FContract{TEXT("NS_DISandDust"), TEXT("Sanding body filler: a thick cloud of fine pale dust thrown off the pad's edge, swirling out along the panel, rising and hanging, settling on the floor"),
		{
			{TEXT("At"), P::Position, TEXT("where the sander's pad meets the panel (world, cm)")},
			{TEXT("Normal"), P::Vec3, TEXT("the panel's normal there (unit): the pad spins in that plane and throws dust out round its edge")},
			{TEXT("Sanding"), P::Float, TEXT("1 while the sander runs on the filler, else 0 (nothing new comes off; what is in the air hangs and settles)")},
			{TEXT("Colour"), P::Colour, TEXT("the dust's colour (linear): the sanded filler's")},
			{TEXT("FloorZ"), P::Float, TEXT("the floor's height under the pad (world z, cm): the dust settles on it")},
		}});
	return Out;
}
} // namespace

const TArray<FContract>& Contracts()
{
	static const TArray<FContract> All = Make();
	return All;
}

const FContract* ContractOf(const TCHAR* System)
{
	for (const FContract& C : Contracts())
		if (FCString::Strcmp(C.System, System) == 0) return &C;
	return nullptr;
}

FString PathOf(const TCHAR* System) { return FString::Printf(TEXT("/Game/Authored/Niagara/Workshop/%s.%s"), System, System); }

UNiagaraSystem* Load(const TCHAR* System)
{
	const FString Path = PathOf(System);
	const FString Package = FPackageName::ObjectPathToPackageName(Path);
	UNiagaraSystem* S = FPackageName::DoesPackageExist(Package) ? LoadObject<UNiagaraSystem>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	if (!S)
	{
		static TSet<FString> Said;
		if (!Said.Contains(System))
		{
			Said.Add(System);
			UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] fx: the authored Niagara system %s is missing (it is made by hand in the editor: Docs/WorkshopFx.md); this effect is not drawn"), *Path);
		}
	}
	return S;
}

FNiagaraTypeDefinition TypeOf(EParam Type)
{
	switch (Type)
	{
	case EParam::Float: return FNiagaraTypeDefinition::GetFloatDef();
	case EParam::Int: return FNiagaraTypeDefinition::GetIntDef();
	case EParam::Bool: return FNiagaraTypeDefinition::GetBoolDef();
	case EParam::Vec3: return FNiagaraTypeDefinition::GetVec3Def();
	case EParam::Position: return FNiagaraTypeDefinition::GetPositionDef();
	case EParam::Colour: return FNiagaraTypeDefinition::GetColorDef();
	case EParam::Vec4: return FNiagaraTypeDefinition::GetVec4Def();
	case EParam::ArrayFloat: return FNiagaraTypeDefinition(UNiagaraDataInterfaceArrayFloat::StaticClass());
	case EParam::ArrayVec4: return FNiagaraTypeDefinition(UNiagaraDataInterfaceArrayFloat4::StaticClass());
	}
	return FNiagaraTypeDefinition::GetFloatDef();
}

FString Check(const UNiagaraSystem* System, const FContract& Contract)
{
	if (!System) return FString::Printf(TEXT("%s is missing"), *PathOf(Contract.System));
	TArray<FNiagaraVariable> Have;
	System->GetExposedParameters().GetUserParameters(Have);
	FString Out;
	for (const FParam& Want : Contract.Params)
	{
		const FNiagaraTypeDefinition Type = TypeOf(Want.Type);
		const FString Full = FString::Printf(TEXT("User.%s"), Want.Name);
		const FNiagaraVariable* Found = Have.FindByPredicate([&](const FNiagaraVariable& V) {
			const FString N = V.GetName().ToString();
			return N.Equals(Want.Name, ESearchCase::IgnoreCase) || N.Equals(Full, ESearchCase::IgnoreCase);
		});
		if (!Found)
		{
			Out += FString::Printf(TEXT("no user parameter %s (%s); "), Want.Name, *Type.GetName());
			continue;
		}
		if (Found->GetType() != Type) Out += FString::Printf(TEXT("%s is %s, not %s; "), Want.Name, *Found->GetType().GetName(), *Type.GetName());
	}
	return Out;
}

UNiagaraComponent* Make(AActor* Owner, const TCHAR* System, FName Name, USceneComponent* AttachTo)
{
	if (!Owner) return nullptr;
	UNiagaraSystem* S = Load(System);
	if (!S) return nullptr;
	UNiagaraComponent* C = NewObject<UNiagaraComponent>(Owner, Name);
	C->SetAsset(S);
	C->SetAutoActivate(false);
	C->SetCastShadow(false);
	if (AttachTo) C->SetupAttachment(AttachTo);
	else
	{
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		if (Owner->GetRootComponent()) C->SetupAttachment(Owner->GetRootComponent());
	}
	C->RegisterComponent();
	Owner->AddInstanceComponent(C);
	return C;
}

void Cover(UNiagaraComponent* C, const FBox& World, bool bKeep)
{
	if (!C || !World.IsValid) return;
	FBox Local = World.InverseTransformBy(C->GetComponentTransform());
	if (bKeep && C->IsActive())
	{
		const FBox Had = C->GetSystemFixedBounds();
		if (Had.IsValid)
		{
			const FBox Both = Had + Local;
			if (Both.GetSize().GetMax() < 1500.0) Local = Both;
		}
	}
	C->SetSystemFixedBounds(Local);
}

void Wake(UNiagaraComponent* C, bool bWanted, double& Quiet, double Dt, double Linger)
{
	if (!C) return;
	Quiet = bWanted ? 0.0 : Quiet + Dt;
	const bool bOn = Quiet < Linger;
	if (bOn && !C->IsActive()) C->Activate(true);
	else if (!bOn && C->IsActive()) C->Deactivate();
}
} // namespace DIAuthoredFx
