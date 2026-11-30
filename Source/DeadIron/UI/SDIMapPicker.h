// PICKING THE PLACE ON A MAP (map baker, Docs/MapBaker.md "Picking the place"): Make a Map > Pick on a map.
// OpenStreetMap's map of Britain, to drag about and zoom with the wheel (or the left stick and the Zoom row);
// a click puts the middle of the map there (on whole kilometres, as the bake does) and the squares of
// ground each size would cover are drawn round it, the chosen size bold (picked from far out, the map zooms in to show them). The arithmetic is plain C++ in
// Sim/Map/MapPicker (SimTest map_picker_test).
//
// The tiles: tile.openstreetmap.org's, asked for only as the view needs them, two at a time, with the
// game's name as the User-Agent (OpenStreetMap's tile usage policy), kept a week in Saved/MapTiles so a
// second look asks for nothing; "© OpenStreetMap contributors" on the map, as its licence asks.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class FDIMapTiles;

class SDIMapPicker : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDIMapPicker) {}
	SLATE_ARGUMENT(TFunction<int32()>, SizeM)		 // the map's size, metres (4000 to 10000)
	SLATE_ARGUMENT(TFunction<double()>, Shorten)	 // its distances (1, 0.75, 0.5)
	SLATE_ARGUMENT(TFunction<void()>, OnPick)		 // a new middle picked
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SDIMapPicker() override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(820.0, 720.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

	// The keyboard and pad (the menu's Zoom row, the left stick, "Pick the middle of the view").
	void PanBy(const FVector2D& Pixels);
	void ZoomBy(int32 Steps);
	void PickMiddle();
	int32 GetZoom() const { return Zoom; }
	// Start on a picked middle (National Grid metres), close enough to see the fields.
	void LookAtPick(double E, double N);

	bool HasPick() const { return bPicked; }
	double PickE() const { return PE; }
	double PickN() const { return PN; }
	FString PickText() const;	   // "NO 15000 91000 (57.006, -3.396)"
	FString GridRef() const;	   // what the bake is given: "NO 15000 91000"
	FString Problem() const;	   // "" or why the map doesn't show / the pick was refused

private:
	TSharedPtr<FDIMapTiles> Tiles;
	TFunction<int32()> SizeM;
	TFunction<double()> Shorten;
	TFunction<void()> OnPick;
	int32 Zoom = 6;
	double CX = 0, CY = 0;	 // the view's middle, world pixels at Zoom
	bool bDown = false, bDragged = false;
	FVector2D DownAt = FVector2D::ZeroVector, LastAt = FVector2D::ZeroVector;
	bool bPicked = false;
	double PE = 0, PN = 0;
	FString Refused;
	mutable FSlateBrush TileBrush;

	void PickAt(double WX, double WY);
	void Clamp();
};
