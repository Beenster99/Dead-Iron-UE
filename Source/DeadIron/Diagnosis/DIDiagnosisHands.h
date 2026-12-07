// A player's hands at the fault-finding board (Docs/Diagnosis.md "The fault-finding board"): added to every
// ADICharacter by UDIDiagnosisSubsystem. On the owner's machine: looking at the board within reach, the prompt
// line says so and Interact (left mouse or E, the pad's A) opens the board's panel (SDIDiagnosisPanel) at the
// card of the truck in the bay its drop-down points at. With the clipboard in hand near a truck anywhere,
// Interact opens her card instead (the field). Every choice on the panel goes to the host as one command
// (Sim/Diagnosis/Board.h), which checks the player is at the board or has the clipboard by her. And a test a
// player does on a truck (the meter on her terminals, a look in her bowl...) is told to the host, which writes
// what it shows on her card (stage D2).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Fix/DIFixTypes.h"
#include "DIDiagnosisHands.generated.h"

class ADITruck;
class APlayerController;
class UDIFixComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIDiagnosisHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIDiagnosisHands();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// How near (cm) your eyes are to read the board, how near the host wants you to it, and how near a truck
	// the clipboard works her card.
	static constexpr float Reach = 260.f;
	static constexpr float HostNear = 600.f;
	static constexpr float FieldNear = 600.f;

	// The owner's machine: the board you look at (null: none); the truck the clipboard in your hands is by (null: none).
	AActor* At() const { return Board.Get(); }
	ADITruck* FieldTruck() const { return Field.Get(); }
	// Whether the clipboard is in your hands.
	bool HoldsClipboard() const;
	// The owner's machine: opens the panel at the board (Truck null: the bay's truck) or for a truck in the field.
	void Open(ADITruck* Truck = nullptr);
	// The owner's machine: one command to the host (Sim/Diagnosis/Board.h; the host writes who and when).
	void Send(const FString& Line);
	// What the host said back last (the tests read it).
	const FString& LastSaid() const { return Said; }
	// The host: whether this player may change this truck's card (at the board, or with the clipboard by her).
	bool HostMay(const FString& TruckKey, bool bBoardOnly) const;

private:
	APlayerController* LocalPC() const;
	TWeakObjectPtr<AActor> Board;
	TWeakObjectPtr<ADITruck> Field;

	UFUNCTION(Server, Reliable)
	void ServerCommand(const FString& Line);
	FString Said;
	// D2, tests fill themselves in: a look or a tool held at a place on a truck (the fix hands' aim) for a moment,
	// told to the host, which reads her and writes the answers on her card (UDIDiagnosisSubsystem::HostLookedAt).
	static constexpr float LookFor = 1.f;
	TWeakObjectPtr<UDIFixComponent> LookOn;
	EDIServicePoint LookAt = EDIServicePoint::None;
	float LookHeld = 0.f;
	void WatchTests(float Dt);
	UFUNCTION(Server, Unreliable)
	void ServerLooked(UDIFixComponent* F, EDIServicePoint P);
	// D3, the engine's tests: a test tool (or your eyes) held on one of her parts (the workshop hands' aim) a
	// moment, the same way (Sim/Diagnosis/Recorder.h PartTest).
	TWeakObjectPtr<class UDITeardownComponent> PartOn;
	FName PartAt;
	float PartHeld = 0.f;
	void WatchPartTests(float Dt);
	UFUNCTION(Server, Unreliable)
	void ServerLookedPart(class UDITeardownComponent* T, FName Part);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
	// The spark tester's spark, seen (the person, 2026-12-03: "Spark tester doesn't show a spark, but registers on the
	// fault finder"): the host says what it shows (0 none, 1 a thin yellow thread, 2 a fat blue crack) and where, and
	// it flickers there for a couple of seconds: a bead of light at the part and its glow on what's round it.
	UFUNCTION(Client, Reliable)
	void ClientSpark(FVector_NetQuantize At, uint8 Strength);
	void TickSpark(float Dt);
	UPROPERTY(Transient)
	TObjectPtr<class UPointLightComponent> SparkLight;
	UPROPERTY(Transient)
	TObjectPtr<class UStaticMeshComponent> SparkBead;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> SparkLook;
	FVector SparkAt = FVector::ZeroVector;
	uint8 SparkStrength = 0;
	float SparkLeft = 0.f, SparkClock = 0.f;

public:
	// How long a spark shows after a reading (s), and whether one shows now (the tests).
	static constexpr float SparkSeconds = 2.4f;
	bool SparkShowing() const { return SparkLeft > 0.f && SparkStrength > 0; }
};
