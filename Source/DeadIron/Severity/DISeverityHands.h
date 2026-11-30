// A player's say in the scouts' reports (Docs/Severity.md): added to every ADICharacter by
// UDISeveritySubsystem. The board's Reports page (SDIReportsPage) and the tests send a report through it;
// the host takes it (UDISeveritySubsystem::HostReport) or says why not.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DISeverityHands.generated.h"

class ADITruck;

UCLASS(ClassGroup = (DeadIron))
class UDISeverityHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDISeverityHands();

	static UDISeverityHands* Of(const AActor* Pawn);

	// She is a job of class Cls (1..4; 0 takes the report back).
	UFUNCTION(Server, Reliable)
	void ServerReport(ADITruck* Truck, uint8 Cls);

	// The owner's machine: what the host last said back (empty when the report was taken), and when.
	const FString& LastSaid() const { return Said; }
	double LastSaidAt() const { return SaidAt; }

private:
	UFUNCTION(Client, Reliable)
	void ClientSaid(const FString& S);
	FString Said;
	double SaidAt = -1;
};
