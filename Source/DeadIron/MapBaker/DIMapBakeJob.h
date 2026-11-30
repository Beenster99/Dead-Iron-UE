// THE MAP BAKER RUNNING (map baker M3, Docs/MapBaker.md): the Make a map menu's Bake, Export and Import
// buttons each start one of Tools/mapbaker's Python tools in the background with the Python the game ships
// (Python/ beside the game; a developer's own python where that isn't there) and read its lines as they
// come: "BAKE <percent> <what>" for progress, then "BAKE DONE <folder>" / "BAKE FAILED <why>" (bake.py),
// or "MAPFILE DONE <path>" / "MAPFILE FAILED <why>" (mapfile.py). Nothing waits on it: the menu polls.
#pragma once

#include "CoreMinimal.h"

class FDIMapBakeJob
{
public:
	~FDIMapBakeJob();

	// One job at a time, the whole game's.
	static FDIMapBakeJob& Get();

	struct FBake
	{
		FString Name;	   // what the player called it
		FString Place;	   // what they typed: a place, a grid reference or "lat, lon"
		int32 SizeM = 6000;
		double Shorten = 1.0;
		int32 Seed = 0;	   // 0: the baker picks one
	};
	bool StartBake(const FBake& B);
	bool StartExport(const FString& PackDir, const FString& File);
	bool StartImport(const FString& File);
	void Cancel();

	// Reads what the tool has printed since; true while it runs.
	bool Poll();
	bool IsRunning() const { return Proc.IsValid(); }

	enum class EKind : uint8 { None, Bake, Export, Import };
	EKind Kind = EKind::None;
	float Percent = 0.f;
	FString What;		// the latest step ("survey tile 2 of 3")
	// A bake's lines also say its step: "BAKE 34.0 [3/8 48] Heights: LiDAR tile 5 of 12" (bake.py Progress).
	int32 Step = 0, Steps = 0;	   // 3 of 8 (0: not said)
	float StepPercent = 0.f;	   // how far through this step
	FString StepName, Detail;	   // "Heights", "LiDAR tile 5 of 12: 3.2 MB in (0:41)"
	double StartedAt = 0.0, LastNewsAt = 0.0;	 // FPlatformTime::Seconds: the start, and the last line from it
	bool bDone = false, bFailed = false;
	FString Result;		// the pack folder or file made, or why it failed

	// Where the game's Python and the tools are, and the folder exported maps go to (and imports come from).
	static FString PythonExe();
	static FString ToolsDir();
	static FString MapFilesDir();
	static bool HasPython();

private:
	bool Launch(EKind K, const FString& Args);
	void Line(const FString& L);
	FProcHandle Proc;
	void* ReadPipe = nullptr;
	void* WritePipe = nullptr;
	FString Pending;
	TArray<FString> Tail;	// the last lines, for a failure with no reason given
};
