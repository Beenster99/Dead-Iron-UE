// A player's own hands at the manual shelf (Docs/Manuals.md): added on the player's own machine only, by
// UDIManualsSubsystem. Looking at a book on the shelf lights it up gold and names its vehicle on the prompt
// line; Interact (left mouse or E, or the pad's A) opens it (SDIManualReader). Nothing is sent anywhere:
// every player reads on their own screen, at the same time as anyone else.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIManualHands.generated.h"

class APlayerController;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIManualHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIManualHands();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// How near (cm) your eyes are to a book to take it down.
	static constexpr float Reach = 220.f;

	// The book you look at (null: none) and whether it glows (the test reads them).
	AActor* At() const { return Book.Get(); }
	bool GlowShown() const;
	// Open a kind's book (as a click on it does). False if it won't open (no pages, or a menu is up).
	bool OpenBook(const FString& Kind, int32 Page = 0);
	// Open a vehicle's book on the player's own screen at a page, from anywhere (the fault-finding board's
	// "Open the manual" button: the page from UDIManualsSubsystem::FaultPage / JobPage). False if that player
	// has no hands yet, there is no such book, or a menu is up. The panel that asked is closed first.
	static bool OpenAt(APlayerController* PC, FName Kind, int32 Page);
	// Whether a kind's book is on the shelf for this game: once the team has discovered that kind
	// (UDIContractSubsystem::Known, Docs/Discovery.md).
	bool Readable(const FString& Kind) const;
	// The book last opened, while it is up (the test turns its pages).
	TSharedPtr<class SDIManualReader> Reader() const { return LastReader.Pin(); }

private:
	APlayerController* LocalPC() const;
	TWeakObjectPtr<AActor> Book;
	TWeakPtr<class SDIManualReader> LastReader;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Glow;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMid;
	void ShowGlow(AActor* On);
};
