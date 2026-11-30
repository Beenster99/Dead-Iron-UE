// The help's topics as the game reads them: every Data/Help/Topics/*.md through the plain C++ parser
// (Sim/Help/Help.h), the contents' section order (Data/Help/sections.txt), and each picture found on
// disk. Read again each time the help opens, so an edited topic shows without restarting. Docs/Help.md.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Help/Help.h"

class UTexture2D;

class FDIHelpLibrary
{
public:
	// The library, read now if its files changed since last time (or never read).
	static TSharedRef<FDIHelpLibrary> Get();
	// The library read afresh with one more topic made by the game, not a file: ExtraTopic is a whole topic
	// file's text ("What's wrong with her?", Sim/Fix/Diagnosis). Its links and search work like any topic's.
	// Not kept: each help screen that wants it makes its own.
	static TSharedRef<FDIHelpLibrary> With(const FString& ExtraTopic);

	const DeadIronHelp::Library& Lib() const { return Help; }
	int32 NumTopics() const { return (int32)Help.Topics().size(); }

	// A topic's picture: Data/Help/Shots/<id>.jpg or .png (in the repository), else
	// Saved/HelpShots/<id>.png (captured on this PC, Tools/help/help_shots.ps1). Null until one exists:
	// the screen then shows the caption in a frame instead. A new texture each call: the caller keeps it
	// from the garbage collector (SDIHelpScreen does, while it is up).
	static UTexture2D* Picture(const FString& ShotId);
	static FString ShotsDir();       // Data/Help/Shots
	static FString CapturedDir();    // Saved/HelpShots

	static FString ToF(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }
	static std::string ToS(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

private:
	DeadIronHelp::Library Help;
	FString Stamp;   // the files' names, sizes and times when read
	static FString CurrentStamp();
	void Read(const FString& ExtraTopic = FString());
};
