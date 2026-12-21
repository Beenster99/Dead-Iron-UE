// Point to point races on bikes (motorbikes plan M7; Docs/Race.md; the rules in Sim/Race). Bikes only (the person,
// 18 Dec 2026).
//
// Set up on the paper map's Race page (Race/SDIRacePage, one of the CB's pages: at the shed's set or in a cab): every
// player can set the start, the finish and points between (a click on the map), and each agrees with a click. Once
// everyone in the game has agreed, the host puts each of them on a bike at the start (their own if they ride one, a
// lean-to's Corvano if not, a new one if none is free), lined up facing the first point, engines running and held on
// the brakes; a five second countdown, then go. Any route. The host takes each rider's bike in every tick (where,
// how fast, wheels down, off) into the race (Sim/Race Race::Step); through the points in order, then the finish.
//
// On screen (ADIHUD DrawRace): the countdown, the clock, your next point's bearing and distance, the ghost of the
// best time for this start and finish (a white marker on screen), and the results and awards when it is over. On
// the map: the design while it is set up, and after, every rider's route growing from start to finish as the Race
// page's slider is scrubbed, crashes and stuck marks on it. Best times per start and finish pair are in the host's
// save (section "races"), each with its route: the ghost.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "Sim/Race/Race.h"
#include "DIRaceSubsystem.generated.h"

class ADIBike;
class APawn;
class APlayerController;
class UCanvas;
class UFont;

USTRUCT()
struct FDIRaceTrack
{
	GENERATED_BODY()
	UPROPERTY() FString Name;
	UPROPERTY() FLinearColor Colour = FLinearColor::White;
	// Each sample: x, z (sim m), t (s), flags (Sim/Race FlagCrash, FlagStuck).
	UPROPERTY() TArray<FVector4f> Samples;
	UPROPERTY() bool bFinished = false;
	UPROPERTY() float FinishT = 0.f;
	UPROPERTY() int32 NextVia = 0;
};

// What everyone sees of the race: replicated from the host.
UCLASS(NotPlaceable)
class ADIRaceState : public AActor
{
	GENERATED_BODY()

public:
	ADIRaceState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	static ADIRaceState* Find(const UObject* WorldContext);

	UPROPERTY(Replicated) bool bStart = false;
	UPROPERTY(Replicated) bool bFinish = false;
	UPROPERTY(Replicated) FVector2D Start = FVector2D::ZeroVector;    // sim m (x, z)
	UPROPERTY(Replicated) FVector2D Finish = FVector2D::ZeroVector;
	UPROPERTY(Replicated) TArray<FVector2D> Via;
	UPROPERTY(Replicated) float PointR = 25.f;
	UPROPERTY(Replicated) float StraightM = 0.f;
	UPROPERTY(Replicated) float ClimbM = 0.f;
	UPROPERTY(Replicated) TArray<FString> Agreed;
	UPROPERTY(Replicated) int32 Players = 0;
	UPROPERTY(Replicated) uint8 Phase = 0;                   // DeadIronRace::Phase
	UPROPERTY(Replicated) float Clock = 0.f;                 // s from go, as of ClockAt (the host's world time)
	UPROPERTY(Replicated) float ClockAt = 0.f;
	// The riders, their routes as raced so far (sent twice a second), and when it is over the results.
	UPROPERTY(Replicated) TArray<FDIRaceTrack> Tracks;
	UPROPERTY(Replicated) TArray<FString> ResultLines;
	UPROPERTY(Replicated) TArray<FString> AwardLines;
	// The best time for this start and finish ("" none) and its route: the ghost.
	UPROPERTY(Replicated) FString BestLine;
	UPROPERTY(Replicated) TArray<FVector4f> Ghost;
	UPROPERTY(Replicated) float GhostTime = 0.f;
	UPROPERTY(Replicated) float DoneAt = -1000.f;            // the host's world time it finished

	// This machine's: the replay's time on the map (the Race page's slider), 0..the longest route's end.
	float ReplayT = 0.f;
	float ClockNow() const;
	float ReplayEnd() const;
	// The design as the rules have it.
	DeadIronRace::Design DesignNow() const;
};

UCLASS()
class UDIRaceSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIRaceSubsystem* Get(const UObject* WorldContext);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// ---- host (from a player's UDIRaceHands) ----
	// What = 0 start, 1 finish, 2 add a point between; at (X, Z) sim m.
	bool HostSetPoint(APawn* By, int32 What, double X, double Z, FString& Said);
	bool HostClear(APawn* By, FString& Said);
	// The player agrees (or takes it back); everyone agreed: the race starts.
	bool HostAgree(APawn* By, bool bYes, FString& Said);
	// The race ended early by a player (everyone out).
	bool HostAbandon(APawn* By, FString& Said);
	const DeadIronRace::Race& Rules() const { return R; }

	// Every machine's HUD: the countdown, clock, next point, the ghost, results.
	static void DrawRace(UCanvas* Canvas, const APlayerController* PC, UFont* Font, UFont* Big);

private:
	DeadIronRace::Race R;
	DeadIronRace::Bests Best;
	TArray<TWeakObjectPtr<APawn>> Walkers;   // by rider index
	TArray<TWeakObjectPtr<ADIBike>> RaceBikes;   // stood for the race (sent home after)
	float SendAt = 0.f;
	float SincePublish = 0.f;
	ADIRaceState* State();
	void Publish(bool bTracks);
	void StartRace();
	void EndRace();
	void SaveTo(TArray<uint8>& Out) const;
	void LoadFrom(const TArray<uint8>& In);
};

// A player's hands for the race page (added to every player's controller, as the CB's pages are): picks to the host.
UCLASS(ClassGroup = (DeadIron))
class UDIRaceHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIRaceHands();
	static UDIRaceHands* Of(const APlayerController* PC);
	void SetPoint(int32 What, double X, double Z) { ServerSetPoint(What, float(X), float(Z)); }
	void Clear() { ServerClear(); }
	void Agree(bool bYes) { ServerAgree(bYes); }
	void Abandon() { ServerAbandon(); }
	const FString& LastSaid() const { return Said; }
	// This machine's: the next map click places this (0 start, 1 finish, 2 a point between; -1 none).
	int32 Placing = -1;

private:
	UFUNCTION(Server, Reliable) void ServerSetPoint(int32 What, float X, float Z);
	UFUNCTION(Server, Reliable) void ServerClear();
	UFUNCTION(Server, Reliable) void ServerAgree(bool bYes);
	UFUNCTION(Server, Reliable) void ServerAbandon();
	UFUNCTION(Client, Reliable) void ClientSaid(const FString& S);
	FString Said;
	APawn* AtSet();
};
