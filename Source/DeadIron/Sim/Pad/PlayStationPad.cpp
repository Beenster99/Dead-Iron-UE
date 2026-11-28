#include "Pad/PlayStationPad.h"

namespace DeadIronPad
{
ESonyPad SonyPadOf(uint16_t Vendor, uint16_t Product)
{
	if (Vendor != 0x054C) return ESonyPad::None;
	switch (Product)
	{
	case 0x0CE6: return ESonyPad::DualSense;
	case 0x0DF2: return ESonyPad::DualSenseEdge;
	case 0x05C4:   // DualShock 4, first model
	case 0x09CC:   // DualShock 4, second model
	case 0x0BA0:   // its USB wireless adaptor
		return ESonyPad::DualShock4;
	default: return ESonyPad::None;
	}
}

const char* SonyPadName(ESonyPad Pad)
{
	switch (Pad)
	{
	case ESonyPad::DualSense: return "DualSense";
	case ESonyPad::DualSenseEdge: return "DualSense Edge";
	case ESonyPad::DualShock4: return "DualShock 4";
	default: return "";
	}
}

float SonyAxis(uint8_t V)
{
	const float F = (float(V) - 127.5f) / 127.5f;
	return F < -1.f ? -1.f : F > 1.f ? 1.f : F;
}

namespace
{
// The hat's eight ways (0 up, clockwise), 8 or more for none.
uint32_t Hat(uint8_t H)
{
	switch (H & 0x0F)
	{
	case 0: return BitUp;
	case 1: return BitUp | BitRight;
	case 2: return BitRight;
	case 3: return BitDown | BitRight;
	case 4: return BitDown;
	case 5: return BitDown | BitLeft;
	case 6: return BitLeft;
	case 7: return BitUp | BitLeft;
	default: return 0;
	}
}

// Both pads share this much: the sticks, then (somewhere) a byte of hat and face buttons, a byte of
// shoulders and the middle buttons, and a byte with the PS button in its lowest bit.
void Fill(FPadState& Out, const uint8_t* S, uint8_t Face, uint8_t Shoulders, uint8_t Ps, uint8_t L2, uint8_t R2)
{
	Out.LX = SonyAxis(S[0]);
	Out.LY = -SonyAxis(S[1]);
	Out.RX = SonyAxis(S[2]);
	Out.RY = -SonyAxis(S[3]);
	Out.LT = float(L2) / 255.f;
	Out.RT = float(R2) / 255.f;
	uint32_t B = Hat(Face);
	if (Face & 0x10) B |= BitX;       // Square
	if (Face & 0x20) B |= BitA;       // Cross
	if (Face & 0x40) B |= BitB;       // Circle
	if (Face & 0x80) B |= BitY;       // Triangle
	if (Shoulders & 0x01) B |= BitLB; // L1
	if (Shoulders & 0x02) B |= BitRB; // R1
	if (Shoulders & 0x10) B |= BitView; // Create / Share
	if (Shoulders & 0x20) B |= BitMenu; // Options
	if (Shoulders & 0x40) B |= BitLS; // L3
	if (Shoulders & 0x80) B |= BitRS; // R3
	if (Ps & 0x01) B |= BitGuide;     // PS
	Out.Buttons = B;
}
} // namespace

bool ReadSonyReport(ESonyPad Pad, const uint8_t* R, size_t Len, FPadState& Out)
{
	if (!R || Len < 10) return false;
	if (Pad == ESonyPad::DualSense || Pad == ESonyPad::DualSenseEdge)
	{
		// USB, and Bluetooth once the pad has been asked for its full report: id 0x01 (USB, 64 bytes) or
		// 0x31 (Bluetooth, 78, one byte later): LX LY RX RY L2 R2 counter, face, shoulders, PS.
		if (R[0] == 0x01 && Len >= 33)
		{
			const uint8_t* D = R + 1;
			Fill(Out, D, D[7], D[8], D[9], D[4], D[5]);
			return true;
		}
		if (R[0] == 0x31 && Len >= 12)
		{
			const uint8_t* D = R + 2;
			Fill(Out, D, D[7], D[8], D[9], D[4], D[5]);
			return true;
		}
		// Bluetooth's short report before that (id 0x01, about 10 bytes): laid out as a DualShock 4's.
		if (R[0] == 0x01)
		{
			const uint8_t* D = R + 1;
			Fill(Out, D, D[4], D[5], D[6], D[7], D[8]);
			return true;
		}
		return false;
	}
	if (Pad == ESonyPad::DualShock4)
	{
		// USB 0x01 (64 bytes): LX LY RX RY, face, shoulders, PS + counter, L2, R2. Bluetooth 0x11: two bytes later.
		const uint8_t* D = R[0] == 0x01 ? R + 1 : R[0] == 0x11 && Len >= 12 ? R + 3 : nullptr;
		if (!D) return false;
		Fill(Out, D, D[4], D[5], D[6], D[7], D[8]);
		return true;
	}
	return false;
}
} // namespace DeadIronPad
