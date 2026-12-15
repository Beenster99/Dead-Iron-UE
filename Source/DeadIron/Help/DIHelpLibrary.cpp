#include "Help/DIHelpLibrary.h"

#include "DeadIron.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sim/Prompts/PromptPick.h"

namespace
{
FString HelpDir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Help")); }
FString TopicsDir() { return HelpDir() / TEXT("Topics"); }

} // namespace

FString FDIHelpLibrary::ShotsDir() { return HelpDir() / TEXT("Shots"); }
FString FDIHelpLibrary::CapturedDir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HelpShots")); }

FString FDIHelpLibrary::CurrentStamp()
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(TopicsDir() / TEXT("*.md")), true, false);
	Files.Add(TEXT("../sections.txt"));
	Files.Sort();
	FString S;
	for (const FString& F : Files)
	{
		const FString Full = TopicsDir() / F;
		S += FString::Printf(TEXT("%s:%lld:%s;"), *F, IFileManager::Get().FileSize(*Full), *IFileManager::Get().GetTimeStamp(*Full).ToString());
	}
	return S;
}

TSharedRef<FDIHelpLibrary> FDIHelpLibrary::Get()
{
	static TSharedPtr<FDIHelpLibrary> Current;
	const FString Now = CurrentStamp();
	if (!Current.IsValid() || Current->Stamp != Now)
	{
		TSharedRef<FDIHelpLibrary> L = MakeShared<FDIHelpLibrary>();
		L->Stamp = Now;
		L->Read();
		Current = L;
	}
	return Current.ToSharedRef();
}

TSharedRef<FDIHelpLibrary> FDIHelpLibrary::With(const FString& ExtraTopic)
{
	if (ExtraTopic.IsEmpty()) return Get();
	TSharedRef<FDIHelpLibrary> L = MakeShared<FDIHelpLibrary>();
	L->Stamp = CurrentStamp();
	L->Read(ExtraTopic);
	return L;
}

void FDIHelpLibrary::Read(const FString& ExtraTopic)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(TopicsDir() / TEXT("*.md")), true, false);
	Files.Sort();
	for (const FString& F : Files)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(TopicsDir() / F)))
		{
			Help.Note(ToS(F) + ": can't be read");
			continue;
		}
		DeadIronHelp::ParseResult R = DeadIronHelp::ParseTopic(ToS(Text), ToS(F));
		if (!R.bOk) Help.Note(R.Error);
		else Help.Add(std::move(R.T));
	}
	if (!ExtraTopic.IsEmpty())
	{
		// The game's page ("What's wrong with it?") is put together from the faults' own words, which say
		// "she": vehicles are "it" (the person's rule), as on the board and in the prompts. Its front matter
		// (the id) is left as it is.
		std::string Text = ToS(ExtraTopic);
		const size_t Open = Text.find("---");
		const size_t Shut = Open == std::string::npos ? std::string::npos : Text.find("\n---", Open + 3);
		if (Shut != std::string::npos) Text = Text.substr(0, Shut + 4) + DeadIronPrompts::ItNotHer(Text.substr(Shut + 4));
		DeadIronHelp::ParseResult R = DeadIronHelp::ParseTopic(Text, std::string());
		if (!R.bOk) Help.Note(std::string("(made by the game): ") + R.Error);
		else Help.Add(std::move(R.T));
	}
	std::vector<std::string> Order;
	TArray<FString> Lines;
	if (FFileHelper::LoadFileToStringArray(Lines, *(HelpDir() / TEXT("sections.txt"))))
		for (const FString& L : Lines)
		{
			const FString T = L.TrimStartAndEnd();
			if (!T.IsEmpty() && !T.StartsWith(TEXT("#"))) Order.push_back(ToS(T));
		}
	Help.Finish(Order);
	UE_LOG(LogDeadIron, Log, TEXT("Help: %d topics in %d sections from %s"), (int32)Help.Topics().size(), (int32)Help.Contents().size(), *TopicsDir());
	for (const std::string& P : Help.Problems()) UE_LOG(LogDeadIron, Warning, TEXT("Help: %s"), *ToF(P));
}

UTexture2D* FDIHelpLibrary::Picture(const FString& ShotId)
{
	for (const FString& Path : {ShotsDir() / ShotId + TEXT(".jpg"), ShotsDir() / ShotId + TEXT(".png"), CapturedDir() / ShotId + TEXT(".png")})
	{
		if (!FPaths::FileExists(Path)) continue;
		UTexture2D* Tex = FImageUtils::ImportFileAsTexture2D(Path);
		if (!Tex) { UE_LOG(LogDeadIron, Warning, TEXT("Help: picture %s won't load"), *Path); }
		return Tex;
	}
	return nullptr;
}
