// Copyright Dead Iron. All Rights Reserved.
#include "Map/DIPlantTools.h"

#if WITH_EDITOR
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGSettings.h"
#include "Subsystems/PCGEngineSubsystem.h"
#include "PCGDefaultExecutionSource.h"
#include "UObject/StrongObjectPtr.h"
#include "Async/TaskGraphInterfaces.h"
#include "Containers/Ticker.h"
#include "UObject/UnrealType.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "PCGEditor.h"
#include "Framework/Commands/InputBindingManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogDIPlantTools, Log, All);

#if WITH_EDITOR
namespace DIPlantTools
{
	// Where a property path ends: the property, its value, and the object that owns it (for Modify and PostEditChange).
	struct FAt
	{
		FProperty* Prop = nullptr;
		void* Value = nullptr;
		UObject* Owner = nullptr;
		FProperty* Top = nullptr;   // the owner's own property the path went in by
	};

	static bool Walk(UObject* Object, const FString& Path, FAt& Out)
	{
		if (!Object)
		{
			return false;
		}
		TArray<FString> Parts;
		Path.ParseIntoArray(Parts, TEXT("."));
		UStruct* Type = Object->GetClass();
		void* Container = Object;
		Out.Owner = Object;
		Out.Top = nullptr;
		for (int32 I = 0; I < Parts.Num(); ++I)
		{
			FString Name = Parts[I];
			int32 Index = INDEX_NONE;
			int32 Open;
			if (Name.FindChar(TEXT('['), Open) && Name.EndsWith(TEXT("]")))
			{
				Index = FCString::Atoi(*Name.Mid(Open + 1, Name.Len() - Open - 2));
				Name = Name.Left(Open);
			}
			FProperty* P = FindFProperty<FProperty>(Type, *Name);
			if (!P)
			{
				return false;
			}
			if (!Out.Top)
			{
				Out.Top = P;
			}
			void* V = P->ContainerPtrToValuePtr<void>(Container);
			if (Index != INDEX_NONE)
			{
				FArrayProperty* A = CastField<FArrayProperty>(P);
				if (!A)
				{
					return false;
				}
				FScriptArrayHelper H(A, V);
				if (!H.IsValidIndex(Index))
				{
					return false;
				}
				P = A->Inner;
				V = H.GetRawPtr(Index);
			}
			if (I == Parts.Num() - 1)
			{
				Out.Prop = P;
				Out.Value = V;
				return true;
			}
			if (FStructProperty* S = CastField<FStructProperty>(P))
			{
				Type = S->Struct;
				Container = V;
			}
			else if (FObjectPropertyBase* O = CastField<FObjectPropertyBase>(P))
			{
				UObject* Sub = O->GetObjectPropertyValue(V);
				if (!Sub)
				{
					return false;
				}
				Type = Sub->GetClass();
				Container = Sub;
				Out.Owner = Sub;
				Out.Top = nullptr;
			}
			else
			{
				return false;
			}
		}
		return false;
	}

	static void List(const UStruct* Type, const void* Container, const FString& Prefix, int32 Depth, TArray<FString>& Out)
	{
		for (TFieldIterator<FProperty> It(Type); It; ++It)
		{
			const FProperty* P = *It;
			const void* V = P->ContainerPtrToValuePtr<void>(Container);
			const FString Path = Prefix.IsEmpty() ? P->GetName() : Prefix + TEXT(".") + P->GetName();
			const FStructProperty* S = CastField<FStructProperty>(P);
			if (S && Depth > 0)
			{
				List(S->Struct, V, Path, Depth - 1, Out);
				continue;
			}
			FString Text;
			P->ExportTextItem_Direct(Text, V, nullptr, nullptr, PPF_None);
			if (Text.Len() > 400)
			{
				Text = Text.Left(400) + TEXT("...");
			}
			Out.Add(FString::Printf(TEXT("%s (%s) = %s"), *Path, *P->GetCPPType(), *Text));
		}
	}
}
#endif

UObject* UDIPlantTools::VegetationGraph(UObject* Vegetation)
{
#if WITH_EDITOR
	DIPlantTools::FAt At;
	if (DIPlantTools::Walk(Vegetation, TEXT("Graph"), At))
	{
		if (FObjectPropertyBase* O = CastField<FObjectPropertyBase>(At.Prop))
		{
			return O->GetObjectPropertyValue(At.Value);
		}
	}
#endif
	return nullptr;
}

TArray<UObject*> UDIPlantTools::GraphNodeSettings(UObject* Graph, TArray<FString>& NodeNames)
{
	TArray<UObject*> Out;
	NodeNames.Reset();
#if WITH_EDITOR
	if (UPCGGraph* G = Cast<UPCGGraph>(Graph))
	{
		for (UPCGNode* N : G->GetNodes())
		{
			if (N)
			{
				Out.Add(N->GetSettings());
				NodeNames.Add(N->GetName());
			}
		}
	}
#endif
	return Out;
}

FString UDIPlantTools::GetPropertyText(UObject* Object, const FString& Path)
{
#if WITH_EDITOR
	DIPlantTools::FAt At;
	if (DIPlantTools::Walk(Object, Path, At))
	{
		FString Text;
		At.Prop->ExportTextItem_Direct(Text, At.Value, nullptr, At.Owner, PPF_None);
		return Text;
	}
#endif
	return FString();
}

bool UDIPlantTools::SetPropertyText(UObject* Object, const FString& Path, const FString& Value)
{
#if WITH_EDITOR
	DIPlantTools::FAt At;
	if (!DIPlantTools::Walk(Object, Path, At))
	{
		UE_LOG(LogDIPlantTools, Warning, TEXT("[DeadIron] plant tools: no %s on %s"), *Path, *GetNameSafe(Object));
		return false;
	}
	At.Owner->Modify();
	if (!At.Prop->ImportText_Direct(*Value, At.Value, At.Owner, PPF_None))
	{
		UE_LOG(LogDIPlantTools, Warning, TEXT("[DeadIron] plant tools: %s on %s wouldn't take \"%s\""), *Path, *GetNameSafe(Object), *Value);
		return false;
	}
	FPropertyChangedEvent Changed(At.Top ? At.Top : At.Prop, EPropertyChangeType::ValueSet);
	At.Owner->PostEditChangeProperty(Changed);
	return true;
#else
	return false;
#endif
}

TArray<FString> UDIPlantTools::ListProperties(UObject* Object, const FString& Path, int32 MaxDepth)
{
	TArray<FString> Out;
#if WITH_EDITOR
	if (!Object)
	{
		return Out;
	}
	if (Path.IsEmpty())
	{
		DIPlantTools::List(Object->GetClass(), Object, FString(), MaxDepth, Out);
		return Out;
	}
	DIPlantTools::FAt At;
	if (DIPlantTools::Walk(Object, Path, At))
	{
		if (FStructProperty* S = CastField<FStructProperty>(At.Prop))
		{
			DIPlantTools::List(S->Struct, At.Value, Path, MaxDepth, Out);
		}
		else if (FObjectPropertyBase* O = CastField<FObjectPropertyBase>(At.Prop))
		{
			if (UObject* Sub = O->GetObjectPropertyValue(At.Value))
			{
				DIPlantTools::List(Sub->GetClass(), Sub, Path, MaxDepth, Out);
			}
		}
		else
		{
			FString Text;
			At.Prop->ExportTextItem_Direct(Text, At.Value, nullptr, At.Owner, PPF_None);
			Out.Add(Path + TEXT(" = ") + Text);
		}
	}
#endif
	return Out;
}

bool UDIPlantTools::RunVegetationGraph(UObject* Vegetation, float TimeoutSeconds)
{
#if WITH_EDITOR
	UPCGGraphInterface* Graph = Cast<UPCGGraphInterface>(VegetationGraph(Vegetation));
	UPCGEngineSubsystem* Sub = UPCGEngineSubsystem::Get();
	if (!Graph || !Sub)
	{
		UE_LOG(LogDIPlantTools, Warning, TEXT("[DeadIron] plant tools: %s has no graph, or PCG isn't running"), *GetNameSafe(Vegetation));
		return false;
	}
	// The PVE editor runs its graph as an execution source on the PCG subsystem (as its own scenario tests do;
	// the subsystem's GenerateGraph takes standalone graphs only). A Python script holds the game thread, so the
	// subsystem is ticked here until the source says it's done (Export nodes run on this thread).
	TSharedRef<bool> bDone = MakeShared<bool>(false);
	TSharedRef<int32> Status = MakeShared<int32>(-1);
	FPCGDefaultExecutionSourceParams Params;
	Params.GraphInterface = Graph;
	Params.GenerationCallback = FPCGOnEditorGenerationDone::CreateLambda([bDone, Status](IPCGGraphExecutionSource*, EPCGGenerationStatus S)
	{
		*bDone = true;
		*Status = static_cast<int32>(S);
	});
	UPCGDefaultExecutionSource* Source = IPCGBaseSubsystem::CreateExecutionSource<UPCGDefaultExecutionSource>(Params);
	if (!Source)
	{
		UE_LOG(LogDIPlantTools, Warning, TEXT("[DeadIron] plant tools: no execution source for %s"), *GetNameSafe(Vegetation));
		return false;
	}
	TStrongObjectPtr<UPCGDefaultExecutionSource> Keep(Source);
	Source->Generate();
	const double T0 = FPlatformTime::Seconds();
	double Last = T0;
	int32 Idle = 0;
	while (!*bDone && FPlatformTime::Seconds() - T0 < TimeoutSeconds)
	{
		const double Now = FPlatformTime::Seconds();
		const float Dt = FMath::Max(static_cast<float>(Now - Last), 0.001f);
		Last = Now;
		FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
		FTSTicker::GetCoreTicker().Tick(Dt);
		static_cast<FTickableGameObject*>(Sub)->Tick(Dt);
		// (No callback after the source stops generating for a while: done all the same.)
		Idle = Source->GetExecutionState().IsGenerating() ? 0 : Idle + 1;
		if (Idle > 200)
		{
			break;
		}
		FPlatformProcess::Sleep(0.005f);
	}
	*bDone = *bDone || !Source->GetExecutionState().IsGenerating();
	UE_LOG(LogDIPlantTools, Log, TEXT("[DeadIron] plant tools: %s graph %s in %.1f s (status %d)"), *GetNameSafe(Vegetation),
		*bDone ? TEXT("done") : TEXT("NOT done"), FPlatformTime::Seconds() - T0, *Status);
	return *bDone;
#else
	return false;
#endif
}

#if WITH_EDITOR
namespace DIPlantTools
{
	static TArray<FString> DialogLabels;
	static double DialogUntil = 0.0;
	static int32 DialogPressed = 0;
	static FDelegateHandle DialogTick;

	// The first button under W whose own label is one of the labels.
	static TSharedPtr<SButton> FindButton(const TSharedRef<SWidget>& W, const FString& Label)
	{
		if (W->GetType().ToString().Contains(TEXT("Button")))
		{
			bool bHit = false;
			TFunction<void(const TSharedRef<SWidget>&)> Look = [&](const TSharedRef<SWidget>& C)
			{
				if (C->GetType() == FName(TEXT("STextBlock")) && StaticCastSharedRef<STextBlock>(C)->GetText().ToString().TrimStartAndEnd().Equals(Label, ESearchCase::IgnoreCase))
				{
					bHit = true;
				}
				FChildren* Ch = C->GetChildren();
				for (int32 I = 0; Ch && I < Ch->Num() && !bHit; ++I)
				{
					Look(Ch->GetChildAt(I));
				}
			};
			Look(W);
			if (bHit)
			{
				return StaticCastSharedRef<SButton>(W);
			}
		}
		FChildren* Ch = W->GetChildren();
		for (int32 I = 0; Ch && I < Ch->Num(); ++I)
		{
			if (TSharedPtr<SButton> B = FindButton(Ch->GetChildAt(I), Label))
			{
				return B;
			}
		}
		return nullptr;
	}

	// A dialog's widgets, one line each (type and any text), to see what its buttons are.
	static void Dump(const TSharedRef<SWidget>& W, int32 Depth)
	{
		if (Depth > 40)
		{
			return;
		}
		const FString T = W->GetType().ToString();
		FString Text;
		if (W->GetType() == FName(TEXT("STextBlock")))
		{
			Text = StaticCastSharedRef<STextBlock>(W)->GetText().ToString();
		}
		if (T.Contains(TEXT("Button")) || !Text.IsEmpty())
		{
			UE_LOG(LogDIPlantTools, Log, TEXT("[DeadIron] plant tools:   %*s%s \"%s\""), Depth, TEXT(""), *T, *Text);
		}
		FChildren* Ch = W->GetChildren();
		for (int32 I = 0; Ch && I < Ch->Num(); ++I)
		{
			Dump(Ch->GetChildAt(I), Depth + 1);
		}
	}

	static void AnswerTick(float)
	{
		static double Beat = 0.0;
		if (FPlatformTime::Seconds() - Beat > 10.0)
		{
			Beat = FPlatformTime::Seconds();
			TSharedPtr<SWindow> M = FSlateApplication::Get().GetActiveModalWindow();
			UE_LOG(LogDIPlantTools, Log, TEXT("[DeadIron] plant tools: answering dialogs (modal: %s)"), M.IsValid() ? *M->GetTitle().ToString() : TEXT("none"));
		}
		if (FPlatformTime::Seconds() > DialogUntil)
		{
			FSlateApplication::Get().OnPreTick().Remove(DialogTick);
			DialogTick.Reset();
			return;
		}
		TSharedPtr<SWindow> Modal = FSlateApplication::Get().GetActiveModalWindow();
		if (!Modal.IsValid())
		{
			// (Some dialogs are plain top windows rather than the active modal one: the newest window with a hit.)
			TArray<TSharedRef<SWindow>> Tops;
			FSlateApplication::Get().GetAllVisibleWindowsOrdered(Tops);
			for (int32 I = Tops.Num() - 1; I >= 0 && !Modal.IsValid(); --I)
			{
				for (const FString& L : DialogLabels)
				{
					if (Tops[I]->GetTitle().ToString().Contains(TEXT("Export")) && FindButton(Tops[I], L))
					{
						Modal = Tops[I];
						break;
					}
				}
			}
			if (!Modal.IsValid())
			{
				return;
			}
		}
		static TWeakPtr<SWindow> Said;
		if (Said != Modal)
		{
			Said = Modal;
			UE_LOG(LogDIPlantTools, Log, TEXT("[DeadIron] plant tools: dialog \"%s\" open"), *Modal->GetTitle().ToString());
			Dump(Modal.ToSharedRef(), 0);
		}
		for (const FString& L : DialogLabels)
		{
			if (TSharedPtr<SButton> B = FindButton(Modal.ToSharedRef(), L))
			{
				UE_LOG(LogDIPlantTools, Log, TEXT("[DeadIron] plant tools: dialog \"%s\": pressed %s"), *Modal->GetTitle().ToString(), *L);
				++DialogPressed;
				B->SimulateClick();
				return;
			}
		}
	}
}
#endif

bool UDIPlantTools::RunAssetEditorCommand(UObject* Asset, const FString& Context, const FString& Command)
{
#if WITH_EDITOR
	UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	if (!Asset || !Editors)
	{
		return false;
	}
	Editors->OpenEditorForAsset(Asset);
	IAssetEditorInstance* Instance = Editors->FindEditorForAsset(Asset, false);
	FAssetEditorToolkit* Toolkit = Instance ? static_cast<FAssetEditorToolkit*>(Instance) : nullptr;
	const TSharedPtr<FUICommandInfo> Info = FInputBindingManager::Get().FindCommandInContext(FName(*Context), FName(*Command));
	if (!Toolkit || !Info.IsValid())
	{
		UE_LOG(LogDIPlantTools, Warning, TEXT("[DeadIron] plant tools: no editor for %s, or no command %s.%s"), *GetNameSafe(Asset), *Context, *Command);
		return false;
	}
	const bool bRan = Toolkit->GetToolkitCommands()->ExecuteAction(Info.ToSharedRef());
	UE_LOG(LogDIPlantTools, Log, TEXT("[DeadIron] plant tools: %s.%s on %s: %s"), *Context, *Command, *GetNameSafe(Asset), bRan ? TEXT("ran") : TEXT("refused"));
	return bRan;
#else
	return false;
#endif
}

bool UDIPlantTools::SelectGraphNode(UObject* Asset, const FString& NodeName)
{
#if WITH_EDITOR
	UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	IAssetEditorInstance* Instance = Editors && Asset ? Editors->FindEditorForAsset(Asset, false) : nullptr;
	UPCGGraph* Graph = Cast<UPCGGraph>(VegetationGraph(Asset));
	if (!Graph)
	{
		Graph = Cast<UPCGGraph>(Asset);
	}
	if (!Instance || !Graph)
	{
		return false;
	}
	// (Only PCG's own editors and the ones built on it, PVE's among them, are taken as FPCGEditor.)
	FAssetEditorToolkit* Toolkit = static_cast<FAssetEditorToolkit*>(Instance);
	const FName Kind = Toolkit->GetToolkitFName();
	if (!Kind.ToString().Contains(TEXT("PCG")) && !Kind.ToString().Contains(TEXT("Vegetation")))
	{
		UE_LOG(LogDIPlantTools, Warning, TEXT("[DeadIron] plant tools: %s's editor is %s, not a PCG graph editor"), *GetNameSafe(Asset), *Kind.ToString());
		return false;
	}
	for (UPCGNode* Node : Graph->GetNodes())
	{
		if (Node && (Node->GetName() == NodeName || (Node->GetSettings() && Node->GetSettings()->GetName() == NodeName)))
		{
			static_cast<FPCGEditor*>(Toolkit)->JumpToNode(Node);
			UE_LOG(LogDIPlantTools, Log, TEXT("[DeadIron] plant tools: selected %s in %s's editor"), *NodeName, *GetNameSafe(Asset));
			return true;
		}
	}
	UE_LOG(LogDIPlantTools, Warning, TEXT("[DeadIron] plant tools: no node %s in %s"), *NodeName, *GetNameSafe(Asset));
	return false;
#else
	return false;
#endif
}

void UDIPlantTools::CloseAssetEditors(UObject* Asset)
{
#if WITH_EDITOR
	if (UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr)
	{
		Editors->CloseAllEditorsForAsset(Asset);
	}
#endif
}

int32 UDIPlantTools::AnswerDialogs(const TArray<FString>& Labels, float Seconds)
{
#if WITH_EDITOR
	DIPlantTools::DialogLabels = Labels;
	DIPlantTools::DialogUntil = FPlatformTime::Seconds() + Seconds;
	if (!DIPlantTools::DialogTick.IsValid() && FSlateApplication::IsInitialized())
	{
		DIPlantTools::DialogTick = FSlateApplication::Get().OnPreTick().AddStatic(&DIPlantTools::AnswerTick);
	}
	return DIPlantTools::DialogPressed;
#else
	return 0;
#endif
}
