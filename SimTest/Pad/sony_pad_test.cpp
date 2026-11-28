// A DualSense and a DualShock 4 read from their raw HID reports as an Xbox pad (Sim/Pad/PlayStationPad).
#include "simtest.h"
#include "Pad/PlayStationPad.h"

#include <cstring>

using namespace DeadIronPad;

int main()
{
	SIMTEST_SECTION("Which pads");
	SIMTEST_CHECK(SonyPadOf(0x054C, 0x0CE6) == ESonyPad::DualSense, "054C:0CE6 is a DualSense (the owner's)");
	SIMTEST_CHECK(SonyPadOf(0x054C, 0x09CC) == ESonyPad::DualShock4, "054C:09CC is a DualShock 4");
	SIMTEST_CHECK(SonyPadOf(0x045E, 0x0B12) == ESonyPad::None, "an Xbox pad is XInput's, not ours");

	SIMTEST_SECTION("DualSense over USB (report 0x01, 64 bytes)");
	{
		uint8_t R[64] = {};
		R[0] = 0x01;
		R[1] = 128; R[2] = 128; R[3] = 255; R[4] = 0;   // left stick still, right stick right and up
		R[5] = 0; R[6] = 255;                           // L2 let go, R2 right in
		R[8] = 0x08 | 0x20;                             // hat none, Cross
		R[9] = 0x01 | 0x20;                             // L1, Options
		R[10] = 0x00;
		FPadState S;
		SIMTEST_CHECK(ReadSonyReport(ESonyPad::DualSense, R, sizeof(R), S), "read");
		SIMTEST_NEAR(S.LX, 0.0, 0.01, "left stick in the middle");
		SIMTEST_NEAR(S.RX, 1.0, 0.01, "right stick right");
		SIMTEST_NEAR(S.RY, 1.0, 0.01, "right stick pushed up reads up (positive, as Unreal's)");
		SIMTEST_NEAR(S.RT, 1.0, 0.01, "R2 is the right trigger");
		SIMTEST_NEAR(S.LT, 0.0, 0.01, "L2 let go");
		SIMTEST_CHECK(S.Buttons == (BitA | BitLB | BitMenu), "Cross is A, L1 is LB, Options is Menu, no D-pad");
		R[8] = 0x06 | 0x10 | 0x40 | 0x80;   // hat left, Square, Circle, Triangle
		R[9] = 0x02 | 0x10 | 0x40 | 0x80;   // R1, Create, L3, R3
		R[10] = 0x01;                       // PS
		SIMTEST_CHECK(ReadSonyReport(ESonyPad::DualSense, R, sizeof(R), S), "read again");
		SIMTEST_CHECK(S.Buttons == (BitLeft | BitX | BitB | BitY | BitRB | BitView | BitLS | BitRS | BitGuide),
			"Square X, Circle B, Triangle Y, R1 RB, Create View, L3 / R3 the stick clicks, PS the guide, hat left");
		R[8] = 0x01; R[9] = 0; R[10] = 0;
		ReadSonyReport(ESonyPad::DualSense, R, sizeof(R), S);
		SIMTEST_CHECK(S.Buttons == (BitUp | BitRight), "the hat's up-right is D-pad up and right");
	}

	SIMTEST_SECTION("DualSense over Bluetooth (report 0x31, one byte later)");
	{
		uint8_t R[78] = {};
		R[0] = 0x31;
		R[1] = 0x10;                        // the Bluetooth header byte
		R[2] = 0; R[3] = 255; R[4] = 128; R[5] = 128;   // left stick left and down
		R[6] = 200; R[7] = 0;
		R[9] = 0x08 | 0x40;                 // Circle
		FPadState S;
		SIMTEST_CHECK(ReadSonyReport(ESonyPad::DualSense, R, sizeof(R), S), "read");
		SIMTEST_NEAR(S.LX, -1.0, 0.01, "left stick left");
		SIMTEST_NEAR(S.LY, -1.0, 0.01, "pulled down reads down");
		SIMTEST_NEAR(S.LT, 200.0 / 255.0, 0.01, "L2 most of the way");
		SIMTEST_CHECK(S.Buttons == BitB, "Circle is B");
	}

	SIMTEST_SECTION("DualSense over Bluetooth before its full report (short 0x01)");
	{
		uint8_t R[10] = {0x01, 128, 128, 128, 128, 0x08 | 0x80, 0x02, 0, 0, 255};
		FPadState S;
		SIMTEST_CHECK(ReadSonyReport(ESonyPad::DualSense, R, sizeof(R), S), "read");
		SIMTEST_CHECK(S.Buttons == (BitY | BitRB), "Triangle Y, R1 RB");
		SIMTEST_NEAR(S.RT, 1.0, 0.01, "R2");
	}

	SIMTEST_SECTION("DualShock 4 over USB (0x01) and Bluetooth (0x11)");
	{
		uint8_t R[64] = {};
		R[0] = 0x01;
		R[1] = 128; R[2] = 0; R[3] = 128; R[4] = 128;   // left stick up
		R[5] = 0x04 | 0x20;                             // hat down, Cross
		R[6] = 0x01;                                    // L1
		R[8] = 255; R[9] = 0;                           // L2 in
		FPadState S;
		SIMTEST_CHECK(ReadSonyReport(ESonyPad::DualShock4, R, sizeof(R), S), "USB read");
		SIMTEST_NEAR(S.LY, 1.0, 0.01, "left stick up");
		SIMTEST_NEAR(S.LT, 1.0, 0.01, "L2 is the left trigger");
		SIMTEST_CHECK(S.Buttons == (BitDown | BitA | BitLB), "D-pad down, Cross A, L1 LB");
		uint8_t B[78] = {};
		B[0] = 0x11;
		std::memcpy(B + 3, R + 1, 20);
		FPadState T;
		SIMTEST_CHECK(ReadSonyReport(ESonyPad::DualShock4, B, sizeof(B), T), "Bluetooth read");
		SIMTEST_CHECK(T.Buttons == S.Buttons && T.LY == S.LY && T.LT == S.LT, "the same as over USB");
	}

	SIMTEST_SECTION("What isn't a report");
	{
		uint8_t R[64] = {0x05};
		FPadState S;
		SIMTEST_CHECK(!ReadSonyReport(ESonyPad::DualSense, R, sizeof(R), S), "a feature report is not read as sticks");
		SIMTEST_CHECK(!ReadSonyReport(ESonyPad::DualSense, R, 4, S), "too short");
	}
	return SimTest::Finish("sony_pad_test");
}
