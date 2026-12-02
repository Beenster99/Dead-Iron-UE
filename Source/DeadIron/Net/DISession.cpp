#include "Net/DISession.h"
#include "UI/DILoadingScreen.h"
#include "Map/DIMaps.h"

#include "Game/DISettings.h"

#include "DeadIron.h"
#include "Net/DIRouter.h"
#include "Net/DINetVersion.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformProcess.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "SocketSubsystem.h"

const TCHAR* UDISession::PlayMap = TEXT("/Game/Maps/Estate");   // the title is over the estate too
const TCHAR* UDISession::PlayOption = TEXT("play");

namespace
{
const FName HostKey(TEXT("DI_HOST"));
const TCHAR* ConfigSection = TEXT("DeadIronCoop");

IOnlineSessionPtr SessionsFor(const UWorld* World)
{
	return World ? Online::GetSessionInterface(World) : nullptr;
}
} // namespace

void UDISession::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GConfig)
	{
		GConfig->GetString(ConfigSection, TEXT("LastAddress"), LastAddress, GGameUserSettingsIni);
		GConfig->GetString(ConfigSection, TEXT("PlayerName"), SavedName, GGameUserSettingsIni);
		GConfig->GetBool(ConfigSection, TEXT("bOpenRouter"), bOpenRouter, GGameUserSettingsIni);
		GConfig->GetString(ConfigSection, TEXT("Map"), MapChoice, GGameUserSettingsIni);
	}
	if (GEngine)
	{
		NetFailHandle = GEngine->OnNetworkFailure().AddUObject(this, &UDISession::OnNetworkFailure);
		TravelFailHandle = GEngine->OnTravelFailure().AddUObject(this, &UDISession::OnTravelFailure);
	}
	if (ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
	{
		bool bCanBind = false;
		TSharedRef<FInternetAddr> Addr = Sockets->GetLocalHostAddr(*GLog, bCanBind);
		if (Addr->IsValid()) LocalAddr = Addr->ToString(false);
	}
	Router = MakeShared<FDIRouter>();
	// A port mapping left on the router by a game that was killed while hosting: take it off.
	if (!FParse::Param(FCommandLine::Get(), TEXT("DINoUpnp")) && !IsTestRun()) Router->CleanUpLeftover(GamePort(), LocalAddr, LocalAddresses());
}

void UDISession::Deinitialize()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetFailHandle);
		GEngine->OnTravelFailure().Remove(TravelFailHandle);
	}
	if (IOnlineSessionPtr Sessions = SessionsFor(GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr))
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
	}
	if (Router) Router->Close(true);   // the game is closing: wait (briefly) for the router
	Router.Reset();
	Super::Deinitialize();
}

UDISession* UDISession::Get(const UObject* WorldContext)
{
	const UGameInstance* GI = UGameplayStatics::GetGameInstance(WorldContext);
	return GI ? GI->GetSubsystem<UDISession>() : nullptr;
}

FString UDISession::PlayerName() const
{
	FString Name;
	if (!FParse::Value(FCommandLine::Get(), TEXT("DIName="), Name) || Name.IsEmpty()) Name = SavedName.TrimStartAndEnd();
	if (Name.IsEmpty()) Name = FPlatformProcess::UserName(false);
	if (Name.IsEmpty()) Name = TEXT("Mechanic");
	// It travels in a URL: no separators.
	for (TCHAR& C : Name.GetCharArray())
	{
		if (C == TEXT('?') || C == TEXT('=') || C == TEXT('#') || C == TEXT(' ') || C == TEXT('/')) C = TEXT('_');
	}
	return Name.Left(20);
}

void UDISession::SetPlayerName(const FString& Name)
{
	SavedName = Name.TrimStartAndEnd().Left(20);
	if (GConfig && !FDISettings::IsMenuTest())
	{
		GConfig->SetString(ConfigSection, TEXT("PlayerName"), *SavedName, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void UDISession::SetOpenRouter(bool bOn)
{
	bOpenRouter = bOn;
	if (GConfig)
	{
		GConfig->SetBool(ConfigSection, TEXT("bOpenRouter"), bOpenRouter, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

FString UDISession::NameOption() const
{
	// The game mode reads it (ADIGameMode::InitNewPlayer); Unreal's own Name= is replaced by the
	// online subsystem's nickname. [front end] The colour from Settings > Profile with it.
	FString Out = FString(TEXT("?DIName=")) + PlayerName();
	const int32 Colour = FDISettings::Get().Colour;
	if (Colour >= 0) Out += FString::Printf(TEXT("?DIColour=%d"), Colour);
	return Out;
}

TArray<UDISession::FMapChoice> UDISession::Maps()
{
	// Only the finished, baked maps are the player's (person, 2026-11-28). The yard and the proving ground
	// are test maps: never offered, only loaded by name by the PC's checks (Docs/Menus.md). The list is the
	// map packs whose map.json says "offered" (Docs/Map.md "Map packs"), the estate's first, then the maps
	// this PC's map baker made (Make a map, Docs/MapBaker.md), each one's choice its level with ?DIMap=<id>.
	TArray<FMapChoice> Out;
	for (const FDIMapInfo& M : FDIMaps::All())
		if (M.bOffered && FPackageName::DoesPackageExist(M.Level))
			Out.Add({FDIMaps::ChoicePath(M), M.Name, M.bBaked ? M.About + TEXT(" (a map you made)") : M.About});
	if (Out.IsEmpty()) Out.Add({TEXT("/Game/Maps/Estate"), TEXT("Saddell estate"), TEXT("The big Kintyre estate: the farm yard at Glen Saddell, the forest tracks, the moor, the quarry and the jobs")});
	return Out;
}

FString UDISession::ChosenMap() const
{
	const TArray<FMapChoice> All = Maps();
	for (const FMapChoice& M : All)
		if (M.Path == MapChoice) return M.Path;
	return All[0].Path;   // the estate when it's built
}

void UDISession::ChooseMap(const FString& Path)
{
	MapChoice = Path;
	if (GConfig && !FDISettings::IsMenuTest())
	{
		GConfig->SetString(ConfigSection, TEXT("Map"), *MapChoice, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void UDISession::Travel(const FString& Url)
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World || !GEngine) return;
	UE_LOG(LogDeadIron, Log, TEXT("Net: travel to %s"), *Url);
	// The splash while the map loads (UI/DILoadingScreen.h).
	if (UDILoadingScreen* Loading = GetGameInstance()->GetSubsystem<UDILoadingScreen>()) Loading->PrepareForLoad();
	GEngine->SetClientTravel(World, *Url, TRAVEL_Absolute);
}

void UDISession::PlaySolo()
{
	Status.Reset();
	LeaveSession();
	// The title is already drawn over the play map: rather than load it again, swap the title's
	// camera for a character.
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const FString Map = StartMap.IsEmpty() ? ChosenMap() : StartMap;
	if (World && World->GetNetMode() == NM_Standalone &&
		UWorld::RemovePIEPrefix(World->GetMapName()) == FPackageName::GetShortName(Map))
	{
		AGameModeBase* Mode = World->GetAuthGameMode();
		APlayerController* PC = World->GetFirstPlayerController();
		if (Mode && PC)
		{
			Mode->OptionsString += FString(TEXT("?")) + PlayOption;   // the game mode stops choosing the title
			PC->StartSpot = nullptr;   // (the title camera's, high over the yard: a player starts on the ground)
			if (APawn* Old = PC->GetPawn())
			{
				PC->UnPossess();
				Old->Destroy();
			}
			Mode->RestartPlayer(PC);
			// The splash over the yard until it has streamed in and its shaders are ready (UI/DILoadingScreen.h).
			if (UDILoadingScreen* Loading = UDILoadingScreen::Get(World)) Loading->Begin(FText::FromString(TEXT("Getting ready")));
			return;
		}
	}
	Travel(Map + TEXT("?") + PlayOption + NameOption());
}

void UDISession::Host()
{
	Status.Reset();
	LeaveSession();
	// The game mode advertises the game once the map is up and listening (AdvertiseHostedGame).
	const FString Url = (StartMap.IsEmpty() ? ChosenMap() : StartMap) + TEXT("?listen?") + PlayOption + NameOption();
	if (!HasEos())
	{
		Travel(Url);
		return;
	}
	// With EOS the game listens through its relay, which needs us signed in first.
	TWeakObjectPtr<UDISession> Self(this);
	EosLogin([Self, Url](bool bOk) {
		if (!Self.IsValid()) return;
		if (!bOk) Self->Status = TEXT("Couldn't sign in to Epic: hosting for this network and by address only");
		Self->Travel(Url);
	});
}

void UDISession::JoinAddress(const FString& Address)
{
	const FString Addr = Address.TrimStartAndEnd();
	if (Addr.IsEmpty())
	{
		Status = TEXT("Type the host's address first (for example 192.168.1.20)");
		return;
	}
	Status.Reset();
	LastAddress = Addr;
	if (GConfig)
	{
		GConfig->SetString(ConfigSection, TEXT("LastAddress"), *LastAddress, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	LeaveSession();
	Travel(Addr + NameOption());   // the port is 7777 unless the address says otherwise
}

void UDISession::JoinLan(int32 Index)
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	IOnlineSessionPtr Sessions = SessionsFor(World);
	if (!Sessions || !Search.IsValid() || !Search->SearchResults.IsValidIndex(Index)) return;
	Status.Reset();
	// Keep the search result: LeaveSession doesn't touch it.
	const FOnlineSessionSearchResult Result = Search->SearchResults[Index];
	LeaveSession();
	Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
	JoinHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(
		FOnJoinSessionCompleteDelegate::CreateUObject(this, &UDISession::OnJoined));
	if (!Sessions->JoinSession(0, NAME_GameSession, Result)) Status = TEXT("Couldn't join that game");
}

void UDISession::OnJoined(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	IOnlineSessionPtr Sessions = SessionsFor(World);
	if (!Sessions) return;
	Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
	FString Addr;
	if (Result != EOnJoinSessionCompleteResult::Success || !Sessions->GetResolvedConnectString(SessionName, Addr) || Addr.IsEmpty())
	{
		Status = TEXT("Couldn't join that game (it may have ended)");
		return;
	}
	// LAN replies sometimes come without the game's port.
	if (Addr.EndsWith(TEXT(":0"))) Addr = Addr.LeftChop(2) + FString::Printf(TEXT(":%d"), GamePort());
	Travel(Addr + NameOption());
}

void UDISession::FindLanGames()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	IOnlineSessionPtr Sessions = SessionsFor(World);
	if (!Sessions || bSearching) return;
	Search = MakeShared<FOnlineSessionSearch>();
	Search->bIsLanQuery = true;
	Search->MaxSearchResults = 20;
	Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
	FindHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(
		FOnFindSessionsCompleteDelegate::CreateUObject(this, &UDISession::OnFound));
	bSearching = Sessions->FindSessions(0, Search.ToSharedRef());
}

void UDISession::OnFound(bool bOk)
{
	bSearching = false;
	LanGames.Reset();
	if (!bOk || !Search.IsValid()) return;
	for (const FOnlineSessionSearchResult& R : Search->SearchResults)
	{
		FLanGame G;
		G.Host = R.Session.OwningUserName;
		FString Named;
		if (R.Session.SessionSettings.Get(HostKey, Named) && !Named.IsEmpty()) G.Host = Named;
		G.MaxPlayers = R.Session.SessionSettings.NumPublicConnections;
		G.Players = FMath::Max(G.MaxPlayers - R.Session.NumOpenPublicConnections, 1);
		G.PingMs = R.PingInMs;
		LanGames.Add(G);
	}
}

void UDISession::AdvertiseHostedGame()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	IOnlineSessionPtr Sessions = SessionsFor(World);
	if (!Sessions || Sessions->GetNamedSession(NAME_GameSession)) return;   // already (after a map change)
	FOnlineSessionSettings S;
	S.NumPublicConnections = 8;
	S.bShouldAdvertise = true;
	S.bIsLANMatch = true;
	S.bAllowJoinInProgress = true;
	S.bUsesPresence = false;
	S.bAllowJoinViaPresence = false;
	S.bUseLobbiesIfAvailable = false;
	S.Set(HostKey, PlayerName(), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	// Friends over the internet: ask the router to open the port (UPnP).
	if (Router)
	{
		FString WhyNot;
		if (ShouldOpenRouter(WhyNot)) Router->Open(GamePort(), LocalAddr, LocalAddresses());
		else Router->Skip(WhyNot);
	}
	if (HasEos())
	{
		TWeakObjectPtr<UDISession> Self(this);
		EosLogin([Self](bool bOk) {
			if (Self.IsValid() && bOk) Self->CreateEosSession();
		});
	}
	Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
	CreateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(
		FOnCreateSessionCompleteDelegate::CreateUObject(this, &UDISession::OnCreated));
	Sessions->CreateSession(0, NAME_GameSession, S);
}

void UDISession::OnCreated(FName SessionName, bool bOk)
{
	UE_LOG(LogDeadIron, Log, TEXT("Net: hosting %s %s; friends join %s (port %d)"), *SessionName.ToString(),
		bOk ? TEXT("advertised on the network") : TEXT("(not advertised; joining by address still works)"),
		LocalAddr.IsEmpty() ? TEXT("by this PC's address") : *LocalAddr, GamePort());
}

void UDISession::LeaveSession()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	IOnlineSessionPtr Sessions = SessionsFor(World);
	if (Sessions && Sessions->GetNamedSession(NAME_GameSession)) Sessions->DestroySession(NAME_GameSession);
	LeaveEosSession();
	if (Router) Router->Close();
}

void UDISession::BackToTitle()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World) return;
	// The host leaving ends the game: the others are told the host has gone and go to their titles.
	LeaveSession();
	Travel(PlayMap);   // no "play": the title
}

bool UDISession::IsTestRun()
{
	// Any -DI switch but the ones a player might use (a name, the net log).
	const TCHAR* Cmd = FCommandLine::Get();
	FString Token;
	while (FParse::Token(Cmd, Token, false))
	{
		if (!Token.StartsWith(TEXT("-DI"))) continue;
		if (Token.StartsWith(TEXT("-DIName")) || Token.StartsWith(TEXT("-DINetLog"))) continue;
		// (The vehicle rebuild's playable looks: Docs/VehicleRebuild.md.)
		if (Token.StartsWith(TEXT("-DIRebuild")) || Token.StartsWith(TEXT("-DISideBySide"))) continue;
		return true;
	}
	return false;
}

bool UDISession::ShouldOpenRouter(FString& WhyNot) const
{
	if (FParse::Param(FCommandLine::Get(), TEXT("DINoUpnp"))) WhyNot = TEXT("-DINoUpnp");
	else if (IsTestRun()) WhyNot = TEXT("a test run");
	else if (!bOpenRouter) WhyNot = TEXT("the setting is off");
	else if (GetGameInstance() && GetGameInstance()->GetWorld() && GetGameInstance()->GetWorld()->IsPlayInEditor()) WhyNot = TEXT("playing in the editor");
	return WhyNot.IsEmpty();
}

int32 UDISession::GamePort()
{
	int32 Port = 7777;
	if (GConfig) GConfig->GetInt(TEXT("URL"), TEXT("Port"), Port, GEngineIni);
	FParse::Value(FCommandLine::Get(), TEXT("Port="), Port);
	return Port;
}

TArray<FString> UDISession::LocalAddresses() const
{
	TArray<FString> Out;
	if (ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
	{
		TArray<TSharedPtr<FInternetAddr>> Addrs;
		if (Sockets->GetLocalAdapterAddresses(Addrs))
			for (const TSharedPtr<FInternetAddr>& A : Addrs)
			{
				if (!A.IsValid() || A->GetProtocolType() != FNetworkProtocolTypes::IPv4) continue;
				const FString Ip = A->ToString(false);
				if (Ip.StartsWith(TEXT("127.")) || Ip.StartsWith(TEXT("169.254.")) || Ip == TEXT("0.0.0.0")) continue;
				Out.AddUnique(Ip);
			}
	}
	if (Out.IsEmpty() && !LocalAddr.IsEmpty()) Out.Add(LocalAddr);
	return Out;
}

bool UDISession::IsHosting() const
{
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	return World && World->GetNetMode() == NM_ListenServer;
}

FString UDISession::InternetAddress() const
{
	return Router ? Router->PublicAddress() : FString();
}

TArray<FString> UDISession::JoinInstructions() const
{
	TArray<FString> Lines;
	if (!IsHosting()) return Lines;
	const int32 Port = GamePort();
	const FString PortText = Port == 7777 ? FString() : FString::Printf(TEXT(":%d"), Port);
	// Once the router has answered, the one address of this PC on its network; until then all of them.
	TArray<FString> Home = LocalAddresses();
	if (Router && !Router->HomeAddress().IsEmpty()) Home = { Router->HomeAddress() };
	Lines.Add(FString::Printf(TEXT("Friends on your home network join with:  %s%s"),
		Home.IsEmpty() ? TEXT("this PC's address") : *FString::Join(Home, *(PortText + TEXT("  or  "))), *PortText));
	const FString Public = InternetAddress();
	switch (Router ? Router->GetState() : FDIRouter::EState::Off)
	{
	case FDIRouter::EState::Checking:
		Lines.Add(TEXT("Checking whether friends over the internet can reach you..."));
		break;
	case FDIRouter::EState::Open:
		Lines.Add(FString::Printf(TEXT("Your router opened port %d for the game, so friends over the internet join with:  %s%s"), Port,
			Public.IsEmpty() ? TEXT("your public address (finding it...)") : *Public, Public.IsEmpty() ? TEXT("") : *PortText));
		break;
	case FDIRouter::EState::Closed:
		Lines.Add(FString::Printf(TEXT("Your router didn't open the port by itself (%s)."), *Router->Problem()));
		Lines.Add(FString::Printf(TEXT("For friends over the internet, forward UDP port %d on your router to %s; they then join with:  %s%s"), Port,
			Home.IsEmpty() ? TEXT("this PC") : *Home[0], Public.IsEmpty() ? TEXT("your public address") : *Public,
			Public.IsEmpty() ? TEXT("") : *PortText));
		break;
	default:
		if (Router && !Router->Problem().IsEmpty())
			Lines.Add(FString::Printf(TEXT("Not opening your router's port (%s): for friends over the internet, forward UDP port %d to %s by hand."),
				*Router->Problem(), Port, Home.IsEmpty() ? TEXT("this PC") : *Home[0]));
		break;
	}
	if (!FriendCode.IsEmpty()) Lines.Add(FString::Printf(TEXT("Or from anywhere, with the friend code:  %s"), *FriendCode));
	if (DINetVersion::Round() > 0) Lines.Add(FString::Printf(TEXT("Friends need the same build as you: %s"), *DINetVersion::BuildName()));
	return Lines;
}

void UDISession::OnNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type Failure, const FString& Error)
{
	(void)NetDriver;
	const bool bHost = World && World->GetNetMode() == NM_ListenServer;
	if (Failure == ENetworkFailure::NetDriverListenFailure)
		Status = FString::Printf(TEXT("Couldn't host: port %d is in use (is another copy of the game hosting?)"), GamePort());
	else if (Failure == ENetworkFailure::ConnectionTimeout)
		Status = bHost ? FString() : FString(TEXT("The host stopped answering (timed out)"));
	else if (!bHost && (Failure == ENetworkFailure::OutdatedClient || Failure == ENetworkFailure::OutdatedServer))
		Status = FString::Printf(TEXT("Couldn't join: the host's game is a different build from yours (yours is %s). Both of you need the same build."),
			*DINetVersion::BuildName());
	else if (!bHost)
		Status = FString(TEXT("Lost the connection to the host")) + (Error.IsEmpty() ? FString() : FString(TEXT(": ")) + Error);
	UE_LOG(LogDeadIron, Warning, TEXT("Net: network failure %s: %s"), ENetworkFailure::ToString(Failure), *Error);
	// A player dropping out doesn't end the host's game.
	if (!bHost || Failure == ENetworkFailure::NetDriverListenFailure) LeaveSession();
}

void UDISession::OnTravelFailure(UWorld* World, ETravelFailure::Type Failure, const FString& Error)
{
	(void)World;
	Status = FString(TEXT("Couldn't join: ")) + (Error.IsEmpty() ? FString(ETravelFailure::ToString(Failure)) : Error);
	UE_LOG(LogDeadIron, Warning, TEXT("Net: travel failure %s: %s"), ETravelFailure::ToString(Failure), *Error);
	LeaveSession();
}
