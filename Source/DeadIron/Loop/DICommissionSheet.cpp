#include "Loop/DICommissionSheet.h"

#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Vehicle/Cab.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"

namespace DICommissionSheetDetail
{
// The sheet on the dash: this far below the passenger's eye and this far ahead of it (m), and its writing.
constexpr double Below = 0.32, Ahead = 0.55;
constexpr float TitleSize = 1.1f, LineSize = 0.8f;   // cm a line
constexpr int32 Wrap = 44;                           // letters a line before it wraps
const FColor Ink(28, 30, 40);

// Lines wrapped at a word to Wrap letters.
FString Wrapped(const FString& In)
{
	FString Out;
	TArray<FString> Rows;
	In.ParseIntoArray(Rows, TEXT("\n"), false);
	for (const FString& Row : Rows)
	{
		FString Line;
		TArray<FString> Words;
		Row.ParseIntoArray(Words, TEXT(" "), true);
		for (const FString& W : Words)
		{
			if (!Line.IsEmpty() && Line.Len() + 1 + W.Len() > Wrap)
			{
				Out += Line + TEXT("\n");
				Line = TEXT("    ");
			}
			Line += (Line.IsEmpty() || Line.EndsWith(TEXT(" ")) ? TEXT("") : TEXT(" ")) + W;
		}
		Out += Line + TEXT("\n");
	}
	return Out;
}

// The sheet model turned to lie with its face along Front and its long side along Up (as the pinned notes
// read it: thinnest face to back, longest top to bottom, whichever way the importer laid its axes).
FQuat Turn(const UStaticMesh* Mesh, const FVector& Front, const FVector& Up, const FVector& Side)
{
	if (!Mesh) return FRotationMatrix::MakeFromXZ(Front, Up).ToQuat();
	const FVector Ext = Mesh->GetBoundingBox().GetSize();
	int32 Least = 0, Most = 0;
	for (int32 K = 1; K < 3; ++K)
	{
		if (Ext[K] < Ext[Least]) Least = K;
		if (Ext[K] > Ext[Most]) Most = K;
	}
	if (Most == Least) Most = (Least + 1) % 3;
	const int32 Mid = 3 - Least - Most;
	FVector Ax[3];
	Ax[Least] = Front;
	Ax[Most] = Up;
	Ax[Mid] = Side;
	FMatrix M = FMatrix::Identity;
	M.SetAxes(&Ax[0], &Ax[1], &Ax[2]);
	// (A mirror if the three as laid make a left-handed frame the wrong way round: turn Side over.)
	if (M.Determinant() < 0.0)
	{
		Ax[Mid] = -Side;
		M.SetAxes(&Ax[0], &Ax[1], &Ax[2]);
	}
	return M.ToQuat();
}
} // namespace DICommissionSheetDetail
using namespace DICommissionSheetDetail;

UDICommissionSheet::UDICommissionSheet()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UDICommissionSheet* UDICommissionSheet::Of(const AActor* Truck) { return Truck ? Truck->FindComponentByClass<UDICommissionSheet>() : nullptr; }

void UDICommissionSheet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDICommissionSheet, ContractId);
	DOREPLIFETIME(UDICommissionSheet, SheetTitle);
	DOREPLIFETIME(UDICommissionSheet, SheetLines);
	DOREPLIFETIME(UDICommissionSheet, bReady);
	DOREPLIFETIME(UDICommissionSheet, Customer);
	DOREPLIFETIME(UDICommissionSheet, ReadyPrice);
}

void UDICommissionSheet::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Paper) Paper->DestroyComponent();
	if (Writing) Writing->DestroyComponent();
	Super::EndPlay(Reason);
}

bool UDICommissionSheet::IsDrawn() const { return Writing && Writing->IsVisible() && !SheetLines.IsEmpty(); }

void UDICommissionSheet::HostSet(int32 InContract, const FString& InTitle, const FString& InLines)
{
	if (ContractId == InContract && SheetTitle == InTitle && SheetLines == InLines) return;
	ContractId = InContract;
	SheetTitle = InTitle;
	SheetLines = InLines;
	if (AActor* O = GetOwner()) O->ForceNetUpdate();
	Draw();
}

void UDICommissionSheet::HostReady(bool bOn, const FString& To, int32 InPrice)
{
	if (bReady == bOn && Customer == To && ReadyPrice == InPrice) return;
	bReady = bOn;
	Customer = To;
	ReadyPrice = InPrice;
	if (AActor* O = GetOwner()) O->ForceNetUpdate();
}

void UDICommissionSheet::HostClear()
{
	HostReady(false);
	HostSet(0, FString(), FString());
}

void UDICommissionSheet::OnRep_Sheet() { Draw(); }

bool UDICommissionSheet::Spot(FTransform& Out) const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	const DeadIronSim::CabSeat* Seat = T ? T->Seat() : nullptr;
	if (!Seat) return false;
	// (Design frame: m, +x right, +y up, -z forward.)
	const DeadIronSim::V3 Eye = Seat->PassengerEye;
	const DeadIronSim::V3 At(Eye.x, Eye.y - Below, Eye.z - Ahead);
	const FTransform F = T->DesignFrame();
	const FVector World = F.TransformPosition(DITruckFrame::ToUnreal(At));
	const FVector Viewer = F.TransformPosition(DITruckFrame::ToUnreal(Eye));
	const FVector Nose = F.TransformVector(DITruckFrame::DirToUnreal(DeadIronSim::V3(0, 0, -1))).GetSafeNormal();
	// Its face toward the passenger's eye; its top edge toward the windscreen.
	const FVector Front = (Viewer - World).GetSafeNormal();
	const FVector Up = (Nose - Front * FVector::DotProduct(Nose, Front)).GetSafeNormal();
	if (Front.IsNearlyZero() || Up.IsNearlyZero()) return false;
	Out = FTransform(FRotationMatrix::MakeFromXZ(Front, Up).ToQuat(), World);
	return true;
}

void UDICommissionSheet::Make()
{
	bTriedMake = true;
	AActor* O = GetOwner();
	USceneComponent* Root = O ? O->GetRootComponent() : nullptr;
	if (!Root) return;
	// The shed's own sheet of paper (Tools/shed/make_shed_models.py, imported by ue_shed.py); without it the
	// writing alone (never an engine shape: the release's props check fails on those).
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Shed/Props/note_sheet/SM_note_sheet.SM_note_sheet"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Paper = NewObject<UStaticMeshComponent>(O, TEXT("CommissionSheetPaper"));
		Paper->SetStaticMesh(M);
		Paper->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Paper->SetCastShadow(false);
		Paper->SetMobility(EComponentMobility::Movable);
		Paper->SetupAttachment(Root);
		Paper->RegisterComponent();
		Paper->SetVisibility(false);
	}
	else
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] commissions: the sheet's model (note_sheet) isn't imported: run Tools/shed/ue_shed.py. The job sheet shows as writing only."));
	}
	Writing = NewObject<UTextRenderComponent>(O, TEXT("CommissionSheetWriting"));
	Writing->SetHorizontalAlignment(EHTA_Left);
	Writing->SetVerticalAlignment(EVRTA_TextTop);
	Writing->SetWorldSize(LineSize);
	Writing->SetTextRenderColor(Ink);
	Writing->SetCastShadow(false);
	Writing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Writing->SetMobility(EComponentMobility::Movable);
	Writing->SetupAttachment(Root);
	Writing->RegisterComponent();
	Writing->SetVisibility(false);
}

void UDICommissionSheet::Draw()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!bTriedMake) Make();
	const bool bShow = !SheetLines.IsEmpty();
	FTransform At;
	if (!bShow || !Spot(At))
	{
		if (Paper) Paper->SetVisibility(false);
		if (Writing) Writing->SetVisibility(false);
		return;
	}
	const FVector Front = At.GetRotation().GetForwardVector(), Up = At.GetRotation().GetUpVector(), Side = At.GetRotation().GetRightVector();
	if (Paper)
	{
		Paper->SetWorldLocationAndRotation(At.GetLocation() + Front * 0.05, Turn(Paper->GetStaticMesh(), Front, Up, Side));
		Paper->SetVisibility(true);
	}
	if (Writing)
	{
		// From the sheet's top left corner (19 x 24 cm), a hair off its face.
		// (Read facing it, its left is along +Side: the text runs toward -Side, as the pinned notes do.)
		const FVector TopLeft = At.GetLocation() + Front * 0.2 + Up * 10.8 + Side * 8.6;
		Writing->SetWorldLocationAndRotation(TopLeft, At.GetRotation());
		Writing->SetText(FText::FromString(SheetTitle.ToUpper() + TEXT("\n") + Wrapped(SheetLines)));
		Writing->SetWorldSize(LineSize);
		Writing->SetVisibility(true);
	}
	(void)TitleSize;
}
