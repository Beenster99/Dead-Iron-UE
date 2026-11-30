// Dent and bend repair in the world (Docs/Repair.md; the rules are Sim/Repair's, plain C++). Every
// machine: finds the shed's bench presses (actors tagged DIBodyPress). The host: gives every truck its
// UDIRepairTruck (her track rod) and every character its UDIRepairHands; deals an old wreck's bent track
// rod; bends her rod from hard knocks low at her front (UDIConditionSubsystem passes them on); and
// straightens a bent part with a winch's pull: a hook on another truck's tow point pulls on her part
// nearest it, a hook on a post or tree (her own winch, her brakes on) on her part nearest her fairlead
// (her front bumper). It keeps what lies in each press.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Condition/Damage.h"
#include "Workshop/DIWorkshopTypes.h"
#include "DIRepairSubsystem.generated.h"

class ADILoosePart;
class ADITruck;
class UDITeardownComponent;
class UStaticMeshComponent;

UCLASS()
class UDIRepairSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIRepairSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// ---- every machine ----
	// The bench presses in the level (found once, and again if one goes).
	const TArray<TWeakObjectPtr<AActor>>& Presses();
	static bool IsPress(const AActor* A);
	// (A press made or taken away after the level began: a trailer's field press, Vehicle upgrades V5.)
	void PressesChanged() { bPressesFound = false; }
	// Where a part lies on a press's bed (its bottom's middle, its long way front to back).
	static FTransform BedOf(const AActor* Press);
	// What lies in a press (every machine: the loose part stowed on it), or null.
	ADILoosePart* InPress(const AActor* Press) const;

	// ---- host ----
	// A knock on her (UDIConditionSubsystem::PutKnock): her track rod, if it was low at her front.
	void HostKnock(ADITruck* T, const DeadIronCondition::Knock& K);
	// A loose part laid in a press (from the hands, or the test). False and why if it won't go.
	bool HostLayInPress(AActor* Press, ADILoosePart* L, FString& Why);
	// A pump of a press's handle: straightens what lies in it. Returns what was said ("" nothing done).
	FString HostPumpPress(AActor* Press, bool& bOutStraight, bool& bOutPumped);
	// Why a loose part won't go in a press ("" it will).
	static FString PressRefusal(const ADILoosePart* L);

	// For the hands-off test: seconds the winch has been straightening something this game.
	double WinchWorked = 0;

private:
	TArray<TWeakObjectPtr<AActor>> PressList;
	bool bPressesFound = false;
	TArray<TWeakObjectPtr<AActor>> Arrived;
	FDelegateHandle SpawnedHandle;
	void FitOut(AActor* A);
	void HostDealRods();
	void HostWinches(float Dt);
	float PublishWait = 0.f;
	float CreakWait = 0.f;
	TSet<TWeakObjectPtr<UDITeardownComponent>> Changed;
};

// What the subsystem, the hands and the test share.
namespace DIRepair
{
// The bit of a part to work: on a truck (T and Part) or loose (L).
struct FTarget
{
	TWeakObjectPtr<UDITeardownComponent> Truck;
	FName Part;
	TWeakObjectPtr<ADILoosePart> Loose;
	bool IsSet() const { return Loose.IsValid() || (Truck.IsValid() && !Part.IsNone()); }
	FName Kind() const;
	UStaticMeshComponent* Mesh() const;
	FString Label() const;
	// Its finish as every machine has it (null if none).
	const FDIPartFinish* Finish() const;
};
// A point on a part's mesh (world) in its own frame (glTF axes, m: Sim/Condition PartDent's), and back.
DeadIronSim::V3 PartPoint(FName Kind, const UStaticMeshComponent* C, const FVector& World);
FVector WorldOf(FName Kind, const UStaticMeshComponent* C, const DeadIronSim::V3& P);
FVector WorldDir(FName Kind, const UStaticMeshComponent* C, const DeadIronSim::V3& D);
// Her bent part (bendable, on her, bent) whose mesh is nearest At within Within cm; None if none.
FName NearestBent(const UDITeardownComponent* T, const FVector& At, double Within);
// Host: changes a part's finish (Fn returns whether it changed anything) and sends it to everyone.
bool HostEdit(const FTarget& Target, TFunctionRef<bool(DeadIronWorkshop::PartFinish&)> Fn);
// The special part name for her track rod (not a part of the register: UDIRepairTruck's).
inline FName TrackRod() { return FName(TEXT("trackRod")); }
}
