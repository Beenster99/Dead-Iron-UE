// Starting, hosting and joining games, and moving everyone between maps. Ported from torque-shed-ue's
// UTorqueSession (Coop/TorqueSession.*), cut down to what Dead Iron needs.
//
// Co-op is a listen server: the host's game is also the server. Friends type the host's address (or
// a host name) and join; hosting asks the router to open the port itself (UPnP, FDIRouter), and the
// pause menu shows the host exactly which address to give friends. On the same network the title
// lists games by itself (the Null online subsystem, LAN). See Docs/coop.md.
//
// Epic Online Services (DISessionEos.cpp), once switched on ([DeadIronCoop] bUseEOS=True and the
// product's IDs): the host also gets a six-letter friend code, and friends join with it from
// anywhere through EOS's relay, with no port forwarding.
//
// One per game (a GameInstanceSubsystem), so it lives across map changes.
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DISession.generated.h"

class FOnlineSessionSearch;
class FDIRouter;
class UNetDriver;

UCLASS()
class UDISession : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UDISession* Get(const UObject* WorldContext);

	// The map the title is drawn over (the grey-box yard: quick to load).
	static const TCHAR* PlayMap;
	// [front end] The maps a game can be played on, those that are built on this PC (the estate first),
	// and the one chosen on Start Solo / Host Game (kept in GameUserSettings.ini).
	struct FMapChoice
	{
		FString Path, Name, Hint;
	};
	static TArray<FMapChoice> Maps();
	FString ChosenMap() const;
	void ChooseMap(const FString& Path);
	// The map Play solo and Host go to: the chosen one, or a loaded game's own (set by the title).
	FString StartMap;
	// The option a URL carries when it's a game rather than the title menu.
	static const TCHAR* PlayOption;

	// From the title menu.
	void PlaySolo();
	void Host();
	void JoinAddress(const FString& Address);
	void JoinLan(int32 Index);
	void FindLanGames();
	// EOS: join the game whose host shows this code.
	void JoinByCode(const FString& Code);
	// Whether EOS is switched on and its plugin loaded (the title offers friend codes).
	bool HasEos() const;
	// The code friends join this host's game with (empty until EOS has made the session).
	FString FriendCode;
	// Leave any game hosted or joined before.
	void LeaveSession();
	// The pause menu's "Leave and return to title" (the host leaving ends the game for everyone).
	void BackToTitle();

	// The game mode, once a host's world is up: advertise the game on the network and open the router.
	void AdvertiseHostedGame();

	struct FLanGame
	{
		FString Host;
		int32 Players = 0;
		int32 MaxPlayers = 0;
		int32 PingMs = 0;
	};
	const TArray<FLanGame>& GetLanGames() const { return LanGames; }
	bool IsSearching() const { return bSearching; }

	// The player's name (-DIName=, else Settings > Profile, else the Windows account name).
	FString PlayerName() const;
	void SetPlayerName(const FString& Name);
	// Settings > "Open my router for internet friends" (on unless turned off).
	bool bOpenRouter = true;
	void SetOpenRouter(bool bOn);
	// Every address this PC has on its networks, for friends at home.
	FString LocalAddress() const { return LocalAddr; }
	TArray<FString> LocalAddresses() const;
	// The port the game listens on (7777 unless the URL says otherwise).
	static int32 GamePort();

	// What to tell friends, line by line, for the pause menu and the HUD while hosting. Empty when
	// not hosting.
	TArray<FString> JoinInstructions() const;
	bool IsHosting() const;
	// Launched with a -DI test switch (an automated run, not a player's game).
	static bool IsTestRun();
	FString InternetAddress() const;
	// The last address joined (kept in GameUserSettings.ini).
	FString LastAddress;
	// What went wrong last (lost connection, couldn't join...), for the menu. Empty if nothing.
	FString Status;

private:
	TSharedPtr<FDIRouter> Router;
	TSharedPtr<FOnlineSessionSearch> Search;
	TArray<FLanGame> LanGames;
	bool bSearching = false;
	FString LocalAddr;
	FString SavedName;
	FString MapChoice;
	FDelegateHandle CreateHandle, FindHandle, JoinHandle, NetFailHandle, TravelFailHandle;

	// EOS (DISessionEos.cpp).
	class IOnlineSubsystem* Eos() const;
	void EosLogin(TFunction<void(bool)> Then);
	void OnEosLogin(int32 LocalUserNum, bool bOk, const FUniqueNetId& UserId, const FString& Error);
	void CreateEosSession();
	void OnEosCreated(FName SessionName, bool bOk);
	void OnCodeFound(bool bOk);
	void OnEosJoined(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void LeaveEosSession();
	TFunction<void(bool)> PendingLogin;
	bool bTriedPortal = false;
	FString SearchCode;
	TSharedPtr<FOnlineSessionSearch> CodeSearch;
	FDelegateHandle LoginHandle, EosCreateHandle, EosFindHandle, EosJoinHandle;

	void OnCreated(FName SessionName, bool bOk);
	void OnFound(bool bOk);
	void OnJoined(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void OnNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type Failure, const FString& Error);
	void OnTravelFailure(UWorld* World, ETravelFailure::Type Failure, const FString& Error);
	void Travel(const FString& Url);
	FString NameOption() const;
	// Whether hosting may ask the router to open the port: never on test runs or in the editor, and
	// only with the setting on.
	bool ShouldOpenRouter(FString& WhyNot) const;
};
