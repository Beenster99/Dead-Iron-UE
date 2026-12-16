// The one game mode: the title menu over the yard when the game starts, first-person characters once
// playing. A listen server in co-op (Docs/coop.md).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DIGameMode.generated.h"

UCLASS()
class ADIGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADIGameMode();

	virtual void BeginPlay() override;
	virtual UClass* GetDefaultPawnClassForController_Implementation(AController* InController) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
		const FString& Options, const FString& Portal = TEXT("")) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	// Never a player left with no body: a start with something on it (another player, a part laid on the
	// floor, a truck) is skipped, and if the chosen one is blocked anyway the body goes beside it (0.18.0's
	// co-op blaster test: the guest's start was blocked, the engine gave up, and the guest had no character,
	// no hot bar and no blaster).
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;
	// Whether a body of the default pawn's size fits at a start (no pawn on it, nothing blocking).
	bool StartFree(const AActor* Start, const AController* For) const;
	// Never back to the title's camera once playing: Start Solo restarts the title's controller, whose
	// start spot was the camera's high in the air (it fell from the sky).
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override;

	// Whether this game shows the title menu (alone, and the URL hasn't asked to play).
	bool ShowsTitle() const;

private:
	// Each player gets the next colour from the palette, so everyone tells each other apart.
	int32 NextColour = 0;
	// [front end] The colours players asked for (Settings > Profile, ?DIColour=), until PostLogin gives them.
	TMap<TWeakObjectPtr<APlayerController>, int32> AskedColour;
	// A name nobody else in the game has ("Sam", then "Sam 2").
	static FString UniqueName(const AController* For, const FString& Want);
};
