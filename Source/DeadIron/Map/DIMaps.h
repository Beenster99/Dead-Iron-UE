// THE GAME'S MAPS (Docs/Map.md "Map packs"): every map is a pack, a folder with a map.json
// (DeadIronSim::MapPack). The shipped ones are under Data/Maps (the Saddell estate); the ones the map
// baker makes are under Saved/Maps. Whatever reads a map's data (the ground, the water, the trees, the
// ground plants, the job director) asks here for the current map's folder rather than naming one.
//
// Which map is current: the one whose level this world is (the estate's /Game/Maps/Estate). Every baked
// map is drawn in the one level /Game/Maps/Baked, so for that level it's the baked map chosen to play
// (SetBakedMap: the host's choice, or the map a joining player was sent).
#pragma once

#include "CoreMinimal.h"

struct FDIMapInfo
{
	FString Id;
	FString Name;
	FString About;
	FString Level;	 // /Game/Maps/Estate, or /Game/Maps/Baked for every baked map
	FString Dir;	 // the pack's folder, absolute
	bool bOffered = false;
	bool bBaked = false;
	uint32 Seed = 0;
	double Shorten = 1.0;
	TMap<FString, FString> Extra;	// named project-relative files ("landmarks")
	TArray<FString> Credits;
};

class FDIMaps
{
public:
	/** Every map pack on this PC that loads (the shipped ones first, by name), read once (Refresh to read again). */
	static const TArray<FDIMapInfo>& All();
	static void Refresh();
	static const FDIMapInfo* Find(const FString& Id);

	/** The map this world plays, or null (a test level that is no map). */
	static const FDIMapInfo* ForWorld(const UObject* WorldContext);
	/** The current map's folder, absolute: the estate's when the world is no map's (so the estate's tests keep working). */
	static FString DataDir(const UObject* WorldContext);
	/** A file in the current map's folder ("features.json", "Trees"), absolute. */
	static FString DataFile(const UObject* WorldContext, const FString& Rel);
	/** The current map's named extra file (map.json "extra"), absolute, or empty if it has none. */
	static FString ExtraFile(const UObject* WorldContext, const FString& Key);

	/** The baked map /Game/Maps/Baked draws (its id), set before travelling there. */
	static void SetBakedMap(const FString& Id);
	static const FString& BakedMap();

	/** The map as Start Solo / Host's choice and a save remember it: its level, and for a baked map the level with
	 *  "?DIMap=<id>" (the travel URL's option ForWorld reads back). */
	static FString ChoicePath(const FDIMapInfo& M);
	/** The URL option naming a baked map. */
	static const TCHAR* MapOption;
	/** A pack's fingerprint (MapPack::Fingerprint, worked out once per folder). */
	static FString FingerprintOf(const FDIMapInfo& M);
	/** The baked map here with this fingerprint: by its id, or fetched from a host under <id>-<fingerprint>. */
	static const FDIMapInfo* FindBaked(const FString& Id, const FString& Fingerprint);
	/** Removes a baked map's folder for good (never a shipped one). */
	static bool DeleteBaked(const FString& Id);

	/** Where shipped packs and baked packs live. */
	static FString ShippedRoot();
	static FString BakedRoot();
	static const TCHAR* EstateId;
};
