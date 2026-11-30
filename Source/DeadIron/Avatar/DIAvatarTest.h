// The player body's hands-off check (-DIAvatarTest; Tools/avatar_test.ps1), in the packaged game or the
// editor as a game, on the estate. It plays the player's own character:
//   avatar:mesh    the worker is drawn (/Game/Avatar/SK_Worker imported, every bone found, its rest
//                  bones where avatar.json has them), not the old capsule
//   avatar:stand   from his own eyes: his own copy is drawn (no head) under the camera, the whole one
//                  only as his shadow; his eye within a few cm of the camera
//   avatar:walk    walking: the stride goes round, the feet take turns, nothing breaks
//   avatar:crouch  crouched: his knees bend until his eye is down at the camera's
//   avatar:seat    in a truck's seat: his eye at her seat's eye, both hands on her wheel and staying on it
//                  as she steers lock to lock, the walker not left standing at her door
//   avatar:leave   out again: on his feet beside her
//   avatar:crowd   eight bodies together cost under 1.5 ms a frame, and the frame rate holds 60
// Pictures go to Saved/AvatarTest (him from the front, walking, crouched, his own body from his eyes, sat
// at the wheel, the crowd). Each step logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why";
// "DI TEST PASS avatar" at the end. Then it quits.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIAvatarTest.generated.h"

class ACameraActor;
class ADICharacter;
class ADITruck;
class UDIAvatarComponent;

UCLASS(NotPlaceable, Transient)
class ADIAvatarTest : public AActor
{
	GENERATED_BODY()

public:
	ADIAvatarTest();
	virtual void Tick(float DeltaSeconds) override;

	// Spawns one if -DIAvatarTest is on the command line (host or standalone only).
	static void StartIfAsked(UWorld* World);

	static constexpr double Timeout = 180.0;

private:
	enum class EStep : uint8 { Settle, Stand, Front, Walk, Crouch, Truck, Seat, Steer, Leave, Crowd, Done };
	EStep Step = EStep::Settle;
	double Age = 0.0, StepAge = 0.0;
	bool bDone = false;
	TWeakObjectPtr<ADICharacter> Me;
	TWeakObjectPtr<ACameraActor> Camera;
	TWeakObjectPtr<ADITruck> Truck;
	TArray<TWeakObjectPtr<AActor>> Crowd;
	FVector WalkDir = FVector::ForwardVector;
	double PhaseRun = 0.0, LastPhase = 0.0, MostSpeed = 0.0;
	int32 Frames = 0, Missed = 0;
	double CostSum = 0.0, MostMiss = 0.0;
	bool bShot = false;
	double LevelEyeOff = 0.0;   // avatar:stand, measured looking level

	void Pass(const FString& Name);
	void Fail(const FString& Name, const FString& Why);
	void Quit();
	void Shot(const FString& Name);
	void Next(EStep S);
	void LookFrom(const FVector& Eye, const FVector& At);
	void ViewMine();
	UDIAvatarComponent* Avatar() const;
};
