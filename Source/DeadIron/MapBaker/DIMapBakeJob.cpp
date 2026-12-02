#include "MapBaker/DIMapBakeJob.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformProperties.h"
#include "Map/DIMaps.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIMapBake, Log, All);

namespace
{
FString Quote(const FString& S) { return TEXT("\"") + S.Replace(TEXT("\""), TEXT("'")) + TEXT("\""); }
}

FDIMapBakeJob& FDIMapBakeJob::Get()
{
	static FDIMapBakeJob Job;
	return Job;
}

FDIMapBakeJob::~FDIMapBakeJob() { Cancel(); }

FString FDIMapBakeJob::PythonExe()
{
	// The packaged game's own (Tools/release/package.ps1 puts an embedded Python with numpy and Pillow there).
	const FString Own = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Python/python.exe"));
	if (FPaths::FileExists(Own)) return Own;
#if PLATFORM_WINDOWS
	return TEXT("python.exe");
#else
	return TEXT("/usr/bin/python3");
#endif
}

bool FDIMapBakeJob::HasPython()
{
	return FPaths::FileExists(FPaths::ProjectDir() / TEXT("Python/python.exe")) || !FPlatformProperties::RequiresCookedData();
}

FString FDIMapBakeJob::ToolsDir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Tools/mapbaker")); }

FString FDIMapBakeJob::MapFilesDir()
{
	// Somewhere a player can find with Explorer: Documents\Dead Iron maps.
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPlatformProcess::UserDir(), TEXT("Dead Iron maps")));
}

bool FDIMapBakeJob::Launch(EKind K, const FString& Args)
{
	if (IsRunning()) return false;
	Kind = K;
	Percent = 0.f;
	What.Reset();
	Step = Steps = 0;
	StepPercent = 0.f;
	StepName.Reset();
	Detail.Reset();
	Progress.Reset();
	bTestRun = false;
	StartedAt = LastNewsAt = FPlatformTime::Seconds();
	Result.Reset();
	Pending.Reset();
	Tail.Reset();
	bDone = bFailed = false;
	if (!FPlatformProcess::CreatePipe(ReadPipe, WritePipe))
	{
		bFailed = true;
		Result = TEXT("couldn't start the map baker");
		return false;
	}
	const FString Exe = PythonExe();
	UE_LOG(LogDIMapBake, Log, TEXT("map baker: %s %s"), *Exe, *Args);
	Proc = FPlatformProcess::CreateProc(*Exe, *Args, false, true, true, nullptr, -1, *ToolsDir(), WritePipe, nullptr);
	if (!Proc.IsValid())
	{
		FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
		ReadPipe = WritePipe = nullptr;
		bFailed = true;
		Result = TEXT("couldn't start Python for the map baker");
		return false;
	}
	return true;
}

bool FDIMapBakeJob::StartBake(const FBake& B)
{
	const FString Cache = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MapBakerCache"));
	FString Args = FString::Printf(TEXT("-I %s --name %s --find %s --size %d --shorten %g --out %s --cache %s"),
		*Quote(ToolsDir() / TEXT("bake.py")), *Quote(B.Name), *Quote(B.Place), B.SizeM, B.Shorten, *Quote(FDIMaps::BakedRoot()), *Quote(Cache));
	if (B.Seed > 0) Args += FString::Printf(TEXT(" --seed %d"), B.Seed);
	Baking = B;
	return Launch(EKind::Bake, Args);
}

bool FDIMapBakeJob::StartExport(const FString& PackDir, const FString& File)
{
	return Launch(EKind::Export, FString::Printf(TEXT("-I %s export %s %s"), *Quote(ToolsDir() / TEXT("mapfile.py")), *Quote(PackDir), *Quote(File)));
}

bool FDIMapBakeJob::StartImport(const FString& File)
{
	IFileManager::Get().MakeDirectory(*FDIMaps::BakedRoot(), true);
	return Launch(EKind::Import, FString::Printf(TEXT("-I %s import %s %s"), *Quote(ToolsDir() / TEXT("mapfile.py")), *Quote(File), *Quote(FDIMaps::BakedRoot())));
}

void FDIMapBakeJob::Cancel()
{
	if (bTestRun)
	{
		bTestRun = false;
		bFailed = true;
		Result = TEXT("stopped");
	}
	if (Proc.IsValid())
	{
		FPlatformProcess::TerminateProc(Proc, true);
		FPlatformProcess::CloseProc(Proc);
		Proc.Reset();
		bFailed = true;
		Result = TEXT("stopped");
	}
	if (ReadPipe || WritePipe) FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
	ReadPipe = WritePipe = nullptr;
}

void FDIMapBakeJob::Line(const FString& L)
{
	Tail.Add(L);
	if (Tail.Num() > 8) Tail.RemoveAt(0);
	FString Rest;
	if (L.StartsWith(TEXT("MAPFILE")))
	{
		if (L.Split(TEXT(" DONE "), nullptr, &Rest)) bDone = true, Result = Rest.TrimStartAndEnd(), Percent = 100.f;
		else if (L.Split(TEXT(" FAILED "), nullptr, &Rest)) bFailed = true, Result = Rest.TrimStartAndEnd();
		return;
	}
	// The baker's lines (Sim/Map/BakeProgress: the same reading SimTest checks against a real bake's).
	if (!Progress.Line(TCHAR_TO_UTF8(*L))) return;
	Percent = Progress.Percent;
	What = UTF8_TO_TCHAR(Progress.What.c_str());
	Step = Progress.Step;
	Steps = Progress.Steps;
	StepPercent = Progress.StepPercent;
	StepName = UTF8_TO_TCHAR(Progress.StepName.c_str());
	Detail = UTF8_TO_TCHAR(Progress.Detail.c_str());
	if (Progress.bDone) bDone = true, Result = UTF8_TO_TCHAR(Progress.Result.c_str());
	if (Progress.bFailed) bFailed = true, Result = UTF8_TO_TCHAR(Progress.Result.c_str());
	LastNewsAt = FPlatformTime::Seconds();
}

void FDIMapBakeJob::StartTest(const FBake& B)
{
	Cancel();
	Kind = EKind::Bake;
	Percent = StepPercent = 0.f;
	What.Reset();
	Step = Steps = 0;
	StepName.Reset();
	Detail.Reset();
	Progress.Reset();
	Baking = B;
	StartedAt = LastNewsAt = FPlatformTime::Seconds();
	Result.Reset();
	Tail.Reset();
	bDone = bFailed = false;
	bTestRun = true;
}

void FDIMapBakeJob::TestLine(const FString& L)
{
	if (bTestRun) Line(L);
}

bool FDIMapBakeJob::Poll()
{
	if (bTestRun)
	{
		if (!bDone && !bFailed) return true;
		bTestRun = false;
		return false;
	}
	if (!Proc.IsValid()) return false;
	Pending += FPlatformProcess::ReadPipe(ReadPipe);
	int32 At;
	while (Pending.FindChar(TEXT('\n'), At))
	{
		Line(Pending.Left(At).TrimEnd());
		Pending.RightChopInline(At + 1);
	}
	if (FPlatformProcess::IsProcRunning(Proc)) return true;
	Pending += FPlatformProcess::ReadPipe(ReadPipe);
	TArray<FString> Last;
	Pending.ParseIntoArrayLines(Last);
	for (const FString& L : Last) Line(L);
	Pending.Reset();
	int32 Code = 0;
	FPlatformProcess::GetProcReturnCode(Proc, &Code);
	FPlatformProcess::CloseProc(Proc);
	Proc.Reset();
	FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
	ReadPipe = WritePipe = nullptr;
	if (!bDone && !bFailed)
	{
		bFailed = true;
		Result = Tail.Num() ? Tail.Last() : FString::Printf(TEXT("the map baker stopped (%d)"), Code);
	}
	UE_LOG(LogDIMapBake, Log, TEXT("map baker: %s %s"), bDone ? TEXT("done:") : TEXT("failed:"), *Result);
	if (bDone && (Kind == EKind::Bake || Kind == EKind::Import)) FDIMaps::Refresh();
	return false;
}
