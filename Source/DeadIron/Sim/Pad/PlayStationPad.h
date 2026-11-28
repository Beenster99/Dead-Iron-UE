// A Sony pad (DualSense, DualShock 4) read straight from its HID input reports, as an Xbox pad's
// state, so the game plays with it without Steam or a remapper (owner, 28 Nov 2026: "the controller
// does not work at all"; Unreal on Windows reads only XInput pads). Plain C++17: the report layouts
// and the Xbox names for each control, tested in SimTest/Pad. Pad/DIPlayStationPad.cpp reads the
// device and feeds Unreal. Docs/Controller.md.
//
// Cross is A, Circle B, Square X, Triangle Y, L1 / R1 LB / RB, L2 / R2 the triggers, Create (Share) View,
// Options Menu, L3 / R3 the stick clicks, the D-pad the D-pad: the positions an Xbox pad has them in.
#pragma once

#include <cstddef>
#include <cstdint>

namespace DeadIronPad
{
enum class ESonyPad : unsigned char { None, DualSense, DualSenseEdge, DualShock4 };

// The pad a USB vendor and product id is, or None.
ESonyPad SonyPadOf(uint16_t Vendor, uint16_t Product);
const char* SonyPadName(ESonyPad Pad);

// The Xbox buttons, as bits of FPadState::Buttons.
enum EPadBit : uint32_t
{
	BitA = 1u << 0, BitB = 1u << 1, BitX = 1u << 2, BitY = 1u << 3,
	BitLB = 1u << 4, BitRB = 1u << 5, BitView = 1u << 6, BitMenu = 1u << 7,
	BitLS = 1u << 8, BitRS = 1u << 9,
	BitUp = 1u << 10, BitDown = 1u << 11, BitLeft = 1u << 12, BitRight = 1u << 13,
	BitGuide = 1u << 14,
};
constexpr int NumPadBits = 15;

struct FPadState
{
	// Sticks -1..1 with up and right positive (as Unreal's Gamepad_LeftY is), triggers 0..1.
	float LX = 0.f, LY = 0.f, RX = 0.f, RY = 0.f, LT = 0.f, RT = 0.f;
	uint32_t Buttons = 0;
};

// One input report (Report[0] is its report id) into the state. False if it isn't one this pad sends
// with its sticks and buttons (an output's echo, a feature report, too short).
bool ReadSonyReport(ESonyPad Pad, const uint8_t* Report, size_t Len, FPadState& Out);

// A stick's byte (0 left / up, 128 the middle, 255 right / down) as -1..1.
float SonyAxis(uint8_t V);
} // namespace DeadIronPad
