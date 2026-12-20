// Frame-rate probes for the play check (Game/DIPlayTest, Docs/Performance.md):
//   FWindow  each thread's time over a run of frames (game, render, RHI, GPU), with the frame's average, 1% low and worst.
//   Census   what the world holds round the camera, logged as "DI PERF census ..." lines: actors and what ticks, what is
//            drawn by kind (Nanite or not, triangles of what isn't), instanced meshes' instances, procedural meshes,
//            Niagara systems running, lights and their shadows, dynamic material instances.
//   FSweep   one variable at a time (Data/Perf/sweep.txt: a console variable, a show flag or the game paused), each
//            held a few seconds with the view still, timed against the unchanged picture either side of it:
//            "DI PERF try <label>: ... | vs base: frame -3.1 ms, GPU -3.0 ms ...". CSV events mark each try, so a capture
//            taken with -csvGpuStats splits by pass (Tools/perf/csv_sweep.py).
#pragma once

#include "CoreMinimal.h"

class UWorld;
class APlayerController;

namespace DIPerfProbe
{
struct FWindow
{
	TArray<float> Frames;
	double Game = 0, Render = 0, Rhi = 0, Gpu = 0;

	void Reset();
	// One frame, its time as the game saw it (ms); each thread's time is read from the engine's last frame.
	void Add(float FrameMs);
	int32 Num() const { return Frames.Num(); }
	float Avg() const;
	float P99() const;
	float Worst() const;
	double GameMs() const { return Num() ? Game / Num() : 0.0; }
	double RenderMs() const { return Num() ? Render / Num() : 0.0; }
	double RhiMs() const { return Num() ? Rhi / Num() : 0.0; }
	double GpuMs() const { return Num() ? Gpu / Num() : 0.0; }
	// "25.1 ms (39.8 fps), 1% low 31.0 ms, worst 40.2 ms; GPU 24.0, game 9.1, render 8.0, RHI 5.0 ms"
	FString Text() const;
	// What bounds the frame: the slowest of GPU, game, render and RHI by name.
	const TCHAR* Bound() const;
};

// Logs what the world holds (see above). Eye: the camera, for the counts nearer than 100 m.
void Census(UWorld* World, const FVector& Eye, const FString& Label);

// The sweep (see above). Begin, then Tick each frame until it says it's done (everything it changed put back).
class FSweep
{
public:
	bool Begin(UWorld* World, APlayerController* PC);
	// True once every try is done.
	bool Tick(float DeltaSeconds);
	// Puts back whatever is changed now (quit mid-sweep).
	void Abort();

	static constexpr double Settle = 2.0, Hold = 4.0;
	static constexpr int32 BaseEvery = 5;

private:
	struct FTry
	{
		FString Label;
		FString Command;   // "r.X 0", "ShowFlag.X 0", "pause", "" (the unchanged picture)
		FString Undo;
	};
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<APlayerController> PC;
	TArray<FTry> Tries;
	int32 At = -1;
	double In = 0.0;
	bool bApplied = false;
	FWindow Win, Base;
	bool bHaveBase = false;
	FString HeldDynRes;   // r.DynamicRes.OperationMode as the player had it (off for the sweep: it would eat the savings)

	void Apply(FTry& T);
	void Undo(FTry& T);
	void Report(const FTry& T);
};
}
