// Beacons and route notes (motorbikes plan M6, "recce by bike"; Docs/Wreck.md "Beacons and route notes"). With the
// clipboard in hand, AltWork (the right mouse, or the pad's: rebindable) plants a marker where you look, up to
// PlantCm off, for the whole team:
//   - by a wreck you have surveyed enough (within SiteNear of where you look): its BEACON, one per wreck, named for
//     it ("Wreck: Tarbert Ranger"). It shows on everyone's screen at any range with how far it is, on the paper
//     map as a red flag, and as a bearing beside the hand compass while it is held, so the crew can drive out to it
//     with the right truck (the job sheet on its card says which). It goes when the wreck does.
//   - anywhere else: a ROUTE NOTE ("Cross here"). Press again on your own note (within NoteNear) to change what it
//     says: Cross here, Bog, Gate, Rocky, Note, then it is rubbed out. Notes show within NotesWithin on screen, and
//     on the map as small pencilled words.
// The host stands an ADIBeacon (replicated to everyone, kept in the host's save: section "beacons"); UDIBeaconHands
// on every character reads the key on its owner's machine and asks the host. ADIHUD draws them; the map draws them
// (Chart/SDIChart).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "DIBeacon.generated.h"

class APlayerController;
class APlayerState;
class ADITruck;
class UCanvas;
class UFont;

UENUM()
enum class EDIBeaconKind : uint8
{
	Wreck,
	Cross,
	Bog,
	Gate,
	Rocky,
	Note,
	Count UMETA(Hidden)
};

UCLASS()
class ADIBeacon : public AActor
{
	GENERATED_BODY()

public:
	ADIBeacon();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	static constexpr float PlantCm = 6000.f;      // how far off you can plant one
	static constexpr float SiteNear = 4000.f;     // a surveyed wreck this near where you look gets its beacon
	static constexpr float NoteNear = 400.f;      // your own note this near is changed, not a new one planted
	static constexpr float NotesWithin = 60000.f; // route notes show on screen within this
	static constexpr int32 MostNotes = 40;        // each player's (their oldest goes)

	UPROPERTY(Replicated)
	EDIBeaconKind Kind = EDIBeaconKind::Cross;
	UPROPERTY(Replicated)
	FString Label;     // a wreck's name ("Tarbert Ranger"); notes: none
	UPROPERTY(Replicated)
	FString Who;       // who planted it
	UPROPERTY(Replicated)
	FLinearColor Colour = FLinearColor(1.f, 0.55f, 0.1f);
	// Host: the wreck it marks (its survey key, "dir-<deal>"), and who planted it.
	FString Key;
	TWeakObjectPtr<ADITruck> Truck;
	TWeakObjectPtr<APlayerState> ByPlayer;
	double Planted = 0.0;

	static const TCHAR* Word(EDIBeaconKind K);
	FString Title() const;
	// Where it is on the map (sim m).
	void SimAt(double& X, double& Z) const;

	// Host: a player's press at a spot. Said: what they are told.
	static void HostPress(APawn* By, const FVector& At, FString& Said);
	// Host: stand one (the save's and the press's).
	static ADIBeacon* HostStand(UWorld* W, EDIBeaconKind Kind, const FVector& At, const FString& Label, const FString& Who, const FLinearColor& Colour, const FString& Key);
	// Every machine's HUD: each beacon's marker, and (bCompass) the wrecks' bearings beside the compass in hand.
	static void DrawAll(UCanvas* Canvas, const APlayerController* PC, UFont* Font, bool bCompass);
	static void SaveAll(UWorld* W, TArray<uint8>& Out);
	static void LoadAll(UWorld* W, const TArray<uint8>& In);
};

UCLASS(ClassGroup = (DeadIron))
class UDIBeaconHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIBeaconHands();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	static UDIBeaconHands* Of(const AActor* Pawn);
	// The owner's machine: plant (or change) one at a spot.
	void Press(const FVector& At);
	const FString& LastSaid() const { return Said; }

private:
	UFUNCTION(Server, Reliable)
	void ServerPress(const FVector& At);
	UFUNCTION(Client, Reliable)
	void ClientSaid(const FString& S);
	FString Said;
};
