// A hand tool's display drawn IN its screen (the multimeter, the torque wrench): one flat quad laid on the
// glass at the tool's "Lcd" socket, carrying a picture of the panel painted by Sim/Lcd (seven-segment
// figures with their faint unlit ghosts, dot-matrix words), and the wrench's LEDs as small glowing quads at
// their sockets. The person, 0.13.0 playtest: "the display on the multimeter and the torque wrench look like
// 3D letters overlaid on the display area - they should be rendered in the screen rather than on it and be
// careful not to create lots of new triangles". Before, each was Unreal's TextRender letters standing over
// the glass. Now: two triangles a side for the screen, two for each LED, and a small texture repainted only
// when the reading changes.
//
// Drawn with the cab dials' material (/Game/Dash/M_DIDialFace, Tools/dash/ue_build_dash.py): the picture as
// base colour, a little glow for a backlight. The owner's machine only (the tool in their own hands).
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Sim/Lcd/Lcd.h"
#include "DILcdScreen.generated.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UStaticMeshComponent;
class UTexture2D;

UCLASS(ClassGroup = (DeadIron))
class UDILcdScreen : public USceneComponent
{
	GENERATED_BODY()

public:
	// A screen SizeCm (across, up the figures) on On's Socket, its picture Px pixels, lit by Backlight (0 a
	// plain reflective panel). Null if the material can't be found (said once in the log).
	static UDILcdScreen* Make(UStaticMeshComponent* On, FName Socket, const FVector2D& SizeCm, const FIntPoint& Px, float Backlight,
		const DeadIronLcd::Look& Colours = DeadIronLcd::Look());
	// The lines on it now: painted again only when they change.
	void Show(const std::vector<DeadIronLcd::Line>& Lines);
	// An LED: a lamp SizeCm at At on On's Socket (its frame as the screen's), glowing Colour when lit.
	int32 AddLed(FName Socket, const FVector& At, const FVector2D& SizeCm, const FLinearColor& Colour);
	void SetLed(int32 Index, bool bLit);
	// Everything it made, gone (the tool put away).
	void Remove();

	// The tests: how many triangles it draws, and the last picture's text.
	int32 Triangles() const;
	FString ShownText() const { return Shown; }

private:
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Tool;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Glass;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Leds;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> Picture;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Look;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LedLook;
	FIntPoint Size = FIntPoint(0, 0);
	DeadIronLcd::Look Colours;
	FString Shown;
	bool bPainted = false;
	static UProceduralMeshComponent* Quad(UStaticMeshComponent* On, FName Socket, const FVector& At, const FVector2D& SizeCm, const FLinearColor& Vertex, UMaterialInstanceDynamic* M);
};
