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
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "Json",
			// Net/: sessions through the online subsystem (Null for LAN, EOS for friend codes), this
			// PC's addresses, and asking the router to open the port (UPnP over HTTP).
			"OnlineSubsystem", "OnlineSubsystemUtils", "Sockets", "Networking", "HTTP",
			// UI/: the title and pause menus are Slate.
			"Slate", "SlateCore", "ApplicationCore", "UMG",
			// World/ and Sim/Ground: the deforming ground near the trucks.
			"ProceduralMeshComponent",
			// Recovery/: the winch cable and the kinetic rope are drawn with the Cable component.
			"CableComponent",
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
			// Radio/DIDespatcher: the microphone for the CB's talk key (the AudioCapture plugin).
			"AudioCaptureCore" });
		// Pad/DIPlayStationPad reads the Sony pads through Windows' HID API.
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			// Radio/DIDespatcher: AudioCaptureCore is only the interface; the microphone itself is a platform
			// module that registers itself when loaded. Build 28 logged "No Audio Capture implementations
			// found": link Windows' one in (whichever this engine has) and FDIDespatcher loads it.
			foreach (string Impl in new string[] { "AudioCaptureWasapi", "AudioCaptureRtAudio" })
			{
				if (Directory.Exists(Path.Combine(EngineDirectory, "Source", "Runtime", "AudioCaptureImplementations", "Windows", Impl)) ||
					Directory.Exists(Path.Combine(EngineDirectory, "Source", "Runtime", "AudioCaptureImplementations", Impl)) ||
					Directory.Exists(Path.Combine(EngineDirectory, "Plugins", "Runtime", "AudioCapture", "Source", Impl)))
				{
					PrivateDependencyModuleNames.Add(Impl);
					PublicDefinitions.Add("DI_AUDIO_CAPTURE_MODULE=TEXT(\"" + Impl + "\")");
					break;
				}
			}
			PublicSystemLibraries.AddRange(new string[] { "hid.lib", "setupapi.lib" });
		}
		// Subfolders include each other as "Net/X.h", "Sim/Vehicle/X.h" from the module root.
		PrivateIncludePaths.Add(ModuleDirectory);
		PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "Sim"));
	}
}
