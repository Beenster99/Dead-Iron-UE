#include "Contracts/DIContractPinboard.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Contracts/DIContractState.h"
#include "DeadIron.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace DIPinboardDetail
{
// The noticeboard's own model (Tools/shed/make_shed_models.py noticeboard()): 1.2 m wide, its cork
// 1.10 x 0.80 m, 5 cm in from the frame's foot, its face 2.2 cm off the wall.
const double PinCorkFace = 0.0225, PinCorkFoot = 0.05;
// Text sizes on the paper, cm.
const float PinTitleSize = 1.75f, PinBodySize = 1.05f, PinStampSize = 2.3f;
const double PinMargin = 0.009;
const FColor PinInk(22, 19, 16), PinRed(170, 24, 18);

FString PinLines(const std::vector<std::string>& L)
{
	FString S;
	for (size_t I = 0; I < L.size(); ++I) S += (I ? TEXT("\n") : TEXT("")) + FString(UTF8_TO_TCHAR(L[I].c_str()));
	return S;
}

// How to turn one of the notes' models so it lies on the board, whichever way the importer laid its
// axes (as the hoist reads its trolley's): a sheet is thinnest face to back and longest top to bottom; a
// pin is longest along its shank, its point at its origin.
FQuat PinTurn(const UStaticMesh* Mesh, const FVector& Front, const FVector& Up, const FVector& Side, bool bPin)
{
	if (!Mesh) return FRotationMatrix::MakeFromXZ(Front, Up).ToQuat();
	const FBox B = Mesh->GetBoundingBox();
	const FVector Ext = B.GetSize();
	int32 Least = 0, Most = 0;
	for (int32 K = 1; K < 3; ++K)
	{
		if (Ext[K] < Ext[Least]) Least = K;
		if (Ext[K] > Ext[Most]) Most = K;
	}
	FVector Ax[3];
	if (bPin)
	{
		const int32 A = (Most + 1) % 3, C = (Most + 2) % 3;
		Ax[Most] = B.Max[Most] > -B.Min[Most] ? Front : -Front;
		Ax[A] = Up;
		Ax[C] = Side;
	}
	else
	{
		if (Most == Least) Most = (Least + 1) % 3;
		const int32 Mid = 3 - Least - Most;
		Ax[Least] = Front;
		Ax[Most] = Up;
		Ax[Mid] = Side;
	}
	// (A turn, not a mirror: flip an axis the model is the same along.)
	if (FVector::DotProduct(FVector::CrossProduct(Ax[0], Ax[1]), Ax[2]) < 0.0)
	{
		const int32 Flip = bPin ? (Most + 2) % 3 : 3 - Least - Most;
		Ax[Flip] = -Ax[Flip];
	}
	return FMatrix(Ax[0], Ax[1], Ax[2], FVector::ZeroVector).ToQuat();
}
} // namespace DIPinboardDetail
using namespace DIPinboardDetail;

ADIContractPinboard::ADIContractPinboard()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

ADIContractPinboard* ADIContractPinboard::Of(const AActor* Board)
{
	if (!Board || !Board->GetWorld()) return nullptr;
	for (TActorIterator<ADIContractPinboard> It(Board->GetWorld()); It; ++It)
		if (It->On.Get() == Board) return *It;
	return nullptr;
}

bool ADIContractPinboard::Hang(AActor* InBoard)
{
	const UStaticMeshComponent* Mesh = InBoard ? InBoard->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	if (!Mesh || !Mesh->GetStaticMesh()) return false;
	On = InBoard;
	// Which way the board faces is read off its own mesh, as the shed's builder reads the importer's
	// frame: it is thin front to back, and its back (on the wall) is at its origin, so the thin axis'
	// long side is its front. Its foot is the mesh's lowest point, its middle the middle of its width.
	const FBox B = Mesh->GetStaticMesh()->GetBoundingBox();
	const FVector Size = B.GetSize();
	const int32 Thin = Size.X < Size.Y ? 0 : 1, Wide = 1 - Thin;
	FVector FrontLocal = FVector::ZeroVector, Foot = FVector::ZeroVector;
	FrontLocal[Thin] = B.Max[Thin] > -B.Min[Thin] ? 1.0 : -1.0;
	Foot[Wide] = 0.5 * (B.Min[Wide] + B.Max[Wide]);
	Foot[Thin] = FrontLocal[Thin] > 0.0 ? B.Min[Thin] : B.Max[Thin];
	Foot.Z = B.Min.Z;
	const FTransform T = Mesh->GetComponentTransform();
	Outward = T.TransformVector(FrontLocal).GetSafeNormal2D();
	if (Outward.IsNearlyZero()) return false;
	Upward = FVector::UpVector;
	// (Your right as you face the board.)
	Right = FVector::CrossProduct(Outward, Upward).GetSafeNormal();
	const DeadIronContracts::PinTuning& PT = Layout.Tuning();
	Corner = T.TransformPosition(Foot) + Upward * (PinCorkFoot * 100.0) + Outward * (PinCorkFace * 100.0) - Right * (0.5 * PT.CorkW * 100.0);
	SetActorLocation(Corner);
	Make();
	Draw();
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] contracts: pinned notes on the noticeboard at %s, facing %s."), *Corner.ToCompactString(), *Outward.ToCompactString());
	return true;
}

void ADIContractPinboard::Make()
{
	// The shed's own models, imported by Tools/shed/ue_shed.py as /Game/Shed/Props/<id>/SM_<id> (never the
	// engine's shapes: the release's props check fails on those). Without them (a level dressed before
	// they came in) the notes are their writing alone.
	auto Model = [](const TCHAR* Id) {
		const FString Path = FString::Printf(TEXT("/Game/Shed/Props/%s/SM_%s.SM_%s"), Id, Id, Id);
		return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	SheetMesh = Model(TEXT("note_sheet"));
	SlipMesh = Model(TEXT("note_slip"));
	PinMesh = Model(TEXT("note_pin"));
	if (!SheetMesh || !SlipMesh || !PinMesh) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] contracts: the pinned notes' models (note_sheet, note_slip, note_pin) aren't imported: run Tools/shed/ue_shed.py. The notes show as writing only.")); }
	auto Piece = [this](UStaticMesh* M) -> UStaticMeshComponent* {
		// (No component without its model: a mesh component with no mesh fails the props check too.)
		if (!M) return nullptr;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(GetRootComponent());
		C->RegisterComponent();
		C->SetVisibility(false);
		return C;
	};
	auto Words = [this](float Size, const FColor& C, EHorizTextAligment H, EVerticalTextAligment V) {
		UTextRenderComponent* T = NewObject<UTextRenderComponent>(this);
		T->SetHorizontalAlignment(H);
		T->SetVerticalAlignment(V);
		T->SetWorldSize(Size);
		T->SetTextRenderColor(C);
		T->SetCastShadow(false);
		T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		T->SetMobility(EComponentMobility::Movable);
		T->SetupAttachment(GetRootComponent());
		T->RegisterComponent();
		T->SetVisibility(false);
		return T;
	};
	Notes.SetNum(Layout.Slots());
	for (FDIPinnedNote& N : Notes)
	{
		N.Paper = SheetMesh && SlipMesh ? Piece(SheetMesh) : nullptr;
		N.Pin = Piece(PinMesh);
		N.Title = Words(PinTitleSize, PinInk, EHTA_Left, EVRTA_TextTop);
		N.Body = Words(PinBodySize, PinInk, EHTA_Left, EVRTA_TextTop);
		N.Stamp = Words(PinStampSize, PinRed, EHTA_Center, EVRTA_TextCenter);
	}
}

void ADIContractPinboard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!On.IsValid())
	{
		Destroy();
		return;
	}
	// Drawn again when the list changes, and every half minute for the clocks.
	const ADIContractState* S = ADIContractState::Find(this);
	const double T = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (S && (S->Seen != DrawnFrom || T - DrawnAt > 30.0)) Draw();
}

void ADIContractPinboard::Draw()
{
	const ADIContractState* S = ADIContractState::Find(this);
	std::vector<DeadIronContracts::PinIn> In;
	if (S)
	{
		DrawnFrom = S->Seen;
		for (const FDIContractView& V : S->Contracts)
		{
			DeadIronContracts::PinIn P;
			P.Id = V.Id;
			P.From = DeadIronContracts::Source(V.Source);
			P.At = DeadIronContracts::Stage(V.Stage);
			P.Tier = V.Tier;
			P.Pay = V.Pay;
			P.Parts = V.Parts;
			P.Title = TCHAR_TO_UTF8(*V.Title);
			// (L1: what the job needs leads, so it isn't cut off the bottom of a long brief.)
			P.Brief = TCHAR_TO_UTF8(*(V.NeedsLine.IsEmpty() ? V.Brief : V.NeedsLine + TEXT(" ") + V.Brief));
			// [Bikes M6] A surveyed wreck's job sheet is pinned over the brief on the cork (what to carry it on, the
			// winch, what to bring): the full sheet is on the board's page.
			if (V.JobSheet.Num() > 1)
			{
				TArray<FString> Sheet = V.JobSheet;
				Sheet.RemoveAt(0);
				P.Brief = TCHAR_TO_UTF8(*FString::Join(Sheet, TEXT(" ")));
			}
			P.Caller = TCHAR_TO_UTF8(*V.Caller);
			P.Where = TCHAR_TO_UTF8(*V.Place);
			if (V.bHasWedge)
			{
				DeadIronContracts::Wedge W;
				W.FromX = V.WedgeFromX;
				W.FromZ = V.WedgeFromZ;
				W.BearingMin = V.BearingMin;
				W.BearingMax = V.BearingMax;
				W.DistMin = V.DistMin;
				W.DistMax = V.DistMax;
				P.Where = DeadIronContracts::Describe(W, P.Where.empty() ? std::string("the yard") : P.Where);
			}
			P.TakenBy = TCHAR_TO_UTF8(*V.TakenBy);
			P.BoardLeft = V.BoardSeconds > 0.0 ? FMath::Max(1.0, V.BoardLeft(S->Now)) : 0.0;
			P.WorkSeconds = V.WorkSeconds;
			P.WorkLeft = V.WorkLeft(S->Now);
			In.push_back(P);
		}
	}
	DrawnAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const std::vector<DeadIronContracts::PinNote>& Pinned = Layout.Pin(In);
	TArray<bool> Used;
	Used.Init(false, Notes.Num());
	Up = 0;
	for (const DeadIronContracts::PinNote& P : Pinned)
	{
		if (!Notes.IsValidIndex(P.Slot)) continue;
		FDIPinnedNote& N = Notes[P.Slot];
		Used[P.Slot] = true;
		++Up;
		N.Id = P.Id;
		// The note's own right and up, tilted on its pin; each a hair further off the cork than the last,
		// so no two sheets share a plane.
		const double A = FMath::DegreesToRadians(P.Tilt);
		const FVector R = Right * FMath::Cos(A) - Upward * FMath::Sin(A);
		const FVector U = Upward * FMath::Cos(A) + Right * FMath::Sin(A);
		const FVector Mid = Corner + Right * (P.X * 100.0) + Upward * (P.Y * 100.0) + Outward * (0.12 + 0.04 * P.Slot);
		const FRotator Rot = FRotationMatrix::MakeFromXZ(Outward, U).Rotator();
		UStaticMesh* PaperMesh = P.bSlip ? SlipMesh : SheetMesh;
		if (N.Paper)
		{
			if (N.Paper->GetStaticMesh() != PaperMesh) N.Paper->SetStaticMesh(PaperMesh);
			N.Paper->SetWorldLocationAndRotation(Mid, PinTurn(PaperMesh, Outward, U, R, false));
			N.Paper->SetVisibility(true);
		}
		const FVector Top = Mid + U * ((0.5 * P.H - 0.013) * 100.0);
		if (N.Pin)
		{
			N.Pin->SetWorldLocationAndRotation(Top - Outward * 0.6, PinTurn(PinMesh, Outward, U, R, true));
			N.Pin->SetVisibility(true);
		}
		const FVector TextAt = Mid - R * ((0.5 * P.W - PinMargin) * 100.0) + Outward * 0.15;
		const double TitleTop = 0.5 * P.H - 0.028;
		N.Title->SetWorldLocationAndRotation(TextAt + U * (TitleTop * 100.0), Rot);
		N.Title->SetText(FText::FromString(PinLines(P.Title)));
		const double BodyTop = TitleTop - 0.0215 * double(FMath::Max<size_t>(1, P.Title.size())) - 0.004;
		N.Body->SetWorldLocationAndRotation(TextAt + U * (BodyTop * 100.0), Rot);
		N.Body->SetText(FText::FromString(PinLines(P.Body)));
		N.Body->SetTextRenderColor(P.bLate ? PinRed : PinInk);
		// TAKEN across the foot of the note, a little askew, as if stamped.
		const double SA = FMath::DegreesToRadians(P.Tilt - 7.0);
		const FVector SU = Upward * FMath::Cos(SA) + Right * FMath::Sin(SA);
		N.Stamp->SetWorldLocationAndRotation(Mid - U * ((0.5 * P.H - 0.022) * 100.0) + Outward * 0.2, FRotationMatrix::MakeFromXZ(Outward, SU).Rotator());
		N.Stamp->SetText(FText::FromString(P.bTaken ? TEXT("TAKEN") : TEXT("")));
		N.Title->SetVisibility(true);
		N.Body->SetVisibility(true);
		N.Stamp->SetVisibility(P.bTaken);
	}
	for (int32 I = 0; I < Notes.Num(); ++I)
	{
		if (Used[I]) continue;
		FDIPinnedNote& N = Notes[I];
		N.Id = 0;
		if (N.Paper) N.Paper->SetVisibility(false);
		if (N.Pin) N.Pin->SetVisibility(false);
		if (N.Title) N.Title->SetVisibility(false);
		if (N.Body) N.Body->SetVisibility(false);
		if (N.Stamp) N.Stamp->SetVisibility(false);
	}
}

bool ADIContractPinboard::Shows(int32 ContractId, const FString& TitleWord) const
{
	for (const FDIPinnedNote& N : Notes)
		if (N.Id == ContractId && N.Title && N.Title->IsVisible() && N.Title && N.Title->Text.ToString().Replace(TEXT("\n"), TEXT(" ")).Contains(TitleWord)) return true;
	return false;
}

bool ADIContractPinboard::ShowsTaken(int32 ContractId) const
{
	for (const FDIPinnedNote& N : Notes)
		if (N.Id == ContractId && N.Stamp && N.Stamp->IsVisible()) return true;
	return false;
}
