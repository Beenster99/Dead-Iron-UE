// The overhead hoist's hands-off check, in the packaged game or the editor (-DIHoistTest;
// Tools/hoist_test.ps1, Docs/Hoist.md). It does what a player does with the real keys (the player's own
// bindings, Game/DIKeys.h, pressed as key events):
//   hoist:found       the shed has its hoist, its remote in its cradle, and a Ranger in the bay
//   hoist:take        looking at the cradle, Left mouse takes the remote into the hand
// then for each of three points, her back bumper, her front bumper and her engine's lifting eye
// (hoist:back:..., hoist:front:..., hoist:engine:...; 0.5.2: the person couldn't get the hook to meet any):
//   under      she stays where she stands (the shed's travelling bridge goes to her: 2026-12-01, "move on
//              3 axes ... when we cant move a vehicle"; on a fixed runway the check moves her under it);
//              the hook's line to be left 40 and 80 cm off the bumpers, under the engine's eye
//   travel     Page Up / Page Down run the bridge along the shed to her, then the arrow keys the trolley
//              along the beam to over the point
//   lower      the hook let down to a little way over it (the prompt saying how to bring it there)
//   rig        Left mouse hooks it (the prompt says so first). Her engine, bolted in as she comes: the
//              hook meeting its eye says what still holds it; unbolted, Left mouse hooks it
//   lift       Up held: that end of her comes up until its wheels are off the floor (the engine: up out)
//   hold, let-down, unrig (the bumpers): she hangs still under 10 t, Down lets her down, Left mouse unhooks
//   hoist:stow        looking at the cradle, Left mouse hangs the remote back in it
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

	static constexpr double Timeout = 600.0;

private:
	enum class EStep : uint8 { Arrive, Found, Under, Settle, Take, Travel, Lower, Rig, Lift, Hold, LetDown, Unrig, Clear, Order, Hang, Stow, Done };
	enum class ETarget : uint8 { Back, Front, Engine };
	ETarget Target = ETarget::Back;
	EStep Step = EStep::Arrive;
	bool bDone = false, bAll = true, bTapped = false;
	double Age = 0.0, StepAge = 0.0;
	TWeakObjectPtr<ADITruck> Her;
	TWeakObjectPtr<ADIOverheadHoist> Hoist;
	TWeakObjectPtr<ADIHoistRemote> Remote;
	FVector PointWas = FVector::ZeroVector;
	// (0.7.1) Then a Wayfarer, ordered as a player would: over her open bay the hook was for her bumper.
	bool bWayfarer = false;
	bool bBridged = true;           // (the bridge brought over her for this point; true with none)
	double BridgeStepAge = 0.0;     // the travel step's age when it got there
	float PeakKg = 0.f;
	// The hang step: a loose part hung on the hook on its Chaos joint (PR 570).
	TWeakObjectPtr<class ADILoosePart> HangPart;
	FVector HangHookWas = FVector::ZeroVector, HangPartWas = FVector::ZeroVector;
	float HangSling = 0.f, HangLag = 0.f;
	float HangRoom = 500.f;   // (how far the hung part had to fall when let go)
	int32 HangPhase = 0;
	double HangPhaseAge = 0.0;
	void HangStep(APawn* Me, ADIOverheadHoist* H, ADITruck* T);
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
	// The point being hooked now (world): her bumper's middle or her engine's eye; what it's called, and
	// a step's tag for it ("hoist:front:rig").
	FVector Point() const;
	FString PointName() const;
	FString Tag(const TCHAR* StepName) const;
	// How many of her wheels at her front (or back) are on the floor.
	int32 WheelsDown(bool bFrontEnd) const;
	// How far a point is off the runway's line across the floor; how far off it the check parks her point;
	// how far over the point the hook is brought (cm).
	FVector OffLine(const FVector& At) const;
	FVector WantOff() const;
	// Where the bridge must be for the hook's line to be WantOff from the point (cm along BridgeDir).
	float BridgeWant() const;
	float HookOver() const;
	// Hold the key that takes Now towards Want (along one axis), let go within Near; true once there.
	bool Toward(float Now, float Want, float Near, EDIKey Less, EDIKey More);
	// Stand beside the runway, near the point, looking so the beam runs to the right (Right: east).
	void StandByHook(APawn* Me);
};
