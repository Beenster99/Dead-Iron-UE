// Copyright Dead Iron. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DIPlantTools.generated.h"

/**
 * Editor helpers for building our own plants in the Procedural Vegetation Editor from Python
 * (Tools/map/ue_pve_larch.py, 16 Dec 2026). PVE's graph and its nodes' settings (the grower's,
 * gravity's, export's) are structs Python can't reach, so these read and write them by property
 * path as text, and run a PVE graph to the end so its Export nodes write their meshes: the
 * same graph and nodes the editor's own Generate runs. Editor only: in a game they do nothing.
 */
UCLASS()
class UDIPlantTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** A PVE asset's graph (its private Graph). */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static UObject* VegetationGraph(UObject* Vegetation);

	/** A PCG graph's nodes' settings, and each node's name (same order). */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static TArray<UObject*> GraphNodeSettings(UObject* Graph, TArray<FString>& NodeNames);

	/** A property by path ("GrowerParams.Phyllotaxy.AxilAngle"; an array element as "Name[2]"), as text; empty if none. */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static FString GetPropertyText(UObject* Object, const FString& Path);

	/** Set a property by path from text (as the editor's copy and paste takes it). False if the path or text was wrong. */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static bool SetPropertyText(UObject* Object, const FString& Path, const FString& Value);

	/** Every property of an object (or of the struct at Path), one "path = text" line each, nested structs opened. */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static TArray<FString> ListProperties(UObject* Object, const FString& Path, int32 MaxDepth = 4);

	/** Open an asset's editor and run one of its toolbar commands by its context and name ("PVPCGEditor", "Export"),
	 *  as its button would. False if there's no such editor or command. */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static bool RunAssetEditorCommand(UObject* Asset, const FString& Context, const FString& Command);

	/** In a PCG graph's editor (the Procedural Vegetation Editor's is one), select the node with this name as
	 *  the graph editor's own click would: PVE then computes and shows that node, and its Export takes the
	 *  selected output. False if the editor isn't open or has no such node. */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static bool SelectGraphNode(UObject* Asset, const FString& NodeName);

	/** Close an asset's editors. */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static void CloseAssetEditors(UObject* Asset);

	/** For the next Seconds, answer each dialog that opens by pressing its first button whose label is one of
	 *  Labels (PVE's Export asks for "Export" in a dialog of its own). How many were pressed so far. */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static int32 AnswerDialogs(const TArray<FString>& Labels, float Seconds);

	/** Run a PVE asset's graph to the end (its Export nodes write their meshes). True if it finished in time. */
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Plants")
	static bool RunVegetationGraph(UObject* Vegetation, float TimeoutSeconds = 600.f);
};
