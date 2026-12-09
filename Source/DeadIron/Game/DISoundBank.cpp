#include "Game/DISoundBank.h"

#include "DeadIron.h"
#include "Dom/JsonObject.h"
#include "Fix/DIEngineAudio.h"
#include "Game/DISoundReach.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundBase.h"

namespace DISoundBank
{
namespace
{
struct FEntry
{
	TArray<TWeakObjectPtr<USoundBase>> Takes;
	float Gain = 1.f;
	float Pitch = 0.05f;   // each play's pitch, 1 give or take this
	DeadIronSim::EReach Reach = DeadIronSim::EReach::Hand;
	int32 Last = -1;
};

DeadIronSim::EReach ReachNamed(const FString& S)
{
	for (int32 i = 0; i < int32(DeadIronSim::EReach::Count); ++i)
		if (S.Equals(UTF8_TO_TCHAR(DeadIronSim::ReachName(DeadIronSim::EReach(i))), ESearchCase::IgnoreCase)) return DeadIronSim::EReach(i);
	return DeadIronSim::EReach::Hand;
}

TSharedPtr<FJsonObject> Settings()
{
	static TSharedPtr<FJsonObject> Root;
	static bool bRead = false;
	if (bRead) return Root;
	bRead = true;
	FString Text;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Workshop/soundscape.json"));
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] soundscape: no settings at %s (the recordings play at their own level)"), *Path);
	}
	return Root;
}

FEntry& EntryOf(const FString& Name)
{
	static TMap<FString, FEntry> Bank;
	if (FEntry* Found = Bank.Find(Name)) return *Found;
	FEntry& E = Bank.Add(Name);
	for (int32 k = 0; k < 32; ++k)
	{
		USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), FString::Printf(TEXT("sc_%s_%d"), *Name, k));
		if (!S) break;
		E.Takes.Add(S);
	}
	const TSharedPtr<FJsonObject> Root = Settings();
	const TSharedPtr<FJsonObject>* Row = nullptr;
	if (Root && Root->TryGetObjectField(Name, Row) && Row && *Row)
	{
		double V = 0;
		if ((*Row)->TryGetNumberField(TEXT("gain"), V)) E.Gain = float(V);
		if ((*Row)->TryGetNumberField(TEXT("pitch"), V)) E.Pitch = float(V);
		FString R;
		if ((*Row)->TryGetStringField(TEXT("reach"), R)) E.Reach = ReachNamed(R);
	}
	return E;
}
} // namespace

bool Has(const FString& Name) { return EntryOf(Name).Takes.Num() > 0; }

bool Play(const UObject* Context, const FString& Name, const FVector& At, float Volume)
{
	if (!Context) return false;
	FEntry& E = EntryOf(Name);
	const int32 N = E.Takes.Num();
	if (N == 0) return false;
	int32 I = FMath::RandRange(0, N - 1);
	if (N > 1 && I == E.Last) I = (I + 1) % N;
	E.Last = I;
	USoundBase* S = E.Takes[I].Get();
	if (!S) return false;
	// (Every one of these is what a hand just did: never the voice Unreal drops when it runs short.)
	S->Priority = FMath::Max(S->Priority, 3.f);
	DISoundReach::PlayAt(Context, S, At, E.Reach, E.Gain * Volume, 1.f + FMath::FRandRange(-E.Pitch, E.Pitch));
	return true;
}
} // namespace DISoundBank
