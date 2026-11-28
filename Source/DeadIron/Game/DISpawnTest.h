// The spawn check, hands off, in the packaged game or the editor (-DISpawnTest; Tools/spawn_test.ps1).
// It starts at the title like a player, presses Start Solo (UDISession::PlaySolo), and then checks what
// the player finds:
//   spawn:play        the title gave way to a character
//   spawn:grounded    the character started standing on the floor (not dropped from the sky) and stays there
//   spawn:in-shed     a roof over the character's head (inside the shed, not out in the yard)
//   spawn:empty-yard  no truck near the start (a lonely shed: the players order theirs, Docs/Shed.md)
//   spawn:noticeboard the shed's noticeboard within 30 m of the start
//   spawn:order       the board's order (UDIShedSubsystem::HostOrder, as its button does) stood a Ranger
//   spawn:one-truck   exactly one truck (trailers aside) within 100 m of the player, the one ordered
//   spawn:real-truck  she is drawn with her model's parts, not as grey boxes
//   spawn:upright     she (and any truck within 100 m) stood on her wheels the whole time (never over, never righted)
// The watch (Watch seconds) starts when the Ranger is ordered, 2 s after the player arrives.
// Each logs "DI TEST PASS <step>" or "DI TEST FAILED <step>: why"; "DI TEST PASS spawn" at the end. Then
// it quits. Started by ADIGameMode::BeginPlay on the title and again after travel to the chosen map.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DISpawnTest.generated.h"

UCLASS(NotPlaceable, Transient)
class ADISpawnTest : public AActor
{
	GENERATED_BODY()

public:
	ADISpawnTest();
	virtual void Tick(float DeltaSeconds) override;

	// Spawns one if -DISpawnTest is on the command line (bTitle: the game mode shows the title).
	static void StartIfAsked(UWorld* World, bool bTitle);

	// Seconds of watching her and the player after they arrive.
	static constexpr double Watch = 12.0;
	static constexpr double Timeout = 90.0;
	// Trucks counted as the start's (cm from the player): the estate's job trucks are 300 m and more away.
	static constexpr float StartReach = 10000.f;
	// How near the start (cm) the noticeboard hangs.
	static constexpr float BoardReach = 3000.f;

private:
	bool bTitle = false;
	bool bPressedPlay = false, bSawPlayer = false, bOrdered = false, bDone = false;
	double Age = 0.0, PlayerAge = 0.0;
	float StartZ = 0.f;
	int32 MostOver = 0;
	FString OverWhy;

	void Pass(const FString& Step);
	void Fail(const FString& Step, const FString& Why);
	void Quit();
	// Distance (cm) from the bottom of a character's capsule down to what is under it; huge if nothing.
	float GapUnder(const class ACharacter* C) const;
	static bool Near(const class ADITruck* T, const AActor* Me);
	bool RoofOver(const class ACharacter* C) const;
	void Finish(class ACharacter* C);
};
