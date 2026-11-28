// The noticeboard's Reports page (Docs/Severity.md): every truck in trouble the team has found, with the
// report on her (the class of job, who made it, or none yet) and, once reported, what the board says to
// bring out for that class. A button for each class, and "Not sure yet" to take a report back, while
// she lies where she was found. Reports go through the player's UDISeverityHands to the host. Mouse,
// keyboard or a pad (Slate's own focus). Registered with the board's pages by UDISeveritySubsystem.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class APawn;
class SVerticalBox;
class UDINoticeboardHands;
class UWorld;

class SDIReportsPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDIReportsPage) {}
	SLATE_ARGUMENT(TWeakObjectPtr<APawn>, Player)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	// The page for the player whose board hands these are.
	static TSharedRef<SWidget> Make(UDINoticeboardHands* Hands);

private:
	TWeakObjectPtr<APawn> Player;
	TSharedPtr<SVerticalBox> List;
	int32 Drawn = -1;
	void Rebuild();
};
