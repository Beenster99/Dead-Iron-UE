// CLOSING THE GAME LOOP, stage L0 (Docs/Loop.md), on a truck: its history (Sim/Loop/History.h) and what it can
// do (Sim/Loop/Capability.h).
//
// The host keeps both (Loop/UDILoopSubsystem gives every truck this component as it arrives, as the workshop
// gives it a teardown) and replicates each as its text, so a friend reads the same history and the same list
// as the host. The host writes the history as the team works on the truck (Workshop/UDITeardownComponent: a
// part off, a part on, a part worked) and works the list out again whenever its kit changes.
#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Sim/Loop/Capability.h"
#include "Sim/Loop/History.h"
#include "DITruckLoop.generated.h"

class ADITruck;
class APawn;

UCLASS(ClassGroup = (DeadIron))
class UDITruckLoop : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITruckLoop();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// A truck's (or null).
	static UDITruckLoop* Of(const AActor* Truck);

	// Every machine.
	const DeadIronLoop::History& GetHistory() const { return Hist; }
	const DeadIronLoop::Capabilities& GetCapabilities() const { return Caps; }
	// "Recovered as a wreck (barn). Restored 40%: ..." for its sheet.
	FString HistoryWords() const;
	FString CapabilityWords() const;
	// The team recovered it and has restored enough of it (L1's bonus).
	bool OwnRestoration() const;

	// Host: the history to change; Publish sends it to everyone (and the saves read it from here).
	DeadIronLoop::History& HostHistory() { return Hist; }
	void HostPublish();
	// Host: a history read from a save (it replaces what the truck has).
	void HostLoad(const FString& Text);
	FString HostSaveText() const;
	// Host: the list worked out again; sent only when it changed.
	void HostSetCapabilities(const DeadIronLoop::Capabilities& C);
	// Host: Who worked on it (their player name joins its restorers).
	void HostWorkedBy(const APawn* Who);
	static void HostWorkedOn(const AActor* Truck, const APawn* Who)
	{
		if (UDITruckLoop* L = Of(Truck)) L->HostWorkedBy(Who);
	}
	// Host: a place worked on (blasted, painted, repaired); published only the first time.
	void HostWorked(FName Place);

private:
	UPROPERTY(ReplicatedUsing = OnRep_History)
	FString HistoryText;
	UPROPERTY(ReplicatedUsing = OnRep_Capabilities)
	FString CapabilityText;
	UFUNCTION()
	void OnRep_History();
	UFUNCTION()
	void OnRep_Capabilities();

	DeadIronLoop::History Hist;
	DeadIronLoop::Capabilities Caps;
	bool bCapsSet = false;
};
