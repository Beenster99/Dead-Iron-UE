using System.IO;
using UnrealBuildTool;

// The one game module. Folder layout and who owns what: Docs/LAYOUT.md.
public class DeadIron : ModuleRules
{
	public DeadIron(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Sim/ is plain C++ shared with the standalone SimTest build: keep its files apart (no unity
		// build), so a missing include shows up here as it would in SimTest.
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "Json", "ImageCore",
			// Vehicle/DITruckPhysics: the trucks' bodies are Chaos bodies, stepped in the solver's substeps.
			"PhysicsCore", "Chaos",
			// Net/: sessions through the online subsystem (Null for LAN, EOS for friend codes), this
			// PC's addresses, and asking the router to open the port (UPnP over HTTP).
			"OnlineSubsystem", "OnlineSubsystemUtils", "Sockets", "Networking", "HTTP",
			// UI/: the title and pause menus: their keys and rows in Slate, drawn by CommonUI / UMG widgets (UI/Front).
			"Slate", "SlateCore", "ApplicationCore", "UMG", "CommonUI", "CommonInput",
			// World/ and Sim/Ground: the deforming ground near the trucks.
			"ProceduralMeshComponent",
			// (The Cable component drew the winch cable, ropes and leads until 2026-12-08: they are Physics/DIRope's
			// Chaos ropes now. Kept for anything that still draws one.)
			"CableComponent",
			// Physics/: loose things' physical materials (UPhysicalMaterial) and the Chaos ropes.
			"PhysicsCore",
			// Recovery/DIRecoverySound: its procedural sound's audio proxy (IAudioProxyDataFactory).
			"AudioExtensions",
			// Weather/DICloudGuard and DIWeatherFx read GRHIGlobals.
			"RHI",
			// Pad/DIPlayStationPad: a DualSense or DualShock 4 read as a game input device.
			"InputDevice",
			// Mud/DIMudSubsystem (ENQUEUE_RENDER_COMMAND) and Ground/DIGroundLookTest (FlushRenderingCommands).
			"RenderCore",
			// UI/DILoadingScreen: the splash during a map's load (the movie player) and while it warms up.
			"MoviePlayer",
			// Radio/DIDespatcher: the microphone for the CB's talk key (the AudioCapture plugin). AudioCaptureCore
			// is only the interface; the plugin's AudioCapture module brings Windows' capture (WASAPI) with it,
			// and FDIDespatchMic loads them before opening the mic (build 28: "No Audio Capture implementations").
			"AudioCaptureCore", "AudioCapture",
			// Weather/DIWeatherFx: the rain, splashes, snow and ground mist are Niagara GPU systems.
			"Niagara",
			// Water/DIWaterBodies: the sea, lochs and rivers are Unreal's Water plugin bodies (Docs/Water.md).
			"Water",
			// Game/DICameraFeel: the camera shakes' perlin-noise pattern (Unreal's EngineCameras plugin).
			"EngineCameras",
			// Cloth/DICloth: canvas as Chaos Cloth (the ChaosClothAsset plugin's component and asset), authored with
			// Dataflow graphs.
			"ChaosClothAsset", "ChaosClothAssetEngine", "DataflowCore", "DataflowEngine",
			// Fix/DIGranularNode: the granular engine (engine plan E2, Sim/TruckSound/Granular) as a MetaSound node of our own.
			"MetasoundGraphCore", "MetasoundFrontend", "SignalProcessing" });
		// (This module's own list of MetaSound nodes, registered in DeadIron.cpp's StartupModule.)
		PrivateDefinitions.AddRange(new string[] { "METASOUND_PLUGIN=DeadIron", "METASOUND_MODULE=DeadIron" });
		// Weather/DIWeatherNiagaraBuilder: builds those systems in the editor (Tools/ue_build_weather.py).
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "NiagaraEditor", "NiagaraShader", "NiagaraCore", "AssetRegistry", "MaterialEditor",
				// Cloth/DICloth: UDIClothTools stores a weight map on a cloth graph's WeightMap node (the editor's nodes).
				"ChaosClothAssetDataflowNodes", "DataflowNodes",
				// Map/DIPlantTools: our own plants built in the Procedural Vegetation Editor (its graphs are PCG graphs).
				"PCG", "PCGEditor", "AssetDefinition" });
		}
		// Pad/DIPlayStationPad reads the Sony pads through Windows' HID API.
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.AddRange(new string[] { "hid.lib", "setupapi.lib" });
		}
		// Subfolders include each other as "Net/X.h", "Sim/Vehicle/X.h" from the module root.
		PrivateIncludePaths.Add(ModuleDirectory);
		PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "Sim"));
	}
}
