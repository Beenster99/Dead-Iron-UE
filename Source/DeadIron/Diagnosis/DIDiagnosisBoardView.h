// The drawing on the fault-finding board (Docs/Diagnosis.md "The flow chart on the board"): on every machine
// that draws, one of these hangs on the whiteboard (the prop tagged DIDiagnosisBoard, on the back wall behind
// bay 2) and draws on its white face the card of the truck in the bay its drop-down points at, as a flow chart
// in the workshop manuals' look (SDIFlowChart in a world-space widget component): the header bar with FAULT
// FINDING and the bay, the truck and what she does, each question answered with its answer on the arrow and
// what it ruled out, then the question to answer now (lit) and where each answer would lead, or the fault
// found, its page in her workshop manual and the steps to put it right. It reads only the board the host sent
// (UDIDiagnosisSubsystem::Board), so everyone sees the same chart; it is drawn again only when that changes.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIDiagnosisBoardView.generated.h"

class SDIFlowChart;
class UWidgetComponent;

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
	// What is drawn now (the hands-off check reads it): the header, the truck, each box's words, a line each.
	FString Written() const;

private:
	TWeakObjectPtr<AActor> On;
	FVector Corner = FVector::ZeroVector, Right = FVector::RightVector, Outward = FVector::ForwardVector;
	UPROPERTY() TObjectPtr<UWidgetComponent> Face;
	TSharedPtr<SDIFlowChart> Chart;
	FString DrawnKey;
	float Since = 0.f;
	// How bright the face glows (a tint on its widget): a white board by day, under the lamps, and at night.
	static constexpr float FaceGlowNight = 0.6f, FaceGlowDay = 8.f, FaceGlowLamps = 4.f;
	float FaceGlow = 1.f;

	void Draw();
};
