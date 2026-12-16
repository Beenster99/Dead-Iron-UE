// Her filler caps as they are drawn on her (Dead Iron's liveParts.ts caps and necks): the tank's filler
// cap, the radiator's cap and the oil filler's, each sat on its neck when it's on; off, the open neck
// (a dark hole, and the water in the radiator's when it's up near the top). Put back on, a cap screws
// down onto its neck. Taken off, the cap is a thing of its own (Fix/ADIFillerCap) that unscrews and
// comes up into the hand. Added to every truck by UDIFixComponent; draws on every machine but a
// dedicated server.
//
// Host: spawns a cap when it comes off (HostSpawnCap) and keeps it: a cap that's off with no cap of
// hers anywhere (lost, or she was loaded with it off) is laid on the ground by her filler, and a loose
// cap of a filler that has been capped some other way is taken away. Docs/Fix.md "Caps, cans and pouring".
//
// Her oil dipstick too (Sim/Fix/Dipstick, the person 1 Dec 2026): its handle sat on the tube; drawn out it
// lifts straight up out of the tube and stays upright over it, its flat side to this machine's player, the
// sump's oil on its tip against the LOW and FULL marks: a wet film, see-through when fresh, black when old.
// Put back, it goes straight down again (0.9.0).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fix/DIFixTypes.h"
#include "DIFillerLook.generated.h"

class ADIFillerCap;
class APawn;
class UDIFixComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;
class USceneComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIFillerLook : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIFillerLook();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// The fillers with a cap that comes off into the hand.
	static bool IsScrewCap(EDIServicePoint P)
	{
		return P == EDIServicePoint::FuelCap || P == EDIServicePoint::RadCap || P == EDIServicePoint::OilCap;
	}

	// Host: a cap of hers off at its filler, unscrewing there (bAnimate) or laid on the ground by her.
	ADIFillerCap* HostSpawnCap(EDIServicePoint P, bool bAnimate);
	// Host: the cap of that filler, if it's off her (in someone's hands or lying somewhere).
	ADIFillerCap* LooseCap(EDIServicePoint P) const;
	// Host: a cap back on her: it's taken away.
	void HostCapped(EDIServicePoint P);

	// Where a cap sits on its filler (its underside's middle, world, cm) and her up there.
	bool SeatOf(EDIServicePoint P, FVector& At, FVector& Up) const;
	// Her open neck with its cap off: a metal rim round a black bore NeckHeight cm deep (cm). It stands on her
	// own model where Data/Fix/filler_necks.json says (Tools/fix/measure_filler_necks.py): its floor clear of her
	// filler's own top inside the bore (the Scout's radiator has a capped neck of its own there, which showed
	// through as a flat plate in 0.9.0), square to a sloping top (the Wayfarer's oil filler, on her rocker cover).
	// Its outside runs NeckSkirt cm down from the floor so it never floats over a lower surface (the Ranger's
	// radiator cap stands on her grille, 2.5 cm under the point).
	static constexpr float NeckHeight = 2.4f, NeckSkirt = 5.f;
	static float NeckInner(float CapRadius) { return CapRadius * 0.62f; }
	static float NeckOuter(float CapRadius) { return CapRadius * 0.76f; }
	// Where its floor's middle is drawn (world, cm), and the way it stands (her up, or square to a sloping top).
	bool NeckFloorAt(EDIServicePoint P, FVector& At, FVector& Up) const;
	bool NeckShown(EDIServicePoint P) const;
	// Whether a cap is drawn sat on her now, and whether it is screwing down (for the tests).
	bool CapShown(EDIServicePoint P) const;
	bool ScrewingOn(EDIServicePoint P) const;
	// What is drawn on her now and rides with her (for the tests): the caps sat on, the open necks' pieces, the
	// dipstick's root.
	void ShownOnHer(TArray<const USceneComponent*>& Out) const;
	// The dipstick as drawn here (for the tests): how far out (0 home .. 1 held up to read), the wet length
	// drawn on it (cm from its foot), and whether its blade is showing.
	float DipstickOut() const { return DipOut; }
	float DipstickWetCm() const { return DipWet; }
	bool DipstickBladeShown() const;
	bool DipstickOilShown() const;
	// Whether it stands straight up over its tube (never diagonal), and how high its handle's foot is over the
	// tube's mouth (cm).
	bool DipstickUpright(float& OverTube) const;

private:
	struct FFiller
	{
		EDIServicePoint Point = EDIServicePoint::None;
		UProceduralMeshComponent* Cap = nullptr;
		UMeshComponent* Hole = nullptr;   // the neck's bore: the void (unlit black)
		UMeshComponent* Floor = nullptr;  // its floor: the void too
		UMeshComponent* Rim = nullptr;    // the neck's metal rim round it
		UStaticMeshComponent* Surface = nullptr;
		bool bWasOpen = false, bSeen = false;
		double OnAt = -100.0; // when it was last seen go back on (this machine's clock)
	};
	FFiller Fillers[3];
	// The dipstick: a root moved as a whole, its pieces under it (the blade, its marks, its collar and ring,
	// the oil on it), built along the root's +z with the ring's foot at the root.
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> DipRoot;
	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> DipBlade;
	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> DipMarks;
	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> DipHandle;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> DipFilm;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DipOilLook;
	float DipOut = 0.f, DipWet = 0.f, DipFilmCm = -1.f;
	void BuildDipstick();
	void DrawDipstick(const FDIFixView& V, float Dt);
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> Made;
	bool bBuilt = false;
	// Host.
	TWeakObjectPtr<ADIFillerCap> Loose[3];
	float HostCheck = 0.f;

	UDIFixComponent* Fix() const;
	static int32 IndexOf(EDIServicePoint P);
	void Build();
	void Draw(FFiller& Fl, const FDIFixView& V);
	void HostKeep();
	bool PartGone(EDIServicePoint P) const;
};
