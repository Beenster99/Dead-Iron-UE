#pragma once

#include "CoreMinimal.h"

// Game thread only. Totals across foliage actors, cleared at the next world tick.
namespace DIRideTiming
{
	struct FIntervals
	{
		bool bSunTurned = false;
		double Visual = 0, Build = 0, Retire = 0, Append = 0, Rut = 0, Cover = 0, Tracks = 0;
	};
	inline FIntervals Current, Previous;
	inline bool bActive = false;
	struct FMeasure
	{
		double& Ms;
		double Start;
		explicit FMeasure(double& InMs) : Ms(InMs), Start(bActive ? FPlatformTime::Seconds() : 0.) {}
		~FMeasure() { if (Start) Ms += (FPlatformTime::Seconds() - Start) * 1000.; }
	};
}
