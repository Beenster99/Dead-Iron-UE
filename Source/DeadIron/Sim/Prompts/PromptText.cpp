#include "Prompts/PromptText.h"
#include "Prompts/PromptPick.h"

#include <cctype>
#include <cstring>

namespace DeadIronPrompts
{
using DeadIronPad::EButton;

namespace
{
bool IsAlpha(char C) { return std::isalpha(static_cast<unsigned char>(C)) != 0; }
bool IsAlnum(char C) { return std::isalnum(static_cast<unsigned char>(C)) != 0; }
char Lower(char C) { return static_cast<char>(std::tolower(static_cast<unsigned char>(C))); }

// Lower case without spaces, so "Space Bar" and "space" and "Spacebar" meet.
std::string Norm(const std::string& S)
{
	std::string Out;
	for (char C : S)
		if (C != ' ') Out += Lower(C);
	if (Out == "space") Out = "spacebar";
	if (Out == "escape") Out = "esc";
	return Out;
}

bool StartsWithNoCase(const std::string& S, size_t At, const char* What)
{
	const size_t N = std::strlen(What);
	if (At + N > S.size()) return false;
	for (size_t i = 0; i < N; ++i)
		if (Lower(S[At + i]) != Lower(What[i])) return false;
	return true;
}

FPiece Text(const std::string& T)
{
	FPiece P;
	P.Text = T;
	return P;
}

FPiece Cap(EGlyph G, EButton B, const std::string& Label)
{
	FPiece P;
	P.bCap = true;
	P.Cap.Glyph = G;
	P.Cap.Button = B;
	P.Cap.Label = Label;
	return P;
}

void Append(std::vector<FPiece>& Out, const std::vector<FPiece>& More)
{
	for (const FPiece& P : More)
	{
		if (!P.bCap && !Out.empty() && !Out.back().bCap) Out.back().Text += P.Text;
		else Out.push_back(P);
	}
}

bool InPlace(const FAction& A, bool bDriving) { return (A.Where & (bDriving ? 2 : 1)) != 0; }

const FAction* FindId(const FContext& C, const std::string& Id)
{
	if (!C.Actions) return nullptr;
	for (const FAction& A : *C.Actions)
		if (A.Id == Id) return &A;
	return nullptr;
}

// The action a keyboard name means where the player is: one whose default key it is first (the
// prompts were written with the defaults), then one it is bound to now.
const FAction* FindKey(const FContext& C, const std::string& Name)
{
	if (!C.Actions) return nullptr;
	const std::string N = Norm(Name);
	for (int Pass = 0; Pass < 2; ++Pass)
		for (const FAction& A : *C.Actions)
		{
			if (!InPlace(A, C.bDriving) || !A.PadStick.empty()) continue;
			const std::string* Names = Pass == 0 ? A.Defaults : A.Keys;
			for (int S = 0; S < 2; ++S)
				if (!Names[S].empty() && Norm(Names[S]) == N) return &A;
		}
	return nullptr;
}

std::vector<FPiece> KeyboardCaps(const FAction& A)
{
	const std::string& K = !A.Keys[0].empty() ? A.Keys[0] : A.Keys[1];
	return {Cap(EGlyph::Key, EButton::None, K.empty() ? std::string("not bound") : K)};
}

// The mouse as the old prompts wrote it, longest first.
struct FMousePhrase
{
	const char* Phrase;
	const char* Key;
};
const FMousePhrase MousePhrases[] = {
	{"left mouse button", "Left mouse"}, {"right mouse button", "Right mouse"}, {"left mouse", "Left mouse"},
	{"right mouse", "Right mouse"}, {"left-click", "Left mouse"}, {"right-click", "Right mouse"},
	{"left click", "Left mouse"}, {"right click", "Right mouse"}, {"middle mouse", "Middle mouse"},
	{"mouse wheel", "Wheel"},
};

// A key's name as the old prompts wrote it at At: a capital letter or digit standing alone, or one of
// the named keys. Returns its length (0: none) and its name.
size_t KeyWordAt(const std::string& S, size_t At, std::string& Name)
{
	static const char* Named[] = {"Tab", "Esc", "Enter", "Space", "Wheel", "wheel", "F10", "F11", "F12", "F1", "F2", "F3", "F4",
		"F5", "F6", "F7", "F8", "F9"};
	for (const char* W : Named)
	{
		const size_t N = std::strlen(W);
		if (S.compare(At, N, W) == 0 && (At + N == S.size() || !IsAlnum(S[At + N])))
		{
			Name = W;
			if (Name == "wheel") Name = "Wheel";
			return N;
		}
	}
	if (At < S.size())
	{
		const char C = S[At];
		const bool bKey = (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9');
		if (bKey && (At + 1 == S.size() || !IsAlnum(S[At + 1])))
		{
			Name = std::string(1, C);
			return 1;
		}
	}
	return 0;
}

// Where a "G: put it down" can begin: the line's start, after two spaces, a "·", a "(" or a "|".
bool ClauseStart(const std::string& S, size_t At)
{
	if (At == 0) return true;
	const unsigned char P = static_cast<unsigned char>(S[At - 1]);
	if (P == '(' || P == '\n' || P == '|') return true;
	if (P == 0xB7 && At >= 2 && static_cast<unsigned char>(S[At - 2]) == 0xC2) return true;   // "·" in UTF-8
	if (P == ' ' && At >= 2)
	{
		const unsigned char Q = static_cast<unsigned char>(S[At - 2]);
		if (Q == ' ' || Q == '(' || Q == '|') return true;
		if (Q == 0xB7 && At >= 3 && static_cast<unsigned char>(S[At - 3]) == 0xC2) return true;
	}
	return false;
}

// The caps for a keyboard name where the player is.
std::vector<FPiece> CapsForKey(const std::string& Name, const FContext& C)
{
	if (Name == "Wheel")
	{
		// The wheel is two actions (up and down): one cap on the keyboard while both are on it, else each.
		const FAction* Down = FindKey(C, "Wheel down");
		const FAction* Up = FindKey(C, "Wheel up");
		if (Down && Up)
		{
			if (C.Device == EDevice::Keyboard && Norm(Down->Keys[0]) == "wheeldown" && Norm(Up->Keys[0]) == "wheelup")
				return {Cap(EGlyph::Key, EButton::None, "Wheel")};
			std::vector<FPiece> Out = CapsFor(*Down, C);
			Append(Out, {Text(" / ")});
			Append(Out, CapsFor(*Up, C));
			return Out;
		}
		return {Cap(EGlyph::Key, EButton::None, "Wheel")};
	}
	if (const FAction* A = FindKey(C, Name)) return CapsFor(*A, C);
	return {Cap(EGlyph::Key, EButton::None, Name)};
}
} // namespace

EGlyph ButtonGlyph(EButton B)
{
	switch (B)
	{
	case EButton::A:
	case EButton::B:
	case EButton::X:
	case EButton::Y: return EGlyph::Face;
	case EButton::LB:
	case EButton::RB: return EGlyph::Shoulder;
	case EButton::LT:
	case EButton::RT: return EGlyph::Trigger;
	case EButton::LS:
	case EButton::RS: return EGlyph::Stick;
	case EButton::Up:
	case EButton::Down:
	case EButton::Left:
	case EButton::Right: return EGlyph::DPad;
	default: return EGlyph::Small;
	}
}

std::string ButtonLabel(EButton B, EDevice Device)
{
	if (Device == EDevice::PlayStation)
		switch (B)
		{
		case EButton::A: return "Cross";
		case EButton::B: return "Circle";
		case EButton::X: return "Square";
		case EButton::Y: return "Triangle";
		case EButton::LB: return "L1";
		case EButton::RB: return "R1";
		case EButton::LT: return "L2";
		case EButton::RT: return "R2";
		case EButton::View: return "Create";
		case EButton::Menu: return "Options";
		case EButton::LS: return "L3";
		case EButton::RS: return "R3";
		default: break;
		}
	if (B == EButton::LS) return "LS";
	if (B == EButton::RS) return "RS";
	return DeadIronPad::ButtonName(B);
}

std::vector<FPiece> CapsFor(const FAction& A, const FContext& C)
{
	if (C.Device == EDevice::Keyboard) return KeyboardCaps(A);
	if (!A.PadStick.empty()) return {Cap(EGlyph::Stick, EButton::None, A.PadStick)};
	const int Slot = A.Where == 3 && C.bDriving ? 1 : 0;
	const EButton B = A.Pad[Slot];
	if (B == EButton::None) return KeyboardCaps(A);   // (no pad button: its key, as that's the way to do it)
	std::vector<FPiece> Out;
	if (A.PadLB[Slot] && B != EButton::LB)
	{
		Out.push_back(Cap(EGlyph::Shoulder, EButton::LB, ButtonLabel(EButton::LB, C.Device)));
		Out.push_back(Text(" + "));
	}
	Out.push_back(Cap(ButtonGlyph(B), B, ButtonLabel(B, C.Device)));
	return Out;
}

FAction StickAction(const std::string& Id, unsigned char Where, const std::string& KeyLabel, const std::string& Stick)
{
	FAction A;
	A.Id = Id;
	A.Where = Where;
	A.Keys[0] = KeyLabel;
	A.Defaults[0] = KeyLabel;
	A.PadStick = Stick;
	return A;
}

std::vector<FPiece> Parse(const std::string& InLine, const FContext& C)
{
	// A vehicle is "it" (Prompts/PromptPick): every line is said that way, however it was written.
	const std::string Line = ItNotHer(InLine);
	std::vector<FPiece> Out;
	std::string Run;
	auto Flush = [&]() {
		if (!Run.empty()) Append(Out, {Text(Run)});
		Run.clear();
	};
	auto Emit = [&](const std::vector<FPiece>& Caps) {
		Flush();
		Append(Out, Caps);
	};
	size_t i = 0;
	while (i < Line.size())
	{
		// A token: {Work}.
		if (Line[i] == '{')
		{
			const size_t End = Line.find('}', i + 1);
			if (End != std::string::npos && End > i + 1)
			{
				const std::string Id = Line.substr(i + 1, End - i - 1);
				if (const FAction* A = FindId(C, Id))
				{
					Emit(CapsFor(*A, C));
					i = End + 1;
					continue;
				}
			}
		}
		const bool bWordStart = i == 0 || !IsAlpha(Line[i - 1]);
		if (bWordStart)
		{
			// The mouse, as the old prompts wrote it.
			bool bMouse = false;
			for (const FMousePhrase& M : MousePhrases)
			{
				const size_t N = std::strlen(M.Phrase);
				if (StartsWithNoCase(Line, i, M.Phrase) && (i + N == Line.size() || !IsAlpha(Line[i + N])))
				{
					Emit(CapsForKey(M.Key, C));
					i += N;
					bMouse = true;
					break;
				}
			}
			if (bMouse) continue;
			// "press E", "hold F".
			for (const char* Verb : {"press ", "hold "})
			{
				const size_t N = std::strlen(Verb);
				std::string Name;
				size_t K = 0;
				if (StartsWithNoCase(Line, i, Verb) && (K = KeyWordAt(Line, i + N, Name)) > 0 && Name != "Wheel")
				{
					Run += Line.substr(i, N);
					Emit(CapsForKey(Name, C));
					i += N + K;
					bMouse = true;
					break;
				}
			}
			if (bMouse) continue;
			// "G: put it down", "Wheel: nearer / further".
			if (ClauseStart(Line, i))
			{
				std::string Name;
				const size_t K = KeyWordAt(Line, i, Name);
				if (K > 0 && i + K < Line.size() && Line[i + K] == ':' && (i + K + 1 == Line.size() || Line[i + K + 1] == ' '))
				{
					Emit(CapsForKey(Name, C));
					i += K;
					continue;
				}
			}
		}
		Run += Line[i];
		++i;
	}
	Flush();
	return Out;
}

std::string Plain(const std::vector<FPiece>& Pieces)
{
	std::string Out;
	for (const FPiece& P : Pieces) Out += P.bCap ? P.Cap.Label : P.Text;
	return Out;
}
} // namespace DeadIronPrompts
