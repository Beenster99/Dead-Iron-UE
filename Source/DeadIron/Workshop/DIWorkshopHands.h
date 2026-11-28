// A player's hands in the workshop: the tool they hold and what they do with it, on foot (added to
// every ADICharacter by UDIWorkshopSubsystem). The owner's machine looks where they look, says what
// they're at and what's in the way (on screen, from the rules every machine has), and asks the host;
// the host checks they're near enough and does it (UDITeardownComponent, ADILoosePart, ADIEngineCrane).
// A spray or blast job runs on the owner's machine (FDISprayJob) and only its score goes to the host.
//
// Keys (read straight from the player's keys, alongside the on-foot mapping). Which tool is in hand
// is the player's kit's (Kit/UDIKitComponent: the hot bar, 1 empty hands, Tab the backpack):
//   hands, spanner, screwdriver, jack, sandblaster, primer gun, spray gun
//   Left mouse (hold)   use: take off / pick up / put on, turn a bolt out, pump a jack up, spray
//   Right mouse (hold)  the other way: turn a bolt in, let a jack down
//   E                   open or shut a panel, tip a cab, set or take away a jack, push or let go of
//                       the crane, finish a spray job that's good enough
//   G                   put down what you carry
//   Z / X               spray colour back / on;  B: finish;  N: a coat instead (clear, satin, enamels)
//   Mouse wheel         the crane's chain up or down, while you push it
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "Workshop/DISprayJob.h"
#include "Workshop/DIWorkshopTypes.h"
#include "DIWorkshopHands.generated.h"

class ADIEngineCrane;
class ADILoosePart;
class AHUD;
class APawn;
class APlayerController;
class UAudioComponent;
class UCanvas;
class UDITeardownComponent;
class USoundBase;

UCLASS(ClassGroup = (DeadIron))
class UDIWorkshopHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIWorkshopHands();
	~UDIWorkshopHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	EDIWorkTool Tool() const { return InHand; }
	// For the rooms (Rooms/DIRoomsSubsystem): the jet going (0 nothing, 1 spraying, 2 blasting) and its
	// colour, everyone's; the job on the owner's machine and where they're looking (false elsewhere).
	uint8 FiringNow() const { return Firing; }
	FColor JetColourNow() const { return JetColour; }
	const FDISprayJob* LiveJob() const { return Job && Job->Live() ? Job.Get() : nullptr; }
	bool LocalAim(FVector& OutEye, FVector& OutDir) const;
	ADILoosePart* Carrying() const { return Held; }
	ADIEngineCrane* Pushing() const { return Crane; }

	// How far a hand or tool reaches (cm), and how near the host wants you to what you work (cm).
	static constexpr float Reach = 220.f;
	// How far off the spanner's highlights show bolts (cm).
	static constexpr float LightReach = 350.f;
	static constexpr float HostNear = 450.f;

private:
	APawn* Pawn() const;
	APlayerController* LocalPC() const;

	// ---- replicated ----
	UPROPERTY(Replicated)
	EDIWorkTool InHand = EDIWorkTool::Hands;
	UPROPERTY(Replicated)
	TObjectPtr<ADILoosePart> Held;
	UPROPERTY(Replicated)
	TObjectPtr<ADIEngineCrane> Crane;
	// 0 nothing, 1 spraying, 2 blasting (everyone hears it).
	UPROPERTY(ReplicatedUsing = OnRep_Firing)
	uint8 Firing = 0;
	UFUNCTION()
	void OnRep_Firing();
	// The jet's colour (the paint's, primer grey, the grit's), so everyone draws it right.
	UPROPERTY(Replicated)
	FColor JetColour = FColor(200, 180, 140);

	// ---- the owner's machine ----
	struct FAim
	{
		FVector Eye = FVector::ZeroVector, Dir = FVector::ForwardVector;
		TWeakObjectPtr<UDITeardownComponent> Truck;
		FName Part;                  // on Truck
		TWeakObjectPtr<ADILoosePart> Loose;
		TWeakObjectPtr<ADIEngineCrane> AtCrane;
		double Dist = 0;
		int32 Wheel = -1;            // the jack: the wheel end nearest the line on Truck
	};
	FAim Aim;
	void LookAlong();
	void Local(float Dt);
	void UseHands(bool bUse, bool bE);
	void UseBolts(float Dt, bool bOutHeld, bool bInHeld);
	void UseJack(bool bUp, bool bDown, bool bE);
	void UseCrane(bool bUse, bool bE, float Wheel);
	void UseSpray(float Dt, bool bFire, bool bE);
	void SetTool(EDIWorkTool T);
	bool Pressed(const FKey& K) const;
	bool Down(const FKey& K) const;

	// Bolt turning (held for the bolt's time).
	TWeakObjectPtr<UDITeardownComponent> BoltOn;
	FName BoltPart;
	int32 BoltI = -1;
	bool bBoltOut = true;
	float BoltHeld = 0.f;
	// The bolts the spanner or screwdriver can turn now, near you and in sight: lit on screen
	// (green to undo, amber to do back up), the one you point at bigger.
	struct FBoltLight
	{
		TWeakObjectPtr<UDITeardownComponent> Truck;
		FName Part;
		int32 Bolt = -1;
		bool bOut = false;
	};
	TArray<FBoltLight> Lights;
	float LightsWait = 0.f;
	FBoltLight Aimed;   // (Bolt -1: none)
	void FindBoltLights(float Dt);
	void DrawBoltLights(UCanvas* Canvas);
	// Jack pumping asked for (sent on a change).
	float PumpSent = 0.f;
	// The spray job and what it's on.
	TUniquePtr<FDISprayJob> Job;
	TWeakObjectPtr<UDITeardownComponent> JobTruck;
	TWeakObjectPtr<ADILoosePart> JobLoose;
	float JobEndIn = -1.f;
	int32 Colour = 0, FinishIdx = 0, CoatIdx = -1;
	DeadIronWorkshop::Job WantJob() const;
	void SendJob();
	// What's on screen.
	FString Prompt, Said;
	double SaidUntil = 0;
	void Say(const FString& S, float For = 3.f);
	FDelegateHandle HudHandle;
	void DrawHud(AHUD* Hud, UCanvas* Canvas);

	// ---- host ----
	TWeakObjectPtr<UDITeardownComponent> PumpOn;
	int32 PumpWheel = -1;
	float PumpRate = 0.f;
	float PumpClock = 0.f;
	bool bKitBound = false; // (listening for the kit's key 1)
	bool HostNearTo(const FVector& At) const;
	bool HostNearTruck(UDITeardownComponent* T, FName Part) const;

	UFUNCTION(Server, Reliable)
	void ServerSetTool(EDIWorkTool T);
	UFUNCTION(Server, Reliable)
	void ServerTakeOff(UDITeardownComponent* T, FName Part);
	UFUNCTION(Server, Reliable)
	void ServerPickUp(ADILoosePart* L);
	UFUNCTION(Server, Reliable)
	void ServerDrop();
	UFUNCTION(Server, Reliable)
	void ServerFit(UDITeardownComponent* T);
	UFUNCTION(Server, Reliable)
	void ServerSetOpen(UDITeardownComponent* T, FName Part, bool bOpen);
	UFUNCTION(Server, Reliable)
	void ServerSetCabUp(UDITeardownComponent* T, bool bUp);
	UFUNCTION(Server, Reliable)
	void ServerTurnBolt(UDITeardownComponent* T, FName Part, int32 Bolt, bool bOut);
	UFUNCTION(Server, Reliable)
	void ServerJack(UDITeardownComponent* T, int32 Wheel, bool bOn);
	UFUNCTION(Server, Reliable)
	void ServerPump(UDITeardownComponent* T, int32 Wheel, float Rate);
	UFUNCTION(Server, Reliable)
	void ServerPush(ADIEngineCrane* C);
	UFUNCTION(Server, Reliable)
	void ServerLetGo();
	UFUNCTION(Server, Reliable)
	void ServerWinch(float Notches);
	UFUNCTION(Server, Reliable)
	void ServerHook(UDITeardownComponent* T, FName Part, ADILoosePart* L);
	UFUNCTION(Server, Reliable)
	void ServerUnhook(UDITeardownComponent* FitTo);
	UFUNCTION(Server, Reliable)
	void ServerApplyJob(UDITeardownComponent* T, FName Part, ADILoosePart* L, uint8 Act, int32 InColour, FName InFinish, float Quality, float Runs);
	UFUNCTION(Server, Reliable)
	void ServerSetFiring(uint8 F);
	UFUNCTION(Server, Reliable)
	void ServerSetJetColour(FColor C);
	// The blast and paint rooms' hooks (Rooms/DIRoomsSubsystem): hang what you carry, turn a hung part.
	UFUNCTION(Server, Reliable)
	void ServerHang(int32 Room, int32 Hook);
	UFUNCTION(Server, Reliable)
	void ServerTurnHung(ADILoosePart* L, int32 By);
	bool UseHooks(bool bUse);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

	// ---- sounds (every machine) ----
	enum class ESound : uint8 { Ratchet, Clink, Drop, Pump, Hook, BlastOn, BlastOff, JackStroke, JackCreak, JackLower };
	int32 JackStrokes = 0;
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSound(uint8 Which, FVector_NetQuantize At);
	void HostSound(ESound S, const FVector& At);
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Loop;
	static USoundBase* SoundOf(const TCHAR* Name);
};
