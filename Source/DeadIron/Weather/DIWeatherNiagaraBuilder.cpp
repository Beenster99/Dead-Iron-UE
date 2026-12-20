// The Niagara weather's builder (DIWeatherNiagaraBuilder.h). Editor only.
#include "Weather/DIWeatherNiagaraBuilder.h"

#include "DeadIron.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "EdGraphSchema_Niagara.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialInterface.h"
#include "MaterialEditingLibrary.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NiagaraDataInterfaceCollisionQuery.h"
#include "NiagaraDataInterfaceTexture.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeCustomHlsl.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeInput.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraShared.h"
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
namespace DIWeatherNiagaraBuild
{
const TCHAR* Folder = TEXT("/Game/Weather");
const TCHAR* Template = TEXT("/Niagara/DefaultAssets/Templates/Emitters/Minimal.Minimal");
const TCHAR* SpawnRateModule = TEXT("/Niagara/Modules/Emitter/SpawnRate.SpawnRate");

// The sections of Tools/weather/niagara_weather.hlsl, by name.
TMap<FString, FString> ReadSections(FString& OutError)
{
	TMap<FString, FString> Out;
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Tools"), TEXT("weather"), TEXT("niagara_weather.hlsl"));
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
	FName Name;   // without "User."
	FNiagaraTypeDefinition Type;
};

struct FEmitterSpec
{
	FString Name;
	FString Spawn, Update;     // sections
	FString Prelude;           // the emitter's own constants
	FName Rate;                // the user parameter its spawn rate reads
	FString Material;
	ENiagaraSpriteAlignment Alignment = ENiagaraSpriteAlignment::Unaligned;
	ENiagaraSpriteFacingMode Facing = ENiagaraSpriteFacingMode::FaceCamera;
	ENiagaraSortMode Sort = ENiagaraSortMode::None;
	bool bLand = false;        // has Particles.DILand (snow)
	bool bFacing = false;      // has Particles.SpriteFacing and SpriteAlignment (rings)
	int32 Most = 10000;        // particles allocated
	double Reach = 8000.0;     // fixed bounds, cm either side of the camera
};

FString Prelude(double Half, double Below, double Above, double Nearest, const FVector4& Fade, double Wide, double Stretch,
	double Longest, bool bDepth, const TCHAR* Alpha, double LifeScale, double Soft)
{
	return FString::Printf(TEXT("const float Half = %.1f;\nconst float Below = %.1f;\nconst float Above = %.1f;\nconst float Nearest = %.1f;\n")
		TEXT("const float4 Fade = float4(%.1f, %.1f, %.1f, %.1f);\nconst float Wide = %.3f;\nconst float Stretch = %.3f;\nconst float Longest = %.3f;\n")
		TEXT("const float UseDepth = %.1f;\nconst float LayerAlpha = %s;\nconst float LifeScale = %.3f;\nconst float Soft = %.2f;\n"),
		Half, Below, Above, Nearest, Fade.X, Fade.Y, Fade.Z, Fade.W, Wide, Stretch, Longest, bDepth ? 1.0 : 0.0, Alpha, LifeScale, Soft);
}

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

// The stack's input node for the chain that ends at Out (the parameter map that comes in).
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

// Links a module input (Module.<Input>) to a user parameter.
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

// A Custom HLSL node put last in the chain that ends at Out: the parameter map through it, the cover
// picture and the scene's depth on its pins (read off the map by a Get node, as the stack does).
bool AddBody(UNiagaraGraph* Graph, UNiagaraNodeOutput* Out, const FString& Code, FString& Err)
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
	const FNiagaraTypeDefinition TexDef(UNiagaraDataInterfaceTexture::StaticClass());
	const FNiagaraTypeDefinition DepthDef(UNiagaraDataInterfaceCollisionQuery::StaticClass());

	UNiagaraNodeCustomHlsl* Body = NewObject<UNiagaraNodeCustomHlsl>(Graph, NAME_None, RF_Transactional);
	Graph->AddNode(Body, false, false);
	Body->CreateNewGuid();
	Body->PostPlacedNewNode();
	Body->Signature.Name = TEXT("DIWeather");
	Body->Signature.Inputs.Reset();
	Body->Signature.Outputs.Reset();
	Body->Signature.Inputs.Add(FNiagaraVariable(MapDef, TEXT("MapIn")));
	Body->Signature.Inputs.Add(FNiagaraVariable(TexDef, TEXT("CoverTex")));
	Body->Signature.Inputs.Add(FNiagaraVariable(DepthDef, TEXT("Collision")));
	Body->Signature.Outputs.Add(FNiagaraVariable(MapDef, TEXT("MapOut")));
	if (FStrProperty* Prop = FindFProperty<FStrProperty>(UNiagaraNodeCustomHlsl::StaticClass(), TEXT("CustomHlsl")))
		Prop->SetPropertyValue_InContainer(Body, Code);
	else
	{
		Err += TEXT("UNiagaraNodeCustomHlsl has no CustomHlsl property; ");
		return false;
	}
	Body->AllocateDefaultPins();

	UEdGraphPin* BodyIn = NamedPin(Body, EGPD_Input, TEXT("MapIn"));
	UEdGraphPin* BodyOut = NamedPin(Body, EGPD_Output, TEXT("MapOut"));
	UEdGraphPin* BodyTex = NamedPin(Body, EGPD_Input, TEXT("CoverTex"));
	UEdGraphPin* BodyDepth = NamedPin(Body, EGPD_Input, TEXT("Collision"));
	if (!BodyIn || !BodyOut || !BodyTex || !BodyDepth)
	{
		Err += TEXT("the body's pins weren't made; ");
		return false;
	}
	OutIn->BreakLinkTo(Prev);
	Prev->MakeLinkTo(BodyIn);
	BodyOut->MakeLinkTo(OutIn);

	// The data interfaces off the map (User.CoverTex, User.Collision), by a Get node.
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
	UEdGraphPin* GetTex = Get->CreatePin(EGPD_Output, UEdGraphSchema_Niagara::TypeDefinitionToPinType(TexDef), TEXT("User.CoverTex"));
	GetTex->PersistentGuid = FGuid::NewGuid();
	GetTex->PinFriendlyName = FText::FromString(TEXT("User.CoverTex"));
	UEdGraphPin* GetDepth = Get->CreatePin(EGPD_Output, UEdGraphSchema_Niagara::TypeDefinitionToPinType(DepthDef), TEXT("User.Collision"));
	GetDepth->PersistentGuid = FGuid::NewGuid();
	GetDepth->PinFriendlyName = FText::FromString(TEXT("User.Collision"));
	GetTex->MakeLinkTo(BodyTex);
	GetDepth->MakeLinkTo(BodyDepth);
	Graph->NotifyGraphChanged();
	return true;
}

FString BodyCode(const TMap<FString, FString>& Sections, const FString& Name, const FString& Prelude, const TArray<FUserParam>& Params, FString& Err)
{
	const FString* Code = Sections.Find(Name);
	const FString* Cover = Sections.Find(TEXT("COVER"));
	if (!Code || !Cover)
	{
		Err += FString::Printf(TEXT("niagara_weather.hlsl has no %s; "), *Name);
		return FString();
	}
	// Each user parameter through a local (U_Eye = User.Eye): a swizzle on a namespaced name won't resolve.
	FString Locals;
	for (const FUserParam& P : Params)
	{
		if (P.Type.IsDataInterface()) continue;
		const TCHAR* T = TEXT("float");
		if (P.Type == FNiagaraTypeDefinition::GetVec3Def() || P.Type == FNiagaraTypeDefinition::GetPositionDef()) T = TEXT("float3");
		else if (P.Type == FNiagaraTypeDefinition::GetVec4Def()) T = TEXT("float4");
		Locals += FString::Printf(TEXT("%s U_%s = User.%s;\n"), T, *P.Name.ToString(), *P.Name.ToString());
	}
	const FString* Cab = Sections.Find(TEXT("CAB"));
	return Locals + Prelude + Code->Replace(TEXT("//@cover"), **Cover).Replace(TEXT("//@cab"), Cab ? **Cab : TEXT(""));
}

UNiagaraSystem* NewSystem(const FString& Name, UPackage*& OutPackage)
{
	const FString PackageName = FString::Printf(TEXT("%s/%s"), Folder, *Name);
	UPackage* Package = FPackageName::DoesPackageExist(PackageName) ? LoadPackage(nullptr, *PackageName, LOAD_None) : nullptr;
	if (!Package) Package = CreatePackage(*PackageName);
	Package->FullyLoad();
	// The old one out of the way (nothing holds it: ADIWeatherFx loads these by path).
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

bool AddEmitter(UNiagaraSystem* System, const FEmitterSpec& Spec, const TMap<FString, FString>& Sections, const TArray<FUserParam>& Params, FString& Err)
{
	UNiagaraEmitter* Minimal = LoadObject<UNiagaraEmitter>(nullptr, Template);
	UNiagaraScript* SpawnRate = LoadObject<UNiagaraScript>(nullptr, SpawnRateModule);
	if (!Minimal || !SpawnRate)
	{
		Err += TEXT("no Minimal emitter or SpawnRate module in the Niagara plugin; ");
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
	Data->FixedBounds = FBox(FVector(-Spec.Reach, -Spec.Reach, -Spec.Reach * 0.5), FVector(Spec.Reach, Spec.Reach, Spec.Reach * 0.5));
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
	// The spawn rate, from a user parameter.
	UNiagaraNodeFunctionCall* Rate = FNiagaraStackGraphUtilities::AddScriptModuleToStack(SpawnRate, *EmitterUpdate);
	if (!Rate || !LinkInput(Rate, TEXT("SpawnRate"), FNiagaraTypeDefinition::GetFloatDef(), Spec.Rate, Err)) return false;

	// The attributes the bodies keep, made by a Set module (so the compiler knows them).
	TArray<FNiagaraVariable> Attrs;
	TArray<FString> Defaults;
	auto Attr = [&](const FNiagaraTypeDefinition& T, const TCHAR* N) {
		Attrs.Add(FNiagaraVariable(T, FName(FString::Printf(TEXT("Particles.%s"), N))));
		Defaults.Add(FString());
	};
	Attr(FNiagaraTypeDefinition::GetVec3Def(), TEXT("Velocity"));
	Attr(FNiagaraTypeDefinition::GetVec4Def(), TEXT("DIState"));
	Attr(FNiagaraTypeDefinition::GetVec4Def(), TEXT("DynamicMaterialParameter"));
	if (Spec.bLand) Attr(FNiagaraTypeDefinition::GetFloatDef(), TEXT("DILand"));
	if (Spec.bFacing)
	{
		Attr(FNiagaraTypeDefinition::GetVec3Def(), TEXT("SpriteFacing"));
		Attr(FNiagaraTypeDefinition::GetVec3Def(), TEXT("SpriteAlignment"));
	}
	if (!FNiagaraStackGraphUtilities::AddParameterModuleToStack(Attrs, *ParticleSpawn, INDEX_NONE, Defaults))
	{
		Err += FString::Printf(TEXT("%s: couldn't add the attributes; "), *Spec.Name);
		return false;
	}
	// The bodies.
	const FString SpawnCode = BodyCode(Sections, Spec.Spawn, Spec.Prelude, Params, Err);
	const FString UpdateCode = BodyCode(Sections, Spec.Update, Spec.Prelude, Params, Err);
	if (SpawnCode.IsEmpty() || UpdateCode.IsEmpty()) return false;
	if (!AddBody(Graph, ParticleSpawn, SpawnCode, Err) || !AddBody(Graph, ParticleUpdate, UpdateCode, Err)) return false;

	// How it's drawn.
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), Folder, *Spec.Material, *Spec.Material));
	if (!Mat)
	{
		Err += FString::Printf(TEXT("%s: no %s (made by ue_build_weather.py first); "), *Spec.Name, *Spec.Material);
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
	Sprite->FacingMode = Spec.Facing;
	Sprite->SortMode = Spec.Sort;
	Sprite->PostEditChange();
	// (Through the base: UNiagaraScriptSource is final and its override isn't exported.)
	if (UNiagaraScriptSourceBase* Base = Data->GraphSource) Base->MarkNotSynchronized(TEXT("DIWeather builder"));
	return true;
}

// What a compile left: "" when every script of the system compiled.
FString CompileErrors(UNiagaraSystem* System)
{
	FString Out;
	auto Check = [&Out](const UNiagaraScript* Script, const FString& Where) {
		if (!Script) return;
		const ENiagaraScriptCompileStatus Status = Script->GetLastCompileStatus();
		const FNiagaraVMExecutableData& Vm = Script->GetVMExecutableData();
		for (const FNiagaraCompileEvent& E : Vm.LastCompileEvents)
			if (E.Severity == FNiagaraCompileEventSeverity::Error)
				Out += FString::Printf(TEXT("%s: %s; "), *Where, *E.Message);
		if (Status == ENiagaraScriptCompileStatus::NCS_Error && Vm.ErrorMsg.Len() > 0)
			Out += FString::Printf(TEXT("%s: %s; "), *Where, *Vm.ErrorMsg);
		if (const FNiagaraShaderScript* Shader = Script->GetRenderThreadScript())
			for (const FString& E : Shader->GetCompileErrors())
				Out += FString::Printf(TEXT("%s (GPU): %s; "), *Where, *E);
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

bool BuildSystem(const FString& Name, const TArray<FUserParam>& Params, const TArray<FEmitterSpec>& Emitters, const TMap<FString, FString>& Sections, FString& Err)
{
	UPackage* Package = nullptr;
	UNiagaraSystem* System = NewSystem(Name, Package);
	for (const FUserParam& P : Params)
		// (Straight into the store: the editor's AddUserParameterToSystem makes a view model that asserts
		// without an asset editor open.) Data interfaces get a default instance of their own.
		System->GetExposedParameters().AddParameter(FNiagaraVariable(P.Type, FName(FString::Printf(TEXT("User.%s"), *P.Name.ToString()))), true, true);
	FString Mine;
	for (const FEmitterSpec& E : Emitters)
		if (!AddEmitter(System, E, Sections, Params, Mine)) break;
	if (Mine.IsEmpty())
	{
		System->RequestCompile(true);
		System->WaitForCompilationComplete(true, false);
	// (The GPU scripts' shaders compile after that: wait for them too, so their errors are known.)
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
		Mine = CompileErrors(System);
	}
	if (!Mine.IsEmpty())
	{
		Err += FString::Printf(TEXT("%s: %s"), *Name, *Mine);
		UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] weather: %s didn't build: %s"), *Name, *Mine);
		return false;
	}
	if (!Save(Package, System, Err)) return false;
	UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: %s made (%d emitters)"), *Name, Emitters.Num());
	return true;
}
} // namespace DIWeatherNiagaraBuild
#endif

FString UDIWeatherNiagaraBuilder::BuildWeatherNiagara()
{
#if WITH_EDITOR
	using namespace DIWeatherNiagaraBuild;
	FString Err;
	const TMap<FString, FString> Sections = ReadSections(Err);
	if (!Err.IsEmpty()) return Err;

	const FNiagaraTypeDefinition F = FNiagaraTypeDefinition::GetFloatDef();
	const FNiagaraTypeDefinition V3 = FNiagaraTypeDefinition::GetVec3Def();
	const FNiagaraTypeDefinition V4 = FNiagaraTypeDefinition::GetVec4Def();
	const FNiagaraTypeDefinition Pos = FNiagaraTypeDefinition::GetPositionDef();
	const FNiagaraTypeDefinition Tex(UNiagaraDataInterfaceTexture::StaticClass());
	const FNiagaraTypeDefinition Depth(UNiagaraDataInterfaceCollisionQuery::StaticClass());
	const TArray<FUserParam> Common = {
		{TEXT("Eye"), Pos}, {TEXT("Lead"), V3}, {TEXT("EyeVel"), V3}, {TEXT("CoverEye"), V3}, {TEXT("Cover"), V4},
		{TEXT("Tint"), V4}, {TEXT("Px"), F}, {TEXT("CoverTex"), Tex}, {TEXT("Collision"), Depth}};

	// The rain: a near layer of drops in a 26 m box round the camera and a far layer, thinner, to 60 m.
	{
		TArray<FUserParam> P = Common;
		P.Append({{TEXT("Wind"), V4}, {TEXT("Gust"), V4}, {TEXT("Shape"), V4}, {TEXT("Alpha"), V4}, {TEXT("Fall"), F}, {TEXT("Life"), F},
			{TEXT("NearRate"), F}, {TEXT("FarRate"), F},
			{TEXT("TruckAt"), V3}, {TEXT("TruckX"), V4}, {TEXT("CabGlass"), V4}, {TEXT("CabBack"), F}, {TEXT("CabRoof"), F}, {TEXT("CabNose"), V3}, {TEXT("CabUp"), V3}});
		FEmitterSpec Near;
		Near.Name = TEXT("RainNear");
		Near.Spawn = TEXT("RAIN_SPAWN");
		Near.Update = TEXT("RAIN_UPDATE");
		Near.Prelude = Prelude(1300.0, 400.0, 1000.0, 120.0, FVector4(100.0, 250.0, 1000.0, 1300.0), 1.0, 1.0, 1.0, true, TEXT("U_Alpha.x"), 1.0, 4.0);
		Near.Rate = TEXT("NearRate");
		Near.Material = TEXT("M_DIRainDrop");
		Near.Alignment = ENiagaraSpriteAlignment::VelocityAligned;
		Near.Most = 40000;
		FEmitterSpec Far = Near;
		Far.Name = TEXT("RainFar");
		Far.Prelude = Prelude(6000.0, 800.0, 2500.0, 900.0, FVector4(900.0, 1700.0, 4500.0, 6000.0), 1.0, 1.0, 1.0, false, TEXT("U_Alpha.y"), 2.4, 60.0);
		Far.Rate = TEXT("FarRate");
		Far.Most = 16000;
		Far.Reach = 9000.0;
		BuildSystem(TEXT("NS_DIRain"), P, {Near, Far}, Sections, Err);
	}
	// The snow: tumbling flakes, near and far.
	{
		TArray<FUserParam> P = Common;
		P.Append({{TEXT("Wind"), V4}, {TEXT("Flake"), V4}, {TEXT("Alpha"), V4}, {TEXT("Fall"), F}, {TEXT("Life"), F},
			{TEXT("NearRate"), F}, {TEXT("FarRate"), F}});
		FEmitterSpec Near;
		Near.Name = TEXT("SnowNear");
		Near.Spawn = TEXT("SNOW_SPAWN");
		Near.Update = TEXT("SNOW_UPDATE");
		// (A smaller box than the rain's: flakes are slow and small, so they're packed closer round the eye.)
		Near.Prelude = Prelude(800.0, 300.0, 700.0, 60.0, FVector4(40.0, 150.0, 600.0, 800.0), 1.0, 1.0, 1.0, true, TEXT("U_Alpha.x"), 1.0, 2.0);
		Near.Rate = TEXT("NearRate");
		Near.Material = TEXT("M_DISnowFlake");
		Near.bLand = true;
		Near.Most = 60000;
		FEmitterSpec Far = Near;
		Far.Name = TEXT("SnowFar");
		Far.Prelude = Prelude(4000.0, 700.0, 1800.0, 900.0, FVector4(700.0, 1400.0, 3200.0, 4000.0), 2.5, 1.0, 1.0, false, TEXT("U_Alpha.y"), 2.0, 30.0);
		Far.Rate = TEXT("FarRate");
		Far.Most = 24000;
		Far.Reach = 6000.0;
		BuildSystem(TEXT("NS_DISnow"), P, {Near, Far}, Sections, Err);
	}
	// The splashes: droplets thrown up where drops land, and rings spreading.
	{
		TArray<FUserParam> P = Common;
		P.Append({{TEXT("Splash"), V4}, {TEXT("SplashRate"), F}, {TEXT("RingRate"), F}, {TEXT("PingRate"), F},
			{TEXT("TruckAt"), V3}, {TEXT("TruckX"), V4}, {TEXT("TruckVel"), V3},
			{TEXT("CabGlass"), V4}, {TEXT("CabBack"), F}, {TEXT("CabRoof"), F}, {TEXT("CabNose"), V3}, {TEXT("CabUp"), V3}});
		FEmitterSpec Drops;
		Drops.Name = TEXT("Droplets");
		Drops.Spawn = TEXT("SPLASH_SPAWN");
		Drops.Update = TEXT("SPLASH_UPDATE");
		Drops.Rate = TEXT("SplashRate");
		Drops.Material = TEXT("M_DIRainDrop");
		Drops.Alignment = ENiagaraSpriteAlignment::VelocityAligned;
		Drops.Most = 8000;
		Drops.Reach = 2500.0;
		// (The same droplets off the nearest truck's own metal: PING_SPAWN.)
		FEmitterSpec Pings = Drops;
		Pings.Name = TEXT("Pings");
		Pings.Spawn = TEXT("PING_SPAWN");
		Pings.Rate = TEXT("PingRate");
		FEmitterSpec Rings;
		Rings.Name = TEXT("Rings");
		Rings.Spawn = TEXT("RING_SPAWN");
		Rings.Update = TEXT("RING_UPDATE");
		Rings.Rate = TEXT("RingRate");
		Rings.Material = TEXT("M_DIRainRing");
		Rings.Alignment = ENiagaraSpriteAlignment::CustomAlignment;
		Rings.Facing = ENiagaraSpriteFacingMode::CustomFacingVector;
		Rings.bFacing = true;
		Rings.Most = 4000;
		Rings.Reach = 2500.0;
		BuildSystem(TEXT("NS_DIRainSplash"), P, {Drops, Pings, Rings}, Sections, Err);
	}
	// The ground mist: banks of lit mist drifting low over the ground in heavy rain and blizzards.
	{
		TArray<FUserParam> P = Common;
		P.Append({{TEXT("Wind"), V4}, {TEXT("Mist"), V4}, {TEXT("MistRate"), F}});
		FEmitterSpec Mist;
		Mist.Name = TEXT("Mist");
		Mist.Spawn = TEXT("MIST_SPAWN");
		Mist.Update = TEXT("MIST_UPDATE");
		Mist.Rate = TEXT("MistRate");
		Mist.Material = TEXT("M_DIMist");
		Mist.Sort = ENiagaraSortMode::ViewDepth;
		Mist.Most = 800;
		Mist.Reach = 5000.0;
		BuildSystem(TEXT("NS_DIMist"), P, {Mist}, Sections, Err);
	}
	// The runoff: streams pouring off the roofs' and the trucks' edges in the rain and while it drains.
	{
		TArray<FUserParam> P = Common;
		P.Append({{TEXT("Runoff"), V4}, {TEXT("RunoffRate"), F},
			{TEXT("TruckAt"), V3}, {TEXT("TruckX"), V4}, {TEXT("CabGlass"), V4}, {TEXT("CabBack"), F}, {TEXT("CabRoof"), F}, {TEXT("CabNose"), V3}, {TEXT("CabUp"), V3}});
		FEmitterSpec Streams;
		Streams.Name = TEXT("Streams");
		Streams.Spawn = TEXT("RUNOFF_SPAWN");
		Streams.Update = TEXT("RUNOFF_UPDATE");
		Streams.Rate = TEXT("RunoffRate");
		Streams.Material = TEXT("M_DIRainDrop");
		Streams.Alignment = ENiagaraSpriteAlignment::VelocityAligned;
		Streams.Most = 6000;
		Streams.Reach = 2500.0;
		BuildSystem(TEXT("NS_DIRunoff"), P, {Streams}, Sections, Err);
	}
	// (The pressure washer's jet is the authored workshop system NS_DIWasher now: Docs/WorkshopFx.md.)
	if (Err.IsEmpty())
	{
		UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] weather: Niagara rain, splashes, snow, mist and runoff built"));
	}
	return Err;
#else
	return TEXT("BuildWeatherNiagara runs only in the editor");
#endif
}

#if WITH_EDITOR
// The ground's tessellation only near: its displacement (ruts, snow) fades out as it shrinks on screen, and Nanite
// stops tessellating where it is gone (the person chose 'small trade-offs' for outdoor frame rate, 19 Dec: tessellation
// off measured 1.6 ms a frame and 5 ms off the 1% low at 4K, Docs/Performance.md). The sizes are the full displacement
// (+-120 cm) in rendered pixels, not the screen's: at 4K Epic (rendered 2562x1441) from the truck's 80 degree view it
// starts to fade at about 61 m and is flat beyond about 153 m (on foot, 90 degrees: 51 and 128 m).
static constexpr float DisplacementFadeStartPx = 30.f, DisplacementFadeEndPx = 12.f;
static void FadeDisplacement(UMaterial* Material)
{
	Material->bEnableDisplacementFade = true; // off by default: without it the range below is ignored
	Material->DisplacementFadeRange.StartSizePixels = DisplacementFadeStartPx;
	Material->DisplacementFadeRange.EndSizePixels = DisplacementFadeEndPx;
}
#endif

bool UDIWeatherNiagaraBuilder::FadeGroundDisplacement(UMaterial* Material)
{
#if WITH_EDITOR
	if (!Material || !Material->bEnableTessellation) return false;
	if (Material->bEnableDisplacementFade && Material->DisplacementFadeRange.StartSizePixels == DisplacementFadeStartPx
		&& Material->DisplacementFadeRange.EndSizePixels == DisplacementFadeEndPx) return false;
	Material->Modify();
	FadeDisplacement(Material);
	return true;
#else
	return false;
#endif
}

bool UDIWeatherNiagaraBuilder::SetGroundDisplacement(UMaterial* Material, UMaterialExpression* From, float MagnitudeCm, float Center)
{
#if WITH_EDITOR
	if (!Material || !From) return false;
	Material->Modify();
	Material->bEnableTessellation = true;
	Material->DisplacementScaling.Magnitude = MagnitudeCm;
	Material->DisplacementScaling.Center = Center;
	FadeDisplacement(Material);
	return UMaterialEditingLibrary::ConnectMaterialProperty(From, FString(), MP_Displacement);
#else
	return false;
#endif
}

bool UDIWeatherNiagaraBuilder::SetSnowDisplacement(UMaterial* Material, UMaterialExpression* From, float FullCm)
{
#if WITH_EDITOR
	if (!Material || !From) return false;
	Material->Modify();
	Material->bEnableTessellation = true;
	Material->DisplacementScaling.Magnitude = FullCm;
	Material->DisplacementScaling.Center = 0.0f;
	FadeDisplacement(Material);
	return UMaterialEditingLibrary::ConnectMaterialProperty(From, FString(), MP_Displacement);
#else
	return false;
#endif
}
