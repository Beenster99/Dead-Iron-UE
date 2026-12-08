// Flung mud and the mud on the trucks (DIMudSubsystem.h).
#include "Mud/DIMudSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "Ground/GroundMemorySubsystem.h"
#include "Mud/DIFlungMud.h"
#include "RHICommandList.h"
#include "RenderingThread.h"
#include "Sim/Ground/DigMap.h"
#include "Sim/Ground/GroundSurvey.h"
#include "Sim/Wet/BodyWet.h"
#include "TextureResource.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Wet/DIWetSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIMud, Log, All);

using namespace DeadIronSim;

namespace
{
const TCHAR* AtlasPath = TEXT("/Game/Mud/RT_MudCoat.RT_MudCoat"); // Tools/ue_build_mud.py

V3 DirFromUnreal(const FVector& D) { return V3(D.X, D.Z, D.Y); }

// Custom primitive data (Tools/mud/mud_nodes.py reads the same numbers).
constexpr int32 CpdWetPlane = 10, CpdCoatX = 25, CpdCoatZ = 29, CpdTile = 33, CpdHeight = 34;
// The look's (Tools/mud/mud_look.hlsl): her wheels along her coat box and their radius; the box's size and her hubs' height.
// In 0-7, which only her wheels use otherwise (the tyre squash, never set here): Unreal draws 0-35 only, and
// 36-43 (0.8.0) read nothing, so no flicks. Tools/ci/cpd_lint.py checks every index.
constexpr int32 CpdArch = 0, CpdBox = 4;
// Her part meshes' tags (ADITruck::BuildModel): her cab's fittings and levers, and what is reached with her bonnet open.
const TCHAR* MudCabTag = TEXT("DIMudCab");
const TCHAR* MudBayTag = TEXT("DIMudBay");

// Each truck's wheels have ids of their own in the fling: her object's id and the wheel's number.
int64 WheelId(const ADITruck* Truck, int32 I) { return (int64(Truck->GetUniqueID()) << 8) | int64(I); }
} // namespace

UDIMudSubsystem* UDIMudSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDIMudSubsystem>() : nullptr;
}

bool UDIMudSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDIMudSubsystem::Deinitialize()
{
	Trucks.Empty();
	Super::Deinitialize();
}

TStatId UDIMudSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDIMudSubsystem, STATGROUP_Tickables);
}

const FMudCoat* UDIMudSubsystem::CoatOf(const ADITruck* Truck) const
{
	for (const auto& It : Trucks)
		if (It.Key.Get() == Truck && It.Value.Body) return &It.Value.Body->Coat;
	return nullptr;
}

void UDIMudSubsystem::CleanTruck(const ADITruck* Truck)
{
	for (auto& It : Trucks)
		if (It.Key.Get() == Truck && It.Value.Body) It.Value.Body->Coat.Clear();
}

double UDIMudSubsystem::ScrubAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal, double RadiusM, double Keep, double* BandMudM2)
{
	if (BandMudM2) *BandMudM2 = 0.0;
	for (auto& It : Trucks)
		if (It.Key.Get() == Truck && It.Value.Body && !It.Value.Body->Shape.Empty())
		{
			FMudBody& B = *It.Value.Body;
			It.Value.ScrubClock = Clock;
			const V3 At = B.ToLocal(DITruckFrame::FromUnreal(WorldAt));
			double Area = 0.0;
			const double Took = B.Coat.Scrub(At, B.DirToLocal(DirFromUnreal(WorldNormal)), RadiusM, Keep, &Area);
			// (How muddy her band is there: what the washed area had on it.)
			if (BandMudM2)
				if (UDIWetSubsystem* Wet = UDIWetSubsystem::Get(this))
				{
					FBodyWet Now;
					if (Wet->BodyOf(Truck, Now))
					{
						const int32 Band = FMath::Clamp(int32(At.y / BodyWetConfig().Band), 0, WetBands - 1);
						*BandMudM2 = Area * FMath::Max(0.0, Now.Dirt[size_t(Band)]);
					}
				}
			return Took;
		}
	return 0.0;
}

void UDIMudSubsystem::ShedAt(const FVector& WorldAt, const FVector& VelMs, bool bGlob)
{
	MudFling.Shed(DITruckFrame::FromUnreal(WorldAt), DirFromUnreal(VelMs), bGlob);
}

bool UDIMudSubsystem::Daub(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal)
{
	for (auto& It : Trucks)
		if (It.Key.Get() == Truck && It.Value.Body && !It.Value.Body->Shape.Empty())
		{
			FMudBody& B = *It.Value.Body;
			const V3 At = B.ToLocal(DITruckFrame::FromUnreal(WorldAt)), N = B.DirToLocal(DirFromUnreal(WorldNormal));
			for (int32 I = 0; I < 12; ++I) B.Coat.Strike(At, N, N * -2.0, 0.08, true, 0.8);
			return true;
		}
	return false;
}

double UDIMudSubsystem::WashedAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal) const
{
	for (const auto& It : Trucks)
		if (It.Key.Get() == Truck && It.Value.Body && !It.Value.Body->Shape.Empty())
		{
			const FMudBody& B = *It.Value.Body;
			const V3 N = B.DirToLocal(DirFromUnreal(WorldNormal));
			return B.Coat.WashedAt(DeadIronSim::MudCoatLayout::FaceOf(N), B.ToLocal(DITruckFrame::FromUnreal(WorldAt)));
		}
	return -1.0;
}

double UDIMudSubsystem::ThickAt(const ADITruck* Truck, const FVector& WorldAt, const FVector& WorldNormal) const
{
	for (const auto& It : Trucks)
		if (It.Key.Get() == Truck && It.Value.Body && !It.Value.Body->Shape.Empty())
		{
			const FMudBody& B = *It.Value.Body;
			const V3 N = B.DirToLocal(DirFromUnreal(WorldNormal));
			return B.Coat.ThickAt(DeadIronSim::MudCoatLayout::FaceOf(N), B.ToLocal(DITruckFrame::FromUnreal(WorldAt)));
		}
	return -1.0;
}

bool UDIMudSubsystem::Plaster(const ADITruck* Truck, int32 Globs)
{
	for (auto& It : Trucks)
		if (It.Key.Get() == Truck && It.Value.Body && !It.Value.Body->Shape.Empty())
		{
			FMudCoat& C = It.Value.Body->Coat;
			const V3 Lo = It.Value.Body->Shape.Lo, Hi = It.Value.Body->Shape.Hi;
			FRandomStream R(1234);
			for (int32 I = 0; I < Globs; ++I)
			{
				// Low on her mostly (where a wheel throws it), on either side or an end.
				const double Y = FMath::Lerp(0.05, FMath::Min(1.8, Hi.y), FMath::Pow(R.FRand(), 1.6));
				const int32 Face = R.RandRange(0, 9);
				V3 At, N;
				if (Face < 4) { At = V3(Lo.x, Y, FMath::Lerp(Lo.z, Hi.z, R.FRand())); N = V3(-1, 0, 0); }
				else if (Face < 8) { At = V3(Hi.x, Y, FMath::Lerp(Lo.z, Hi.z, R.FRand())); N = V3(1, 0, 0); }
				else if (Face < 9) { At = V3(FMath::Lerp(Lo.x, Hi.x, R.FRand()), Y, Lo.z); N = V3(0, 0, -1); }
				else { At = V3(FMath::Lerp(Lo.x, Hi.x, R.FRand()), Y, Hi.z); N = V3(0, 0, 1); }
				// Thrown in from her bounds onto her real skin, the first solid cell along the way (build 29: struck at
				// her bounds' face it went on the coat's outer layer, while her side panel, 0.68 m out of a wider box,
				// draws and is washed from the inner one: the jet met her 453 frames and took none of it off).
				const FMudShape& Sh = It.Value.Body->Shape;
				for (double D = 0.0; D < 2.5; D += Sh.Cell * 0.5)
				{
					const V3 P = At - N * D;
					if (Sh.IsSolid(P))
					{
						At = P + N * (Sh.Cell * 0.5);
						break;
					}
				}
				C.Strike(At, N, N * -4.0, 0.06, true, 0.8);
			}
			return true;
		}
	return false;
}

void UDIMudSubsystem::Begin()
{
	bBegun = true;
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Drawn = World->SpawnActor<ADIFlungMud>(ADIFlungMud::StaticClass(), FTransform::Identity, Params);
	Atlas = LoadObject<UTextureRenderTarget2D>(nullptr, AtlasPath);
	if (!Atlas)
		{ UE_LOG(LogDIMud, Warning, TEXT("[DeadIron] %s missing: run Tools/ue_build_mud.py. Mud is flung but doesn't stick to the trucks."), AtlasPath); }
	else if (Atlas->SizeX != AtlasSize || Atlas->SizeY != AtlasSize || Atlas->RenderTargetFormat != RTF_RGBA8)
	{
		UE_LOG(LogDIMud, Warning, TEXT("[DeadIron] %s is %dx%d, not %d square RGBA8: run Tools/ue_build_mud.py again. No mud coat."), AtlasPath,
			Atlas->SizeX, Atlas->SizeY, AtlasSize);
		Atlas = nullptr;
	}
	else
		Atlas->UpdateResourceImmediate(true); // clean: the last game's mud is not this one's

	// The packaged game's check rides on the props check (Tools/shed/props_test.ps1), which quits after its wait.
	const TCHAR* Cmd = FCommandLine::Get();
	if ((FParse::Param(Cmd, TEXT("DIPropCheck")) || FCString::Strifind(Cmd, TEXT("-DIPropCheck="))) && World->GetNetMode() != NM_Client)
	{
		float Wait = 15.f;
		FParse::Value(Cmd, TEXT("DIPropCheck="), Wait);
		CheckAt = FMath::Max(7.0, double(Wait) - 1.5);
		UE_LOG(LogDIMud, Log, TEXT("DI TEST start: mud in %.0f s"), CheckAt);
	}
}

void UDIMudSubsystem::Check(UWorld* World, double Dt)
{
	CheckClock += Dt;
	if (bChecked || CheckAt < 0) return;
	// Frames timed before any mud (from 2 s, past the first hitches) and while the pools are full (the last 3 s).
	const double FlingFrom = CheckAt - 6.0, BusyFrom = CheckAt - 3.0;
	if (CheckClock >= 2.0 && CheckClock < FlingFrom)
	{
		QuietTime += Dt;
		++QuietFrames;
	}
	if (CheckClock >= BusyFrom)
	{
		BusyTime += Dt;
		++BusyFrames;
		BusyBits = FMath::Max(BusyBits, MudFling.GlobsFlying() + MudFling.SpecksFlying());
	}
	if (CheckClock >= FlingFrom)
	{
		// Four tyres spinning in a bog, 6 m in front of the eye, rolling across the view.
		APlayerController* PC = World->GetFirstPlayerController();
		FVector Eye = FVector::ZeroVector;
		FRotator Look = FRotator::ZeroRotator;
		if (PC) PC->GetPlayerViewPoint(Eye, Look);
		const FVector Ahead = FVector(Look.Vector().X, Look.Vector().Y, 0).GetSafeNormal(1e-4, FVector::XAxisVector);
		const FVector Across(-Ahead.Y, Ahead.X, 0);
		for (int32 I = 0; I < 4; ++I)
		{
			FMudWheelIn In;
			In.Id = -1 - I;
			In.Hub = DITruckFrame::FromUnreal(Eye + Ahead * (500.0 + 120.0 * (I / 2)) + Across * (I % 2 ? 90.0 : -90.0) - FVector(0, 0, 110));
			In.Up = V3(0, 1, 0);
			In.Forward = DirFromUnreal(Across);
			In.Radius = 0.45;
			In.Width = 0.3;
			In.Spin = 40.0;
			In.bContact = true;
			In.Soft = 1.0;
			MudFling.Wheel(In, FMath::Min(Dt, 0.05));
		}
	}
	if (CheckClock >= CheckAt - 0.8 && !bShot)
	{
		bShot = true;
		FScreenshotRequest::RequestScreenshot(TEXT("mud_fling.png"), false, false);
	}
	if (CheckClock < CheckAt) return;
	bChecked = true;

	TArray<FString> Bad;
	const FString What = Drawn ? Drawn->Describe() : FString(TEXT("nothing drawn"));
	if (!Drawn)
		Bad.Add(TEXT("no flung mud actor"));
	else
	{
		if (Drawn->UsesStandIns()) Bad.Add(TEXT("stand-in meshes or material (run Tools/ue_build_mud.py)"));
		if (!Drawn->DrawnByNiagara()) Bad.Add(TEXT("not drawn by the Niagara system NS_DIMudFling (run Tools/ue_build_mud.py)"));
		for (int32 S = 0; S < ADIFlungMud::GlobShapes; ++S)
			// Made with 320; the import may weld or drop a few, but the old faceted glob had 80.
			if (Drawn->Triangles(S) < 240) Bad.Add(FString::Printf(TEXT("glob %d has %d triangles, fewer than 240 (made with 320)"), S, Drawn->Triangles(S)));
		if (Drawn->Triangles(ADIFlungMud::GlobShapes) < 64) Bad.Add(FString::Printf(TEXT("fleck has %d triangles, fewer than 64 (made with 80)"), Drawn->Triangles(ADIFlungMud::GlobShapes)));
	}
	if (!Atlas) Bad.Add(TEXT("no mud coat atlas"));
	if (BusyBits < 2000) Bad.Add(FString::Printf(TEXT("only %d bits flew"), BusyBits));
	const double QuietMs = QuietFrames ? 1000.0 * QuietTime / QuietFrames : 0;
	const double BusyMs = BusyFrames ? 1000.0 * BusyTime / BusyFrames : 0;
	// The mud's own cost is what fails it: under 60 fps (58 allows for a vsync'd 60) and over 1.5 ms dearer than before it flew.
	if (BusyMs > 1000.0 / 58.0 && BusyMs - QuietMs > 1.5)
		Bad.Add(FString::Printf(TEXT("%.0f fps with the mud flying, the mud costing %.1f ms"), 1000.0 / BusyMs, BusyMs - QuietMs));
	const FString Fps = FString::Printf(TEXT("%d bits flying at %.0f fps (%.0f before, %.2f ms for the mud); screenshot mud_fling.png"), BusyBits,
		BusyMs > 0 ? 1000.0 / BusyMs : 0.0, QuietMs > 0 ? 1000.0 / QuietMs : 0.0, BusyMs - QuietMs);
	if (Bad.Num() == 0)
	{
		UE_LOG(LogDIMud, Display, TEXT("DI TEST PASS mud: %s; %s"), *What, *Fps);
	}
	else
	{
		UE_LOG(LogDIMud, Error, TEXT("DI TEST FAILED mud: %s; %s; %s"), *FString::Join(Bad, TEXT("; ")), *What, *Fps);
	}
}

int32 UDIMudSubsystem::FreeTile() const
{
	if (!Atlas) return 0;
	for (int32 T = 1; T <= Tiles; ++T)
	{
		bool bTaken = false;
		for (const auto& It : Trucks) bTaken |= It.Value.Tile == T;
		if (!bTaken) return T;
	}
	return 0; // more trucks than tiles: she gets flung mud but no coat
}

void UDIMudSubsystem::FrameOf(ADITruck* Truck, FTruckMud& M, float Dt)
{
	FMudBody& B = *M.Body;
	const FTransform F = Truck->DesignFrame();
	B.Origin = DITruckFrame::FromUnreal(F.GetLocation());
	// Her frame in the sim's axes: her x across (Unreal's X), y up (Z), z along (Y).
	B.Ax = DirFromUnreal(F.GetUnitAxis(EAxis::X));
	B.Ay = DirFromUnreal(F.GetUnitAxis(EAxis::Z));
	B.Az = DirFromUnreal(F.GetUnitAxis(EAxis::Y));
	B.Vel = M.bHasLast && Dt > 0 ? DITruckFrame::FromUnreal(F.GetLocation() - M.LastOrigin) * (1.0 / Dt) : V3();
	// (A truck put somewhere new is not moving at 100 m/s.)
	if (B.Vel.LengthSq() > 60.0 * 60.0) B.Vel = V3();
	M.LastOrigin = F.GetLocation();
	M.bHasLast = true;
	if (!B.Shape.Empty()) B.UpdateReach();
}

void UDIMudSubsystem::BuildShape(ADITruck* Truck, FTruckMud& M)
{
	FMudBody& B = *M.Body;
	const FTransform Design = Truck->DesignFrame();
	TArray<UStaticMeshComponent*> Meshes;
	Truck->GetComponents<UStaticMeshComponent>(Meshes);
	TArray<FBox> Boxes;
	FBox All(ForceInit);
	for (UStaticMeshComponent* C : Meshes)
	{
		if (!C || !C->IsVisible() || C->bHiddenInGame || !C->GetStaticMesh() || Truck->IsWheelMesh(C)) continue;
		// Her part's box in her design frame (Unreal axes, cm) and then the sim's (m).
		const FBox U = C->CalcBounds(C->GetComponentTransform().GetRelativeTransform(Design)).GetBox();
		if (!U.IsValid || U.GetSize().GetMax() > 1500.0) continue;
		const FBox S(FVector(U.Min.X, U.Min.Z, U.Min.Y) / 100.0, FVector(U.Max.X, U.Max.Z, U.Max.Y) / 100.0);
		Boxes.Add(S);
		All += S;
	}
	M.PartsSeen = Boxes.Num();
	if (!All.IsValid) return;
	const FVector Lo = All.Min - FVector(0.1), Hi = All.Max + FVector(0.1);
	const V3 WasLo = B.Shape.Lo, WasHi = B.Shape.Hi;
	const bool bWasEmpty = B.Shape.Empty();
	B.Shape.Reset(V3(Lo.X, FMath::Max(0.0, Lo.Y), Lo.Z), V3(Hi.X, Hi.Y, Hi.Z));
	for (const FBox& S : Boxes) B.Shape.AddBox(V3(S.Min.X, S.Min.Y, S.Min.Z), V3(S.Max.X, S.Max.Y, S.Max.Z));
	for (const FDIDrawnWheel& W : Truck->Wheels())
		if (W.Radius > 0) B.Shape.CarveWheel(B.ToLocal(DITruckFrame::FromUnreal(W.Hub)), W.Radius, W.Width);
	// Her coat stays on her when a part comes off, unless her bounds changed (then it starts again).
	if (bWasEmpty || (B.Shape.Lo - WasLo).Length() > 0.05 || (B.Shape.Hi - WasHi).Length() > 0.05)
	{
		B.FitCoat();
		M.bPlaceAll = true;
	}
	B.UpdateReach();
	if (!bSaidHello)
	{
		bSaidHello = true;
		UE_LOG(LogDIMud, Log, TEXT("DI MUD: %s shape %d parts, %dx%dx%d cells, coat tile %d"), *Truck->GetName(), Boxes.Num(), B.Shape.Nx, B.Shape.Ny,
			B.Shape.Nz, M.Tile);
	}
}

void UDIMudSubsystem::Wash(ADITruck* Truck, FTruckMud& M)
{
	// The wetness system washes her by height bands (a ford, rain; Docs/Wet.md): where a band's dirt drops,
	// the coat in that band drops with it.
	UDIWetSubsystem* Wet = UDIWetSubsystem::Get(this);
	FBodyWet Now;
	if (!Wet || !Wet->BodyOf(Truck, Now)) return;
	const FBodyWetConfig& C = BodyWetConfig();
	if (M.LastDirt.Num() != WetBands)
	{
		M.LastDirt.SetNum(WetBands);
		for (int32 I = 0; I < WetBands; ++I) M.LastDirt[I] = Now.Dirt[size_t(I)];
		return;
	}
	// (The pressure washer's jet on her: it scrubs her coat where it hits, not band by band.)
	if (Clock - M.ScrubClock < 2.0)
	{
		for (int32 I = 0; I < WetBands; ++I) M.LastDirt[I] = Now.Dirt[size_t(I)];
		return;
	}
	for (int32 I = 0; I < WetBands; ++I)
	{
		const double Was = M.LastDirt[I], Is = Now.Dirt[size_t(I)];
		M.LastDirt[I] = Is;
		const double Drop = Was - Is;
		// (Muddier again, out in the mud: what the pressure washer washed in that band is covered again.)
		if (Drop < -0.02) M.Body->Coat.Unwash(I == 0 ? -100.0 : I * C.Band, I == WetBands - 1 ? 100.0 : (I + 1) * C.Band);
		if (Drop <= 0.002) continue;
		const double Keep = FMath::Clamp(1.0 - Drop / FMath::Max(Was, 0.15), 0.0, 1.0);
		const double From = I * C.Band, To = I == WetBands - 1 ? 100.0 : (I + 1) * C.Band;
		M.Body->Coat.Wash(I == 0 ? -100.0 : From, To, Keep);
	}
}

void UDIMudSubsystem::Upload(FTruckMud& M)
{
	int32 X0, Y0, W, H;
	if (!Atlas || M.Tile <= 0 || !M.Body->Coat.TakeDirty(X0, Y0, W, H)) return;
	std::vector<uint8_t> Px;
	M.Body->Coat.PackBGRA(X0, Y0, W, H, Px);
	const int32 PerRow = AtlasSize / TileSize;
	const int32 Tx = ((M.Tile - 1) % PerRow) * TileSize + X0, Ty = ((M.Tile - 1) / PerRow) * TileSize + Y0;
	TArray<uint8> Bytes;
	Bytes.Append(Px.data(), int32(Px.size()));
	FTextureRenderTargetResource* Res = Atlas->GameThread_GetRenderTargetResource();
	if (!Res) return;
	ENQUEUE_RENDER_COMMAND(DIMudCoat)([Res, Tx, Ty, W, H, Bytes = MoveTemp(Bytes)](FRHICommandListImmediate& RHICmdList) {
		FRHITexture* Tex = Res->GetTextureRHI();
		if (!Tex) return;
		const FUpdateTextureRegion2D Region(Tx, Ty, 0, 0, W, H);
		RHICmdList.UpdateTexture2D(Tex, 0, Region, W * 4, Bytes.GetData());
	});
}

void UDIMudSubsystem::PlaceParts(ADITruck* Truck, FTruckMud& M)
{
	const FMudBody& B = *M.Body;
	const FMudCoat& C = B.Coat;
	const FTransform Design = Truck->DesignFrame();
	const FTransform& Her = Truck->GetActorTransform();
	const FVector O = Design.GetLocation();
	const FVector Ax = Design.GetUnitAxis(EAxis::X), Az = Design.GetUnitAxis(EAxis::Y), Up = Design.GetUnitAxis(EAxis::Z);
	const double Lx = FMath::Max(1e-3, C.BoxHi().x - C.BoxLo().x), Lz = FMath::Max(1e-3, C.BoxHi().z - C.BoxLo().z);
	// Her wheels for the flicks (thrown out round each arch): front, rear and a middle axle along her coat box
	// (0..1, -1 none), their radius and their hubs' height above her ground line, cm.
	double Front = 2, Rear = -1, Mid = -1, Radius = 0, HubY = 0;
	// And how far her wheels' outsides are from the middle of her coat box across her (m): the look's "her
	// outside", which her mirrors and steps don't widen as they do her box (Docs/Mud.md, "Where it can reach").
	double HalfOut = 0;
	const double MiddleX = 0.5 * (C.BoxLo().x + C.BoxHi().x);
	int32 NHub = 0;
	TArray<double, TInlineAllocator<8>> Alongs;
	for (const FDIDrawnWheel& W : Truck->Wheels())
	{
		if (W.Radius <= 0) continue;
		const V3 L = B.ToLocal(DITruckFrame::FromUnreal(W.Hub));
		const double A = (L.z - C.BoxLo().z) / Lz;
		Alongs.Add(A);
		Front = FMath::Min(Front, A);
		Rear = FMath::Max(Rear, A);
		Radius = FMath::Max(Radius, double(W.Radius));
		HalfOut = FMath::Max(HalfOut, FMath::Abs(L.x - MiddleX) + 0.5 * double(W.Width));
		HubY += L.y;
		++NHub;
	}
	for (double A : Alongs)
		if (A > Front + 0.08 && A < Rear - 0.08) Mid = A;
	const FVector4 Arch = NHub ? FVector4(Front, Mid, Rear, Radius * 100.0) : FVector4(-1, -1, -1, 0);
	const FVector4 Box(Lz * 100.0, Lx * 100.0, NHub ? HubY / NHub * 100.0 : 0.0, 0.0);
	// (Her wheels may not have been drawn yet when she is first placed: set every part again once they are.)
	if (!Arch.Equals(M.LastArch, 0.01))
	{
		M.LastArch = Arch;
		M.bPlaceAll = true;
	}
	TArray<UStaticMeshComponent*> Meshes;
	Truck->GetComponents<UStaticMeshComponent>(Meshes);
	for (UStaticMeshComponent* P : Meshes)
	{
		if (!P || !P->IsVisible() || Truck->IsWheelMesh(P)) continue;
		// Only parts that moved on her (an axle, a door) need it again, or all when her coat box changed.
		const FTransform Rel = P->GetComponentTransform().GetRelativeTransform(Her);
		const FTransform* Was = M.Placed.Find(P);
		if (!M.bPlaceAll && Was && Was->Equals(Rel, 0.01)) continue;
		M.Placed.Add(P, Rel);
		// A covector of the part's own frame for a direction D of hers: S R^-1 D (the wet marks' sum).
		const FQuat R = P->GetComponentQuat();
		const FVector S = P->GetComponentScale();
		const FVector T = P->GetComponentLocation();
		const FVector Cx = S * R.UnrotateVector(Ax) / (100.0 * Lx);
		const FVector Cz = S * R.UnrotateVector(Az) / (100.0 * Lz);
		const double Wx = (C.BoxLo().x - FVector::DotProduct(Ax, T - O) / 100.0) / Lx;
		const double Wz = (C.BoxLo().z - FVector::DotProduct(Az, T - O) / 100.0) / Lz;
		const FVector N = S * R.UnrotateVector(Up);
		P->SetCustomPrimitiveDataVector4(CpdWetPlane, FVector4(N.X, N.Y, N.Z, FVector::DotProduct(Up, O - T)));
		P->SetCustomPrimitiveDataVector4(CpdCoatX, FVector4(Cx.X, Cx.Y, Cx.Z, Wx));
		P->SetCustomPrimitiveDataVector4(CpdCoatZ, FVector4(Cz.X, Cz.Y, Cz.Z, Wz));
		P->SetCustomPrimitiveDataFloat(CpdTile, float(M.Tile));
		P->SetCustomPrimitiveDataFloat(CpdHeight, float(C.BoxHi().y * 100.0));
		P->SetCustomPrimitiveDataVector4(CpdArch, Arch);
		// Box.w: where on her the part is, for how much mud can reach it (Tools/mud/mud_look.hlsl): 1000 x 0 outside
		// (her own shape says), 1 in her cab (none: her controls, dials and fittings; the person, 0.11: "there should
		// not be mud splatters inside the vehicle"), 2 her engine bay ("only some"), plus her wheels' outside in cm.
		const double Shelter = P->ComponentHasTag(FName(MudCabTag)) ? 1.0 : (P->ComponentHasTag(FName(MudBayTag)) ? 2.0 : 0.0);
		P->SetCustomPrimitiveDataVector4(CpdBox, FVector4(Box.X, Box.Y, Box.Z, Shelter * 1000.0 + FMath::Min(999.0, HalfOut * 100.0)));
	}
	M.bPlaceAll = false;
}

void UDIMudSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || !World->HasBegunPlay()) return;
	if (!bBegun) Begin();
	UDITruckSubsystem* TruckSys = UDITruckSubsystem::Get(this);
	if (!TruckSys && CheckAt < 0) return;
	if (DeltaTime <= 0) return;
	if (CheckAt >= 0) Check(World, DeltaTime); // the real frame time, for its fps
	const double Dt = FMath::Min<double>(DeltaTime, 0.05);
	Clock += Dt;

	std::vector<FMudBody*> Bodies;
	TArray<ADITruck*, TInlineAllocator<16>> Seen;
	static const TArray<TObjectPtr<ADITruck>> NoTrucks;
	for (const TObjectPtr<ADITruck>& TruckPtr : TruckSys ? TruckSys->AllTrucks() : NoTrucks)
	{
		ADITruck* Truck = TruckPtr.Get();
		if (!IsValid(Truck) || Truck->Wheels().Num() == 0) continue;
		FTruckMud& M = Trucks.FindOrAdd(Truck);
		if (!M.Body)
		{
			M.Body = MakeUnique<FMudBody>();
			M.Tile = FreeTile();
		}
		FrameOf(Truck, M, float(Dt));
		// Her shape again when a part has come off or gone on (looked at once a second).
		if (M.PartsSeen < 0 || Clock - M.ShapeClock > 1.0)
		{
			M.ShapeClock = Clock;
			int32 Visible = 0;
			TArray<UStaticMeshComponent*> Meshes;
			Truck->GetComponents<UStaticMeshComponent>(Meshes);
			for (UStaticMeshComponent* C : Meshes) Visible += C && C->IsVisible() && !Truck->IsWheelMesh(C) ? 1 : 0;
			if (Visible != M.PartsSeen) BuildShape(Truck, M);
		}
		const int32 Index = int32(Bodies.size());
		Bodies.push_back(M.Body.Get());
		Seen.Add(Truck);

		// Her wheels: hubs, spin, the ground's softness and the water at their feet.
		const TArray<FDIDrawnWheel>& Wheels = Truck->Wheels();
		M.LastHubs.SetNum(Wheels.Num());
		const V3 Up = M.Body->Ay;
		for (int32 I = 0; I < Wheels.Num(); ++I)
		{
			const FDIDrawnWheel& W = Wheels[I];
			FMudWheelIn In;
			In.Id = WheelId(Truck, I);
			In.Hub = DITruckFrame::FromUnreal(W.Hub);
			In.Up = Up;
			In.Forward = DirFromUnreal(W.Forward);
			In.HubVel = M.LastHubs[I].IsZero() ? M.Body->Vel : DITruckFrame::FromUnreal(W.Hub - M.LastHubs[I]) * (1.0 / Dt);
			if (In.HubVel.LengthSq() > 60.0 * 60.0) In.HubVel = M.Body->Vel;
			M.LastHubs[I] = W.Hub;
			In.Radius = W.Radius > 0 ? W.Radius : 0.4;
			In.Width = W.Width > 0 ? W.Width : 0.25;
			In.Spin = W.Spin;
			In.bContact = W.bContact;
			In.Soft = W.Soft;
			In.Water = W.WaterDepth;
			MudFling.Wheel(In, Dt, Index);
		}
	}
	MudFling.ForgetUnseen();

	// The flying mud on: what strikes a truck sticks to her coat; the rest falls to the ground (as drawn: the survey and the ruts).
	UGroundMemorySubsystem* Ground = UGroundMemorySubsystem::Get(this);
	if (Ground)
	{
		const IGroundSurvey& Survey = Ground->Survey();
		FDigMap& Map = Ground->Map();
		MudFling.Step(Dt, [&Survey, &Map](double X, double Z) { return Survey.Height(X, Z) + Map.HeightAt(X, Z); }, Bodies);
	}
	else
		MudFling.Step(Dt, [](double, double) { return -1000.0; }, Bodies);

	for (ADITruck* Truck : Seen)
	{
		FTruckMud& M = Trucks.FindChecked(Truck);
		if (M.Body->Shape.Empty()) continue;
		Wash(Truck, M);
		M.Body->Coat.Dry(Dt);
		Upload(M);
		if (M.Tile > 0) PlaceParts(Truck, M);
	}
	for (auto It = Trucks.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();

	if (Drawn) Drawn->Show(MudFling, World->GetTimeSeconds());

	// Now and then, while mud is flying, a line for the log (the stage-end run reads it).
	const FMudFlingStats S = MudFling.TakeStats();
	Logged.Thrown += S.Thrown;
	Logged.Struck += S.Struck;
	Logged.Landed += S.Landed;
	if (Clock - LogClock > 30.0 && Logged.Thrown > 0)
	{
		LogClock = Clock;
		double Litres = 0;
		for (const auto& It : Trucks)
			if (It.Value.Body) Litres += It.Value.Body->Coat.Volume() * 1000.0;
		UE_LOG(LogDIMud, Log, TEXT("DI MUD: %d bits flung, %d struck a truck, %d fell; %d globs and %d flecks in the air; %.1f litres on %d trucks"),
			Logged.Thrown, Logged.Struck, Logged.Landed, MudFling.GlobsFlying(), MudFling.SpecksFlying(), Litres, Trucks.Num());
		Logged = FMudFlingStats();
	}
}
