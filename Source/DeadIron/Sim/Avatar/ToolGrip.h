// How a hand tool is held (Docs/Avatar.md "Tool grips"): where it sits before its holder's eyes (or at his
// hip, seen by the others) and the handle his right hand closes round, both in the frame of the tool's
// Grip socket (Tools/tools: cm, X its working end, Y its right, Z its top). Kit/DIKitItem places the tool
// by ToolView; Avatar/DIAvatarComponent puts his hand round it with HoldTarget; SimTest/Avatar/grip_test
// checks every tool's grip on its real model.
#pragma once

#include <map>
#include <string>

#include "Avatar/AvatarPose.h"

namespace DeadIronAvatar
{
// The handle (Data/Tools/tools.json "hold", made by Tools/tools/blender_hand_tools.py in Blender's frame,
// metres): its cross-section a rounded rectangle about Mid, square to Along (the hand's thumb side that
// way), PalmSide the way from its middle to the palm, Half deep that way, Wide across, its corners Round.
// The palm's middle sits Slide across from Mid (a long flat thing held near one edge: the pump's pedal).
// "trigger" and "loose" below.
struct FToolHold
{
	V3 Mid, Along = V3(1, 0, 0), PalmSide = V3(0, 1, 0);
	double Half = 0.0, Wide = 0.0, Round = 0.0, Slide = 0.0;
	// A trigger in front of it ("trigger", m toward its working end): the first two fingers round both.
	double Trigger = 0.0;
	// Each ray out of the handle's middle meets its surface within Loose of the outline (grip_test; a coil
	// of rope is a stack of round turns, not a flat-sided block).
	double Loose = 0.4;
};

// Every tool's hold from Data/Tools/tools.json, in the socket's frame (cm). False if it can't be read.
bool ReadToolHolds(const std::string& Path, std::map<std::string, FToolHold>& Out, std::string* Error = nullptr);

// Where a held tool's Grip socket goes: in its holder's own view (camera space, cm: X ahead, Y right, Z
// up) or, seen by the others, from his capsule's middle (his body's turn). Unreal's rotator, degrees.
struct FToolView
{
	double Pitch = 0.0, Yaw = 0.0, Roll = 0.0;
	V3 At;
};
FToolView ToolView(const std::string& Kind, bool bFirstPerson);

// Unreal's FRotator(Pitch, Yaw, Roll) as a turn (its axes: X ahead, Y right, Z up).
Quat RotatorTurn(double Pitch, double Yaw, double Roll);

// His right hand round a tool's handle, the tool's socket at At turned by Turn in his body frame.
FHandTarget HoldTarget(const FToolHold& H, const Quat& Turn, const V3& At);
} // namespace DeadIronAvatar
