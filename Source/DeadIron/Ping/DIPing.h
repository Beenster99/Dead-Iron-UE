// Ping (the person, 3 Dec 2026: "Add ping in the same way as torque shed"; Docs/Ping.md): the Ping key
// (the middle mouse unless rebound, anywhere, on foot or in a seat) marks the spot you look at, up to
// 300 m off, for everyone in the game: a marker in your colour over it with your name and how far it is,
// kept at the screen's edge when it is behind or off to the side, and a short chirp there. It lasts
// LifeSeconds; a new ping of yours takes the place of your last.
//
// The host stands an ADIPing (replicated to everyone) when a player's ServerPing comes (ADIPlayerController);
// ADIHUD draws every one there is.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIPing.generated.h"

class APlayerController;
class APlayerState;
class UCanvas;
class UFont;

UCLASS()
class ADIPing : public AActor
{
	GENERATED_BODY()

public:
	ADIPing();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static constexpr float LifeSeconds = 12.f;
	static constexpr float MostCm = 30000.f;

	// The owner's machine: where the Ping key would mark now (the look from the view, out to MostCm): the
	// first thing hit, or nothing.
	static bool LookedAt(const APlayerController* PC, FVector& Out);
	// Host: a player's ping at a spot (their last one goes).
	static ADIPing* HostPing(APlayerController* By, const FVector& At);
	// Every machine's HUD: each ping's marker, name and distance (ADIHUD::DrawHUD).
	static void DrawAll(UCanvas* Canvas, const APlayerController* PC, UFont* Font);

	UPROPERTY(Replicated)
	FString Who;
	UPROPERTY(Replicated)
	FLinearColor Colour = FLinearColor(1.f, 0.55f, 0.1f);
	UPROPERTY(Replicated)
	TObjectPtr<APlayerState> ByPlayer;

private:
	void Chirp();
};
