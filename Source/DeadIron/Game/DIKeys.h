// The key bindings (Settings > Controller > Key bindings), as Torque Shed UE's FTorqueKeys: every action
// you can rebind, with two slots each (W and Up both drive forward, say). Two actions clash when they
// share a key and a place they're used (on foot, or driving). Only what differs from the defaults is
// saved (Saved/Config/<platform>/GameUserSettings.ini, [DeadIron.Keys]), so new defaults reach everyone.
//
// The on-foot and driving controls are Enhanced Input made in code (ADICharacter, ADITruck): they map
// their actions with MapInto, and Changed() has every one remap. The hands' tools (kit, fix, workshop,
// recovery) read keys each frame with Down / Just. The pads' buttons stay as they are, and Esc is
// always the menu.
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
	// Driving.
	Throttle, Brake, SteerLeft, SteerRight, Handbrake, GearUp, GearDown, Range, FourWD, DiffLock,
	Master, Starter, Stop, HandThrottleUp, HandThrottleDown, View, Leave,
	// Both.
	Help, RightTruck,
	Count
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

	// Enhanced Input: maps both slots of A onto Action in Mapping, each mapping given the modifiers
	// Modify adds (a negate for back and left, say).
	static void MapInto(UInputMappingContext* Mapping, UInputAction* Action, EDIKey A,
		TFunctionRef<void(FEnhancedActionKeyMapping&)> Modify);
	static void MapInto(UInputMappingContext* Mapping, UInputAction* Action, EDIKey A);

	// Bindings changed: every listener (the character's and trucks' mappings) remaps.
	static FSimpleMulticastDelegate& OnChanged();

private:
	static TArray<FKey>& Table();   // Count * Slots, loaded the first time
};
