// A player's hands at the welder and with a steel plate (Docs/Weld.md): added to every ADICharacter by
// UDIWeldSubsystem. The owner's machine finds what they look at and says on the prompt line what they can do;
// the host checks they're near and does it.
//
//   A steel plate in hand (bought in the parts book: a 30 x 30 cm sheet), looking at a rust hole in a panel
//                               the plate shows cut to that hole, where it will go; left mouse sticks it over the
//                               hole (on her or a panel lifted off). Anywhere else left mouse puts it down as usual.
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
	// A plate in the world: its middle, turned with its U along X and its face (N) along Z, and its size (cm).
	static FTransform PlateWorld(FName Kind, const UStaticMeshComponent* C, const DeadIronWeld::PartPlate& P, FVector& OutSizeCm);
	// The panel on the line from Eye along Dir (within MaxDist), or an invalid one.
	FDIWeldPanel PanelAt(const FVector& Eye, const FVector& Dir, float MaxDist) const;
	// The plate a panel looked at would be cut to (false, and why, if none).
	static bool PlateFor(const FDIWeldPanel& P, DeadIronWeld::PartPlate& Out, FString& Why);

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
	// The plate in hand stuck over the hole the look (from Eye along Dir) meets on a panel.
	UFUNCTION(Server, Reliable)
	void ServerStick(UDITeardownComponent* T, FName Part, ADILoosePart* L, FVector Eye, FVector Dir);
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
	void ShowGhost(const FTransform& At, const FVector& SizeCm);
	void HideGhost();
	bool HostNearTo(const FVector& At) const;
	// Host: a panel's finish to change (a truck's own, or a copy of a loose part's), and sending it back.
	DeadIronWorkshop::PartFinish* HostFinish(UDITeardownComponent* T, FName& Part, ADILoosePart* L, DeadIronWorkshop::PartFinish& LooseCopy) const;
	void HostPublish(UDITeardownComponent* T, FName Part, ADILoosePart* L, const DeadIronWorkshop::PartFinish& F) const;

	// (The owner's machine) the plate cut to the hole, shown where it will go; how long left mouse has been held on a run.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Ghost;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GhostLook;
	double HeldFor = 0.0;
	double LastSent = 0.0;
	bool bBound = false;
	// (Host) each run's welding so far, by panel, plate and run.
	TMap<FString, float> RunHeld;
};
