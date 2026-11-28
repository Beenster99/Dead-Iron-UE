#include "Game/DIPlayerState.h"

#include "Net/UnrealNetwork.h"

void ADIPlayerState::SetColourIndex(int32 Index)
{
	ColourIndex = Index;
	ForceNetUpdate();
}

FLinearColor ADIPlayerState::PaletteColour(int32 Index)
{
	// Work-wear colours that read apart in mud and shade: hi-vis orange, olive, royal blue, yellow,
	// red, teal, white, purple.
	static const FLinearColor Palette[] = {
		FLinearColor(0.95f, 0.38f, 0.05f), FLinearColor(0.30f, 0.38f, 0.12f), FLinearColor(0.08f, 0.20f, 0.75f),
		FLinearColor(0.95f, 0.80f, 0.05f), FLinearColor(0.70f, 0.06f, 0.05f), FLinearColor(0.05f, 0.55f, 0.50f),
		FLinearColor(0.85f, 0.85f, 0.82f), FLinearColor(0.40f, 0.12f, 0.60f) };
	const int32 N = UE_ARRAY_COUNT(Palette);
	return Palette[((Index % N) + N) % N];
}

FLinearColor ADIPlayerState::GetColour() const
{
	return PaletteColour(ColourIndex);
}

void ADIPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIPlayerState, ColourIndex);
}

void ADIPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);
	// Seamless travel to another map: keep the colour.
	if (ADIPlayerState* Next = Cast<ADIPlayerState>(PlayerState)) Next->ColourIndex = ColourIndex;
}
