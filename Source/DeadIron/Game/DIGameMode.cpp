#include "Game/DIGameMode.h"

#include "Avatar/DIAvatarTest.h"
#include "DeadIron.h"
#include "Game/DIAutoTest.h"
#include "Game/DICharacter.h"
#include "Game/DIPlayerController.h"
#include "Game/DIPlayerState.h"
#include "Game/DISpawnTest.h"
#include "Game/DIStartTest.h"
#include "Vehicle/DIBayTest.h"
#include "Hoist/DIHoistTest.h"
#include "Pad/DIPadTest.h"
#include "Repair/DIRepairTest.h"
#include "Game/DITitlePawn.h"
#include "Net/DISession.h"
#include "UI/DIHUD.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

ADIGameMode::ADIGameMode()
{
	DefaultPawnClass = ADICharacter::StaticClass();
	PlayerControllerClass = ADIPlayerController::StaticClass();
	PlayerStateClass = ADIPlayerState::StaticClass();
	HUDClass = ADIHUD::StaticClass();
	// The host moving everyone to another map keeps them connected.
	bUseSeamlessTravel = true;
}

void ADIGameMode::BeginPlay()
{
	Super::BeginPlay();
	// Engine warnings in red over the game are for developers: off unless -DIScreenMessages.
	if (!FParse::Param(FCommandLine::Get(), TEXT("DIScreenMessages"))) GAreScreenMessagesEnabled = false;
	// Hosting: tell the network (the title's LAN list) there's a game to join, and open the router.
	if (GetNetMode() == NM_ListenServer)
		if (UDISession* Session = UDISession::Get(this)) Session->AdvertiseHostedGame();
	ADIAutoTest::StartIfAsked(GetWorld());
	ADISpawnTest::StartIfAsked(GetWorld(), ShowsTitle());
	ADIStartTest::StartIfAsked(GetWorld(), ShowsTitle());
	// The overhead hoist's check (Hoist/DIHoistTest.h) plays straight away.
	ADIHoistTest::StartIfAsked(GetWorld());
	// Dent and bend repair's check (Repair/DIRepairTest.h).
	ADIRepairTest::StartIfAsked(GetWorld());
	ADIPadTest::StartIfAsked(GetWorld(), ShowsTitle());
	// The player body's check (Avatar/DIAvatarTest.h).
	ADIAvatarTest::StartIfAsked(GetWorld());
	// The lamps, the engine bay and towing (Vehicle/DIBayTest.h).
	ADIBayTest::StartIfAsked(GetWorld());
}

bool ADIGameMode::ShowsTitle() const
{
	if (GetNetMode() != NM_Standalone) return false;
	if (UGameplayStatics::HasOption(OptionsString, UDISession::PlayOption)) return false;
	if (FParse::Param(FCommandLine::Get(), TEXT("DITitle"))) return true;
	// The spawn check starts at the title too, and plays from it as a player does (Game/DISpawnTest.h).
	if (FParse::Param(FCommandLine::Get(), TEXT("DISpawnTest"))) return true;
	// So does the start-and-drive check (Game/DIStartTest.h).
	if (FParse::Param(FCommandLine::Get(), TEXT("DIStartTest"))) return true;
	// And the axle stand check, which is the same player (Game/DIStartTest.h).
	if (FParse::Param(FCommandLine::Get(), TEXT("DIStandTest"))) return true;
	// So does the controller check, which works the title with the pad (Pad/DIPadTest.h).
	if (FParse::Param(FCommandLine::Get(), TEXT("DIPadTest"))) return true;
	// The loading check starts the game as a player does, at the title (UI/DILoadingScreen.h).
	if (FParse::Param(FCommandLine::Get(), TEXT("DILoadTest"))) return true;
	// The menus' hands-off check (UI/DIMenus.h) starts at the title.
	{
		FString Steps;
		if (FParse::Value(FCommandLine::Get(), TEXT("DITitleTest="), Steps)) return true;
	}
	// Play-in-editor goes straight to playing.
	if (GetWorld() && GetWorld()->IsPlayInEditor()) return false;
	// An automated run (-DIPerf and the like) goes straight to playing too.
	return !UDISession::IsTestRun();
}

UClass* ADIGameMode::GetDefaultPawnClassForController_Implementation(AController* InController)
{
	if (ShowsTitle() && InController && InController->IsLocalController()) return ADITitlePawn::StaticClass();
	return Super::GetDefaultPawnClassForController_Implementation(InController);
}

FString ADIGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId,
	const FString& Options, const FString& Portal)
{
	const FString Error = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	const FString Name = UGameplayStatics::ParseOption(Options, TEXT("DIName"));
	if (NewPlayerController && !Name.IsEmpty()) ChangeName(NewPlayerController, UniqueName(NewPlayerController, Name.Left(20)), false);
	const FString Colour = UGameplayStatics::ParseOption(Options, TEXT("DIColour"));
	if (NewPlayerController && !Colour.IsEmpty()) AskedColour.Add(NewPlayerController, FCString::Atoi(*Colour));
	return Error;
}

FString ADIGameMode::UniqueName(const AController* For, const FString& Want)
{
	const UWorld* World = For ? For->GetWorld() : nullptr;
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	if (!GS) return Want;
	auto Taken = [GS, For](const FString& Name) {
		for (const APlayerState* PS : GS->PlayerArray)
			if (PS && PS->GetOwner() != For && PS->GetPlayerName().Equals(Name, ESearchCase::IgnoreCase)) return true;
		return false;
	};
	if (!Taken(Want)) return Want;
	for (int32 N = 2; N < 100; ++N)
	{
		const FString Next = FString::Printf(TEXT("%s %d"), *Want.Left(17), N);
		if (!Taken(Next)) return Next;
	}
	return Want;
}

void ADIGameMode::PostLogin(APlayerController* NewPlayer)
{
	if (ADIPlayerState* PS = NewPlayer ? NewPlayer->GetPlayerState<ADIPlayerState>() : nullptr)
	{
		int32 Asked = -1;
		AskedColour.RemoveAndCopyValue(NewPlayer, Asked);
		PS->SetColourIndex(Asked >= 0 ? Asked : NextColour++);
	}
	Super::PostLogin(NewPlayer);
	if (GetNetMode() == NM_Standalone) return;
	const APlayerState* PS = NewPlayer ? NewPlayer->PlayerState : nullptr;
	UE_LOG(LogDeadIron, Log, TEXT("Net: %s joined (%d in the game)"), PS ? *PS->GetPlayerName() : TEXT("someone"),
		GameState ? GameState->PlayerArray.Num() : 0);
}

void ADIGameMode::Logout(AController* Exiting)
{
	const APlayerState* PS = Exiting ? Exiting->PlayerState : nullptr;
	if (GetNetMode() != NM_Standalone)
		{ UE_LOG(LogDeadIron, Log, TEXT("Net: %s left"), PS ? *PS->GetPlayerName() : TEXT("someone")); }
	Super::Logout(Exiting);
}

bool ADIGameMode::ShouldSpawnAtStartSpot(AController* Player)
{
	const APlayerStart* Spot = Player ? Cast<APlayerStart>(Player->StartSpot.Get()) : nullptr;
	const bool bTitleSpot = Spot && Spot->PlayerStartTag == FName(TEXT("Title"));
	const bool bTitle = ShowsTitle() && Player && Player->IsLocalController();
	if (Spot && bTitleSpot != bTitle) return false;
	return Super::ShouldSpawnAtStartSpot(Player);
}

AActor* ADIGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	// The yard has several starts side by side: each player the first free one, so nobody spawns
	// inside anybody else. The title's camera uses the one tagged "Title" if there is one.
	UWorld* World = GetWorld();
	if (!World) return Super::ChoosePlayerStart_Implementation(Player);
	const bool bTitle = ShowsTitle() && Player && Player->IsLocalController();
	TArray<APlayerStart*> Starts;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		const bool bTitleStart = It->PlayerStartTag == FName(TEXT("Title"));
		if (bTitle == bTitleStart) Starts.Add(*It);
	}
	if (Starts.IsEmpty()) return Super::ChoosePlayerStart_Implementation(Player);
	Starts.Sort([](const APlayerStart& A, const APlayerStart& B) { return A.GetName() < B.GetName(); });
	for (APlayerStart* Start : Starts)
	{
		bool bFree = true;
		for (TActorIterator<APawn> P(World); P && bFree; ++P)
			if (P->GetController() != Player && FVector::DistSquared(P->GetActorLocation(), Start->GetActorLocation()) < FMath::Square(100.f)) bFree = false;
		if (bFree) return Start;
	}
	return Starts[FMath::RandRange(0, Starts.Num() - 1)];
}
