// Working rear-view mirrors: see DITruckMirrors.h.
#include "Vehicle/DITruckMirrors.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DIPartShapes.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIMirrors, Log, All);

namespace DIMirrorsDetail
{
const TCHAR* MaterialPath = TEXT("/Game/Vehicles/M_DIMirror.M_DIMirror");
constexpr int32 Size = 320;          // each mirror's picture (px square)
constexpr double OutCm = 0.15;       // the picture laid this far out of the glass

FVector Vec(const TSharedPtr<FJsonObject>& O, const TCHAR* Name)
{
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	if (!O->TryGetArrayField(Name, A) || A->Num() < 3) return FVector::ZeroVector;
	return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
}

DeadIronSim::V3 V(const FVector& P) { return DeadIronSim::V3(P.X, P.Y, P.Z); }

const FName Ids[2] = {TEXT("mirrorL"), TEXT("mirrorR")};
} // namespace DIMirrorsDetail

TStatId UDITruckMirrors::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDITruckMirrors, STATGROUP_Tickables); }

bool UDITruckMirrors::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDITruckMirrors::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	using namespace DIMirrorsDetail;
	FString Text;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Mirrors/glass.json"));
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogDIMirrors, Warning, TEXT("Data/Mirrors/glass.json didn't read: the mirrors show nothing"));
		return;
	}
	for (const TCHAR* Look : {TEXT("old"), TEXT("rebuild")})
	{
		const TSharedPtr<FJsonObject>* Kinds = nullptr;
		if (!Root->TryGetObjectField(Look, Kinds)) continue;
		for (const auto& K : (*Kinds)->Values)
		{
			const TSharedPtr<FJsonObject> Parts = K.Value->AsObject();
			if (!Parts) continue;
			for (const auto& P : Parts->Values)
			{
				const TSharedPtr<FJsonObject> G = P.Value->AsObject();
				if (!G) continue;
				FGlass Gl;
				Gl.Mid = Vec(G, TEXT("mid"));
				Gl.Out = Vec(G, TEXT("out"));
				Gl.Across = Vec(G, TEXT("across"));
				Gl.Up = Vec(G, TEXT("up"));
				const TArray<TSharedPtr<FJsonValue>>* H = nullptr;
				if (G->TryGetArrayField(TEXT("half"), H) && H->Num() >= 2) Gl.Half = FVector2D((*H)[0]->AsNumber(), (*H)[1]->AsNumber());
				GlassOf.Add(FString::Printf(TEXT("%s|%s|%s"), Look, *K.Key, *P.Key), Gl);
			}
		}
	}
	Material = LoadObject<UMaterialInterface>(nullptr, MaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Material)
	{
		UE_LOG(LogDIMirrors, Warning, TEXT("%s is missing (run Tools/vehicles/ue_build_mirror.py): the mirrors show nothing"), MaterialPath);
	}
}

void UDITruckMirrors::Deinitialize()
{
	Clear();
	Super::Deinitialize();
}

int32 UDITruckMirrors::Showing() const
{
	int32 N = 0;
	for (const FMirror& M : Mirrors)
		if (M.Quad.IsValid() && M.Quad->IsVisible()) ++N;
	return N;
}

void UDITruckMirrors::Clear()
{
	for (FMirror& M : Mirrors)
	{
		if (M.Quad.IsValid()) M.Quad->DestroyComponent();
		if (M.Capture.IsValid()) M.Capture->DestroyComponent();
	}
	Mirrors.Reset();
	For.Reset();
}

void UDITruckMirrors::Build(ADITruck* T)
{
	using namespace DIMirrorsDetail;
	Clear();
	For = T;
	if (!T || !Material) return;
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* C = T->PartMesh(Ids[i]);
		if (!C || !C->GetStaticMesh()) continue;
		const FString Look = DIPartShapes::IsRebuilt(C->GetStaticMesh()) ? TEXT("rebuild") : TEXT("old");
		const FGlass* G = GlassOf.Find(FString::Printf(TEXT("%s|%s|%s"), *Look, *T->Kind.ToString(), *Ids[i].ToString()));
		if (!G || G->Half.X <= 0.0 || G->Half.Y <= 0.0) continue;
		while (Targets.Num() <= i)
		{
			UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(this);
			RT->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA16f;
			RT->ClearColor = FLinearColor::Black;
			RT->InitAutoFormat(Size, Size);
			RT->UpdateResourceImmediate(true);
			Targets.Add(RT);
		}
		FMirror M;
		M.Part = C;
		M.Glass = *G;
		// The picture: a quad on the glass, in the mirror part's own mesh frame, so it goes where the mirror goes.
		UProceduralMeshComponent* Q = NewObject<UProceduralMeshComponent>(T);
		Q->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Q->SetCastShadow(false);
		Q->SetupAttachment(C);
		Q->RegisterComponent();
		const FVector Mid = G->Mid + G->Out * (OutCm / 100.0);
		const FVector2D H = G->Half;
		TArray<FVector> Pos;
		for (const FVector2D S : {FVector2D(-1, -1), FVector2D(1, -1), FVector2D(1, 1), FVector2D(-1, 1)})
			Pos.Add(DIPartShapes::ToMesh(T->Kind, V(Mid + G->Across * (S.X * H.X) + G->Up * (S.Y * H.Y))));
		const FVector N = DIPartShapes::DirToMesh(T->Kind, V(G->Out));
		TArray<FVector> Nrm = {N, N, N, N};
		TArray<FVector2D> Uv = {FVector2D(0, 1), FVector2D(1, 1), FVector2D(1, 0), FVector2D(0, 0)};
		// (Both windings: whichever way the part frame's mirror turns them, the face toward the eye is drawn.)
		TArray<int32> Tri = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};
		Q->CreateMeshSection_LinearColor(0, Pos, Tri, Nrm, Uv, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		UMaterialInstanceDynamic* Pic = UMaterialInstanceDynamic::Create(Material, Q);
		Pic->SetTextureParameterValue(TEXT("View"), Targets[i]);
		Q->SetMaterial(0, Pic);
		M.Quad = Q;
		M.Look = Pic;
		// The camera: placed each frame, captured in turn.
		USceneCaptureComponent2D* Cap = NewObject<USceneCaptureComponent2D>(T);
		Cap->SetUsingAbsoluteLocation(true);
		Cap->SetUsingAbsoluteRotation(true);
		Cap->SetupAttachment(T->GetRootComponent());
		Cap->bCaptureEveryFrame = false;
		Cap->bCaptureOnMovement = false;
		Cap->bAlwaysPersistRenderingState = true;
		Cap->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDRNoAlpha;
		Cap->TextureTarget = Targets[i];
		Cap->bEnableClipPlane = true;
		Cap->ShowFlags.SetMotionBlur(false);
		Cap->LODDistanceFactor = 2.f;
		Cap->MaxViewDistanceOverride = 40000.f;
		Cap->RegisterComponent();
		M.Capture = Cap;
		Mirrors.Add(M);
	}
	UE_LOG(LogDIMirrors, Display, TEXT("%s: %d working mirrors"), *T->Kind.ToString(), Mirrors.Num());
}

void UDITruckMirrors::Show(FMirror& M, const FVector& Eye, bool bCapture)
{
	using namespace DIMirrorsDetail;
	UStaticMeshComponent* C = M.Part.Get();
	UProceduralMeshComponent* Q = M.Quad.Get();
	USceneCaptureComponent2D* Cap = M.Capture.Get();
	ADITruck* T = For.Get();
	if (!C || !Q || !Cap || !T) return;
	// (A mirror off her, or hidden: nothing to show.)
	const bool bOn = ADITruck::PartShown(C);
	const FTransform& Tm = C->GetComponentTransform();
	const FGlass& G = M.Glass;
	const FVector Mw = Tm.TransformPosition(DIPartShapes::ToMesh(T->Kind, V(G.Mid)));
	const FVector Nw = Tm.TransformVectorNoScale(DIPartShapes::DirToMesh(T->Kind, V(G.Out))).GetSafeNormal();
	const double Front = FVector::DotProduct(Eye - Mw, Nw);
	if (!bOn || Front <= 1.0)
	{
		Q->SetVisibility(false);
		return;
	}
	Q->SetVisibility(true);
	// The eye seen in the glass: the capture stands there, looking at the glass.
	const FVector Ep = Eye - Nw * (2.0 * Front);
	const FVector F = (Mw - Ep).GetSafeNormal();
	const FRotator Rot = FRotationMatrix::MakeFromX(F).Rotator();
	const FVector R = FRotationMatrix(Rot).GetUnitAxis(EAxis::Y), U = FRotationMatrix(Rot).GetUnitAxis(EAxis::Z);
	FVector Wc[4];
	double TanH = 0.01;
	int32 k = 0;
	for (const FVector2D S : {FVector2D(-1, -1), FVector2D(1, -1), FVector2D(1, 1), FVector2D(-1, 1)})
	{
		Wc[k] = Tm.TransformPosition(DIPartShapes::ToMesh(T->Kind, V(G.Mid + G.Across * (S.X * G.Half.X) + G.Up * (S.Y * G.Half.Y))));
		const FVector D = Wc[k] - Ep;
		const double Z = FMath::Max(1.0, FVector::DotProduct(D, F));
		TanH = FMath::Max(TanH, FMath::Max(FMath::Abs(FVector::DotProduct(D, R)), FMath::Abs(FVector::DotProduct(D, U))) / Z);
		++k;
	}
	TanH *= 1.04;
	// Each corner's point in the picture, where the capture sees it.
	TArray<FVector2D> Uv;
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector D = Wc[i] - Ep;
		const double Z = FMath::Max(1.0, FVector::DotProduct(D, F));
		Uv.Add(FVector2D(0.5 + 0.5 * FVector::DotProduct(D, R) / (Z * TanH), 0.5 - 0.5 * FVector::DotProduct(D, U) / (Z * TanH)));
	}
	// (Its own four corners passed back unchanged: UE 5.8 takes an empty array as a section of no vertices and logs an
	// error for each update, 40-60 a second from a cab; 0.19.0's log had 4,886 of them.)
	TArray<FVector> Pos;
	if (const FProcMeshSection* Sec = Q->GetProcMeshSection(0))
		for (const FProcMeshVertex& Vx : Sec->ProcVertexBuffer) Pos.Add(Vx.Position);
	if (Pos.Num() == Uv.Num()) Q->UpdateMeshSection_LinearColor(0, Pos, TArray<FVector>(), Uv, TArray<FLinearColor>(), TArray<FProcMeshTangent>());
	if (!bCapture) return;
    // Keep the original alternating cadence for visible mirrors.
    // A near-plane crossing or an unavailable viewport always keeps the capture.
    static const bool bTestVisibility = !FParse::Param(FCommandLine::Get(), TEXT("DIAlwaysCaptureMirrors"));
    if (bTestVisibility)
    {
        APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
        int32 Width = 0, Height = 0;
        if (Viewer) Viewer->GetViewportSize(Width, Height);
        if (Viewer && Width > 0 && Height > 0)
        {
            bool Left = true, Right = true, Above = true, Below = true;
            for (const FVector& Corner : Wc)
            {
                FVector2D Pixel;
                if (!Viewer->ProjectWorldLocationToScreen(Corner, Pixel, true))
                {
                    Left = Right = Above = Below = false;
                    break;
                }
                Left &= Pixel.X < -0.04 * Width;
                Right &= Pixel.X > 1.04 * Width;
                Above &= Pixel.Y < -0.04 * Height;
                Below &= Pixel.Y > 1.04 * Height;
            }
            const bool bSkip = Left || Right || Above || Below;
            static int32 Checked = 0, Skipped = 0;
            Skipped += int32(bSkip);
            if (++Checked % 500 == 0)
            {
                UE_LOG(LogDIMirrors, Display, TEXT("Scout mirror captures outside view: %d of %d"), Skipped, Checked);
            }
            if (bSkip) return;
        }
    }

	Cap->SetWorldLocationAndRotation(Ep, Rot);
	Cap->FOVAngle = float(FMath::RadiansToDegrees(2.0 * FMath::Atan(TanH)));
	// (Nothing behind the glass: the mirror's own back, the door it stands off.)
	Cap->ClipPlaneBase = Mw;
	Cap->ClipPlaneNormal = Nw;
	Cap->CaptureScene();
}

void UDITruckMirrors::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	ADITruck* T = PC ? Cast<ADITruck>(PC->GetPawn()) : nullptr;
	if (!T || !T->InCabView() || !PC->PlayerCameraManager)
	{
		if (Mirrors.Num() || For.IsValid()) Clear();
		return;
	}
	if (!Material)
	{
		if (!bWarned)
		{
			UE_LOG(LogDIMirrors, Warning, TEXT("no mirror material: the mirrors show nothing"));
		}
		bWarned = true;
		return;
	}
	if (For.Get() != T) Build(T);
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	Turn = (Turn + 1) % FMath::Max(1, Mirrors.Num());
	for (int32 i = 0; i < Mirrors.Num(); ++i) Show(Mirrors[i], Eye, i == Turn);
}
