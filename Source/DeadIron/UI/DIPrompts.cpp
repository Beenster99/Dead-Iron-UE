#include "UI/DIPrompts.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"

namespace DIPromptsDetail
{
struct FLine
{
	FString Text;
	FColor Colour;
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
} // namespace DIPromptsDetail

using namespace DIPromptsDetail;

void FDIPrompts::Add(const FString& Lines, const FColor& Colour)
{
	TArray<FString> Split;
	Lines.ParseIntoArray(Split, TEXT("\n"), true);
	for (const FString& S : Split)
	{
		const FString T = S.TrimStartAndEnd();
		if (T.IsEmpty() || Texts().Contains(T)) continue;
		Texts().Add(T);
		Pending().Add(FLine{T, Colour});
	}
}

const TArray<FString>& FDIPrompts::Gathered() { return Texts(); }
const TArray<FString>& FDIPrompts::LastDrawn() { return Drawn(); }

void FDIPrompts::Draw(UCanvas* Canvas)
{
	TArray<FLine> Lines = MoveTemp(Pending());
	Pending().Reset();
	Texts().Reset();
	Drawn().Reset();
	if (Canvas)
		for (const FLine& L : Lines) Drawn().Add(L.Text);
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	if (!Canvas || !Font || Lines.Num() == 0) return;
	if (Lines.Num() > Most) Lines.RemoveAt(0, Lines.Num() - Most);
	const float Scale = Canvas->ClipY >= 1400.f ? 1.35f : 1.15f;
	float W = 0.f, H = 0.f;
	TArray<FVector2D> Sizes;
	for (const FLine& L : Lines)
	{
		float Lw = 0.f, Lh = 0.f;
		Canvas->StrLen(Font, L.Text, Lw, Lh);
		Sizes.Add(FVector2D(Lw * Scale, Lh * Scale));
		W = FMath::Max(W, Lw * Scale);
		H += Lh * Scale + 4.f;
	}
	// The band: centred, its bottom a little above the hot bar's top.
	const float Pad = 10.f;
	const float Bottom = Canvas->ClipY - HotBarTop - 10.f;
	const float Top = Bottom - H - Pad * 2.f;
	FCanvasTileItem Back(FVector2D((Canvas->ClipX - W) * 0.5f - Pad * 2.f, Top), FVector2D(W + Pad * 4.f, H + Pad * 2.f), FLinearColor(0.f, 0.f, 0.f, 0.62f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	float Y = Top + Pad;
	for (int32 i = 0; i < Lines.Num(); i++)
	{
		const float X = (Canvas->ClipX - Sizes[i].X) * 0.5f;
		FCanvasTextItem Shadow(FVector2D(X + 1.5f, Y + 1.5f), FText::FromString(Lines[i].Text), Font, FLinearColor(0.f, 0.f, 0.f, 0.9f));
		Shadow.Scale = FVector2D(Scale, Scale);
		Canvas->DrawItem(Shadow);
		FCanvasTextItem Text(FVector2D(X, Y), FText::FromString(Lines[i].Text), Font, FLinearColor(Lines[i].Colour));
		Text.Scale = FVector2D(Scale, Scale);
		Canvas->DrawItem(Text);
		Y += Sizes[i].Y + 4.f;
	}
}
