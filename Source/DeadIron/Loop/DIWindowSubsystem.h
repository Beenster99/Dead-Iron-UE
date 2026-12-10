// CLOSING THE GAME LOOP, stage L5 (Docs/Loop.md "Weather windows"): the season decides when a wreck is in
// reach, in the world.
//
//   - Host, every couple of seconds: each rumoured wreck the director has out (a deal with a lie) gets its
//     window (Sim/Loop/Window.h) from its place, the weather now (ADIWeather's state: the spate, the ground's
//     wetness, the snow and frost at its height) and what the team's trucks can do between them (stage L0's
//     capability lists). Its job card's brief ends with the outlook ("Getting in: Shut: the burn is up over
//     it. Likely open again about 06:00 tomorrow."), rewritten when it changes (UDIContractSubsystem::
//     HostRebrief); an offer whose window is shut is held on the board while it waits (HostHold).
//   - The caller says it on the radio (UDIDirectorSubsystem::FirstCall adds CallerLine), the despatcher's
//     sheet has it ("getting in"), and the shed radio reads the outlooks after the forecast (RadioWords).
//   - A wreck left waiting ages: rust for wet hours, rust and silt under water, capped (Weathering), put
//     on its parts' finishes as it goes, so the survey shows it.
//   - Saved: section "windows", each deal's wait.
//
// Checks: SimTest/Loop/window_test (the rules); -DILoopTest=host's "window" step (a dealt wreck shut and
// open again with the weather, its card saying so).
#pragma once

#include "CoreMinimal.h"
#include "Sim/Loop/Window.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIWindowSubsystem.generated.h"

class ADITruck;
namespace DeadIronDirector
{
struct Deal;
struct Site;
}

UCLASS()
class UDIWindowSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIWindowSubsystem* Get(const UObject* WorldContext);
	// Data/Loop/loop.json "window", read once.
	static const DeadIronLoop::WindowTuning& Tune();
	// What a brief's outlook starts with.
	static const TCHAR* OutlookMark;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Every machine: a deal's place (its window), the team's fleet, and the outlook now.
	DeadIronLoop::Place PlaceOf(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S) const;
	DeadIronLoop::WindowFleet TeamFleet() const;
	bool OutlookOf(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S, DeadIronLoop::Outlook& Out) const;
	// What the caller says of it ("" none), the job card's line, the despatcher's sheet line.
	FString CallerLine(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S) const;
	FString CardLine(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S) const;
	// The shed radio, after the forecast: the open wreck jobs' outlooks ("" none).
	FString RadioWords() const;
	// The clock's hour now (for the lines).
	double ClockNow() const;

	// Host: a deal's wait so far (the checks).
	const DeadIronLoop::Weathering* WaitOf(int32 Deal) const { return Waits.Find(Deal); }
	// Host: look again now (the checks, after changing the weather).
	void HostRefresh();

	void SaveTo(TArray<uint8>& Out) const;
	void LoadFrom(const TArray<uint8>& In);

private:
	TMap<int32, DeadIronLoop::Weathering> Waits;
	// What has been put on each deal's wreck so far, and which wreck (a wreck stood again starts afresh).
	struct FApplied
	{
		TWeakObjectPtr<ADITruck> Truck;
		double Rust = 0, Grime = 0;
	};
	TMap<int32, FApplied> Applied;
	double LastHours = -1;
	float Every = 0.f;
	void HostStep(double Dh, float Seconds);
	void HostAge(int32 Deal, const DeadIronLoop::Weathering& W);
};
