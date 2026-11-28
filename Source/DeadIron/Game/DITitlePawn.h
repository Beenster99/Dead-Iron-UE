// The title menu's camera: a slow turn over the yard while the menu is up. Never replicated (the
// title is only ever shown alone).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "DITitlePawn.generated.h"

class UCameraComponent;

UCLASS()
class ADITitlePawn : public APawn
{
	GENERATED_BODY()

public:
	ADITitlePawn();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;
	FVector Centre = FVector::ZeroVector;
	float Angle = 0.f;
};
