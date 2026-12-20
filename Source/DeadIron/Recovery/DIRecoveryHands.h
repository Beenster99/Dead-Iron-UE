// A player's hands for recovery (Docs/Recovery.md), on their player controller (so it works on foot and
// in a seat), added by the host's UDIRecoverySubsystem. Keys are read straight from the player's keys,
// as the kit's and the workshop's are.
//
// On foot (H does what fits what you look at; the prompt under the middle of the screen says what):
//   H        empty hands: take her hook (off its rest, off the ground, or off what it is on); take her kit
//            from her tail (the mouse wheel chooses a plank, the shovel, the strap or the rope); take a
//            strap off a tree, or a rope's end off a tow hook.
//            the hook in hand: put it on the post, tree or tow point you look at; run it through a
//            rigged strap's block; nothing there, put it down (by her bumper, back on its rest).
//            the strap: round the tree or post you look at.  the rope: its end on the tow hook you look
//            at (the first, then the other truck's).  the shovel: dig a spadeful where you look, then
//            throw it where you look.  a plank: lay it where you look, along the way you face.
//            any of her kit at a truck's tail: put it back on her.
//   U / Y    held, beside a truck's winch (her fairlead): the control box, wind in / pay out.
//   1        (the kit's key) with the hook in hand, lets it go where you stand.
// In a driving seat: U / Y work her own winch.
//
// The prompt goes on the kit's line; the jobs are listed at the top left.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Recovery/DIRecoverySubsystem.h"
#include "DIRecoveryHands.generated.h"

class AHUD;
class APlayerController;
class UCanvas;

UCLASS(ClassGroup = (DeadIron))
class UDIRecoveryHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIRecoveryHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// The hands' requests (also called by the co-op test, as the keys would).
	// (Which: 0 her own winch's hook, 1 her rear winch's: V5, FDIWinchSnap::Which.)
	UFUNCTION(Server, Reliable) void ServerTakeHook(ADITruck* Truck, uint8 Which);
	UFUNCTION(Server, Reliable) void ServerAttachHook(const FDIHookTarget& To);
	UFUNCTION(Server, Reliable) void ServerDropHook();
	UFUNCTION(Server, Reliable) void ServerHomeHook();
	UFUNCTION(Server, Reliable) void ServerReeve(int32 Strap);
	UFUNCTION(Server, Reliable) void ServerLever(ADITruck* Truck, int8 InDir, uint8 Which);
	UFUNCTION(Server, Reliable) void ServerTakeKit(ADITruck* Truck, uint8 Kind);
	UFUNCTION(Server, Reliable) void ServerStow(ADITruck* Truck);
	UFUNCTION(Server, Reliable) void ServerRigStrap(int32 Anchor);
	UFUNCTION(Server, Reliable) void ServerTakeStrap(int32 Piece);
	UFUNCTION(Server, Reliable) void ServerHookRope(ADITruck* Truck, int32 Point);
	UFUNCTION(Server, Reliable) void ServerTakeRopeEnd(int32 Piece, int32 End);
	UFUNCTION(Server, Reliable) void ServerShovel(FVector_NetQuantize10 At);
	UFUNCTION(Server, Reliable) void ServerLayPlank(FVector_NetQuantize10 At, float YawDeg);
	UFUNCTION(Client, Reliable) void ClientSay(const FString& S);
	// The hand winch (Docs/Recovery.md "The hand winch").
	UFUNCTION(Server, Reliable) void ServerSlingWinch(int32 Anchor);
	// What: 0 the hook in hand on it, 1 the strap round it, 2 the hand winch slung round it.
	UFUNCTION(Server, Reliable) void ServerWild(const FDIWildSpot& Spot, uint8 What);
	UFUNCTION(Server, Reliable) void ServerHookWinch(ADITruck* Truck, int32 Point);
	UFUNCTION(Server, Reliable) void ServerUnhookWinch();
	UFUNCTION(Server, Reliable) void ServerPackWinch(bool bInHand);
	UFUNCTION(Server, Reliable) void ServerHaulWinch(int32 Piece, int8 InDir);

	// The owner's machine: what the hands would do with H now (for the HUD and the test).
	FString PromptNow() const { return Prompt; }
	// The lever on a winch's own control box in this hand (one click takes it, the wheel works it, the next
	// click lets go): which truck's, and which way it is held (-1 out, 0 middle, 1 in).
	ADITruck* WinchBoxHeld() const;
	int32 WinchBoxDir() const { return BoxDir; }
	// What became of the last click at a winch box's lever (taken, let go and why, or another area had it):
	// for the bay test to say why the lever wasn't taken.
	const FString& WinchBoxNote() const { return BoxNote; }

private:
	APlayerController* PC() const;
	APlayerController* LocalPC() const;
	APawn* HostPawn() const;
	bool Pressed(const FKey& K) const;
	bool Down(const FKey& K) const;
	void Local(float Dt);
	void Seat(ADITruck* T);
	void Foot(APawn* P, float Dt);
	void SetLever(ADITruck* T, int32 InDir, int32 Which = 0);
	void Tell(const FString* Why);

	// What the hands point at this frame.
	enum class EAim : uint8
	{
		None,
		Hook,     // a truck's hook (on its rest, lying or on something)
		Point,    // a post, tree or tow point (Target)
		Block,    // a rigged strap's block (Piece)
		Strap,    // a rigged strap, to take off (Piece)
		RopeEnd,  // a rope's end on a tow hook (Piece, End)
		KitBox,   // a truck's kit at her tail
		Ground,   // the ground, for the shovel or a plank
		WinchBody, // a rigged hand winch's casing at its tree: its levers (Piece); or your own, its hook in hand, to unsling
		WinchHook, // your rigged hand winch's hook on a truck, to take off (Piece)
		WinchLaid, // your hand winch lying broken, to pick up (Piece)
	};
	struct FAim
	{
		EAim What = EAim::None;
		ADITruck* Truck = nullptr;
		FDIHookTarget Target;
		FDIWildSpot Wild; // a tree, stump, rock or post that isn't an anchor yet (Point, with no Target)
		int32 Piece = -1, End = 0;
		FVector At = FVector::ZeroVector;
		float Dist = 1e9f;
		float Score = 1e9f;
	};
	FAim Aim;
	FVector Eye = FVector::ZeroVector, Dir = FVector::ForwardVector;
	// (0.19.0, the person: "click spot for winch return is always hit or miss, make it bigger and clearer") A held
	// hook's rest, ringed on screen while you stand near it (bRestShown), the ring bold and the click putting it back
	// while you look at it (bRestAimed): anywhere within RestWidth of it.
	bool bRestShown = false, bRestAimed = false;
	FVector RestAt = FVector::ZeroVector;
	void Offer(FAim& Best, EAim What, const FVector& At) const;
	// The trees, stumps, rocks and posts near P that aren't anchors yet, offered as Points along their height (you look
	// at a trunk anywhere up it, not only at where the strap goes).
	void OfferWild(FAim& Best, APawn* P) const;
	FAim LookFor(APawn* P, bool bHook, int32 Carry);
	bool GroundAt(APawn* P, FVector& Out) const;

	TWeakObjectPtr<ADITruck> LeverTruck;
	int32 LeverWhich = 0;
	TWeakObjectPtr<class UDIKitComponent> TickAfter;
	int32 LeverSent = 0;
	TWeakObjectPtr<ADITruck> BoxHeld;
	int32 BoxDir = 0;
	FString BoxNote;
	double BoxTakenAt = 0.0;   // (real seconds, for the note: how long after the take a second press came)
	// A winch box's lever looked at now (null for none), and where its knob is.
	ADITruck* BoxAimed(APawn* P, FVector& Knob, float& Along) const;
	void LetGoBox();
	int32 Choice = 0; // the kit kind chosen at a tail (EKit)
	// The hand winch's own hands (the tool in hand, or its hook): true if they had the frame.
	bool WinchHands(APawn* P, class UDIKitComponent* K);
	double LastHaul = -10.0; // (real seconds: a swing of its lever each DeskStroke while the button is held)
	FString Prompt;
	FDelegateHandle HudHandle;
	void DrawHud(AHUD* Hud, UCanvas* Canvas);
};
