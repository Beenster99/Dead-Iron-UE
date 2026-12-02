// The manual shelf's hands-off check (Docs/Manuals.md), for Tools/manual/manual_test.ps1 on the PC: the game
// alone on a map with the shed (the estate), -DIManualTest. Each step logs "DI TEST PASS manual:<step>" or
// "DI TEST FAILED manual:<step>: why"; it ends "DI TEST PASS manual" and quits.
//
//   shelf    the shelf stands with a book for every vehicle in Data/Manuals/shelf.json, each with its name
//            down its spine; any spare book is hidden
//   look     the player stands at the shelf looking at a book: it glows gold and it is the one looked at
//            (and looking at its neighbour moves the glow)
//   open     a click on it opens its book at the cover, the cover's picture loaded
//   turn     the contents (its lines link to their pages), a contents line followed, a spread turned on and
//            back, the index
//   search   "brake" finds pages, and the first hit turns to its page
//   all      every other book on the shelf opens with its cover and contents loaded, and puts back
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIManualTest.generated.h"

class ADICharacter;
class UDIManualHands;

UCLASS(NotPlaceable, Transient)
class ADIManualTest : public AActor
{
	GENERATED_BODY()

public:
	ADIManualTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0, Index = 0;
	double StepAge = 0.0;
	bool bDone = false, bAll = true;

	ADICharacter* Player() const;
	UDIManualHands* Hands() const;
	void Next();
	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Quit();
	// Stand the player in front of a book on the shelf, looking at its middle.
	void LookAtBook(const AActor* Book);
};
