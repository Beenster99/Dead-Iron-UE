// The welder (Docs/Weld.md; the person, 2026-11-30: "I want the welder as a stand alone unit like we have it,
// it can be plugged into the mains at the yard and also into the bigger generator in the field (it shorts out
// the small generator)").
//
// The machine is the shed's welding cart (the "welder" upgrade's prop, Prop:portable_welding_cart), carried as
// any shed equipment (Gear/, so it rides a truck out to the field). This actor goes with it: the host spawns one
// for each cart (Weld/UDIWeldSubsystem) and it follows the cart on every machine (the cart's place is the
// gear's, the same everywhere). It adds what makes it work:
//
//   - its 3-pin plug and lead, as the work lights' (Lights/DIWorkPower: a wall socket in the shed, or a
//     generator's outlet; out of reach, the plug pulls out). Plugged in it draws IdleW; while its arc is struck
//     ArcW (Data/Weld/weld.json), which trips the small generator (2 kW) but not the field generator or the mains;
//   - its torch on its own lead (TorchLeadCm): hung on the cart, or in someone's hand. Walked further than its
//     lead, it is pulled from the hand and hangs back on the cart. The torch is a modelled MIG torch (Look/
//     DIFittings, Tools/fittings migTorch: copper nozzle, swan neck, ribbed handle and trigger), its lead on its
//     "Lead" socket.
//
// The host owns it; whether it has power, its plug, who holds the torch and whether the arc is struck replicate.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIWelder.generated.h"

class APawn;
class UDIRopeComponent;
class UDIWeldFx;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS(NotPlaceable)
class ADIWelder : public AActor
{
	GENERATED_BODY()

public:
	ADIWelder();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Host: a welder for this cart.
	static ADIWelder* SpawnFor(AActor* Cart);
	AActor* CartOf() const { return Cart; }
	// The cart is shown (the upgrade owned) and not in someone's arms: it can be plugged in and used.
	bool IsInUse() const;
	FString Label() const { return TEXT("welder"); }

	// ---- power (Lights/DIWorkPower) ----
	bool HasPower() const { return bPowered; }
	AActor* FedBy() const { return Feed; }
	uint8 PlugAt() const { return PlugState; }   // DeadIronLights::EPlugAt
	APawn* PlugHolder() const { return PlugHand; }
	int32 PlugSocket() const { return PlugWall; }
	AActor* PlugGenerator() const { return PlugGen; }
	int32 PlugOutlet() const { return PlugHole; }
	void PlugPlace(FVector& At, FRotator& Rot) const;
	FVector LeadOut() const;
	// What it draws now (W): idle, or with its arc struck.
	double DrawW() const;
	bool IsArcing() const { return bArc; }
	void HostFeed(AActor* Gen, bool bNewPowered);
	void HostTakePlug(APawn* Who);
	void HostPlugWall(int32 Socket, int32 Outlet);
	void HostPlugGenerator(AActor* Gen, int32 Outlet);
	void HostCoil();

	// ---- the torch ----
	APawn* TorchHolder() const { return TorchHand; }
	// Where the torch's tip is now (in a hand, or hung on the cart), and where it hangs.
	FVector TorchTip() const;
	FVector TorchHook() const;
	// Host: taken in Who's hand, or hung back on the cart.
	void HostTakeTorch(APawn* Who);
	void HostHangTorch();
	// Host: the arc struck at At for a moment (each run of weld laid keeps it struck).
	void HostArc(const FVector& At);
	FVector ArcAt() const { return ArcPoint; }

	UStaticMeshComponent* PlugMesh() const { return Plug; }
	UStaticMeshComponent* TorchMesh() const { return Torch; }
	UDIRopeComponent* LeadCable() const { return Lead; }
	UDIRopeComponent* TorchCable() const { return TorchLead; }
	UDIWeldFx* Sparks() const { return WeldFx; }

	// What the kit is told has the hands busy: its plug, or its torch.
	static const FName PlugBusyName;
	static const FName TorchBusyName;
	// How long the arc stays struck after a run is laid (s): the hands send a run every 0.2 s while held.
	static constexpr float ArcHold = 0.4f;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Plug;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIRopeComponent> Lead;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Torch;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIRopeComponent> TorchLead;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Glare;
	// Its sparks, spatter, fume and pool glow (Weld/DIWeldFx: the authored Niagara system NS_DIWeld).
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDIWeldFx> WeldFx;

	UPROPERTY(ReplicatedUsing = OnRep_Cart)
	TObjectPtr<AActor> Cart;
	UPROPERTY(Replicated)
	bool bPowered = false;
	UPROPERTY(Replicated)
	TObjectPtr<AActor> Feed;
	UPROPERTY(Replicated)
	uint8 PlugState = 0;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> PlugHand;
	UPROPERTY(Replicated)
	int32 PlugWall = -1;
	UPROPERTY(Replicated)
	TObjectPtr<AActor> PlugGen;
	UPROPERTY(Replicated)
	int32 PlugHole = 0;
	UPROPERTY(Replicated)
	TObjectPtr<APawn> TorchHand;
	UPROPERTY(Replicated)
	bool bArc = false;
	UPROPERTY(Replicated)
	FVector_NetQuantize ArcPoint;
	// (Host) how much longer the arc stays struck.
	float ArcFor = 0.f;

	UFUNCTION()
	void OnRep_Cart();
	// Kept with the cart: its place, and shown while it is (every machine, every frame).
	void Follow();
	// The plug and torch placed, their leads drawn (every machine, every frame).
	void ApplyLeads();
	// The cart's bounds in the world (its middle and half size), and the corner its leads come from.
	FBox CartBox() const;
};
