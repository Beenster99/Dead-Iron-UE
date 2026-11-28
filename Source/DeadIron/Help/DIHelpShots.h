// The help's pictures, taken hands off on the PC (Tools/help/help_shots.ps1 runs the game once per map):
//
//   -DIHelpShots=all        every shot in Data/Help/shots.json whose "map" is the level that is open
//   -DIHelpShots=a,b        only these
//   -DIHelpCheck            no pictures: opens the help, reads every topic and searches it, then quits
//
// For each shot it stands a camera where the shot says (relative to an actor of a class, a tag, the
// player, or a place), runs its console commands, opens the help on a topic if asked, waits, and writes
// Saved/HelpShots/<id>.png. Each logs "DI TEST PASS helpshot:<id>" or "DI TEST FAILED helpshot:<id>: why";
// the help check logs "DI TEST PASS help:..." lines. Then it quits. Docs/Help.md has the shot format.
//
// UDIHelpSubsystem starts it when the command line asks (in a game, not the editor), so no other area's
// code calls it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIHelpShots.generated.h"

class ACameraActor;

UCLASS(NotPlaceable, Transient)
class ADIHelpShots : public AActor
{
	GENERATED_BODY()

public:
	ADIHelpShots();
	virtual void Tick(float DeltaSeconds) override;

	struct FShot
	{
		FString Id, Map, Subject, Help, Search, Caption;
		FVector From = FVector(-600.0, 0.0, 250.0), Look = FVector(0.0, 0.0, 80.0);
		float Fov = 60.f, Wait = 2.f;
		bool bHud = false;
		TArray<FString> Commands;
	};
	// Data/Help/shots.json (every map). Errors into OutErrors.
	static TArray<FShot> LoadShots(TArray<FString>& OutErrors);

	bool bCheckOnly = false;
	TArray<FShot> Shots;

private:
	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;
	int32 Next = 0;
	double Age = 0.0, PhaseAt = 0.0;
	enum class EPhase : uint8 { Settle, Placed, Waiting, Done } Phase = EPhase::Settle;
	FString Pending;     // file being written
	int32 Passed = 0, Failed = 0;

	void Place(const FShot& S);
	bool Check();
	void Quit();
};

UCLASS()
class UDIHelpSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game; }
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
