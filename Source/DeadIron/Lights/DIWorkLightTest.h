// The work lights' hands-off check (Docs/Lights.md), for Tools/lights/worklight_test.ps1 on the PC: the game
// alone on a map with a shed, -DIWorkLightTest. Each step logs "DI TEST PASS worklights:<step>" or
// "DI TEST FAILED worklights:<step>: why"; it ends "DI TEST PASS worklights" and quits.
//
//   stood     the two lights (tripod, under) stood in the shed, each with its body, head and lens (real meshes, not
//             missing), off, on the floor and upright, their plugs coiled; the shed's wall sockets put up
//   floor     every light stands on the shed's own floor (within 5 cm; 0.5.2's stood in the air), in the shed
//   no power  unplugged, a switch does nothing (the person, 2026-11-30: no power, no switching)
//   plug      a click on the tripod's plug takes it in hand (the lead drawn to it, the kit's hand busy); a
//             click on the nearest wall socket plugs it in: it has power, the hand is free; the other two
//             plugged into sockets with a free outlet
//   switch    each switched on and off through the player's own hands (the Interact key's way): the lamp
//             shows, the lens glows, the beam shows in the air, and all stop again
//   tilt      the mouse (left mouse held on the lamps) turns and tilts the tripod's lamps, no further than their
//             stops; the wheel on its column winds them 25 cm up the mast
//   fold      the tripod folded up is carried in the arms, put on the truck's bed, taken off and stood up again
//   push      the player holds left mouse on the tripod and walks 3 m: it comes along in front of them,
//             on the floor and upright; letting go of the button lets go of it; their hands are free again
//   under     beside the truck in the bay, the player pushes the under light at her side and slides it
//             out with the wheel: it ends under her, on the floor, and lights when switched on
//   fps       all three on, looking at her: the frame rate over 6 s (60 fps or better), against all three
//             off (the cost is logged)
//   power     the generator upgrade granted; in the shed the tripod has power from the wall; laid 40 m
//             out on open ground (past its lead's reach) its plug pulls out and it is dark and won't switch;
//             the generator stood 6 m off and started, its plug put into it: it runs after its pull, the
//             light has power from it (its lead drawn), shines, and the generator burns petrol
//   generator stopped, the light is dark and won't switch (still plugged in); nearly dry, it runs dry and stops; it won't start dry; diesel
//             is refused, a can of petrol pours into it at its rate, litre for litre; with its sump drained it won't
//             start, and a can of engine oil fills its sump
//   truck     the tripod pushed up to the truck's bed and lifted on (Pack): it rides with her, its plug
//             out of the generator;
//             the generator put down on her bed rides with her too; the light taken hold of again comes
//             down onto the ground, upright
//   spaces    the truck has a load floor space and a roof space (Gear/DILoadSpace), her roof over her floor;
//             her floor is reached from beside her, her roof not from the ground
//   can in    a jerry can in hand put on her floor (the carry hands' put-down onto a load space): fitted to
//             her, riding with her, and looking at it through her body's box sees the can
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
	TWeakObjectPtr<class ADIKitItem> TestCan;
	TWeakObjectPtr<AActor> Generator;
	FVector From = FVector::ZeroVector;
	FTransform AtBed;   // step 32: where they stood at her bed, to walk back to with the generator
	int32 SocketIx = -1;
	int32 Sub = 0;   // (a step's own stage, back to 0 at each new step)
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
	bool bPushAgain = false;   // step 31: taken hold of again, the hands emptied a moment before
};
