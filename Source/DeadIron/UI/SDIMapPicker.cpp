#include "UI/SDIMapPicker.h"
#include "UI/Front/DIStyle.h"

#include "DeadIron.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "ImageUtils.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Net/DINetVersion.h"
#include "Rendering/DrawElements.h"
#include "Sim/Map/MapPicker.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"

namespace MP = DeadIronSim::MapPicker;

namespace
{
FSlateFontInfo PickerFont(int32 Size, bool bBold = false) { return FDIStyle::Info(bBold ? EDIFace::Heading : EDIFace::Value, Size + 2); }
const int32 Sizes[] = {4000, 6000, 8000, 10000};
// Britain and a margin: the view stays over it.
constexpr double LatLo = 49.3, LatHi = 61.2, LonLo = -9.5, LonHi = 2.5;
}	// namespace

// ---- the tiles ----

class FDIMapTiles : public TSharedFromThis<FDIMapTiles>
{
public:
	struct FTile
	{
		TStrongObjectPtr<UTexture2D> Tex;
		bool bAsked = false, bFailed = false;
		double Used = 0;
	};
	TMap<FIntVector, FTile> Tiles;
	TArray<FIntVector> Wanted;	  // this paint's tiles not yet here, nearest the middle first
	int32 InFlight = 0, DiskThisTick = 0;
	FString Problem;

	static FString Dir() { return FPaths::ProjectSavedDir() / TEXT("MapTiles"); }
	static FString PathOf(const FIntVector& K) { return Dir() / FString::Printf(TEXT("%d/%d/%d.png"), K.Z, K.X, K.Y); }

	UTexture2D* Get(const FIntVector& K, double Now)
	{
		FTile& T = Tiles.FindOrAdd(K);
		T.Used = Now;
		if (T.Tex.IsValid()) return T.Tex.Get();
		if (!T.bAsked && !T.bFailed) Wanted.Add(K);
		return nullptr;
	}

	static UTexture2D* Decode(const TArray<uint8>& Png)
	{
		UTexture2D* Tex = FImageUtils::ImportBufferAsTexture2D(TArrayView64<const uint8>(Png.GetData(), Png.Num()));
		if (Tex) Tex->Filter = TF_Bilinear;
		return Tex;
	}

	// Each frame: tiles kept on disk (a week) loaded, else asked of OpenStreetMap, two at a time.
	void Pump()
	{
		DiskThisTick = 0;
		const FDateTime Now = FDateTime::UtcNow();
		for (const FIntVector& K : Wanted)
		{
			FTile* T = Tiles.Find(K);
			if (!T || T->bAsked || T->Tex.IsValid()) continue;
			const FString Path = PathOf(K);
			const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Path);
			if (DiskThisTick < 6 && Stamp != FDateTime::MinValue() && (Now - Stamp).GetTotalDays() < 7.0)
			{
				TArray<uint8> Png;
				if (FFileHelper::LoadFileToArray(Png, *Path))
					if (UTexture2D* Tex = Decode(Png))
					{
						T->Tex.Reset(Tex);
						++DiskThisTick;
						continue;
					}
			}
			if (InFlight >= 2) continue;
			Ask(K);
		}
		Wanted.Reset();
		// Forget the least lately seen beyond 400 (about 25 MB of textures).
		if (Tiles.Num() > 400)
		{
			Tiles.ValueSort([](const FTile& A, const FTile& B) { return A.Used > B.Used; });
			int32 I = 0;
			for (auto It = Tiles.CreateIterator(); It; ++It)
				if (++I > 300 && !It.Value().bAsked) It.RemoveCurrent();
		}
	}

	void Ask(const FIntVector& K)
	{
		FTile& T = Tiles.FindOrAdd(K);
		T.bAsked = true;
		++InFlight;
		TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
		Req->SetURL(FString::Printf(TEXT("https://tile.openstreetmap.org/%d/%d/%d.png"), K.Z, K.X, K.Y));
		Req->SetVerb(TEXT("GET"));
		// (OpenStreetMap's tile policy: say which program asks.)
		Req->SetHeader(TEXT("User-Agent"), FString::Printf(TEXT("DeadIronUE/%s (map baker place picker; +https://github.com/Beenster99/Dead-Iron-UE)"), *DINetVersion::BuildName().Replace(TEXT(" "), TEXT("_"))));
		TWeakPtr<FDIMapTiles> Weak = AsShared();
		Req->OnProcessRequestComplete().BindLambda([Weak, K](FHttpRequestPtr, FHttpResponsePtr Resp, bool bOk) {
			TSharedPtr<FDIMapTiles> Me = Weak.Pin();
			if (!Me) return;
			--Me->InFlight;
			FTile* T = Me->Tiles.Find(K);
			if (!T) return;
			T->bAsked = false;
			if (!bOk || !Resp.IsValid() || Resp->GetResponseCode() != 200)
			{
				T->bFailed = true;
				Me->Problem = bOk && Resp.IsValid() ? FString::Printf(TEXT("OpenStreetMap's map answered %d"), Resp->GetResponseCode())
													 : FString(TEXT("Can't reach OpenStreetMap's map: is the internet on?"));
				return;
			}
			const TArray<uint8>& Png = Resp->GetContent();
			if (UTexture2D* Tex = Decode(Png))
			{
				T->Tex.Reset(Tex);
				Me->Problem.Reset();
				const FString Path = PathOf(K);
				IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
				FFileHelper::SaveArrayToFile(Png, *Path);
			}
			else
				T->bFailed = true;
		});
		Req->ProcessRequest();
	}
};

// ---- the map ----

void SDIMapPicker::Construct(const FArguments& InArgs)
{
	Tiles = MakeShared<FDIMapTiles>();
	SizeM = InArgs._SizeM;
	Shorten = InArgs._Shorten;
	OnPick = InArgs._OnPick;
	TileBrush.DrawAs = ESlateBrushDrawType::Image;
	TileBrush.ImageSize = FVector2D(MP::TileSize, MP::TileSize);
	// Britain whole.
	Zoom = 6;
	MP::LatLonToPixel(55.0, -3.6, Zoom, CX, CY);
}

SDIMapPicker::~SDIMapPicker() = default;

void SDIMapPicker::LookAtPick(double E, double N)
{
	if (!MP::InGrid(E, N)) return;
	bPicked = true;
	PE = MP::SnapKm(E);
	PN = MP::SnapKm(N);
	double Lat, Lon;
	MP::OsgbToWgs(PE, PN, Lat, Lon);
	Zoom = 10;
	MP::LatLonToPixel(Lat, Lon, Zoom, CX, CY);
}

void SDIMapPicker::Clamp()
{
	double X0, Y0, X1, Y1;
	MP::LatLonToPixel(LatHi, LonLo, Zoom, X0, Y0);
	MP::LatLonToPixel(LatLo, LonHi, Zoom, X1, Y1);
	CX = FMath::Clamp(CX, X0, X1);
	CY = FMath::Clamp(CY, Y0, Y1);
}

void SDIMapPicker::PanBy(const FVector2D& Pixels)
{
	CX += Pixels.X;
	CY += Pixels.Y;
	Clamp();
}

void SDIMapPicker::ZoomBy(int32 Steps)
{
	const int32 To = FMath::Clamp(Zoom + Steps, MP::MinZoom, MP::MaxZoom);
	const double F = FMath::Pow(2.0, To - Zoom);
	CX *= F;
	CY *= F;
	Zoom = To;
	Clamp();
}

void SDIMapPicker::PickMiddle() { PickAt(CX, CY); }

void SDIMapPicker::PickAt(double WX, double WY)
{
	double Lat, Lon, E, N;
	MP::PixelToLatLon(WX, WY, Zoom, Lat, Lon);
	MP::WgsToOsgb(Lat, Lon, E, N);
	if (!MP::InGrid(E, N) || MP::GridRef(E, N).empty())
	{
		Refused = TEXT("That's outside Britain: the map baker works on the National Grid's Britain");
		return;
	}
	Refused.Reset();
	bPicked = true;
	PE = MP::SnapKm(E);
	PN = MP::SnapKm(N);
	// Picked from far out: in close enough to see the squares (and to pick again more exactly).
	if (Zoom < 10) LookAtPick(PE, PN);
	if (OnPick) OnPick();
}

FString SDIMapPicker::GridRef() const { return bPicked ? FString(UTF8_TO_TCHAR(MP::GridRef(PE, PN).c_str())) : FString(); }

FString SDIMapPicker::PickText() const
{
	if (!bPicked) return FString();
	double Lat, Lon;
	MP::OsgbToWgs(PE, PN, Lat, Lon);
	return FString::Printf(TEXT("%s  (%.4f, %.4f)"), *GridRef(), Lat, Lon);
}

FString SDIMapPicker::Problem() const { return !Refused.IsEmpty() ? Refused : Tiles.IsValid() ? Tiles->Problem : FString(); }

int32 SDIMapPicker::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2D Size = G.GetLocalSize();
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	FSlateDrawElement::MakeBox(Out, LayerId, G.ToPaintGeometry(), White, ESlateDrawEffect::None, FLinearColor(0.66f, 0.8f, 0.87f));	  // (the sea, until tiles come)

	// The tiles the view covers, nearest the middle asked for first.
	const double Now = FPlatformTime::Seconds();
	const double Left = CX - Size.X * 0.5, Top = CY - Size.Y * 0.5;
	const int32 N = 1 << Zoom;
	const int32 Tx0 = FMath::Max(0, FMath::FloorToInt(Left / MP::TileSize)), Ty0 = FMath::Max(0, FMath::FloorToInt(Top / MP::TileSize));
	const int32 Tx1 = FMath::Min(N - 1, FMath::FloorToInt((Left + Size.X) / MP::TileSize)), Ty1 = FMath::Min(N - 1, FMath::FloorToInt((Top + Size.Y) / MP::TileSize));
	TArray<FIntVector> Order;
	for (int32 Ty = Ty0; Ty <= Ty1; ++Ty)
		for (int32 Tx = Tx0; Tx <= Tx1; ++Tx) Order.Add(FIntVector(Tx, Ty, Zoom));
	const double MidTx = CX / MP::TileSize, MidTy = CY / MP::TileSize;
	Order.Sort([MidTx, MidTy](const FIntVector& A, const FIntVector& B) {
		return FMath::Square(A.X + 0.5 - MidTx) + FMath::Square(A.Y + 0.5 - MidTy) < FMath::Square(B.X + 0.5 - MidTx) + FMath::Square(B.Y + 0.5 - MidTy);
	});
	for (const FIntVector& K : Order)
		if (UTexture2D* Tex = Tiles->Get(K, Now))
		{
			TileBrush.SetResourceObject(Tex);
			const FVector2f At(float(K.X * MP::TileSize - Left), float(K.Y * MP::TileSize - Top));
			FSlateDrawElement::MakeBox(Out, LayerId + 1, G.ToPaintGeometry(FVector2f(MP::TileSize, MP::TileSize), FSlateLayoutTransform(At)), &TileBrush,
				ESlateDrawEffect::None, FLinearColor::White);
		}
	Tiles->Pump();

	auto ToLocal = [this, Left, Top](double Lat, double Lon) {
		double X, Y;
		MP::LatLonToPixel(Lat, Lon, Zoom, X, Y);
		return FVector2f(float(X - Left), float(Y - Top));
	};
	auto Line = [&Out, &G, LayerId](const TArray<FVector2f>& Pts, const FLinearColor& C, float Thick) {
		FSlateDrawElement::MakeLines(Out, LayerId + 3, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, Thick);
	};
	auto Text = [&Out, &G, LayerId](const FString& S, const FVector2f& At, int32 Sz, const FLinearColor& C) {
		FSlateDrawElement::MakeText(Out, LayerId + 4, G.ToPaintGeometry(FVector2f(500.f, 30.f), FSlateLayoutTransform(At)), S, PickerFont(Sz, true), ESlateDrawEffect::None, C);
	};

	// The squares round the picked middle: every size faint, the chosen one bold, each labelled.
	if (bPicked)
	{
		const int32 Chosen = SizeM ? SizeM() : 6000;
		const double K = Shorten ? Shorten() : 1.0;
		for (const int32 S : Sizes)
		{
			const MP::FSquare Sq = MP::RealSquare(PE, PN, S, K);
			TArray<FVector2f> Pts;
			for (int32 I = 0; I <= 4; ++I) Pts.Add(ToLocal(Sq.Lat[I % 4], Sq.Lon[I % 4]));
			const bool bOn = S == Chosen;
			const FLinearColor C = bOn ? FLinearColor(1.f, 0.42f, 0.05f) : FLinearColor(0.1f, 0.1f, 0.1f, 0.55f);
			Line(Pts, C, bOn ? 3.f : 1.5f);
			Text(FString::Printf(TEXT("%d km"), S / 1000), Pts[3] + FVector2f(4.f, 2.f), bOn ? 12 : 10, C);
		}
		double Lat, Lon;
		MP::OsgbToWgs(PE, PN, Lat, Lon);
		const FVector2f M = ToLocal(Lat, Lon);
		const FLinearColor Orange(1.f, 0.42f, 0.05f);
		Line({M + FVector2f(-7.f, 0.f), M + FVector2f(7.f, 0.f)}, Orange, 2.f);
		Line({M + FVector2f(0.f, -7.f), M + FVector2f(0.f, 7.f)}, Orange, 2.f);
	}

	// The view's middle (what "Pick the middle of the view" picks), a small grey cross.
	const FVector2f Mid(float(Size.X * 0.5), float(Size.Y * 0.5));
	const FLinearColor Grey(0.2f, 0.2f, 0.2f, 0.8f);
	Line({Mid + FVector2f(-12.f, 0.f), Mid + FVector2f(-4.f, 0.f)}, Grey, 1.5f);
	Line({Mid + FVector2f(4.f, 0.f), Mid + FVector2f(12.f, 0.f)}, Grey, 1.5f);
	Line({Mid + FVector2f(0.f, -12.f), Mid + FVector2f(0.f, -4.f)}, Grey, 1.5f);
	Line({Mid + FVector2f(0.f, 4.f), Mid + FVector2f(0.f, 12.f)}, Grey, 1.5f);

	// How to use it, and the map's credit (its licence asks for it on the map).
	const FLinearColor Shade(0.f, 0.f, 0.f, 0.55f);
	FSlateDrawElement::MakeBox(Out, LayerId + 3, G.ToPaintGeometry(FVector2f(float(Size.X), 26.f), FSlateLayoutTransform(FVector2f(0.f, 0.f))), White, ESlateDrawEffect::None, Shade);
	Text(TEXT("Drag to move, wheel to zoom, click where the middle of your map goes"), FVector2f(8.f, 4.f), 11, FLinearColor::White);
	FSlateDrawElement::MakeBox(Out, LayerId + 3, G.ToPaintGeometry(FVector2f(214.f, 20.f), FSlateLayoutTransform(FVector2f(float(Size.X) - 214.f, float(Size.Y) - 20.f))), White,
		ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.75f));
	Text(TEXT("\u00A9 OpenStreetMap contributors"), FVector2f(float(Size.X) - 208.f, float(Size.Y) - 19.f), 10, FLinearColor(0.1f, 0.1f, 0.1f));
	return LayerId + 5;
}

FReply SDIMapPicker::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// (About the pointer: the place under it stays under it.)
	const FVector2D Size = MyGeometry.GetLocalSize();
	const FVector2D L = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()) - Size * 0.5;
	const int32 Was = Zoom;
	const double WX = CX + L.X, WY = CY + L.Y;
	Zoom = FMath::Clamp(Zoom + (MouseEvent.GetWheelDelta() > 0 ? 1 : -1), MP::MinZoom, MP::MaxZoom);
	const double F = FMath::Pow(2.0, Zoom - Was);
	CX = WX * F - L.X;
	CY = WY * F - L.Y;
	Clamp();
	return FReply::Handled();
}

FReply SDIMapPicker::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	bDown = true;
	bDragged = false;
	DownAt = LastAt = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SDIMapPicker::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDown) return FReply::Unhandled();
	const FVector2D L = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	if ((L - DownAt).Size() > 5.0) bDragged = true;
	if (bDragged) PanBy(LastAt - L);
	LastAt = L;
	return FReply::Handled();
}

FReply SDIMapPicker::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDown) return FReply::Unhandled();
	bDown = false;
	if (!bDragged)
	{
		const FVector2D L = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()) - MyGeometry.GetLocalSize() * 0.5;
		PickAt(CX + L.X, CY + L.Y);
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FCursorReply SDIMapPicker::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return FCursorReply::Cursor(bDragged && bDown ? EMouseCursor::GrabHandClosed : EMouseCursor::Crosshairs);
}
