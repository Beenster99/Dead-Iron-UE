// The ground view check (Docs/Map.md "The ground view check"), hands off, in the packaged game:
//   <map> -DIGroundViewTest      (Tools/ground_view_test.ps1 runs it on the Estate and on the Baked level)
// Once the map has loaded and streamed in round the players, it stands a camera 18 m over the player and
// looks round in eight directions, a little down, taking each view's scene depth and base colour (the
// ground's own colour before light) with a scene capture, and judges them against the sim's own ground
// (Sim/Map/GroundView): no pixel may see through the ground (holes: the sky or ground far behind where the
// ground should be), and the ground's pixels must be a real ground's colours (6% to 30% bright, not orange,
// few near black; the weather's wetness allowed for). Logs
//   DI TEST PASS groundview:<heading>   or   DI TEST FAILED groundview:<heading>: <why>
// and at the end DI TEST PASS groundview (or FAILED), then quits. Each view's base colour, holes in magenta,
// goes to Saved/GroundView/<map>_<heading>.png. Spawned by ADIEstate at BeginPlay when asked.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIGroundViewTest.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

UCLASS(NotPlaceable, Transient)
class ADIGroundViewTest : public AActor
{
	GENERATED_BODY()

public:
	ADIGroundViewTest();
	virtual void Tick(float DeltaSeconds) override;
	static bool IsAsked();

private:
	bool Look(int32 View);
	void Quit();
	double WetScale() const;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Lens;
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> DepthTarget;
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> ColourTarget;
	double Age = 0, ReadyAt = -1;
	int32 View = 0;
	int32 Failed = 0;
	FVector Eye = FVector::ZeroVector;
	FString MapName;
};
