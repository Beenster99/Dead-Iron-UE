// The work lights' hands-off check (Docs/Lights.md), for Tools/lights/worklight_test.ps1 on the PC: the game
// alone on a map with a shed, -DIWorkLightTest. Each step logs "DI TEST PASS worklights:<step>" or
// "DI TEST FAILED worklights:<step>: why"; it ends "DI TEST PASS worklights" and quits.
//
//   stood     three lights stood in the shed, each with its body, head and lens (real meshes, not
//             missing), off, on the floor and upright
//   switch    each switched on and off through the player's own hands (the Interact key's way): the lamp
//             shows, the lens glows, and both stop again
//   tilt      the mouse wheel tilts the tripod's head, and no further than its stop
//   push      the player holds left mouse on the trolley and walks 3 m: it comes along in front of them,
//             on the floor and upright; letting go of the button lets go of it; their hands are free again
//   under     beside the truck in the bay, the player pushes the under light at her side and slides it
//             out with the wheel: it ends under her, on the floor, and lights when switched on
//   fps       all three on, looking at her: the frame rate over 6 s (60 fps or better), against all three
//             off (the cost is logged)
//   power     the generator upgrade granted; in the shed the trolley light has the shed's sockets; laid 25 m
//             out on open ground it is dark; the generator stood 6 m off and started: it runs after its
//             pull, the light is plugged into it (its lead drawn), shines, and the generator burns diesel
//   generator stopped, the light is dark; nearly dry, it runs dry and stops; it won't start dry; a jerry
//             can of diesel pours into it at its rate, litre for litre
//   truck     the trolley light pushed up to the truck's bed and lifted on (Pack): it rides with her;
//             the generator put down on her bed rides with her too; the light taken hold of again comes
//             down onto the ground, upright
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWorkLightTest.generated.h"

class ADICharacter;
class ADITruck;
class ADIWorkLight;
class UDIWorkLightHands;

UCLASS(NotPlaceable, Transient)
class ADIWorkLightTest : public AActor
{
	GENERATED_BODY()

public:
	ADIWorkLightTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true;
	TArray<TWeakObjectPtr<ADIWorkLight>> Lights;
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<AActor> Generator;
	FVector From = FVector::ZeroVector;
	float FloorZ = 0.f;
	double FrameSum = 0.0, FrameWorst = 0.0;
	int32 Frames = 0;
	double OffMs = 0.0;

	ADICharacter* Player() const;
	UDIWorkLightHands* Hands() const;
	ADIWorkLight* Light(FName Kind) const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	bool Upright(const ADIWorkLight* L, FString& Why) const;
	void StandPlayer(const FVector& At, float Yaw);
	// Left mouse held down (a push lasts while it is), or let up: which lets go of what's pushed.
	void HoldWork(bool bDown);
	// Turn the player's view onto a point (a click goes where they look).
	void AimAt(const FVector& At);
	static FVector HeadOf(const class ADIWorkLight* L);
	static FVector StandOf(const class ADIWorkLight* L);
	bool bWorkHeld = false;
};
