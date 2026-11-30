// What a prompt line says, for the device the player is using now (the owner, 29 Nov 2026: "make the
// tooltips contextual to the controller being used"). Plain C++17, no Unreal, so SimTest holds it.
//
// A prompt names the controls it means in one of two ways:
//   - a token, the action's id in braces: "{Work}: pick up the jack", "Hold {Starter} until she fires".
//     UI/DIPrompts' Key(EDIKey) writes one. This is the way for new prompts.
//   - a keyboard name as the prompts were written before (0.1 - 0.3): "Left mouse: ...", "Hold left
//     mouse", "G: put it down", "press E", "Mouse wheel: turn it", "F1: all the controls". These are read
//     back to the action whose default (or present) key that is, in the place the player is (on foot or
//     in the seat), so they too follow the device and the player's rebinds.
//
// Each becomes a CAP: the key or button drawn as a little key top (or the button's own picture on a
// pad). On the keyboard, the action's first bound key; on a pad, its pad button (Xbox names for an
// XInput pad, PlayStation's for a DualSense or DualShock 4: Cross, Circle, L1...), with LB's combos as
// two caps; an action with no pad button falls back to its keyboard key. Docs/Prompts.md.
#pragma once

#include "Pad/PadLayout.h"

#include <string>
#include <vector>

namespace DeadIronPrompts
{
// The device the player last used.
enum class EDevice : unsigned char { Keyboard, Xbox, PlayStation };

// How a cap is drawn.
enum class EGlyph : unsigned char
{
	Key,        // a key top with its name (keyboard, mouse)
	Face,       // a pad's face button: Xbox's coloured letters, PlayStation's shapes
	Shoulder,   // LB / RB, L1 / R1
	Trigger,    // LT / RT, L2 / R2
	Stick,      // a stick (to push) or its click
	DPad,       // one of the D-pad's arms (an arrow)
	Small       // View / Menu, Create / Options
};

struct FCap
{
	EGlyph Glyph = EGlyph::Key;
	DeadIronPad::EButton Button = DeadIronPad::EButton::None;   // on a pad
	std::string Label;   // what it says: "E", "Left mouse", "L1", "Cross", "Left stick", "D-pad up"
	bool operator==(const FCap& O) const { return Glyph == O.Glyph && Button == O.Button && Label == O.Label; }
};

// A piece of a line: plain text, or a cap.
struct FPiece
{
	bool bCap = false;
	std::string Text;
	FCap Cap;
};

// An action as the prompts need it (the game fills these from Game/DIKeys).
struct FAction
{
	std::string Id;                  // "Work", as EDIKey and the ini name it
	unsigned char Where = 1;         // 1 on foot, 2 in the seat, 3 both (DeadIronPad::EPlace)
	std::string Keys[2];             // the keys bound now, by their shown names ("Left mouse", "E"; "" empty)
	std::string Defaults[2];         // the default keys' shown names
	DeadIronPad::EButton Pad[2] = {DeadIronPad::EButton::None, DeadIronPad::EButton::None};   // on foot (or its only place), driving
	bool PadLB[2] = {false, false};
	std::string PadStick;            // a stick instead of a button ("Left stick"), for the stick-driven ones
};

struct FContext
{
	EDevice Device = EDevice::Keyboard;
	bool bDriving = false;
	const std::vector<FAction>* Actions = nullptr;
};

// The button's name on that device: "A" / "Cross", "LB" / "L1", "View" / "Create", "D-pad up".
std::string ButtonLabel(DeadIronPad::EButton B, EDevice Device);
EGlyph ButtonGlyph(DeadIronPad::EButton B);

// The caps for an action on the context's device (more than one for an LB combo, joined by "+" text).
std::vector<FPiece> CapsFor(const FAction& A, const FContext& C);

// A line, its tokens and keyboard names turned into caps for the context.
std::vector<FPiece> Parse(const std::string& Line, const FContext& C);

// The pieces as plain text (each cap its label): what the tests read, and what a plain-text HUD draws.
std::string Plain(const std::vector<FPiece>& Pieces);
inline std::string Resolve(const std::string& Line, const FContext& C) { return Plain(Parse(Line, C)); }

// A stick-driven pseudo-action the prompts can name though it isn't a binding ("Steer": A / D on the
// keyboard, the left stick on a pad). The game adds "Steer", "Walk" and "Look" to its list.
FAction StickAction(const std::string& Id, unsigned char Where, const std::string& KeyLabel, const std::string& Stick);
} // namespace DeadIronPrompts
