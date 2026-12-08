#include "UI/DIPrompts.h"

#include "UI/DIInputDevice.h"
#include "Game/DIKeys.h"
#include "Game/DISettings.h"
#include "Prompts/PromptPick.h"
#include "Prompts/PromptText.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "UI/Front/DIStyle.h"

namespace DIPromptsDetail
{
struct FLine
{
	FString Text;
	FColor Colour;
	DeadIronPrompts::EKind Kind = DeadIronPrompts::EKind::Work;
};
TArray<FLine>& Pending()
{
	static TArray<FLine> L;
	return L;
}
TArray<FString>& Texts()
{
	static TArray<FString> T;
	return T;
}
TArray<FString>& Drawn()
{
	static TArray<FString> T;
	return T;
}
bool GDriving = false;
bool GHolding = false;

using DeadIronPad::EButton;
using DeadIronPrompts::EGlyph;

EButton ButtonOf(const FKey& K)
{
	if (!K.IsValid()) return EButton::None;
	struct FMap { const FKey* Key; EButton B; };
	static const FMap Map[] = {{&EKeys::Gamepad_FaceButton_Bottom, EButton::A}, {&EKeys::Gamepad_FaceButton_Right, EButton::B},
		{&EKeys::Gamepad_FaceButton_Left, EButton::X}, {&EKeys::Gamepad_FaceButton_Top, EButton::Y}, {&EKeys::Gamepad_LeftShoulder, EButton::LB},
		{&EKeys::Gamepad_RightShoulder, EButton::RB}, {&EKeys::Gamepad_LeftTrigger, EButton::LT}, {&EKeys::Gamepad_RightTrigger, EButton::RT},
		{&EKeys::Gamepad_LeftTriggerAxis, EButton::LT}, {&EKeys::Gamepad_RightTriggerAxis, EButton::RT}, {&EKeys::Gamepad_Special_Left, EButton::View},
		{&EKeys::Gamepad_Special_Right, EButton::Menu}, {&EKeys::Gamepad_LeftThumbstick, EButton::LS}, {&EKeys::Gamepad_RightThumbstick, EButton::RS},
		{&EKeys::Gamepad_DPad_Up, EButton::Up}, {&EKeys::Gamepad_DPad_Down, EButton::Down}, {&EKeys::Gamepad_DPad_Left, EButton::Left},
		{&EKeys::Gamepad_DPad_Right, EButton::Right}};
	for (const FMap& M : Map)
		if (*M.Key == K) return M.B;
	return EButton::None;
}

std::string Utf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
FString FromUtf8(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

// Every binding as the plain prompt code reads them, made again when the bindings change.
const std::vector<DeadIronPrompts::FAction>& Actions()
{
	static std::vector<DeadIronPrompts::FAction> All;
	static bool bDirty = true, bBound = false;
	if (!bBound)
	{
		bBound = true;
		FDIKeys::OnChanged().AddLambda([]() { bDirty = true; });
	}
	if (!bDirty) return All;
	bDirty = false;
	All.clear();
	for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
	{
		const EDIKey A = (EDIKey)I;
		const FDIKeys::FAction& Row = FDIKeys::Action(A);
		DeadIronPrompts::FAction P;
		P.Id = Utf8(Row.Id);
		P.Where = Row.Where;
		for (int32 S = 0; S < 2; ++S)
		{
			P.Keys[S] = Utf8(FDIKeys::KeyName(FDIKeys::Get(A, S)));
			P.Defaults[S] = Utf8(FDIKeys::KeyName(Row.Default[S]));
		}
		for (int32 S = 0; S < FDIKeys::PadSlots(A); ++S)
		{
			const FDIPadKey Pad = FDIKeys::GetPad(A, S == 1);
			P.Pad[S] = ButtonOf(Pad.Key);
			P.PadLB[S] = Pad.bLB;
		}
		All.push_back(MoveTemp(P));
	}
	auto Pair = [](EDIKey A, EDIKey B) { return Utf8(FDIKeys::KeyName(FDIKeys::Get(A)) + TEXT(" / ") + FDIKeys::KeyName(FDIKeys::Get(B))); };
	All.push_back(DeadIronPrompts::StickAction("Steer", 2, Pair(EDIKey::SteerLeft, EDIKey::SteerRight), "Left stick"));
	All.push_back(DeadIronPrompts::StickAction("Walk", 1,
		Utf8(FDIKeys::KeyName(FDIKeys::Get(EDIKey::WalkForward)) + TEXT(" ") + FDIKeys::KeyName(FDIKeys::Get(EDIKey::WalkLeft)) + TEXT(" ") +
			 FDIKeys::KeyName(FDIKeys::Get(EDIKey::WalkBack)) + TEXT(" ") + FDIKeys::KeyName(FDIKeys::Get(EDIKey::WalkRight))),
		"Left stick"));
	All.push_back(DeadIronPrompts::StickAction("Look", 3, "Mouse", "Right stick"));
	return All;
}

DeadIronPrompts::FContext Context()
{
	DeadIronPrompts::FContext C;
	C.Device = FDIInputDevice::Current();
	C.bDriving = GDriving;
	C.Actions = &Actions();
	return C;
}

// ---- Drawing the caps ----

void Tile(UCanvas* Canvas, float X, float Y, float W, float H, const FLinearColor& C)
{
	FCanvasTileItem T(FVector2D(X, Y), FVector2D(W, H), C);
	T.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(T);
}

// A filled disc, a row of tiles a pixel high at a time.
void Disc(UCanvas* Canvas, float Cx, float Cy, float R, const FLinearColor& C)
{
	for (float Dy = -R + 0.5f; Dy < R; Dy += 1.f)
	{
		const float Half = FMath::Sqrt(FMath::Max(0.f, R * R - Dy * Dy));
		Tile(Canvas, Cx - Half, Cy + Dy - 0.5f, Half * 2.f, 1.f, C);
	}
}

void Line(UCanvas* Canvas, const FVector2D& A, const FVector2D& B, float Thick, const FLinearColor& C)
{
	FCanvasLineItem L(A, B);
	L.LineThickness = Thick;
	L.SetColor(C);
	Canvas->DrawItem(L);
}

void Label(UCanvas* Canvas, UFont* Font, const FString& S, float Cx, float Cy, float Scale, const FLinearColor& C)
{
	float W = 0.f, H = 0.f;
	Canvas->StrLen(Font, S, W, H);
	FCanvasTextItem T(FVector2D(Cx - W * Scale * 0.5f, Cy - H * Scale * 0.5f), FText::FromString(S), Font, C);
	T.Scale = FVector2D(Scale, Scale);
	Canvas->DrawItem(T);
}

// The colours the pads print on their buttons.
FLinearColor FaceColour(EButton B, bool bSony)
{
	if (bSony)
		switch (B)
		{
		case EButton::A: return FLinearColor(0.55f, 0.72f, 1.f);    // cross, blue
		case EButton::B: return FLinearColor(1.f, 0.42f, 0.47f);    // circle, red
		case EButton::X: return FLinearColor(0.96f, 0.6f, 0.86f);   // square, pink
		default: return FLinearColor(0.35f, 0.88f, 0.72f);          // triangle, green
		}
	switch (B)
	{
	case EButton::A: return FLinearColor(0.33f, 0.72f, 0.2f);
	case EButton::B: return FLinearColor(0.86f, 0.2f, 0.18f);
	case EButton::X: return FLinearColor(0.15f, 0.45f, 0.92f);
	default: return FLinearColor(0.95f, 0.72f, 0.08f);
	}
}

const FLinearColor CapRim(0.86f, 0.86f, 0.82f, 0.95f);
const FLinearColor CapFace(0.1f, 0.1f, 0.11f, 0.95f);

// How wide a cap is at this line height.
float CapWidth(UCanvas* Canvas, UFont* Font, const DeadIronPrompts::FCap& Cap, float H, float Scale)
{
	if (Cap.Glyph == EGlyph::Face || Cap.Glyph == EGlyph::DPad) return H;
	float W = 0.f, Th = 0.f;
	Canvas->StrLen(Font, FromUtf8(Cap.Label), W, Th);
	return FMath::Max(H, W * Scale * 0.82f + H * 0.6f);
}

void DrawCap(UCanvas* Canvas, UFont* Font, const DeadIronPrompts::FCap& Cap, float X, float Y, float W, float H, float Scale)
{
	const bool bSony = FDIInputDevice::Current() == DeadIronPrompts::EDevice::PlayStation;
	const float Cx = X + W * 0.5f, Cy = Y + H * 0.5f;
	if (Cap.Glyph == EGlyph::Face)
	{
		const float R = H * 0.5f;
		const FLinearColor Col = FaceColour(Cap.Button, bSony);
		if (!bSony)
		{
			// Xbox: the button in its colour, its letter on it.
			Disc(Canvas, Cx, Cy, R, Col);
			Label(Canvas, Font, FromUtf8(Cap.Label), Cx, Cy, Scale * 0.8f, FLinearColor(0.04f, 0.04f, 0.04f));
			return;
		}
		// PlayStation: a dark button with its shape on it, in the shape's colour.
		Disc(Canvas, Cx, Cy, R, CapRim);
		Disc(Canvas, Cx, Cy, R - 2.f, CapFace);
		const float S = R * 0.48f, T = FMath::Max(2.f, H * 0.09f);
		switch (Cap.Button)
		{
		case EButton::A:
			Line(Canvas, FVector2D(Cx - S, Cy - S), FVector2D(Cx + S, Cy + S), T, Col);
			Line(Canvas, FVector2D(Cx - S, Cy + S), FVector2D(Cx + S, Cy - S), T, Col);
			break;
		case EButton::B:
			Disc(Canvas, Cx, Cy, S * 1.1f, Col);
			Disc(Canvas, Cx, Cy, S * 1.1f - T, CapFace);
			break;
		case EButton::X:
		{
			const float Q = S * 0.9f;
			Line(Canvas, FVector2D(Cx - Q, Cy - Q), FVector2D(Cx + Q, Cy - Q), T, Col);
			Line(Canvas, FVector2D(Cx + Q, Cy - Q), FVector2D(Cx + Q, Cy + Q), T, Col);
			Line(Canvas, FVector2D(Cx + Q, Cy + Q), FVector2D(Cx - Q, Cy + Q), T, Col);
			Line(Canvas, FVector2D(Cx - Q, Cy + Q), FVector2D(Cx - Q, Cy - Q), T, Col);
			break;
		}
		default:
		{
			const FVector2D Top(Cx, Cy - S * 1.05f), L(Cx - S, Cy + S * 0.7f), Rt(Cx + S, Cy + S * 0.7f);
			Line(Canvas, Top, L, T, Col);
			Line(Canvas, L, Rt, T, Col);
			Line(Canvas, Rt, Top, T, Col);
			break;
		}
		}
		return;
	}
	// A key top: a light rim round a dark face (a pad's shoulders, triggers and sticks a little rounder in tone).
	Tile(Canvas, X, Y, W, H, CapRim);
	const FLinearColor Face = Cap.Glyph == EGlyph::Key ? CapFace : FLinearColor(0.16f, 0.16f, 0.2f, 0.95f);
	Tile(Canvas, X + 2.f, Y + 2.f, W - 4.f, H - 4.f, Face);
	if (Cap.Glyph == EGlyph::DPad)
	{
		// The D-pad: an arrow the way the arm points.
		const float A = H * 0.24f, T = FMath::Max(2.f, H * 0.1f);
		FVector2D P0, P1, P2;
		switch (Cap.Button)
		{
		case EButton::Up: P0 = FVector2D(Cx - A, Cy + A * 0.5f); P1 = FVector2D(Cx, Cy - A * 0.5f); P2 = FVector2D(Cx + A, Cy + A * 0.5f); break;
		case EButton::Down: P0 = FVector2D(Cx - A, Cy - A * 0.5f); P1 = FVector2D(Cx, Cy + A * 0.5f); P2 = FVector2D(Cx + A, Cy - A * 0.5f); break;
		case EButton::Left: P0 = FVector2D(Cx + A * 0.5f, Cy - A); P1 = FVector2D(Cx - A * 0.5f, Cy); P2 = FVector2D(Cx + A * 0.5f, Cy + A); break;
		default: P0 = FVector2D(Cx - A * 0.5f, Cy - A); P1 = FVector2D(Cx + A * 0.5f, Cy); P2 = FVector2D(Cx - A * 0.5f, Cy + A); break;
		}
		Line(Canvas, P0, P1, T, FLinearColor::White);
		Line(Canvas, P1, P2, T, FLinearColor::White);
		return;
	}
	Label(Canvas, Font, FromUtf8(Cap.Label), Cx, Cy, Scale * 0.82f, FLinearColor(1.f, 1.f, 1.f));
}
} // namespace DIPromptsDetail

using namespace DIPromptsDetail;

void FDIPrompts::Add(const FString& Lines, const FColor& Colour) { Add(Lines, Colour, DeadIronPrompts::EKind::Work); }
void FDIPrompts::Place(const FString& Lines, const FColor& Colour) { Add(Lines, Colour, DeadIronPrompts::EKind::Place); }
void FDIPrompts::Said(const FString& Line) { Add(Line, FColor(255, 225, 150), DeadIronPrompts::EKind::Said); }
void FDIPrompts::SetHolding(bool bHolding) { GHolding = bHolding; }

void FDIPrompts::Add(const FString& Lines, const FColor& Colour, DeadIronPrompts::EKind Kind)
{
	TArray<FString> Split;
	Lines.ParseIntoArray(Split, TEXT("\n"), true);
	for (const FString& S : Split)
	{
		const FString T = S.TrimStartAndEnd();
		if (T.IsEmpty() || Texts().Contains(T)) continue;
		Texts().Add(T);
		Pending().Add(FLine{T, Colour, Kind});
	}
}

// (The thing looked at, this frame: drawn at the pointer.)
static FString GDescribed, GLastDescribed, GLastHover;
void FDIPrompts::Describe(const FString& Line) { GDescribed = Line.TrimStartAndEnd(); }
const FString& FDIPrompts::Described() { return GLastDescribed; }
const FString& FDIPrompts::LastHover() { return GLastHover; }

void FDIPrompts::DrawHover(UCanvas* Canvas, float Cx, float Cy)
{
	GLastDescribed = MoveTemp(GDescribed);
	GDescribed.Reset();
	GLastHover.Reset();
	if (GLastDescribed.IsEmpty()) return;
	std::string Name, About;
	DeadIronPrompts::SplitDescribed(Utf8(GLastDescribed), Name, About);
	const FString N = FromUtf8(DeadIronPrompts::ItNotHer(Name)), A = FromUtf8(DeadIronPrompts::ItNotHer(About));
	GLastHover = A.IsEmpty() ? N : N + TEXT(": ") + A;
	// (Hidden with the prompts: Settings > Gameplay > Hints and prompts.)
	UFont* Font = FDIStyle::Font(EDIFace::Label);   // (the period type, UI/Front/DIStyle)
	if (!Canvas || !Font || !FDISettings::Get().bShowPrompts) return;
	// Just right of and below the dot, so the dot and what it is on stay clear: the name in white, what it
	// is under it, smaller and paler, on a dark tag.
	const float Big = ScaleFor(Canvas->ClipY) * 0.9f, Small = ScaleFor(Canvas->ClipY) * 0.68f;
	float Nw = 0.f, Nh = 0.f, Aw = 0.f, Ah = 0.f;
	Canvas->StrLen(Font, N, Nw, Nh);
	Nw *= Big;
	Nh *= Big;
	if (!A.IsEmpty())
	{
		Canvas->StrLen(Font, A, Aw, Ah);
		Aw *= Small;
		Ah *= Small;
	}
	const float Pad = FMath::Max(5.f, Nh * 0.25f);
	const float W = FMath::Max(Nw, Aw) + Pad * 2.f, H = Nh + (A.IsEmpty() ? 0.f : Ah + Pad * 0.3f) + Pad * 2.f;
	float X = Cx + FMath::Max(14.f, Nh * 0.6f), Y = Cy + FMath::Max(10.f, Nh * 0.4f);
	X = FMath::Min(X, Canvas->ClipX - W - 8.f);   // (kept on the screen)
	Tile(Canvas, X, Y, W, H, FLinearColor(0.02f, 0.02f, 0.02f, 0.72f));
	Tile(Canvas, X, Y, FMath::Max(2.f, Pad * 0.45f), H, FLinearColor(0.55f, 0.78f, 1.f, 0.9f));
	auto Text = [Canvas, Font](const FString& S, float Tx, float Ty, float Sc, const FLinearColor& C) {
		FCanvasTextItem Shadow(FVector2D(Tx + 1.5f, Ty + 1.5f), FText::FromString(S), Font, FLinearColor(0.f, 0.f, 0.f, 0.9f));
		Shadow.Scale = FVector2D(Sc, Sc);
		Canvas->DrawItem(Shadow);
		FCanvasTextItem T(FVector2D(Tx, Ty), FText::FromString(S), Font, C);
		T.Scale = FVector2D(Sc, Sc);
		Canvas->DrawItem(T);
	};
	Text(N, X + Pad, Y + Pad, Big, FLinearColor::White);
	if (!A.IsEmpty()) Text(A, X + Pad, Y + Pad + Nh + Pad * 0.3f, Small, FLinearColor(0.78f, 0.86f, 0.95f));
}

FString FDIPrompts::Key(EDIKey A) { return FString::Printf(TEXT("{%s}"), FDIKeys::Action(A).Id); }

FString FDIPrompts::Resolve(const FString& Line) { return FromUtf8(DeadIronPrompts::Resolve(Utf8(Line), Context())); }

void FDIPrompts::SetDriving(bool bDriving) { GDriving = bDriving; }
// (Room kept clear at the bottom of the screen for this frame's draw: the driving panel, Dash/DIDashSubsystem.)
static float GReservedBottom = 0.f;
void FDIPrompts::ReserveBottom(float Px) { GReservedBottom = FMath::Max(GReservedBottom, Px); }
bool FDIPrompts::IsDriving() { return GDriving; }

const TArray<FString>& FDIPrompts::Gathered() { return Texts(); }
const TArray<FString>& FDIPrompts::LastDrawn() { return Drawn(); }

float FDIPrompts::ScaleFor(float ClipY)
{
	// Larger again for 0.4.1 (the owner, 0.4.0: "a bigger font"): 0.3 had 1.15 / 1.35, 0.4 1.32 / 1.55 / 1.9.
	return ClipY >= 2000.f ? 2.25f : ClipY >= 1400.f ? 1.8f : ClipY >= 1000.f ? 1.55f : 1.3f;
}

float FDIPrompts::DrawLine(UCanvas* Canvas, UFont* Font, const FString& InLine, float X, float Y, const FLinearColor& Colour, float Scale, bool bDraw)
{
	if (!Canvas || !Font) return 0.f;
	const std::vector<DeadIronPrompts::FPiece> Pieces = DeadIronPrompts::Parse(Utf8(InLine), Context());
	float Tw = 0.f, Th = 0.f;
	Canvas->StrLen(Font, TEXT("Ag"), Tw, Th);
	const float H = Th * Scale;   // the line's height, and each cap's
	const float CapGap = FMath::Max(2.f, H * 0.12f);
	float At = X;
	for (const DeadIronPrompts::FPiece& P : Pieces)
	{
		if (P.bCap)
		{
			const float W = CapWidth(Canvas, Font, P.Cap, H, Scale);
			if (bDraw) DrawCap(Canvas, Font, P.Cap, At + CapGap, Y, W, H, Scale);
			At += W + CapGap * 2.f;
			continue;
		}
		const FString S = FromUtf8(P.Text);
		float W = 0.f, Lh = 0.f;
		Canvas->StrLen(Font, S, W, Lh);
		if (bDraw)
		{
			FCanvasTextItem Shadow(FVector2D(At + 1.5f, Y + 1.5f), FText::FromString(S), Font, FLinearColor(0.f, 0.f, 0.f, 0.9f));
			Shadow.Scale = FVector2D(Scale, Scale);
			Canvas->DrawItem(Shadow);
			FCanvasTextItem Text(FVector2D(At, Y), FText::FromString(S), Font, Colour);
			Text.Scale = FVector2D(Scale, Scale);
			Canvas->DrawItem(Text);
		}
		At += W * Scale;
	}
	return At - X;
}

void FDIPrompts::Draw(UCanvas* Canvas)
{
	TArray<FLine> All = MoveTemp(Pending());
	Pending().Reset();
	Texts().Reset();
	Drawn().Reset();
	// (Nothing drawn at the pointer this frame, as over a menu: what was looked at is forgotten too.)
	if (!Canvas) DrawHover(nullptr, 0.f, 0.f);
	// Only what fits the moment (Sim/Prompts/PromptPick): a tool in hand shows its own keys, not the hints
	// for where the player stands.
	std::vector<DeadIronPrompts::FPickLine> ToPick;
	for (const FLine& L : All) ToPick.push_back({Utf8(L.Text), L.Kind});
	TArray<FLine> Lines;
	for (size_t I : DeadIronPrompts::Pick(ToPick, {GDriving, GHolding}, size_t(Most))) Lines.Add(All[int32(I)]);
	if (Canvas)
		for (const FLine& L : Lines) Drawn().Add(Resolve(L.Text));
	// Hidden by Settings > Gameplay > Hints and prompts (what was said is still kept, for the checks).
	if (!FDISettings::Get().bShowPrompts) return;
	UFont* Font = FDIStyle::Font(EDIFace::Label);   // (the period type, UI/Front/DIStyle)
	if (!Canvas || !Font || Lines.Num() == 0)
	{
		GReservedBottom = 0.f;
		return;
	}
	const float Scale = ScaleFor(Canvas->ClipY);
	float Tw = 0.f, Th = 0.f;
	Canvas->StrLen(Font, TEXT("Ag"), Tw, Th);
	const float Lh = Th * Scale, Gap = FMath::Max(5.f, Lh * 0.22f);
	float W = 0.f;
	TArray<float> Widths;
	for (const FLine& L : Lines)
	{
		Widths.Add(DrawLine(Canvas, Font, L.Text, 0.f, 0.f, FLinearColor::White, Scale, false));
		W = FMath::Max(W, Widths.Last());
	}
	const float H = Lines.Num() * Lh + (Lines.Num() - 1) * Gap;
	// The box: always at the bottom, centred over the tools (clear of the hot bar and the pack's line
	// over it), nearly opaque so the words read against snow or a bright sky, and outlined in amber so it
	// stands out (the owner, 0.4.0: "in a highlight box so that they stand out").
	const float Pad = FMath::Max(12.f, Lh * 0.45f);
	const float Edge = FMath::Max(2.f, FMath::RoundToFloat(Lh * 0.08f));
	// (Driving, the centred panel keeps its room: Dash/DIDashSubsystem.)
	const float Bottom = Canvas->ClipY - FMath::Max(HotBarTop, GReservedBottom) - 26.f;
	GReservedBottom = 0.f;
	const float Top = Bottom - H - Pad * 2.f;
	const float BoxW = W + Pad * 4.f, BoxH = H + Pad * 2.f;
	const float Left = (Canvas->ClipX - BoxW) * 0.5f;
	const FLinearColor Amber(1.f, 0.72f, 0.2f, 0.95f);
	Tile(Canvas, Left, Top, BoxW, BoxH, FLinearColor(0.02f, 0.02f, 0.02f, 0.85f));
	Tile(Canvas, Left, Top, BoxW, Edge, Amber);
	Tile(Canvas, Left, Top + BoxH - Edge, BoxW, Edge, Amber);
	Tile(Canvas, Left, Top, Edge, BoxH, Amber);
	Tile(Canvas, Left + BoxW - Edge, Top, Edge, BoxH, Amber);
	float Y = Top + Pad;
	for (int32 i = 0; i < Lines.Num(); i++)
	{
		DrawLine(Canvas, Font, Lines[i].Text, (Canvas->ClipX - Widths[i]) * 0.5f, Y, FLinearColor(Lines[i].Colour), Scale);
		Y += Lh + Gap;
	}
}
