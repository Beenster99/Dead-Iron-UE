// The hand compass (Docs/Ping.md, "The compass held up"; the person, 16 Dec 2026: "hold the K key and an actual compass
// is brought up in hand so that we can just look at the compass. This should be accessible on foot and also while
// driving"). Hold the Compass key (K unless rebound: EDIKey::Compass) and the player's left hand brings the pocket
// compass up before their eyes; let go and it goes back down. Its card floats and swings round to north
// (Sim/Compass/HandCompass: FCardSwing), so the bearing faced is the one under the lubber mark at its far side.
//
// On the character (Game/DICharacter), on every machine: sat in a truck the character is still there, attached to
// her, so the same component serves on foot, in the driving seat and in a passenger seat.
//   Its owner's machine: the key read by the controller (ADIPlayerController::PlayerTick, which also tells the host)
//     and the compass drawn before the view, on whichever camera is looked through (the walker's eyes, the cab's, the
//     chase camera's), at the same size on the screen whatever the field of view (FHeld InView).
//   Everyone else's: the host's say-so replicated (bUp), the compass in the left hand in front of his chest.
// The avatar (Avatar/DIAvatarComponent) closes his left hand round it, letting go of the wheel to do so.
//
// Models: /Game/Tools/SM_CompassCase and SM_CompassCard (Tools/tools/blender_hand_tools.py compassCase, compassCard,
// imported by Tools/tools/ue_import_tools.py), both about the compass's middle (their Grip socket), the card turning
// about its +z. Until they are imported the whole pocket compass (SM_Compass) is drawn as the case, without a card.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Compass/HandCompass.h"
#include "DIHandCompass.generated.h"

class ADICharacter;
class APlayerController;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIHandCompass : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIHandCompass();
	static UDIHandCompass* Of(const AActor* Owner);
	// The character a controller plays as: its pawn on foot (or in a passenger seat), the one sat in the driving seat
	// of the truck it drives. Null if none.
	static ADICharacter* WalkerOf(const APlayerController* PC);

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Host: held up or put away (ADIPlayerController::ServerCompass, from its owner's key).
	void HostSetUp(bool bInUp);
	// Its owner's machine: the key held this frame (ADIPlayerController::PlayerTick). The owner's own say goes there,
	// not the host's, so it comes up the moment the key goes down.
	void SetHeldHere(bool bHeld);

	// Held (the key down, or the host says so), and how far up (0 down, 1 up; eased).
	bool IsHeld() const;
	double Up() const { return Raise.Eased(); }
	bool IsShown() const { return Raise.Shown(); }
	// The compass drawn before its owner's eyes this frame (not in front of his chest): where its middle is (its Grip
	// socket: x the lubber mark, z its face), for the avatar's left hand. False when not.
	bool ViewGrip(FTransform& Out) const;
	// As the others see him: its middle in his body frame at his eye (cm: x his nose, y his right, z up).
	FTransform FrontPlace() const;
	// The card's turn in its case (degrees, clockwise seen from above) and the bearing faced: the card's reading under
	// the lubber mark (degrees from north). For the hands-off check.
	double CardTurn() const { return Swing.Angle; }
	double Reading() const;
	// Where north is in the case this frame (degrees clockwise from the lubber mark), as the card is being swung to.
	double NorthInCase() const { return Want; }
	const UStaticMeshComponent* CaseMesh() const { return Case; }
	const UStaticMeshComponent* CardMesh() const { return Card; }

private:
	UPROPERTY(Replicated)
	bool bUp = false;
	bool bHeldHere = false;
	bool bMineHere = false;   // this machine's player is this character (set each frame by its controller)
	uint64 HeldFrame = 0;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Case;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Card;
	TWeakObjectPtr<UStaticMesh> CaseModel, CardModel;
	bool bModels = false;
	bool bInView = false;
	double Want = 0.0;
	DeadIronCompass::FCardSwing Swing;
	DeadIronCompass::FRaise Raise;
	TWeakObjectPtr<AActor> After;   // the truck sat in: ticked after her, as the avatar is

	void FindModels();
	void Hide();
	// Both pieces drawn with the case's middle at CaseGrip (in Parent's space, or the world's when Parent is null).
	void Draw(USceneComponent* Parent, const FTransform& CaseGrip, float Dt);
};
