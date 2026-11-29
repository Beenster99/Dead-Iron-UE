// The CB's other channels (Docs/Director.md "Other channels"): the map and CB panel (Chart/SDIChart) lists
// the director's jobs; other areas add a page of their own here, shown as a button above the jobs while
// the player is at a set, so nobody edits the radio's panel. The Shed Shop's "Parts order" is one.
//
//   DIRadioPages::Register({TEXT("parts"), FText::FromString(TEXT("Parts order")), 20,
//       [](UDIRadioHands* Hands) { return SNew(SMyRadioPage).Hands(Hands); }});
//
// Register from your world subsystem's OnWorldBeginPlay on every machine (the same id again replaces it).
// Make is called each time the page is opened, on the machine of the player at the set; send what is picked
// to the host through a server call of your own, and check there that they are at a set:
// UDIDirectorSubsystem::Get(this)->AtSet(Pawn) (in any truck's seat, or by the shed's set) works on the host.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

class UDIRadioHands;

struct FDIRadioPage
{
	FName Id;
	FText Title;
	// Left to right by this.
	int32 Order = 100;
	TFunction<TSharedRef<SWidget>(UDIRadioHands*)> Make;
};

namespace DIRadioPages
{
void Register(const FDIRadioPage& Page);
// In button order.
const TArray<FDIRadioPage>& All();
const FDIRadioPage* Find(FName Id);
} // namespace DIRadioPages
