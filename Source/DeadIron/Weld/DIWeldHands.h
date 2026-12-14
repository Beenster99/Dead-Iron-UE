// A player's hands at the welder and with a steel plate (Docs/Weld.md): added to every ADICharacter by
// UDIWeldSubsystem. The owner's machine finds what they look at and says on the prompt line what they can do;
// the host checks they're near and does it.
//
//   A steel plate in hand (bought in the parts book: a 30 x 30 cm sheet), looking at a blasted panel with holes
//                               the plate shows where you look, laid flush over the panel's own shape (Sim/Weld/
//                               Drape.h), first cut to the hole nearest; then freeform (the person, 14 Dec 2026):
//                               Wheel bigger / smaller, right mouse + Wheel turn it, Shift + Wheel longer and
//                               narrower. Left mouse sticks it there (it must lie over a hole). Anywhere else left
//                               mouse puts it down as usual.
//   Left mouse on the welder's plug    take it in hand; then left mouse on a wall socket or a generator plugs it
//                               in (as a work light's: Lights/), anywhere else (or G) lets it go by the cart
//   Left mouse on the welder's torch   take it in hand (on its 4 m lead)
//   The torch in hand: hold left mouse with the look on a stuck plate's edge
//                               weld that run of it; walk it along every edge. Welded all round, the plate closes
//                               the hole it was cut for; when none is left, the panel is sound
//   G or 1 with the torch       hang it back on the welder
//
// The kit's ClaimAim decides between things looked at (claim "weld").
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sim/Weld/PartPlate.h"
#include "DIWeldHands.generated.h"

class ADIKitItem;
class ADILoosePart;
class ADIWelder;
class APlayerController;
class UDITeardownComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
struct FDIPartFinish;

namespace DeadIronWorkshop
{
struct PartFinish;
}

// A panel looked at (on a truck, or lifted off): what it is, and where the look meets it.
struct FDIWeldPanel
{
	TWeakObjectPtr<UDITeardownComponent> Truck;
	TWeakObjectPtr<ADILoosePart> Loose;
	FName Kind, Part;
	FVector Hit = FVector::ZeroVector;   // world
	FVector Dir = FVector::ForwardVector;
	FVector Normal = FVector::UpVector;   // world: the panel's face there, toward the eye
	float Dist = 0.f;
	UStaticMeshComponent* Mesh() const;
	const FDIPartFinish* Finish() const;
	bool IsValid() const;
};

UCLASS(ClassGroup = (DeadIron))
class UDIWeldHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIWeldHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	static constexpr float Reach = 220.f;
	static constexpr float HostNear = 450.f;
	static constexpr float PlugGrab = 22.f;
	static constexpr float TorchGrab = 26.f;
	// How often held left mouse sends the run being welded to the host (s).
	static constexpr double SendEvery = 0.2;
	static const FName Claim;

	// Host: why the last plate wouldn't stick (empty: the last one stuck). The hands-off check reads it.
	FString LastRefusal;

	// The welder whose torch, or plug, this player holds (null: none).
	ADIWelder* TorchInHand() const;
	ADIWelder* PlugInHand() const;

	// ---- frames (every machine) ----
	// A world point and a look's direction in a part's own frame (glTF axes, m), drawn by C.
	static DeadIronSim::V3 ToPart(FName Kind, const UStaticMeshComponent* C, const FVector& World);
	static DeadIronSim::V3 DirToPart(FName Kind, const UStaticMeshComponent* C, const FVector& World);
	// The panel on the line from Eye along Dir (within MaxDist), or an invalid one.
	FDIWeldPanel PanelAt(const FVector& Eye, const FVector& Dir, float MaxDist) const;
	// The plate a panel looked at would be cut to (false, and why, if none).
	static bool PlateFor(const FDIWeldPanel& P, DeadIronWeld::PartPlate& Out, FString& Why);
	// The plate in hand placed where the look meets a panel: turned Turn, HalfU by HalfV (m); HalfU 0: cut to the hole
	// nearest (PlateFor) and laid there. Laid flush on the panel (UDIWeldSubsystem::PlaceOn). False and why if not.
	static bool PlateAt(const FDIWeldPanel& P, float Turn, float HalfU, float HalfV, DeadIronWeld::PartPlate& Out, FString& Why);
	// A world point on a plate's draped edge: run Seg's middle (where the arc strikes it).
	static FVector RunWorld(FName Kind, FName Part, const UStaticMeshComponent* C, const DeadIronWeld::PartPlate& P, int32 Seg);

	// ---- what the keys do, sent to the host (the tests call these as the keys would) ----
	UFUNCTION(Server, Reliable)
	void ServerTakePlug(ADIWelder* W);
	UFUNCTION(Server, Reliable)
	void ServerPlug(ADIWelder* W, int32 Socket, AActor* Gen);
	UFUNCTION(Server, Reliable)
	void ServerCoil(ADIWelder* W);
	UFUNCTION(Server, Reliable)
	void ServerTakeTorch(ADIWelder* W);
	UFUNCTION(Server, Reliable)
	void ServerHangTorch();
	// The plate in hand stuck where the look (from Eye along Dir) meets a panel, turned Turn, HalfU by HalfV (m); HalfU
	// 0: cut to the hole nearest, as the plate first shows.
	UFUNCTION(Server, Reliable)
	void ServerStick(UDITeardownComponent* T, FName Part, ADILoosePart* L, FVector Eye, FVector Dir, float Turn, float HalfU, float HalfV);
	// Run Seg of plate Plate on a panel welded for Held seconds more (the torch in hand, powered).
	UFUNCTION(Server, Reliable)
	void ServerWeld(UDITeardownComponent* T, FName Part, ADILoosePart* L, int32 Plate, int32 Seg, float Held);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

private:
	APlayerController* LocalPC() const;
	void Local(float Dt);
	void PlateInHand(ADIKitItem* Item, APlayerController* PC, bool bWorkJust);
	void Torching(ADIWelder* W, APlayerController* PC, bool bWorkJust, bool bWorkDown, bool bLetGoJust, float Dt);
	void HoldingPlug(ADIWelder* W, APlayerController* PC, bool bWorkJust, bool bLetGoJust);
	bool AtWelder(APlayerController* PC, bool bWorkJust);
	AActor* GeneratorLookedAt(const FVector& Eye, const FVector& Dir, float& Dist) const;
	void ShowGhost(const FDIWeldPanel& P, const DeadIronWeld::PartPlate& Plate);
	void HideGhost();
	bool HostNearTo(const FVector& At) const;
	// Host: a panel's finish to change (a truck's own, or a copy of a loose part's), and sending it back.
	DeadIronWorkshop::PartFinish* HostFinish(UDITeardownComponent* T, FName& Part, ADILoosePart* L, DeadIronWorkshop::PartFinish& LooseCopy) const;
	void HostPublish(UDITeardownComponent* T, FName Part, ADILoosePart* L, const DeadIronWorkshop::PartFinish& F) const;

	// (The owner's machine) the plate cut to the hole, shown where it will go; how long left mouse has been held on a run.
	UPROPERTY(Transient)
	TObjectPtr<class UProceduralMeshComponent> Ghost;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GhostLook;
	// The ghost's last plate (redrawn when it moves), and the panel it was on.
	DeadIronWeld::PartPlate GhostPlate;
	TWeakObjectPtr<const UStaticMeshComponent> GhostOn;
	// The plate in hand as the player has shaped it: its turn and size; bShaped once they have (until then it's cut
	// to the hole looked at). For the plate it was shaped for.
	float HandTurn = 0.f, HandHalfU = 0.f, HandHalfV = 0.f;
	bool bShaped = false;
	TWeakObjectPtr<ADIKitItem> ShapedFor;
	double HeldFor = 0.0;
	double LastSent = 0.0;
	bool bBound = false;
	// (Host) each run's welding so far, by panel, plate and run.
	TMap<FString, float> RunHeld;
};
