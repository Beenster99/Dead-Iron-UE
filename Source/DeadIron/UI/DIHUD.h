// Over the game: a small dot in the middle (where you're looking), the frame rate in the corner
// (the 60 fps rule: green at 60 or better, amber below), and while hosting, for the first minute,
// how friends join; everyone's pings (Ping/DIPing.h) and the compass card while the compass is in hand.
// Riding a motorbike, its gauges in the bottom left corner, in both views (Docs/Bikes.md "Rider and crashes (M3)").
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "DIHUD.generated.h"

UCLASS()
class ADIHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawCompass(const APlayerController* PC, UFont* Font);
	void DrawBike(const class ADIBike* Bike, UFont* Font);
	double SmoothedMs = 16.7;
	double Worst = 0.0, WorstResetAt = 0.0, ShownWorst = 0.0;
	double HostingSince = -1.0;
};
