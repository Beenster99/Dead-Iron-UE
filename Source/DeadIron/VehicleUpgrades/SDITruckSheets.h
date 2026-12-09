// Your trucks (Docs/VehicleUpgrades.md "Balance and paths (V6)"): a screen of its own on Tab (the person's
// ask, 30 Nov 2026), on a pad LB + View. Each truck in the world with her build sheet: the weight of her
// upgrades against what her engine can carry, then each upgrade, what it does and its state; and by each
// truck's name, Sell (twice: the first asks a buyer's offer, the second takes it; the team's own trucks only)
// and Send away (twice: it goes for good) to clear room in the shed. The game
// carries on behind it (ADIPlayerController::OpenPanel); Tab, B or Esc shuts it.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class ADIPlayerController;
class ADITruck;
class SVerticalBox;

class SDITruckSheets : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDITruckSheets) {}
	SLATE_ARGUMENT(TWeakObjectPtr<ADIPlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

	// The words the page shows now, a line each (for the menus' check and the log).
	TArray<FString> Lines() const;

private:
	TWeakObjectPtr<ADIPlayerController> Owner;
	TSharedPtr<SVerticalBox> List;
	FString Shown;
	double BuiltAt = -1e9;
	void Rebuild();
	FReply Close();
	// Send away: asked once (Asked), sent on the second click.
	TWeakObjectPtr<ADITruck> Asked;
	FReply SendAway(TWeakObjectPtr<ADITruck> Truck);
	// Sell: the first click asks the host what a buyer offers (said on screen), the second takes it.
	TWeakObjectPtr<ADITruck> Selling;
	FReply Sell(TWeakObjectPtr<ADITruck> Truck);
};
