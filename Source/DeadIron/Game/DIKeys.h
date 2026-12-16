// The key bindings (Settings > Controller > Key bindings), as Torque Shed UE's FTorqueKeys: every action
// you can rebind, with two slots each (W and Up both drive forward, say). Two actions clash when they
// share a key and a place they're used (on foot, or driving). Only what differs from the defaults is
// saved (Saved/Config/<platform>/GameUserSettings.ini, [DeadIron.Keys]), so new defaults reach everyone.
//
// The on-foot and driving controls are Enhanced Input made in code (ADICharacter, ADITruck): they map
// their actions with MapInto, and Changed() has every one remap. The hands' tools (kit, fix, workshop,
// recovery) read keys each frame with Down / Just. Esc is always the menu.
//
// The controller: each action also has a pad button, Dead Iron's layout by default (its App.ts and
// README, "Xbox controller"), with Dead Iron's LB MODIFIER: LB held turns the other buttons into a
// second set ("LB + A" the starter), a combo is never also its plain button, and LB on its own counts
// as a quick TAP (gear down, the last tool). Read with PadDown / PadJust / PadValue, which keep those
// rules. An action used in both places (Help, Menu) has a pad button for each (on foot, driving). The
// sticks are not bindings (walk, look, steer).
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class APlayerController;
class UInputAction;
class UInputMappingContext;
class UInputModifier;
struct FEnhancedActionKeyMapping;

enum class EDIKey : uint8
{
	// On foot.
	WalkForward, WalkBack, WalkLeft, WalkRight, Run, Crouch, Jump, Board,
	Work, AltWork, Interact, Drop, Pack, Backpack,
	Hot1, Hot2, Hot3, Hot4, Hot5, Hot6, Hot7, Hot8, Hot9, Hot10,
	AdjustUp, AdjustDown, WinchIn, WinchOut, Hook, ColourPrev, ColourNext, Finish, Coat,
	HoistUp, HoistDown, HoistLeft, HoistRight, CraneOut, CraneIn,
	HotNext, HotPrev,
	Lie, Push, Spray,
	// Driving.
	Throttle, Brake, SteerLeft, SteerRight, Handbrake, GearUp, GearDown, Range, FourWD, DiffLock,
	Master, Starter, Stop, HandThrottleUp, HandThrottleDown, View, Leave, SeatWork, SeatWorkBack, Horn, Lights,
	CamCloser, CamFurther,
	// Both.
	Help, Menu, RightTruck, Map, Trucks, ChangeSeat, Ping, Talk,
	// Driving (14 Dec 2026, added last so saved bindings keep their places): the clutch (Settings > Gameplay > Clutch).
	Clutch,
	// On foot (15 Dec 2026, added last so saved bindings keep their places): a truck crane's boom up and down,
	// its controls in hand (the person: "an UP and DOWN for the crane", the Drover's luffing boom).
	CraneRaise, CraneLower,
	// Both (16 Dec 2026, added last so saved bindings keep their places): hold to bring the compass up in the left hand
	// (Compass/DIHandCompass; the person: "hold the K key and an actual compass is brought up in hand").
	Compass,
	Count
};

// A pad binding: a button (or trigger), alone or with LB held.
struct FDIPadKey
{
	FKey Key;
	bool bLB = false;
	bool IsValid() const { return Key.IsValid(); }
	bool operator==(const FDIPadKey& O) const { return Key == O.Key && bLB == O.bLB; }
	bool operator!=(const FDIPadKey& O) const { return !(*this == O); }
};

struct FDIKeys
{
	enum : uint8 { Foot = 1, Drive = 2, Both = Foot | Drive };
	static constexpr int32 Slots = 2;

	struct FAction
	{
		const TCHAR* Id;      // the ini key
		const TCHAR* Label;   // what it does, as the Key bindings page lists it
		uint8 Where;          // Foot, Drive or Both
		const TCHAR* Group;   // the page's heading it sits under
		FKey Default[Slots];
		FDIPadKey Pad[2];     // on foot (or its only place), driving (Both only)
	};
	static const FAction& Action(EDIKey A);

	// The key in a slot (an invalid FKey when it's empty).
	static FKey Get(EDIKey A, int32 Slot = 0);
	static void Set(EDIKey A, int32 Slot, const FKey& Key);
	static void ResetAll();
	static void Save();

	// Held, or pressed this frame, on either slot.
	static bool Down(const APlayerController* PC, EDIKey A);
	static bool Just(const APlayerController* PC, EDIKey A);

	// Either slot by a test of the caller's own (the hands' tools read keys through their own Pressed / Down).
	static bool Any(EDIKey A, TFunctionRef<bool(const FKey&)> Test)
	{
		for (int32 S = 0; S < Slots; ++S)
		{
			const FKey K = Get(A, S);
			if (K.IsValid() && Test(K)) return true;
		}
		return false;
	}

	// "W / Up", for the help lines and the Key bindings page.
	static FString Text(EDIKey A);
	static FString KeyName(const FKey& Key);
	// The first other action (its label) that shares one of its keys in a place both are used ("" for none).
	static FString Clash(EDIKey A);
	// Keys a binding can take: the keyboard and the mouse's buttons and wheel (not the pads, not Esc).
	static bool Bindable(const FKey& Key);

	// --- The controller ---
	// How many pad buttons an action has: 2 for one used in both places (on foot, driving), else 1.
	static int32 PadSlots(EDIKey A) { return Action(A).Where == Both ? 2 : 1; }
	// Its pad button (bDriving picks the driving one of a Both action; ignored otherwise).
	static FDIPadKey GetPad(EDIKey A, bool bDriving = false);
	static void SetPad(EDIKey A, bool bDriving, const FDIPadKey& Pad);
	// Buttons a pad binding can take: the face buttons, shoulders, triggers, stick clicks, D-pad,
	// View and Menu (not the sticks' axes).
	static bool PadBindable(const FKey& Key);
	static FString PadName(const FDIPadKey& Pad);     // "LB + A", "D-pad up", "RT"
	static FString PadText(EDIKey A, bool bDriving = false);   // its name, or "" for none
	// Held / pressed this frame by the rules above (a trigger counts past a light press).
	static bool PadDown(const APlayerController* PC, EDIKey A, bool bDriving = false);
	static bool PadJust(const APlayerController* PC, EDIKey A, bool bDriving = false);
	// How far: a trigger's travel 0..1, a button 0 or 1 (0 while its combo rule hides it).
	static float PadValue(const APlayerController* PC, EDIKey A, bool bDriving = false);
	// A trigger's analog key for an Enhanced Input axis (RT's is Gamepad_RightTriggerAxis); else the key.
	static FKey PadAxisKey(const FDIPadKey& Pad);
	// LB is held (the other buttons are combos now).
	static bool PadModifier(const APlayerController* PC);
	static constexpr float LBTap = 0.35f;   // s: LB let go within this, with no combo, is a tap (Dead Iron's)

	// Enhanced Input: maps both slots of A onto Action in Mapping, each mapping given the modifiers
	// Modify adds (a negate for back and left, say).
	static void MapInto(UInputMappingContext* Mapping, UInputAction* Action, EDIKey A,
		TFunctionRef<void(FEnhancedActionKeyMapping&)> Modify);
	static void MapInto(UInputMappingContext* Mapping, UInputAction* Action, EDIKey A);

	// Bindings changed: every listener (the character's and trucks' mappings) remaps.
	static FSimpleMulticastDelegate& OnChanged();

private:
	static TArray<FKey>& Table();   // Count * Slots, loaded the first time
	static TArray<FDIPadKey>& PadTable();   // Count * 2
};
