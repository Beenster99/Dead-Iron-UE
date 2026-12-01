// The writing on the fault-finding board (Docs/Diagnosis.md "The fault-finding board"): on every machine
// that draws, one of these hangs on the whiteboard (the prop tagged DIDiagnosisBoard) and writes on it, in
// marker, the card of the truck in the bay its drop-down points at: across the painted header FAULT FINDING
// and the drop-down's bay, then the truck and what she does, the question being asked (or what was found),
// the answers so far with who gave them, and what is still suspected. It reads only the board the host sent
// (UDIDiagnosisSubsystem::Board), so everyone sees the same words.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIDiagnosisBoardView.generated.h"

class UTextRenderComponent;

UCLASS(NotPlaceable)
class ADIDiagnosisBoardView : public AActor
{
	GENERATED_BODY()

public:
	ADIDiagnosisBoardView();
	virtual void Tick(float DeltaSeconds) override;

	// Hangs this on a board. False if the board has no mesh to read.
	bool Hang(AActor* Board);
	AActor* Board() const { return On.Get(); }
	static ADIDiagnosisBoardView* Of(const AActor* Board);

	// The middle of its foot on the wall, the way it faces (out into the room), and your right as you face it.
	FVector Foot() const { return Corner; }
	FVector Facing() const { return Outward; }
	FVector Across() const { return Right; }
	// What is written now (the hands-off check reads it): the header and the body, lines joined by '\n'.
	FString Written() const;

private:
	TWeakObjectPtr<AActor> On;
	FVector Corner = FVector::ZeroVector, Right = FVector::RightVector, Outward = FVector::ForwardVector;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Header;
	UPROPERTY() TObjectPtr<UTextRenderComponent> BayBox;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Title;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Body;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Suspects;
	FString DrawnKey;
	float Since = 0.f;

	void Draw();
};
