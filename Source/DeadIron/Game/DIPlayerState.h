// What everyone in the game knows about each player: their name (APlayerState's own) and colour.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "DIPlayerState.generated.h"

UCLASS()
class ADIPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	// Server: this player's place in the palette.
	void SetColourIndex(int32 Index);
	FLinearColor GetColour() const;
	int32 GetColourIndex() const { return ColourIndex; }
	static FLinearColor PaletteColour(int32 Index);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void CopyProperties(APlayerState* PlayerState) override;

private:
	UPROPERTY(Replicated)
	int32 ColourIndex = 0;
};
