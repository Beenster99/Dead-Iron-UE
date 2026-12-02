// The fault-finding board's flow chart, drawn (Docs/Diagnosis.md "The flow chart on the board"): a truck's
// card as Sim/Diagnosis/Flow lays it out, in the look of the workshop manuals (Docs/Manuals.md "The look"): a
// cloth-green header bar with FAULT FINDING in foil and the bay picker, condensed capitals for headings, ink
// on paper, thin rules, and one spot colour, orange, for where the team is now and for the numbered steps. A
// question is a flow chart's decision box, pointed at both ends, the answer given written on the arrow out of
// it; what it ruled out is a grey note beside it; the fault found is boxed in orange, its manual page in a
// cloth-green tab beside it, and what to do in numbered steps under it. Every box's words are fitted to it
// (Sim/Diagnosis/FlowFace: wrapped, and brought down in size until they fit; SimTest/Diagnosis/flow_test
// checks every chart). Drawn on the whiteboard (Diagnosis/DIDiagnosisBoardView, in a widget component,
// redrawn only when the card changes) and in the panel up close (SDIDiagnosisPanel).
#pragma once

#include "CoreMinimal.h"
#include "Diagnosis/DIFlowSheet.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SLeafWidget.h"

class SDIFlowChart : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDIFlowChart) : _Width(1000.f), _Height(0.f), _bHeader(true) {}
	// Its size: Height 0 grows with the chart's rows (the panel's, in a scroll box).
	SLATE_ARGUMENT(float, Width)
	SLATE_ARGUMENT(float, Height)
	// The header bar (FAULT FINDING, the bay) and the truck's line over the chart (the board's own; the
	// panel has its own header with buttons in it).
	SLATE_ARGUMENT(bool, bHeader)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetSheet(const FDIFlowSheet& InSheet);
	const FDIFlowSheet& Sheet() const { return Shown; }
	// Every word drawn, a line each (the hands-off test reads the board by it).
	FString Written() const;

	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FDIFlowSheet Shown;
	float Width = 1000.f, Height = 0.f;
	bool bHeader = true;
	// The boxes' brushes (a rounded box with its outline), one per look.
	FSlateBrush Plain, Lit, Good, Amber, Bad, Cloth, Note, Step, Pill, Fill;
};
