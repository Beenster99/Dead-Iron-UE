// Her battery locker as it is drawn (the person, 1 Dec 2026: "Please make the battery locker door open and
// shut so that I can see the battery and the terminals"). Before this her locker was only a place in the
// air (Data/Fix/works.json "locker"): nothing drawn to see or click, its lid "up" or "shut" in words.
//
// Now every truck draws, in her locker's box: the steel box open on its outboard face, its door hinged along
// the bottom of that face, dropping open outward and down when it's open (the left click on it, as before:
// Fix/UDIFixHands, the "locker" cap of Sim/Fix/Service), and her two batteries standing in it with their
// free terminals toward the door. While this machine's player holds the multimeter on them, its two probes
// are drawn on those terminals, red on the plus, black on the minus. Sim/Fix/Locker lays it out; the models
// are Blender's (Tools/fix/blender_battery_locker.py, /Game/Tools/SM_LockerBox, SM_LockerDoor,
// SM_LockerBatteries, SM_MeterProbeRed, SM_MeterProbeBlack). Added to every truck by UDIFixComponent; draws on
// every machine but a dedicated server; nothing of it is replicated (the door follows her replicated view).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIBatteryLocker.generated.h"

class UDIFixComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIBatteryLocker : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIBatteryLocker();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// This machine's player has the multimeter's probes on her terminals now (Fix/UDIFixHands, every frame).
	// (Held for 0.2 s, and at least until the frame after: a long frame, shaders compiling, mustn't drop them.)
	void Probed()
	{
		ProbedFor = 0.2f;
		ProbedFrame = GFrameCounter;
	}

	// As drawn here (for the tests): how far the door is open (0 shut .. 1 open) and its angle (degrees),
	// whether the box, door and batteries are drawn, the probes on the terminals, and the plus post's top.
	float DoorOpen() const { return Open; }
	float DoorDegrees() const;
	bool Drawn() const;
	bool ProbesShown() const;
	bool PlusAt(FVector& Out) const;
	// How far the drawn box's middle is from where her works put her locker (cm; -1 not drawn): 0.8.0's box
	// floated over the Carrier's deck, drawn her centre of mass too high and too far back.
	double OffFromWorks() const;

private:
	UDIFixComponent* Fix() const;
	bool Build();
	void Place();
	UStaticMeshComponent* Piece(const TCHAR* Asset, const TCHAR* Name);

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Box;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Door;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Batteries;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ProbeRed;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ProbeBlack;
	bool bBuilt = false, bTried = false, bDoorPlaced = false;
	float Open = 0.f, ProbedFor = 0.f;
	// The door's creak and slam (Sim/Workshop/DoorSounds.h): what it was told last (-1 not yet), the takes last heard.
	int8 WantedWas = -1;
	int32 LastCreak = -1, LastSlam = -1;
	void DoorSound(bool bSlam);
	uint64 ProbedFrame = 0;
	// Her box's door frame and stretch (truck frame, cm), set by Place().
	FTransform DoorShut;
	FVector DoorScale = FVector::OneVector;
	FVector Plus = FVector::ZeroVector, Minus = FVector::ZeroVector;
	double Side = 1.0;
};
