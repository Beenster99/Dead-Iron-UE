#include "Map/DIMaps.h"

#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Map/MapPack.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIMaps, Log, All);

const TCHAR* FDIMaps::EstateId = TEXT("estate");

namespace
{
TArray<FDIMapInfo>& Cache()
{
	static TArray<FDIMapInfo> Maps;
	return Maps;
}
bool& Read()
{
	static bool b = false;
	return b;
}
FString& Baked()
{
	static FString Id;
	return Id;
}

void ScanRoot(const FString& Root, bool bBakedRoot, TArray<FDIMapInfo>& Out)
{
	TArray<FString> Dirs;
	IFileManager::Get().FindFiles(Dirs, *(Root / TEXT("*")), false, true);
	Dirs.Sort();
	for (const FString& D : Dirs)
	{
		const FString Dir = FPaths::ConvertRelativePathToFull(Root / D);
		if (!FPaths::FileExists(Dir / TEXT("map.json"))) continue;   // the proving ground: a test map, not a pack
		DeadIronSim::MapPack P;
		std::string Err;
		if (!P.Load(TCHAR_TO_UTF8(*Dir), &Err))
		{
			UE_LOG(LogDIMaps, Warning, TEXT("The map in %s didn't load: %s"), *Dir, UTF8_TO_TCHAR(Err.c_str()));
			continue;
		}
		// A baked map only ever comes from Saved/Maps, and Saved/Maps only holds baked maps.
		if (P.Baked != bBakedRoot)
		{
			UE_LOG(LogDIMaps, Warning, TEXT("The map in %s is %s but is in %s: left out"), *Dir, P.Baked ? TEXT("baked") : TEXT("not baked"), *Root);
			continue;
		}
		FDIMapInfo M;
		M.Id = UTF8_TO_TCHAR(P.Id.c_str());
		M.Name = UTF8_TO_TCHAR(P.Name.c_str());
		M.About = UTF8_TO_TCHAR(P.About.c_str());
		M.Level = UTF8_TO_TCHAR(P.Level.c_str());
		M.Dir = Dir;
		M.bOffered = P.Offered;
		M.bBaked = P.Baked;
		M.Seed = P.Seed;
		M.Shorten = P.Shorten;
		for (const auto& KV : P.Extra) M.Extra.Add(UTF8_TO_TCHAR(KV.first.c_str()), UTF8_TO_TCHAR(KV.second.c_str()));
		for (const std::string& C : P.Credits) M.Credits.Add(UTF8_TO_TCHAR(C.c_str()));
		if (Out.ContainsByPredicate([&M](const FDIMapInfo& O) { return O.Id == M.Id; }))
		{
			UE_LOG(LogDIMaps, Warning, TEXT("Two maps are called %s: the second (%s) is left out"), *M.Id, *Dir);
			continue;
		}
		Out.Add(MoveTemp(M));
	}
}
} // namespace

FString FDIMaps::ShippedRoot() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Maps")); }
FString FDIMaps::BakedRoot() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Maps")); }

const TArray<FDIMapInfo>& FDIMaps::All()
{
	if (!Read()) Refresh();
	return Cache();
}

void FDIMaps::Refresh()
{
	TArray<FDIMapInfo> Out;
	ScanRoot(ShippedRoot(), false, Out);
	TArray<FDIMapInfo> Mine;
	ScanRoot(BakedRoot(), true, Mine);
	Mine.Sort([](const FDIMapInfo& A, const FDIMapInfo& B) { return A.Name < B.Name; });
	Out.Append(MoveTemp(Mine));
	Cache() = MoveTemp(Out);
	Read() = true;
	UE_LOG(LogDIMaps, Log, TEXT("[DeadIron] maps: %d (%s)"), Cache().Num(),
		*FString::JoinBy(Cache(), TEXT(", "), [](const FDIMapInfo& M) { return M.Id; }));
}

const FDIMapInfo* FDIMaps::Find(const FString& Id)
{
	return All().FindByPredicate([&Id](const FDIMapInfo& M) { return M.Id == Id; });
}

void FDIMaps::SetBakedMap(const FString& Id) { Baked() = Id; }

const TCHAR* FDIMaps::MapOption = TEXT("DIMap=");

FString FDIMaps::ChoicePath(const FDIMapInfo& M) { return M.bBaked ? M.Level + TEXT("?") + MapOption + M.Id : M.Level; }

FString FDIMaps::FingerprintOf(const FDIMapInfo& M)
{
	static TMap<FString, FString> Known;
	if (const FString* F = Known.Find(M.Dir)) return *F;
	return Known.Add(M.Dir, UTF8_TO_TCHAR(DeadIronSim::MapPack::Fingerprint(TCHAR_TO_UTF8(*M.Dir)).c_str()));
}

const FDIMapInfo* FDIMaps::FindBaked(const FString& Id, const FString& Fingerprint)
{
	for (const FDIMapInfo& M : All())
		if (M.bBaked && (M.Id == Id || M.Id.StartsWith(Id.Left(33) + TEXT("-"))) && FingerprintOf(M) == Fingerprint) return &M;
	return nullptr;
}

bool FDIMaps::DeleteBaked(const FString& Id)
{
	const FDIMapInfo* M = Find(Id);
	if (!M || !M->bBaked || !FPaths::IsUnderDirectory(M->Dir, BakedRoot())) return false;
	const bool bOk = IFileManager::Get().DeleteDirectory(*M->Dir, false, true);
	Refresh();
	return bOk;
}
const FString& FDIMaps::BakedMap() { return Baked(); }

const FDIMapInfo* FDIMaps::ForWorld(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	const FString Level = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	if (Level == UTF8_TO_TCHAR(DeadIronSim::MapPack::BakedLevel))
	{
		// The PC's check of the baked level (Tools/mapbaker/baked_test.ps1): -DIBakedTest=<id> draws any pack
		// there, the estate's included, so the run-time ground can be held up against the cooked one.
		FString Test;
		if (FParse::Value(FCommandLine::Get(), TEXT("DIBakedTest="), Test)) return Find(Test);
		// The map the travel URL names (Start Solo / Host / a loaded game: ChoicePath), else the one set last.
		const TCHAR* Named = World->URL.GetOption(MapOption, nullptr);
		const FDIMapInfo* M = Find(Named && *Named ? FString(Named) : BakedMap());
		return M && M->bBaked ? M : nullptr;
	}
	return All().FindByPredicate([&Level](const FDIMapInfo& M) { return !M.bBaked && M.Level == Level; });
}

FString FDIMaps::DataDir(const UObject* WorldContext)
{
	if (const FDIMapInfo* M = ForWorld(WorldContext)) return M->Dir;
	return ShippedRoot() / TEXT("Estate");
}

FString FDIMaps::DataFile(const UObject* WorldContext, const FString& Rel) { return DataDir(WorldContext) / Rel; }

FString FDIMaps::ExtraFile(const UObject* WorldContext, const FString& Key)
{
	const FDIMapInfo* M = ForWorld(WorldContext);
	if (!M) M = Find(EstateId);   // a test level that is no map: the estate's, as its ground is
	const FString* Rel = M ? M->Extra.Find(Key) : nullptr;
	return Rel && !Rel->IsEmpty() ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / *Rel) : FString();
}
