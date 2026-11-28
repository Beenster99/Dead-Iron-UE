// The engine crane's hands-off check (-DICraneTest; Tools/crane_test.ps1), in the packaged game or the
// editor as a game, on any map. It stands a crane on the floor in front of the start and works it:
//   crane:model     it is drawn with its own model (/Game/Workshop/Crane), not engine shapes
//   crane:pump      from right down, pumping the handle raises the boom to the top, a stroke at a time,
//                   the handle rocking and the hook rising; the parts stay on their pins
//   crane:release   the release button lets it back down to the bottom, slowly (12 s or more)
//   crane:castors   pushed sideways, its castors swivel round to trail and their wheels turn
// Pictures of it right down and right up go to Saved/CraneTest. Each step logs "DI TEST PASS <step>" or
// "DI TEST FAILED <step>: why"; "DI TEST PASS crane" at the end. Then it quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DICraneTest.generated.h"

class ADIEngineCrane;
class ACameraActor;

UCLASS(NotPlaceable, Transient)
class ADICraneTest : public AActor
{
	GENERATED_BODY()

public:
	ADICraneTest();
	virtual void Tick(float DeltaSeconds) override;

	// Spawns one if -DICraneTest is on the command line (host or standalone only).
	static void StartIfAsked(UWorld* World);

	static constexpr double Timeout = 150.0;

private:
	enum class EStep : uint8 { Settle, Down, Pump, Up, Release, Castors, Done };
	EStep Step = EStep::Settle;
	double Age = 0.0, StepAge = 0.0;
	bool bDone = false;
	TWeakObjectPtr<ADIEngineCrane> Crane;
	TWeakObjectPtr<ACameraActor> Camera;
	float HookLow = 0.f, LastBoom = 0.f, MostPump = 0.f;
	bool bSank = false;
	FVector Start = FVector::ZeroVector;

	void Pass(const FString& Name);
	void Fail(const FString& Name, const FString& Why);
	void Quit();
	void Shot(const FString& Name);
	void Next(EStep S);
	bool Attached(FString& Why) const;
};
