// A player's survey of a wreck (Docs/Wreck.md "Surveying"): added to every ADICharacter by UDIWreckSubsystem.
// With the clipboard in hand, looking at one of a wreck's parts up close (a truck as old as a wreck: her
// teardown's Age), the prompt says "survey the bonnet" and a left click surveys it: the host grades it and
// writes it down, and says back the part's grade and worth and the whole wreck's range so far. The
// clipboard's own hands (Diagnosis/DIDiagnosisHands) ask Aimed first: looked at anywhere but a part, the
// clipboard opens her job card as before.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DISurveyHands.generated.h"

class ADITruck;
class APawn;
class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDISurveyHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDISurveyHands();
	static UDISurveyHands* Of(const AActor* Pawn);

	// How far (cm) a part can be surveyed from, and how old a truck must be to be surveyed as a wreck.
	static constexpr float Reach = 300.f;
	static constexpr float WreckAge = 0.95f;
	static const FName Claim;

	// The owner's machine: the wreck's part looked at up close now (and how far), if any.
	static bool Aimed(const APawn* Me, const APlayerController* PC, ADITruck*& OutTruck, FName& OutPart, float& OutDist);
	// The part's name as the prompt says it ("the driver's door").
	static FString PartName(const ADITruck* Truck, FName Part);
	// The owner's machine: survey it (the host answers with what is written down).
	void Survey(ADITruck* Truck, FName Part);
	// What the host said back last (the tests read it), and how many surveys it took.
	const FString& LastSaid() const { return Said; }
	int32 Taken() const { return TakenCount; }

private:
	UFUNCTION(Server, Reliable)
	void ServerSurvey(ADITruck* Truck, FName Part);
	UFUNCTION(Client, Reliable)
	void ClientSaid(const FString& S, bool bTaken);
	FString Said;
	int32 TakenCount = 0;
};
