// The paper map and the CB, on screen (Docs/Director.md "The paper map and compass"). Opened by the Map
// key through UDIRadioHands. The game carries on behind it.
//
// Left: the estate's printed sheet (UDIDirectorSubsystem::SheetTexture, Sim/Chart), with the kilometre
// grid, the yard and the named places, and pencilled on it: every CB wedge (each call back's narrower
// one darker), every bearing taken from a cab, the places of the board's cards and of found trucks, the
// team's pencil marks, and a red arrow where you are and which way you face. Wheel zooms, drag moves the
// sheet, a click pencils a cross (or rubs one out) for the whole team.
// Right: the compass (the way you face, in degrees), the CB (whether you're at a set) and the director's
// live jobs: a CB call's words, Call back (another clue, a little less pay), Take a bearing (from a cab
// away from the yard), Take it (answer and take the job); a board card's or chance job's place.
// Keyboard and pad: Up/Down move between buttons, Enter or A presses, M, B or Esc closes.
//
// The grid is the map's real Ordnance Survey National Grid (Sim/Chart/Grid): kilometre lines numbered on
// the edges as on an OS sheet, 100 m lines as you zoom in, the grid reference under the pointer and where
// you stand. Measure turns clicks into a ruler (yours only, not the team's): each click pencils a point,
// each leg shows its length and bearing, the whole line its length, right click takes the last point off.
#pragma once

#include "CoreMinimal.h"
#include "Chart/Grid.h"
#include "Chart/MapLayers.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class UDIRadioHands;
class SVerticalBox;
class STextBlock;

// The sheet with everything pencilled on it.
class SDIChartView : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDIChartView) {}
	SLATE_ARGUMENT(TWeakObjectPtr<UDIRadioHands>, Hands)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(760.0, 760.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

	// Centre the view on a place (sim metres), at a zoom (1: the whole estate).
	void LookAt(double X, double Z, double Zoom);
	void ZoomBy(double Factor);
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

	// The ruler: clicks pencil its points instead of crosses while measuring.
	void SetMeasuring(bool bOn) { bMeasure = bOn; }
	bool IsMeasuring() const { return bMeasure; }
	void ClearRuler() { Ruler.Clear(); }
	// The key (Sim/Chart/MapLayers Key) in the bottom right corner: shown until turned off.
	void SetKey(bool bOn) { bKey = bOn; }
	bool IsKeyShown() const { return bKey; }
	void RulerFromMe();
	// "Pointer NR 7412 3205" and "Ruler 1.24 km (0.77 mi), 2 legs" for the line under the map.
	FString ReadoutText() const;

private:
	TWeakObjectPtr<UDIRadioHands> Hands;
	// The view: the sheet's UV at the middle, and how much of the sheet shows across (1 = all of it).
	double CU = 0.5, CV = 0.5, Span = 1.0;
	bool bDown = false, bDragged = false;
	FVector2D DownAt = FVector2D::ZeroVector, LastAt = FVector2D::ZeroVector;
	mutable FSlateBrush Sheet;
	// (Sim/Chart/MapLayers) The top layers' strokes for the view they were worked out for (redone when it moves).
	mutable std::vector<DeadIronChart::Stroke> Strokes;
	mutable FVector4d StrokesFor = FVector4d(-1, -1, -1, -1);
	mutable TArray<FVector2f> StrokePts;
	DeadIronChart::Ruler Ruler;
	bool bMeasure = false;
	bool bKey = true;
	bool bHover = false;
	FVector2D HoverAt = FVector2D::ZeroVector, ViewSize = FVector2D(760.0, 760.0);
	const DeadIronChart::Grid* MapGrid() const;

	FVector2D ToLocal(double X, double Z, const FVector2D& Size) const;
	void ToSim(const FVector2D& Local, const FVector2D& Size, double& X, double& Z) const;
	void Clamp();
};

class SDIChart : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIChart) {}
	SLATE_ARGUMENT(TWeakObjectPtr<UDIRadioHands>, Hands)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	TWeakObjectPtr<UDIRadioHands> Hands;
	TSharedPtr<SDIChartView> View;
	TSharedPtr<SVerticalBox> List;
	TSharedPtr<STextBlock> CompassText, WhereText, SetText, SaidText, ReadoutText, HintText, MeasureLabel;
	int32 Shown = -1;
	// Another area's page open in place of the jobs (Radio/DIRadioPages.h), or none.
	FName OpenPage;
	bool bWasAtSet = false, bWasAway = false;
	void Rebuild();
	FReply Close();
};
