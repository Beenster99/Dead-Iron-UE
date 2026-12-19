#include "Game/DIPerfProbe.h"

#include "DeadIron.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "ProceduralMeshComponent.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "UObject/UObjectIterator.h"

namespace DIPerfProbe
{
void FWindow::Reset()
{
	Frames.Reset();
	Game = Render = Rhi = Gpu = 0.0;
}

void FWindow::Add(float FrameMs)
{
	Frames.Add(FrameMs);
	Game += FPlatformTime::ToMilliseconds(GGameThreadTime);
	Render += FPlatformTime::ToMilliseconds(GRenderThreadTime);
	Rhi += FPlatformTime::ToMilliseconds(GRHIThreadTime);
	Gpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
}

float FWindow::Avg() const
{
	if (!Num()) return 0.f;
	double S = 0.0;
	for (const float F : Frames) S += F;
	return float(S / Num());
}

float FWindow::P99() const
{
	if (!Num()) return 0.f;
	TArray<float> S = Frames;
	S.Sort();
	return S[FMath::Clamp(int32(S.Num() * 0.99f), 0, S.Num() - 1)];
}

float FWindow::Worst() const
{
	float W = 0.f;
	for (const float F : Frames) W = FMath::Max(W, F);
	return W;
}

FString FWindow::Text() const
{
	const float A = Avg();
	return FString::Printf(TEXT("%.1f ms (%.1f fps), 1%% low %.1f ms, worst %.1f ms; GPU %.1f, game %.1f, render %.1f, RHI %.1f ms (%s bound), %d frames"),
		A, A > 0.f ? 1000.f / A : 0.f, P99(), Worst(), GpuMs(), GameMs(), RenderMs(), RhiMs(), Bound(), Num());
}

const TCHAR* FWindow::Bound() const
{
	const double G = GpuMs(), Gt = GameMs(), Rt = RenderMs(), Rh = RhiMs();
	const double Most = FMath::Max(FMath::Max(G, Gt), FMath::Max(Rt, Rh));
	return Most == G ? TEXT("GPU") : Most == Gt ? TEXT("game thread") : Most == Rt ? TEXT("render thread") : TEXT("RHI thread");
}

// ---- census ----------------------------------------------------------------------------------------------------

namespace
{
FString Top(const TMap<FString, int64>& Counts, int32 N)
{
	TArray<TPair<FString, int64>> L;
	for (const TPair<FString, int64>& KV : Counts) L.Add(KV);
	L.Sort([](const TPair<FString, int64>& A, const TPair<FString, int64>& B) { return A.Value > B.Value; });
	FString S;
	for (int32 I = 0; I < FMath::Min(N, L.Num()); ++I) S += FString::Printf(TEXT("%s%s %lld"), I ? TEXT(", ") : TEXT(""), *L[I].Key, L[I].Value);
	return S;
}
}

void Census(UWorld* World, const FVector& Eye, const FString& Label)
{
	if (!World) return;
	const double T0 = FPlatformTime::Seconds();
	constexpr double NearCm = 10000.0;
	int32 Actors = 0, ActorsTicking = 0;
	TMap<FString, int64> TickingActors, TickingComps, Drawn, NonNaniteTris, NonNaniteMeshes, IsmInstances, Niagara, ProcOwners, ProcKinds;
	int32 Comps = 0, CompsTicking = 0;
	int32 Prims = 0, PrimsShadow = 0, PrimsNear = 0, PrimsMovable = 0;
	int32 SmNanite = 0, SmPlain = 0, SmPlainNear = 0;
	int64 PlainTris = 0, PlainTrisNear = 0;
	int32 Isms = 0, IsmsPlain = 0;
	int64 Instances = 0, InstancesPlain = 0;
	int32 Procs = 0, ProcSections = 0;
	int64 ProcTris = 0;
	int32 Skinned = 0, NiagaraActive = 0;
	int32 Lights = 0, LightsShadow = 0, LightsNear = 0, LightsNearShadow = 0, Suns = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		++Actors;
		if (A->PrimaryActorTick.bCanEverTick && A->IsActorTickEnabled())
		{
			++ActorsTicking;
			TickingActors.FindOrAdd(A->GetClass()->GetName())++;
		}
		TInlineComponentArray<UActorComponent*> Cs(A);
		for (UActorComponent* C : Cs)
		{
			if (!C || !C->IsRegistered()) continue;
			++Comps;
			if (C->PrimaryComponentTick.bCanEverTick && C->IsComponentTickEnabled())
			{
				++CompsTicking;
				TickingComps.FindOrAdd(C->GetClass()->GetName())++;
			}
			if (ULocalLightComponent* L = Cast<ULocalLightComponent>(C))
			{
				if (!L->IsVisible() || L->Intensity <= 0.f) continue;
				++Lights;
				const bool bNear = FVector::Dist(L->GetComponentLocation(), Eye) < NearCm;
				if (bNear) ++LightsNear;
				if (L->CastShadows) { ++LightsShadow; if (bNear) ++LightsNearShadow; }
				continue;
			}
			if (UDirectionalLightComponent* D = Cast<UDirectionalLightComponent>(C))
			{
				if (D->IsVisible()) ++Suns;
				continue;
			}
			UPrimitiveComponent* P = Cast<UPrimitiveComponent>(C);
			if (!P || !P->IsVisible() || P->bHiddenInGame) continue;
			if (UNiagaraComponent* N = Cast<UNiagaraComponent>(P))
			{
				if (N->IsActive())
				{
					++NiagaraActive;
					Niagara.FindOrAdd(N->GetAsset() ? N->GetAsset()->GetName() : TEXT("?"))++;
				}
				continue;
			}
			++Prims;
			Drawn.FindOrAdd(P->GetClass()->GetName())++;
			const bool bNear = FVector::Dist(P->Bounds.Origin, Eye) - P->Bounds.SphereRadius < NearCm;
			if (bNear) ++PrimsNear;
			if (P->CastShadow) ++PrimsShadow;
			if (P->Mobility == EComponentMobility::Movable) ++PrimsMovable;
			if (UInstancedStaticMeshComponent* I = Cast<UInstancedStaticMeshComponent>(P))
			{
				const UStaticMesh* M = I->GetStaticMesh();
				const int32 Count = I->GetInstanceCount();
				++Isms;
				Instances += Count;
				const bool bNanite = M && M->HasValidNaniteData();
				if (!bNanite) { ++IsmsPlain; InstancesPlain += Count; }
				if (M) IsmInstances.FindOrAdd(M->GetName() + (bNanite ? TEXT("") : TEXT(" (not Nanite)"))) += Count;
				continue;
			}
			if (UStaticMeshComponent* S = Cast<UStaticMeshComponent>(P))
			{
				const UStaticMesh* M = S->GetStaticMesh();
				if (!M) continue;
				if (M->HasValidNaniteData()) { ++SmNanite; continue; }
				++SmPlain;
				const int32 Tris = M->GetNumTriangles(0);
				PlainTris += Tris;
				if (bNear) { ++SmPlainNear; PlainTrisNear += Tris; }
				NonNaniteTris.FindOrAdd(A->GetClass()->GetName()) += Tris;
				NonNaniteMeshes.FindOrAdd(M->GetName()) += Tris;
				continue;
			}
			if (UProceduralMeshComponent* Pm = Cast<UProceduralMeshComponent>(P))
			{
				++Procs;
				ProcOwners.FindOrAdd(A->GetClass()->GetName())++;
				// (What it is, by its name before the part: Dented_, WeldPlates, ...)
				FString Kind = Pm->GetName();
				int32 Cut;
				if (Kind.FindChar(TEXT('_'), Cut)) Kind.LeftInline(Cut + 1);
				int64 Tris = 0;
				for (int32 K = 0; K < Pm->GetNumSections(); ++K)
					if (const FProcMeshSection* Sec = Pm->GetProcMeshSection(K))
					{
						++ProcSections;
						Tris += Sec->ProcIndexBuffer.Num() / 3;
					}
				ProcTris += Tris;
				ProcKinds.FindOrAdd(Kind) += Tris;
				continue;
			}
			if (Cast<USkinnedMeshComponent>(P)) ++Skinned;
		}
	}
	int32 Mids = 0;
	for (TObjectIterator<UMaterialInstanceDynamic> It; It; ++It) ++Mids;
	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: %d actors (%d ticking), %d components (%d ticking), %d drawn (%d within 100 m, %d cast shadows, %d movable); counted in %.0f ms"),
		*Label, Actors, ActorsTicking, Comps, CompsTicking, Prims, PrimsNear, PrimsShadow, PrimsMovable, Ms);
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: meshes %d Nanite, %d not (%d within 100 m), %lld triangles not Nanite (%lld within 100 m) by owner: %s"),
		*Label, SmNanite, SmPlain, SmPlainNear, PlainTris, PlainTrisNear, *Top(NonNaniteTris, 10));
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: triangles not Nanite by mesh: %s"), *Label, *Top(NonNaniteMeshes, 20));
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: %d instanced meshes (%d not Nanite), %lld instances (%lld not Nanite); most: %s"),
		*Label, Isms, IsmsPlain, Instances, InstancesPlain, *Top(IsmInstances, 12));
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: %d procedural meshes, %d sections, %lld triangles, by owner: %s; %d skinned meshes; %d dynamic material instances"),
		*Label, Procs, ProcSections, ProcTris, *Top(ProcOwners, 8), Skinned, Mids);
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: procedural triangles by kind: %s"), *Label, *Top(ProcKinds, 10));
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: %d Niagara systems running: %s"), *Label, NiagaraActive, *Top(Niagara, 10));
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: %d lamps lit (%d cast shadows), %d within 100 m (%d cast shadows), %d suns/moons"),
		*Label, Lights, LightsShadow, LightsNear, LightsNearShadow, Suns);
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: ticking actors: %s"), *Label, *Top(TickingActors, 12));
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: ticking components: %s"), *Label, *Top(TickingComps, 12));
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF census %s: drawn by kind: %s"), *Label, *Top(Drawn, 12));
}

// ---- the sweep ------------------------------------------------------------------------------------------------

bool FSweep::Begin(UWorld* InWorld, APlayerController* InPC)
{
	World = InWorld;
	PC = InPC;
	Tries.Reset();
	FString Path = FPaths::ProjectDir() / TEXT("Data/Perf/sweep.txt");
	FParse::Value(FCommandLine::Get(), TEXT("DIPerfList="), Path);
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path))
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI PERF sweep: no list at %s"), *Path);
		return false;
	}
	// "label | command" per line; # starts a note. The unchanged picture first and every few tries.
	int32 Since = BaseEvery;
	for (const FString& Raw : Lines)
	{
		FString L = Raw;
		int32 Hash;
		if (L.FindChar(TEXT('#'), Hash)) L.LeftInline(Hash);
		FString Label, Command;
		if (!L.Split(TEXT("|"), &Label, &Command)) continue;
		Label.TrimStartAndEndInline();
		Command.TrimStartAndEndInline();
		if (Label.IsEmpty() || Command.IsEmpty()) continue;
		if (Since >= BaseEvery) { Tries.Add({TEXT("base"), FString(), FString()}); Since = 0; }
		Tries.Add({Label, Command, FString()});
		++Since;
	}
	Tries.Add({TEXT("base"), FString(), FString()});
	// Dynamic resolution would spend whatever a try saves on more pixels: held off for the sweep.
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicRes.OperationMode")))
	{
		HeldDynRes = V->GetString();
		V->Set(0, ECVF_SetByCode);
	}
	if (APlayerController* P = PC.Get()) P->ConsoleCommand(TEXT("CsvProfile Start"));
	At = -1;
	In = Settle + Hold;
	bHaveBase = false;
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF sweep: %d tries from %s (dynamic resolution was %s, held off), %.0f s settle + %.0f s timed each"),
		Tries.Num(), *Path, *HeldDynRes, Settle, Hold);
	return true;
}

void FSweep::Apply(FTry& T)
{
	bApplied = true;
	APlayerController* P = PC.Get();
	if (T.Command.IsEmpty() || !P) return;
	if (T.Command == TEXT("pause"))
	{
		UGameplayStatics::SetGamePaused(P, true);
		T.Undo = TEXT("unpause");
		return;
	}
	FString Do, Back;
	if (T.Command.Split(TEXT(" => "), &Do, &Back))
	{
		// (A command and its undo, as given.)
		T.Undo = Back.TrimStartAndEnd();
		P->ConsoleCommand(Do.TrimStartAndEnd());
		return;
	}
	FString Name, Value;
	if (!T.Command.Split(TEXT(" "), &Name, &Value)) { Name = T.Command; Value.Reset(); }
	if (Name.StartsWith(TEXT("ShowFlag."), ESearchCase::IgnoreCase))
		T.Undo = Name + TEXT(" 2");   // (2: back to the engine's own)
	else if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(*Name))
		T.Undo = Name + TEXT(" ") + V->GetString();
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("DI PERF try %s: no such variable %s"), *T.Label, *Name);
		T.Undo.Reset();
		return;
	}
	P->ConsoleCommand(T.Command);
}

void FSweep::Undo(FTry& T)
{
	bApplied = false;
	APlayerController* P = PC.Get();
	if (T.Undo.IsEmpty() || !P) return;
	if (T.Undo == TEXT("unpause")) UGameplayStatics::SetGamePaused(P, false);
	else P->ConsoleCommand(T.Undo);
}

void FSweep::Report(const FTry& T)
{
	if (T.Command.IsEmpty())
	{
		UE_LOG(LogDeadIron, Display, TEXT("DI PERF base: %s"), *Win.Text());
		Base = Win;
		bHaveBase = true;
		return;
	}
	FString Vs;
	if (bHaveBase)
		Vs = FString::Printf(TEXT(" | vs base: frame %+.1f ms, 1%% low %+.1f ms, GPU %+.1f, game %+.1f, render %+.1f, RHI %+.1f ms"),
			Win.Avg() - Base.Avg(), Win.P99() - Base.P99(), Win.GpuMs() - Base.GpuMs(), Win.GameMs() - Base.GameMs(), Win.RenderMs() - Base.RenderMs(), Win.RhiMs() - Base.RhiMs());
	UE_LOG(LogDeadIron, Display, TEXT("DI PERF try %s (%s): %s%s"), *T.Label, *T.Command, *Win.Text(), *Vs);
}

bool FSweep::Tick(float DeltaSeconds)
{
	if (At >= Tries.Num()) return true;
	In += DeltaSeconds;
	if (At >= 0 && In >= Settle) Win.Add(FApp::GetDeltaTime() * 1000.f);
	if (In < Settle + Hold) return false;
	if (At >= 0)
	{
		Undo(Tries[At]);
		Report(Tries[At]);
		TRACE_END_REGION(*(TEXT("try:") + Tries[At].Label));
		CSV_EVENT_GLOBAL(TEXT("end:%s"), *Tries[At].Label);
	}
	if (++At >= Tries.Num())
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicRes.OperationMode")); V && !HeldDynRes.IsEmpty()) V->Set(*HeldDynRes, ECVF_SetByCode);
		if (APlayerController* P = PC.Get()) P->ConsoleCommand(TEXT("CsvProfile Stop"));
		UE_LOG(LogDeadIron, Display, TEXT("DI PERF sweep: done"));
		return true;
	}
	Apply(Tries[At]);
	CSV_EVENT_GLOBAL(TEXT("try:%s"), *Tries[At].Label);
	TRACE_BEGIN_REGION(*(TEXT("try:") + Tries[At].Label));
	Win.Reset();
	In = 0.0;
	return false;
}

void FSweep::Abort()
{
	if (Tries.IsValidIndex(At) && bApplied) Undo(Tries[At]);
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicRes.OperationMode")); V && !HeldDynRes.IsEmpty()) V->Set(*HeldDynRes, ECVF_SetByCode);
	At = Tries.Num();
}
}
