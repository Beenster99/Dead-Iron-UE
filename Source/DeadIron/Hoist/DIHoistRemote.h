// The overhead hoist's radio remote (Docs/Hoist.md): a yellow pendant that lives in its cradle on the
// shed's east wall. A thing of the kit (Data/Kit/items.json "hoistRemote"): taken with empty hands (Left
// mouse), carried in the hand, put down (G), hung back in its cradle (E, looking at the cradle). Whoever
// holds it works the hoist (UDIHoistHands): it is paired with its hoist, by radio, from anywhere.
//
// The model is the shed's own (Tools/shed/make_shed_models.py hoist_remote); its owner sees it in front of
// them, the others in the holder's hand.
#pragma once

#include "CoreMinimal.h"
#include "Kit/DIKitItem.h"
#include "DIHoistRemote.generated.h"

class ADIOverheadHoist;
class UStaticMeshComponent;

UCLASS()
class ADIHoistRemote : public ADIKitItem
{
	GENERATED_BODY()

public:
	ADIHoistRemote();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	// (Carried, its keys are UDIHoistHands' prompt: the hook's, and how to put it down.)
	virtual bool OwnsCarryPrompt() const override { return true; }

	static const FName KindId;

	// Host: paired with its hoist, kept for its cradle.
	void HostPair(ADIOverheadHoist* InHoist, AActor* InCradle);
	// Host: hung back in its cradle.
	void HostStow();

	ADIOverheadHoist* Hoist() const { return PairedHoist; }
	AActor* Cradle() const { return CradleActor; }
	bool InCradle() const { return CradleActor && FittedTo() == CradleActor; }

	// Where the remote stands in a cradle (Tools/shed/make_shed_models.py hoist_cradle: upright in its cup,
	// facing out), in the world.
	static FTransform RestOn(const AActor* InCradle);

protected:
	virtual void BuildShape() override;
	virtual void BeginPlay() override;

private:
	UPROPERTY(Replicated)
	TObjectPtr<ADIOverheadHoist> PairedHoist;
	UPROPERTY(Replicated)
	TObjectPtr<AActor> CradleActor;
	// Its owner's view of it, in front of their eyes (not replicated).
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> InView;
	FTransform Fix = FTransform::Identity;
};
