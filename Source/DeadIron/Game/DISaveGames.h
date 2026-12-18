// Saved games (Start Solo / Host Game > New Game, Load Game, Delete Game; Esc > Save game), as Torque
// Shed UE's numbered games: Game 1, Game 2..., each its own slot (Saved/SaveGames/DeadIron_<n>.sav).
// Docs/Menus.md.
//
// A save holds the map it was played on, when it was saved, the time and weather (the whole of the
// weather's state: the clock, the spells dealt, the ground's wetness, the burns) and the host's Gameplay
// choices, and one section for each system that registers one (RegisterSection): trucks, parts, the
// kit and the jobs add theirs as they come. The host (or a solo player) saves; in co-op everyone is in
// the host's game, so only the host keeps it.
//
// The game saves by itself every five minutes of play and on the way back to the title, and Esc >
// Save game saves now. The menus' hands-off check (-DITitleTest, Tools/menu_test.ps1) keeps its games in
// slots of its own (DITest_<n>), never the player's.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "UObject/StrongObjectPtr.h"
#include "DISaveGames.generated.h"

USTRUCT()
struct FDISavedSpell
{
	GENERATED_BODY()
	UPROPERTY(SaveGame) uint8 Kind = 0;
	UPROPERTY(SaveGame) double From = 0.0;
	UPROPERTY(SaveGame) double To = 0.0;
};

USTRUCT()
struct FDISavedSection
{
	GENERATED_BODY()
	UPROPERTY(SaveGame) TArray<uint8> Bytes;
};

UCLASS()
class UDISaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame) int32 Version = 1;
	UPROPERTY(SaveGame) int32 Number = 0;
	UPROPERTY(SaveGame) FString Map;
	UPROPERTY(SaveGame) FDateTime SavedUtc;
	UPROPERTY(SaveGame) double PlayedSeconds = 0.0;
	UPROPERTY(SaveGame) FString Build;
	// The weather and clock (DeadIronSim::FWeatherState) and the clock's speed.
	UPROPERTY(SaveGame) bool bHasWeather = false;
	UPROPERTY(SaveGame) double Hours = 0.0;
	UPROPERTY(SaveGame) uint8 Difficulty = 1;
	UPROPERTY(SaveGame) int64 Rng = 0;
	UPROPERTY(SaveGame) TArray<FDISavedSpell> Spells;
	UPROPERTY(SaveGame) double Open = 0.35;
	UPROPERTY(SaveGame) double Forest = 0.35;
	UPROPERTY(SaveGame) double Flood = 0.0;
	// [snow] The lying snow at its five heights (m), slush, ice and the held chill (Sim/Weather/Snow.h).
	UPROPERTY(SaveGame) TArray<double> Snow;
	UPROPERTY(SaveGame) double Slush = 0.0;
	UPROPERTY(SaveGame) double Ice = 0.0;
	UPROPERTY(SaveGame) double Chill = 0.0;
	// Frost in the ground at the five heights (game loop L5).
	UPROPERTY(SaveGame) TArray<double> Frost;
	UPROPERTY(SaveGame) float TimeScale = 1.0f;
	// Where the weather comes from (0 made up, 1 real records, 2 live) and which record year this game follows.
	UPROPERTY(SaveGame) int32 WeatherSource = 0;
	UPROPERTY(SaveGame) int32 RecordYear = 0;
	UPROPERTY(SaveGame) FString WeatherPreset;
	// "Saturday 7 September 2026, 14:30" for the Load list.
	UPROPERTY(SaveGame) FString InGameWhen;
	// Each registered system's own bytes, by its key.
	UPROPERTY(SaveGame) TMap<FString, FDISavedSection> Sections;
};

UCLASS()
class UDISaveGames : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	static UDISaveGames* Get(const UObject* WorldContext);

	struct FSaved
	{
		FString Slot;
		int32 Number = 0;
		FDateTime SavedUtc;
		FString Map, InGameWhen;
		double PlayedSeconds = 0.0;
		bool bReadable = true;
	};
	// Every saved game, the newest first (the player's, or the check's own).
	static TArray<FSaved> SavedGames();
	static FString SlotBase();   // "DeadIron" (or "DITest" in the menus' check)
	static FString SlotFor(int32 Number);
	static int32 NextNumber();
	static bool Delete(const FString& Slot);

	// The title's choices: a new game (numbered now, saved once it is up) or a saved one, on this map.
	void UseNewGame();
	void UseSaved(const FString& Slot);
	// The game in play (empty before a game starts) and its map (a saved game's own).
	FString CurrentSlot() const { return Slot; }
	FString MapOf(const FString& Slot) const;
	// Saves the game in play now (host or solo only); false if there is nothing to save.
	bool SaveNow(const TCHAR* Why);
	// Stops autosaving (back at the title).
	void EndGame();
	FString LastSaveNote;   // "Saved Game 3 at 14:02", for the pause menu
	// Seconds of play in the game in play so far, its saved games' and this sitting's (game loop L0: when a truck
	// became the team's).
	double PlayedNow() const { return PlayedBefore + PlayedHere; }

	// Systems with something to keep in a save: Save fills the bytes on the host, Load gets them back
	// once the map is up (and only for a loaded game).
	using FSaveFn = TFunction<void(UWorld*, TArray<uint8>&)>;
	using FLoadFn = TFunction<void(UWorld*, const TArray<uint8>&)>;
	static void RegisterSection(const FString& Key, FSaveFn Save, FLoadFn Load);

	// FTickableGameObject: puts a new or loaded game's weather on once the level's weather is up, and autosaves.
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UDISaveGames, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return !IsTemplate(); }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickableWhenPaused() const override { return false; }

private:
	FString Slot;
	int32 Number = 0;
	bool bPendingNew = false;      // a new game: the Gameplay settings go on the weather once it's up
	TStrongObjectPtr<UDISaveGame> PendingLoad;   // a loaded game: its weather and sections once the map is up
	TWeakObjectPtr<UWorld> AppliedIn;
	double WaitedForWeather = 0.0;
	double PlayedBefore = 0.0, PlayedHere = 0.0, SinceSave = 0.0;
	bool Hosting(UWorld*& World) const;
	void ApplyPending(UWorld* World);
};
