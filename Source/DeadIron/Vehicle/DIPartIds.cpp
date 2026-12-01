#include "Vehicle/DIPartIds.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace DIPartIdsDetail
{
// Every id in every vehicle.json, keyed without case (an FString key's hash and compare ignore case).
TMap<FString, FString> Build()
{
	TMap<FString, FString> Ids;
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Vehicles"));
	TArray<FString> Kinds;
	IFileManager::Get().FindFiles(Kinds, *(Root / TEXT("*")), false, true);
	for (const FString& Kind : Kinds)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(Root / Kind / TEXT("vehicle.json")))) continue;
		TSharedPtr<FJsonObject> J;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J) continue;
		FString K;
		if (J->TryGetStringField(TEXT("kind"), K)) Ids.Add(K, K);
		const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
		if (!J->TryGetArrayField(TEXT("parts"), Parts)) continue;
		for (const TSharedPtr<FJsonValue>& V : *Parts)
		{
			const TSharedPtr<FJsonObject> P = V.IsValid() ? V->AsObject() : nullptr;
			FString Id;
			if (P && P->TryGetStringField(TEXT("id"), Id) && !Id.IsEmpty()) Ids.Add(Id, Id);
		}
	}
	return Ids;
}

const TMap<FString, FString>& Ids()
{
	static const TMap<FString, FString> Made = Build();
	return Made;
}
} // namespace DIPartIdsDetail

namespace DIPartIds
{
FString Canon(FName Id)
{
	if (Id.IsNone()) return FString();
	const FString S = Id.ToString();
	const FString* C = DIPartIdsDetail::Ids().Find(S);
	return C ? *C : S;
}

std::string Std(FName Id) { return Id.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Canon(Id))); }
}
