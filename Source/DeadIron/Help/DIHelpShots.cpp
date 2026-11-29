#include "Help/DIHelpShots.h"

#include "DeadIron.h"
#include "Game/DIPlayerController.h"
#include "Help/DIHelpLibrary.h"
#include "Help/SDIHelpScreen.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

namespace
{
constexpr double SettleSeconds = 10.0;   // the level streamed in, shaders compiled, the sky settled
constexpr double WriteTimeout = 15.0;

FVector Vec(const TSharedPtr<FJsonObject>& O, const TCHAR* Name, const FVector& Default)
{
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	if (!O->TryGetArrayField(Name, A) || A->Num() != 3) return Default;
	return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
}

FString ShortMap(const UWorld* W)
{
	return W ? FPackageName::GetShortName(W->GetPackage()->GetName()) : FString();
}

AActor* FindSubject(UWorld* World, const FString& Subject)
{
	if (Subject.IsEmpty() || Subject == TEXT("player"))
	{
		APlayerController* PC = World->GetFirstPlayerController();
		return PC ? PC->GetPawn() : nullptr;
	}
	FString Kind, Name;
	if (!Subject.Split(TEXT(":"), &Kind, &Name)) return nullptr;
	if (Kind == TEXT("near"))
	{
		// near:<class>:<x>,<y>: the actor of that class nearest that place (Unreal cm, X east, Y south).
		FString Class, Where, X, Y;
		if (!Name.Split(TEXT(":"), &Class, &Where) || !Where.Split(TEXT(","), &X, &Y)) return nullptr;
		const FVector2D At(FCString::Atod(*X), FCString::Atod(*Y));
		AActor* Best = nullptr;
		double BestD = TNumericLimits<double>::Max();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			bool bIs = false;
			for (const UClass* C = It->GetClass(); C && !bIs; C = C->GetSuperClass()) bIs = C->GetName() == Class;
			if (!bIs) continue;
			const double D = FVector2D::DistSquared(FVector2D(It->GetActorLocation()), At);
			if (D < BestD) { BestD = D; Best = *It; }
		}
		return Best;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (Kind == TEXT("class"))
		{
			for (const UClass* C = A->GetClass(); C; C = C->GetSuperClass())
				if (C->GetName() == Name) return A;
		}
		else if (Kind == TEXT("tag") && A->ActorHasTag(FName(*Name))) return A;
		else if (Kind == TEXT("name") && A->GetName().StartsWith(Name)) return A;
	}
	return nullptr;
}
} // namespace

// ---- starting it ----

void UDIHelpSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FString Want;
	const bool bShots = FParse::Value(FCommandLine::Get(), TEXT("DIHelpShots="), Want);
	const bool bCheck = FParse::Param(FCommandLine::Get(), TEXT("DIHelpCheck"));
	if (!bShots && !bCheck) return;
	if (InWorld.GetNetMode() == NM_Client) return;   // pictures are taken alone
	for (TActorIterator<ADIHelpShots> It(&InWorld); It; ++It) return;
	ADIHelpShots* H = InWorld.SpawnActor<ADIHelpShots>();
	if (!H) return;
	H->bCheckOnly = !bShots;
	if (bShots)
	{
		TArray<FString> Errors;
		TArray<ADIHelpShots::FShot> All = ADIHelpShots::LoadShots(Errors);
		for (const FString& E : Errors) UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED helpshot:file: %s"), *E);
		TArray<FString> Ids;
		Want.ParseIntoArray(Ids, TEXT(","));
		const FString Map = ShortMap(&InWorld);
		for (const ADIHelpShots::FShot& S : All)
			if ((Want == TEXT("all") && S.Map == Map) || Ids.Contains(S.Id)) H->Shots.Add(S);
		UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: help shots, %d on %s"), H->Shots.Num(), *Map);
	}
	else { UE_LOG(LogDeadIron, Display, TEXT("DI TEST start: help check")); }
}

TArray<ADIHelpShots::FShot> ADIHelpShots::LoadShots(TArray<FString>& OutErrors)
{
	TArray<FShot> Out;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Help/shots.json"));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutErrors.Add(TEXT("no ") + Path);
		return Out;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		OutErrors.Add(Path + TEXT(" isn't JSON"));
		return Out;
	}
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root->TryGetArrayField(TEXT("shots"), List)) return Out;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid()) continue;
		FShot S;
		O->TryGetStringField(TEXT("id"), S.Id);
		O->TryGetStringField(TEXT("map"), S.Map);
		O->TryGetStringField(TEXT("subject"), S.Subject);
		O->TryGetStringField(TEXT("help"), S.Help);
		O->TryGetStringField(TEXT("search"), S.Search);
		O->TryGetStringField(TEXT("caption"), S.Caption);
		S.From = Vec(O, TEXT("from"), S.From);
		S.Look = Vec(O, TEXT("look"), S.Look);
		double N = 0.0;
		if (O->TryGetNumberField(TEXT("fov"), N)) S.Fov = N;
		if (O->TryGetNumberField(TEXT("wait"), N)) S.Wait = N;
		O->TryGetBoolField(TEXT("hud"), S.bHud);
		O->TryGetStringArrayField(TEXT("commands"), S.Commands);
		if (S.Id.IsEmpty() || S.Map.IsEmpty()) OutErrors.Add(TEXT("a shot without an id or a map"));
		else Out.Add(S);
	}
	return Out;
}

// ---- taking them ----

ADIHelpShots::ADIHelpShots()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ADIHelpShots::Quit()
{
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST help shots done: %d taken, %d failed"), Passed, Failed);
	Phase = EPhase::Done;
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
	SetActorTickEnabled(false);
}

bool ADIHelpShots::Check()
{
	// The help itself, as a player would meet it: every topic read, the contents, a few searches, the
	// screen opened on every topic.
	TSharedRef<FDIHelpLibrary> L = FDIHelpLibrary::Get();
	const DeadIronHelp::Library& Lib = L->Lib();
	bool bOk = true;
	if (Lib.Topics().empty())
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED help:topics: none read from Data/Help/Topics"));
		return false;
	}
	UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS help:topics %d in %d sections"), (int32)Lib.Topics().size(), (int32)Lib.Contents().size());
	for (const std::string& P : Lib.Problems())
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED help:files: %s"), *FDIHelpLibrary::ToF(P));
		bOk = false;
	}
	for (const TCHAR* Q : {TEXT("winch"), TEXT("bleed screw"), TEXT("host"), TEXT("paint")})
	{
		const size_t N = Lib.Search(FDIHelpLibrary::ToS(Q)).size();
		if (N) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS help:search \"%s\" finds %d"), Q, (int32)N); }
		else { UE_LOG(LogDeadIron, Warning, TEXT("help:search \"%s\" finds nothing"), Q); }
	}
	ADIPlayerController* PC = Cast<ADIPlayerController>(GetWorld()->GetFirstPlayerController());
	if (!PC)
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED help:screen: no player controller"));
		return false;
	}
	PC->OpenHelp();
	TSharedPtr<SDIHelpScreen> Screen = PC->GetHelpScreen();
	if (!Screen.IsValid())
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED help:screen: F1's screen didn't open"));
		return false;
	}
	int32 Shown = 0;
	for (const DeadIronHelp::Topic& T : Lib.Topics())
	{
		Screen->ShowTopic(FDIHelpLibrary::ToF(T.Id));
		if (Screen->CurrentTopic() == FDIHelpLibrary::ToF(T.Id)) ++Shown;
	}
	Screen->SetQuery(TEXT("winch"));
	PC->CloseHelp();
	const bool bClosed = !PC->IsHelpUp();
	if (Shown == (int32)Lib.Topics().size() && bClosed) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS help:screen opened, showed all %d topics, closed"), Shown); }
	else
	{
		UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED help:screen: showed %d of %d topics%s"), Shown, (int32)Lib.Topics().size(), bClosed ? TEXT("") : TEXT(", wouldn't close"));
		bOk = false;
	}
	return bOk;
}

void ADIHelpShots::Place(const FShot& S)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ADIPlayerController* DIPC = Cast<ADIPlayerController>(PC);
	if (DIPC) DIPC->CloseHelp();
	for (const FString& C : S.Commands)
		if (PC) PC->ConsoleCommand(C, false);
	if (S.Subject == TEXT("view"))
	{
		// What the player sees from where they stand.
		if (PC && PC->GetPawn()) PC->SetViewTarget(PC->GetPawn());
	}
	else if (!S.Subject.IsEmpty() || S.Help.IsEmpty())
	{
		AActor* Subject = S.Subject.StartsWith(TEXT("at:")) ? nullptr : FindSubject(World, S.Subject);
		FTransform Frame = Subject ? Subject->GetActorTransform() : FTransform::Identity;
		if (!Subject && !S.Subject.StartsWith(TEXT("at:")))
		{
			Pending.Reset();
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED helpshot:%s: nothing in %s matches \"%s\""), *S.Id, *ShortMap(World), *S.Subject);
			++Failed;
			return;
		}
		Frame.SetScale3D(FVector::OneVector);
		const FVector At = Frame.TransformPosition(S.From);
		const FVector LookAt = Frame.TransformPosition(S.Look);
		if (!Camera) Camera = World->SpawnActor<ACameraActor>();
		if (Camera)
		{
			Camera->SetActorLocationAndRotation(At, (LookAt - At).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(S.Fov);
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
			if (PC) PC->SetViewTarget(Camera);
		}
	}
	if (PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = S.bHud;
	if (!S.Help.IsEmpty() && DIPC)
	{
		DIPC->OpenHelp(S.Help);
		if (TSharedPtr<SDIHelpScreen> Screen = DIPC->GetHelpScreen())
			if (!S.Search.IsEmpty()) Screen->SetQuery(S.Search);
	}
	Pending = FDIHelpLibrary::CapturedDir() / S.Id + TEXT(".png");
}

void ADIHelpShots::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Phase == EPhase::Done) return;
	if (bCheckOnly)
	{
		if (Age < 3.0) return;
		Check();
		return Quit();
	}
	switch (Phase)
	{
	case EPhase::Settle:
		if (Age < SettleSeconds) return;
		Check();
		IFileManager::Get().MakeDirectory(*FDIHelpLibrary::CapturedDir(), true);
		Phase = EPhase::Placed;
		Next = 0;
		PhaseAt = -1.0;
		return;
	case EPhase::Placed:
		if (PhaseAt < 0.0)
		{
			if (Next >= Shots.Num()) return Quit();
			Place(Shots[Next]);
			if (Pending.IsEmpty())
			{
				++Next;
				return;
			}
			IFileManager::Get().Delete(*Pending, false, true, true);
			PhaseAt = Age;
			return;
		}
		if (Age - PhaseAt < Shots[Next].Wait) return;
		// With the help up, the screenshot takes the UI too.
		FScreenshotRequest::RequestScreenshot(Pending, !Shots[Next].Help.IsEmpty() || Shots[Next].bHud, false);
		Phase = EPhase::Waiting;
		PhaseAt = Age;
		return;
	case EPhase::Waiting:
	{
		const FShot& S = Shots[Next];
		if (IFileManager::Get().FileSize(*Pending) > 0)
		{
			UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS helpshot:%s -> %s"), *S.Id, *Pending);
			++Passed;
		}
		else if (Age - PhaseAt < WriteTimeout) return;
		else
		{
			UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED helpshot:%s: nothing written to %s"), *S.Id, *Pending);
			++Failed;
		}
		++Next;
		Phase = EPhase::Placed;
		PhaseAt = -1.0;
		return;
	}
	default:
		return;
	}
}
