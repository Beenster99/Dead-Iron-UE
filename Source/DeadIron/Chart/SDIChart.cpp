#include "Chart/SDIChart.h"

#include "Shed/DIBoardPages.h"
#include "Director/DIDirectorSubsystem.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Game/DIKeys.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Radio/CallIn.h"
#include "Radio/DIRadioHands.h"
#include "Radio/DIRadioPages.h"
#include "Race/DIRaceSubsystem.h"
#include "Radio/DIRadioState.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Upgrades/DIUpgradeSubsystem.h"
#include "Wreck/DIBeacon.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
FSlateFontInfo Font(int32 Size, bool bBold = false) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }
const FLinearColor Ink(0.11f, 0.09f, 0.07f);
const FLinearColor Paper(0.93f, 0.91f, 0.85f);
const FLinearColor Board(0.20f, 0.22f, 0.20f, 0.97f);
const FLinearColor Faint(0.30f, 0.27f, 0.23f);
const FLinearColor Pencil(0.22f, 0.22f, 0.25f, 0.85f);
const FLinearColor PencilFaint(0.22f, 0.22f, 0.25f, 0.4f);
const FLinearColor RedInk(0.70f, 0.10f, 0.08f);
const FLinearColor BlueInk(0.10f, 0.25f, 0.62f, 0.9f);
const FLinearColor PlotInk(0.08f, 0.45f, 0.18f, 0.95f);

DeadIronRadio::Wedge FromRep(const FDIRadioWedge& W)
{
	DeadIronRadio::Wedge O;
	O.FromX = W.FromX;
	O.FromZ = W.FromZ;
	O.BearingMin = W.BearingMin;
	O.BearingMax = W.BearingMax;
	O.DistMin = W.DistMin;
	O.DistMax = W.DistMax;
	return O;
}

// The way a pawn faces as a bearing (degrees from north, clockwise): Unreal's yaw 0 is east (+X), 90 south.
double BearingOf(const APawn* P)
{
	if (!P) return 0.0;
	FRotator R = P->GetActorRotation();
	if (const APlayerController* PC = Cast<APlayerController>(P->GetController())) R = PC->GetControlRotation();
	double B = FMath::Fmod(double(R.Yaw) + 90.0, 360.0);
	return B < 0 ? B + 360.0 : B;
}

const TCHAR* SourceWord(uint8 S) { return S == 1 ? TEXT("CB") : S == 2 ? TEXT("come upon") : TEXT("board"); }
} // namespace

// ---- the sheet ----

void SDIChartView::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	Sheet.DrawAs = ESlateBrushDrawType::Image;
	// Start on where you are, a few kilometres across.
	const UDIRadioHands* H = Hands.Get();
	const APawn* P = H ? H->Pawn() : nullptr;
	if (P)
	{
		const DeadIronDirector::Point At = UDIDirectorSubsystem::ToSim(P->GetActorLocation());
		LookAt(At.X, At.Z, 2.5);
	}
}

void SDIChartView::LookAt(double X, double Z, double Zoom)
{
	const UDIDirectorSubsystem* D = Hands.IsValid() ? UDIDirectorSubsystem::Get(Hands.Get()) : nullptr;
	if (!D || !D->IsReady()) return;
	D->Sheet().ToSheet(X, Z, CU, CV);
	Span = 1.0 / FMath::Max(1.0, Zoom);
	Clamp();
}

void SDIChartView::ZoomBy(double Factor)
{
	Span = FMath::Clamp(Span / Factor, 0.04, 1.0);
	Clamp();
}

void SDIChartView::Clamp()
{
	const double H = Span * 0.5;
	CU = FMath::Clamp(CU, H, 1.0 - H);
	CV = FMath::Clamp(CV, H, 1.0 - H);
}

FVector2D SDIChartView::ToLocal(double X, double Z, const FVector2D& Size) const
{
	const UDIDirectorSubsystem* D = Hands.IsValid() ? UDIDirectorSubsystem::Get(Hands.Get()) : nullptr;
	double U = 0, V = 0;
	if (D) D->Sheet().ToSheet(X, Z, U, V);
	return FVector2D((U - (CU - Span * 0.5)) / Span * Size.X, (V - (CV - Span * 0.5)) / Span * Size.Y);
}

void SDIChartView::ToSim(const FVector2D& L, const FVector2D& Size, double& X, double& Z) const
{
	const UDIDirectorSubsystem* D = Hands.IsValid() ? UDIDirectorSubsystem::Get(Hands.Get()) : nullptr;
	const double U = CU - Span * 0.5 + L.X / Size.X * Span, V = CV - Span * 0.5 + L.Y / Size.Y * Span;
	X = Z = 0;
	if (D) D->Sheet().ToGround(U, V, X, Z);
}

int32 SDIChartView::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const UDIRadioHands* H = Hands.Get();
	const UDIDirectorSubsystem* D = H ? UDIDirectorSubsystem::Get(H) : nullptr;
	const FVector2D Size = G.GetLocalSize();
	if (!D || !D->IsReady() || !D->SheetTexture()) return LayerId;
	const ADIRadioState* State = ADIRadioState::Find(H);

	// The sheet, the part of it in view: its ground alone, the top layers drawn over it sharp at this zoom.
	UTexture2D* Ground = D->GroundTexture();
	Sheet.SetResourceObject(Ground ? Ground : D->SheetTexture());
	Sheet.ImageSize = FVector2D(D->Sheet().Pixels, D->Sheet().Pixels);
	Sheet.SetUVRegion(FBox2f(FVector2f(float(CU - Span * 0.5), float(CV - Span * 0.5)), FVector2f(float(CU + Span * 0.5), float(CV + Span * 0.5))));
	FSlateDrawElement::MakeBox(Out, LayerId, G.ToPaintGeometry(), &Sheet, ESlateDrawEffect::None, FLinearColor::White);
	++LayerId;
	// The top layers (Sim/Chart/MapLayers): roads, tracks, burns, trails, walls, fences, bridges, fords, gates, jumps.
	if (Ground && Size.X > 1 && Size.Y > 1)
	{
		const FVector4d Key(CU, CV, Span, Size.X * 8192.0 + Size.Y);
		if (Key != StrokesFor)
		{
			StrokesFor = Key;
			const DeadIronChart::Sheet& Sh = D->Sheet();
			DeadIronChart::View V;
			Sh.ToGround(CU - Span * 0.5, CV - Span * 0.5, V.X0, V.Z0);
			V.W = Size.X;
			V.H = Size.Y;
			V.Mx = Span * Sh.Size / Size.X;
			V.Mz = Span * Sh.Size / Size.Y;
			D->MapLayers().Draw(V, Strokes);
		}
		for (const DeadIronChart::Stroke& St : Strokes)
		{
			StrokePts.Reset(int32(St.P.size() / 2));
			for (size_t K = 0; K + 1 < St.P.size(); K += 2) StrokePts.Add(FVector2f(St.P[K], St.P[K + 1]));
			FLinearColor C = FLinearColor::FromSRGBColor(FColor(St.R, St.G, St.B));
			C.A = St.A;
			FSlateDrawElement::MakeLines(Out, LayerId, G.ToPaintGeometry(), StrokePts, ESlateDrawEffect::None, C, true, St.Thick);
		}
		++LayerId;
	}

	auto Line = [&](const TArray<FVector2f>& Pts, const FLinearColor& C, float Thick) {
		if (Pts.Num() >= 2) FSlateDrawElement::MakeLines(Out, LayerId, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, Thick);
	};
	auto Text = [&](const FString& S, const FVector2D& At, int32 Sz, const FLinearColor& C) {
		FSlateDrawElement::MakeText(Out, LayerId + 1, G.ToPaintGeometry(FVector2f(400.f, 30.f), FSlateLayoutTransform(FVector2f(At))), S, Font(Sz, true), ESlateDrawEffect::None, C);
	};
	auto Local = [&](double X, double Z) { const FVector2D P = ToLocal(X, Z, Size); return FVector2f(float(P.X), float(P.Y)); };

	// The National Grid (Sim/Chart/Grid): kilometre lines numbered on the edges as on an OS sheet, and the
	// 100 m lines between them once you're close enough in to read them.
	{
		const DeadIronChart::Grid& Gr = D->MapGrid();
		double Xa, Za, Xb, Zb;
		ToSim(FVector2D(0, 0), Size, Xa, Za);
		ToSim(Size, Size, Xb, Zb);
		double Ea, Na, Eb, Nb;
		Gr.ToGrid(Xa, Za, Ea, Na);   // the view's north-west corner
		Gr.ToGrid(Xb, Zb, Eb, Nb);   // and its south-east
		const double Step = DeadIronChart::LineStep(Xb - Xa, Size.X);
		const FLinearColor Major(0.16f, 0.18f, 0.23f, 0.45f), Minor(0.16f, 0.18f, 0.23f, 0.16f);
		auto IsKm = [](double M) { return FMath::Abs(M / 1000.0 - FMath::RoundToDouble(M / 1000.0)) < 1e-6; };
		for (double E = FMath::CeilToDouble(Ea / Step) * Step; E <= Eb; E += Step)
		{
			double X, Z;
			Gr.ToSim(E, Na, X, Z);
			const bool bKm = IsKm(E);
			const FVector2f P = Local(X, Z);
			Line({FVector2f(P.X, 0.f), FVector2f(P.X, float(Size.Y))}, bKm ? Major : Minor, bKm ? 1.f : 0.5f);
			if (bKm && P.X > 16 && P.X < Size.X - 24)
			{
				const FString L = FString::Printf(TEXT("%02d"), DeadIronChart::Grid::KmLabel(E));
				Text(L, FVector2D(P.X + 2, 3), 9, Faint);
				Text(L, FVector2D(P.X + 2, Size.Y - 16), 9, Faint);
			}
		}
		for (double N = FMath::CeilToDouble(Nb / Step) * Step; N <= Na; N += Step)
		{
			double X, Z;
			Gr.ToSim(Ea, N, X, Z);
			const bool bKm = IsKm(N);
			const FVector2f P = Local(X, Z);
			Line({FVector2f(0.f, P.Y), FVector2f(float(Size.X), P.Y)}, bKm ? Major : Minor, bKm ? 1.f : 0.5f);
			if (bKm && P.Y > 16 && P.Y < Size.Y - 24)
			{
				const FString L = FString::Printf(TEXT("%02d"), DeadIronChart::Grid::KmLabel(N));
				Text(L, FVector2D(3, P.Y - 14), 9, Faint);
				Text(L, FVector2D(Size.X - 18, P.Y - 14), 9, Faint);
			}
		}
		// The 100 km square's letters, bottom left, as on a sheet's margin.
		const FString Sq = UTF8_TO_TCHAR(Gr.Square((Xa + Xb) * 0.5, (Za + Zb) * 0.5).c_str());
		if (!Sq.IsEmpty()) Text(Sq, FVector2D(6, Size.Y - 34), 14, Ink);
	}
	// North.
	Text(TEXT("N ^"), FVector2D(Size.X - 40, 6), 12, Ink);

	// Named places: the yard (red), the quarry, the shieling, the top of the hill.
	for (const DeadIronDirector::Landmark& L : D->MapFeatures().Landmarks)
	{
		const bool bYard = L.Kind == "yard";
		if (!bYard && L.Kind != "quarry" && L.Kind != "shieling" && L.Kind != "summit") continue;
		const FVector2f P = Local(L.X, L.Z);
		if (P.X < -50 || P.Y < -50 || P.X > Size.X + 50 || P.Y > Size.Y + 50) continue;
		const FLinearColor C = bYard ? RedInk : Ink;
		Line({P + FVector2f(-4, -4), P + FVector2f(4, -4), P + FVector2f(4, 4), P + FVector2f(-4, 4), P + FVector2f(-4, -4)}, C, 2.f);
		FString Name = FString(UTF8_TO_TCHAR(L.Name.c_str()));
		if (bYard) Name = TEXT("The yard");
		else if (Name.StartsWith(TEXT("the "))) Name[0] = TEXT('T');
		Text(Name, FVector2D(P.X + 7, P.Y - 8), 10, C);
	}

	// The CB's wedges and bearings: older calls faint, the latest for each job firm.
	if (State)
	{
		TMap<int32, int32> Latest;
		for (int32 I = 0; I < State->Calls().Num(); ++I)
			if (State->Calls()[I].Clue >= 0) Latest.Add(State->Calls()[I].Deal, I);
		for (int32 I = 0; I < State->Calls().Num(); ++I)
		{
			const FDIRadioCall& C = State->Calls()[I];
			const FDIRadioJob* J = State->Job(C.Deal);
			if (!J || J->bPlaceKnown) continue;
			const DeadIronRadio::Wedge W = FromRep(C.W);
			if (C.Clue < 0)
			{
				// A bearing: a line out from where it was taken, its spread either side.
				const double Mid = (W.BearingMin + W.BearingMax) * 0.5, Far = W.DistMax;
				for (const double B : {W.BearingMin, Mid, W.BearingMax})
				{
					const double A = FMath::DegreesToRadians(B);
					Line({Local(W.FromX, W.FromZ), Local(W.FromX + FMath::Sin(A) * Far, W.FromZ - FMath::Cos(A) * Far)}, B == Mid ? BlueInk : BlueInk * FLinearColor(1, 1, 1, 0.4f), B == Mid ? 1.5f : 1.f);
				}
				continue;
			}
			TArray<FVector2f> Pts;
			for (const DeadIronDirector::Point& P : DeadIronRadio::Outline(W, 24)) Pts.Add(Local(P.X, P.Z));
			const bool bLatest = Latest.FindRef(C.Deal) == I;
			Line(Pts, bLatest ? Pencil : PencilFaint, bLatest ? 2.f : 1.f);
			if (bLatest && Pts.Num() > 0)
			{
				const DeadIronDirector::Point Mid = DeadIronRadio::Outline(W, 2)[1];
				const FVector2f M = Local(Mid.X, Mid.Z);
				Text(FString::Printf(TEXT("%d"), C.Deal), FVector2D(M.X - 4, M.Y - 8), 11, Pencil);
			}
		}
		// The wall map (a shed upgrade, Docs/Upgrades.md): each job plotted where its latest call-in and
		// every bearing on it agree, a green ring with its number.
		if (const UDIUpgradeSubsystem* Up = UDIUpgradeSubsystem::Get(H); Up && Up->Owns(TEXT("wall_map")))
			for (const TPair<int32, int32>& KV : Latest)
			{
				const FDIRadioJob* J = State->Job(KV.Key);
				if (!J || J->bPlaceKnown) continue;
				std::vector<DeadIronRadio::Wedge> All = {FromRep(State->Calls()[KV.Value].W)};
				for (const FDIRadioCall& C : State->Calls())
					if (C.Deal == KV.Key && C.Clue < 0) All.push_back(FromRep(C.W));
				DeadIronDirector::Point At;
				double Ring = 0.0;
				if (!DeadIronRadio::Plot(All, At, Ring, 32)) continue;
				const FVector2f P = Local(At.X, At.Z);
				const float Rpx = FMath::Max(6.f, (Local(At.X + Ring, At.Z) - P).Size());
				TArray<FVector2f> Ringed;
				for (int32 K = 0; K <= 24; ++K) Ringed.Add(P + FVector2f(FMath::Cos(K * PI / 12.f), FMath::Sin(K * PI / 12.f)) * Rpx);
				Line(Ringed, PlotInk, 2.f);
				Line({P + FVector2f(-4, 0), P + FVector2f(4, 0)}, PlotInk, 2.f);
				Line({P + FVector2f(0, -4), P + FVector2f(0, 4)}, PlotInk, 2.f);
				Text(FString::Printf(TEXT("%d?"), KV.Key), FVector2D(P.X + Rpx * 0.7f + 3, P.Y - Rpx * 0.7f - 10), 11, PlotInk);
			}
		// Known places: a board card's, a found truck's.
		for (const FDIRadioJob& J : State->Jobs())
		{
			if (!J.bPlaceKnown) continue;
			const FVector2f P = Local(J.X, J.Z);
			TArray<FVector2f> Ring;
			for (int32 K = 0; K <= 16; ++K) Ring.Add(P + FVector2f(FMath::Cos(K * PI / 8.f), FMath::Sin(K * PI / 8.f)) * 7.f);
			Line(Ring, RedInk, 2.f);
			Text(FString::Printf(TEXT("%d"), J.Deal), FVector2D(P.X + 9, P.Y - 9), 11, RedInk);
		}
		// The team's pencil marks.
		for (const FDIPencilMark& M : State->Marks())
		{
			const FVector2f P = Local(M.X, M.Z);
			Line({P + FVector2f(-6, -6), P + FVector2f(6, 6)}, Pencil, 2.f);
			Line({P + FVector2f(-6, 6), P + FVector2f(6, -6)}, Pencil, 2.f);
		}
		// [Bikes M6] Beacons (a red flag at a surveyed wreck, its name by it) and route notes (pencilled words).
		if (UWorld* World = H ? H->GetWorld() : nullptr)
			for (TActorIterator<ADIBeacon> It(World); It; ++It)
			{
				double Bx, Bz;
				It->SimAt(Bx, Bz);
				const FVector2f P = Local(Bx, Bz);
				if (It->Kind == EDIBeaconKind::Wreck)
				{
					Line({P, P + FVector2f(0, -16), P + FVector2f(11, -12), P + FVector2f(0, -8)}, RedInk, 2.5f);
					Text(It->Label, FVector2D(P.X + 13, P.Y - 18), 11, RedInk);
				}
				else
				{
					Line({P + FVector2f(-3, -3), P + FVector2f(3, -3), P + FVector2f(3, 3), P + FVector2f(-3, 3), P + FVector2f(-3, -3)}, Pencil, 1.5f);
					Text(ADIBeacon::Word(It->Kind), FVector2D(P.X + 5, P.Y - 6), 9, Pencil);
				}
			}
	}

	// [Bikes M7] The race (Race/DIRaceSubsystem): the start (a triangle), points between (numbered rings) and the
	// finish (a double ring) joined in pencil; while it runs and after, every rider's route in their colour, grown to
	// the clock (or the Race page's replay slider once it is over), an X where they came off, a ring where stuck.
	if (const ADIRaceState* RS = ADIRaceState::Find(H))
	{
		TArray<FVector2f> Order;
		if (RS->bStart) Order.Add(Local(RS->Start.X, RS->Start.Y));
		for (const FVector2D& V : RS->Via) Order.Add(Local(V.X, V.Y));
		if (RS->bFinish) Order.Add(Local(RS->Finish.X, RS->Finish.Y));
		for (int32 K = 0; K + 1 < Order.Num(); ++K)
		{
			// Dashed, so it reads as the straight line, not a way.
			const FVector2f A = Order[K], B = Order[K + 1];
			const float L = FVector2f::Distance(A, B);
			for (float T = 0.f; T < L; T += 12.f) Line({A + (B - A) * (T / L), A + (B - A) * (FMath::Min(T + 7.f, L) / L)}, PencilFaint, 1.5f);
		}
		auto Ring = [&](const FVector2f& P, float R, const FLinearColor& C, float Thick) {
			TArray<FVector2f> Pts;
			for (int32 K = 0; K <= 20; ++K) Pts.Add(P + FVector2f(FMath::Cos(K * PI / 10.f), FMath::Sin(K * PI / 10.f)) * R);
			Line(Pts, C, Thick);
		};
		if (RS->bStart)
		{
			const FVector2f P = Local(RS->Start.X, RS->Start.Y);
			Line({P + FVector2f(0, -10), P + FVector2f(9, 6), P + FVector2f(-9, 6), P + FVector2f(0, -10)}, RedInk, 2.5f);
			Text(TEXT("Start"), FVector2D(P.X + 12, P.Y - 8), 11, RedInk);
		}
		for (int32 K = 0; K < RS->Via.Num(); ++K)
		{
			const FVector2f P = Local(RS->Via[K].X, RS->Via[K].Y);
			Ring(P, 8.f, RedInk, 2.f);
			Text(FString::Printf(TEXT("%d"), K + 1), FVector2D(P.X + 10, P.Y - 9), 11, RedInk);
		}
		if (RS->bFinish)
		{
			const FVector2f P = Local(RS->Finish.X, RS->Finish.Y);
			Ring(P, 9.f, RedInk, 2.5f);
			Ring(P, 5.f, RedInk, 2.f);
			Text(TEXT("Finish"), FVector2D(P.X + 12, P.Y - 8), 11, RedInk);
		}
		const bool bOn = RS->Phase == uint8(DeadIronRace::Phase::Running) || RS->Phase == uint8(DeadIronRace::Phase::Countdown);
		const bool bOver = RS->Phase == uint8(DeadIronRace::Phase::Done);
		if (bOn || bOver)
		{
			const float Upto = bOn ? RS->ClockNow() : RS->ReplayT;
			for (const FDIRaceTrack& T : RS->Tracks)
			{
				TArray<FVector2f> Pts;
				for (const FVector4f& Sm : T.Samples)
				{
					if (Sm.Z > Upto) break;
					const FVector2f P = Local(Sm.X, Sm.Y);
					Pts.Add(P);
					const int32 Flags = FMath::RoundToInt(Sm.W);
					if (Flags & DeadIronRace::FlagCrash)
					{
						Line({P + FVector2f(-5, -5), P + FVector2f(5, 5)}, T.Colour, 2.f);
						Line({P + FVector2f(-5, 5), P + FVector2f(5, -5)}, T.Colour, 2.f);
					}
					if (Flags & DeadIronRace::FlagStuck) Ring(P, 4.f, T.Colour, 1.5f);
				}
				Line(Pts, T.Colour, 2.5f);
				if (Pts.Num() > 0)
				{
					Ring(Pts.Last(), 4.f, T.Colour, 3.f);
					Text(T.Name, FVector2D(Pts.Last().X + 7, Pts.Last().Y + 2), 10, T.Colour);
				}
			}
		}
	}

	// The key, bottom right: a sample of every layer drawn by the same code as the map, on a paper card edged in ink.
	if (bKey && Ground)
	{
		std::vector<DeadIronChart::Stroke> Ks;
		std::vector<DeadIronChart::KeyLabel> Kl;
		float Kw = 0, Kh = 0;
		DeadIronChart::Key(2, 150.f, 17.f, 36.f, 42.f, Ks, Kl, Kw, Kh);
		const FVector2f Pad(8.f, 6.f), Box = FVector2f(Kw, Kh + 16.f) + Pad * 2.f;
		const FVector2f TopLeft = FVector2f(float(Size.X), float(Size.Y)) - Box - FVector2f(8.f, 26.f);
		FSlateDrawElement::MakeBox(Out, LayerId, G.ToPaintGeometry(Box, FSlateLayoutTransform(TopLeft)), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None,
			FLinearColor::FromSRGBColor(FColor(250, 244, 226)) * FLinearColor(1, 1, 1, 0.94f));
		const TArray<FVector2f> Edge = {TopLeft, TopLeft + FVector2f(Box.X, 0.f), TopLeft + Box, TopLeft + FVector2f(0.f, Box.Y), TopLeft};
		FSlateDrawElement::MakeLines(Out, LayerId + 1, G.ToPaintGeometry(), Edge, ESlateDrawEffect::None, Ink, true, 1.f);
		FSlateDrawElement::MakeText(Out, LayerId + 1, G.ToPaintGeometry(FVector2f(200.f, 16.f), FSlateLayoutTransform(TopLeft + Pad)), FString(TEXT("Key")), Font(10, true),
			ESlateDrawEffect::None, Ink);
		const FVector2f Org = TopLeft + Pad + FVector2f(0.f, 16.f);
		TArray<FVector2f> Pts;
		for (const DeadIronChart::Stroke& St : Ks)
		{
			Pts.Reset(int32(St.P.size() / 2));
			for (size_t K = 0; K + 1 < St.P.size(); K += 2) Pts.Add(Org + FVector2f(St.P[K], St.P[K + 1]));
			FLinearColor C = FLinearColor::FromSRGBColor(FColor(St.R, St.G, St.B));
			C.A = St.A;
			FSlateDrawElement::MakeLines(Out, LayerId + 1, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, St.Thick);
		}
		for (const DeadIronChart::KeyLabel& L : Kl)
			FSlateDrawElement::MakeText(Out, LayerId + 2, G.ToPaintGeometry(FVector2f(120.f, 14.f), FSlateLayoutTransform(Org + FVector2f(L.X, L.Y - 7.f))),
				FString(UTF8_TO_TCHAR(L.Text.c_str())), Font(8, true), ESlateDrawEffect::None, Ink);
		LayerId += 3;
	}

	// The ruler: its points, each leg's length and bearing, and on to the pointer while measuring.
	if (!Ruler.Points.empty())
	{
		// Strong enough to read over any ground: a dark brown line with a pale edge, and every figure in
		// bold on a paper label edged in ink.
		const FLinearColor RulerInk(0.45f, 0.13f, 0.02f, 1.f), RulerEdge(0.98f, 0.96f, 0.88f, 0.9f);
		auto Label = [&](const FString& S, const FVector2D& At, int32 Sz) {
			const FSlateFontInfo F = Font(Sz, true);
			const FVector2D Tx = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, F);
			const FVector2f Pad(5.f, 2.f), Box = FVector2f(float(Tx.X), float(Tx.Y)) + Pad * 2.f;
			const FVector2f TopLeft = FVector2f(At) - Pad;
			FSlateDrawElement::MakeBox(Out, LayerId + 1, G.ToPaintGeometry(Box, FSlateLayoutTransform(TopLeft)), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, RulerEdge);
			const TArray<FVector2f> Edge = {TopLeft, TopLeft + FVector2f(Box.X, 0.f), TopLeft + Box, TopLeft + FVector2f(0.f, Box.Y), TopLeft};
			FSlateDrawElement::MakeLines(Out, LayerId + 2, G.ToPaintGeometry(), Edge, ESlateDrawEffect::None, RulerInk, true, 1.5f);
			FSlateDrawElement::MakeText(Out, LayerId + 2, G.ToPaintGeometry(FVector2f(float(Tx.X) + 4.f, float(Tx.Y) + 2.f), FSlateLayoutTransform(FVector2f(At))), S, F, ESlateDrawEffect::None, RulerInk);
		};
		const std::vector<DeadIronChart::RulerPoint>& Pts = Ruler.Points;
		TArray<FVector2f> Path;
		for (const DeadIronChart::RulerPoint& P : Pts) Path.Add(Local(P.X, P.Z));
		Line(Path, RulerEdge, 5.f);
		Line(Path, RulerInk, 2.5f);
		for (const FVector2f& P : Path)
		{
			TArray<FVector2f> Dot;
			for (int32 K = 0; K <= 10; ++K) Dot.Add(P + FVector2f(FMath::Cos(K * PI / 5.f), FMath::Sin(K * PI / 5.f)) * 3.5f);
			Line(Dot, RulerInk, 2.f);
		}
		for (size_t I = 0; I + 1 < Pts.size(); ++I)
		{
			const FVector2f M = (Path[int32(I)] + Path[int32(I) + 1]) * 0.5f;
			const double B = DeadIronChart::BearingTo(Pts[I].X, Pts[I].Z, Pts[I + 1].X, Pts[I + 1].Z);
			Label(FString::Printf(TEXT("%s, %03d"), UTF8_TO_TCHAR(DeadIronChart::DistanceWords(Ruler.Leg(I)).c_str()), int32(FMath::RoundToInt(B)) % 360), FVector2D(M.X + 10, M.Y - 10), 11);
		}
		// On to the pointer, faint, while measuring.
		if (bMeasure && bHover)
		{
			const FVector2f Q(float(HoverAt.X), float(HoverAt.Y));
			Line({Path.Last(), Q}, RulerInk * FLinearColor(1, 1, 1, 0.45f), 1.f);
		}
		if (Pts.size() >= 2)
			Label(FString::Printf(TEXT("Total %s"), UTF8_TO_TCHAR(DeadIronChart::DistanceWords(Ruler.Length()).c_str())), FVector2D(Path.Last().X + 10, Path.Last().Y + 8), 13);
	}
	// You: a red arrow the way you face. The rest of the team: red dots.
	if (const APawn* Me = H->Pawn())
	{
		const DeadIronDirector::Point At = UDIDirectorSubsystem::ToSim(Me->GetActorLocation());
		const FVector2f P = Local(At.X, At.Z);
		const double A = FMath::DegreesToRadians(BearingOf(Me));
		const FVector2f F(float(FMath::Sin(A)), float(-FMath::Cos(A))), R(-F.Y, F.X);
		Line({P + F * 12.f, P - F * 7.f + R * 7.f, P - F * 3.f, P - F * 7.f - R * 7.f, P + F * 12.f}, RedInk, 2.5f);
		if (const UWorld* W = Me->GetWorld())
			for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
				if (const APlayerController* PC = It->Get())
					if (const APawn* O = PC->GetPawn())
						if (O != Me)
						{
							const DeadIronDirector::Point Oa = UDIDirectorSubsystem::ToSim(O->GetActorLocation());
							const FVector2f Q = Local(Oa.X, Oa.Z);
							Line({Q + FVector2f(-3, 0), Q + FVector2f(3, 0)}, RedInk, 5.f);
						}
	}
	return LayerId + 3;
}

FReply SDIChartView::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// (Zoom about the pointer: the place under it stays under it.)
	const FVector2D Size = MyGeometry.GetLocalSize();
	const FVector2D L = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	const double U = CU - Span * 0.5 + L.X / Size.X * Span, V = CV - Span * 0.5 + L.Y / Size.Y * Span;
	const double Old = Span;
	ZoomBy(MouseEvent.GetWheelDelta() > 0 ? 1.25 : 0.8);
	CU = U - (L.X / Size.X - 0.5) * Span;
	CV = V - (L.Y / Size.Y - 0.5) * Span;
	(void)Old;
	Clamp();
	return FReply::Handled();
}

FReply SDIChartView::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Right click while measuring: the ruler's last point off.
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && bMeasure)
	{
		Ruler.Undo();
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDown = true;
	bDragged = false;
	DownAt = LastAt = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SDIChartView::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2D L = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	ViewSize = MyGeometry.GetLocalSize();
	HoverAt = L;
	bHover = L.X >= 0 && L.Y >= 0 && L.X <= ViewSize.X && L.Y <= ViewSize.Y;
	if (!bDown) return FReply::Handled();
	if ((L - DownAt).Size() > 5.0) bDragged = true;
	if (bDragged)
	{
		const FVector2D Size = MyGeometry.GetLocalSize();
		CU -= (L.X - LastAt.X) / Size.X * Span;
		CV -= (L.Y - LastAt.Y) / Size.Y * Span;
		Clamp();
	}
	LastAt = L;
	return FReply::Handled();
}

void SDIChartView::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SLeafWidget::OnMouseLeave(MouseEvent);
	if (!bDown) bHover = false;
}

FReply SDIChartView::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDown || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDown = false;
	if (!bDragged)
	{
		double X, Z;
		ToSim(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()), MyGeometry.GetLocalSize(), X, Z);
		UDIRadioHands* H = Hands.Get();
		UDIRaceHands* Race = H ? UDIRaceHands::Of(Cast<APlayerController>(H->GetOwner())) : nullptr;
		if (bMeasure)
			Ruler.Add(X, Z);
		else if (Race && Race->Placing >= 0)
		{
			// [Bikes M7] The Race page asked for a point: this click places it.
			Race->SetPoint(Race->Placing, X, Z);
			Race->Placing = -1;
		}
		else if (H)
			H->Pencil(float(X), float(Z));
	}
	return FReply::Handled().ReleaseMouseCapture();
}

const DeadIronChart::Grid* SDIChartView::MapGrid() const
{
	const UDIDirectorSubsystem* D = Hands.IsValid() ? UDIDirectorSubsystem::Get(Hands.Get()) : nullptr;
	return D && D->IsReady() ? &D->MapGrid() : nullptr;
}

void SDIChartView::RulerFromMe()
{
	const UDIRadioHands* H = Hands.Get();
	if (!H || !H->Pawn()) return;
	const DeadIronDirector::Point P = UDIDirectorSubsystem::ToSim(H->Pawn()->GetActorLocation());
	Ruler.Clear();
	Ruler.Add(P.X, P.Z);
	bMeasure = true;
}

FString SDIChartView::ReadoutText() const
{
	const DeadIronChart::Grid* Gr = MapGrid();
	if (!Gr) return FString();
	FString S;
	if (bHover)
	{
		double X, Z;
		ToSim(HoverAt, ViewSize, X, Z);
		S = FString::Printf(TEXT("Pointer  %s"), UTF8_TO_TCHAR(Gr->Ref(X, Z, 8).c_str()));
		if (bMeasure && !Ruler.Points.empty())
		{
			const DeadIronChart::RulerPoint& Last = Ruler.Points.back();
			S += FString::Printf(TEXT("    to here %s, bearing %03d"), UTF8_TO_TCHAR(DeadIronChart::DistanceWords(Ruler.LengthTo(X, Z)).c_str()),
				int32(FMath::RoundToInt(DeadIronChart::BearingTo(Last.X, Last.Z, X, Z))) % 360);
		}
	}
	if (Ruler.Points.size() >= 2)
		S += FString::Printf(TEXT("%sRuler  %s, %d leg%s"), S.IsEmpty() ? TEXT("") : TEXT("    "), UTF8_TO_TCHAR(DeadIronChart::DistanceWords(Ruler.Length()).c_str()),
			int32(Ruler.Points.size()) - 1, Ruler.Points.size() == 2 ? TEXT("") : TEXT("s"));
	return S;
}

// ---- the panel ----

void SDIChart::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	auto Btn = [this](const FString& Label, TFunction<void()> Do) {
		return SNew(SButton)
			.ButtonStyle(&DIBoardPages::ButtonStyle(false))
			.ContentPadding(FMargin(8.f, 3.f))
			.OnClicked_Lambda([Do]() {
				Do();
				return FReply::Handled();
			})[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(11, true)).ColorAndOpacity(Ink)];
	};
	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(Board)
		.Padding(14.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(760.f).HeightOverride(760.f)[SAssignNew(View, SDIChartView).Hands(Hands)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[SAssignNew(ReadoutText, STextBlock).Font(Font(11, true)).ColorAndOpacity(FLinearColor(1.f, 0.85f, 0.55f))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[SAssignNew(HintText, STextBlock).Font(Font(10)).ColorAndOpacity(Paper)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SButton)
						.ButtonStyle(&DIBoardPages::ButtonStyle(false))
						.ContentPadding(FMargin(8.f, 3.f))
						.OnClicked_Lambda([this]() {
							if (View) View->SetMeasuring(!View->IsMeasuring());
							return FReply::Handled();
						})[SAssignNew(MeasureLabel, STextBlock).Text(FText::FromString(TEXT("Measure"))).Font(Font(11, true)).ColorAndOpacity(Ink)]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[Btn(TEXT("Measure from me"), [this]() { if (View) View->RulerFromMe(); })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[Btn(TEXT("Clear ruler"), [this]() { if (View) View->ClearRuler(); })]
					+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SSpacer)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[Btn(TEXT("Key"), [this]() { if (View) View->SetKey(!View->IsKeyShown()); })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[Btn(TEXT("+"), [this]() { if (View) View->ZoomBy(1.5); })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[Btn(TEXT("-"), [this]() { if (View) View->ZoomBy(1.0 / 1.5); })]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[Btn(TEXT("Where am I"), [this]() {
						const UDIRadioHands* H = Hands.Get();
						if (View && H && H->Pawn())
						{
							const DeadIronDirector::Point P = UDIDirectorSubsystem::ToSim(H->Pawn()->GetActorLocation());
							View->LookAt(P.X, P.Z, 2.5);
						}
					})]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)[Btn(TEXT("Whole estate"), [this]() { if (View) View->LookAt(0, 0, 1); })]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(14.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox)
				.WidthOverride(400.f)
				.HeightOverride(800.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("MAP AND CB"))).Font(Font(20, true)).ColorAndOpacity(Paper)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)[SAssignNew(CompassText, STextBlock).Font(Font(14, true)).ColorAndOpacity(Paper)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[SAssignNew(WhereText, STextBlock).Font(Font(12, true)).ColorAndOpacity(Paper)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[SAssignNew(SetText, STextBlock).Font(Font(11)).ColorAndOpacity(Paper).AutoWrapText(true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 8.f)[SAssignNew(SaidText, STextBlock).Font(Font(11, true)).ColorAndOpacity(FLinearColor(1.f, 0.85f, 0.55f)).AutoWrapText(true)]
					+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(List, SVerticalBox)]]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[Btn(TEXT("Close"), [this]() { Close(); })]
				]
			]
		]
	];
	Rebuild();
}

void SDIChart::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const UDIRadioHands* H = Hands.Get();
	if (!H) return;
	if (CompassText)
	{
		const double B = BearingOf(H->Pawn());
		CompassText->SetText(FText::FromString(FString::Printf(TEXT("Compass: %03d degrees, facing %s"), int32(FMath::RoundToInt(B)) % 360, UTF8_TO_TCHAR(DeadIronRadio::Compass(B).c_str()))));
	}
	if (WhereText)
	{
		const UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(H);
		FString W;
		if (D && D->IsReady() && H->Pawn())
		{
			const DeadIronDirector::Point P = UDIDirectorSubsystem::ToSim(H->Pawn()->GetActorLocation());
			W = FString::Printf(TEXT("You are at %s"), UTF8_TO_TCHAR(D->MapGrid().Ref(P.X, P.Z, 8).c_str()));
		}
		WhereText->SetText(FText::FromString(W));
	}
	if (View)
	{
		if (ReadoutText) ReadoutText->SetText(FText::FromString(View->ReadoutText()));
		const bool bM = View->IsMeasuring();
		if (HintText)
			HintText->SetText(FText::FromString(bM ? TEXT("Measuring.  Click: add a point.  Right click: take the last one off.  Drag: move the map.  Wheel: zoom.") :
				TEXT("Wheel: zoom.  Drag: move the map.  Click: a pencil cross for the team (again to rub it out).")));
		if (MeasureLabel) MeasureLabel->SetText(FText::FromString(bM ? TEXT("Stop measuring") : TEXT("Measure")));
	}
	if (SaidText) SaidText->SetText(FText::FromString(H->LastSaid()));
	const ADIRadioState* S = ADIRadioState::Find(H);
	const bool bAt = H->AtSet(), bAway = H->InCabAway();
	// (An open page keeps its own state: it is rebuilt only when the player leaves the set.)
	if (!OpenPage.IsNone())
	{
		if (!bAt)
		{
			OpenPage = NAME_None;
			Rebuild();
		}
		return;
	}
	if ((S && S->Version() != Shown) || bAt != bWasAtSet || bAway != bWasAway) Rebuild();
}

void SDIChart::Rebuild()
{
	const UDIRadioHands* H = Hands.Get();
	const ADIRadioState* S = H ? ADIRadioState::Find(H) : nullptr;
	bWasAtSet = H && H->AtSet();
	bWasAway = H && H->InCabAway();
	Shown = S ? S->Version() : -1;
	if (SetText)
		SetText->SetText(FText::FromString(bWasAtSet ? (bWasAway ? TEXT("The cab's CB is on. You can call back, answer, and take a bearing from here.") : TEXT("At the CB. You can call back and answer.")) :
			TEXT("No CB here. The set is in the shed by the noticeboard, and in every cab.")));
	if (!List) return;
	List->ClearChildren();
	// Another area's page, open in place of the jobs.
	if (const FDIRadioPage* Open = OpenPage.IsNone() ? nullptr : DIRadioPages::Find(OpenPage))
	{
		UDIRadioHands* Hn = Hands.Get();
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SButton)
			.ButtonStyle(&DIBoardPages::ButtonStyle(false))
			.ContentPadding(FMargin(8.f, 3.f))
			.OnClicked_Lambda([this]() {
				OpenPage = NAME_None;
				Rebuild();
				return FReply::Handled();
			})[SNew(STextBlock).Text(FText::FromString(TEXT("Back to the CB"))).Font(Font(11, true)).ColorAndOpacity(Ink)]
		];
		if (Hn && Open->Make) List->AddSlot().AutoHeight()[Open->Make(Hn)];
		return;
	}
	OpenPage = NAME_None;
	// The other channels (Radio/DIRadioPages.h): a button each, while at a set.
	if (bWasAtSet && DIRadioPages::All().Num() > 0)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (const FDIRadioPage& P : DIRadioPages::All())
		{
			const FName Id = P.Id;
			Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SButton)
				.ButtonStyle(&DIBoardPages::ButtonStyle(false))
				.ContentPadding(FMargin(8.f, 3.f))
				.OnClicked_Lambda([this, Id]() {
					OpenPage = Id;
					Rebuild();
					return FReply::Handled();
				})[SNew(STextBlock).Text(P.Title).Font(Font(11, true)).ColorAndOpacity(Ink)]
			];
		}
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Row];
	}
	if (!S || S->Jobs().Num() == 0)
	{
		List->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Nothing on the radio just now."))).Font(Font(12)).ColorAndOpacity(Paper)];
		return;
	}
	for (const FDIRadioJob& J : S->Jobs())
	{
		TSharedRef<SVerticalBox> Card = SNew(SVerticalBox);
		const FString Head = FString::Printf(TEXT("%d. %s (%s)%s"), J.Deal, *J.Type, SourceWord(J.Source), J.bTaken ? TEXT(", taken") : TEXT(""));
		Card->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Head)).Font(Font(13, true)).ColorAndOpacity(Ink)];
		Card->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(J.Title + (J.Pay > 0 ? FString::Printf(TEXT(", %d pounds"), J.Pay) : FString()))).Font(Font(11)).ColorAndOpacity(Faint)];
		if (!J.Place.IsEmpty()) Card->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(J.Place)).Font(Font(11)).ColorAndOpacity(Faint).AutoWrapText(true)];
		TArray<const FDIRadioCall*> Calls;
		S->CallsAbout(J.Deal, Calls);
		for (const FDIRadioCall* C : Calls)
			Card->AddSlot().AutoHeight().Padding(0.f, 3.f)[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s"), *C->Text))).Font(Font(11)).ColorAndOpacity(Ink).AutoWrapText(true)];
		if (J.bPlaceKnown && J.Source == 1) Card->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Found: she's marked on the map."))).Font(Font(11, true)).ColorAndOpacity(Ink)];
		if (!J.Survey.IsEmpty()) Card->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(FString(TEXT("Survey: ")) + J.Survey)).Font(Font(11, true)).ColorAndOpacity(Ink).AutoWrapText(true)];
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		const int32 Deal = J.Deal;
		TWeakObjectPtr<UDIRadioHands> Hw = Hands;
		auto Add = [&Row](const FString& Label, TFunction<void()> Do, bool bOn) {
			Row->AddSlot().AutoWidth().Padding(0.f, 4.f, 6.f, 0.f)
			[
				SNew(SButton)
				.IsEnabled(bOn)
				.ButtonStyle(&DIBoardPages::ButtonStyle(false))
				.ContentPadding(FMargin(8.f, 3.f))
				.OnClicked_Lambda([Do]() {
					Do();
					return FReply::Handled();
				})[SNew(STextBlock).Text(FText::FromString(Label)).Font(Font(11, true)).ColorAndOpacity(bOn ? Ink : FLinearColor(0.45f, 0.44f, 0.42f))]
			];
		};
		if (J.Source == 1)
		{
			if (!J.bPlaceKnown) Add(TEXT("Call back"), [Hw, Deal]() { if (UDIRadioHands* X = Hw.Get()) X->CallBack(Deal); }, bWasAtSet);
			if (!J.bPlaceKnown) Add(TEXT("Take a bearing"), [Hw, Deal]() { if (UDIRadioHands* X = Hw.Get()) X->Bearing(Deal); }, bWasAway);
			if (!J.bTaken) Add(TEXT("We'll come (take it)"), [Hw, Deal]() { if (UDIRadioHands* X = Hw.Get()) X->Take(Deal); }, bWasAtSet);
		}
		Add(TEXT("Show"), [this, Deal]() {
			const ADIRadioState* St = Hands.IsValid() ? ADIRadioState::Find(Hands.Get()) : nullptr;
			const FDIRadioJob* Jb = St ? St->Job(Deal) : nullptr;
			if (!Jb || !View) return;
			if (Jb->bPlaceKnown) View->LookAt(Jb->X, Jb->Z, 5);
			else
			{
				TArray<const FDIRadioCall*> Cs;
				St->CallsAbout(Deal, Cs);
				for (int32 I = Cs.Num() - 1; I >= 0; --I)
					if (Cs[I]->Clue >= 0)
					{
						const DeadIronDirector::Point M = DeadIronRadio::Outline(FromRep(Cs[I]->W), 2)[1];
						View->LookAt(M.X, M.Z, 2.5);
						break;
					}
			}
		}, true);
		Card->AddSlot().AutoHeight()[Row];
		List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Paper).Padding(8.f)[Card]
		];
	}
}

FReply SDIChart::Close()
{
	if (UDIRadioHands* H = Hands.Get()) H->CloseChart();
	return FReply::Handled();
}

FReply SDIChart::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey K = InKeyEvent.GetKey();
	if (K == EKeys::Gamepad_FaceButton_Right || FDIKeys::Any(EDIKey::Map, [&K](const FKey& M) { return M == K; })) return Close();
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}
