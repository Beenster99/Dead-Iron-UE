// THE ENGINE VOICE AS A METASOUND NODE (15 Dec 2026, after the 0.17.0 playtest; Docs/EngineSound.md): "DI Engine Voice" in
// the MetaSound editor's node list (Dead Iron category). It renders Sim/TruckSound/EngineVoice (one truck's whole engine,
// made live from the engine model's numbers: its starter, its catch, its running, its dying) on the audio thread, block
// by block, from the person's recordings or from Engine Simulator's renders (Source).
//
// Inputs:  Kind (string: Data/Sounds/Engines/voice/voice.json "kinds"), Source (int: 0 the person's recordings, 1 Engine
//          Simulator's), Seed (int: the truck's own, for life), Rpm, Throttle, Load, CrankRpm, Coolant, Rough (floats),
//          Cranking, Running (bools). Output: Out (mono audio).
// The source MS_DIEngineVoice (/Game/Fix/Sounds, made by Tools/ue_build_engine_metasound.py) exposes those and Gain, and
// is played by Fix/DIEngineAudio with the engine model's numbers every frame.
//
// The library (voice.json and every set's sounds) is read once, on the first operator's build (never on the audio
// thread's render), and shared by every voice.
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

#include "Sim/TruckSound/EngineVoice.h"

#include <memory>
#include <string>

#define LOCTEXT_NAMESPACE "DIEngineVoiceNode"

namespace DIEngineVoiceLib
{
static FCriticalSection Lock;
static std::shared_ptr<const DeadIronSim::VoiceLibrary> Lib;
static bool bTried = false;

// Data/Sounds/Engines/voice, read once (null where it would not read: said once in the log).
std::shared_ptr<const DeadIronSim::VoiceLibrary> Get()
{
	FScopeLock L(&Lock);
	if (bTried) return Lib;
	bTried = true;
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Sounds/Engines/voice"));
	auto V = std::make_shared<DeadIronSim::VoiceLibrary>();
	std::string Err;
	if (V->Load(TCHAR_TO_UTF8(*Dir), &Err))
	{
		Lib = V;
		UE_LOG(LogTemp, Display, TEXT("[DeadIron] engine voice: library read from %s"), *Dir);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[DeadIron] engine voice: library in %s would not read: %s"), *Dir, UTF8_TO_TCHAR(Err.c_str()));
	}
	return Lib;
}
} // namespace DIEngineVoiceLib

namespace Metasound
{
namespace DIEngineVoiceVertex
{
METASOUND_PARAM(InKind, "Kind", "Her kind: Data/Sounds/Engines/voice/voice.json kinds");
METASOUND_PARAM(InSource, "Source", "0 the person's recordings, 1 Engine Simulator's renders (Settings > Sound > Engine sounds)");
METASOUND_PARAM(InSeed, "Seed", "The truck's own, for life: her character");
METASOUND_PARAM(InRpm, "Rpm", "Crank revs now (the rev counter)");
METASOUND_PARAM(InThrottle, "Throttle", "The pedal, 0..1");
METASOUND_PARAM(InLoad, "Load", "How hard she pulls, 0 coasting or free .. 1");
METASOUND_PARAM(InCrankRpm, "CrankRpm", "The starter's speed (the model's: about 165 healthy, 80 flat)");
METASOUND_PARAM(InCoolant, "Coolant", "Her coolant, deg C");
METASOUND_PARAM(InRough, "Rough", "Misfire and roughness from faults, 0..1");
METASOUND_PARAM(InCranking, "Cranking", "The starter is turning her");
METASOUND_PARAM(InRunning, "Running", "She is firing on her own");
METASOUND_PARAM(OutAudio, "Out", "The engine");
} // namespace DIEngineVoiceVertex

class FDIEngineVoiceOperator : public TExecutableOperator<FDIEngineVoiceOperator>
{
public:
	static const FNodeClassMetadata& GetNodeInfo()
	{
		auto Make = []() -> FNodeClassMetadata {
			FNodeClassMetadata Info;
			Info.ClassName = {TEXT("DeadIron"), TEXT("DI Engine Voice"), TEXT("Audio")};
			Info.MajorVersion = 1;
			Info.MinorVersion = 0;
			Info.DisplayName = LOCTEXT("Name", "DI Engine Voice");
			Info.Description = LOCTEXT("Desc", "One truck's whole engine made live from the engine model's numbers (Dead Iron UE, Sim/TruckSound/EngineVoice)");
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
		using namespace DIEngineVoiceVertex;
		static const FVertexInterface Interface(
			FInputVertexInterface(TInputDataVertex<FString>(METASOUND_GET_PARAM_NAME_AND_METADATA(InKind)),
				TInputDataVertex<int32>(METASOUND_GET_PARAM_NAME_AND_METADATA(InSource), 0),
				TInputDataVertex<int32>(METASOUND_GET_PARAM_NAME_AND_METADATA(InSeed), 1),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(InRpm), 0.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(InThrottle), 0.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(InLoad), 0.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(InCrankRpm), 0.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(InCoolant), 20.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(InRough), 0.f),
				TInputDataVertex<bool>(METASOUND_GET_PARAM_NAME_AND_METADATA(InCranking), false),
				TInputDataVertex<bool>(METASOUND_GET_PARAM_NAME_AND_METADATA(InRunning), false)),
			FOutputVertexInterface(TOutputDataVertex<FAudioBuffer>(METASOUND_GET_PARAM_NAME_AND_METADATA(OutAudio))));
		return Interface;
	}

	struct FIns
	{
		FStringReadRef Kind;
		FInt32ReadRef Source, Seed;
		FFloatReadRef Rpm, Throttle, Load, CrankRpm, Coolant, Rough;
		FBoolReadRef Cranking, Running;
	};

	static TUniquePtr<IOperator> CreateOperator(const FBuildOperatorParams& InParams, FBuildResults& OutResults)
	{
		using namespace DIEngineVoiceVertex;
		const FInputVertexInterfaceData& In = InParams.InputData;
		const FOperatorSettings& S = InParams.OperatorSettings;
		FIns I{In.GetOrCreateDefaultDataReadReference<FString>(METASOUND_GET_PARAM_NAME(InKind), S),
			In.GetOrCreateDefaultDataReadReference<int32>(METASOUND_GET_PARAM_NAME(InSource), S),
			In.GetOrCreateDefaultDataReadReference<int32>(METASOUND_GET_PARAM_NAME(InSeed), S),
			In.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(InRpm), S),
			In.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(InThrottle), S),
			In.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(InLoad), S),
			In.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(InCrankRpm), S),
			In.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(InCoolant), S),
			In.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(InRough), S),
			In.GetOrCreateDefaultDataReadReference<bool>(METASOUND_GET_PARAM_NAME(InCranking), S),
			In.GetOrCreateDefaultDataReadReference<bool>(METASOUND_GET_PARAM_NAME(InRunning), S)};
		return MakeUnique<FDIEngineVoiceOperator>(S, MoveTemp(I));
	}

	FDIEngineVoiceOperator(const FOperatorSettings& Settings, FIns&& InIns)
		: Ins(MoveTemp(InIns)), Out(FAudioBufferWriteRef::CreateNew(Settings)), Rate(int32(Settings.GetSampleRate()))
	{
		Lib = DIEngineVoiceLib::Get();
		Setup();
	}

	virtual void BindInputs(FInputVertexInterfaceData& InOutVertexData) override
	{
		using namespace DIEngineVoiceVertex;
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InKind), Ins.Kind);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InSource), Ins.Source);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InSeed), Ins.Seed);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InRpm), Ins.Rpm);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InThrottle), Ins.Throttle);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InLoad), Ins.Load);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InCrankRpm), Ins.CrankRpm);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InCoolant), Ins.Coolant);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InRough), Ins.Rough);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InCranking), Ins.Cranking);
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(InRunning), Ins.Running);
	}

	virtual void BindOutputs(FOutputVertexInterfaceData& InOutVertexData) override
	{
		using namespace DIEngineVoiceVertex;
		InOutVertexData.BindReadVertex(METASOUND_GET_PARAM_NAME(OutAudio), Out);
	}

	void Reset(const IOperator::FResetParams& InParams)
	{
		Out->Zero();
		Setup();
	}

	void Execute()
	{
		Out->Zero();
		// (A new kind or seed asked for: set up again. The library is read already: nothing is loaded here.)
		if (*Ins.Kind != KindName || *Ins.Seed != SeedNow) Setup();
		if (!bOn) return;
		const int32 Src = FMath::Clamp(*Ins.Source, 0, 1);
		if (Src != SourceNow)
		{
			SourceNow = Src;
			Voice.SetSource(DeadIronSim::EVoiceSource(Src));
		}
		DeadIronSim::VoiceInput V;
		V.Rpm = FMath::Max(0.f, *Ins.Rpm);
		V.Throttle = FMath::Clamp(*Ins.Throttle, 0.f, 1.f);
		V.Load = FMath::Clamp(*Ins.Load, 0.f, 1.f);
		V.Cranking = *Ins.Cranking;
		V.Running = *Ins.Running;
		V.CrankRpm = FMath::Max(0.f, *Ins.CrankRpm);
		V.CoolantC = *Ins.Coolant;
		V.Rough = FMath::Clamp(*Ins.Rough, 0.f, 1.f);
		Voice.Set(V);
		Voice.Render(Out->GetData(), Out->Num(), Rate);
	}

private:
	void Setup()
	{
		KindName = *Ins.Kind;
		SeedNow = *Ins.Seed;
		SourceNow = FMath::Clamp(*Ins.Source, 0, 1);
		bOn = Lib && !KindName.IsEmpty() &&
			Voice.Setup(*Lib, TCHAR_TO_UTF8(*KindName), uint32(SeedNow), DeadIronSim::EVoiceSource(SourceNow));
	}

	FIns Ins;
	FAudioBufferWriteRef Out;
	int32 Rate = 48000;
	std::shared_ptr<const DeadIronSim::VoiceLibrary> Lib;
	FString KindName;
	int32 SeedNow = 0;
	int32 SourceNow = 0;
	bool bOn = false;
	DeadIronSim::EngineVoice Voice;
};

class FDIEngineVoiceNode : public FNodeFacade
{
public:
	FDIEngineVoiceNode(FNodeData InNodeData, TSharedRef<const FNodeClassMetadata> InClassMetadata)
		: FNodeFacade(MoveTemp(InNodeData), MoveTemp(InClassMetadata), TFacadeOperatorClass<FDIEngineVoiceOperator>())
	{
	}

	static FNodeClassMetadata CreateNodeClassMetadata() { return FDIEngineVoiceOperator::GetNodeInfo(); }
};

METASOUND_REGISTER_NODE(FDIEngineVoiceNode)
} // namespace Metasound

#undef LOCTEXT_NAMESPACE
