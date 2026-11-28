#include "Net/DINetVersion.h"

#include "DeadIron.h"

#include "Dom/JsonObject.h"
#include "Misc/App.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/NetworkVersion.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
int32 GBuildRound = 0;
FString GBuildCommit;
FString GBuildVersion;
bool GBuildRead = false;

void ReadBuild()
{
	if (GBuildRead) return;
	GBuildRead = true;
	// {"version": "0.1.0", "round": 1, "commit": "40635ad...", "built": "2026-11-28 19:46"}, written by
	// Tools/release/package.ps1 (Docs/Releases.md). A dev build without it takes its version from VERSION.
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), TEXT("VERSION"))))
		GBuildVersion = Text.TrimStartAndEnd();
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/build.json")))) return;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
	Root->TryGetNumberField(TEXT("round"), GBuildRound);
	Root->TryGetStringField(TEXT("commit"), GBuildCommit);
	FString Version;
	if (Root->TryGetStringField(TEXT("version"), Version) && !Version.IsEmpty()) GBuildVersion = Version;
	GBuildCommit = GBuildCommit.Left(7);
}
} // namespace

int32 DINetVersion::Round()
{
	ReadBuild();
	return GBuildRound;
}

FString DINetVersion::Version()
{
	ReadBuild();
	return GBuildVersion;
}

FString DINetVersion::BuildName()
{
	ReadBuild();
	if (GBuildRound > 0)
		return GBuildVersion.IsEmpty() ? FString::Printf(TEXT("Build %d"), GBuildRound)
									   : FString::Printf(TEXT("Version %s (build %d)"), *GBuildVersion, GBuildRound);
	const FString Dev = GBuildCommit.IsEmpty() ? FString(TEXT("a dev build")) : FString::Printf(TEXT("dev build %s"), *GBuildCommit);
	return GBuildVersion.IsEmpty() ? Dev : FString::Printf(TEXT("Version %s, %s"), *GBuildVersion, *Dev);
}

void DINetVersion::Install()
{
	ReadBuild();
	if (GBuildRound <= 0 && GBuildCommit.IsEmpty())
	{
		UE_LOG(LogDeadIron, Log, TEXT("Net: no Data/build.json: Unreal's own network version (any copy of this dev build can join)"));
		return;
	}
	// Unreal's own parts of the check (the engine's network changelist and the project's name), and the build.
	const FString Key = FString::Printf(TEXT("%s|%u|%s|%d|%s"), FApp::GetProjectName(), FNetworkVersion::GetNetworkCompatibleChangelist(), *GBuildVersion,
		GBuildRound, *GBuildCommit);
	const uint32 Version = FCrc::StrCrc32(*Key);
	FNetworkVersion::GetLocalNetworkVersionOverride.BindLambda([Version]() { return Version; });
	FNetworkVersion::InvalidateNetworkChecksum();
	UE_LOG(LogDeadIron, Log, TEXT("Net: network version %u (%s, commit %s): only the same build can join"), Version, *BuildName(),
		GBuildCommit.IsEmpty() ? TEXT("none") : *GBuildCommit);
}
