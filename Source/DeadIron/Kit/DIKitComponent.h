// A player's kit on foot (Dead Iron's backpack, pack and hot bar: src/app/inventory.ts, src/sim/items.ts):
// added to every ADICharacter by UDIKitSubsystem, and replicated (the host owns it).
//
// What they have:
//   - their tools, always to hand: every row of Data/Kit/items.json with category "tool" (each player
//     has a set of their own, as in Dead Iron);
//   - their pack: small and medium things put away, up to the table's packKg (15 kg);
//   - what is in their hands: one tool (InHand), or one thing of the world carried (Carried, an
//     ADIKitItem), or nothing. Other areas can mark the hands busy with something that is not an item
//     (the workshop's loose part, Recovery's winch hook): SetHandsBusy.
//
// Keys on foot (read straight from the player's keys, alongside the on-foot mapping):
//   1           empty your hands (a thing carried is put down; a tool goes back in the backpack)
//   2 ... 9, 0  the hot bar: takes its tool or packed thing in hand, or puts it away if already there
//   Tab         the backpack panel: every tool and packed thing; click one to take it in hand, or point
//               at one and press a hot bar key to put it on that key; Tab or Esc shuts it
//   Left mouse  with empty hands, pick up the thing you look at; carrying, put it down where the orange
//               square shows (the mouse wheel moves the square nearer or further): Gear/DICarryHands,
//               the one rule for every held thing (Docs/Gear.md)
//   G           put down what you carry (as left mouse);  Q: put it in your pack (if it goes)
// The hot bar's keys are kept on this machine (GameUserSettings.ini, [DeadIron.HotBar]).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIKitComponent.generated.h"

class ADIKitItem;
class AHUD;
class APawn;
class APlayerController;
class UCanvas;
class UStaticMeshComponent;

// A thing in a player's pack.
USTRUCT()
struct FDIPacked
{
	GENERATED_BODY()

	UPROPERTY() FName Kind;
	UPROPERTY() float Amount = 0.f;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FDIBusyLetGo, FName /*By*/);

UCLASS(ClassGroup = (DeadIron))
class UDIKitComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIKitComponent();

	static UDIKitComponent* Of(const AActor* Owner);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- both sides ----
	// The tool in hand (a row id: "spanner", "multimeter"...), or None.
	FName InHand() const { return Tool; }
	// The torch, held in the LEFT hand (0.13.0, the person: "When using a torch it should be held in the left
	// hand to allow the right hand to switch switches and continue to interact with things"): taken from the
	// hot bar or the backpack it goes in the left hand, on, and the right hand stays as it was (empty, a tool,
	// something carried). Its key again, or key 1 with nothing in the right hand, puts it away.
	static const FName TorchKind;
	bool TorchInLeft() const { return bLeftTorch; }
	// The thing of the world carried in the hands, or null.
	ADIKitItem* Carrying() const { return Carried; }
	// Nothing in the hands: no tool, nothing carried, not busy.
	bool HandsEmpty() const { return Tool.IsNone() && !Carried && BusyBy.IsNone(); }
	// Who has the hands busy with something that is not an item (None: nobody).
	FName HandsBusyWith() const { return BusyBy; }
	// Whether Kind can be taken out while the hands are busy (SetHandsBusy's Tools).
	bool ToolWhileBusy(FName Kind) const { return !BusyBy.IsNone() && BusyTools.Contains(Kind); }
	const TArray<FDIPacked>& Pack() const { return Packed; }
	float PackKg() const;

	// ---- host ----
	// Another area's thing in the hands (a loose part, the winch hook): no tool and nothing can be
	// taken while it is set, and key 1 calls BusyLetGo so that area can let go of it. Tools: the ones that
	// can still be taken out with it in the hands (the workshop's part held up to blast, prime or paint:
	// the sandblaster and the guns); with one of them out, key 1 puts the tool away first.
	void SetHandsBusy(FName By, const TArray<FName>& Tools = TArray<FName>());
	void ClearHandsBusy(FName By);
	FDIBusyLetGo BusyLetGo;
	// A thing of the world into this player's hands (what they had is put away or down first). False if refused.
	bool HostTake(ADIKitItem* Item);
	// What they carry put down at their feet; returned (null if nothing).
	ADIKitItem* HostDropCarried();
	// What they carry laid where the square showed: its actor at At (Gear/DICarryPlace works it out).
	ADIKitItem* HostLayCarried(const FTransform& At);
	// What they carry let go of without being put down (it has been fitted, poured empty and left...): the hands are free.
	void HostReleaseCarried();
	// A tool into the hands (None: empty them). The torch goes into the left hand (HostSetTorch).
	void HostSetTool(FName Kind);
	// The torch into the left hand (on) or put away.
	void HostSetTorch(bool bIn);
	// A packed thing into the hands, or the carried thing into the pack.
	bool HostUnpack(int32 Index);
	bool HostPackCarried(FString* Why = nullptr);
	// Has one of Kind in their pack or their hands (a gasket kit, a copper washer: Docs/OilLeaks.md).
	bool HasPackedOrCarried(FName Kind) const;
	// One of Kind used up: from their pack first, else the one in their hands. False if they had none.
	bool HostUsePacked(FName Kind);
	// One of Kind into their pack (a ratchet strap taken off a load: Cargo/DICargoComponent). False (and why) if
	// it won't go: the caller puts it down instead.
	bool HostAddPacked(FName Kind, FString* Why = nullptr);

	// ---- the owner's machine ----
	// How near (cm) the nearest thing another area's hands are pointing at this frame is; the
	// workshop yields to anything nearer (set each frame before the workshop looks: see Docs/Kit.md).
	void ClaimAim(float Dist, FName By);
	float ClaimedAim() const;
	FName ClaimedBy() const;
	// This frame's press of the Work key (left mouse) was used by an area (stowing the hoist's remote,
	// the booster on her terminals...), so what is carried isn't also put down by it (Gear/DICarryHands).
	void TakeWorkPress(FName By);
	bool WorkPressTaken() const;
	// Which area took this frame's press (NAME_None when none has): for a test to say who had the click.
	FName WorkPressTakenBy() const;
	bool PanelOpen() const { return bPanel; }
	// What the hands say this frame (another area's line, drawn with the kit's).
	// Another area's line for this frame (the fix, recovery and trailer hands, righting): straight to the
	// one band of prompts above the hot bar (UI/DIPrompts.h), whichever ticks first.
	void SetPrompt(const FString& S);
	// What is drawn in their hand (the tests look at it).
	const UStaticMeshComponent* InHandMesh() const { return Shown; }
	// What the tool in hand is drawn as when it isn't itself (None: itself): the filler's tub becomes the sander
	// while its panel is sanded (Workshop/DIWorkshopHands). A model of its own, /Game/Tools/SM_<Look>.
	FName ShownAs() const { return ShownAsKind; }
	void SetShownAs(FName Look);
	// The torch drawn in the left hand (null or hidden: none).
	const UStaticMeshComponent* LeftHandMesh() const { return LeftShown; }
	// The tool seen from your own eyes moved from its usual place (Sim/Avatar/ToolGrip ToolView): turned
	// by Turn about its grip and shifted by Nudge, both in the view's frame (cm). The workshop's hands use it
	// to keep a gun out of the way while a part is held up to work on, pointing where the jet goes.
	void SetViewPose(const FQuat& Turn, const FVector& Nudge);
	// The penetrating oil can squirting (left mouse held with it in hand): on every machine, and what this
	// machine shows of it (Kit/DIOilSquirt: drops in the air, its sound).
	bool Squirting() const;
	int32 SquirtDrops() const;
	bool SquirtSounding() const;
	// Sat in a truck (Game/DICharacter): what is in their hand isn't drawn at her door meanwhile.
	void HideInHand(bool bHide);
	void Say(const FString& S, float For = 3.f);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

	// How far a hand reaches to pick something up (cm), and how near the host wants you (cm).
	static constexpr float Reach = 220.f;
	static constexpr float HostNear = 400.f;

private:
	// (The hands-off test sends what a player's keys would: Fix/DIFixTest.)
	friend class ADIFixTest;
	APawn* Pawn() const;
	APlayerController* LocalPC() const;

	// ---- replicated ----
	UPROPERTY(ReplicatedUsing = OnRep_Hands)
	FName Tool;
	UPROPERTY(ReplicatedUsing = OnRep_Hands)
	TObjectPtr<ADIKitItem> Carried;
	UPROPERTY(Replicated)
	FName BusyBy;
	UPROPERTY(Replicated)
	TArray<FName> BusyTools;
	UPROPERTY(ReplicatedUsing = OnRep_Hands)
	TArray<FDIPacked> Packed;
	// The oil can squirting (the owner's machine says; the others see it).
	UPROPERTY(Replicated)
	bool bSquirt = false;
	UPROPERTY(ReplicatedUsing = OnRep_Left)
	bool bLeftTorch = false;
	UFUNCTION()
	void OnRep_Left();
	bool bLocalSquirt = false;
	bool bTestSquirt = false;   // (the hands-off tests hold the button)
	TSharedPtr<struct FDIOilSquirt> Squirt;
	void TickSquirt(float Dt);
	UFUNCTION()
	void OnRep_Hands();

	// The tool in hand drawn: in front of the eyes for its owner, at the hip for the others.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Shown;
	FName ShownKind;
	FName ShownAsKind, ShownAsFor;
	// The torch in the left hand: before the eyes low and left for its owner, at the left hip for the others.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> LeftShown;
	bool bLeftHidden = false;
	void ShowLeft();
	FQuat ViewTurn = FQuat::Identity;
	FVector ViewNudge = FVector::ZeroVector;
	FTransform ViewPlace(FName K) const;
	uint64 WorkTakenFrame = 0;
	FName WorkTakenBy;
	void ShowHands();

	// ---- the owner's machine ----
	TArray<FName> HotBar;
	void LoadHotBar();
	void SaveHotBar() const;
	void Local(float Dt);
	void UseKey(int32 Key);
	bool Pressed(const FKey& K) const;
	bool Down(const FKey& K) const;
	TWeakObjectPtr<ADIKitItem> AimItem;
	float AimDist = 0.f;
	void LookAlong();
	float ClaimDist = 1e9f;
	FName ClaimBy;
	uint64 ClaimFrame = 0;
	FString Prompt, Said;
	double SaidUntil = 0;
	// The panel.
	bool bPanel = false;
	void OpenPanel(bool bOpen);
	struct FTile
	{
		FName Kind;      // a tool's kind, or a packed thing's
		int32 Pack = -1; // its place in the pack, or -1 for a tool
		FBox2D Box;
	};
	TArray<FTile> Tiles;
	int32 HoverTile = -1;
	FDelegateHandle HudHandle;
	void DrawHud(AHUD* Hud, UCanvas* Canvas);
	void DrawPanel(UCanvas* Canvas);

	// The start test (Game/DIStartTest) works the hands as a player would.
	friend class ADIStartTest;

	// ---- host ----
	bool HostNearTo(const FVector& At) const;
	UFUNCTION(Server, Reliable)
	void ServerSetTool(FName Kind);
	UFUNCTION(Server, Reliable)
	void ServerSetTorch(bool bIn);
	UFUNCTION(Server, Reliable)
	void ServerTake(ADIKitItem* Item);
	UFUNCTION(Server, Reliable)
	void ServerDrop();
	UFUNCTION(Server, Reliable)
	void ServerUnpack(int32 Index);
	UFUNCTION(Server, Reliable)
	void ServerPackCarried();
	UFUNCTION(Server, Reliable)
	void ServerEmptyHands();
	UFUNCTION(Server, Reliable)
	void ServerSetSquirt(bool bOn);
};
