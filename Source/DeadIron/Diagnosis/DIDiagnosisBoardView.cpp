#include "Diagnosis/DIDiagnosisBoardView.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "DeadIron.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Vehicle/DITruck.h"

using namespace DeadIronDiagnosis;

namespace DIBoardViewDetail
{
// The board's own model (Tools/diagnosis/blender_board.py fault_board, cm from its origin, the middle of its
// foot on the wall): the white face from 70 cm left to 70 cm right, 3.9 to 85.6 cm up, 2.2 cm off the wall;
// the navy header strip above it to 99 cm, 2.35 cm off.
const double ViewFaceLeft = -70.0, ViewFaceTop = 83.0, ViewFaceOut = 2.32;
const double ViewHeadMid = 92.6, ViewHeadOut = 2.47;
const float ViewHeadSize = 5.2f, ViewTitleSize = 4.2f, ViewBodySize = 2.7f;
const int32 ViewWrap = 68;   // characters a body line holds
const FColor ViewWhite(236, 236, 232), ViewBlue(24, 52, 140), ViewBlack(20, 20, 24), ViewRed(170, 28, 22);

FString ViewUtf(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

// Splits a line at spaces so none is longer than ViewWrap.
FString ViewWrapped(const FString& S)
{
	FString Out, Line;
	TArray<FString> Words;
	S.ParseIntoArray(Words, TEXT(" "));
	for (const FString& W : Words)
	{
		if (Line.Len() > 0 && Line.Len() + 1 + W.Len() > ViewWrap)
		{
			Out += Line + TEXT("\n");
			Line.Reset();
		}
		Line += (Line.Len() ? TEXT(" ") : TEXT("")) + W;
	}
	return Out + Line;
}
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
	auto Words = [this](float WorldSize, const FColor& Colour, EHorizTextAligment HAlign, EVerticalTextAligment VAlign) {
		UTextRenderComponent* W = NewObject<UTextRenderComponent>(this);
		W->SetHorizontalAlignment(HAlign);
		W->SetVerticalAlignment(VAlign);
		W->SetWorldSize(WorldSize);
		W->SetTextRenderColor(Colour);
		W->SetCastShadow(false);
		W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		W->SetMobility(EComponentMobility::Movable);
		W->SetupAttachment(GetRootComponent());
		W->RegisterComponent();
		return W;
	};
	const FRotator Rot = FRotationMatrix::MakeFromXZ(Outward, FVector::UpVector).Rotator();
	Header = Words(ViewHeadSize, ViewWhite, EHTA_Left, EVRTA_TextCenter);
	Header->SetWorldLocationAndRotation(Corner + Right * ViewFaceLeft + FVector::UpVector * ViewHeadMid + Outward * ViewHeadOut, Rot);
	Header->SetText(FText::FromString(TEXT("FAULT FINDING")));
	BayBox = Words(ViewHeadSize, ViewWhite, EHTA_Right, EVRTA_TextCenter);
	BayBox->SetWorldLocationAndRotation(Corner - Right * ViewFaceLeft + FVector::UpVector * ViewHeadMid + Outward * ViewHeadOut, Rot);
	Title = Words(ViewTitleSize, ViewBlue, EHTA_Left, EVRTA_TextTop);
	Title->SetWorldLocationAndRotation(Corner + Right * ViewFaceLeft + FVector::UpVector * ViewFaceTop + Outward * ViewFaceOut, Rot);
	Body = Words(ViewBodySize, ViewBlack, EHTA_Left, EVRTA_TextTop);
	Body->SetWorldLocationAndRotation(Corner + Right * ViewFaceLeft + FVector::UpVector * (ViewFaceTop - 7.0) + Outward * ViewFaceOut, Rot);
	Suspects = Words(ViewBodySize, ViewRed, EHTA_Left, EVRTA_TextBottom);
	Suspects->SetWorldLocationAndRotation(Corner + Right * ViewFaceLeft + FVector::UpVector * 7.0 + Outward * ViewFaceOut, Rot);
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
}

void ADIDiagnosisBoardView::Draw()
{
	Since = 0.f;
	const UDIDiagnosisSubsystem* D = UDIDiagnosisSubsystem::Get(this);
	if (!D || !Header) return;
	const Charts& C = UDIDiagnosisSubsystem::Charts();
	const Board& Bd = D->Board();
	const ADITruck* T = D->TruckInBay(Bd.Bay);
	DrawnKey = FString::Printf(TEXT("%u|%d|%s"), D->Revision(), Bd.Bay, T ? *T->GetName() : TEXT("-"));
	BayBox->SetText(FText::FromString(FString::Printf(TEXT("[ BAY %d  v ]"), Bd.Bay)));
	FString TitleText, BodyText, SuspectText;
	const BoardCard* Card = D->CardOf(T);
	if (!T)
	{
		TitleText = FString::Printf(TEXT("Bay %d: no truck"), Bd.Bay);
		BodyText = ViewWrapped(TEXT("Bring a truck into the bay, or pick another bay on the board."));
	}
	else if (!Card || Card->K.Symptom.empty())
	{
		TitleText = FString::Printf(TEXT("%s: what does she do?"), *UDIDiagnosisSubsystem::TitleOf(T));
		BodyText = ViewWrapped(TEXT("Pick what she does on the board to start her card."));
	}
	else
	{
		const Vehicle V = UDIDiagnosisSubsystem::VehicleOf(T);
		const Symptom* Sy = C.SymptomById(Card->K.Symptom);
		TitleText = FString::Printf(TEXT("%s: %s"), *UDIDiagnosisSubsystem::TitleOf(T), Sy ? *ViewUtf(Sy->Title).ToLower() : *ViewUtf(Card->K.Symptom));
		const CardView View = Evaluate(C, Card->K, V);
		TArray<FString> Lines;
		switch (View.State)
		{
		case ECardState::Asking:
			if (View.Next) Lines.Add(ViewWrapped(TEXT("Q: ") + ViewUtf(View.Next->Ask)));
			break;
		case ECardState::Found:
			if (View.Found) Lines.Add(ViewWrapped(TEXT("FOUND: ") + ViewUtf(View.Found->Name)));
			break;
		case ECardState::Nothing:
			if (View.Likely) Lines.Add(ViewWrapped(TEXT("MORE THAN ONE FAULT? Likeliest first: ") + ViewUtf(View.Likely->Name)));
			else Lines.Add(ViewWrapped(TEXT("Nothing on this chart: take back an answer, or pick another thing she does.")));
			break;
		case ECardState::Several:
			Lines.Add(ViewWrapped(TEXT("The tests can't tell these apart: look at each one.")));
			break;
		default:
			break;
		}
		if (Card->K.Round > 0) Lines.Add(FString::Printf(TEXT("Tried her again %d time%s"), Card->K.Round, Card->K.Round == 1 ? TEXT("") : TEXT("s")));
		Lines.Add(TEXT(""));
		for (const Given& G : Card->K.Answers)
		{
			const Check* Ch = C.CheckById(G.Check);
			const Answer* A = Ch ? Ch->AnswerById(G.Answer) : nullptr;
			Lines.Add(ViewWrapped(FString::Printf(TEXT("- %s %s (%s%s)"), Ch ? *ViewUtf(Ch->Ask) : *ViewUtf(G.Check), A ? *ViewUtf(A->Say) : *ViewUtf(G.Answer), *ViewUtf(G.Who),
				G.bByTest ? TEXT(", tested") : TEXT(""))));
		}
		BodyText = FString::Join(Lines, TEXT("\n"));
		FString In;
		for (const Suspect* S : View.In) In += (In.IsEmpty() ? TEXT("") : TEXT(", ")) + ViewUtf(S->Name);
		SuspectText = In.IsEmpty() ? FString() : ViewWrapped(TEXT("Still suspected: ") + In);
	}
	Title->SetText(FText::FromString(TitleText));
	Body->SetText(FText::FromString(BodyText));
	Suspects->SetText(FText::FromString(SuspectText));
}

FString ADIDiagnosisBoardView::Written() const
{
	if (!Header) return FString();
	return Header->Text.ToString() + TEXT("\n") + BayBox->Text.ToString() + TEXT("\n") + Title->Text.ToString() + TEXT("\n") + Body->Text.ToString() + TEXT("\n") + Suspects->Text.ToString();
}
