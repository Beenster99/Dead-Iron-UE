// THE GRANULAR ENGINE AS A METASOUND NODE (engine plan E2, 14 Dec 2026; Docs/EngineSound.md): "DI Granular Engine" in the
// MetaSound editor's node list (Dead Iron category). It renders Sim/TruckSound/Granular (one real engine's recorded
// cycles, played cycle by cycle at the revs asked) on the audio thread, block by block.
//
// Inputs:  Bank (string: Data/Sounds/Engines/<Bank>_grains.json + .wav), Rpm (in the bank's own revs), Load (0 coasting ..
//          1 pulling), Seed (int: this voice's own rolls). Output: Out (mono audio).
// The source MS_DIGranularEngine (/Game/Fix/Sounds, made by Tools/ue_build_engine_metasound.py) exposes Bank, Rpm, Load and
// Gain as its inputs and is played by Fix/DIEngineAudio with the engine model's numbers every frame.
//
// Banks are read once each, on the operator's build (never on the audio thread's render), and shared by every voice.
#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

#include "MetasoundAudioBuffer.h"
#include "MetasoundExecutableOperator.h"
#include "MetasoundFacade.h"
#include "MetasoundNodeRegistrationMacro.h"
#include "MetasoundParamHelper.h"
#include "MetasoundPrimitives.h"
#include "MetasoundVertex.h"

#include "Sim/TruckSound/Granular.h"

#include <map>
#include <memory>
#include <string>

#define LOCTEXT_NAMESPACE "DIGranularNode"

namespace DIGranularBanks
{
// Every bank read so far, by name (null where it would not read: said once in the log).
static FCriticalSection Lock;
static std::map<std::string, std::shared_ptr<const DeadIronSim::GrainBank>> Banks;

std::shared_ptr<const DeadIronSim::GrainBank> Get(const FString& Name)
{
	const std::string Key = TCHAR_TO_UTF8(*Name);
	FScopeLock L(&Lock);
	auto It = Banks.find(Key);
	if (It != Banks.end()) return It->second;
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Engines"));
	auto B = std::make_shared<DeadIronSim::GrainBank>();
	std::string Err;
	std::shared_ptr<const DeadIronSim::GrainBank> Out;
	if (!Name.IsEmpty() && DeadIronSim::LoadGrainBank(TCHAR_TO_UTF8(*(Dir / Name + TEXT("_grains.json"))), TCHAR_TO_UTF8(*(Dir / Name + TEXT("_grains.wav"))), *B, &Err))
	{
		Out = B;
		UE_LOG(LogTemp, Display, TEXT("[DeadIron] granular engine: bank %s, %d pulling + %d coasting cycles, %.0f-%.0f rpm"), *Name, int32(B->Pull.size()), int32(B->Coast.size()), B->Lowest(),
			B->Highest());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[DeadIron] granular engine: bank %s would not read: %s"), *Name, UTF8_TO_TCHAR(Err.c_str()));
	}
	Banks[Key] = Out;
	return Out;
}
} // namespace DIGranularBanks

namespace Metasound
{
namespace DIGranularVertex
{
METASOUND_PARAM(InBank, "Bank", "The grain bank: Data/Sounds/Engines/<Bank>_grains.json and .wav");
METASOUND_PARAM(InRpm, "Rpm", "The revs to play at, in the bank's own terms");
METASOUND_PARAM(InLoad, "Load", "How hard she pulls: 0 coasting (foot off) .. 1 pulling");
METASOUND_PARAM(InSeed, "Seed", "This voice's own random rolls (which recorded cycle comes next)");
METASOUND_PARAM(OutAudio, "Out", "The engine");
} // namespace DIGranularVertex

class FDIGranularOperator : public TExecutableOperator<FDIGranularOperator>
{
public:
	static const FNodeClassMetadata& GetNodeInfo()
	{
		auto Make = []() -> FNodeClassMetadata {
			FNodeClassMetadata Info;
			Info.ClassName = {TEXT("DeadIron"), TEXT("DI Granular Engine"), TEXT("Audio")};
			Info.MajorVersion = 1;
			Info.MinorVersion = 0;
			Info.DisplayName = LOCTEXT("Name", "DI Granular Engine");
			Info.Description = LOCTEXT("Desc", "One real engine's recorded cycles played cycle by cycle at the revs asked (Dead Iron UE, Sim/TruckSound/Granular)");
			Info.Author = TEXT("Dead Iron UE");
			Info.PromptIfMissing = PluginNodeMissingPrompt;
			Info.DefaultInterface = GetVertexInterface();
			Info.CategoryHierarchy = {LOCTEXT("Category", "Dead Iron")};
			return Info;
		};
		static const FNodeClassMetadata Info = Make();
		return Info;
	}

	static const FVertexInterface& GetVertexInterface()
	{
		using namespace DIGranularVertex;
		static const FVertexInterface Interface(
			FInputVertexInterface(TInputDataVertex<FString>(METASOUND_GET_PARAM_NAME_AND_METADATA(InBank)),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(InRpm), 700.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(InLoad), 0.5f),
				TInputDataVertex<int32>(METASOUND_GET_PARAM_NAME_AND_METADATA(InSeed), 1)),
			FOutputVertexInterface(TOutputDataVertex<FAudioBuffer>(METASOUND_GET_PARAM_NAME_AND_METADATA(OutAudio))));
		return Interface;
	}

	static TUniquePtr<IOperator> CreateOperator(const FBuildOperatorParams& InParams, FBuildResults& OutResults)
	{
		using namespace DIGranularVertex;
		const FInputVertexInterfaceData& In = InParams.InputData;
		return MakeUnique<FDIGranularOperator>(InParams.OperatorSettings,
			In.GetOrCreateDefaultDataReadReference<FString>(METASOUND_GET_PARAM_NAME(InBank), InParams.OperatorSettings),
			In.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(InRpm), InParams.OperatorSettings),
			In.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(InLoad), InParams.OperatorSettings),
			In.GetOrCreateDefaultDataReadReference<int32>(METASOUND_GET_PARAM_NAME(InSeed), InParams.OperatorSettings));
	}

	FDIGranularOperator(const FOperatorSettings& Settings, const FStringReadRef& InBank, const FFloatReadRef& InRpm, const FFloatReadRef& InLoad, const FInt32ReadRef& InSeed)
		: Bank(InBank), Rpm(InRpm), Load(InLoad), Seed(InSeed), Out(FAudioBufferWriteRef::CreateNew(Settings)), Rate(int32(Settings.GetSampleRate()))
	{
		Rebank();
	}

	virtual void BindInputs(FInputVertexInterfaceData& InOutVertexData) override
	{
		using namespace DIGranularVertex;
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InBank), Bank);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InRpm), Rpm);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InLoad), Load);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InSeed), Seed);
	}

	virtual void BindOutputs(FOutputVertexInterfaceData& InOutVertexData) override
	{
		using namespace DIGranularVertex;
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(OutAudio), Out);
	}

	void Reset(const IOperator::FResetParams& InParams)
	{
		Out->Zero();
		Rebank();
	}

	void Execute()
	{
		if (*Bank != BankName) Rebank();   // (a new bank asked for: read once, then shared)
		Engine.Set(FMath::Max(0.f, *Rpm), FMath::Clamp(*Load, 0.f, 1.f));
		Engine.Render(Out->GetData(), Out->Num(), Rate);
	}

private:
	void Rebank()
	{
		BankName = *Bank;
		Held = DIGranularBanks::Get(BankName);
		Engine.SetBank(Held.get(), uint32(FMath::Max(1, *Seed)));
	}

	FStringReadRef Bank;
	FFloatReadRef Rpm;
	FFloatReadRef Load;
	FInt32ReadRef Seed;
	FAudioBufferWriteRef Out;
	int32 Rate = 48000;
	FString BankName;
	std::shared_ptr<const DeadIronSim::GrainBank> Held;
	DeadIronSim::GranularEngine Engine;
};

class FDIGranularNode : public FNodeFacade
{
public:
	// (The constructor and the metadata getter the 5.6+ node registry asks for.)
	FDIGranularNode(FNodeData InNodeData, TSharedRef<const FNodeClassMetadata> InClassMetadata)
		: FNodeFacade(MoveTemp(InNodeData), MoveTemp(InClassMetadata), TFacadeOperatorClass<FDIGranularOperator>())
	{
	}

	static FNodeClassMetadata CreateNodeClassMetadata() { return FDIGranularOperator::GetNodeInfo(); }
};

METASOUND_REGISTER_NODE(FDIGranularNode)
} // namespace Metasound

#undef LOCTEXT_NAMESPACE
