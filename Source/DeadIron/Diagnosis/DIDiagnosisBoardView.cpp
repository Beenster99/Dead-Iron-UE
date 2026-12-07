#include "Diagnosis/DIDiagnosisBoardView.h"
#include "Shed/DIShedLights.h"
#include "Weather/DIWeather.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "DeadIron.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Diagnosis/SDIFlowChart.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Vehicle/DITruck.h"

using namespace DeadIronDiagnosis;

namespace DIBoardViewDetail
{
// The board's own model (Tools/diagnosis/blender_board.py fault_board, cm from the middle of its foot on the
// wall): the white face inside the frame 235 cm across and 145 cm up, its middle 76.5 cm up, 2.2 cm off the
// wall. The chart is drawn on it 232 by 142 cm (inside the rails), 1.5 mm proud of the enamel.
const double ViewFaceMid = 76.5, ViewFaceOut = 2.35;
const float ViewPixelsX = 1880.f, ViewPixelsY = 1150.f, ViewCmPerPixel = 232.f / 1880.f;
} // namespace DIBoardViewDetail
using namespace DIBoardViewDetail;

ADIDiagnosisBoardView::ADIDiagnosisBoardView()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

ADIDiagnosisBoardView* ADIDiagnosisBoardView::Of(const AActor* Board)
{
	if (!Board || !Board->GetWorld()) return nullptr;
	for (TActorIterator<ADIDiagnosisBoardView> It(Board->GetWorld()); It; ++It)
		if (It->On.Get() == Board) return *It;
	return nullptr;
}

bool ADIDiagnosisBoardView::Hang(AActor* InBoard)
{
	const UStaticMeshComponent* Mesh = InBoard ? InBoard->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	if (!Mesh || !Mesh->GetStaticMesh()) return false;
	On = InBoard;
	// Which way it faces, from its own mesh (as Contracts/DIContractPinboard::Hang): thin front to back, its
	// back on the wall at its origin; its origin is the middle of its foot.
	const FBox B = Mesh->GetStaticMesh()->GetBoundingBox();
	const FVector Size = B.GetSize();
	const int32 Thin = Size.X < Size.Y ? 0 : 1;
	FVector FrontLocal = FVector::ZeroVector, Foot = FVector::ZeroVector;
	FrontLocal[Thin] = B.Max[Thin] > -B.Min[Thin] ? 1.0 : -1.0;
	Foot[Thin] = FrontLocal[Thin] > 0.0 ? B.Min[Thin] : B.Max[Thin];
	Foot.Z = B.Min.Z;
	const FTransform T = Mesh->GetComponentTransform();
	Outward = T.TransformVector(FrontLocal).GetSafeNormal2D();
	if (Outward.IsNearlyZero()) return false;
	Right = FVector::CrossProduct(Outward, FVector::UpVector).GetSafeNormal();
	Corner = T.TransformPosition(Foot);
	SetActorLocation(Corner);
	// The chart, drawn into a widget on the face: only when it changes (a manual redraw), so the board costs
	// nothing a frame while the card stands still.
	Chart = SNew(SDIFlowChart).Width(ViewPixelsX).Height(ViewPixelsY).bHeader(true);
	Face = NewObject<UWidgetComponent>(this);
	Face->SetWidgetSpace(EWidgetSpace::World);
	Face->SetDrawSize(FVector2D(ViewPixelsX, ViewPixelsY));
	Face->SetPivot(FVector2D(0.5, 0.5));
	Face->SetManuallyRedraw(true);
	Face->SetTwoSided(false);
	Face->SetBlendMode(EWidgetBlendMode::Opaque);
	Face->SetCastShadow(false);
	Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Face->SetMobility(EComponentMobility::Movable);
	Face->SetupAttachment(GetRootComponent());
	Face->RegisterComponent();
	Face->SetSlateWidget(Chart);
	// (A widget faces along its X: out of the wall.)
	Face->SetWorldLocationAndRotation(Corner + FVector::UpVector * ViewFaceMid + Outward * ViewFaceOut, FRotationMatrix::MakeFromXZ(Outward, FVector::UpVector).Rotator());
	Face->SetWorldScale3D(FVector(1.0, ViewCmPerPixel, ViewCmPerPixel));
	Draw();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] diagnosis: writing on the fault-finding board at %s, facing %s"), *Corner.ToCompactString(), *Outward.ToCompactString());
	return true;
}

void ADIDiagnosisBoardView::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!On.IsValid())
	{
		Destroy();
		return;
	}
	// Written again when the board changes, and now and then (a truck drives into the bay).
	const UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	Since += DeltaSeconds;
	if (!D) return;
	const ADITruck* T = D->TruckInBay(D->Board().Bay);
	const FString Key = FString::Printf(TEXT("%u|%d|%s"), D->Revision(), D->Board().Bay, T ? *T->GetName() : TEXT("-"));
	if (Key != DrawnKey || Since > 5.f) Draw();
	// A white board, not a dark grey one (the person, 2026-12-03): the face is a widget, which glows rather
	// than takes the shed's light, and at the game's daylight exposure its white enamel showed dark grey.
	// So it glows as bright as a white board would be lit: by the day, and by the shed's lamps when they are on.
	if (Face)
	{
		const ADIWeather* Wx = ADIWeather::Get(this);
		const ADIShedLights* Sw = ADIShedLights::Find(this);
		const float Want = FaceGlowNight + FaceGlowDay * (Wx ? Wx->GetDayLight() : 1.f) + ((!Sw || Sw->IsOn()) ? FaceGlowLamps : 0.f);
		if (FMath::Abs(Want - FaceGlow) > 0.05f * FMath::Max(FaceGlow, 0.1f))
		{
			FaceGlow = Want;
			Face->SetTintColorAndOpacity(FLinearColor(Want, Want, Want, 1.f));
		}
	}
}

void ADIDiagnosisBoardView::Draw()
{
	Since = 0.f;
	const UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	if (!D || !Chart.IsValid()) return;
	const ADITruck* T = D->TruckInBay(D->Board().Bay);
	DrawnKey = FString::Printf(TEXT("%u|%d|%s"), D->Revision(), D->Board().Bay, T ? *T->GetName() : TEXT("-"));
	const FString Before = Chart->Written();
	Chart->SetSheet(D->SheetOf(T, true));
	if (Face && Chart->Written() != Before) Face->RequestRedraw();
}

FString ADIDiagnosisBoardView::Written() const
{
	return Chart.IsValid() ? Chart->Written() : FString();
}
