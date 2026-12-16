// A player's hands for the scrap skip (Docs/Scrap.md): added to every ADICharacter by the host's UDIScrapSubsystem.
//
// Scrapping: right mouse at a loose part, lying anywhere or carried in your hands, offers it for scrap with what it
// fetches; a second right click (within a few seconds, at the same part) confirms, and the host drops it into the
// yard's skip. A part lying in the skip offers to come out again instead (until the lorry hooks the skip). The
// workshop's hands (Workshop/DIWorkshopHands) ask ScrapLine for these words and pass the right clicks on, so the
// right mouse keeps its jobs with a tool in hand (undoing with the spanner, letting the jack down).
//
// Collecting: looking at the skip with empty hands, its prompt says what is in it; a left click lists it and the
// total, and a second left click calls Mr Hughes's lorry for it.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIScrapHands.generated.h"

class ADILoosePart;
class ADIScrapSkip;
class APlayerController;

UCLASS(ClassGroup = (DeadIron))
class UDIScrapHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIScrapHands();
	static UDIScrapHands* Of(const AActor* Owner);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How near (cm) the skip is looked at from to call for it; how near the host wants a player to a part they scrap
	// that isn't in their hands.
	static constexpr float Reach = 300.f;
	static constexpr float HostNear = 450.f;
	// Seconds a first click waits for its confirming second.
	static constexpr float ConfirmFor = 8.f;

	// ---- the owner's machine ----
	// The scrap words for L (in your hands or looked at) to add to the workshop's prompt, and the right click
	// (bAltPressed: pressed this frame) handled: the first offers, the second scraps (or takes it out of the skip).
	// Empty: nothing to offer (no skip in this world, or L can't go: on a hook, someone else has it).
	FString ScrapLine(ADILoosePart* L, bool bAltPressed);
	// Whether L can't be picked up or moved because it is riding on Mr Hughes's lorry (and the words for it).
	static bool OnLorry(const ADILoosePart* L, FString* Words = nullptr);
	// What the skip is looked at for this frame (null: not).
	ADIScrapSkip* LookingAt() const { return Looking.Get(); }
	// The last thing the host said back (the tests read it).
	FString LastSaid;
	double LastSaidAt = -100.0;

	UFUNCTION(Server, Reliable)
	void ServerScrap(ADILoosePart* L);
	UFUNCTION(Server, Reliable)
	void ServerTakeOut(ADILoosePart* L);
	UFUNCTION(Server, Reliable)
	void ServerCall();
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

private:
	APlayerController* LocalPC() const;
	double Now() const;
	TWeakObjectPtr<ADIScrapSkip> Looking;
	// The first click's part (or the skip, for a call) and until when its confirming click counts.
	TWeakObjectPtr<ADILoosePart> Armed;
	double ArmedUntil = -100.0;
	double CallArmedUntil = -100.0;
	void Say(const FString& S, float For = 4.f);
	bool HostNearTo(const FVector& At, float Cm) const;
};
