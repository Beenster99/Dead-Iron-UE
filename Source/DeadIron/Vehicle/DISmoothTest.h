// Smooth driving's hands-off check (Docs/Smooth.md; Tools/smooth_test.ps1), alone, on the estate:
//   -DISmoothTest   a Ranger stood in front of the player, the player put in her seat, then she is sent
//                   along a straight line at 25 m/s (90 km/h), 60 m over the ground and heading for the
//                   sea (east), her drawn pose taken off her sim so nothing but the drawing is judged.
//                   Every frame, at its very end, her drawn place and the camera's view of her are kept.
//                   Four looks, four seconds each after a second and a half to settle:
//                     smooth:cab           from her seat, the frames as they come
//                     smooth:cab-uneven    from her seat, every frame held back a random 0-9 ms and a
//                                          30 ms hitch now and then (frames as uneven as a busy PC's)
//                     smooth:chase         from behind her
//                     smooth:chase-uneven  from behind her, uneven frames
//                   Each passes when her drawn move each frame is the frame's time at her speed (within
//                   5 mm) and she holds still in the camera's view (within 5 mm a frame from her seat,
//                   1 cm from behind: the chase camera trails her a steady speed/8 s back).
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why", with a "smooth test:" line of the
// numbers; "DI TEST PASS smooth" at the end. Then it quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Smooth/Smooth.h"
#include "Subsystems/WorldSubsystem.h"
#include "DISmoothTest.generated.h"

class ADITruck;

UCLASS(NotPlaceable, Transient)
class ADISmoothTest : public AActor
{
	GENERATED_BODY()

public:
	ADISmoothTest();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	static bool IsAsked();

	static constexpr double SpeedCms = 2500.0, Settle = 1.5, Each = 4.0, Timeout = 150.0;
	static constexpr double StepTolCm = 0.5, CabTolCm = 0.5, ChaseTolCm = 1.0;

private:
	enum class EStage : uint8 { Wait, Truck, Board, Run, Done };
	struct FLook
	{
		FString Name;
		bool bCab = true;
		bool bUneven = false;
	};
	TArray<FLook> Looks;
	EStage Stage = EStage::Wait;
	int32 Look = -1;
	double Age = 0, StageAt = 0, LookAt = 0;
	bool bAllOk = true;
	int32 FrameNo = 0;
	uint32 Seed = 20261201u;
	TWeakObjectPtr<ADITruck> Truck;
	std::vector<DeadIronSmooth::Frame> Frames;
	FDelegateHandle EndFrameHandle;

	void Go(EStage Next);
	void NextLook();
	void Judge();
	void OnEndFrame();
	double Rand();
	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
};

// Spawns the check when the command line asks for it.
UCLASS()
class UDISmoothTestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};
