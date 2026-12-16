// Flung mud and the mud coat, on the GPU (DIFlungMud.h).
#include "Mud/DIFlungMud.h"

#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceAsyncGpuTrace.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraDataInterfaceUtilities.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraScript.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstanceController.h"
#include "NiagaraShared.h"
#include "RenderingThread.h"
#include "RenderUtils.h"
#include "NiagaraSettings.h"
#include "Kismet/KismetRenderingLibrary.h"

namespace
{
// Tools/ue_build_mud.py.
const TCHAR* MeshPaths[ADIFlungMud::GlobShapes + 1] = {TEXT("/Game/Mud/SM_MudGlob0.SM_MudGlob0"), TEXT("/Game/Mud/SM_MudGlob1.SM_MudGlob1"),
	TEXT("/Game/Mud/SM_MudGlob2.SM_MudGlob2"), TEXT("/Game/Mud/SM_MudFleck.SM_MudFleck")};
const TCHAR* SystemPackage = TEXT("/Game/Mud/NS_DIMudFling");
const TCHAR* SystemPath = TEXT("/Game/Mud/NS_DIMudFling.NS_DIMudFling");
} // namespace

ADIFlungMud::ADIFlungMud()
{
	PrimaryActorTick.bCanEverTick = false; // UDIMudSubsystem feeds it, after the trucks are drawn
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Tags.Add(TEXT("DINotGround"));
}

void ADIFlungMud::Start(UTextureRenderTarget2D* Atlas)
{
	UNiagaraSystem* Ns = FPackageName::DoesPackageExist(SystemPackage) ? LoadObject<UNiagaraSystem>(nullptr, SystemPath, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	if (!Ns || !Atlas || GetNetMode() == NM_DedicatedServer)
	{
		UE_LOG(LogTemp, Warning, TEXT("[DeadIron] mud: %s: no mud flung, none on the trucks"),
			!Ns ? TEXT("no /Game/Mud/NS_DIMudFling (run Tools/ue_build_mud.py)") : TEXT("no mud coat atlas"));
		return;
	}
	// (The system writes her coats into the atlas through a UAV: Tools/ue_build_mud.py makes it so; this is in case.)
	if (!Atlas->bSupportsUAV)
	{
		UE_LOG(LogTemp, Warning, TEXT("[DeadIron] mud: RT_MudCoat isn't a UAV (run Tools/ue_build_mud.py again): made one now"));
		Atlas->bSupportsUAV = true;
		Atlas->UpdateResourceImmediate(true);
		FlushRenderingCommands();
	}
	// Every coat clean at the start (the atlas keeps whatever the last play left in it).
	UKismetRenderingLibrary::ClearRenderTarget2D(this, Atlas, FLinearColor(0.f, 0.f, 0.f, 0.f));
	Fx = NewObject<UNiagaraComponent>(this, TEXT("MudFx"));
	Fx->SetAsset(Ns);
	Fx->SetAutoActivate(false);
	Fx->SetCastShadow(false);
	Fx->SetUsingAbsoluteLocation(true);
	Fx->SetUsingAbsoluteRotation(true);
	Fx->SetUsingAbsoluteScale(true);
	Fx->SetupAttachment(GetRootComponent());
	Fx->RegisterComponent();
	Fx->SetVariableTextureRenderTarget(TEXT("User.CoatTarget"), Atlas);
	Fx->SetVariableInt(TEXT("User.ThrowCount"), 0);
	// Its rays pass its own bits (a clod's ray would meet the glob beside it) to what's behind them.
	RayGroup = UNiagaraFunctionLibrary::AcquireNiagaraGPURayTracedCollisionGroup(this);
	if (RayGroup >= 0) UNiagaraFunctionLibrary::SetComponentNiagaraGPURayTracedCollisionGroup(this, Fx, RayGroup);
	Fx->SetVariableInt(TEXT("User.RayGroup"), RayGroup);
	// Where the washer's drops strike, handed back here.
	Fx->SetVariableObject(TEXT("User.ExportTo"), this);
	// Its rays against the hardware ray tracing scene (her steel as drawn); on a card without it, the global
	// distance field instead (the ground, the shed: her parts, built at play, have no distance fields).
	if (!IsRayTracingEnabled())
	{
		const FNiagaraVariable TraceAt(FNiagaraTypeDefinition(UNiagaraDataInterfaceAsyncGpuTrace::StaticClass()), TEXT("User.Trace"));
		if (UNiagaraDataInterfaceAsyncGpuTrace* T = Cast<UNiagaraDataInterfaceAsyncGpuTrace>(Fx->GetOverrideParameters().GetDataInterface(TraceAt)))
		{
			T->TraceProvider = ENDICollisionQuery_AsyncGpuTraceProvider::GSDF;
		}
	}
	Fx->Activate(true);
	// The mud that strikes walls, posts and buildings sticks there (decals on this actor).
	StuckMud.Start(this);
	// The mud that gathers as lumps in her arches and treads (instanced on the trucks themselves).
	ClumpMud.Start();
	// For the log: what the system's rays are bound to (the trace interface only traces if it finds its calls in the scripts).
	FString Calls;
	const FNiagaraVariable TraceVar(FNiagaraTypeDefinition(UNiagaraDataInterfaceAsyncGpuTrace::StaticClass()), TEXT("User.Trace"));
	UNiagaraDataInterface* TraceDi = Fx->GetOverrideParameters().GetDataInterface(TraceVar);
	if (TraceDi)
	{
		FNiagaraDataInterfaceUtilities::ForEachGpuFunction(TraceDi, Fx, [&Calls](const UNiagaraScript*, const FNiagaraDataInterfaceGeneratedFunction& F) {
			Calls += F.DefinitionName.ToString() + TEXT(" ");
			return true;
		});
	}
	const UNiagaraDataInterfaceAsyncGpuTrace* TraceAsync = Cast<UNiagaraDataInterfaceAsyncGpuTrace>(TraceDi);
	UE_LOG(LogTemp, Log, TEXT("[DeadIron] mud: rays: %s (provider %d: 1 the ray tracing scene, 2 the distance field); its calls: %s; group %d"),
		TraceDi ? *TraceDi->GetClass()->GetName() : TEXT("no User.Trace"), TraceAsync ? (int32)TraceAsync->TraceProvider.GetValue() : -1,
		Calls.IsEmpty() ? TEXT("none found") : *Calls, RayGroup);
}

void ADIFlungMud::EndPlay(const EEndPlayReason::Type Reason)
{
	StuckMud.Clear();
	ClumpMud.Clear();
	if (RayGroup >= 0) UNiagaraFunctionLibrary::ReleaseNiagaraGPURayTracedCollisionGroup(this, RayGroup);
	RayGroup = -1;
	Super::EndPlay(Reason);
}

void ADIFlungMud::ReceiveParticleData_Implementation(const TArray<FBasicParticleData>& Data, UNiagaraSystem* NiagaraSystem, const FVector& SimulationPositionOffset)
{
	// (Kept a few seconds' worth at most, should nothing take them.)
	if (JetHits.Num() > 4000) JetHits.RemoveAt(0, JetHits.Num() - 2000);
	for (const FBasicParticleData& D : Data)
	{
		FMudJetHit& H = JetHits.AddDefaulted_GetRef();
		H.At = D.Position + SimulationPositionOffset;
		H.Normal = D.Velocity.GetSafeNormal(1e-4, FVector::UpVector);
		H.Vel = D.Velocity;
		H.Scrub = D.Size;
	}
}

TArray<FMudJetHit> ADIFlungMud::TakeJetHits()
{
	TArray<FMudJetHit> Out = MoveTemp(JetHits);
	JetHits.Reset();
	return Out;
}

FString ADIFlungMud::Describe() const
{
	FString Out = Fx ? TEXT("Niagara NS_DIMudFling (fling and coat on the GPU): ") : TEXT("no Niagara system: ");
	for (int32 I = 0; I <= GlobShapes; ++I)
	{
		const UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, MeshPaths[I], nullptr, LOAD_NoWarn | LOAD_Quiet);
		Out += FString::Printf(TEXT("%s%s %d tris"), I ? TEXT(", ") : TEXT(""), M ? *M->GetName() : TEXT("no mesh"), M ? M->GetNumTriangles(0) : 0);
	}
	return Out;
}

int32 ADIFlungMud::Live() const
{
	int32 N = 0;
	if (Fx)
		if (FNiagaraSystemInstanceControllerConstPtr C = Fx->GetSystemInstanceController())
			for (const FNiagaraEmitterInstanceRef& E : C->GetSystemInstance_Unsafe()->GetEmitters()) N += E->GetNumParticles();
	return N;
}

int32 ADIFlungMud::Triangles(int32 Which) const
{
	const UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, MeshPaths[FMath::Clamp(Which, 0, GlobShapes)], nullptr, LOAD_NoWarn | LOAD_Quiet);
	return M ? M->GetNumTriangles(0) : 0;
}

void ADIFlungMud::Feed(const FMudFeed& In)
{
	if (!Fx) return;
	using L = UNiagaraDataInterfaceArrayFunctionLibrary;
	// Its bounds round the trucks (the fixed bounds of its emitters, 80 m either way, go with it).
	Fx->SetWorldLocation(In.Origin);
	Fx->SetVariablePosition(TEXT("User.Origin"), In.Origin);
	Fx->SetVariableFloat(TEXT("User.Dt"), In.Dt);
	Fx->SetVariableFloat(TEXT("User.Frame"), In.Frame);
	Fx->SetVariableInt(TEXT("User.ThrowCount"), In.Throws);
	Fx->SetVariableInt(TEXT("User.WheelCount"), In.WheelCount);
	Fx->SetVariableInt(TEXT("User.ShedStart"), In.ShedStart);
	Fx->SetVariableInt(TEXT("User.ShedCount"), In.ShedCount);
	Fx->SetVariableInt(TEXT("User.TruckCount"), In.TruckCount);
	Fx->SetVariableInt(TEXT("User.SpotCount"), In.SpotCount);
	L::SetNiagaraArrayVector4(Fx, TEXT("User.Wheels"), TConstArrayView<FVector4f>(In.Wheels));
	L::SetNiagaraArrayVector4(Fx, TEXT("User.Sheds"), TConstArrayView<FVector4f>(In.Sheds));
	L::SetNiagaraArrayVector4(Fx, TEXT("User.Trucks"), TConstArrayView<FVector4f>(In.Trucks));
	L::SetNiagaraArrayVector4(Fx, TEXT("User.Tiles"), TConstArrayView<FVector4f>(In.Tiles));
	L::SetNiagaraArrayVector4(Fx, TEXT("User.Spots"), TConstArrayView<FVector4f>(In.Spots));

	// Now and then, while it throws, a line for the log: its emitters' particles (and once, any GPU compile errors).
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (In.Throws > 1 && Now - LastSaid > 5.0)
	{
		LastSaid = Now;
		FString Line;
		if (FNiagaraSystemInstanceControllerConstPtr C = Fx->GetSystemInstanceController())
			for (const FNiagaraEmitterInstanceRef& E : C->GetSystemInstance_Unsafe()->GetEmitters())
				Line += FString::Printf(TEXT(" %s %d particles (%s);"), *E->GetEmitterHandle().GetName().ToString(), E->GetNumParticles(),
					E->IsComplete() ? TEXT("done") : TEXT("running"));
#if WITH_EDITOR
		if (!bSaidErrors)
		{
			bSaidErrors = true;
			for (const FNiagaraEmitterHandle& H : Fx->GetAsset()->GetEmitterHandles())
				if (const FVersionedNiagaraEmitterData* D = H.GetEmitterData())
				{
					TArray<UNiagaraScript*> Scripts;
					D->GetScripts(Scripts, false);
					Scripts.AddUnique(const_cast<UNiagaraScript*>(D->GetGPUComputeScript()));
					for (const UNiagaraScript* S : Scripts)
						if (const FNiagaraShaderScript* G = S ? S->GetRenderThreadScript() : nullptr)
							for (const FString& E : G->GetCompileErrors()) Line += FString::Printf(TEXT(" GPU error in %s: %s;"), *H.GetName().ToString(), *E);
				}
		}
#endif
		UE_LOG(LogTemp, Display, TEXT("[DeadIron] mud fx: %d to throw this frame;%s"), In.Throws, *Line);
	}
}
