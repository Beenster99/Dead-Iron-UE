// A lorry's ramps (Docs/Haul.md): added by UDIHaulSubsystem to every truck whose kind has a deck. The host
// sets how far down they are and what the deck last said; every machine draws them (two slatted steel ramps,
// Dead Iron's: two rails and a steel slat every 20 cm, from her tail to the ground, standing up behind it
// when raised; a tilt bed's plate along its slope), from her kind's deck numbers (hinge, crest, headboard)
// and her own ramps' length (hydraulic ramps are longer), and her ramps' control box on her right side: a
// yellow box with a green UP button and a red DOWN button. Every piece is a modelled fitting
// (Look/DIFittings, Tools/fittings/blender_fittings.py): rails stretched to the ramp with a hinge clevis and a
// tapered toe on each, a toe plate, tread slats, the tilt bed in half-metre tread plate sections, the control
// station.
//
// (Dead Iron baked a stowed pair into the Carrier's model as well, which never moved: 0.8.0, the person,
// "there are two sets of ramps on the lomond and the wrong ones come down. The slatted ones should move."
// Tools/vehicles/baked_parts.py takes them out; these are drawn in their place.)
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DITruckRamps.generated.h"

class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDITruckRamps : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITruckRamps();
	static UDITruckRamps* Of(const AActor* Truck);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

	// Host (UDIHaulSubsystem): how they are now.
	void HostSet(float InOpen, bool bInWant, float InLength, bool bInTilt, bool bInPowered, bool bInLoaded);
	void HostSay(const FString& Line);
	// The truck carried on her deck now (null: none) and which of its wheels are strapped to her lashing rings
	// (bit per wheel, its index in its spec).
	void HostCarry(class ADITruck* InCarried, int32 InStraps);

	// Every machine.
	float Open() const { return OpenNow; }
	bool Wanted() const { return bWant; }
	bool Powered() const { return bPowered; }
	bool Tilt() const { return bTilt; }
	bool Loaded() const { return bLoaded; }
	// A tilt bed on a pivot that tips whole, with loading skids (deck "tiltPivot": the car transporter).
	bool TipsBed() const;
	// Her deck has lashing rings to strap a carried truck's wheels to (deck "lashRings").
	bool HasLashRings() const;
	class ADITruck* Carried() const { return CarriedTruck; }
	bool WheelStrapped(int32 Wheel) const { return Wheel >= 0 && Wheel < 32 && (StrapMask & (1 << Wheel)) != 0; }
	// Her ramps' component on whichever lorry carries Truck now (every machine, from what the host sent), or null.
	static UDITruckRamps* Carrying(const UObject* Ctx, const class ADITruck* Truck);
	// Where her ramps are worked from: her control box on her right side, near her tail (deck "control").
	FVector ControlAt() const;
	// Its UP (false) or DOWN (true) button's face.
	FVector ButtonAt(bool bDown) const;
	// Where the ramps' foot is on the ground behind her when they are down (Unreal's, cm).
	FVector FootAt() const;
	// What the deck last said ("Too heavy for her deck ..."), and a count that goes up each time.
	const FString& Line() const { return Said; }
	int32 LineCount() const { return SaidCount; }
	// Her ramp and bed boxes as they stand (welded, collision, world centre, half size), for a test's log.
	FString DescribeDecks() const;

private:
	UPROPERTY(Replicated)
	float OpenNow = 0.f;
	UPROPERTY(Replicated)
	bool bWant = false;
	UPROPERTY(Replicated)
	float Length = 0.f; // 0: her kind's
	UPROPERTY(Replicated)
	bool bTilt = false;
	UPROPERTY(Replicated)
	bool bPowered = false;
	UPROPERTY(Replicated)
	bool bLoaded = false;
	UPROPERTY(Replicated)
	FString Said;
	UPROPERTY(Replicated)
	int32 SaidCount = 0;
	UPROPERTY(Replicated)
	TObjectPtr<class ADITruck> CarriedTruck;
	UPROPERTY(Replicated)
	int32 StrapMask = 0;
	// A ratchet strap drawn over each strapped wheel (Cargo/DIStrapLook), by wheel.
	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<class UDIStrapLook>> WheelStraps;
	void DrawWheelStraps();

	// Each ramp's two rails (left ramp's first) with their hinges and toes, its toe plate, its slats (as many as
	// her ramps' length takes), the tilt bed's sections (as many as its length takes), her control box.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Rails;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Hinges;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Toes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ToePlates;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Slats;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BedPieces;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Box;
	// Each ramp's deck to drive up (left ramp's first): a box under its rails and slats, solid to trucks and loose
	// things, welded into her Chaos body while her ramps lie down (0.13.0, the person: "I tried to drive the scout
	// up the ramps of the carrier and it drove through them"). Raised or moving, it is nothing.
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UBoxComponent>> Decks;
	// (Then her own rails behind them: the sloping tail and the flat, solid always.)
	void SetDecks(const TArray<FTransform>& At, const TArray<FVector>& Half, const TArray<bool>& SolidOf);
	UStaticMeshComponent* NewPiece(const TCHAR* Name, const TCHAR* Mesh);
	void DrawBox();
	// What they were last drawn at (redrawn only when it changes).
	float DrawnOpen = -1.f, DrawnLength = -1.f;
	bool bDrawnTilt = false;
	void Draw();
};
