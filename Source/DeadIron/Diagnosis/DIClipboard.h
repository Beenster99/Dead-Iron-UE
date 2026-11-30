// The fault-finding board's clipboard (Docs/Diagnosis.md "The fault-finding board"): a kit thing
// (Data/Kit/items.json "clipboard", its model Tools/tools/blender_hand_tools.py build_clipboard) that hangs by
// its carry handle on the hook beside the board. Taken like anything else (one left click), it carries a
// truck's card out into the field: with it in hand, Interact near a truck opens her card
// (Diagnosis/DIDiagnosisHands). Put down within reach of the hook, it hangs itself back on it.
#pragma once

#include "CoreMinimal.h"
#include "Kit/DIKitItem.h"
#include "DIClipboard.generated.h"

UCLASS()
class ADIClipboard : public ADIKitItem
{
	GENERATED_BODY()

public:
	// Where it hangs on a board's hook (the board's own model, Tools/diagnosis/blender_board.py: the hook's
	// arm on the wall to the board's right), in the world: its handle's bar on the arm, its face out.
	static bool HookOn(const AActor* Board, FTransform& Out);
	// Host: hung on that board's hook.
	void HostHangOn(AActor* Board);
	// Whether it is on its hook.
	bool OnHook() const { return FittedTo() != nullptr && FittedSpot() == HookSpot; }

	static const FName HookSpot;
	// How near the hook (cm) a put-down hangs it back.
	static constexpr float HangNear = 70.f;

protected:
	virtual void OnLaid(const FTransform& At) override;

private:
	TWeakObjectPtr<AActor> Home;
};
