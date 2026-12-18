// The Niagara exhaust's and flung mud's builder (DIFxNiagaraBuilder.h). Editor only.
#include "Fx/DIFxNiagaraBuilder.h"

#include "DeadIron.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "EdGraphSchema_Niagara.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Engine/TextureRenderTarget.h"
#include "NiagaraDataInterfaceArrayFloat.h"
#include "NiagaraDataInterfaceAsyncGpuTrace.h"
#include "NiagaraDataInterfaceExport.h"
#include "NiagaraDataInterfaceGrid2DCollection.h"
#include "NiagaraDataInterfaceRenderTarget2D.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraGraph.h"
#include "NiagaraMeshRendererProperties.h"
#include "NiagaraNodeCustomHlsl.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeInput.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraShared.h"
#include "NiagaraSimulationStageBase.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#endif

#if WITH_EDITOR
namespace DIFxNiagaraBuild
{
const TCHAR* Template = TEXT("/Niagara/DefaultAssets/Templates/Emitters/Minimal.Minimal");
const TCHAR* SpawnRateModule = TEXT("/Niagara/Modules/Emitter/SpawnRate.SpawnRate");
const TCHAR* SpawnPerFrameModule = TEXT("/Niagara/Modules/Emitter/SpawnPerFrame.SpawnPerFrame");

// The sections of an hlsl file under Tools/, by name (each starts at a "//== NAME" line).
TMap<FString, FString> ReadSections(const FString& RelPath, FString& OutError)
{
	TMap<FString, FString> Out;
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Tools"), RelPath);
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path))
	{
		OutError = FString::Printf(TEXT("couldn't read %s"), *Path);
		return Out;
	}
	FString* Now = nullptr;
	for (const FString& Line : Lines)
	{
		if (Line.StartsWith(TEXT("//==")))
		{
			Now = &Out.Add(Line.Mid(4).TrimStartAndEnd());
			continue;
		}
		if (Now) Now->Append(Line).Append(TEXT("\n"));
	}
	return Out;
}

struct FUserParam
{
	FName Name; // without "User."
	FNiagaraTypeDefinition Type;
	TFunction<void(UNiagaraDataInterface*)> Setup; // a data interface's settings
};

struct FEmitterSpec
{
	FString Name;
	FString Spawn, Update;          // sections
	FString Prelude;                // the emitter's own constants
	FName Count;                    // an int user parameter: spawn exactly this many every frame (SpawnPerFrame)
	FName Rate;                     // or a float one: spawn this many a second (SpawnRate)
	FString Material;               // a sprite renderer wearing this (a full object path), or
	TArray<FString> Meshes;         // a mesh renderer drawing these (full object paths; their own material)
	ENiagaraSpriteAlignment Alignment = ENiagaraSpriteAlignment::Unaligned;
	ENiagaraSortMode Sort = ENiagaraSortMode::None;
	bool bAlign = false;            // has Particles.SpriteAlignment (custom alignment)
	int32 Most = 2000;              // particles allocated
	double Reach = 3000.0;          // fixed bounds, cm either side of the component
	bool bParticles = true;         // false: no particles, no renderer (only its simulation stage)
	FString Stage;                  // a simulation stage's section, run after the particles every frame,
	FName StageOver;                //   over this data interface user parameter (a grid: once a cell)
	TArray<FName> Vec4s;            // more float4 attributes its bodies keep (Particles.<name>)
};

const UEdGraphSchema_Niagara* Schema() { return GetDefault<UEdGraphSchema_Niagara>(); }

UEdGraphPin* MapPin(UEdGraphNode* Node, EEdGraphPinDirection Dir)
{
	const FEdGraphPinType MapType = UEdGraphSchema_Niagara::TypeDefinitionToPinType(FNiagaraTypeDefinition::GetParameterMapDef());
	for (UEdGraphPin* P : Node->Pins)
		if (P && P->Direction == Dir && P->PinType == MapType) return P;
	return nullptr;
}

UEdGraphPin* NamedPin(UEdGraphNode* Node, EEdGraphPinDirection Dir, FName Name)
{
	for (UEdGraphPin* P : Node->Pins)
		if (P && P->Direction == Dir && P->PinName == Name) return P;
	return nullptr;
}

UEdGraphPin* ChainStart(UNiagaraNodeOutput* Out)
{
	UEdGraphNode* Node = Out;
	for (int32 Guard = 0; Node && Guard < 200; ++Guard)
	{
		UEdGraphPin* In = MapPin(Node, EGPD_Input);
		if (!In || In->LinkedTo.Num() == 0) return nullptr;
		UEdGraphPin* From = In->LinkedTo[0];
		if (Cast<UNiagaraNodeInput>(From->GetOwningNode())) return From;
		Node = From->GetOwningNode();
	}
	return nullptr;
}

bool LinkInput(UNiagaraNodeFunctionCall* Fn, const TCHAR* Input, const FNiagaraTypeDefinition& Type, FName UserParam, FString& Err)
{
	const FNiagaraParameterHandle Handle = FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
		FNiagaraParameterHandle(FName(FString::Printf(TEXT("Module.%s"), Input))), Fn);
	UEdGraphPin& Pin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(*Fn, Handle, Type, FGuid(), FGuid());
	const FNiagaraVariableBase Linked(Type, FName(FString::Printf(TEXT("User.%s"), *UserParam.ToString())));
	TSet<FNiagaraVariableBase> Known;
	Known.Add(Linked);
	FNiagaraStackGraphUtilities::SetLinkedParameterValueForFunctionInput(Pin, Linked, Known, ENiagaraDefaultMode::FailIfPreviouslyNotSet);
	if (Pin.LinkedTo.Num() == 0)
	{
		Err += FString::Printf(TEXT("couldn't link %s to User.%s; "), Input, *UserParam.ToString());
		return false;
	}
	return true;
}

// A Custom HLSL node put last in the chain that ends at Out: the parameter map through it, and every data
// interface user parameter on a pin of its own name (read off the map by a Get node, as the stack does).
bool AddBody(UNiagaraGraph* Graph, UNiagaraNodeOutput* Out, const FString& Code, const TArray<FUserParam>& Params, FString& Err)
{
	UEdGraphPin* OutIn = MapPin(Out, EGPD_Input);
	UEdGraphPin* Prev = OutIn && OutIn->LinkedTo.Num() > 0 ? OutIn->LinkedTo[0] : nullptr;
	UEdGraphPin* Start = ChainStart(Out);
	if (!Prev || !Start)
	{
		Err += TEXT("no stack chain to add the body to; ");
		return false;
	}
	const FNiagaraTypeDefinition MapDef = FNiagaraTypeDefinition::GetParameterMapDef();
	UNiagaraNodeCustomHlsl* Body = NewObject<UNiagaraNodeCustomHlsl>(Graph, NAME_None, RF_Transactional);
	Graph->AddNode(Body, false, false);
	Body->CreateNewGuid();
	Body->PostPlacedNewNode();
	Body->Signature.Name = TEXT("DIFx");
	Body->Signature.Inputs.Reset();
	Body->Signature.Outputs.Reset();
	Body->Signature.Inputs.Add(FNiagaraVariable(MapDef, TEXT("MapIn")));
	for (const FUserParam& P : Params)
		if (P.Type.IsDataInterface()) Body->Signature.Inputs.Add(FNiagaraVariable(P.Type, P.Name));
	Body->Signature.Outputs.Add(FNiagaraVariable(MapDef, TEXT("MapOut")));
	if (FStrProperty* Prop = FindFProperty<FStrProperty>(UNiagaraNodeCustomHlsl::StaticClass(), TEXT("CustomHlsl")))
	{
		Prop->SetPropertyValue_InContainer(Body, Code);
	}
	else
	{
		Err += TEXT("UNiagaraNodeCustomHlsl has no CustomHlsl property; ");
		return false;
	}
	Body->AllocateDefaultPins();
	UEdGraphPin* BodyIn = NamedPin(Body, EGPD_Input, TEXT("MapIn"));
	UEdGraphPin* BodyOut = NamedPin(Body, EGPD_Output, TEXT("MapOut"));
	if (!BodyIn || !BodyOut)
	{
		Err += TEXT("the body's pins weren't made; ");
		return false;
	}
	OutIn->BreakLinkTo(Prev);
	Prev->MakeLinkTo(BodyIn);
	BodyOut->MakeLinkTo(OutIn);

	UClass* GetClass = FindObject<UClass>(nullptr, TEXT("/Script/NiagaraEditor.NiagaraNodeParameterMapGet"));
	if (!GetClass)
	{
		Err += TEXT("no NiagaraNodeParameterMapGet class; ");
		return false;
	}
	UNiagaraNode* Get = NewObject<UNiagaraNode>(Graph, GetClass, NAME_None, RF_Transactional);
	Graph->AddNode(Get, false, false);
	Get->CreateNewGuid();
	Get->PostPlacedNewNode();
	Get->AllocateDefaultPins();
	UEdGraphPin* Source = MapPin(Get, EGPD_Input);
	if (!Source)
	{
		Err += TEXT("the Get node has no source pin; ");
		return false;
	}
	Start->MakeLinkTo(Source);
	for (const FUserParam& P : Params)
	{
		if (!P.Type.IsDataInterface()) continue;
		UEdGraphPin* BodyPin = NamedPin(Body, EGPD_Input, P.Name);
		if (!BodyPin)
		{
			Err += FString::Printf(TEXT("the body has no %s pin; "), *P.Name.ToString());
			return false;
		}
		const FString Full = FString::Printf(TEXT("User.%s"), *P.Name.ToString());
		UEdGraphPin* GetPin = Get->CreatePin(EGPD_Output, UEdGraphSchema_Niagara::TypeDefinitionToPinType(P.Type), FName(*Full));
		GetPin->PersistentGuid = FGuid::NewGuid();
		GetPin->PinFriendlyName = FText::FromString(Full);
		GetPin->MakeLinkTo(BodyPin);
	}
	Graph->NotifyGraphChanged();
	return true;
}

FString BodyCode(const TMap<FString, FString>& Sections, const FString& Name, const FString& Prelude, const TArray<FUserParam>& Params, FString& Err)
{
	const FString* Code = Sections.Find(Name);
	if (!Code)
	{
		Err += FString::Printf(TEXT("no %s section; "), *Name);
		return FString();
	}
	// Each user parameter through a local (U_Origin = User.Origin): a swizzle on a namespaced name won't resolve.
	FString Locals;
	for (const FUserParam& P : Params)
	{
		if (P.Type.IsDataInterface() || P.Type.IsUObject()) continue;
		const TCHAR* T = TEXT("float");
		if (P.Type == FNiagaraTypeDefinition::GetVec3Def() || P.Type == FNiagaraTypeDefinition::GetPositionDef()) T = TEXT("float3");
		else if (P.Type == FNiagaraTypeDefinition::GetVec4Def()) T = TEXT("float4");
		else if (P.Type == FNiagaraTypeDefinition::GetIntDef()) T = TEXT("int");
		Locals += FString::Printf(TEXT("%s U_%s = User.%s;\n"), T, *P.Name.ToString(), *P.Name.ToString());
	}
	return Locals + Prelude + *Code;
}

UNiagaraSystem* NewSystem(const FString& Folder, const FString& Name, UPackage*& OutPackage)
{
	const FString PackageName = FString::Printf(TEXT("%s/%s"), *Folder, *Name);
	UPackage* Package = FPackageName::DoesPackageExist(PackageName) ? LoadPackage(nullptr, *PackageName, LOAD_None) : nullptr;
	if (!Package) Package = CreatePackage(*PackageName);
	Package->FullyLoad();
	if (UObject* Old = StaticFindObjectFast(UObject::StaticClass(), Package, FName(*Name)))
	{
		Old->Rename(*MakeUniqueObjectName(GetTransientPackage(), Old->GetClass(), FName(*(Name + TEXT("_Old")))).ToString(), GetTransientPackage(),
			REN_DontCreateRedirectors | REN_NonTransactional);
		Old->ClearFlags(RF_Public | RF_Standalone);
		Old->MarkAsGarbage();
	}
	UNiagaraSystem* System = NewObject<UNiagaraSystem>(Package, FName(*Name), RF_Public | RF_Standalone | RF_Transactional);
	UNiagaraSystemFactoryNew::InitializeSystem(System, true);
	OutPackage = Package;
	return System;
}

// A new stack in the graph: its output node, fed straight from a parameter map input (what the editor's
// FNiagaraStackGraphUtilities::ResetGraphForOutput makes, which isn't exported).
UNiagaraNodeOutput* NewStack(UNiagaraGraph& Graph, ENiagaraScriptUsage Usage, const FGuid& UsageId)
{
	Graph.Modify();
	FGraphNodeCreator<UNiagaraNodeOutput> OutCreator(Graph);
	UNiagaraNodeOutput* Out = OutCreator.CreateNode();
	Out->SetUsage(Usage);
	Out->SetUsageId(UsageId);
	Out->Outputs.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetParameterMapDef(), TEXT("Out")));
	OutCreator.Finalize();
	FGraphNodeCreator<UNiagaraNodeInput> InCreator(Graph);
	UNiagaraNodeInput* In = InCreator.CreateNode();
	In->Input = FNiagaraVariable(FNiagaraTypeDefinition::GetParameterMapDef(), TEXT("InputMap"));
	In->Usage = ENiagaraInputNodeUsage::Parameter;
	InCreator.Finalize();
	UEdGraphPin* OutIn = MapPin(Out, EGPD_Input);
	UEdGraphPin* InOut = MapPin(In, EGPD_Output);
	if (!OutIn || !InOut) return nullptr;
	OutIn->BreakAllPinLinks();
	OutIn->MakeLinkTo(InOut);
	return Out;
}

bool AddEmitter(UNiagaraSystem* System, const FEmitterSpec& Spec, const TMap<FString, FString>& Sections, const TArray<FUserParam>& Params, FString& Err)
{
	UNiagaraEmitter* Minimal = LoadObject<UNiagaraEmitter>(nullptr, Template);
	UNiagaraScript* SpawnModule = LoadObject<UNiagaraScript>(nullptr, Spec.Count.IsNone() ? SpawnRateModule : SpawnPerFrameModule);
	if (!Minimal || !SpawnModule)
	{
		Err += TEXT("no Minimal emitter or spawn module in the Niagara plugin; ");
		return false;
	}
	const FGuid Id = FNiagaraEditorUtilities::AddEmitterToSystem(*System, *Minimal, Minimal->GetExposedVersion().VersionGuid, true);
	FNiagaraEmitterHandle* Found = System->GetEmitterHandles().FindByPredicate([&Id](const FNiagaraEmitterHandle& H) { return H.GetId() == Id; });
	if (!Found)
	{
		Err += FString::Printf(TEXT("%s: the emitter wasn't added; "), *Spec.Name);
		return false;
	}
	Found->SetName(FName(*Spec.Name), *System);
	FNiagaraEmitterHandle Handle = *Found;
	FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
	UNiagaraEmitter* Emitter = Handle.GetInstance().Emitter;
	if (!Data || !Emitter)
	{
		Err += FString::Printf(TEXT("%s: no emitter data; "), *Spec.Name);
		return false;
	}
	Data->RemoveParent();
	Data->SimTarget = ENiagaraSimTarget::GPUComputeSim;
	Data->bLocalSpace = false;
	Data->CalculateBoundsMode = ENiagaraEmitterCalculateBoundMode::Fixed;
	Data->FixedBounds = FBox(FVector(-Spec.Reach), FVector(Spec.Reach));
	Data->AllocationMode = EParticleAllocationMode::ManualEstimate;
	Data->PreAllocationCount = Spec.Most;

	UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(Data->GraphSource);
	UNiagaraGraph* Graph = Source ? Source->NodeGraph : nullptr;
	UNiagaraNodeOutput* EmitterUpdate = Graph ? Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::EmitterUpdateScript) : nullptr;
	UNiagaraNodeOutput* ParticleSpawn = Graph ? Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleSpawnScript) : nullptr;
	UNiagaraNodeOutput* ParticleUpdate = Graph ? Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleUpdateScript) : nullptr;
	if (!EmitterUpdate || !ParticleSpawn || !ParticleUpdate)
	{
		Err += FString::Printf(TEXT("%s: the emitter's graph has no stacks; "), *Spec.Name);
		return false;
	}
	// How many: exactly a count every frame (what the CPU has in the air), or a rate.
	UNiagaraNodeFunctionCall* Spawn = Spec.bParticles ? FNiagaraStackGraphUtilities::AddScriptModuleToStack(SpawnModule, *EmitterUpdate) : nullptr;
	if (Spec.bParticles && !Spawn) return false;
	if (!Spec.bParticles)
	{
	}
	else if (Spec.Count.IsNone())
	{
		if (!LinkInput(Spawn, TEXT("SpawnRate"), FNiagaraTypeDefinition::GetFloatDef(), Spec.Rate, Err)) return false;
	}
	else if (!LinkInput(Spawn, TEXT("Spawn Count"), FNiagaraTypeDefinition::GetIntDef(), Spec.Count, Err))
	{
		return false;
	}

	// The attributes the bodies keep, made by a Set module (so the compiler knows them).
	TArray<FNiagaraVariable> Attrs;
	TArray<FString> Defaults;
	auto Attr = [&](const FNiagaraTypeDefinition& T, const TCHAR* N) {
		Attrs.Add(FNiagaraVariable(T, FName(FString::Printf(TEXT("Particles.%s"), N))));
		Defaults.Add(FString());
	};
	Attr(FNiagaraTypeDefinition::GetVec3Def(), TEXT("Velocity"));
	Attr(FNiagaraTypeDefinition::GetVec4Def(), TEXT("DIState"));
	Attr(FNiagaraTypeDefinition::GetFloatDef(), TEXT("MaterialRandom"));
	if (Spec.Meshes.Num() > 0)
	{
		Attr(FNiagaraTypeDefinition::GetQuatDef(), TEXT("MeshOrientation"));
		Attr(FNiagaraTypeDefinition::GetVec3Def(), TEXT("Scale"));
		Attr(FNiagaraTypeDefinition::GetIntDef(), TEXT("MeshIndex"));
	}
	if (Spec.bAlign) Attr(FNiagaraTypeDefinition::GetVec3Def(), TEXT("SpriteAlignment"));
	for (const FName& N : Spec.Vec4s) Attr(FNiagaraTypeDefinition::GetVec4Def(), *N.ToString());
	// Kept from frame to frame: the compiler can't see the bodies' reads of them (custom HLSL), so it would trim
	// them from the particles' data and every bit would read them as 0 after its first frame (the mud's DIState:
	// its size 0, so it ended there, three frames out from the tyre at most).
	for (const FNiagaraVariable& V : Attrs) Data->AttributesToPreserve.AddUnique(V.GetName().ToString());
	Data->AttributesToPreserve.AddUnique(TEXT("Particles.Age"));
	Data->AttributesToPreserve.AddUnique(TEXT("Particles.Lifetime"));
	if (!FNiagaraStackGraphUtilities::AddParameterModuleToStack(Attrs, *ParticleSpawn, INDEX_NONE, Defaults))
	{
		Err += FString::Printf(TEXT("%s: couldn't add the attributes; "), *Spec.Name);
		return false;
	}
	if (Spec.bParticles)
	{
		const FString SpawnCode = BodyCode(Sections, Spec.Spawn, Spec.Prelude, Params, Err);
		const FString UpdateCode = BodyCode(Sections, Spec.Update, Spec.Prelude, Params, Err);
		if (SpawnCode.IsEmpty() || UpdateCode.IsEmpty()) return false;
		if (!AddBody(Graph, ParticleSpawn, SpawnCode, Params, Err) || !AddBody(Graph, ParticleUpdate, UpdateCode, Params, Err)) return false;
	}

	// Its simulation stage: a script of its own, once a cell of a grid.
	if (!Spec.Stage.IsEmpty())
	{
		const FUserParam* Over = Params.FindByPredicate([&Spec](const FUserParam& P) { return P.Name == Spec.StageOver; });
		if (!Over || !Over->Type.IsDataInterface())
		{
			Err += FString::Printf(TEXT("%s: its stage runs over User.%s, which isn't a data interface parameter; "), *Spec.Name, *Spec.StageOver.ToString());
			return false;
		}
		UNiagaraSimulationStageGeneric* Stage = NewObject<UNiagaraSimulationStageGeneric>(Emitter, NAME_None, RF_Transactional);
		Stage->SimulationStageName = FName(*Spec.Stage);
		Stage->IterationSource = ENiagaraIterationSource::DataInterface;
		Stage->DataInterface.BoundVariable = FNiagaraVariable(Over->Type, FName(FString::Printf(TEXT("User.%s"), *Spec.StageOver.ToString())));
		Stage->Script = NewObject<UNiagaraScript>(Stage, MakeUniqueObjectName(Stage, UNiagaraScript::StaticClass(), TEXT("SimulationStage")), RF_Transactional);
		Stage->Script->SetUsage(ENiagaraScriptUsage::ParticleSimulationStageScript);
		Stage->Script->SetUsageId(FGuid::NewGuid());
		Stage->Script->SetLatestSource(Data->GraphSource);
		Emitter->AddSimulationStage(Stage, Handle.GetInstance().Version);
		UNiagaraNodeOutput* StageOut = NewStack(*Graph, ENiagaraScriptUsage::ParticleSimulationStageScript, Stage->Script->GetUsageId());
		const FString StageCode = BodyCode(Sections, Spec.Stage, Spec.Prelude, Params, Err);
		if (!StageOut || StageCode.IsEmpty() || !AddBody(Graph, StageOut, StageCode, Params, Err))
		{
			Err += FString::Printf(TEXT("%s: its simulation stage wasn't made; "), *Spec.Name);
			return false;
		}
	}

	// How it's drawn.
	if (!Spec.bParticles)
	{
		for (UNiagaraRendererProperties* R : TArray<UNiagaraRendererProperties*>(Data->GetRenderers()))
			if (R) Emitter->RemoveRenderer(R, Handle.GetInstance().Version);
	}
	else if (Spec.Meshes.Num() > 0)
	{
		for (UNiagaraRendererProperties* R : TArray<UNiagaraRendererProperties*>(Data->GetRenderers()))
			if (R) Emitter->RemoveRenderer(R, Handle.GetInstance().Version);
		UNiagaraMeshRendererProperties* MeshR = NewObject<UNiagaraMeshRendererProperties>(Emitter, NAME_None, RF_Transactional);
		MeshR->Meshes.Reset();
		for (const FString& Path : Spec.Meshes)
		{
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
			if (!Mesh)
			{
				Err += FString::Printf(TEXT("%s: no %s; "), *Spec.Name, *Path);
				return false;
			}
			FNiagaraMeshRendererMeshProperties M;
			M.Mesh = Mesh;
			MeshR->Meshes.Add(M);
		}
		MeshR->FacingMode = ENiagaraMeshFacingMode::Default;
		MeshR->SortMode = ENiagaraSortMode::None;
		Emitter->AddRenderer(MeshR, Handle.GetInstance().Version);
		MeshR->PostEditChange();
	}
	else
	{
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *Spec.Material);
		if (!Mat)
		{
			Err += FString::Printf(TEXT("%s: no %s (made by the build script first); "), *Spec.Name, *Spec.Material);
			return false;
		}
		UNiagaraSpriteRendererProperties* Sprite = nullptr;
		for (UNiagaraRendererProperties* R : Data->GetRenderers())
			if ((Sprite = Cast<UNiagaraSpriteRendererProperties>(R)) != nullptr) break;
		if (!Sprite)
		{
			Sprite = NewObject<UNiagaraSpriteRendererProperties>(Emitter, NAME_None, RF_Transactional);
			Emitter->AddRenderer(Sprite, Handle.GetInstance().Version);
		}
		Sprite->Material = Mat;
		Sprite->Alignment = Spec.Alignment;
		Sprite->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
		Sprite->SortMode = Spec.Sort;
		Sprite->PostEditChange();
	}
	if (UNiagaraScriptSourceBase* Base = Data->GraphSource) Base->MarkNotSynchronized(TEXT("DIFx builder"));
	return true;
}

FString CompileErrors(UNiagaraSystem* System)
{
	FString Out;
	auto Check = [&Out](const UNiagaraScript* Script, const FString& Where) {
		if (!Script) return;
		const ENiagaraScriptCompileStatus Status = Script->GetLastCompileStatus();
		const FNiagaraVMExecutableData& Vm = Script->GetVMExecutableData();
		for (const FNiagaraCompileEvent& E : Vm.LastCompileEvents)
			if (E.Severity == FNiagaraCompileEventSeverity::Error) Out += FString::Printf(TEXT("%s: %s; "), *Where, *E.Message);
		if (Status == ENiagaraScriptCompileStatus::NCS_Error && Vm.ErrorMsg.Len() > 0) Out += FString::Printf(TEXT("%s: %s; "), *Where, *Vm.ErrorMsg);
		if (const FNiagaraShaderScript* Shader = Script->GetRenderThreadScript())
			for (const FString& E : Shader->GetCompileErrors()) Out += FString::Printf(TEXT("%s (GPU): %s; "), *Where, *E);
	};
	Check(System->GetSystemSpawnScript(), TEXT("system spawn"));
	Check(System->GetSystemUpdateScript(), TEXT("system update"));
	for (const FNiagaraEmitterHandle& H : System->GetEmitterHandles())
		if (const FVersionedNiagaraEmitterData* D = H.GetEmitterData())
		{
			TArray<UNiagaraScript*> Scripts;
			D->GetScripts(Scripts, true);
			for (const UNiagaraScript* S : Scripts) Check(S, H.GetName().ToString());
		}
	return Out;
}

bool Save(UPackage* Package, UNiagaraSystem* System, FString& Err)
{
	System->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(System);
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	if (!UPackage::SavePackage(Package, System, *File, Args))
	{
		Err += FString::Printf(TEXT("couldn't save %s; "), *File);
		return false;
	}
	return true;
}

FString BuildSystem(const FString& Folder, const FString& Name, const FString& Hlsl, const TArray<FUserParam>& Params, const TArray<FEmitterSpec>& Emitters)
{
	FString Err;
	const TMap<FString, FString> Sections = ReadSections(Hlsl, Err);
	if (!Err.IsEmpty()) return Err;
	UPackage* Package = nullptr;
	UNiagaraSystem* System = NewSystem(Folder, Name, Package);
	for (const FUserParam& P : Params)
	{
		const FNiagaraVariable Var(P.Type, FName(FString::Printf(TEXT("User.%s"), *P.Name.ToString())));
		System->GetExposedParameters().AddParameter(Var, true, true);
		if (P.Setup)
		{
			if (UNiagaraDataInterface* Di = System->GetExposedParameters().GetDataInterface(Var))
				P.Setup(Di);
			else
				return FString::Printf(TEXT("%s: User.%s has no data interface to set up"), *Name, *P.Name.ToString());
		}
	}
	FString Mine;
	for (const FEmitterSpec& E : Emitters)
		if (!AddEmitter(System, E, Sections, Params, Mine)) break;
	if (Mine.IsEmpty())
	{
		System->RequestCompile(true);
		System->WaitForCompilationComplete(true, false);
		if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
		Mine = CompileErrors(System);
	}
	if (!Mine.IsEmpty())
	{
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] fx: %s didn't build: %s"), *Name, *Mine);
		return FString::Printf(TEXT("%s: %s"), *Name, *Mine);
	}
	if (!Save(Package, System, Err)) return Err;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] fx: %s made (%d emitters)"), *Name, Emitters.Num());
	return FString();
}

FNiagaraTypeDefinition Array4() { return FNiagaraTypeDefinition(UNiagaraDataInterfaceArrayFloat4::StaticClass()); }
} // namespace DIFxNiagaraBuild
#endif

FString UDIFxNiagaraBuilder::BuildExhaustNiagara()
{
#if WITH_EDITOR
	using namespace DIFxNiagaraBuild;
	const FNiagaraTypeDefinition F = FNiagaraTypeDefinition::GetFloatDef();
	const FNiagaraTypeDefinition I = FNiagaraTypeDefinition::GetIntDef();
	const FNiagaraTypeDefinition V3 = FNiagaraTypeDefinition::GetVec3Def();
	const FNiagaraTypeDefinition V4 = FNiagaraTypeDefinition::GetVec4Def();
	const FNiagaraTypeDefinition Pos = FNiagaraTypeDefinition::GetPositionDef();
	// (Tools/exhaust/niagara_exhaust.hlsl says what each is.)
	const TArray<FUserParam> P = {
		{TEXT("Origin"), Pos}, {TEXT("PuffCount"), I}, {TEXT("Puffs"), Array4()}, {TEXT("PuffLook"), Array4()}, {TEXT("PuffMore"), Array4()}, {TEXT("PuffVel"), Array4()},
		{TEXT("Stack"), Pos}, {TEXT("StackOut"), V3}, {TEXT("Carry"), V3}, {TEXT("Wind"), V4}, {TEXT("WispRate"), F}, {TEXT("WispLook"), V4},
		{TEXT("WispShape"), V4}, {TEXT("HazeCount"), I}, {TEXT("Haze"), Array4()}};
	const FString Smoke = TEXT("/Game/Exhaust/M_DIExhaustSmokeFx.M_DIExhaustSmokeFx");

	FEmitterSpec Puffs;
	Puffs.Name = TEXT("Puffs");
	Puffs.Spawn = TEXT("PUFF_SPAWN");
	Puffs.Update = TEXT("SHOWN_UPDATE");
	Puffs.Count = TEXT("PuffCount");
	Puffs.Material = Smoke;
	Puffs.Prelude = TEXT("const int Subs = 5;\n"); // curls a puff (UDIExhaustComponent::CurlsAPuff)
	Puffs.Sort = ENiagaraSortMode::ViewDepth;
	Puffs.Most = 2400;
	FEmitterSpec Wisps;
	Wisps.Name = TEXT("Wisps");
	Wisps.Spawn = TEXT("WISP_SPAWN");
	Wisps.Update = TEXT("WISP_UPDATE");
	Wisps.Rate = TEXT("WispRate");
	Wisps.Material = Smoke;
	Wisps.Sort = ENiagaraSortMode::ViewDepth;
	Wisps.Most = 1000;
	FEmitterSpec Haze;
	Haze.Name = TEXT("Haze");
	Haze.Spawn = TEXT("HAZE_SPAWN");
	Haze.Update = TEXT("SHOWN_UPDATE");
	Haze.Count = TEXT("HazeCount");
	Haze.Material = TEXT("/Game/Exhaust/M_DIHeatHazeFx.M_DIHeatHazeFx");
	Haze.Alignment = ENiagaraSpriteAlignment::CustomAlignment;
	Haze.bAlign = true;
	Haze.Most = 32;
	return BuildSystem(TEXT("/Game/Exhaust"), TEXT("NS_DIExhaust"), TEXT("exhaust/niagara_exhaust.hlsl"), P, {Puffs, Wisps, Haze});
#else
	return TEXT("BuildExhaustNiagara runs only in the editor");
#endif
}

FString UDIFxNiagaraBuilder::BuildMudNiagara()
{
#if WITH_EDITOR
	using namespace DIFxNiagaraBuild;
	const FNiagaraTypeDefinition I = FNiagaraTypeDefinition::GetIntDef();
	const FNiagaraTypeDefinition Pos = FNiagaraTypeDefinition::GetPositionDef();
	const FNiagaraTypeDefinition Grid(UNiagaraDataInterfaceGrid2DCollection::StaticClass());
	// The atlas's size (UDIMudSubsystem::AtlasSize): a grid cell a texel of RT_MudCoat.
	auto GridOf = [](int32 Attributes, bool bClearEachFrame) {
		return [Attributes, bClearEachFrame](UNiagaraDataInterface* Di) {
			UNiagaraDataInterfaceGrid2DCollection* G = CastChecked<UNiagaraDataInterfaceGrid2DCollection>(Di);
			G->SetGridFromMaxAxis = false;
			G->NumCellsX = 2048;
			G->NumCellsY = 2048;
			G->NumAttributes = Attributes;
			G->bOverrideFormat = true;
			G->OverrideBufferFormat = ENiagaraGpuBufferFormat::UnsignedNormalizedByte;
			G->ClearBeforeNonIterationStage = bClearEachFrame;
		};
	};
	// (Tools/mud/niagara_mud.hlsl says what each is.)
	const TArray<FUserParam> P = {
		{TEXT("Origin"), Pos}, {TEXT("Dt"), FNiagaraTypeDefinition::GetFloatDef()}, {TEXT("Frame"), FNiagaraTypeDefinition::GetFloatDef()}, {TEXT("ThrowCount"), I}, {TEXT("WheelCount"), I}, {TEXT("Wheels"), Array4()}, {TEXT("ShedStart"), I},
		{TEXT("ShedCount"), I}, {TEXT("Sheds"), Array4()}, {TEXT("TruckCount"), I}, {TEXT("Trucks"), Array4()}, {TEXT("Tiles"), Array4()},
		{TEXT("SpotCount"), I}, {TEXT("Spots"), Array4()},
		{TEXT("Hits"), Grid, GridOf(2, true)},
		{TEXT("CoatGrid"), Grid, GridOf(4, false)},
		{TEXT("CoatTarget"), FNiagaraTypeDefinition(UTextureRenderTarget::StaticClass())},
		{TEXT("CoatRT"), FNiagaraTypeDefinition(UNiagaraDataInterfaceRenderTarget2D::StaticClass()),
			[](UNiagaraDataInterface* Di) {
				UNiagaraDataInterfaceRenderTarget2D* R = CastChecked<UNiagaraDataInterfaceRenderTarget2D>(Di);
				R->RenderTargetUserParameter.Parameter = FNiagaraVariable(FNiagaraTypeDefinition(UTextureRenderTarget::StaticClass()), TEXT("User.CoatTarget"));
				R->bInheritUserParameterSettings = true;
			}},
		// What each bit meets: a ray along its next step, traced against the scene's own triangles (the hardware ray
		// tracing scene; the global distance field where a card has none), its answer the next frame. RayGroup: the
		// system's own collision group, so a bit's ray passes the other bits (a few at most) to what's behind them.
		{TEXT("RayGroup"), I},
		{TEXT("Trace"), FNiagaraTypeDefinition(UNiagaraDataInterfaceAsyncGpuTrace::StaticClass()),
			[](UNiagaraDataInterface* Di) {
				UNiagaraDataInterfaceAsyncGpuTrace* T = CastChecked<UNiagaraDataInterfaceAsyncGpuTrace>(Di);
				T->MaxTracesPerParticle = 1;
				T->MaxRetraces = 3;
				// (The hardware scene asked for by name: "Project Default" is settled at the frame's start, before
				// that frame's ray tracing scene is built, so it always fell to the distance field, which has none
				// of her runtime-built parts in it. A card without ray tracing is given the distance field at
				// play: ADIFlungMud::BeginPlay.)
				T->TraceProvider = ENDICollisionQuery_AsyncGpuTraceProvider::HWRT;
			}},
		// Where the washer's drops strike, handed back to the game (ADIFlungMud::ReceiveParticleData): its spray's
		// count and what it scrubbed off her, from the very drops that did it.
		{TEXT("ExportTo"), FNiagaraTypeDefinition(UObject::StaticClass())},
		{TEXT("Export"), FNiagaraTypeDefinition(UNiagaraDataInterfaceExport::StaticClass()),
			[](UNiagaraDataInterface* Di) {
				UNiagaraDataInterfaceExport* E = CastChecked<UNiagaraDataInterfaceExport>(Di);
				E->CallbackHandlerParameter.Parameter = FNiagaraVariable(FNiagaraTypeDefinition(UObject::StaticClass()), TEXT("User.ExportTo"));
				E->GPUAllocationMode = ENDIExport_GPUAllocationMode::FixedSize;
				E->GPUAllocationFixedSize = 1024; // (the washer's drops, mud strikes, and mud stuck on walls and posts: Mud/DIMudStuck)
			}}};

	FEmitterSpec F;
	F.Name = TEXT("Fling");
	F.Spawn = TEXT("FLING_SPAWN");
	F.Update = TEXT("FLING_UPDATE");
	F.Count = TEXT("ThrowCount");
	F.Meshes = {TEXT("/Game/Mud/SM_MudGlob0.SM_MudGlob0"), TEXT("/Game/Mud/SM_MudGlob1.SM_MudGlob1"), TEXT("/Game/Mud/SM_MudGlob2.SM_MudGlob2"),
		TEXT("/Game/Mud/SM_MudFleck.SM_MudFleck"), TEXT("/Game/Mud/SM_WashDrop.SM_WashDrop")}; // (the last: the washer's water)
	F.Most = 12000;
	F.Reach = 8000.0;
	F.Vec4s = {TEXT("DIRay")}; // (its ray: the query this frame, fresh, 0, 0)
	// The coat, after the bits each frame: a stage of the same emitter. (Niagara counts a particle script's grid writes
	// only in an emitter with simulation stages; and so the bits' splats are in Hits before the coat takes them.)
	F.Stage = TEXT("COAT_STAGE");
	F.StageOver = TEXT("CoatGrid");
	return BuildSystem(TEXT("/Game/Mud"), TEXT("NS_DIMudFling"), TEXT("mud/niagara_mud.hlsl"), P, {F});
#else
	return TEXT("BuildMudNiagara runs only in the editor");
#endif
}

FString UDIFxNiagaraBuilder::BuildShedAirNiagara()
{
#if WITH_EDITOR
	using namespace DIFxNiagaraBuild;
	const FNiagaraTypeDefinition F = FNiagaraTypeDefinition::GetFloatDef();
	const FNiagaraTypeDefinition I = FNiagaraTypeDefinition::GetIntDef();
	const FNiagaraTypeDefinition V3 = FNiagaraTypeDefinition::GetVec3Def();
	const FNiagaraTypeDefinition V4 = FNiagaraTypeDefinition::GetVec4Def();
	const FNiagaraTypeDefinition Pos = FNiagaraTypeDefinition::GetPositionDef();
	// (Tools/shed/niagara_shed_air.hlsl says what each is.)
	const TArray<FUserParam> P = {{TEXT("Origin"), Pos}, {TEXT("Across"), V3}, {TEXT("Box"), V4}, {TEXT("Height"), F}, {TEXT("AirCount"), I},
		{TEXT("Start"), F}, {TEXT("Life"), F}, {TEXT("Dt"), F}};
	FEmitterSpec Air;
	Air.Name = TEXT("Air");
	Air.Spawn = TEXT("AIR_SPAWN");
	Air.Update = TEXT("AIR_UPDATE");
	Air.Count = TEXT("AirCount");
	Air.Material = TEXT("/Game/Shed/M_DIShedAir.M_DIShedAir");
	Air.Most = 256;
	Air.Reach = 4000.0;
	return BuildSystem(TEXT("/Game/Shed"), TEXT("NS_DIShedAir"), TEXT("shed/niagara_shed_air.hlsl"), P, {Air});
#else
	return TEXT("BuildShedAirNiagara runs only in the editor");
#endif
}

FString UDIFxNiagaraBuilder::BuildMidgesNiagara()
{
#if WITH_EDITOR
	using namespace DIFxNiagaraBuild;
	const FNiagaraTypeDefinition F = FNiagaraTypeDefinition::GetFloatDef();
	const FNiagaraTypeDefinition V3 = FNiagaraTypeDefinition::GetVec3Def();
	const FNiagaraTypeDefinition Pos = FNiagaraTypeDefinition::GetPositionDef();
	// (Tools/wildlife/niagara_midges.hlsl says what each is.)
	const TArray<FUserParam> P = {{TEXT("Origin"), Pos}, {TEXT("Radius"), F}, {TEXT("Level"), F}, {TEXT("Wind"), V3},
		{TEXT("MidgeRate"), F}, {TEXT("Life"), F}, {TEXT("Dt"), F}};
	FEmitterSpec M;
	M.Name = TEXT("Midges");
	M.Spawn = TEXT("MIDGE_SPAWN");
	M.Update = TEXT("MIDGE_UPDATE");
	M.Rate = TEXT("MidgeRate");
	M.Material = TEXT("/Game/Wildlife/M_DIMidge.M_DIMidge");
	M.Most = 1500;
	M.Reach = 1500.0;
	return BuildSystem(TEXT("/Game/Wildlife"), TEXT("NS_DIMidges"), TEXT("wildlife/niagara_midges.hlsl"), P, {M});
#else
	return TEXT("BuildMidgesNiagara runs only in the editor");
#endif
}
