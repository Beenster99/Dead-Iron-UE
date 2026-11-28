// The overhead hoist's hands-off check, in the packaged game or the editor (-DIHoistTest;
// Tools/hoist_test.ps1, Docs/Hoist.md). It does what a player does with the real keys (the player's own
// bindings, Game/DIKeys.h, pressed as key events):
//   hoist:found       the shed has its hoist, its remote in its cradle, and a Ranger in the bay
//   hoist:drive-under her back bumper brought under the runway (as a player backs her there; the check
//                     moves her, then lets her settle)
//   hoist:take        looking at the cradle, Left mouse takes the remote into the hand
//   hoist:travel      the arrow keys run the trolley along the beam to over her bumper
//   hoist:lower       the hook let down to her bumper
//   hoist:rig         Left mouse hooks her back bumper (the prompt says so first)
//   hoist:lift        Up held: her back comes up until her back wheels are all off the floor
//   hoist:hold        let go, she hangs there, still, under 10 t
//   hoist:let-down    Down held until she stands again and the hook offers to unhook
//   hoist:unrig       Left mouse unhooks her
//   hoist:stow        looking at the cradle, E hangs the remote back in it
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", then "DI TEST PASS hoist" if all
// passed. It quits. Started by ADIGameMode::BeginPlay.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/DIKeys.h"
#include "DIHoistTest.generated.h"

class ADIHoistRemote;
class ADIOverheadHoist;
class ADITruck;
class APlayerController;

UCLASS(NotPlaceable, Transient)
class ADIHoistTest : public AActor
{
	GENERATED_BODY()

public:
	ADIHoistTest();
	virtual void Tick(float DeltaSeconds) override;

	static void StartIfAsked(UWorld* World);

	static constexpr double Timeout = 240.0;

private:
	enum class EStep : uint8 { Arrive, Found, Under, Settle, Take, Travel, Lower, Rig, Lift, Hold, LetDown, Unrig, Stow, Done };
	EStep Step = EStep::Arrive;
	bool bDone = false, bAll = true, bTapped = false;
	double Age = 0.0, StepAge = 0.0;
	TWeakObjectPtr<ADITruck> Her;
	TWeakObjectPtr<ADIOverheadHoist> Hoist;
	TWeakObjectPtr<ADIHoistRemote> Remote;
	FVector BumperWas = FVector::ZeroVector;
	float PeakKg = 0.f;
	TSet<EDIKey> Held;
	TArray<TPair<EDIKey, int32>> Taps;

	void Go(EStep Next);
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	APlayerController* PC() const;
	void Key(EDIKey K, bool bDown);
	void Tap(EDIKey K);
	void LetGoAll();
	FString Hints() const;
	bool HintSays(const FString& Part) const;
	bool StandAndLook(APawn* Me, const FVector& Look, const FVector& From);
	// Her back bumper's middle (world), and how many of her back wheels are on the floor.
	FVector Bumper() const;
	int32 BackWheelsDown() const;
	// Hold the key that takes Now towards Want (along one axis), let go within Near; true once there.
	bool Toward(float Now, float Want, float Near, EDIKey Less, EDIKey More);
	// Stand beside the runway, near her bumper, looking so the beam runs to the right (Right: east).
	void StandByHook(APawn* Me);
};
