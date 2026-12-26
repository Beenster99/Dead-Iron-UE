#include "Bike/DIBikeTest.h"
#include "Bike/DIRideTiming.h"
#include "Sim/Vehicle/SimJson.h"
#include "Misc/FileHelper.h"
#include "Misc/App.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/TraceAuxiliary.h"
#include "UObject/UObjectGlobals.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "ContentStreaming.h"
#include "HAL/IConsoleManager.h"
#include "Game/DISettings.h"

#include "Bike/DIBike.h"
#include "Bike/DIBikeSubsystem.h"
#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Mud/DIMudSubsystem.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

ADIBikeTest::ADIBikeTest()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
}

void ADIBikeTest::StartIfAsked(UWorld* World)
{
	FString Which;
	if (!FParse::Param(FCommandLine::Get(), TEXT("DIBikeTest")) && !FParse::Value(FCommandLine::Get(), TEXT("DIBikeTest="), Which)) return;
	if (!World || World->GetNetMode() == NM_Client || TActorIterator<ADIBikeTest>(World)) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIBikeTest* Probe = World->SpawnActor<ADIBikeTest>(ADIBikeTest::StaticClass(), FTransform::Identity, P);
	if (Probe && FParse::Param(FCommandLine::Get(), TEXT("DIKTMProfile"))) Probe->WatchRide();
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: bike ride"));
}

void ADIBikeTest::WatchRide()
{
	// Snapshot completed intervals before this tick overwrites the timestamps.
	// Outside includes GPU pacing and other waits. GC overlaps the intervals.
	Samples.Reserve(1024 * 1024);
	DIRideTiming::bActive = true;
	FCoreDelegates::OnBeginFrame.AddWeakLambda(this, [this]() { FrameBegin = FPlatformTime::Seconds(); });
	FCoreDelegates::OnEndFrame.AddWeakLambda(this, [this]() { FrameEnd = FPlatformTime::Seconds(); });
	FWorldDelegates::OnWorldTickStart.AddWeakLambda(this, [this](UWorld* W, ELevelTick, float)
	{
		if (W != GetWorld()) return;
		const double Now = FPlatformTime::Seconds();
		if (WorldStart > 0 && ActorsStart >= WorldStart && ActorsEnd >= ActorsStart && WorldEnd >= ActorsEnd)
		{
			BeforeMs = (ActorsStart - WorldStart) * 1000.;
			ActorMs = (ActorsEnd - ActorsStart) * 1000.;
			AfterMs = (WorldEnd - ActorsEnd) * 1000.;
			OutsideMs = (Now - WorldEnd) * 1000.;
		}
		else BeforeMs = ActorMs = AfterMs = OutsideMs = -1;
		// Split time outside the world into the previous frame tail, inter-frame
		// gap and next frame lead. Thread counters are asynchronous samples.
		TailMs = GapMs = LeadMs = -1;
		if (WorldEnd > 0 && FrameEnd >= WorldEnd && FrameBegin >= FrameEnd && Now >= FrameBegin)
		{
			TailMs = (FrameEnd - WorldEnd) * 1000.;
			GapMs = (FrameBegin - FrameEnd) * 1000.;
			LeadMs = (Now - FrameBegin) * 1000.;
		}
		GCMs = GCElapsed;
		GCElapsed = 0;
		WorldStart = Now;
		DIRideTiming::Previous = DIRideTiming::Current;
		DIRideTiming::Current = {};
	});
	FWorldDelegates::OnWorldPreActorTick.AddWeakLambda(this, [this](UWorld* W, ELevelTick, float)
	{ if (W == GetWorld()) ActorsStart = FPlatformTime::Seconds(); });
	FWorldDelegates::OnWorldPostActorTick.AddWeakLambda(this, [this](UWorld* W, ELevelTick, float)
	{ if (W == GetWorld()) ActorsEnd = FPlatformTime::Seconds(); });
	FWorldDelegates::OnWorldTickEnd.AddWeakLambda(this, [this](UWorld* W, ELevelTick, float)
	{ if (W == GetWorld()) WorldEnd = FPlatformTime::Seconds(); });
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddWeakLambda(this, [this]()
	{ GCStart = FPlatformTime::Seconds(); });
	FCoreUObjectDelegates::GetPostGarbageCollect().AddWeakLambda(this, [this]()
	{
		if (GCStart > 0) GCElapsed += (FPlatformTime::Seconds() - GCStart) * 1000.;
		GCStart = 0;
	});
}

void ADIBikeTest::EndPlay(const EEndPlayReason::Type Reason)
{
	if (WorldStart > 0) DIRideTiming::bActive = false;
	FCoreDelegates::OnBeginFrame.RemoveAll(this);
	FCoreDelegates::OnEndFrame.RemoveAll(this);
	FWorldDelegates::OnWorldTickStart.RemoveAll(this);
	FWorldDelegates::OnWorldPreActorTick.RemoveAll(this);
	FWorldDelegates::OnWorldPostActorTick.RemoveAll(this);
	FWorldDelegates::OnWorldTickEnd.RemoveAll(this);
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().RemoveAll(this);
	FCoreUObjectDelegates::GetPostGarbageCollect().RemoveAll(this);
	SetBog(false);
	Super::EndPlay(Reason);
}

void ADIBikeTest::Pass(const FString& What, const FString& Note)
{
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS bike:%s%s%s"), *What, Note.IsEmpty() ? TEXT("") : TEXT(": "), *Note);
}

void ADIBikeTest::Fail(const FString& What, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED bike:%s: %s"), *What, *Why);
	bFailed = true;
	Quit();
}

void ADIBikeTest::Quit()
{
	SetBog(false);
	if (ADIBike* B = Bike.Get()) B->TestInput(nullptr);
	// Shipping has no console log. Record the live viewport and renderer settings
	// after sampling, without any file I/O on timed frames.
	if (FParse::Param(FCommandLine::Get(), TEXT("DIKTMProfile")))
	{
		int32 Width = 0, Height = 0;
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
			PC->GetViewportSize(Width, Height);
		const FDISettings& Settings = FDISettings::Get();
		FString Report = FString::Printf(TEXT("Shipping=%d\nPassed=%d\nViewport=%dx%d\nThirdPerson=%d\nQuality=%d\nUpscaleMode=%d\nRoadAt=%d\n"),
			int32(UE_BUILD_SHIPPING), int32(!bFailed), Width, Height, int32(Bike.IsValid() && !Bike->InFirstPerson()),
			Settings.Quality, Settings.UpscaleMode, RoadAt);
		for (const TCHAR* Key : { TEXT("r.ScreenPercentage"), TEXT("r.DynamicRes.OperationMode"),
			TEXT("r.NGX.DLSS.Enable"), TEXT("r.NGX.DLSS.DenoiserMode"), TEXT("r.Streamline.DLSSG.Enable"),
			TEXT("r.RayTracing"), TEXT("r.Lumen.HardwareRayTracing"), TEXT("r.Lumen.HardwareRayTracing.LightingMode"),
			TEXT("r.Streaming.PoolSize"), TEXT("d3d12.ReservedResourceHeapSizeMB"),
			TEXT("r.RHICmd.ParallelTranslate.BatchSubmissions"), TEXT("r.RHICmd.ParallelTranslate.MaxCommandsPerTranslate"),
			TEXT("r.Nanite.MeshShaderRasterization"),
			TEXT("r.Nanite.DepthBucketsMinZ"), TEXT("r.Nanite.DepthBucketsMaxZ"), TEXT("r.Nanite.DepthBucketPixelProgrammable"),
			TEXT("di.FoliageDensity"), TEXT("di.FoliageCull"), TEXT("di.ScannedPlants"),
			TEXT("r.GPUScene.InstanceDataTileSizeLog2"), TEXT("r.GPUScene.UseReservedResources"),
			TEXT("r.Nanite.Streaming.ReservedResources"), TEXT("r.Nanite.StaticGeometryInstanceCull"), TEXT("r.LumenScene.SurfaceCache.Nanite.AsyncRasterization"),
			TEXT("r.Lumen.RadianceCache.SortTraceTiles"), TEXT("r.Lumen.Reflections.AsyncCompute"),
			TEXT("r.Lumen.AsyncCompute"), TEXT("r.Lumen.HardwareRayTracing.ShaderExecutionReordering"),
			TEXT("di.SunRayStep"), TEXT("di.SunStepDeg"), TEXT("r.Shadow.Virtual.UseReceiverMaskDirectional"), TEXT("r.Shadow.Virtual.Cache.FramesStaticThreshold"),
			TEXT("r.Shadow.Virtual.MaxPhysicalPages"), TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"),
			TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"), TEXT("r.Shadow.Virtual.SMRT.SamplesPerRayDirectional"),
			TEXT("r.Shadow.Virtual.Enable"), TEXT("r.ViewDistanceScale"), TEXT("r.Nanite.DicingRate"),
			TEXT("r.Water.WaterInfo.RenderMethod"), TEXT("r.Shadow.Virtual.DynamicHZB"), TEXT("r.NumBufferedOcclusionQueries"), TEXT("r.HZBOcclusion"),
			TEXT("r.Nanite.MinPixelsPerEdgeHW"), TEXT("r.Nanite.MaxPatchesPerGroup"),
			TEXT("r.Nanite.DepthBucketing"), TEXT("r.Nanite.FastVisBufferClear"),
			TEXT("r.Nanite.MaterialVisibility"), TEXT("r.D3D12.PreferredBarrierImplementation"),
			TEXT("r.Nanite.AsyncRasterization"), TEXT("r.Nanite.AsyncRasterization.LumenMeshCards"),
			TEXT("r.Nanite.BinningTechnique"), TEXT("r.Nanite.AsyncRasterization.ShadowDepths"),
			TEXT("r.RayTracing.ResidentGeometryMemoryPoolSizeInMB"), TEXT("sg.ShadowQuality"),
			TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.FoliageQuality"),
			TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.PostProcessQuality") })
		{
			IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Key);
			Report += FString(Key) + TEXT("=") + (V ? V->GetString() : FString(TEXT("missing"))) + TEXT("\n");
		}
		FFileHelper::SaveStringToFile(Report, *(FPaths::ProjectSavedDir()/TEXT("BikeSettings.txt")));
	}
	if (!Samples.IsEmpty()) FFileHelper::SaveStringToFile(Samples, *(FPaths::ProjectSavedDir()/TEXT("BikeRide.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
#if UE_TRACE_ENABLED
	// Close a diagnostic file while the engine and plugins are still running.
	if (FParse::Param(FCommandLine::Get(), TEXT("DIKTMTrace"))) FTraceAuxiliary::Stop();
#endif
	Step = 1000;
	UE_LOG(LogDeadIron, Display, TEXT("BIKE TEST: %s"), bFailed ? TEXT("FAILED") : TEXT("PASS"));
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIBikeTest::TraceFrame(const TCHAR* Where)
{
	const ADIBike* B = Bike.Get();
	if (!B) return;
	UE_LOG(LogDeadIron, Display, TEXT("bike trace %s t %.3f: %s"), Where, Age - StepAt, *B->TestTrace());
}

void ADIBikeTest::OnBikeHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
	if (Step < 3 || Step > 4) return;
	UE_LOG(LogDeadIron, Display, TEXT("bike hit t %.3f step %d: %s on %s.%s (%s) impulse %.0f N s at %s normal %s"), Age - StepAt, Step, Mine ? *Mine->GetName() : TEXT("?"),
		Other ? *Other->GetName() : TEXT("?"), OtherComp ? *OtherComp->GetName() : TEXT("?"), OtherComp ? *UEnum::GetValueAsString(OtherComp->GetCollisionObjectType()) : TEXT("?"),
		Impulse.Size() * 0.01, *Hit.ImpactPoint.ToString(), *Hit.ImpactNormal.ToString());
}

void ADIBikeTest::SetBog(bool bOn)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks || bOn == bBog) return;
	if (bOn)
	{
		const ADIBike* B = Bike.Get();
		if (!B) return;
		// (The estate hands the trucks, and so the bikes, its own ground; elsewhere they read traces onto the level.)
		Bog.Inner = Trucks->GetTerrain() ? Trucks->GetTerrain() : &Trucks->Traces();
		const DeadIronSim::V3 At = DITruckFrame::FromUnreal(B->GetActorLocation());
		Bog.X = At.x;
		Bog.Z = At.z;
		Trucks->SetTerrain(&Bog);
	}
	else
		Trucks->SetTerrain(Bog.Inner == &Trucks->Traces() ? nullptr : Bog.Inner);
	bBog = bOn;
}

bool ADIBikeTest::ClearRun(const FVector& At, float YawDeg) const
{
	// 60 m ahead clear at a rider's height (no wall, truck, tree or bank in the way), and the ground under it all the way.
	const FVector Ahead = FRotator(0.f, YawDeg, 0.f).Vector();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBikeTestRun), false, this);
	if (const UWorld* W = GetWorld())
		if (const APlayerController* PC = W->GetFirstPlayerController())
			if (const APawn* Me = PC->GetPawn()) Q.AddIgnoredActor(Me);
	for (const ADIBike* B : TActorRange<ADIBike>(GetWorld())) Q.AddIgnoredActor(B);
	FHitResult Hit;
	const FVector From = At + FVector(0, 0, 110);
	if (GetWorld()->SweepSingleByChannel(Hit, From, From + Ahead * 6000.0, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(60.f), Q)) return false;
	for (int32 I = 0; I <= 6; ++I)
	{
		const FVector P = At + Ahead * (1000.0 * I);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 300), P - FVector(0, 0, 600), ECC_Visibility, Q)) return false;
		if (FMath::Abs(Hit.ImpactPoint.Z - At.Z) > 400.0) return false;   // (no cliff or deep gully)
	}
	return true;
}

void ADIBikeTest::Ride(float Throttle, float Front, float Rear)
{
	ADIBike* B = Bike.Get();
	if (!B) return;
	FDIBikeInput In;
	In.Throttle = Throttle;
	In.Front = Front;
	In.Rear = Rear;
	B->TestInput(&In);
}

void ADIBikeTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Step >= 1000) return;
	if (Age > 180.0) { Fail(TEXT("time"), FString::Printf(TEXT("stuck at step %d after 3 minutes"), Step)); return; }
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	UDIBikeSubsystem* Bikes = UDIBikeSubsystem::Get(this);
	UDIMudSubsystem* Mud = UDIMudSubsystem::Get(this);
	ADIBike* B = Bike.Get();
	const double In = Age - StepAt;
	if (Step > 0 && !B) { Fail(TEXT("bike"), TEXT("the bike went")); return; }
	// Optional sustained 40 mph ride replaces the short braking and bog checks.
	if (Step == 3 && Road.Num())
	{
		// Separate diagnostic passes so readback and GPU timestamps never contaminate timing runs.
		if (PC && int(In) != int(In - DeltaSeconds))
		{
			const int32 Second = int(In);
#if CPUPROFILERTRACE_ENABLED
			// Align Insights time with the actual crossing sample in BikeRide.csv.
			TRACE_CPUPROFILER_EVENT_SCOPE_TEXT(*FString::Printf(TEXT("KTM_Ride_%02d"), Second));
#endif
#if !UE_BUILD_SHIPPING
			if (FParse::Param(FCommandLine::Get(), TEXT("DIKTMMemory")))
			{
				// Enumerating resources takes a global lock. Diagnostic rides only.
				const auto& Stream = IStreamingManager::Get().GetRenderAssetStreamingManager();
				UE_LOG(LogDeadIron, Display, TEXT("KTM pool %d %lld %lld %lld %d"), Second,
					Stream.GetPoolSize(), Stream.GetRequiredPoolSize(), Stream.GetMemoryOverBudget(), Stream.GetNumWantingResources());
#if RHI_ENABLE_RESOURCE_INFO
				TArray<TSharedPtr<FRHIResourceStats>> Resources;
				RHIGetTrackedResourceStats(Resources);
				TMap<FName, uint64> ByName;
				for (const auto& Resource : Resources)
					if (Resource.IsValid() && !Resource->bMarkedForDelete &&
						(Resource->Flags.Contains(TEXT("Reserved")) || Resource->Name.ToString().StartsWith(TEXT("GPUScene."))))
						ByName.FindOrAdd(Resource->Name) += Resource->SizeInBytes;
				for (const auto& Item : ByName)
					if (Item.Value > 0)
					{
						UE_LOG(LogDeadIron, Display, TEXT("KTM memory %d %llu %s"), Second, Item.Value, *Item.Key.ToString());
					}
#endif
			}
			if ((Second == 40 || Second == 52) && FParse::Param(FCommandLine::Get(), TEXT("DIKTMVSM")))
				PC->ConsoleCommand(Second == 40 ? TEXT("r.Shadow.Virtual.AccumulateStats -1") : TEXT("r.Shadow.Virtual.AccumulateStats 0"));
#endif
			if (Second >= 44 && Second <= 48 && FParse::Param(FCommandLine::Get(), TEXT("DIKTMPeakGPU")))
				PC->ConsoleCommand(TEXT("ProfileGPU"));
			if ((Second == 8 || Second == 27 || Second == 48 || Second == 64) &&
				FParse::Param(FCommandLine::Get(), TEXT("DIKTMGPU")))
				PC->ConsoleCommand(TEXT("ProfileGPU"));
			if ((Second == 5 || Second == 23 || Second == 45 || Second == 61) &&
				FParse::Param(FCommandLine::Get(), TEXT("DIKTMShots")))
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("KTM_%02d.png"), Second), false, false);
		}
		const FVector Pos = B->GetActorLocation();
		while (RoadAt + 1 < Road.Num() && FVector::DistSquared2D(Road[RoadAt + 1], Pos) < FVector::DistSquared2D(Road[RoadAt], Pos))
			++RoadAt;
#if !UE_BUILD_SHIPPING
		if (In >= 40. && In < 52. && FParse::Param(FCommandLine::Get(), TEXT("DIKTMVSM")))
		{
			UE_LOG(LogDeadIron, Display, TEXT("KTM pages %.5f %d"), In, RoadAt);
			if (FParse::Param(FCommandLine::Get(), TEXT("DIKTMCasters")))
			{
				if (In >= 44. && In - DeltaSeconds < 44.)
				{
					PC->ConsoleCommand(TEXT("r.Shadow.Virtual.NonNanite.LargeInstancePageAreaThreshold 4"));
					PC->ConsoleCommand(TEXT("r.Shadow.Virtual.NonNanite.NumPageAreaDiagSlots -1"));
				}
				if (In >= 48. && In - DeltaSeconds < 48.)
					PC->ConsoleCommand(TEXT("r.Shadow.Virtual.NonNanite.NumPageAreaDiagSlots 0"));
				// Component flags are candidates. Only the renderer knows actual page overlap.
				for (const double At : {45.5, 45.9, 46.3})
				{
					if (In < At || In - DeltaSeconds >= At) continue;
					for (TActorIterator<AActor> It(W); It; ++It)
					{
						TInlineComponentArray<UPrimitiveComponent*> Parts(*It);
						for (const auto* Part : Parts)
						{
							if (!IsValid(Part) || !Part->IsRegistered() || !Part->CastShadow || !Part->bCastDynamicShadow ||
								(!Part->IsVisible() && !Part->bCastHiddenShadow)) continue;
							const double Dist = FMath::Sqrt(Part->Bounds.GetBox().ComputeSquaredDistanceToPoint(Pos));
							if (Dist > 30000.) continue;
							const auto* Mesh = Cast<UStaticMeshComponent>(Part);
							const auto* ISM = Cast<UInstancedStaticMeshComponent>(Part);
							UE_LOG(LogDeadIron, Display, TEXT("KTM caster %.1f %.2f %.2f %d %d %d %d %d %d %s %s %s %s"),
								At, Dist / 100., Part->Bounds.SphereRadius / 100., Part->IsRenderTransformDirty() ? 1 : 0,
								Part->IsRenderInstancesDirty() ? 1 : 0, Part->IsRenderStateDirty() ? 1 : 0,
								int32(Part->ShadowCacheInvalidationBehavior), Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->HasValidNaniteData() ? 1 : 0,
								ISM ? ISM->GetInstanceCount() : 1, *It->GetName(), *Part->GetName(), *Part->GetClass()->GetName(),
								*GetNameSafe(Mesh ? Mesh->GetStaticMesh() : nullptr));
						}
					}
				}
			}
		}
#endif
		const double Speed = B->SpeedMs();
		// Reach the same streamed cells at a different time to separate spatial from periodic hitches.
		static const bool bSlowCheck = FParse::Param(FCommandLine::Get(), TEXT("DIKTMSlow"));
		const double Target = bSlowCheck ? 15.65 : 17.88;
		// Look six waypoints ahead (about 24 m).
		const FVector To = Road[FMath::Min(RoadAt + 6, Road.Num() - 1)] - Pos;
		const double Off = FMath::FindDeltaAngleDegrees((-B->GetActorRightVector()).Rotation().Yaw, To.Rotation().Yaw);
		FDIBikeInput Input;
		Input.Throttle = FMath::Clamp(float(0.19 + (Target - Speed) * 0.115), 0.f, 0.55f);
		Input.Front = FMath::Clamp(float((Speed - (bSlowCheck ? 16.17 : 18.4)) * 0.09), 0.f, 0.35f);
		Input.Lean = FMath::Clamp(float(Off / 23.), -0.55f, 0.55f);
		B->TestInput(&Input);
		Samples += FString::Printf(TEXT("%.4f,%.4f,%.3f,%.3f,%.3f,%.3f,%d,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d\n"),
			In, FApp::GetDeltaTime() * 1000., Speed, FPlatformTime::ToMilliseconds(GGameThreadTime),
			FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)),
			RoadAt, Pos.X, Pos.Y, Off, BeforeMs, ActorMs, AfterMs, OutsideMs, GCMs,
			DIRideTiming::Previous.Visual, DIRideTiming::Previous.Build, DIRideTiming::Previous.Retire,
			DIRideTiming::Previous.Append, DIRideTiming::Previous.Rut, DIRideTiming::Previous.Cover, DIRideTiming::Previous.Tracks,
			TailMs, GapMs, LeadMs, FPlatformTime::ToMilliseconds(GGameThreadWaitTime),
			FPlatformTime::ToMilliseconds(GRenderThreadWaitTime), FPlatformTime::ToMilliseconds(GRHIThreadTime),
			FPlatformTime::ToMilliseconds(GSwapBufferTime), FPlatformTime::ToMilliseconds(GGameThreadTimeCriticalPath),
			FPlatformTime::ToMilliseconds(GRenderThreadTimeCriticalPath),
			DIRideTiming::Previous.bSunTurned ? 1 : 0);
		if (int(In) != int(In - DeltaSeconds))
		{
			UE_LOG(LogDeadIron, Display, TEXT("KTM t %.1f mph %.1f road %d error %.1fm angle %.1f first %d"),
				In, Speed * 2.23694, RoadAt, FVector::Dist2D(Pos, Road[RoadAt]) / 100., Off, B->InFirstPerson());
		}
		if (B->IsDown() || !B->HasRider()) { Fail(TEXT("road"), TEXT("fell")); return; }
		if (In >= (bSlowCheck ? 82. : 70.)) Quit();
		return;
	}
	if (Step >= 3 && Step <= 4)
	{
		RideTime += DeltaSeconds;
		++RideFrames;
		if (!bHitsBound)
		{
			// (Chaos's hits on the bike's welded frame box and stops come to its root.)
			if (UPrimitiveComponent* Rt = Cast<UPrimitiveComponent>(B->GetRootComponent()))
			{
				Rt->SetNotifyRigidBodyCollision(true);
				for (USceneComponent* C : Rt->GetAttachChildren())
					if (UPrimitiveComponent* P = Cast<UPrimitiveComponent>(C)) P->SetNotifyRigidBodyCollision(true);
				Rt->OnComponentHit.AddDynamic(this, &ADIBikeTest::OnBikeHit);
			}
			bHitsBound = true;
		}
		if (Step == 4 || B->SpeedMs() < BogInMs + 1.0) TraceFrame(Step == 3 ? TEXT("ride") : TEXT("bog"));
		if (B->IsDown()) { Fail(Step == 3 ? TEXT("ride") : TEXT("bog"), FString::Printf(TEXT("came off at %.1f m/s: %s"), B->SpeedMs(), *B->TestLine())); return; }
	}
	switch (Step)
	{
	case 0:
	{
		APawn* Me = PC ? PC->GetPawn() : nullptr;
		if (In < 10.0 || !Me || !Bikes || Bikes->All().Num() == 0) return;
		// -DIBikeTest=<id> rides that bike (M4: each bought one), else the lean-to's first.
		ADIBike* First = Bikes->All()[0].Get();
		FString Want;
		if (FParse::Value(FCommandLine::Get(), TEXT("DIBikeTest="), Want) && !Want.IsEmpty())
		{
			First = nullptr;
			for (ADIBike* Each : Bikes->All())
				if (IsValid(Each) && Each->BikeId.ToString() == Want) First = Each;
			if (!First)
			{
				Fail(TEXT("leanto"), FString::Printf(TEXT("no bike '%s' in the lean-to"), *Want));
				return;
			}
		}
		if (!IsValid(First)) return;
		if (!bLookedAtLeanTo)
		{
			// As the lean-to left it (0.20.1: hung upside down under its roof, the person's picture): upright but for
			// its stand's lean, its wheels on the floor, no part higher than a bike.
			bLookedAtLeanTo = true;
			FBox Drawn(ForceInit);
			TArray<UStaticMeshComponent*> Parts;
			First->GetComponents<UStaticMeshComponent>(Parts);
			for (const UStaticMeshComponent* C : Parts)
				if (C->GetStaticMesh()) Drawn += C->Bounds.GetBox();
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBikeTestFloor), false, First);
			Q.AddIgnoredActor(Me);
			FHitResult Hit;
			const FVector L = First->GetActorLocation();
			const bool bFloor = W->LineTraceSingleByChannel(Hit, L + FVector(0, 0, 50), L - FVector(0, 0, 500), ECC_Visibility, Q);
			const double Floor = bFloor ? Hit.ImpactPoint.Z : L.Z - 80.0;
			const double UpZ = First->GetActorQuat().GetAxisZ().Z;
			const FString Seen = FString::Printf(TEXT("at %s rot %s, up %.2f, parts %.0f..%.0f cm over the floor (%s), %d meshes, %s"),
				*L.ToCompactString(), *First->GetActorRotation().ToCompactString(), UpZ, Drawn.Min.Z - Floor, Drawn.Max.Z - Floor,
				bFloor && Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("no floor found"), Parts.Num(), *First->TestLine());
			if (!Drawn.IsValid || UpZ < 0.9 || FMath::Abs(Drawn.Min.Z - Floor) > 15.0 || Drawn.Max.Z - Floor > 160.0)
			{
				Fail(TEXT("leanto"), Seen);
				return;
			}
			Pass(TEXT("leanto"), Seen);
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("DIKTMProfile")))
		{
			// Start beside the yard on the Estate road. Use the recorded ground elevation
			// to place the bike, then use its own chassis simulation and rider controls.
			DeadIronSim::Json Map;
			std::string Error;
			const FString Path = FPaths::ProjectDir() / TEXT("Data/Maps/Estate/features.json");
			if (DeadIronSim::Json::ParseFile(TCHAR_TO_UTF8(*Path), Map, &Error))
			{
				if (const DeadIronSim::Json* Ways = Map.Get("ways"))
				for (const auto& Way : Ways->A)
				{
					if (Way.Str("id") != "359814728") continue;
					const auto* Points = Way.Get("line");
					const auto* Heights = Way.Get("y");
					if (!Points || !Heights || Points->Size() != Heights->Size()) break;
					for (int32 I = 58; I < int32(Points->Size()); ++I)
					{
						const auto& XY = Points->A[I];
						Road.Emplace(XY.At(0) * 100., XY.At(1) * 100., Heights->A[I].N * 100. + 150.);
					}
					break;
				}
			}
			if (Road.Num() < 400) { Fail(TEXT("road"), TEXT("missing or short estate road")); return; }
			First->PlaceAt(Road[0], (Road[2] - Road[0]).Rotation().Yaw);
			Bike = First;
		}
		// A clear run of the estate near the player: 15 to 55 m out, any way round.
		for (; Tried < 96 && !Bike.IsValid(); ++Tried)
		{
			const int32 R = Tried / 16, I = Tried % 16;
			const float Yaw = I * 22.5f;
			FVector At = Me->GetActorLocation() + FRotator(0.f, Yaw + 90.f, 0.f).Vector() * (1500.f + R * 800.f);
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIBikeTestSpot), false, Me);
			if (!W->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 3000), At - FVector(0, 0, 3000), ECC_Visibility, Q)) continue;
			At = Hit.ImpactPoint;
			if (!ClearRun(At, Yaw)) continue;
			First->PlaceAt(At, Yaw);
			Bike = First;
			UE_LOG(LogDeadIron, Display, TEXT("bike test: the %s stood at %s facing %.0f"), *First->BikeId.ToString(), *At.ToCompactString(), Yaw);
		}
		if (!Bike.IsValid()) { Fail(TEXT("start"), TEXT("no clear 60 m run within 55 m of the player")); return; }
		Walker = Me;
		Next();
		return;
	}
	case 1:
		if (In < 1.5) return;
		if (!B->Board(Walker.Get())) { Fail(TEXT("board"), TEXT("Board refused")); return; }
		Next();
		return;
	case 2:
		if (In < 0.5) return;
		if (PC->GetPawn() != B) { Fail(TEXT("board"), TEXT("the player is not riding it")); return; }
		if (!bAskedStart)
		{
			bAskedStart = true;
			Pass(TEXT("board"));
			B->TestEngine(true);
			return;
		}
		if (!B->Shown().bEngine)
		{
			if (In > 8.0) Fail(TEXT("engine"), FString::Printf(TEXT("not running 8 s after the starter: %s"), *B->TestLine()));
			return;
		}
		Pass(TEXT("engine"));
		Ride(0.5f);
		MostSpeed = 0.0;
		Next();
		return;
	case 3:
		MostSpeed = FMath::Max(MostSpeed, double(B->SpeedMs()));
		if (In < 5.0) return;
		if (!bSlowing)
		{
			if (MostSpeed < 4.0) { Fail(TEXT("ride"), FString::Printf(TEXT("only %.1f m/s at half throttle: %s"), MostSpeed, *B->TestLine())); return; }
			Pass(TEXT("ride"), FString::Printf(TEXT("%.1f m/s after 5 s at half throttle: %s"), B->SpeedMs(), *B->TestLine()));
			// Into the bog as a rider would: off the throttle and down to a walking-pace-and-a-bit first. Flat out from
			// 20 m/s it met the bog wherever the run was, and on the estate that was over a crest: the bike flew off it nose
			// down with only the front wheel landing in the mud, and came down crossed up (0.20.2 bike test, traced 19 Dec).
			// Riding off a crest belongs to the jumps (pitch in the air), not to this check.
			// (The front brake: a locked back wheel steps out by design, and on the estate's cambers it spun the hands-off
			// rider round and off before the bog, 5 runs in 5, 19 Dec. bike_dirt_test "braking from speed on a camber".)
			bSlowing = true;
			SlowAt = Age;
			Ride(0.f, 0.5f, 0.f);
			return;
		}
		if (B->SpeedMs() > BogInMs)
		{
			if (Age - SlowAt > 10.0) Fail(TEXT("bog"), FString::Printf(TEXT("still %.1f m/s after 10 s on the brakes: %s"), B->SpeedMs(), *B->TestLine()));
			return;
		}
		SetBog(true);
		BitsAtBog = Mud ? Mud->BikeBitsThrown() : 0;
		B->TestStand(true);
		Ride(1.f);
		MostSink = 0.0;
		Next();
		return;
	case 4:
		MostSink = FMath::Max(MostSink, double(B->Shown().Sink[1]));
		bStoodUp |= B->Shown().bStanding;
		if (In < 5.0) return;
		if (MostSink < 0.01) { Fail(TEXT("bog"), FString::Printf(TEXT("the back wheel sank only %.0f mm: %s"), MostSink * 1000.0, *B->TestLine())); return; }
		Pass(TEXT("bog"), FString::Printf(TEXT("back wheel sank %.0f mm, %.1f m/s flat out: %s"), MostSink * 1000.0, B->SpeedMs(), *B->TestLine()));
		{
			const int64 Bits = Mud ? Mud->BikeBitsThrown() - BitsAtBog : 0;
			if (Bits < 50) { Fail(TEXT("roost"), FString::Printf(TEXT("its wheels threw %lld bits of mud in the bog"), (long long)Bits)); return; }
			Pass(TEXT("roost"), FString::Printf(TEXT("%lld bits of mud thrown in 5 s"), (long long)Bits));
			// [Bikes M8] Its own coat: a tile of the mud atlas and its box round it, so the mud it meets sticks.
			const int32 Tile = Mud ? Mud->BikeTileOf(B) : 0;
			if (Tile <= 0) { Fail(TEXT("coat"), TEXT("the bike has no mud coat tile (more trucks near than tiles?)")); return; }
			Pass(TEXT("coat"), FString::Printf(TEXT("coat tile %d"), Tile));
		}
		if (!bStoodUp) { Fail(TEXT("stand"), TEXT("the rider never stood up")); return; }
		Pass(TEXT("stand"));
		B->TestStand(false);
		Ride(0.f, 0.6f, 1.f);
		Next();
		return;
	case 5:
		if (B->SpeedMs() > 1.0f)
		{
			if (In > 10.0) Fail(TEXT("stop"), FString::Printf(TEXT("still %.1f m/s after 10 s of brakes"), B->SpeedMs()));
			return;
		}
		Pass(TEXT("stop"));
		SetBog(false);
		B->TestInput(nullptr);
		// [M3] Thrown off where it stopped (as a fall does), then straight back on with the Board key's respawn.
		B->TestThrowOff();
		Next();
		return;
	case 6:
		if (In < 1.6) return;
		if (!B->HasRider())
		{
			if (!B->CanRespawn(Walker.Get())) { Fail(TEXT("respawn"), TEXT("thrown off, but no respawn on it offered")); return; }
			if (!B->RespawnOn(Walker.Get())) { Fail(TEXT("respawn"), TEXT("RespawnOn refused")); return; }
			return;
		}
		if (PC->GetPawn() != B || B->RiderPawn() != Walker.Get()) { Fail(TEXT("respawn"), TEXT("the player is not back on the bike")); return; }
		if (!B->EngineRunning())
		{
			if (In > 8.0) Fail(TEXT("respawn"), FString::Printf(TEXT("back on, but the engine not running 6 s later: %s"), *B->TestLine()));
			return;
		}
		Pass(TEXT("respawn"), FString::Printf(TEXT("back on it, upright (roll %.1f deg), engine running %.1f s after the fall"), B->GetActorRotation().Roll, In));
		{
			// Off, and left on its stand facing its way (as the Board key leaves it).
			const FVector Nose = B->GetActorQuat().RotateVector(FVector(0.0, -1.0, 0.0));
			B->PlaceAt(B->GetActorLocation(), float(FMath::RadiansToDegrees(FMath::Atan2(Nose.Y, Nose.X))));
		}
		Next();
		return;
	case 7:
		if (In < 1.0) return;
		if (!PC || PC->GetPawn() != Walker.Get() || B->HasRider()) { Fail(TEXT("leave"), TEXT("the player is not back on foot")); return; }
		Pass(TEXT("leave"));
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS bike:fps: %.1f fps while riding (%d frames)"), RideTime > 0 ? RideFrames / RideTime : 0.0, RideFrames);
		Quit();
		return;
	default:
		return;
	}
}
