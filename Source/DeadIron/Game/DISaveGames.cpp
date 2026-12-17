#include "Game/DISaveGames.h"
#include "Contracts/DIContractSubsystem.h"
#include "Map/DIMaps.h"

#include "DeadIron.h"
#include "Front/FrontRules.h"
#include "Game/DISettings.h"
#include "Game/DITitlePawn.h"
#include "Net/DINetVersion.h"
#include "Net/DISession.h"
#include "Weather/DIWeather.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace DISaveGamesDetail
{
struct FSection
{
	UDISaveGames::FSaveFn Save;
	UDISaveGames::FLoadFn Load;
};
TMap<FString, FSection>& Sections()
{
	static TMap<FString, FSection> S;
	return S;
}
constexpr double AutosaveSeconds = 300.0;

FString InGameWhenOf(const ADIWeather* Wx)
{
	if (!Wx) return FString();
	const DeadIronSim::FEstateCalendar& C = DeadIronSim::EstateCalendar();
	const DeadIronSim::FEstateClock Clock = Wx->GetClock();
	return FString::Printf(TEXT("%s, %s"), UTF8_TO_TCHAR(DeadIronFront::DateText(Clock.Year(C), Clock.DayOfYear(C)).c_str()),
		UTF8_TO_TCHAR(DeadIronFront::ClockText(Clock.Clock(C)).c_str()));
}
} // namespace DISaveGamesDetail

using namespace DISaveGamesDetail;

UDISaveGames* UDISaveGames::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UDISaveGames>() : nullptr;
}

FString UDISaveGames::SlotBase()
{
	// A test run's games are its own, never the player's.
	return FDISettings::IsMenuTest() ? FString(TEXT("DITest")) : FString(TEXT("DeadIron"));
}

FString UDISaveGames::SlotFor(int32 N)
{
	return FString::Printf(TEXT("%s_%d"), *SlotBase(), N);
}

TArray<UDISaveGames::FSaved> UDISaveGames::SavedGames()
{
	TArray<FSaved> Out;
	TArray<FString> Files;
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("SaveGames");
	IFileManager::Get().FindFiles(Files, *(Dir / (SlotBase() + TEXT("_*.sav"))), true, false);
	for (const FString& File : Files)
	{
		const FString SlotName = FPaths::GetBaseFilename(File);
		int32 N = 0;
		if (!LexTryParseString(N, *SlotName.RightChop(SlotBase().Len() + 1)) || N <= 0) continue;
		FSaved S;
		S.Slot = SlotName;
		S.Number = N;
		S.SavedUtc = IFileManager::Get().GetTimeStamp(*(Dir / File));
		if (const UDISaveGame* G = Cast<UDISaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			S.Map = G->Map;
			S.InGameWhen = G->InGameWhen;
			S.PlayedSeconds = G->PlayedSeconds;
			if (G->SavedUtc.GetTicks() > 0) S.SavedUtc = G->SavedUtc;
		}
		else S.bReadable = false;
		Out.Add(S);
	}
	Out.Sort([](const FSaved& A, const FSaved& B) { return A.SavedUtc > B.SavedUtc; });
	return Out;
}

int32 UDISaveGames::NextNumber()
{
	std::vector<int> InUse;
	for (const FSaved& S : SavedGames()) InUse.push_back(S.Number);
	return DeadIronFront::NextGameNumber(InUse);
}

bool UDISaveGames::Delete(const FString& InSlot)
{
	const bool bOk = UGameplayStatics::DeleteGameInSlot(InSlot, 0);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: deleted %s: %s"), *InSlot, bOk ? TEXT("yes") : TEXT("no"));
	return bOk;
}

void UDISaveGames::RegisterSection(const FString& Key, FSaveFn Save, FLoadFn Load)
{
	Sections().Add(Key, FSection{MoveTemp(Save), MoveTemp(Load)});
}

void UDISaveGames::UseNewGame()
{
	Number = NextNumber();
	Slot = SlotFor(Number);
	bPendingNew = true;
	PendingLoad.Reset();
	PlayedBefore = PlayedHere = SinceSave = 0.0;
	AppliedIn.Reset();
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: new game, Game %d (slot %s)"), Number, *Slot);
}

void UDISaveGames::UseSaved(const FString& InSlot)
{
	UDISaveGame* G = Cast<UDISaveGame>(UGameplayStatics::LoadGameFromSlot(InSlot, 0));
	bPendingNew = false;
	AppliedIn.Reset();
	if (!G)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] saves: %s couldn't be read: starting it new"), *InSlot);
		Slot = InSlot;
		bPendingNew = true;
		return;
	}
	Slot = InSlot;
	Number = G->Number;
	PendingLoad.Reset(G);
	PlayedBefore = G->PlayedSeconds;
	PlayedHere = SinceSave = 0.0;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: loading Game %d (slot %s, map %s, %s)"), Number, *Slot, *G->Map, *G->InGameWhen);
}

FString UDISaveGames::MapOf(const FString& InSlot) const
{
	const UDISaveGame* G = Cast<UDISaveGame>(UGameplayStatics::LoadGameFromSlot(InSlot, 0));
	return G ? G->Map : FString();
}

void UDISaveGames::EndGame()
{
	Slot.Reset();
	bPendingNew = false;
	PendingLoad.Reset();
	AppliedIn.Reset();
}

bool UDISaveGames::Hosting(UWorld*& World) const
{
	World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_Client || Slot.IsEmpty()) return false;
	// In a game (not the title's camera).
	const APlayerController* PC = World->GetFirstPlayerController();
	return PC && PC->GetPawn() && !Cast<ADITitlePawn>(PC->GetPawn());
}

bool UDISaveGames::SaveNow(const TCHAR* Why)
{
	UWorld* World = nullptr;
	if (!Hosting(World) || PendingLoad.IsValid() || bPendingNew) return false;
	UDISaveGame* G = Cast<UDISaveGame>(UGameplayStatics::CreateSaveGameObject(UDISaveGame::StaticClass()));
	G->Number = Number;
	G->Map = UWorld::RemovePIEPrefix(World->GetPackage()->GetName());
	// A baked map: which one, as Start Solo's choice names it (the level is the same for every baked map).
	if (const FDIMapInfo* M = FDIMaps::ForWorld(World))
		if (M->bBaked) G->Map = FDIMaps::ChoicePath(*M);
	G->SavedUtc = FDateTime::UtcNow();
	G->PlayedSeconds = PlayedBefore + PlayedHere;
	G->Build = DINetVersion::BuildName();
	G->WeatherPreset = FDISettings::Get().Weather;
	if (const ADIWeather* Wx = ADIWeather::Get(World))
	{
		const DeadIronSim::FWeatherState& W = Wx->GetState();
		G->bHasWeather = true;
		G->Hours = W.Hours;
		G->Difficulty = (uint8)W.Difficulty;
		G->Rng = (int64)W.Rng;
		for (const DeadIronSim::FSpell& S : W.Spells)
		{
			FDISavedSpell& Out = G->Spells.AddDefaulted_GetRef();
			Out.Kind = (uint8)S.Kind;
			Out.From = S.From;
			Out.To = S.To;
		}
		G->Open = W.Open;
		G->Forest = W.Forest;
		G->Flood = W.Flood;
		G->Snow.Reset();
		for (double D : W.Snow) G->Snow.Add(D);
		G->Slush = W.Slush;
		G->Ice = W.Ice;
		G->Chill = W.Chill;
		G->Frost.Reset();
		for (double F : W.Frost) G->Frost.Add(F);
		G->TimeScale = Wx->GetTimeScale();
		G->WeatherSource = W.Source;
		G->RecordYear = W.RecordYear;
		G->InGameWhen = InGameWhenOf(Wx);
	}
	for (TPair<FString, FSection>& S : Sections())
		if (S.Value.Save)
		{
			FDISavedSection& Out = G->Sections.Add(S.Key);
			S.Value.Save(World, Out.Bytes);
		}
	const bool bOk = UGameplayStatics::SaveGameToSlot(G, Slot, 0);
	SinceSave = 0.0;
	const FDateTime Now = FDateTime::Now();
	LastSaveNote = bOk ? FString::Printf(TEXT("Saved Game %d at %02d:%02d"), Number, Now.GetHour(), Now.GetMinute())
					   : FString::Printf(TEXT("Game %d could not be saved"), Number);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: %s (%s): slot %s, map %s, %s, %d sections, %s"), bOk ? TEXT("saved") : TEXT("SAVE FAILED"), Why,
		*Slot, *G->Map, *G->InGameWhen, G->Sections.Num(), G->bHasWeather ? TEXT("with the weather") : TEXT("no weather in this level"));
	return bOk;
}

void UDISaveGames::ApplyPending(UWorld* World)
{
	ADIWeather* Wx = ADIWeather::Get(World);
	// (A level with no weather at all: after ten seconds, on without it.)
	if ((!Wx || !Wx->HasActorBegunPlay()) && WaitedForWeather < 10.0) return;
	if (Wx && !Wx->HasActorBegunPlay()) Wx = nullptr;
	AppliedIn = World;
	WaitedForWeather = 0.0;
	if (bPendingNew)
	{
		bPendingNew = false;
		FDISettings::Get().ApplyGameplay(Wx, FDISettings::All);
		// The Economy setting's level, start money and start Scout (Contracts/DIContractSubsystem).
		if (UDIContractSubsystem* Con = UDIContractSubsystem::Get(World))
		{
			const APlayerController* PC = World->GetFirstPlayerController();
			Con->HostBeginNewGame(PC ? PC->GetPawn() : nullptr);
		}
		SaveNow(TEXT("new game"));
		return;
	}
	UDISaveGame* G = PendingLoad.Get();
	if (!G) return;
	PendingLoad.Reset();
	if (G->bHasWeather && Wx)
	{
		DeadIronSim::FWeatherState W;
		W.Hours = G->Hours;
		W.Difficulty = (DeadIronSim::EWeatherDifficulty)FMath::Min<uint8>(G->Difficulty, (uint8)DeadIronSim::EWeatherDifficulty::Count - 1);
		W.Rng = (uint32)G->Rng;
		for (const FDISavedSpell& S : G->Spells)
		{
			DeadIronSim::FSpell Spell;
			Spell.Kind = (DeadIronSim::EWeatherKind)FMath::Min<uint8>(S.Kind, (uint8)DeadIronSim::EWeatherKind::Count - 1);
			Spell.From = S.From;
			Spell.To = S.To;
			W.Spells.push_back(Spell);
		}
		W.Open = G->Open;
		W.Forest = G->Forest;
		W.Flood = G->Flood;
		for (int32 I = 0; I < G->Snow.Num() && I < 5; ++I) W.Snow[I] = G->Snow[I];
		W.Slush = G->Slush;
		W.Ice = G->Ice;
		W.Chill = G->Chill;
		for (int32 I = 0; I < G->Frost.Num() && I < 5; ++I) W.Frost[I] = G->Frost[I];
		W.Source = FMath::Clamp(G->WeatherSource, 0, 2);
		W.RecordYear = G->RecordYear;
		Wx->RestoreState(W, G->TimeScale);
	}
	// (The trucks first: the other sections key theirs by truck name and wait for a truck of that name.)
	static const FString TrucksKey(TEXT("trucks"));
	if (const FDISavedSection* Trucks = G->Sections.Find(TrucksKey))
		if (const FSection* Own = Sections().Find(TrucksKey))
			if (Own->Load) Own->Load(World, Trucks->Bytes);
	for (const TPair<FString, FDISavedSection>& S : G->Sections)
		if (S.Key != TrucksKey)
			if (const FSection* Own = Sections().Find(S.Key))
				if (Own->Load) Own->Load(World, S.Value.Bytes);
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] saves: loaded Game %d: %s, %d sections"), Number, *InGameWhenOf(Wx), G->Sections.Num());
}

void UDISaveGames::Tick(float DeltaTime)
{
	UWorld* World = nullptr;
	if (!Hosting(World)) return;
	if (AppliedIn.Get() != World)
	{
		WaitedForWeather += DeltaTime;
		ApplyPending(World);
		if (AppliedIn.Get() != World) return;   // (the weather isn't up yet)
	}
	PlayedHere += DeltaTime;
	SinceSave += DeltaTime;
	if (SinceSave >= AutosaveSeconds) SaveNow(TEXT("every five minutes"));
}
