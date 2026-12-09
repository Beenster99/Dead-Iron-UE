// A player's hands at dent and bend repair (Docs/Repair.md), on foot: added to every ADICharacter by
// UDIRepairSubsystem. The owner's machine looks where they look, shows what there is to do and asks
// the host, which checks they're near and does it by Sim/Repair's rules (work only makes a part better).
//
//   Body hammer in hand ("hammer", the kit's): every dent near you is outlined on the metal in contour
//     lines (green round its edge, orange while there's a fair bit left, red while it's deep). Left mouse held taps steadily at the dent you look at; clicking in
//     time with the ring (about three a second) taps harder, and harder again for each in time in a row.
//     A deep dent thuds; the ring rises as it comes out, and a bright ding says it's out. A panel nearly
//     there finishes itself. The paint knocked off round a dent stays off (prime and spray it after).
//   Portable ram in hand ("ram"): at a bent part on a truck, a small bent loose part, or her bent track
//     rod (under her front axle): each click of Left mouse is a pump; it stops dead at straight.
//   Jack in hand: at a bent part on a truck or her bent track rod, Left mouse held pushes it straight
//     (the workshop's jack hands do the rest: wheels and sills).
//   The bench press: carrying a bent loose part, E lays it in the press; then Left mouse at the press
//     pumps its handle. Pick the part up again with empty hands, as anywhere.
//   The winch needs no hands: hooked on a truck's tow point, or her own winch on a post or tree with
//     her brakes on, it pulls her part there straight as it winds in (UDIRepairSubsystem).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "Repair/DIRepairSubsystem.h"
#include "Sim/Repair/Repair.h"
#include "DIRepairHands.generated.h"

class AHUD;
class ADILoosePart;
class APawn;
class APlayerController;
class UCanvas;
class UDITeardownComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIRepairHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIRepairHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static constexpr float Reach = 220.f;       // cm a tool reaches
	static constexpr float MarkReach = 420.f;   // cm off that the hammer's marks show dents
	static constexpr float HostNear = 450.f;
	static constexpr double ThinFront = 20.0;   // cm a handle, mirror or glass may stand in front of a panel

	// What the owner's machine is at this frame (the test reads it).
	enum class EAt : uint8 { None, Dent, Bend, Rod, Press, PressLay };
	EAt AtNow() const { return At; }
	int32 MarksShown() const { return Marks.Num(); }
	// Why the last look found nothing to work, for the test's log ("" when it found something or nothing was met).
	const FString& LookWhy() const { return LookNote; }
	// Host: the hammer's taps that reached it, those refused (and the last reason), and how deep they took out
	// in all (m). The hands-off check reports them.
	int32 HostTaps = 0, HostTapsRefused = 0;
	double HostTookM = 0.0;
	FString HostTapWhy;

private:
	friend class ADIRepairTest;
	APawn* Pawn() const;
	APlayerController* LocalPC() const;
	bool Pressed(const FKey& K) const;
	bool Down(const FKey& K) const;

	// ---- the owner's machine ----
	EAt At = EAt::None;
	DIRepair::FTarget Target;
	FVector HitWorld = FVector::ZeroVector;
	TWeakObjectPtr<AActor> AtPress;
	FVector Eye = FVector::ZeroVector, Dir = FVector::ForwardVector;
	FString LookNote;
	float AimDist = 0.f;
	FName ToolNow;
	DeadIronRepair::Hammer Swinging;
	float JackSend = 0.f;
	void Local(float Dt);
	void LookAlong(bool bWantDents, bool bWantBends, bool bWantPress);
	void UseHammer(bool bClick, bool bHeld);
	void UsePull(DeadIronRepair::EPull How, bool bClick, bool bHeld, float Dt);
	void UsePress(bool bClick, bool bE);
	FString Prompt, Said;
	double SaidUntil = 0;
	void Say(const FString& S, float For = 3.f);
	// The hammer's marks: each dent near you, where it is on the metal and how deep (found every 0.1 s), drawn
	// as contour lines on the panel: green round its edge, orange inside, red at the deep middle.
	struct FMark
	{
		FVector At = FVector::ZeroVector;   // world, on the metal
		FVector In = FVector::ForwardVector; // world, the way it goes in (its contours lie square to it)
		float Radius = 0.f;                 // cm
		float Share = 0.f;                  // how much is left, 0..1 of a deep dent
		bool bAimed = false;
		DIRepair::FTarget Of;               // the part it is in
	};
	TArray<FMark> Marks;
	float MarksWait = 0.f;
	void FindMarks();
	FDelegateHandle HudHandle;
	void DrawHud(AHUD* Hud, UCanvas* Canvas);

	// ---- host ----
	double HostLastTap = -1e9;
	bool HostNearTo(const FVector& Where) const;
	UFUNCTION(Server, Unreliable)
	void ServerTap(UDITeardownComponent* T, FName Part, ADILoosePart* L, FVector_NetQuantize10 AtCm, float Strength);
	UFUNCTION(Server, Reliable)
	void ServerPull(UDITeardownComponent* T, FName Part, ADILoosePart* L, uint8 How, float Dt);
	UFUNCTION(Server, Reliable)
	void ServerLayInPress(AActor* Press);
	UFUNCTION(Server, Reliable)
	void ServerPumpPress(AActor* Press);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);
	// A sound for everyone but the one who made it (they heard it as they did it).
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSound(uint8 Which, FVector_NetQuantize Where, float Tone);
	void HostSound(uint8 Which, const FVector& Where, float Tone = 1.f) { MulticastSound(Which, Where, Tone); }
	bool IsLocalOwner() const;
};
