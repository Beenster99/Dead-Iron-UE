// One of the fourth wall's two roller doors (Docs/Upgrades.md "Fourth wall and doors"; the person,
// 2026-12-01: "are they usable? Can I close them?"). The rules are Sim/Upgrades/RollerDoor (shared with
// SimTest); this is the door in the level.
//
// The host stands two at each marker tagged DIRollerDoors (Data/Upgrades/layout_upgrades.json, laid by
// Tools/shed/ue_shed.py at the fourth wall's own origin, which is the yard barn's frame), and they belong
// to the fourth_wall upgrade (UDIUpgradeSubsystem::Adopt): hidden, open and inert until it's bought.
//
// Every machine draws the curtain (slats of roller_slat, Tools/upgrades/make_upgrade_models.py, from the
// bottom rail up to the hood) and hears its motor (the hoist's winch voice, Recovery/DIRecoverySound) and
// its clunks; the host runs it, replicates where it is and which way it's going, keeps its solid part
// (a box from its bottom rail to the hood) in players' way, and hands the trucks' sim circles along it
// while it's too low for a truck to pass (the estate's ground's obstacle sources). Coming down, anything
// under it in the doorway (a player, a truck, a part, a light) sends it straight back up.
//
// A player works it from either switch box on its pier (inside and out): its green UP and red DOWN buttons
// (the person, 2026-12-03: "add clickspots for up and down"), or the box or the curtain itself, which turn it
// round; with the Work key (left mouse; the pad's A): UDIUpgradeHands looks for it and asks the host
// (ServerDoor). The curtain winds on a round barrel under the header that turns as it runs (roller_drum).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Map/EstateGround.h"
#include "Sim/Upgrades/RollerDoor.h"
#include "DIRollerDoor.generated.h"

class UAudioComponent;
class UBoxComponent;
class UDIRecoverySound;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

// A door's circles for the trucks' sim (sim metres: x, z), handed to the estate's ground while it's down.
class FDIRollerDoorCircles final : public DeadIronSim::IObstacleSource
{
public:
	std::vector<DeadIronSim::Obstacle> Now;
	virtual void ObstaclesNear(double X, double Z, double R, std::vector<DeadIronSim::Obstacle>& Out) const override
	{
		for (const DeadIronSim::Obstacle& O : Now)
			if (std::fabs(O.X - X) <= R + O.R && std::fabs(O.Z - Z) <= R + O.R) Out.push_back(O);
	}
};

UCLASS(NotPlaceable)
class ADIRollerDoor : public AActor
{
	GENERATED_BODY()

public:
	ADIRollerDoor();

	static const FName MarkerTag;
	static const TCHAR* UpgradeId;

	// Host: two doors at every DIRollerDoors marker in the level (none twice).
	static void HostStandAll(UWorld& World);
	// The level's doors (both sides: clients find them as they arrive).
	static TArray<ADIRollerDoor*> All(const UObject* WorldContext);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	int32 Index() const { return DoorIndex; }
	const DeadIronRollerDoor::State& Door() const { return St; }
	// The fourth wall is bought: the door is there and works.
	bool Working() const;

	// Which part of it a press is on: the switch box or the curtain (turn it round), or a button.
	enum EButton : uint8 { BtnToggle = 0, BtnUp = 1, BtnDown = 2 };
	// Where a player can work it from: its switches' buttons and boxes (inside and out) and, while it's down
	// far enough to reach, the curtain. True and how far along the look (cm) if Dir from Eye meets one within
	// MaxCm, and which (OutButton).
	bool LookedAt(const FVector& Eye, const FVector& Dir, float MaxCm, float& OutCm, uint8* OutButton = nullptr) const;
	// What a press would do, in words (the prompt line): "bring it down", "put it up"...
	FString PressWords(uint8 Button = BtnToggle) const;
	// Its switch boxes, in the world (inside first), and their buttons.
	FVector SwitchAt(bool bInside) const;
	FVector ButtonAt(bool bInside, bool bUp) const;
	// The middle of its doorway at waist height.
	FVector DoorwayMid() const;

	// Host: a press by By (within reach of it: checked by the hands). Say what happened.
	bool HostPress(APawn* By, FString& Say, uint8 Button = BtnToggle);
	// Host: something in the doorway under the curtain now (what a door coming down must not meet).
	// What: its name and place (the log); Words: what it is in the player's words ("a can").
	bool HostBlocked(FString* What = nullptr, FString* Words = nullptr) const;
	// Host, for the tests: set where it is at once.
	void HostSnap(double Up);

	// The truck sim's circles (sim metres) along it now; the tests read them.
	int32 TruckCircles() const { return int32(Circles.size()); }
	// The solid part's collision, for the tests.
	bool IsSolid() const;
	int32 SlatsDrawn() const { return Drawn; }

private:
	UPROPERTY(VisibleAnywhere)
	USceneComponent* Root;
	UPROPERTY(VisibleAnywhere)
	UInstancedStaticMeshComponent* Curtain;
	UPROPERTY(VisibleAnywhere)
	UBoxComponent* Block;
	// The barrel the curtain winds on (roller_drum), turned and fattened as it winds.
	UPROPERTY(VisibleAnywhere)
	UStaticMeshComponent* Drum;
	FQuat DrumFix = FQuat::Identity;   // the mesh's own axis along the door
	FVector DrumScale = FVector::OneVector;   // per mesh axis: along (per m of door), across (per m of radius)
	int32 DrumAlong = 0;
	void LoadDrum();
	void DrawDrum();

	UPROPERTY(Replicated)
	uint8 DoorIndex = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Door)
	float RepUp = 1.f;
	UPROPERTY(ReplicatedUsing = OnRep_Door)
	int8 RepDir = 0;
	UFUNCTION()
	void OnRep_Door();

	DeadIronRollerDoor::State St;
	DeadIronRollerDoor::Span Sp;
	double DrawnUp = -1.0;
	int32 Drawn = 0;
	int32 WasDir = 0;
	bool bWasShown = false;
	FTransform SlatFix = FTransform::Identity;
	FVector SlatBase = FVector::ZeroVector;   // the slat mesh's bottom middle, in its own frame
	int32 SlatAlong = 0;                       // its axis along the slat

	// The truck sim's circles, handed to the estate's ground.
	TUniquePtr<FDIRollerDoorCircles> Source;
	std::vector<DeadIronRollerDoor::Circle> Circles;
	bool bHooked = false;
	double HookTried = -100.0;
	void HookCircles();
	void UnhookCircles();
	void UpdateCircles();

	UPROPERTY(Transient)
	UDIRecoverySound* Hum = nullptr;
	UPROPERTY(Transient)
	UAudioComponent* HumPlayer = nullptr;
	// Its recorded layers (Tools/shed/make_shed_sounds.py; null until imported): the motor and the curtain's rattle.
	UPROPERTY(Transient)
	UAudioComponent* MotorVoice = nullptr;
	UPROPERTY(Transient)
	UAudioComponent* RattleVoice = nullptr;

	void Setup(int32 InIndex);
	void LoadSlat();
	void Draw();
	void Sounds();
	void Thump(float Hz, float Gain, float Dur);
	void HostPush();
	FVector Local(double X, double Y, double Z) const;   // the fourth wall's frame (m) to the world
};
